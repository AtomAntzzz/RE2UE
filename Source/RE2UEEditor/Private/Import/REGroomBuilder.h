#pragma once
#include "CoreMinimal.h"

struct FREOperationRequest;
struct FREPreparedAsset;
class UGroomAsset;
class UMaterialInterface;

namespace RE2UE
{
	FString GroomPackage(const FREOperationRequest& Request, const FString& LogicalPath);
	FString GroomBindingPackage(const FREOperationRequest& Request, const FString& MeshLogicalPath, const FString& StrandsLogicalPath);
	bool BuildGroom(UGroomAsset& Groom, const FREPreparedAsset& Prepared, UMaterialInterface* Material);
}
