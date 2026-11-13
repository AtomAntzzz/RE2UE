#pragma once
#include "CoreMinimal.h"

class UAnimBlueprint;
class UAnimSequence;
class UBlendSpace;
class UBlueprint;
class USkeletalMesh;

namespace RE2UE
{
	struct FLocomotionBuildInput
	{
		USkeletalMesh* Mesh = nullptr;
		// Requires Idle/Walk/Run/Dash/Start/Stop/TurnLeft/TurnRight/Jump/Fall/Land,
		// all eight Walk/Run Forward/Backward/Left/Right roles, and WeaponIdle/Walk/Run/Dash.
		// Other Weapon-prefixed roles share the normal clip when not supplied.
		// Lower-body movement always uses a native Direction/Speed 2D blend.
		TMap<FName, UAnimSequence*> Sequences;
		FString PackagePath;
		FName WeaponLayerBone;
		float WalkSpeed = 150.f;
		float RunSpeed = 350.f;
		float DashSpeed = 600.f;
	};

	struct FLocomotionBuildResult
	{
		UAnimBlueprint* AnimationBlueprint = nullptr;
		UBlendSpace* NormalMove = nullptr;
		UBlendSpace* WeaponMove = nullptr;
		UBlueprint* CharacterBlueprint = nullptr;
		TArray<UObject*> Assets;
		TArray<FString> Warnings;
	};

	// Produces editable native UE assets. Caller registers and saves Assets.
	// Speed/Direction are double; IsFalling/WeaponMode are bool. No editor module is
	// referenced by generated runtime graphs. Existing output names are rejected.
	bool BuildLocomotion(const FLocomotionBuildInput& Input, FLocomotionBuildResult& Result, FString& Error);
} // namespace RE2UE
