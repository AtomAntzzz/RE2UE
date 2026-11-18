#pragma once
#include "Operations/REValidation.h"

struct FREAssetTarget
{
	FString Package, Identity;
	UClass* Class = nullptr;
};

namespace RE2UE
{
	UClass* TextureClass(ERETextureShape Shape);
	UObject* ExistingAsset(const FString& Package);
	TArray<FREAssetTarget> Targets(const FREPreparedAsset& Prepared, const FREOperationRequest& Request);
	bool ImportPrepared(FREPreparedAsset& Prepared,
	    const FREOperationRequest& Request,
	    TSet<FString>& CompletedDependencies,
	    FREItemResult& Result);
} // namespace RE2UE
