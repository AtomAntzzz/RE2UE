#pragma once
#include "REValidation.h"

namespace RE2UE
{
	inline FString SceneMeshIdentity(const FRESceneMesh& Reference)
	{
		return Reference.Mesh + TEXT("|") + Reference.Material;
	}
	FREOperationRequest SceneDependencyRequest(const FREOperationRequest& Request);
	void PrepareSceneDependencies(FREPreparedAsset& Prepared, const FREAssetLibrary& Library, const FRESourceBinding& Binding, bool bDecode, FREMaterialResolver* Resolver);
} // namespace RE2UE
