#pragma once
#include "CoreMinimal.h"
#include "Engine/TextureDefines.h"
#include "REModelImportSettings.generated.h"

UENUM(BlueprintType)
enum class ERENormalImportMethod : uint8
{
	PreserveSource UMETA(DisplayName="Preserve Source Normals"),
	RecomputeNormals UMETA(DisplayName="Recompute Normals"),
	RecomputeNormalsAndTangents UMETA(DisplayName="Recompute Normals and Tangents")
};

UENUM(BlueprintType)
enum class EREVertexColorOption : uint8
{
	Import UMETA(DisplayName="Import"),
	Ignore UMETA(DisplayName="Ignore")
};

UENUM(BlueprintType)
enum class ERESRGBMode : uint8
{
	Auto UMETA(DisplayName="Use Source Color Space"),
	ForceSRGB UMETA(DisplayName="Force sRGB"),
	ForceLinear UMETA(DisplayName="Force Linear")
};

UENUM(BlueprintType)
enum class ERETextureCompressionPreset : uint8
{
	AutoBC7 UMETA(DisplayName="Automatic (BC7 for LDR)"),
	DefaultDXT UMETA(DisplayName="Default (DXT)"),
	Normalmap UMETA(DisplayName="Normal Map"),
	Uncompressed UMETA(DisplayName="Uncompressed")
};

// The UI edits one choice. Operation requests and saved preferences retain both original flags.
enum class EREMeshMaterialMode : uint8
{
	Import,
	BindExisting,
	None
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREMeshImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mesh", meta=(SkipImportPreference))
	bool bImportAsStaticMesh = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mesh")
	bool bImportShadowMesh = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mesh", AdvancedDisplay)
	bool bApplyDefaultPartVisibility = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mesh", AdvancedDisplay)
	ERENormalImportMethod NormalImportMethod = ERENormalImportMethod::PreserveSource;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mesh", AdvancedDisplay)
	EREVertexColorOption VertexColorOption = EREVertexColorOption::Import;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mesh", AdvancedDisplay)
	bool bGenerateLightmapUVs = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mesh", AdvancedDisplay)
	bool bRemoveDegenerates = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Mesh", AdvancedDisplay)
	bool bUseFullPrecisionUVs = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LOD")
	bool bImportMeshLODs = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LOD", AdvancedDisplay, meta=(EditCondition="bImportMeshLODs", ClampMin="0", ToolTip="Maximum source LODs to import. Zero imports all levels."))
	int32 MaxLODCount = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="LOD", AdvancedDisplay)
	bool bAutoComputeLODScreenSize = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Physics", meta=(EditCondition="!bImportAsStaticMesh"))
	bool bImportOwnedChainPhysics = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Groom", meta=(EditCondition="!bImportAsStaticMesh"))
	bool bImportOwnedGrooms = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
	bool bImportMaterials = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material", meta=(EditCondition="!bImportMaterials", EditConditionHides, ToolTip="Bind an existing material instance when available. Missing slots use the default material."))
	bool bReuseExistingMaterialsOnly = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material", AdvancedDisplay, meta=(EditCondition="bImportMaterials", SkipImportPreference, ImportCustomWidget))
	FString ExplicitMdfPath;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material", meta=(EditCondition="bImportMaterials"))
	bool bImportTextures = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material", AdvancedDisplay, meta=(EditCondition="bImportMaterials && bImportTextures"))
	bool bUseStreamingTextures = true;

	EREMeshMaterialMode GetMaterialMode() const
	{
		if (bImportMaterials) return EREMeshMaterialMode::Import;
		return bReuseExistingMaterialsOnly ? EREMeshMaterialMode::BindExisting : EREMeshMaterialMode::None;
	}

	void SetMaterialMode(EREMeshMaterialMode Mode)
	{
		bImportMaterials = Mode == EREMeshMaterialMode::Import;
		bReuseExistingMaterialsOnly = Mode == EREMeshMaterialMode::BindExisting;
	}

	int32 LODLimit() const
	{
		return bImportMeshLODs ? (MaxLODCount > 0 ? MaxLODCount : MAX_int32) : 1;
	}
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREMaterialImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material")
	bool bImportTextures = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Material", meta=(EditCondition="bImportTextures"))
	bool bUseStreamingTextures = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Texture", AdvancedDisplay, meta=(EditCondition="bImportTextures"))
	ERETextureCompressionPreset TextureCompression = ERETextureCompressionPreset::AutoBC7;

	// Single-file selection, scoped to the displayed source definition.
	UPROPERTY(EditAnywhere, Category="Material", meta=(SkipImportPreference, ImportCustomWidget))
	TArray<FString> ExcludedSlots;
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FRETextureImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Texture")
	bool bUseStreamingTextures = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Texture")
	ERESRGBMode SRGBMode = ERESRGBMode::Auto;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Texture")
	ERETextureCompressionPreset CompressionPreset = ERETextureCompressionPreset::AutoBC7;

	UPROPERTY(EditAnywhere, Category="Texture", AdvancedDisplay)
	TEnumAsByte<TextureMipGenSettings> MipGenSettings = TMGS_FromTextureGroup;
};

USTRUCT(BlueprintType)
struct RE2UEEDITOR_API FREGroomImportSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Groom", meta=(ClampMin="0.01", ClampMax="10.0", UIMin="0.1", UIMax="4.0"))
	float WidthScale = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Groom")
	bool bMergeGroups = false;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Groom", AdvancedDisplay, meta=(ClampMin="0.01", ClampMax="1.0", UIMin="0.05", UIMax="1.0"))
	float CurveDecimation = 1.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Groom", AdvancedDisplay, meta=(ClampMin="0.01", ClampMax="1.0", UIMin="0.05", UIMax="1.0"))
	float VertexDecimation = 1.0f;
};
