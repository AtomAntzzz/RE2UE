#pragma once
#include "CoreMinimal.h"

struct FREChainFile;
class UAnimBlueprint;
class UPhysicsAsset;
class USkeletalMesh;

namespace RE2UE
{
bool CheckChainMesh(const FREChainFile& Chain, const USkeletalMesh* Mesh,
    FString& Error, TArray<FString>& Warnings, bool bRequireAllGroups = false);
bool BuildChainPhysics(UPhysicsAsset* Asset, USkeletalMesh* Mesh, const FREChainFile& Chain,
    const FString& Source, FString& Error, TArray<FString>& Warnings);
// Asset must be initialized by the native animation-blueprint factory/compiler.
bool BuildChainAnimation(UAnimBlueprint* Asset, USkeletalMesh* Mesh, UPhysicsAsset* Physics,
    FString& Error);
bool RepairChainAnimationPhysics(UAnimBlueprint* Asset, UPhysicsAsset* Physics, FString& Error);
}
