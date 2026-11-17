#pragma once
#include "REValidation.h"
class FREMaterialResolver;
namespace RE2UE
{
	void PrepareModelParts(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding, FREMaterialResolver* Resolver, bool bSceneContext);
}
