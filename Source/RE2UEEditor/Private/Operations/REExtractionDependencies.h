#pragma once

#include "Formats/REPakReader.h"

class FREAssetLibrary;
struct FRESourceBinding;

struct FREExtractionDependency
{
	FString ResourcePath, ReferencedBy, Kind, Status;
	bool bInCatalog = false;
};

struct FREExtractionDependencyReport
{
	TArray<FREExtractionDependency> Records;
	TArray<FString> DiscoveredPaths;
	int32 AddedFiles = 0, MissingFiles = 0, UnresolvedMeshes = 0, AmbiguousMeshes = 0;
};

namespace RE2UE
{
	bool AddDD2ExtractionDependencies(const FREPakSet& Archives,
	    const FREAssetLibrary& Library,
	    const FRESourceBinding& Binding,
	    const TArray<FString>& SupplementPaths,
	    FREPakExtractPlan& Plan,
	    FREPakWorkState& State,
	    FREExtractionDependencyReport& Report,
	    FString& Error);
	// DD2 MDF40/51 only. Append exact-version texture references missing from a list-based plan.
	// Unavailable base textures and unreadable materials are reported without discarding usable files.
	bool AddDD2MaterialTextureDependencies(const FREPakSet& Archives, const FString& TextureVersion, const FString& Platform, FREPakExtractPlan& Plan, FREPakWorkState& State, FString& Error);
} // namespace RE2UE
