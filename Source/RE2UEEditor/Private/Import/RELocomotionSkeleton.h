#pragma once
#include "CoreMinimal.h"

struct FREMotionClip;
class USkeletalMesh;

namespace RE2UE
{
	// ch00 profile only. Clip must already have passed the motion reader's structural
	// validation. Removes only the two known, unweighted Hip prop leaf mismatches,
	// then applies the ordinary strict animation skeleton validation. Failure leaves
	// Clip unchanged; target bones/mesh are never modified.
	bool PrepareCh00LocomotionClip(FREMotionClip& Clip, const USkeletalMesh* Mesh, FString& Error, TArray<FString>& Warnings);
} // namespace RE2UE
