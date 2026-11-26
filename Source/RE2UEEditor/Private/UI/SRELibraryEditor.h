#pragma once

#include "Async/Future.h"
#include "Library/RELibraryWorkspace.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class SRELibraryEditor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRELibraryEditor) {}
		SLATE_ARGUMENT(TSharedPtr<FREAssetLibrary>, Library)
		SLATE_EVENT(FSimpleDelegate, OnSaved)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override;

private:
	friend class FRELibraryEditorSaveTest;
	enum class EOperation : uint8 { Idle, Open, Save, Package, Diff };
	struct FResult
	{
		bool bSucceeded = false;
		int32 Changed = 0;
		FString Error;
	};
	TSharedPtr<FRELibraryWorkspace, ESPMode::ThreadSafe> Workspace;
	TArray<TSharedPtr<FREAssetEntry>> VisibleEntries;
	TSharedPtr<SListView<TSharedPtr<FREAssetEntry>>> EntryList;
	TArray<TSharedPtr<FString>> WarningItems;
	TSharedPtr<SListView<TSharedPtr<FString>>> WarningList;
	TFuture<FResult> Future;
	FSimpleDelegate Saved;
	FString Search, OutputPath;
	FText Status;
	int32 TotalEntries = 0;
	EOperation Operation = EOperation::Idle;
	bool bReady = false, bDirty = false, bWindowHooked = false, bCloseRequested = false;

	bool CanEdit() const;
	void RefreshEntries();
	void MarkEdited();
	FReply Start(EOperation Requested);
	TSharedRef<ITableRow> MakeEntry(TSharedPtr<FREAssetEntry> Entry, const TSharedRef<STableViewBase>& Owner);
};
