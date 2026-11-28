#pragma once
#include "CoreMinimal.h"
#include "Formats/REFormats.h"

class FREAssetLibrary;
class IPropertyHandle;
class SWidget;
struct FREAssetEntry;
struct FRESourceBinding;

namespace RE2UE
{
	TSharedRef<SWidget> MakeMaterialSlotPicker(const FString& Source, TSharedRef<IPropertyHandle> ExcludedSlots);
	TSharedRef<SWidget> MakeMdfPicker(const FREAssetLibrary& Library, const FREAssetEntry& Mesh, const FRESourceBinding& Binding, TSharedRef<IPropertyHandle> PathHandle);
}
