#pragma once
#include "CoreMinimal.h"

struct FREAssetEntry
{
    FString Key, Path, DisplayName, Category, Tags, Platform, Language, Type, Directory;
};

struct FRELibraryQuery
{
    FString Directory, Search, Type, Category, Tag;
    bool bRecursive = true;
};

class FREAssetLibrary
{
public:
    FString Id, Game, Revision, PackagePath;
    TMap<FString, FString> Versions;
    TArray<TSharedPtr<FREAssetEntry>> Entries;
    TMap<FString, TSharedPtr<FREAssetEntry>> ByKey;
    TSet<FString> Directories;
    bool Load(const FString& Path, const FString& LibraryId, FString& Error);
    bool ParseCatalog(const FString& Text, FString& Error);
    TArray<TSharedPtr<FREAssetEntry>> Query(const FRELibraryQuery& Query) const;
    bool SourcePath(const FREAssetEntry& Entry, const FString& Root, const FString& Platform, FString& Out, FString& Error) const;
    FString ThumbnailMember(const FREAssetEntry& Entry) const;
    bool SaveCache(const FString& CachePath) const;
    bool ReadCache(const FString& CachePath);
    static bool Install(const FString& Source, const FString& LibraryId, const FString& Destination, FString& Error);
};
