#pragma once

#include "CoreMinimal.h"
#include "Misc/Paths.h"

namespace RE2UE
{
	// Registers a standalone config on first access. Keep the directory injectable for isolated cache tests.
	FString ValidationConfig(const FString& BindingId, const FString& Directory = FPaths::ProjectSavedDir() / TEXT("RE2UE"));
} // namespace RE2UE
