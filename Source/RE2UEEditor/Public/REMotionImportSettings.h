#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimEnums.h"
#include "Math/Interval.h"
#include "REMotionImportSettings.generated.h"

UENUM(BlueprintType)
enum class EREMotbankImportMode : uint8
{
	AnimationClips UMETA(DisplayName="Animation Clips"),
	LocomotionSetup UMETA(DisplayName="Locomotion Setup"),
	// Older operation requests selected the player setup by supplying its mesh.
	FromTargetMesh UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EREFrameRangeMode : uint8
{
	ExportedTime UMETA(DisplayName="Full Source Range"),
	SetRange UMETA(DisplayName="Custom Frame Range")
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREAnimationImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mode", meta=(DisplayName="Motion Bank Import Mode"))
	EREMotbankImportMode MotbankImportMode = EREMotbankImportMode::FromTargetMesh;

	/** Keep the container's reference data when available. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animation")
	bool bImportMotionSourceData = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Animation")
	bool bForceRootLock = false;

	UPROPERTY(EditAnywhere, AdvancedDisplay, Category="Animation", meta=(EditCondition="bForceRootLock"))
	TEnumAsByte<ERootMotionRootLock::Type> RootMotionRootLock = ERootMotionRootLock::RefPose;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="Animation")
	bool bEnableRootMotion = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="Animation")
	EREFrameRangeMode FrameRangeMode = EREFrameRangeMode::ExportedTime;

	/** Inclusive frame numbers in the standalone source motion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="Animation", meta=(EditCondition="FrameRangeMode == EREFrameRangeMode::SetRange"))
	FInt32Interval FrameImportRange = FInt32Interval(0, 0);

	/** Frames per second. Zero uses the source rate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="Animation", meta=(ClampMin="0", ClampMax="1000"))
	int32 CustomSampleRate = 0;

	/** Container, bank entry, slot and motion ID for each unchecked clip. */
	UPROPERTY(Transient, BlueprintReadWrite, Category="Animation", meta=(SkipImportPreference))
	TSet<FString> ExcludedClips;

	bool UsesPlayerLocomotion(const FString& TargetMesh) const
	{
		return MotbankImportMode == EREMotbankImportMode::LocomotionSetup ||
		       (MotbankImportMode == EREMotbankImportMode::FromTargetMesh && !TargetMesh.IsEmpty());
	}

	static FString ClipKey(const FString& SourceKey, int32 BankEntry, int32 Slot, uint32 MotionId)
	{
		return FString::Printf(TEXT("%s|%d|%d|%u"), *SourceKey, BankEntry, Slot, MotionId);
	}
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FRELocomotionImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Locomotion")
	bool bGenerateLocomotionSetup = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0"))
	float WalkSpeed = 150.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0"))
	float RunSpeed = 350.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Movement", meta=(ClampMin="0"))
	float DashSpeed = 600.f;

	/** First bone in the upper-body weapon blend. None uses the game's default bone. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category="Movement", meta=(SkipImportPreference))
	FName WeaponLayerBone;
};
