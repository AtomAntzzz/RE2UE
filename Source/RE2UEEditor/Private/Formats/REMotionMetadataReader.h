#pragma once
#include "CoreMinimal.h"

class FJsonObject;

namespace RE2UE
{
	// Structural source data only; expressions and joint rules are never evaluated.
	// HeaderOffset permits MOTFSM's UVAR header whose pointers use the BHVT origin.
	bool ReadMotionUserVariables(TConstArrayView<uint8> Bytes, const FString& Source, TSharedPtr<FJsonObject>& Out, FString& Error, uint64 HeaderOffset = 0);
	bool ReadMotionJointMap(TConstArrayView<uint8> Bytes, const FString& Source, TSharedPtr<FJsonObject>& Out, FString& Error);
} // namespace RE2UE
