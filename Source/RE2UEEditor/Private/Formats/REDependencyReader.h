#pragma once

#include "CoreMinimal.h"

namespace RE2UE
{
	// Read dependency metadata without decoding geometry or opening streaming files.
	// Outputs are replaced only on success; failures include the source and field.
	bool ReadMeshMaterialNames(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FString>& Names, FString& Error);
	bool ReadResourceReferences(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FString>& References, FString& Error);
} // namespace RE2UE
