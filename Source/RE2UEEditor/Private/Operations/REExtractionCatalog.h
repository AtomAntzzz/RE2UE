#pragma once

#include "CoreMinimal.h"

class FREAssetLibrary;
struct FRESourceBinding;

namespace RE2UE
{
	FString ExtractionCatalogPath(const FREAssetLibrary& Library, const FRESourceBinding& Binding);
	bool LoadExtractionCatalog(const FString& Path, const FREAssetLibrary& Library, const FRESourceBinding& Binding, TArray<FString>& Paths, FString& Error);
	// Paths is the merged set from the previous catalog and the current successful preview.
	bool SaveExtractionCatalog(const FString& Path, const FREAssetLibrary& Library, const FRESourceBinding& Binding, const TArray<FString>& Paths, FString& Error);
} // namespace RE2UE
