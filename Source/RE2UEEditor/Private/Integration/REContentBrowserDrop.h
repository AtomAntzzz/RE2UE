#pragma once
#include "CoreMinimal.h"
#include "DragAndDrop/DecoratedDragDropOp.h"
#include "ContentBrowserDelegates.h"

class FREAssetDragDropOp : public FDecoratedDragDropOp
{
public:
	DRAG_DROP_OPERATOR_TYPE(FREAssetDragDropOp, FDecoratedDragDropOp)
	int32 AssetCount = 0;
	bool bCanPlaceInLevel = false;
	FString ImportRoot;
	TFunction<void(bool, const FString&)> Import;
	TFunction<void(const FTransform&)> PlaceInLevel;
	virtual void OnDragged(const FDragDropEvent& DragDropEvent) override;
	virtual void OnDrop(bool bDropWasHandled, const FPointerEvent& MouseEvent) override;
	static TSharedRef<FREAssetDragDropOp> New(
	    int32 Count,
	    const FString& Root,
	    TFunction<void(bool, const FString&)> Callback,
	    bool bCanPlace = false,
	    TFunction<void(const FTransform&)> PlaceCallback = nullptr);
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
