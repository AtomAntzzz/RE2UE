#pragma once

#include "Operations/REValidation.h"
#include "Engine/EngineTypes.h"

class UMaterialInstanceConstant;
class UMaterialInterface;

namespace RE2UE
{
	struct FREMaterialRoute
	{
		FString Parent;
		TMap<FName, bool> Switches;
		EBlendMode BlendMode = BLEND_Opaque;
		bool bTwoSided = false;
		float ClipValue = .5f;
		FString Name() const;
	};

	FREMaterialRoute DescribeMaterialRoute(const FREPreparedMaterial& Material);
	FString MaterialRoutePackage(const FREOperationRequest& Request, const FREMaterialRoute& Route);
	bool IsMaterialRouteScalar(FName Name);
	bool IsMaterialRouteVector(FName Name);
	void ApplyMaterialRoute(UMaterialInstanceConstant* Instance, UMaterialInterface* Parent, const FREMaterialRoute& Route);
}
