#pragma once
#include "REAssetBuilder.h"

namespace RE2UE
{
	TArray<FREAssetTarget> MotfsmTargets(const FREPreparedAsset& Prepared, const FREOperationRequest& Request);
	bool ImportMotfsm(FREPreparedAsset& Prepared, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result);
} // namespace RE2UE
