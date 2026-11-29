#pragma once
#include "CoreMinimal.h"

struct FREGroomCapsule
{
	FName Bone;
	FVector Start, End;
	float Radius = 0;
};

struct FREGroomPhysics
{
	bool bPresent = false, bEnabled = false, bModern = false;
	bool bSolveStretch = false, bSolveBend = false, bSolveCollision = false;
	uint32 SubSteps = 0, Iterations = 0, Size = 0;
	FVector Gravity = FVector::ZeroVector, AirVelocity = FVector::ZeroVector; // UE cm/s² and cm/s.
	float Radius = 0, Density = 0, Stretch = 0, Bend = 0;
	float LinearDamping = 0, AngularDamping = 0, StaticFriction = 0, KineticFriction = 0;
	float AirDrag = 0, CollisionMargin = 0;
	FString Preset;
	TArray<FREGroomCapsule> Capsules;
};

namespace RE2UE
{
	bool ReadGroomPhysicsPreset(TConstArrayView<uint8> Bytes, const FString& Source, FREGroomPhysics& Physics, FString& Error);
}
