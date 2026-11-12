#pragma once
#include "Operations/REValidation.h"

namespace RE2UE
{
	bool ImportScene(FREPreparedAsset& Prepared, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result);
}
