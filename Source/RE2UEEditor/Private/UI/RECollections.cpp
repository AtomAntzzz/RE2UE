#include "RECollections.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

FString FRECollectionStore::StoragePath()
{
	return FPaths::ProjectSavedDir() / TEXT("RE2UE/Collections.json");
}

void FRECollectionStore::Load()
{
	Collections.Reset();

	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *StoragePath()))
	{
		return;
	}

	TArray<TSharedPtr<FJsonValue>> Values;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Values))
	{
		return;
	}

	for (const TSharedPtr<FJsonValue>& Value : Values)
	{
		const TSharedPtr<FJsonObject> Object = Value->AsObject();
		if (!Object.IsValid())
		{
			continue;
		}

		auto Collection = MakeShared<FRECollection>();
		if (!Object->TryGetStringField(TEXT("Name"), Collection->Name) ||
		    !Object->TryGetStringField(TEXT("LibraryId"), Collection->LibraryId) || Collection->Name.IsEmpty() ||
		    Collection->LibraryId.IsEmpty() || Find(Collection->LibraryId, Collection->Name).IsValid())
		{
			continue;
		}

		const TArray<TSharedPtr<FJsonValue>>* Keys = nullptr;
		if (Object->TryGetArrayField(TEXT("Assets"), Keys))
		{
			for (const TSharedPtr<FJsonValue>& KeyValue : *Keys)
			{
				FString Key;
				if (KeyValue->TryGetString(Key) && !Key.IsEmpty())
				{
					Collection->AssetKeys.Add(Key);
				}
			}
		}
		Collections.Add(Collection);
	}
}

bool FRECollectionStore::Save() const
{
	TArray<TSharedPtr<FJsonValue>> Values;
	for (const TSharedPtr<FRECollection>& Collection : Collections)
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
	if (!FJsonSerializer::Serialize(Values, Writer))
	{
		return false;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(StoragePath()), true);
	return FFileHelper::SaveStringToFile(Text, *StoragePath());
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

bool FRECollectionStore::Create(const FString& LibraryId, const FString& Name, FString& OutError)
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
	Collections.Add(Collection);
	return true;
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

	const TSharedPtr<FRECollection> Collection = Find(LibraryId, OldName);
	if (!Collection.IsValid())
	{
		return false;
	}
	Collection->Name = Trimmed;
	return true;
}

void FRECollectionStore::Remove(const FString& LibraryId, const FString& Name)
{
	Collections.RemoveAll([&](const TSharedPtr<FRECollection>& Collection)
	{
		return Collection->LibraryId == LibraryId && Collection->Name == Name;
	});
}

void FRECollectionStore::AddAssets(const FString& LibraryId, const FString& Name, const TArray<FString>& Keys)
{
	const TSharedPtr<FRECollection> Collection = Find(LibraryId, Name);
	if (!Collection.IsValid())
	{
		return;
	}
	for (const FString& Key : Keys)
	{
		Collection->AssetKeys.Add(Key);
	}
}

void FRECollectionStore::RemoveAssets(const FString& LibraryId, const FString& Name, const TArray<FString>& Keys)
{
	const TSharedPtr<FRECollection> Collection = Find(LibraryId, Name);
	if (!Collection.IsValid())
	{
		return;
	}
	for (const FString& Key : Keys)
	{
		Collection->AssetKeys.Remove(Key);
	}
}
