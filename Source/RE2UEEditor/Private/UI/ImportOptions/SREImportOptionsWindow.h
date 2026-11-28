#pragma once
#include "CoreMinimal.h"

struct FREOperationRequest;
struct FRESourceBinding;
class FREAssetLibrary;
class SWindow;

namespace RE2UE
{
bool ShowImportOptionsWindow(FREOperationRequest& Request, TSharedRef<FREAssetLibrary> Library,
    const FRESourceBinding& Binding, const TSharedPtr<SWindow>& Parent);
}
