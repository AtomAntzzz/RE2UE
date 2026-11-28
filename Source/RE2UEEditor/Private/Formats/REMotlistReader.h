#pragma once
#include "CoreMinimal.h"

class FJsonObject;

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
	int32 SourceBoneIndex = INDEX_NONE;
	uint32 BoneHash = 0;
	uint8 Weight = 255;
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
	TArray<uint8> LegacyIdRecord;
	FString JointMapPath;
	TSharedPtr<FJsonObject> Deformation;
	FString Name;
	float FrameRate = 0;
	float EndFrame = 0;
	uint16 SourceBoneCount = 0;
	// An owned MOT table with repeated names on distinct branches needs its original indexed data.
	TArray<uint8> IndexedBranchSource;
	// MOT613 clips that need per-bone blending are preserved as source data.
	TArray<uint8> WeightedMotSource;
	bool bAmbiguousSourcePaths = false;
	TArray<FREMotionBone> Bones;
	TArray<FREMotionTrack> Tracks;
	// Optional UE import sampling interval. Original source timing and keys stay intact.
	TOptional<FVector2f> ImportFrameRange;
	// Explicit source MOTLIST/slot identities used to resolve missing bone identities.
	TArray<FString> SourceRigCarriers;
};

struct FREMotionDiagnostic
{
	int32 SlotIndex = INDEX_NONE;
	FString Message;
};

// Named source slots without skeletal tracks are metadata, not playable clips.
struct FREMotionEmptyAction
{
	int32 BankEntryIndex = INDEX_NONE;
	FString MotlistSource;
	int32 SlotIndex = INDEX_NONE;
	uint32 MotionId = 0;
	TArray<uint8> LegacyIdRecord;
	FString JointMapPath;
	TSharedPtr<FJsonObject> Deformation;
	FString Name;
	uint16 BoneCount = 0;
	float FrameRate = 0;
	float EndFrame = 0;
};

// External MOT references retain source slot identity until dependencies are resolved.
struct FREMotionExternalAction
{
	int32 BankEntryIndex = INDEX_NONE;
	FString MotlistSource;
	int32 SlotIndex = INDEX_NONE;
	uint32 MotionId = 0;
	FString ResourcePath;
	uint32 ReferenceType = 0;
	uint16 SlotFlags = 0;
};

// A null action pointer still has a source identity record; it is not an animation.
struct FREMotionNullSlot
{
	int32 BankEntryIndex = INDEX_NONE;
	FString MotlistSource;
	int32 SlotIndex = INDEX_NONE;
	uint32 MotionId = 0;
	uint16 SlotFlags = 0;
	TArray<uint8> IdRecord;
};

struct FREMotionList
{
	FString Name;
	int32 SlotCount = 0;
	int32 EmptySlotCount = 0;
	bool bHasIndexedBranchSources = false;
	TArray<FREMotionNullSlot> NullSlots;
	TArray<FREMotionClip> Clips;
	// Curves with source bone identities but no known hierarchy/default pose.
	// These records cannot be imported as playable skeletal animations.
	TArray<FREMotionClip> UnboundActions;
	TArray<FREMotionEmptyAction> EmptyActions;
	TArray<FREMotionExternalAction> ExternalActions;
	TArray<TSharedPtr<FJsonObject>> Trees;
	TArray<FREMotionDiagnostic> Diagnostics;
};

namespace RE2UE
{
	// Resolve unbound curves using their own container's default pose and explicitly
	// selected source carriers. Target mesh/Skeleton poses never participate.
	TArray<FString> MotionJointMapPaths(const FREMotionList& List);
	bool BindMotionSourceRig(FREMotionClip& Clip, const FREMotionClip& DefaultPose, TConstArrayView<FREMotionClip> Carriers, FString& Error);
	// Standalone MOT: absent source bones remain unbound; callers retain container identity.
	bool ReadMot(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionClip& Out, FString& Error);
	// Invalid containers fail; independent invalid/unsupported actions are diagnosed.
	bool ReadMotlist(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionList& Out, FString& Error);
} // namespace RE2UE
