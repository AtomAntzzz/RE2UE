#pragma once
#include "CoreMinimal.h"
#include "Formats/REFormats.h"

class FREAssetLibrary;

namespace RE2UE
{
	// Complete parsed material semantics, independent of map insertion order.
	FString MaterialSignature(const FREMaterial& Material);
} // namespace RE2UE

// Task-local material associations. PlatformRoot is the actual natives/stm
// directory. Exact, same-name MDF selection remains the caller's responsibility.
class FREMaterialResolver
{
public:
	FREMaterialResolver(const FString& PlatformRoot, const FREAssetLibrary& InLibrary);

	// Pass every mesh material name, not only unresolved slots. A shared MDF must
	// contain that complete set. Returns true when at least one slot is recovered;
	// slots with different candidate contents are reported separately and omitted.
	bool Resolve(const FString& MeshSource, const TArray<FString>& MaterialNames, TMap<FString, FREMaterial>& Resolved, TArray<FString>& ChosenSources, TArray<FString>& AmbiguousNames);

	// Existing metadata index supplies exact owning containers; no filename association.
	TArray<FString> MeshOwners(const FString& MeshSource);
	const TArray<FString>& GetDiagnostics() const
	{
		return Diagnostics;
	}

private:
	struct FResourceGroup
	{
		TArray<FString> MaterialPaths;
	};
	struct FMaterialIndex
	{
		TMap<FString, FString> Signatures;
	};
	FString Root;
	const FREAssetLibrary& Library;
	bool bIndexed = false;
	TArray<FResourceGroup> ResourceGroups;
	TMap<FString, TArray<int32>> MeshGroups;
	TMap<FString, FMaterialIndex> MaterialIndices;
	TMap<FString, TArray<FString>> Owners;
	TMap<FString, TMultiMap<FString, FString>> RendererMaterials;
	TArray<FString> Diagnostics;

	bool FindRendererMaterials(const FString& Mesh, TSet<FString>& Candidates);
	void BuildIndex();
	void IndexResources(const FString& Path, bool bScene);
	const FMaterialIndex& IndexMaterial(const FString& Path);
};
