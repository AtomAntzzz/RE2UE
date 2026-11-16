#pragma once
#include "CoreMinimal.h"
struct FREPreparedAsset;
class FJsonObject;
namespace RE2UE
{
	bool HasMotionSourceData(const FREPreparedAsset& Prepared);
	TSharedRef<FJsonObject> MotionSourceData(const FREPreparedAsset& Prepared);
} // namespace RE2UE
