#pragma once
#include "CoreMinimal.h"

class FREAssetLibrary;
struct FREPreparedAsset;
struct FRESourceBinding;

namespace RE2UE
{
	bool HasOwnedGrooms(const FString& Game, const FString& MeshEntryPath);
	FString GroomOwnerMesh(const FString& Game, const FString& StrandsEntryPath);
	void PrepareOwnedGrooms(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding);
	TArray<FString> GroomDependencies(const FString& Game, const FString& LogicalPath);
	bool IsPragmataGroomPrefab(const FString& Path);
}
