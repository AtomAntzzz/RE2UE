#pragma once
#include "Operations/REValidation.h"
#include "UObject/StrongObjectPtr.h"

class UMaterialInstanceConstant;

struct FREAssetTarget
{
	FString Package, Identity;
	UClass* Class = nullptr;
	bool bDependency = false;
	bool bOptionalGroom = false;
};

struct FREImportChanges
{
	TArray<UObject*> Created, Modified;
	void Cleanup(FREItemResult& Result) const;
};

namespace RE2UE
{
	bool BuildThumbnailMaterials(TArray<FREPreparedMaterial>& MaterialData, const TArray<FREPreparedTexture>& TextureData,
	    TMap<FString, TStrongObjectPtr<UMaterialInstanceConstant>>& Routes, TArray<UMaterialInterface*>& Materials, FString& Error);
	UClass* TextureClass(ERETextureShape Shape);
	UObject* ExistingAsset(const FString& Package);
	TArray<FREAssetTarget> Targets(const FREPreparedAsset& Prepared, const FREOperationRequest& Request);
	bool ImportPrepared(FREPreparedAsset& Prepared,
	    const FREOperationRequest& Request,
	    TSet<FString>& CompletedDependencies,
	    FREItemResult& Result,
	    FREImportChanges* SceneChanges = nullptr,
	    TFunctionRef<void(FText, int32, int32)> Progress = [](FText, int32, int32) {});
} // namespace RE2UE
