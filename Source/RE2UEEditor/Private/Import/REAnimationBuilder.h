#pragma once
#include "CoreMinimal.h"

struct FREMotionClip;
class UAnimSequence;
class USkeleton;

namespace RE2UE
{
	bool CheckAnimationSkeleton(const FREMotionClip& Clip, const USkeleton* Skeleton,
	    FString& Error, TArray<FString>& Warnings);
	bool BuildAnimation(UAnimSequence* Asset, USkeleton* Skeleton, const FREMotionClip& Clip,
	    const FString& Source, FString& Error);
}
