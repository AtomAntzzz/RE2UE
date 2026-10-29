#pragma once
#include "CoreMinimal.h"
#include "DragAndDrop/DecoratedDragDropOp.h"
#include "ContentBrowserDelegates.h"

class FREAssetDragDropOp : public FDecoratedDragDropOp
{
public:
    DRAG_DROP_OPERATOR_TYPE(FREAssetDragDropOp, FDecoratedDragDropOp)
    FString ImportRoot;
    bool bOverride=false;
    TFunction<void(bool, const FString&)> Import;
    static TSharedRef<FREAssetDragDropOp> New(int32 Count, const FString& Root, TFunction<void(bool, const FString&)> Callback);
};

class FREContentBrowserDrop
{
    FDelegateHandle DropHandle;
    bool OnDrop(const FAssetViewDragAndDropExtender::FPayload& Payload);
public:
    void Register();
    void Unregister();
    static bool CanAccept(const TSharedPtr<FDragDropOperation>& Operation, TConstArrayView<FName> Paths);
};
