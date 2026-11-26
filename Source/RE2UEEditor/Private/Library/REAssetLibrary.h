#pragma once
#include "CoreMinimal.h"

struct FREAssetEntry
{
	FString Key, Path, DisplayName, Category, Tags, Platform, Language, Type;
	// Empty in legacy catalogs: use the library-level declaration.
	FString Version;
	FString DisplayNameZhHans, CategoryZhHans, Aliases;
	const FString& GetDisplayName() const;
	const FString& GetDisplayCategory() const;
	FString CatalogRow(bool bLocalized) const;
	bool HasSameMetadata(const FREAssetEntry& Other) const;
};

struct FRELibraryQuery
{
	FString CatalogPath, Search;
	TArray<FString> Types, Categories, Tags;
	bool bRecursive = true;
	bool bSearchClassNames = false;
	bool bSearchAssetPaths = true;
	bool bSearchCollectionNames = false;
	bool bRestrictToKeys = false;
	bool bIgnoreCatalogPath = false;
	TSet<FString> Keys;
};

enum class ERELibraryPhase : uint8
{
	Reading,
	Indexing,
	Copying,
	Committing
};

struct FRELibraryWork
{
	// Load: Reading -> Indexing. Install then adds Copying -> Committing.
	// Cancellation is observed by the worker until the final rename starts.
	TAtomic<bool> bCancel{false};
	TAtomic<ERELibraryPhase> Phase{ERELibraryPhase::Reading};
	TAtomic<int32> Completed{0}, Total{0};
	bool CanCancel() const
	{
		return Phase.Load() != ERELibraryPhase::Committing;
	}

	bool CheckCancelled(FString& Error) const
	{
		if (!bCancel.Load())
		{
			return false;
		}
		Error = NSLOCTEXT("RE2UE",
		    "OperationCancelledTheOriginalLibraryWasPreserved",
		    "Operation cancelled; the original library was preserved")
		            .ToString();
		return true;
	}
};

class FREAssetLibrary
{
public:
	FString Id, Game, Revision, PackagePath;
	TMap<FString, FString> Versions;
	TArray<TSharedPtr<FREAssetEntry>> Entries;
	TArray<TSharedPtr<FREAssetEntry>> BrowseEntries;
	TArray<FString> FileTypeWhiteList;
	TMap<FString, TSharedPtr<FREAssetEntry>> ByKey;
	TSet<FString> Directories;
	FString CacheMissReason;
	bool Load(const FString& Path, const FString& LibraryId, FString& Error, FRELibraryWork* Work = nullptr);
	bool ParseCatalog(const FString& Text, FString& Error, FRELibraryWork* Work = nullptr);
	TArray<TSharedPtr<FREAssetEntry>> Query(const FRELibraryQuery& Query) const;
	void SetBrowseTypes(const TArray<FString>& Types, bool bIncludeAll = false);
	bool ResolveVersion(const FREAssetEntry& Entry, FString& OutVersion, FString& Error) const;
	const TArray<FString>* FindTextureAlternatives(const FREAssetEntry& PlainTexture, const FString& Version) const;
	FString NativePlatform() const { return Game == TEXT("DMC5") ? TEXT("x64") : TEXT("stm"); }
	bool SourcePath(
	    const FREAssetEntry& Entry, const FString& Root, const FString& Platform, FString& Out, FString& Error) const;
	FString ThumbnailMember(const FREAssetEntry& Entry) const;
	bool HasLocalizedMetadata() const;
	static FString CatalogHeader(bool bLocalized);
	FString GetDisplayDirectory(const FString& Path) const;
	bool SaveCache(const FString& CachePath) const;
	bool ReadCache(const FString& CachePath, FRELibraryWork* Work = nullptr);
	static bool Install(const FString& Source,
	    const FString& LibraryId,
	    const FString& Destination,
	    FString& Error,
	    FRELibraryWork* Work = nullptr);

private:
	TMap<FString, TArray<TSharedPtr<FREAssetEntry>>> EntriesBySource;
	TMap<FString, TArray<FString>> TextureLanguages;
	TMap<FString, FString> DirectoryNamesZhHans;
};
