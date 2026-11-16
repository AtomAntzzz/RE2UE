#pragma once
#include "CoreMinimal.h"

class FJsonObject;
namespace RE2UE
{
	bool ReadMotionTree(TConstArrayView<uint8> Bytes, const FString& Source, TSharedPtr<FJsonObject>& Out, FString& Error);
}
