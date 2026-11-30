#pragma once
#include "CoreMinimal.h"
#include "REModelImportSettings.h"
#include "REMotionImportSettings.h"
#include "RESceneChainImportSettings.h"
#include "RE2UETypes.generated.h"

UENUM(BlueprintType)
enum class ERESourceState : uint8
{
	Unknown,
	Unconfigured,
	Available,
	Missing
};

UENUM(BlueprintType)
enum class ERECheckState : uint8
{
	Unchecked,
	Passed,
	Warning,
	Blocked,
	Unsupported
};

UENUM(BlueprintType)
enum class EREImportMode : uint8
{
	OriginalPath UMETA(DisplayName="Original Path"),
	Flat UMETA(DisplayName="Single Folder")
};

UENUM(BlueprintType)
enum class EREDependencyOverwritePolicy : uint8
{
	FollowMain UMETA(DisplayName="Follow Main Asset"),
	KeepExisting UMETA(DisplayName="Keep Existing Dependencies")
};

UENUM(BlueprintType)
enum class ERETaskState : uint8
{
	Preparing,
	Running,
	Completed,
	Cancelled,
	InvalidRequest
};

UENUM(BlueprintType)
enum class EREItemOutcome : uint8
{
	Pending,
	Validated,
	Imported,
	Skipped,
	Failed,
	Cancelled
};

UENUM(BlueprintType)
enum class EREMappingState : uint8
{
	Valid,
	Missing,
	WrongType,
	Unrecorded
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREImportSource
{
	GENERATED_BODY()
	static constexpr int32 CurrentImporterVersion = 3;
	UPROPERTY(BlueprintReadOnly)
	int32 ImporterVersion = 0;
	UPROPERTY(BlueprintReadOnly)
	FString Game;
	UPROPERTY(BlueprintReadOnly)
	FString LibraryRevision;
	UPROPERTY(BlueprintReadOnly)
	FString BindingId;
	UPROPERTY(BlueprintReadOnly)
	FString Root;
	UPROPERTY(BlueprintReadOnly)
	FString Platform;
	UPROPERTY(BlueprintReadOnly)
	FString PlatformVariant;
	UPROPERTY(BlueprintReadOnly)
	FString Language;
	UPROPERTY(BlueprintReadOnly)
	FString SourcePath;
	UPROPERTY(BlueprintReadOnly)
	TMap<FString, FString> LibraryVersions;
	UPROPERTY(BlueprintReadOnly)
	TMap<FString, FString> UsedVersions;
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREImportMapping
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FString Target;
	UPROPERTY(BlueprintReadOnly)
	FString Mode;
	UPROPERTY(BlueprintReadOnly)
	EREMappingState State = EREMappingState::Unrecorded;
	UPROPERTY(BlueprintReadOnly)
	bool bNeedsRecheck = false;
	UPROPERTY(BlueprintReadOnly)
	FString ExpectedClass;
	UPROPERTY(BlueprintReadOnly)
	FREImportSource Source;
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREDependencyInfo
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FString Path;
	UPROPERTY(BlueprintReadOnly)
	bool bRequired = true;
	UPROPERTY(BlueprintReadOnly)
	bool bChecked = false;
	UPROPERTY(BlueprintReadOnly)
	bool bAvailable = false;
	UPROPERTY(BlueprintReadOnly)
	FString Reason;
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FRESourceBinding
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString LibraryId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString Game;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString Platform;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString Root;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString GameExecutable;
	UPROPERTY(BlueprintReadOnly)
	int64 ExecutableSize = 0;
	UPROPERTY(BlueprintReadOnly)
	int64 ExecutableTimestamp = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString Note;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString ImportRoot;
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREOperationRequest
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString LibraryId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FString> AssetKeys;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString BindingId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	EREImportMode Mode = EREImportMode::OriginalPath;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString ImportRoot;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString FlatTarget;
	// Optional existing Skeleton for directly selected skeletal meshes.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString MeshSkeleton;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta=(EditCondition="bReplaceExisting"))
	EREDependencyOverwritePolicy DependencyOverwritePolicy = EREDependencyOverwritePolicy::FollowMain;
	bool ShouldReplaceDependencies() const
	{
		return bReplaceExisting && DependencyOverwritePolicy == EREDependencyOverwritePolicy::FollowMain;
	}
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FREMeshImportSettings MeshOptions;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FREMaterialImportSettings MaterialOptions;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FRETextureImportSettings TextureOptions;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FREGroomImportSettings GroomOptions;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FREAnimationImportSettings AnimationOptions;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FRELocomotionImportSettings LocomotionOptions;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FREChainImportSettings ChainOptions;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FRESceneImportSettings SceneOptions;
	// Explicit animation binding; importing animations never modifies this skeleton.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString AnimationSkeleton;
	// Chain collisions and constraints use this mesh's reference pose, not a guessed skeleton.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString ChainTargetMesh;
	// ch00 locomotion uses the selected mesh and its Skeleton.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString LocomotionTargetMesh;
	// Optional Skeletal Mesh for standalone strands import; when set, also builds a Groom Binding asset.
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString GroomTargetMesh;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bReplaceExisting = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bRecheck = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bPlace = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FTransform Placement;
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREIssue
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FString Code;
	UPROPERTY(BlueprintReadOnly)
	FString Stage;
	UPROPERTY(BlueprintReadOnly)
	FString Path;
	UPROPERTY(BlueprintReadOnly)
	FString Message;
	UPROPERTY(BlueprintReadOnly)
	FString Action;
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREItemResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FString Key;
	UPROPERTY(BlueprintReadOnly)
	ERESourceState Source = ERESourceState::Unknown;
	UPROPERTY(BlueprintReadOnly)
	ERECheckState Check = ERECheckState::Unchecked;
	UPROPERTY(BlueprintReadOnly)
	EREItemOutcome Outcome = EREItemOutcome::Pending;
	UPROPERTY(BlueprintReadOnly)
	TArray<FREIssue> Issues;
	UPROPERTY(BlueprintReadOnly)
	FString MainAsset;
	UPROPERTY(BlueprintReadOnly)
	TArray<FString> Assets;
	UPROPERTY(BlueprintReadOnly)
	FString PlacementResult;
	UPROPERTY(BlueprintReadOnly)
	TArray<FREDependencyInfo> Dependencies;
	UPROPERTY(BlueprintReadOnly)
	TMap<FString, FString> UsedVersions;
};

// In-memory execution evidence for the task window. Catalog and mapping caches store item results separately.
struct FRETaskStage
{
	FText Label;
	int32 Done = 0;
	int32 Total = 0;
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FRETaskResult
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly)
	FString Id;
	UPROPERTY(BlueprintReadOnly)
	ERETaskState State = ERETaskState::Preparing;
	UPROPERTY(BlueprintReadOnly)
	float Progress = 0;
	TArray<FString> RequestPaths;
	TMap<int32, TArray<FRETaskStage>> Stages;
	int32 ActiveItem = INDEX_NONE;
	bool bCancelRequested = false;
	UPROPERTY(BlueprintReadOnly)
	FString Message;
	UPROPERTY(BlueprintReadOnly)
	TArray<FREItemResult> Items;
	UPROPERTY(BlueprintReadOnly)
	FString Phase;
	UPROPERTY(BlueprintReadOnly)
	int32 Current = 0;
	UPROPERTY(BlueprintReadOnly)
	int32 Total = 0;
};
