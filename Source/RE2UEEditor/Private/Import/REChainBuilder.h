#pragma once
#include "CoreMinimal.h"
#include "RESceneChainImportSettings.h"

struct FREChainFile;
class UAnimBlueprint;
class UPhysicsAsset;
class USkeletalMesh;

class USkeletalBodySetup;

namespace RE2UE
{
	void AddPhysicsCapsule(USkeletalBodySetup& Body, const FVector& Start, const FVector& End, float Radius);
bool CheckChainMesh(const FREChainFile& Chain, const USkeletalMesh* Mesh,
    FString& Error, TArray<FString>& Warnings, bool bRequireAllGroups = false);
// Reuses source-order binding. Unchecked groups are evaluated without claiming bones.
void PreviewChainGroups(const FREChainFile& Chain, const USkeletalMesh* Mesh, const TSet<int32>& Excluded, TMap<int32, FText>& Problems);
bool BuildChainPhysics(UPhysicsAsset* Asset, USkeletalMesh* Mesh, const FREChainFile& Chain,
    const FString& Source, FString& Error, TArray<FString>& Warnings);
// Asset must be initialized by the native animation-blueprint factory/compiler.
bool BuildChainAnimation(UAnimBlueprint* Asset, USkeletalMesh* Mesh, UPhysicsAsset* Physics,
    FString& Error, const FREChainImportSettings& Settings = {});
bool RepairChainAnimationPhysics(UAnimBlueprint* Asset, UPhysicsAsset* Physics, FString& Error);
}
