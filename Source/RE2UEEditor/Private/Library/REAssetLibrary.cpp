#include "REAssetLibrary.h"
#include "RELibraryCategories.h"
#include "RELibraryIO.h"
#include "FileUtilities/ZipArchiveReader.h"
#include "HAL/PlatformFileManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/Paths.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"
#include "HAL/FileManager.h"
#include "Algo/AllOf.h"

namespace
{
	FString SourceIdentity(const FREAssetEntry& Entry)
	{
		return Entry.Path.ToLower() + TEXT("|") + Entry.Platform.ToLower() + TEXT("|") + Entry.Language.ToLower();
	}

	bool UseSimplifiedChinese()
	{
		const FString& Name = FInternationalization::Get().GetCurrentLanguage()->GetName();
		return Name == TEXT("zh") || Name.StartsWith(TEXT("zh-Hans")) || Name == TEXT("zh-CN") || Name == TEXT("zh-SG");
	}
}

const FString& FREAssetEntry::GetDisplayName() const
{
	return !DisplayNameZhHans.IsEmpty() && UseSimplifiedChinese() ? DisplayNameZhHans : DisplayName;
}

const FString& FREAssetEntry::GetDisplayCategory() const
{
	return !CategoryZhHans.IsEmpty() && UseSimplifiedChinese() ? CategoryZhHans : Category;
}

FString FREAssetLibrary::GetDisplayDirectory(const FString& Path) const
{
	if (const FString* Label = DirectoryNamesZhHans.Find(Path))
	{
		if (UseSimplifiedChinese())
		{
			return *Label;
		}
	}
	return Path;
}

bool FREAssetLibrary::HasLocalizedMetadata() const
{
	return Entries.ContainsByPredicate([](const TSharedPtr<FREAssetEntry>& E)
	{
		return !E->DisplayNameZhHans.IsEmpty() || !E->CategoryZhHans.IsEmpty() || !E->Aliases.IsEmpty();
	});
}

FString FREAssetLibrary::CatalogHeader(bool bLocalized)
{
	FString Header = TEXT("File Path\tDisplay Name\tCategory (Forward Slash Separated)\tTags (Comma Separated)\tPlatform Extension\tLanguage Extension\tVersion");
	if (bLocalized)
	{
		Header += TEXT("\tDisplay Name (zh-Hans)\tCategory (zh-Hans)\tAliases");
	}
	return Header + TEXT("\n");
}

FString FREAssetEntry::CatalogRow(bool bLocalized) const
{
	FString Row = Path + TEXT("\t") + DisplayName + TEXT("\t") + Category + TEXT("\t") + Tags + TEXT("\t") + Platform + TEXT("\t") + Language + TEXT("\t") + Version;
	if (bLocalized)
	{
		Row += TEXT("\t") + DisplayNameZhHans + TEXT("\t") + CategoryZhHans + TEXT("\t") + Aliases;
	}
	return Row + TEXT("\n");
}

bool FREAssetEntry::HasSameMetadata(const FREAssetEntry& Other) const
{
	return DisplayName.Equals(Other.DisplayName, ESearchCase::CaseSensitive) &&
		Category.Equals(Other.Category, ESearchCase::CaseSensitive) &&
		Tags.Equals(Other.Tags, ESearchCase::CaseSensitive) &&
		DisplayNameZhHans.Equals(Other.DisplayNameZhHans, ESearchCase::CaseSensitive) &&
		CategoryZhHans.Equals(Other.CategoryZhHans, ESearchCase::CaseSensitive) &&
		Aliases.Equals(Other.Aliases, ESearchCase::CaseSensitive);
}

bool FREAssetLibrary::SaveCache(const FString& CachePath) const
{
	FBufferArchive Data;
	uint32 Magic = 0x32455249, Schema = 4;
	FString Source = PackagePath, LibraryId = Id, GameName = Game, Rev = Revision;
	int64 Size = IFileManager::Get().FileSize(*PackagePath);
	int64 Time = IFileManager::Get().GetTimeStamp(*PackagePath).GetTicks();
	Data << Magic << Schema << Source << Size << Time << LibraryId << GameName << Rev;
	auto VersionCopy = Versions;
	Data << VersionCopy;
	auto Types = FileTypeWhiteList;
	Data << Types;
	int32 Count = Entries.Num();
	Data << Count;
	for (const auto& Entry : Entries)
	{
		FREAssetEntry E = *Entry;
		Data << E.Path << E.DisplayName << E.Category << E.Tags << E.Platform << E.Language << E.Version << E.DisplayNameZhHans << E.CategoryZhHans << E.Aliases;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(CachePath), true);
	return FFileHelper::SaveArrayToFile(Data, *CachePath);
}

bool FREAssetLibrary::ReadCache(const FString& CachePath, FRELibraryWork* Work)
{
	TArray<uint8> Bytes;
	CacheMissReason = NSLOCTEXT("RE2UE", "CacheIsMissingOrUnreadable", "Cache is missing or unreadable").ToString();
	if (!FFileHelper::LoadFileToArray(Bytes, *CachePath))
	{
		return false;
	}
	CacheMissReason = NSLOCTEXT("RE2UE", "CacheIsCorrupt", "Cache is corrupt").ToString();
	if (Bytes.Num() < 8)
	{
		return false;
	}
	FMemoryReader Ar(Bytes);
	Ar.ArMaxSerializeSize = 1024 * 1024;
	uint32 Magic = 0, Schema = 0;
	Ar << Magic << Schema;
	if (Magic != 0x32455249)
	{
		return false;
	}
	if (Schema != 3 && Schema != 4)
	{
		CacheMissReason = NSLOCTEXT("RE2UE", "CacheVersionMismatch", "Cache version mismatch").ToString();
		return false;
	}
	FString Source, LibraryId, GameName, Rev;
	int64 Size = 0, Time = 0;
	Ar << Source << Size << Time << LibraryId << GameName << Rev;
	if (Ar.IsError() || Source != PackagePath || LibraryId != Id ||
	    Size != IFileManager::Get().FileSize(*PackagePath) ||
	    Time != IFileManager::Get().GetTimeStamp(*PackagePath).GetTicks())
	{
		CacheMissReason = NSLOCTEXT("RE2UE",
		    "TheLibraryPackageChangedOrTheCacheIsCorrupt",
		    "The library package changed or the cache is corrupt")
		                      .ToString();
		return false;
	}
	CacheMissReason = NSLOCTEXT("RE2UE", "CacheIsCorrupt", "Cache is corrupt").ToString();
	TMap<FString, FString> VersionMap;
	// Validate serialized collection counts before asking FArchive to allocate strings.
	int32 VersionCount = 0;
	Ar << VersionCount;
	if (VersionCount < 0 || VersionCount > (Bytes.Num() - Ar.Tell()) / 8)
	{
		return false;
	}
	for (int32 I = 0; I < VersionCount && !Ar.IsError(); ++I)
	{
		FString Key, Value;
		Ar << Key << Value;
		VersionMap.Add(Key, Value);
	}
	int32 TypeCount = 0;
	Ar << TypeCount;
	if (Ar.IsError() || TypeCount < 0 || TypeCount > (Bytes.Num() - Ar.Tell()) / 4)
	{
		return false;
	}
	FileTypeWhiteList.Reset();
	for (int32 I = 0; I < TypeCount && !Ar.IsError(); ++I)
	{
		FString Type;
		Ar << Type;
		FileTypeWhiteList.Add(MoveTemp(Type));
	}
	int32 Count = 0;
	Ar << Count;
	const int32 FieldCount = Schema == 3 ? 7 : 10;
	if (Ar.IsError() || Count < 0 || Count > (Bytes.Num() - Ar.Tell()) / (4 * FieldCount))
	{
		return false;
	}
	FString Catalog = CatalogHeader(Schema == 4);
	Catalog.Reserve(Bytes.Num() / 2);
	for (int32 I = 0; I < Count && !Ar.IsError(); ++I)
	{
		if (Work && I % 1024 == 0 && Work->CheckCancelled(CacheMissReason))
		{
			return false;
		}
		for (int32 J = 0; J < FieldCount && !Ar.IsError(); ++J)
		{
			FString Field;
			Ar << Field;
			Catalog += Field;
			Catalog += J + 1 == FieldCount ? TEXT("\n") : TEXT("\t");
		}
	}
	if (Ar.IsError() || Ar.Tell() != Bytes.Num())
	{
		return false;
	}
	Game = GameName;
	Revision = Rev;
	Versions = MoveTemp(VersionMap);
	FString Error;
	if (!ParseCatalog(Catalog, Error, Work))
	{
		CacheMissReason = Error;
		return false;
	}
	CacheMissReason.Reset();
	return true;
}

namespace
{
	constexpr int32 CopyChunkBytes = 1024 * 1024;
}

bool FREAssetLibrary::Install(
    const FString& Source, const FString& LibraryId, const FString& Destination, FString& Error, FRELibraryWork* Work)
{
	FREAssetLibrary Candidate;
	if (!Candidate.Load(Source, LibraryId, Error, Work))
	{
		return false;
	}
	if (FPaths::IsSamePath(Source, Destination))
	{
		return true;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
	const FString Temporary = Destination + TEXT(".pending");
	bool bCopied = false;
	{
		TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Source));
		TUniquePtr<FArchive> Writer(IFileManager::Get().CreateFileWriter(*Temporary));
		if (Reader && Writer)
		{
			if (Work)
			{
				Work->Phase = ERELibraryPhase::Copying;
				Work->Total = int32((Reader->TotalSize() + CopyChunkBytes - 1) / CopyChunkBytes);
				Work->Completed = 0;
			}
			TArray<uint8> Buffer;
			Buffer.SetNumUninitialized(CopyChunkBytes);
			while (!Reader->AtEnd() && !Reader->IsError() && !Writer->IsError())
			{
				if (Work && Work->CheckCancelled(Error))
				{
					break;
				}
				const int64 Count = FMath::Min<int64>(Buffer.Num(), Reader->TotalSize() - Reader->Tell());
				Reader->Serialize(Buffer.GetData(), Count);
				Writer->Serialize(Buffer.GetData(), Count);
				if (Work)
				{
					++Work->Completed;
				}
			}
			bCopied = Error.IsEmpty() && !Reader->IsError() && Writer->Close();
		}
	}
	if (!bCopied)
	{
		IFileManager::Get().Delete(*Temporary);
		if (Error.IsEmpty())
		{
			Error =
			    NSLOCTEXT("RE2UE", "CouldNotCopyTheLibraryPackage", "Could not copy the library package").ToString();
		}
		return false;
	}
	if (Work)
	{
		Work->Phase = ERELibraryPhase::Committing;
		if (Work->CheckCancelled(Error))
		{
			IFileManager::Get().Delete(*Temporary);
			return false;
		}
	}
	if (!IFileManager::Get().Move(*Destination, *Temporary, true, false, false, true))
	{
		IFileManager::Get().Delete(*Temporary);
		Error = TEXT("Cannot install library at ") + Destination;
		return false;
	}
	IFileManager::Get().Delete(*(Destination + TEXT(".index")));
	return true;
}

namespace
{
	bool SafeRelative(const FString& Path)
	{
		TArray<FString> Parts;
		Path.ParseIntoArray(Parts, TEXT("/"), false);
		return !Path.IsEmpty() && !Path.Contains(TEXT(":")) && !Path.Contains(TEXT("|")) &&
		       !Parts.Contains(TEXT("..")) && !Parts.Contains(TEXT(".")) && !Parts.Contains(TEXT(""));
	}

	FString Utf8Text(const TArray<uint8>& Bytes)
	{
		FString Text;
		FFileHelper::BufferToString(Text, Bytes.GetData(), Bytes.Num());
		return Text;
	}
} // namespace

bool FREAssetLibrary::Load(const FString& Path, const FString& LibraryId, FString& Error, FRELibraryWork* Work)
{
	if (Work)
	{
		Work->Phase = ERELibraryPhase::Reading;
		if (Work->CheckCancelled(Error))
		{
			return false;
		}
	}
	Id = LibraryId;
	PackagePath = Path;
	IFileHandle* Handle = FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path);
	if (!Handle)
	{
		Error = TEXT("Cannot open library: ") + Path;
		return false;
	}
	FZipArchiveReader Archive(Handle);
	if (!Archive.IsValid())
	{
		Error = TEXT("Invalid library ZIP: ") + Path;
		return false;
	}
	FString GameFile, CatalogFile, PackageFile;
	for (FString Name : Archive.GetFileNames())
	{
		if (Work && Work->CheckCancelled(Error))
		{
			return false;
		}
		Name.ReplaceInline(TEXT("\\"), TEXT("/"));
		FString Checked = Name;
		Checked.RemoveFromEnd(TEXT("/"));
		if (!SafeRelative(Checked))
		{
			Error = TEXT("Unsafe ZIP member: ") + Name;
			return false;
		}
		const FString Base = FPaths::GetCleanFilename(Name);
		if (Base.StartsWith(TEXT("GameInfo_")) && Base.EndsWith(TEXT(".json")))
		{
			if (!GameFile.IsEmpty())
			{
				Error = TEXT("Multiple GameInfo files");
				return false;
			}
			GameFile = Name;
		}
		else if (Base.StartsWith(TEXT("REAssetCatalog_")) && Base.EndsWith(TEXT(".tsv")))
		{
			CatalogFile = Name;
		}
		else if (Base.StartsWith(TEXT("packageInfo_")) && Base.EndsWith(TEXT(".json")))
		{
			PackageFile = Name;
		}
	}
	TArray<uint8> Bytes;
	TSharedPtr<FJsonObject> Json;
	if (GameFile.IsEmpty() || !Archive.TryReadFile(GameFile, Bytes) ||
	    !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Utf8Text(Bytes)), Json))
	{
		Error = TEXT("Missing or invalid GameInfo JSON");
		return false;
	}
	double Version;
	const TSharedPtr<FJsonObject>* VersionObject;
	if (!Json->TryGetStringField(TEXT("GameName"), Game) || !SafeRelative(Game) || Game.Contains(TEXT("/")) ||
	    !Json->TryGetNumberField(TEXT("GameInfoVersion"), Version) || Version != 1 ||
	    !Json->TryGetObjectField(TEXT("fileVersionDict"), VersionObject))
	{
		Error = TEXT("Unsupported GameInfo schema");
		return false;
	}
	const TArray<TSharedPtr<FJsonValue>>* Types;
	if (!Json->TryGetArrayField(TEXT("fileTypeWhiteList"), Types))
	{
		Error = NSLOCTEXT("RE2UE",
		    "GameInfoFileTypeWhiteListMustBeAnArrayOfStrings",
		    "GameInfo fileTypeWhiteList must be an array of strings")
		            .ToString();
		return false;
	}
	FileTypeWhiteList.Reset();
	for (const auto& Type : *Types)
	{
		FString Value;
		if (Type->Type != EJson::String || !Type->TryGetString(Value))
		{
			Error = NSLOCTEXT("RE2UE",
			    "GameInfoFileTypeWhiteListContainsANonStringValue",
			    "GameInfo fileTypeWhiteList contains a non-string value")
			            .ToString();
			return false;
		}
		FileTypeWhiteList.Add(MoveTemp(Value));
	}
	Versions.Reset();
	for (const auto& Pair : (*VersionObject)->Values)
	{
		FString Value;
		if (!Pair.Value->TryGetString(Value) || !Value.IsNumeric())
		{
			Error = TEXT("Invalid file version: ") + FString(Pair.Key);
			return false;
		}
		Versions.Add(FString(Pair.Key), Value);
	}
	if (PackageFile.IsEmpty() || !Archive.TryReadFile(PackageFile, Bytes) ||
	    !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Utf8Text(Bytes)), Json) ||
	    !Json->TryGetStringField(TEXT("timestamp"), Revision))
	{
		Error = TEXT("Missing package timestamp");
		return false;
	}
	if (CatalogFile.IsEmpty() || !Archive.TryReadFile(CatalogFile, Bytes))
	{
		Error = TEXT("Missing TSV catalog");
		return false;
	}
	return ParseCatalog(Utf8Text(Bytes), Error, Work);
}

bool FREAssetLibrary::ParseCatalog(const FString& Text, FString& Error, FRELibraryWork* Work)
{
	Entries.Reset();
	BrowseEntries.Reset();
	ByKey.Reset();
	EntriesBySource.Reset();
	TextureLanguages.Reset();
	DirectoryNamesZhHans.Reset();
	Directories.Reset();
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines, true);
	if (Lines.IsEmpty() || !Lines[0].StartsWith(TEXT("File Path\tDisplay Name\t")))
	{
		Error = TEXT("Missing TSV header");
		return false;
	}
	TArray<FString> Header;
	Lines[0].ParseIntoArray(Header, TEXT("\t"), false);
	const bool bLocalized = Header.Num() == 10 && Header[7] == TEXT("Display Name (zh-Hans)") &&
		Header[8] == TEXT("Category (zh-Hans)") && Header[9] == TEXT("Aliases");
	const bool bHasVersion = (Header.Num() == 7 || bLocalized) && Header[6] == TEXT("Version");
	if (Header.Num() != 6 && !bHasVersion)
	{
		Error = TEXT("Expected six catalog columns, optionally followed by Version and the three localization columns");
		return false;
	}
	Entries.Reserve(Lines.Num() - 1);
	if (Work)
	{
		Work->Phase = ERELibraryPhase::Indexing;
		Work->Total = Lines.Num() - 1;
		Work->Completed = 0;
	}
	for (int32 I = 1; I < Lines.Num(); ++I)
	{
		if (Work && I % 1024 == 1)
		{
			Work->Completed = I - 1;
			if (Work->CheckCancelled(Error))
			{
				return false;
			}
		}
		Lines[I].ReplaceInline(TEXT("\r"), TEXT(""));
		TArray<FString> Columns;
		Lines[I].ParseIntoArray(Columns, TEXT("\t"), false);
		if (Columns.Num() != Header.Num())
		{
			Error = FString::Printf(TEXT("TSV line %d: expected %d columns"), I + 1, Header.Num());
			return false;
		}
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Path = Columns[0].Replace(TEXT("\\"), TEXT("/"));
		if (!SafeRelative(Entry->Path))
		{
			Error = TEXT("Unsafe catalog path: ") + Entry->Path;
			return false;
		}
		Entry->DisplayName = MoveTemp(Columns[1]);
		Entry->Category = MoveTemp(Columns[2]);
		Entry->Tags = MoveTemp(Columns[3]);
		Entry->Category.TrimStartAndEndInline();
		Entry->Platform = Columns[4].ToLower();
		Entry->Language = Columns[5].ToLower();
		Entry->Version = bHasVersion ? Columns[6] : FString();
		if (bLocalized)
		{
			Entry->DisplayNameZhHans = MoveTemp(Columns[7]);
			Entry->CategoryZhHans = MoveTemp(Columns[8]);
			Entry->Aliases = MoveTemp(Columns[9]);
		}
		if (!Algo::AllOf(Entry->Version, [](TCHAR C) { return C >= TEXT('0') && C <= TEXT('9'); }))
		{
			Error = TEXT("Invalid catalog file version: ") + Entry->Version;
			return false;
		}
		for (const FString* Variant : {&Entry->Platform, &Entry->Language})
		{
			if (!Variant->IsEmpty() && (!SafeRelative(*Variant) || Variant->Contains(TEXT("/"))))
			{
				Error = TEXT("Invalid platform/language variant");
				return false;
			}
		}
		const FString Identity = SourceIdentity(*Entry);
		Entry->Key = Id + TEXT("|") + Game + TEXT("|") + Identity + TEXT("|") + Entry->Version;
		if (const auto* Existing = ByKey.Find(Entry->Key))
		{
			// Published catalogs can repeat the same row (including visible chain2 assets in MHWILDS).
			// Platform and language already match through the key; keep conflicting metadata an error.
			const FREAssetEntry& Previous = **Existing;
			if (Previous.Path.Equals(Entry->Path, ESearchCase::CaseSensitive) &&
			    Previous.HasSameMetadata(*Entry))
			{
				continue;
			}
			Error = TEXT("Duplicate catalog entry: ") + Entry->Key;
			return false;
		}
		Entry->Type = FPaths::GetExtension(Entry->Path).ToLower();
		if (Entry->Type == TEXT("tex") && Entry->Platform.IsEmpty() && !Entry->Language.IsEmpty())
		{
			const FString Version = Entry->Version.IsEmpty() ? Versions.FindRef(TEXT("TEX_VERSION")) : Entry->Version;
			if (!Version.IsEmpty())
				TextureLanguages.FindOrAdd(Entry->Path.ToLower() + TEXT(".") + Version).AddUnique(Entry->Language);
		}
		ByKey.Add(Entry->Key, Entry);
		EntriesBySource.FindOrAdd(Identity).Add(Entry);
		Entries.Add(MoveTemp(Entry));
	}
	if (Work)
	{
		Work->Completed = Work->Total.Load();
	}
	// Adding an explicit version to a unique old row must not change its saved key.
	// If multiple versions coexist, the declared version keeps the old identity.
	ByKey.Reset();
	for (const auto& Entry : Entries)
	{
		// Validate duplicate source rows before applying generated folder names.
		FString Inferred = RE2UE::InferLibraryCategory(Game, Entry->Path, Entry->Type, Entry->Category);
		if (!Inferred.IsEmpty()) Entry->Category = MoveTemp(Inferred);
		if (!Entry->CategoryZhHans.IsEmpty())
		{
			FString Path = Entry->Category;
			FString Label = Entry->CategoryZhHans;
			while (!Path.IsEmpty() && !Label.IsEmpty())
			{
				if (const FString* Existing = DirectoryNamesZhHans.Find(Path))
				{
					if (!Existing->Equals(Label, ESearchCase::CaseSensitive))
					{
						Error = TEXT("Conflicting Chinese directory names: ") + Path;
						return false;
					}
					break;
				}
				DirectoryNamesZhHans.Add(Path, Label);
				Path = FPaths::GetPath(Path);
				Label = FPaths::GetPath(Label);
			}
			if (Path.IsEmpty() != Label.IsEmpty())
			{
				Error = TEXT("Chinese category must have the same depth: ") + Entry->Category;
				return false;
			}
		}
		const FString Identity = SourceIdentity(*Entry);
		Entry->Key = Id + TEXT("|") + Game + TEXT("|") + Identity;
		const FString* Declared = Versions.Find(Entry->Type.ToUpper() + TEXT("_VERSION"));
		if (EntriesBySource.FindChecked(Identity).Num() > 1 && !Entry->Version.IsEmpty() && (!Declared || *Declared != Entry->Version))
		{
			Entry->Key += TEXT("|") + Entry->Version;
		}
		if (ByKey.Contains(Entry->Key))
		{
			Error = TEXT("Duplicate effective source version: ") + Entry->Path;
			return false;
		}
		ByKey.Add(Entry->Key, Entry);
	}
	SetBrowseTypes(FileTypeWhiteList, FileTypeWhiteList.IsEmpty());
	return true;
}

void FREAssetLibrary::SetBrowseTypes(const TArray<FString>& Types, bool bIncludeAll)
{
	BrowseEntries.Reset();
	Directories.Reset();
	for (const auto& Entry : Entries)
	{
		if (bIncludeAll || Types.Contains(Entry->Type))
		{
			// Older catalogs also list the high-resolution file used by the base TEX.
			if (Entry->Type == TEXT("tex") && Entry->Path.StartsWith(TEXT("streaming/")))
			{
				FREAssetEntry Base = *Entry;
				Base.Path.RemoveFromStart(TEXT("streaming/"));
				if (const auto* Candidates = EntriesBySource.Find(SourceIdentity(Base)))
				{
					const FString DefaultVersion = Versions.FindRef(TEXT("TEX_VERSION"));
					const FString& Version = Entry->Version.IsEmpty() ? DefaultVersion : Entry->Version;
					if (Candidates->ContainsByPredicate([&](const auto& Candidate)
					{
						return (Candidate->Version.IsEmpty() ? DefaultVersion : Candidate->Version) == Version;
					}))
					{
						continue;
					}
				}
			}
			BrowseEntries.Add(Entry);
			FString Parent = Entry->Category;
			while (!Parent.IsEmpty() && !Directories.Contains(Parent))
			{
				Directories.Add(Parent);
				Parent = FPaths::GetPath(Parent);
			}
		}
	}
}

TArray<TSharedPtr<FREAssetEntry>> FREAssetLibrary::Query(const FRELibraryQuery& Q) const
{
	TArray<TSharedPtr<FREAssetEntry>> Result;
	const FString Prefix = Q.CatalogPath + TEXT("/");
	for (const auto& E : BrowseEntries)
	{
		if (!Q.bIgnoreCatalogPath && E->Category != Q.CatalogPath &&
		    (!Q.bRecursive ||
		        (!Q.CatalogPath.IsEmpty() && !E->Category.StartsWith(Prefix, ESearchCase::CaseSensitive))))
		{
			continue;
		}
		if (Q.bRestrictToKeys && !Q.Keys.Contains(E->Key))
		{
			continue;
		}
		if (!Q.Search.IsEmpty())
		{
			bool bMatches = E->DisplayName.Contains(Q.Search) || E->DisplayNameZhHans.Contains(Q.Search) ||
				E->Aliases.Contains(Q.Search);
			if (!bMatches)
			{
				bMatches = Q.bSearchAssetPaths ? E->Path.Contains(Q.Search) : FPaths::GetCleanFilename(E->Path).Contains(Q.Search);
			}
			if (!bMatches && Q.bSearchClassNames)
			{
				bMatches = E->Type.Contains(Q.Search);
			}
			if (!bMatches && Q.bSearchCollectionNames)
			{
				bMatches = E->Category.Contains(Q.Search) || E->CategoryZhHans.Contains(Q.Search) || E->Tags.Contains(Q.Search);
			}
			if (!bMatches)
			{
				continue;
			}
		}
		if (!Q.Types.IsEmpty() && !Q.Types.Contains(E->Type))
		{
			continue;
		}
		if (!Q.Categories.IsEmpty() &&
		    !Q.Categories.ContainsByPredicate([&](const FString& Category) { return E->Category.Contains(Category); }))
		{
			continue;
		}
		if (!Q.Tags.IsEmpty() &&
		    !Q.Tags.ContainsByPredicate([&](const FString& Tag) { return E->Tags.Contains(Tag); }))
		{
			continue;
		}
		Result.Add(E);
	}
	return Result;
}


bool FREAssetLibrary::ResolveVersion(const FREAssetEntry& Entry, FString& OutVersion, FString& Error) const
{
	if (!Entry.Version.IsEmpty())
	{
		OutVersion = Entry.Version;
		return true;
	}
	const FString* Declared = Versions.Find(Entry.Type.ToUpper() + TEXT("_VERSION"));
	if (const auto* Candidates = EntriesBySource.Find(SourceIdentity(Entry)))
	{
		OutVersion.Reset();
		for (const auto& Candidate : *Candidates)
		{
			const FString* Version = Candidate->Version.IsEmpty() ? Declared : &Candidate->Version;
			if (!Version)
			{
				Error = TEXT("No declared version for ") + Entry.Type;
				return false;
			}
			if (!OutVersion.IsEmpty() && OutVersion != *Version)
			{
				Error = TEXT("Ambiguous source versions for ") + Entry.Path;
				return false;
			}
			OutVersion = *Version;
		}
		return true;
	}
	if (!Declared)
	{
		Error = TEXT("No declared version for ") + Entry.Type;
		return false;
	}
	OutVersion = *Declared;
	return true;
}

const TArray<FString>* FREAssetLibrary::FindTextureAlternatives(const FREAssetEntry& PlainTexture, const FString& Version) const
{
	// A declared plain file stays a required lookup even when a translated copy is available.
	if (EntriesBySource.Contains(SourceIdentity(PlainTexture))) return nullptr;
	return TextureLanguages.Find(PlainTexture.Path.ToLower() + TEXT(".") + Version);
}

bool FREAssetLibrary::SourcePath(
    const FREAssetEntry& E, const FString& Root, const FString& Platform, FString& Out, FString& Error) const
{
	FString Version;
	if (!ResolveVersion(E, Version, Error)) return false;
	if (Root.IsEmpty() || !SafeRelative(Platform) || Platform.Contains(TEXT("/")))
	{
		Error = TEXT("Invalid source binding");
		return false;
	}
	Out = Root / TEXT("natives") / Platform / E.Path.ToLower();
	Out += TEXT(".") + Version;
	if (!E.Platform.IsEmpty())
	{
		Out += TEXT(".") + (E.Platform == TEXT("stm") ? Platform : E.Platform);
	}
	if (!E.Language.IsEmpty())
	{
		Out += TEXT(".") + E.Language;
	}
	FPaths::NormalizeFilename(Out);
	return true;
}

FString FREAssetLibrary::ThumbnailMember(const FREAssetEntry& E) const
{
	const FString Lower = E.Path.ToLower();
	FTCHARToUTF8 Utf8(*Lower);
	return Game / (TEXT("REAssetLibrary_") + Game + TEXT("_thumbnails")) /
	       FString::Printf(
	           TEXT("%s-%u.jp2"), *FPaths::GetCleanFilename(Lower), FCrc::MemCrc32(Utf8.Get(), Utf8.Length()));
}
