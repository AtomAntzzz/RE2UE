#pragma once
#include "CoreMinimal.h"

struct FREAssetEntry;
class FREAssetLibrary;
struct FRESourceBinding;
struct FRELibraryWork;

namespace RE2UE
{
	bool RenderSourceThumbnail(const FREAssetLibrary& Library, const FREAssetEntry& Entry, const FRESourceBinding& Binding, const FString& NativeFile,
	    const FRELibraryWork& Work, TArray<FColor>& Pixels, FString& Error);
}
