#pragma once
#include "CoreMinimal.h"
#include "REMotionImportSettings.h"

struct FREMotionClip;
class UAnimSequence;
class USkeleton;

namespace RE2UE
{
	void SampleMotionPose(const FREMotionClip& Clip, float Frame, TArray<FTransform>& Pose);
	bool CheckAnimationSkeleton(const FREMotionClip& Clip, const USkeleton* Skeleton,
	    FString& Error, TArray<FString>& Warnings);
	bool BuildAnimation(UAnimSequence* Asset, USkeleton* Skeleton, const FREMotionClip& Clip,
	    const FString& Source, FString& Error, const FREAnimationImportSettings& Settings = {});
}
