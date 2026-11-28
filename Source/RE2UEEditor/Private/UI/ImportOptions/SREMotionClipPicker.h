#pragma once

#include "CoreMinimal.h"
#include "Containers/Queue.h"
#include "RE2UETypes.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class FREAssetLibrary;

// Only lightweight identities cross from the background reader to Slate.
class SREMotionClipPicker : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SREMotionClipPicker) {}
		SLATE_ARGUMENT(TSharedPtr<const FREAssetLibrary>, Library)
		SLATE_ARGUMENT(FRESourceBinding, Binding)
		SLATE_ARGUMENT(TArray<FString>, AssetKeys)
		SLATE_ARGUMENT(FREAnimationImportSettings*, Settings)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	~SREMotionClipPicker();
	FText GetValidationError() const;
	bool HasSelectedPlayableClips() const;
	bool HasImportableOutput() const;
	void Tick(const FGeometry& AllottedGeometry, double CurrentTime, float DeltaTime) override;

private:
	struct FClipRow
	{
		FString Key;
		FString Description;
	};
	struct FContainer
	{
		FString Source;
		FString Error;
		bool bPlayer = false;
		bool bReady = false;
		bool bHasSourceData = false;
		TArray<TSharedPtr<FClipRow>> Rows;
	};
	struct FLoadedContainer
	{
		int32 Index = 0;
		bool bHasSourceData = false;
		FString Error;
		TArray<TSharedPtr<FClipRow>> Rows;
	};
	using FResults = TQueue<FLoadedContainer, EQueueMode::Spsc>;
	TSharedRef<FResults> Results = MakeShared<FResults>();
	void PublishLoaded(float DeltaTime);
	FREAnimationImportSettings* Settings;
	TSharedRef<TAtomic<bool>> Cancel = MakeShared<TAtomic<bool>>(false);
	TArray<FContainer> Containers;
	TArray<TSharedPtr<FClipRow>> Visible;
	TSharedPtr<SListView<TSharedPtr<FClipRow>>> List;
	FString Search;
	EREMotbankImportMode DisplayedMode;
	bool IsActive(const FContainer& Container) const;
	void Refresh();
	FReply SelectVisible(bool bSelected);
	FText Status() const;
	TSharedRef<ITableRow> BuildRow(TSharedPtr<FClipRow> Row, const TSharedRef<STableViewBase>& Table);
};
