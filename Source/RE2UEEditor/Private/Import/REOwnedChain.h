#pragma once
#include "Operations/REValidation.h"

class USkeletalMesh;
namespace RE2UE
{
	void AttachOwnedChain(FREPreparedAsset& Chain, USkeletalMesh* Mesh, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result);
}
