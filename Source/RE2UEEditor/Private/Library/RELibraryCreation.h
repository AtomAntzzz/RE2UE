#pragma once

#include "CoreMinimal.h"
#include "REAssetLibrary.h"

enum class ERELibraryCreationSource : uint8
{
	NativesDirectory,
	ListFile
};

struct FRELibraryCreationRequest
{
	FString Name;
	FString Game;
	// Directory must be natives itself, or its parent. List entries start with natives/<platform>/.
	FString SourcePath;
	ERELibraryCreationSource Source = ERELibraryCreationSource::ListFile;
	// Optional flat directory of upstream <filename>-<path CRC32>.jp2 thumbnails.
	FString ThumbnailDirectory;
	TArray<FString> FileTypeWhiteList{TEXT("mesh"), TEXT("stmesh"), TEXT("chain"), TEXT("chain2"), TEXT("motlist"), TEXT("motbank"), TEXT("motfsm2"), TEXT("fsmv2"), TEXT("scn")};
};

struct FRELibraryCreationPreview
{
	FREAssetLibrary Library;
	TArray<FString> NativePlatforms;
	TArray<FString> Languages;
	TArray<FString> Warnings;
	int32 SkippedFiles = 0;
	int32 DuplicateFiles = 0;
	int32 ThumbnailCount = 0;
};

namespace RE2UE
{
	// Like the reference, sorted source records overwrite the version for each file type.
	// List files describe possible assets; only directory scans establish that files actually exist.
	bool PreviewLibraryCreation(const FRELibraryCreationRequest& Request, FRELibraryCreationPreview& Preview, FString& Error, FRELibraryWork* Work = nullptr);

	// Keep source, game and whitelist unchanged after preview. Thumbnails may be generated before packaging.
	// Never replaces an existing destination.
	// Writes and validates a temporary ZIP before the final rename; cancellation removes temporary output.
	bool CreateLibraryPackage(const FRELibraryCreationRequest& Request,
	    const FRELibraryCreationPreview& Preview,
	    const FString& Destination,
	    FString& Error,
	    FRELibraryWork* Work = nullptr,
	    TArray<FString>* Warnings = nullptr);
} // namespace RE2UE
