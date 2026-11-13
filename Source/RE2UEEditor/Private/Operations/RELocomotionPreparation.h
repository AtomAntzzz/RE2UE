#pragma once
#include "REValidation.h"

namespace RE2UE
{
	bool IsCh00Locomotion(const FString& LogicalPath);
	void PrepareLocomotion(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding);
} // namespace RE2UE
