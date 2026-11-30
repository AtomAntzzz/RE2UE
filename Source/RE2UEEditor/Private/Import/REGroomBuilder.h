#pragma once
#include "CoreMinimal.h"
#include "REModelImportSettings.h"

struct FREOperationRequest;
struct FREPreparedAsset;
class UGroomAsset;
class UMaterialInterface;

namespace RE2UE
{
	FString GroomPackage(const FREOperationRequest& Request, const FString& LogicalPath);
	FString GroomBindingPackage(const FREOperationRequest& Request, const FString& MeshLogicalPath, const FString& StrandsLogicalPath);
	FString StandaloneGroomBindingPackage(const FREOperationRequest& Request, const FString& StrandsLogicalPath, const FString& TargetMeshPath);
	bool BuildGroom(UGroomAsset& Groom, const FREPreparedAsset& Prepared, UMaterialInterface* Material = nullptr, const FREGroomImportSettings& Settings = FREGroomImportSettings());
}
