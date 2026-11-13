#pragma once
#include "CoreMinimal.h"

struct FREMotionVectorKey
{
	float Frame = 0;
	FVector3f Value = FVector3f::ZeroVector;
};

struct FREMotionRotationKey
{
	float Frame = 0;
	FQuat4f Value = FQuat4f::Identity;
};

// Source-local transforms, in the original RE axes and units.
struct FREMotionBone
{
	FString Name;
	int32 ParentIndex = INDEX_NONE;
	uint32 Hash = 0;
	FVector3f Translation = FVector3f::ZeroVector;
	FQuat4f Rotation = FQuat4f::Identity;
	FVector3f Scale = FVector3f(1, 1, 1);
};

struct FREMotionTrack
{
	int32 BoneIndex = INDEX_NONE;
	TArray<FREMotionVectorKey> Translations;
	TArray<FREMotionRotationKey> Rotations;
	TArray<FREMotionVectorKey> Scales;
};

struct FREMotionClip
{
	int32 BankEntryIndex = INDEX_NONE;
	FString MotlistSource;
	int32 SlotIndex = INDEX_NONE;
	uint32 MotionId = 0;
	FString Name;
	float FrameRate = 0;
	float EndFrame = 0;
	TArray<FREMotionBone> Bones;
	TArray<FREMotionTrack> Tracks;
};

struct FREMotionDiagnostic
{
	int32 SlotIndex = INDEX_NONE;
	FString Message;
};

struct FREMotionList
{
	FString Name;
	int32 SlotCount = 0;
	int32 EmptySlotCount = 0;
	TArray<FREMotionClip> Clips;
	TArray<FREMotionDiagnostic> Diagnostics;
};

namespace RE2UE
{
// Invalid containers fail; independent invalid/unsupported actions are diagnosed.
bool ReadMotlist(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionList& Out, FString& Error);
}
