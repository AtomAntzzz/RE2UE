#include "REAssetLibrary.h"
#include "RELibraryIO.h"
#include "FileUtilities/ZipArchiveReader.h"
#include "HAL/PlatformFileManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/Paths.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Serialization/BufferArchive.h"
#include "Serialization/MemoryReader.h"
#include "HAL/FileManager.h"

bool FREAssetLibrary::SaveCache(const FString& CachePath) const
{
    FBufferArchive Data;
    uint32 Magic = 0x32455249, Schema = 1;
    FString Source = PackagePath, LibraryId = Id, GameName = Game, Rev = Revision;
    int64 Size = IFileManager::Get().FileSize(*PackagePath);
    int64 Time = IFileManager::Get().GetTimeStamp(*PackagePath).GetTicks();
    Data << Magic << Schema << Source << Size << Time << LibraryId << GameName << Rev;
    auto VersionCopy = Versions;
    Data << VersionCopy;
    int32 Count = Entries.Num(); Data << Count;
    for (const auto& Entry : Entries)
    {
        FREAssetEntry E = *Entry;
        Data << E.Path << E.DisplayName << E.Category << E.Tags << E.Platform << E.Language;
    }
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(CachePath), true);
    return FFileHelper::SaveArrayToFile(Data, *CachePath);
}

bool FREAssetLibrary::ReadCache(const FString& CachePath)
{
    TArray<uint8> Bytes;
    if (!FFileHelper::LoadFileToArray(Bytes, *CachePath) || Bytes.Num() < 8) return false;
    FMemoryReader Ar(Bytes);
    Ar.ArMaxSerializeSize = 1024 * 1024;
    uint32 Magic = 0, Schema = 0;
    Ar << Magic << Schema;
    if (Magic != 0x32455249 || Schema != 1) return false;
    FString Source, LibraryId, GameName, Rev;
    int64 Size = 0, Time = 0;
    Ar << Source << Size << Time << LibraryId << GameName << Rev;
    if (Ar.IsError() || Source != PackagePath || LibraryId != Id || Size != IFileManager::Get().FileSize(*PackagePath) ||
        Time != IFileManager::Get().GetTimeStamp(*PackagePath).GetTicks()) return false;
    TMap<FString, FString> VersionMap;
    // Validate serialized collection counts before asking FArchive to allocate strings.
    int32 VersionCount = 0; Ar << VersionCount;
    if (VersionCount < 0 || VersionCount > (Bytes.Num() - Ar.Tell()) / 8) return false;
    for (int32 I = 0; I < VersionCount && !Ar.IsError(); ++I)
    { FString Key, Value; Ar << Key << Value; VersionMap.Add(Key, Value); }
    int32 Count = 0; Ar << Count;
    if (Ar.IsError() || Count < 0 || Count > (Bytes.Num() - Ar.Tell()) / 24) return false;
    FString Catalog = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\n");
    Catalog.Reserve(Bytes.Num() / 2);
    for (int32 I = 0; I < Count && !Ar.IsError(); ++I)
    {
        FString Fields[6];
        for (FString& Field : Fields) Ar << Field;
        for (int32 J = 0; J < 6; ++J) { Catalog += Fields[J]; Catalog += J == 5 ? TEXT("\n") : TEXT("\t"); }
    }
    if (Ar.IsError() || Ar.Tell() != Bytes.Num()) return false;
    Game = GameName; Revision = Rev; Versions = MoveTemp(VersionMap);
    FString Error;
    return ParseCatalog(Catalog, Error);
}

bool FREAssetLibrary::Install(const FString& Source, const FString& LibraryId, const FString& Destination, FString& Error)
{
    FREAssetLibrary Candidate;
    if (!Candidate.Load(Source, LibraryId, Error)) return false;
    if (FPaths::IsSamePath(Source, Destination)) return true;
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
    const FString Temporary = Destination + TEXT(".pending");
    if (IFileManager::Get().Copy(*Temporary, *Source, true, false) != COPY_OK)
    { Error = TEXT("Cannot copy library to ") + Temporary; return false; }
    if (!IFileManager::Get().Move(*Destination, *Temporary, true, false, false, true))
    { IFileManager::Get().Delete(*Temporary); Error = TEXT("Cannot install library at ") + Destination; return false; }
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
}

bool FREAssetLibrary::Load(const FString& Path, const FString& LibraryId, FString& Error)
{
    Id = LibraryId;
    PackagePath = Path;
    IFileHandle* Handle = FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path);
    if (!Handle) { Error = TEXT("Cannot open library: ") + Path; return false; }
    FZipArchiveReader Archive(Handle);
    if (!Archive.IsValid()) { Error = TEXT("Invalid library ZIP: ") + Path; return false; }
    FString GameFile, CatalogFile, PackageFile;
    for (FString Name : Archive.GetFileNames())
    {
        Name.ReplaceInline(TEXT("\\"), TEXT("/"));
        FString Checked = Name;
        Checked.RemoveFromEnd(TEXT("/"));
        if (!SafeRelative(Checked)) { Error = TEXT("Unsafe ZIP member: ") + Name; return false; }
        const FString Base = FPaths::GetCleanFilename(Name);
        if (Base.StartsWith(TEXT("GameInfo_")) && Base.EndsWith(TEXT(".json")))
        {
            if (!GameFile.IsEmpty()) { Error = TEXT("Multiple GameInfo files"); return false; }
            GameFile = Name;
        }
        else if (Base.StartsWith(TEXT("REAssetCatalog_")) && Base.EndsWith(TEXT(".tsv"))) CatalogFile = Name;
        else if (Base.StartsWith(TEXT("packageInfo_")) && Base.EndsWith(TEXT(".json"))) PackageFile = Name;
    }
    TArray<uint8> Bytes;
    TSharedPtr<FJsonObject> Json;
    if (GameFile.IsEmpty() || !Archive.TryReadFile(GameFile, Bytes) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Utf8Text(Bytes)), Json))
    { Error = TEXT("Missing or invalid GameInfo JSON"); return false; }
    double Version;
    const TSharedPtr<FJsonObject>* VersionObject;
    if (!Json->TryGetStringField(TEXT("GameName"), Game) || !SafeRelative(Game) || Game.Contains(TEXT("/")) ||
        !Json->TryGetNumberField(TEXT("GameInfoVersion"), Version) || Version != 1 ||
        !Json->TryGetObjectField(TEXT("fileVersionDict"), VersionObject))
    { Error = TEXT("Unsupported GameInfo schema"); return false; }
    Versions.Reset();
    for (const auto& Pair : (*VersionObject)->Values)
    {
        FString Value;
        if (!Pair.Value->TryGetString(Value) || !Value.IsNumeric())
        { Error = TEXT("Invalid file version: ") + FString(Pair.Key); return false; }
        Versions.Add(FString(Pair.Key), Value);
    }
    if (PackageFile.IsEmpty() || !Archive.TryReadFile(PackageFile, Bytes) ||
        !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Utf8Text(Bytes)), Json) ||
        !Json->TryGetStringField(TEXT("timestamp"), Revision))
    { Error = TEXT("Missing package timestamp"); return false; }
    if (CatalogFile.IsEmpty() || !Archive.TryReadFile(CatalogFile, Bytes))
    { Error = TEXT("Missing TSV catalog"); return false; }
    return ParseCatalog(Utf8Text(Bytes), Error);
}

bool FREAssetLibrary::ParseCatalog(const FString& Text, FString& Error)
{
    Entries.Reset(); ByKey.Reset(); Directories.Reset();
    TArray<FString> Lines;
    Text.ParseIntoArrayLines(Lines, true);
    if (Lines.IsEmpty() || !Lines[0].StartsWith(TEXT("File Path\tDisplay Name\t")))
    { Error = TEXT("Missing TSV header"); return false; }
    Entries.Reserve(Lines.Num() - 1);
    for (int32 I = 1; I < Lines.Num(); ++I)
    {
        Lines[I].ReplaceInline(TEXT("\r"), TEXT(""));
        TArray<FString> Columns;
        Lines[I].ParseIntoArray(Columns, TEXT("\t"), false);
        if (Columns.Num() != 6) { Error = FString::Printf(TEXT("TSV line %d: expected 6 columns"), I + 1); return false; }
        auto Entry = MakeShared<FREAssetEntry>();
        Entry->Path = Columns[0].Replace(TEXT("\\"), TEXT("/"));
        if (!SafeRelative(Entry->Path)) { Error = TEXT("Unsafe catalog path: ") + Entry->Path; return false; }
        Entry->DisplayName = MoveTemp(Columns[1]); Entry->Category = MoveTemp(Columns[2]); Entry->Tags = MoveTemp(Columns[3]);
        Entry->Platform = Columns[4].ToLower(); Entry->Language = Columns[5].ToLower();
        for (const FString* Variant : { &Entry->Platform, &Entry->Language })
            if (!Variant->IsEmpty() && (!SafeRelative(*Variant) || Variant->Contains(TEXT("/"))))
            { Error = TEXT("Invalid platform/language variant"); return false; }
        Entry->Key = Id + TEXT("|") + Game + TEXT("|") + Entry->Path.ToLower() + TEXT("|") + Entry->Platform + TEXT("|") + Entry->Language;
        if (ByKey.Contains(Entry->Key)) { Error = TEXT("Duplicate catalog entry: ") + Entry->Key; return false; }
        Entry->Directory = FPaths::GetPath(Entry->Path).ToLower();
        Entry->Type = FPaths::GetExtension(Entry->Path).ToLower();
        FString Parent = Entry->Directory;
        while (!Parent.IsEmpty() && !Directories.Contains(Parent))
        { Directories.Add(Parent); Parent = FPaths::GetPath(Parent); }
        ByKey.Add(Entry->Key, Entry);
        Entries.Add(MoveTemp(Entry));
    }
    return true;
}

TArray<TSharedPtr<FREAssetEntry>> FREAssetLibrary::Query(const FRELibraryQuery& Q) const
{
    TArray<TSharedPtr<FREAssetEntry>> Result;
    const FString Prefix = Q.Directory + TEXT("/");
    for (const auto& E : Entries)
    {
        if (E->Directory != Q.Directory && (!Q.bRecursive || (!Q.Directory.IsEmpty() && !E->Directory.StartsWith(Prefix)))) continue;
        if (!Q.Search.IsEmpty() && !E->DisplayName.Contains(Q.Search) && !E->Path.Contains(Q.Search)) continue;
        if (!Q.Type.IsEmpty() && E->Type != Q.Type) continue;
        if (!Q.Category.IsEmpty() && !E->Category.Contains(Q.Category)) continue;
        if (!Q.Tag.IsEmpty() && !E->Tags.Contains(Q.Tag)) continue;
        Result.Add(E);
    }
    return Result;
}

bool FREAssetLibrary::SourcePath(const FREAssetEntry& E, const FString& Root, const FString& Platform, FString& Out, FString& Error) const
{
    const FString* Version = Versions.Find(E.Type.ToUpper() + TEXT("_VERSION"));
    if (!Version) { Error = TEXT("No declared version for ") + E.Type; return false; }
    if (Root.IsEmpty() || !SafeRelative(Platform) || Platform.Contains(TEXT("/"))) { Error = TEXT("Invalid source binding"); return false; }
    Out = Root / TEXT("natives") / Platform / E.Path.ToLower();
    Out += TEXT(".") + *Version;
    if (!E.Platform.IsEmpty()) Out += TEXT(".") + E.Platform.Replace(TEXT("stm"), *Platform);
    if (!E.Language.IsEmpty()) Out += TEXT(".") + E.Language;
    FPaths::NormalizeFilename(Out);
    return true;
}

FString FREAssetLibrary::ThumbnailMember(const FREAssetEntry& E) const
{
    const FString Lower = E.Path.ToLower();
    FTCHARToUTF8 Utf8(*Lower);
    return Game / (TEXT("REAssetLibrary_") + Game + TEXT("_thumbnails")) /
        FString::Printf(TEXT("%s-%u.jp2"), *FPaths::GetCleanFilename(Lower), FCrc::MemCrc32(Utf8.Get(), Utf8.Length()));
}
