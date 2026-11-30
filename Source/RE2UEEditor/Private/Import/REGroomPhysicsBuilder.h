#pragma once
#include "Formats/REGroomPhysics.h"

class UGroomAsset;
class UPhysicsAsset;
class USkeletalMesh;

namespace RE2UE
{
	void ApplyGroomPhysics(UGroomAsset& Groom, const FREGroomPhysics& Source);
	bool BuildGroomCollision(UPhysicsAsset& Asset, USkeletalMesh* Mesh, const TArray<FREGroomCapsule>& Capsules, FString& Error);
} // namespace RE2UE
