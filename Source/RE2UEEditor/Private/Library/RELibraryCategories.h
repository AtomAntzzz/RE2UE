#pragma once
#include "CoreMinimal.h"

namespace RE2UE
{
	// Empty when the existing category should be used.
	FString InferLibraryCategory(const FString& Game, const FString& SourcePath, const FString& Type, const FString& Category);
}
