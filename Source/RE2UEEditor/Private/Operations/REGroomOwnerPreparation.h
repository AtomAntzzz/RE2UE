#pragma once
#include "CoreMinimal.h"

class FREAssetLibrary;
struct FREPreparedAsset;
struct FREGroomPhysics;
struct FRESourceBinding;
struct FREScene;
struct FRESceneMesh;

namespace RE2UE
{
	const FRESceneMesh* FindGroomRenderer(const FREScene& Scene, const FString& Hair);
	void PrepareGroomPhysicsPreset(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding, FREGroomPhysics& Physics);
	void PrepareGroomProfile(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding);
	bool HasOwnedGrooms(const FString& Game, const FString& MeshEntryPath);
	FString GroomOwnerMesh(const FString& Game, const FString& StrandsEntryPath, const FString* CostumeBinding = nullptr);
	void PrepareOwnedGrooms(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding);
	TArray<FString> GroomDependencies(const FString& Game, const FString& LogicalPath);
	bool IsRE9GroomPrefab(const FString& Logical);
	bool IsPragmataGroomPrefab(const FString& Path);
}
