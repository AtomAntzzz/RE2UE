#include "RECollections.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Windows/WindowsHWrapper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

FString FRECollectionStore::Load(const FString& Path)
{
	Filename = FPaths::ConvertRelativePathToFull(Path);
	FPaths::NormalizeFilename(Filename);
	Collections.Reset();
	LoadError.Reset();
	if (!IFileManager::Get().FileExists(*Filename))
	{
		return {};
	}
	auto Failed = [&]()
	{
		Collections.Reset();
		LoadError = FText::Format(NSLOCTEXT("RE2UE", "CollectionsCannotLoad", "Cannot read collections from {0}. Repair the file and reopen the browser to edit collections."), FText::FromString(Filename)).ToString();
		return LoadError;
	};
	FString Text;
	TArray<TSharedPtr<FJsonValue>> Values;
	if (!FFileHelper::LoadFileToString(Text, *Filename) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Values))
	{
		return Failed();
	}
	for (const auto& Value : Values)
	{
		const TSharedPtr<FJsonObject>* Object;
		auto Collection = MakeShared<FRECollection>();
		if (!Value->TryGetObject(Object) || !(*Object)->HasTypedField<EJson::String>(TEXT("Name")) ||
		    !(*Object)->TryGetStringField(TEXT("Name"), Collection->Name) || Collection->Name.IsEmpty() ||
		    !(*Object)->HasTypedField<EJson::String>(TEXT("LibraryId")) ||
		    !(*Object)->TryGetStringField(TEXT("LibraryId"), Collection->LibraryId) || Collection->LibraryId.IsEmpty() ||
		    Find(Collection->LibraryId, Collection->Name))
		{
			return Failed();
		}
		if ((*Object)->HasField(TEXT("Assets")))
		{
			const TArray<TSharedPtr<FJsonValue>>* Keys;
			if (!(*Object)->TryGetArrayField(TEXT("Assets"), Keys))
			{
				return Failed();
			}
			for (const auto& KeyValue : *Keys)
			{
				FString Key;
				if (KeyValue->Type != EJson::String || !KeyValue->TryGetString(Key) || Key.IsEmpty())
				{
					return Failed();
				}
				Collection->AssetKeys.Add(MoveTemp(Key));
			}
		}
		Collections.Add(MoveTemp(Collection));
	}
	return {};
}

bool FRECollectionStore::Save(TArray<TSharedPtr<FRECollection>> Updated, FString& Error)
{
	if (!LoadError.IsEmpty())
	{
		Error = LoadError;
		return false;
	}
	TArray<TSharedPtr<FJsonValue>> Values;
	for (const TSharedPtr<FRECollection>& Collection : Updated)
	{
		const TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
		Object->SetStringField(TEXT("Name"), Collection->Name);
		Object->SetStringField(TEXT("LibraryId"), Collection->LibraryId);

		TArray<TSharedPtr<FJsonValue>> Keys;
		for (const FString& Key : Collection->AssetKeys)
		{
			Keys.Add(MakeShared<FJsonValueString>(Key));
		}
		Object->SetArrayField(TEXT("Assets"), Keys);
		Values.Add(MakeShared<FJsonValueObject>(Object));
	}

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	const FString Pending = Filename + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".pending");
	ON_SCOPE_EXIT { IFileManager::Get().Delete(*Pending); };
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
	if (!FJsonSerializer::Serialize(Values, Writer) || !FFileHelper::SaveStringToFile(Text, *Pending) ||
	    !MoveFileExW(*Pending, *Filename, MOVEFILE_REPLACE_EXISTING))
	{
		Error = FText::Format(NSLOCTEXT("RE2UE", "CollectionsCannotSave", "Could not save collections to {0}."), FText::FromString(Filename)).ToString();
		return false;
	}
	Collections = MoveTemp(Updated);
	return true;
}

TArray<TSharedPtr<FRECollection>> FRECollectionStore::GetForLibrary(const FString& LibraryId) const
{
	TArray<TSharedPtr<FRECollection>> Result;
	for (const TSharedPtr<FRECollection>& Collection : Collections)
	{
		if (Collection->LibraryId == LibraryId)
		{
			Result.Add(Collection);
		}
	}
	Result.Sort(
	    [](const TSharedPtr<FRECollection>& A, const TSharedPtr<FRECollection>& B) { return A->Name < B->Name; });
	return Result;
}

TSharedPtr<FRECollection> FRECollectionStore::Find(const FString& LibraryId, const FString& Name) const
{
	for (const TSharedPtr<FRECollection>& Collection : Collections)
	{
		if (Collection->LibraryId == LibraryId && Collection->Name == Name)
		{
			return Collection;
		}
	}
	return nullptr;
}

TArray<FString> FRECollectionStore::GetCollectionsForAsset(const FString& LibraryId, const FString& Key) const
{
	TArray<FString> Result;
	for (const TSharedPtr<FRECollection>& Collection : Collections)
	{
		if (Collection->LibraryId == LibraryId && Collection->AssetKeys.Contains(Key))
		{
			Result.Add(Collection->Name);
		}
	}
	Result.Sort();
	return Result;
}

bool FRECollectionStore::Create(const FString& LibraryId, const FString& Name, const TArray<FString>& Keys, FString& OutError)
{
	const FString Trimmed = Name.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		OutError = NSLOCTEXT("RE2UE", "CollectionNameRequired", "Enter a collection name.").ToString();
		return false;
	}
	if (Find(LibraryId, Trimmed).IsValid())
	{
		OutError = NSLOCTEXT("RE2UE", "CollectionAlreadyExists", "A collection with this name already exists.").ToString();
		return false;
	}

	auto Collection = MakeShared<FRECollection>();
	Collection->Name = Trimmed;
	Collection->LibraryId = LibraryId;
	Collection->AssetKeys.Append(Keys);
	auto Updated = Collections;
	Updated.Add(MoveTemp(Collection));
	return Save(MoveTemp(Updated), OutError);
}

bool FRECollectionStore::Rename(
    const FString& LibraryId, const FString& OldName, const FString& NewName, FString& OutError)
{
	const FString Trimmed = NewName.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		OutError = NSLOCTEXT("RE2UE", "CollectionNameRequired", "Enter a collection name.").ToString();
		return false;
	}
	if (Trimmed != OldName && Find(LibraryId, Trimmed).IsValid())
	{
		OutError = NSLOCTEXT("RE2UE", "CollectionAlreadyExists", "A collection with this name already exists.").ToString();
		return false;
	}

	auto Updated = Collections;
	auto* Slot = Updated.FindByPredicate([&](const auto& Collection) { return Collection->LibraryId == LibraryId && Collection->Name == OldName; });
	if (!Slot)
	{
		OutError = NSLOCTEXT("RE2UE", "CollectionMissing", "This collection no longer exists.").ToString();
		return false;
	}
	*Slot = MakeShared<FRECollection>(**Slot);
	(*Slot)->Name = Trimmed;
	return Save(MoveTemp(Updated), OutError);
}

bool FRECollectionStore::Remove(const FString& LibraryId, const FString& Name, FString& Error)
{
	auto Updated = Collections;
	if (!Updated.Remove(Find(LibraryId, Name)))
	{
		Error = NSLOCTEXT("RE2UE", "CollectionMissing", "This collection no longer exists.").ToString();
		return false;
	}
	return Save(MoveTemp(Updated), Error);
}

bool FRECollectionStore::SetMembership(const FString& LibraryId, const FString& Name, const TArray<FString>& Keys, bool bAdd, FString& Error)
{
	auto Updated = Collections;
	auto* Slot = Updated.FindByPredicate([&](const auto& Collection) { return Collection->LibraryId == LibraryId && Collection->Name == Name; });
	if (!Slot)
	{
		Error = NSLOCTEXT("RE2UE", "CollectionMissing", "This collection no longer exists.").ToString();
		return false;
	}
	*Slot = MakeShared<FRECollection>(**Slot);
	if (bAdd)
	{
		(*Slot)->AssetKeys.Append(Keys);
	}
	else
	{
		for (const FString& Key : Keys)
		{
			(*Slot)->AssetKeys.Remove(Key);
		}
	}
	return Save(MoveTemp(Updated), Error);
}
