#pragma once
#include "CoreMinimal.h"
#include "Formats/REFormats.h"

class FREAssetLibrary;
class IPropertyHandle;
class SWidget;
class UREImportDialogModel;
struct FREAssetEntry;
struct FRESourceBinding;

namespace RE2UE
{
	TSharedRef<SWidget> MakeMeshMaterialModePicker(TWeakObjectPtr<UREImportDialogModel> Model, FSimpleDelegate OnChanged);
	TSharedRef<SWidget> MakeMaterialSlotPicker(const FString& Source, TWeakObjectPtr<UREImportDialogModel> Model);
	TSharedRef<SWidget> MakeMdfPicker(TSharedRef<const FREAssetLibrary> Library, const FREAssetEntry& Mesh, const FRESourceBinding& Binding, TSharedRef<IPropertyHandle> PathHandle);
}
