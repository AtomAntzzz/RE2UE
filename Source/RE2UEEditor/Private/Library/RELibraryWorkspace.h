#pragma once

#include "CoreMinimal.h"
#include "REAssetLibrary.h"

// Editable catalog beside an installed package. The original archive remains the source
// for metadata and thumbnails until the user explicitly exports another package.
class FRELibraryWorkspace
{
public:
	bool Open(const FREAssetLibrary& Source, FString& Error);
	bool Save(FString& Error);
	bool Package(const FString& Destination, FString& Error);
	bool ExportDiff(const FString& Destination, int32& ChangedCount, FString& Error);
	FREAssetLibrary& GetLibrary() { return Library; }
	const FREAssetLibrary& GetLibrary() const { return Library; }
	const TArray<FString>& GetWarnings() const { return Warnings; }
	FString Directory() const;
	FString CatalogPath() const;
	FString ThumbnailDirectory() const;
	static bool ApplySavedCatalog(FREAssetLibrary& Library, FString& Error, bool* bSourceChanged = nullptr);

private:
	bool SaveCatalog(FString& Text, FString& Error);

	FREAssetLibrary Library;
	FString CatalogMember;
	FString CatalogFolder;
	FString Baseline;
	FString BaselineError;
	TArray<FString> Warnings;
};
