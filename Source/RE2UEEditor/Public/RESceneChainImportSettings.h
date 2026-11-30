#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "RESceneChainImportSettings.generated.h"

USTRUCT(BlueprintType)
struct FREImportIndexSelection
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadWrite, Category = "Selection")
	TSet<int32> ExcludedIndices;
};

UENUM(BlueprintType)
enum class EREChainSimulationSpace : uint8
{
	WorldSpace UMETA(DisplayName="World Space"),
	ComponentSpace UMETA(DisplayName="Component Space"),
	BaseBoneSpace UMETA(DisplayName="Base Bone Space")
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREChainImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Target")
	bool bAssignToTargetMesh = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Post Process AnimBP")
	bool bGeneratePostProcessAnimBP = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Post Process AnimBP", meta = (EditCondition = "bGeneratePostProcessAnimBP"))
	EREChainSimulationSpace SimulationSpace = EREChainSimulationSpace::WorldSpace;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Post Process AnimBP", meta = (EditCondition = "bGeneratePostProcessAnimBP && SimulationSpace == EREChainSimulationSpace::BaseBoneSpace", EditConditionHides, SkipImportPreference))
	FName BaseBone;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "Post Process AnimBP", meta = (EditCondition = "bGeneratePostProcessAnimBP"))
	bool bEnableWorldGeometry = false;

	/** Use the source chain's gravity when a single vector represents the chain. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "Post Process AnimBP", meta = (EditCondition = "bGeneratePostProcessAnimBP"))
	bool bOverrideWorldGravity = true;

	UPROPERTY(Transient, BlueprintReadWrite, Category = "Selection", meta = (SkipImportPreference))
	TMap<FString, FREImportIndexSelection> GroupSelections;
};

UENUM(BlueprintType)
enum class ERESceneMeshCollisionMode : uint8
{
	NoCollision UMETA(DisplayName="No Collision"),
	QueryAndPhysics UMETA(DisplayName="Query and Physics")
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FRESceneImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scene")
	bool bExpandNestedScenes = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scene")
	bool bImportMeshes = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Scene")
	bool bImportLights = true;

	/** Relative content folder for scene mesh dependencies. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "Scene", meta = (EditCondition = "bImportMeshes"))
	FString SceneAssetsSubfolder = TEXT("SceneAssets");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "Scene", meta = (EditCondition = "bImportMeshes"))
	bool bImportMeshMaterials = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "Scene", meta = (EditCondition = "bImportMeshes"))
	bool bImportMeshLODs = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "Scene", meta = (EditCondition = "bImportMeshes && bImportMeshMaterials"))
	bool bUseStreamingTextures = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "Scene", meta = (EditCondition = "bImportMeshes"))
	bool bImportGrooms = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Components", meta = (EditCondition = "bImportLights"))
	TEnumAsByte<EComponentMobility::Type> LightMobility = EComponentMobility::Movable;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, AdvancedDisplay, Category = "Components", meta = (EditCondition = "bImportMeshes"))
	ERESceneMeshCollisionMode MeshCollisionMode = ERESceneMeshCollisionMode::NoCollision;

	UPROPERTY(Transient, BlueprintReadWrite, Category = "Selection", meta = (SkipImportPreference))
	TMap<FString, FREImportIndexSelection> NodeSelections;

	bool IsValidAssetsSubfolder() const;
};
