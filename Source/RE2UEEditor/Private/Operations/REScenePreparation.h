#pragma once
#include "REValidation.h"

namespace RE2UE
{
	inline FString SceneMeshIdentity(const FRESceneMesh& Reference)
	{
		return Reference.Mesh + TEXT("|") + Reference.Material;
	}
	FREOperationRequest SceneDependencyRequest(const FREOperationRequest& Request);
	void ExpandNestedScenes(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding);
	void PrepareSceneDependencies(FREPreparedAsset& Prepared, const FREAssetLibrary& Library, const FRESourceBinding& Binding, FREMaterialResolver* Resolver);
} // namespace RE2UE
