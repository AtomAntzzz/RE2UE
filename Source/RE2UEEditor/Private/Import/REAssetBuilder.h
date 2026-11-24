#pragma once
#include "Operations/REValidation.h"

struct FREAssetTarget
{
	FString Package, Identity;
	UClass* Class = nullptr;
};

struct FREImportChanges
{
	TArray<UObject*> Created, Modified;
	void Cleanup(FREItemResult& Result) const;
};

namespace RE2UE
{
	bool BuildThumbnailMaterials(const TArray<FREPreparedMaterial>& MaterialData, const TArray<FREPreparedTexture>& TextureData,
	    TArray<UMaterialInterface*>& Materials, FString& Error);
	UClass* TextureClass(ERETextureShape Shape);
	UObject* ExistingAsset(const FString& Package);
	TArray<FREAssetTarget> Targets(const FREPreparedAsset& Prepared, const FREOperationRequest& Request);
	bool ImportPrepared(FREPreparedAsset& Prepared,
	    const FREOperationRequest& Request,
	    TSet<FString>& CompletedDependencies,
	    FREItemResult& Result,
	    FREImportChanges* SceneChanges = nullptr);
} // namespace RE2UE
