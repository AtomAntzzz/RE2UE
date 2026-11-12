#pragma once
#include "CoreMinimal.h"

// Values retain the source RE axes, meters and radians. Bone hashes are case-sensitive UTF16 Murmur3.
struct FREChainSettings
{
	uint32 Id = 0;
	FVector3f Gravity = FVector3f::ZeroVector;
	float Damping = 0, SpringForce = 0, Friction = 0;
	uint8 ChainType = 0, SpringCalcType = 0;
};

struct FREChainNode
{
	FQuat4f AngleLimitDirection = FQuat4f::Identity;
	float AngleLimitRad = 0, AngleLimitDistance = 0, AngleLimitRestitution = 0;
	float CollisionRadius = 0, GravityCoefficient = 0, WindCoefficient = 0;
	uint32 JointHash = 0, ConstraintJointHash = 0, AttrFlags = 0;
	int32 CollisionFilterFlags = 0;
	uint8 AngleMode = 0, CollisionShape = 0, AttachType = 0, RotationType = 0;
	bool bHasJiggle = false;
	FVector3f BasePosition = FVector3f::ZeroVector;
};

struct FREChainGroup
{
	int32 Index = INDEX_NONE, SettingId = 0;
	FString TerminateBoneName;
	uint32 TerminateBoneHash = 0, AttrFlags = 0;
	int32 CollisionFilterFlags = 0;
	FVector3f ExtraNodeLocalPosition = FVector3f::ZeroVector;
	uint8 AngleLimitDirectionMode = 0;
	int8 WindId = 0;
	uint16 SubGroupCount = 0;
	// Root-to-tip order, including the terminal bone. Resolve its ancestors using Nodes.Num().
	TArray<FREChainNode> Nodes;
};

struct FREChainCollision
{
	int32 Index = INDEX_NONE;
	uint32 JointHash = 0, PairJointHash = 0;
	FVector3f Position = FVector3f::ZeroVector, PairPosition = FVector3f::ZeroVector;
	FQuat4f Rotation = FQuat4f::Identity;
	float Radius = 0, EndRadius = 0;
	uint8 Shape = 0;
	uint16 SubDataCount = 0;
	int32 CollisionFilterFlags = 0;
};

struct FREChainLink
{
	int32 Index = INDEX_NONE;
	uint32 GroupHashA = 0, GroupHashB = 0;
	float ShrinkLimit = 0, ExpandLimit = 0;
	uint8 Mode = 0, NodeCount = 0, SkipGroupA = 0, SkipGroupB = 0;
	TArray<float> CollisionRadii;
};

struct FREChainDiagnostic
{
	int32 GroupIndex = INDEX_NONE;
	FString Message;
};

struct FREChainFile
{
	uint32 Version = 0;
	bool bChain2 = false;
	int32 GroupCount = 0;
	TArray<FREChainSettings> Settings;
	TArray<FREChainGroup> Groups;
	TArray<FREChainCollision> Collisions;
	TArray<FREChainLink> Links;
	TArray<FREChainDiagnostic> Diagnostics;
	// Lossless original bytes and layout identity preserve fields without native UE equivalents.
	FString SourceMetadataJson;
};

namespace RE2UE
{
// Invalid containers fail. Invalid independent records are omitted with diagnostics.
bool ReadChain(TConstArrayView<uint8> Bytes, const FString& Source, FREChainFile& Out, FString& Error);
uint32 HashChainBoneName(const FString& Name);
}
