#pragma once
#include "CoreMinimal.h"

struct FREMotionBankEntry
{
	FString Path;
	// Preserve raw identity/attribute words; runtime selection semantics are not applied.
	uint64 Identity = 0;
	uint64 Attributes = 0;
	FString RawPath;
};

struct FREMotionBank
{
	FString UserVariables, JointMap;
	FString RawUserVariables, RawJointMap;
	TArray<FREMotionBankEntry> Entries;
	uint32 Version = 0;
};

namespace RE2UE
{
	bool ReadMotbank(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionBank& Out, FString& Error);
}
