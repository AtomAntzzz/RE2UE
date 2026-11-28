#pragma once

#include "CoreMinimal.h"
#include "Animation/Skeleton.h"
#include "Containers/Queue.h"
#include "Formats/REMotlistReader.h"
#include "RE2UETypes.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class FREAssetLibrary;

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
	void SetTargetSkeleton(USkeleton* Skeleton);
	void RefreshSelection();
	FText GetValidationError() const;
	bool HasSelectedPlayableClips() const;
	FText SelectionSummary() const;
	void Tick(const FGeometry& AllottedGeometry, double CurrentTime, float DeltaTime) override;

private:
	struct FClipRow
	{
		FString Key, SourceDetails;
		FREMotionClip Binding;
		FText Compatibility, BindingDetail;
		bool bCompatible = false;
	};
	class SClipTableRow;
	struct FContainer
	{
		FString Source, Error;
		bool bPlayer = false;
		bool bReady = false;
		bool bHasSourceData = false;
		int32 CheckedRows = 0;
		int32 Selected = 0;
		int32 SelectedCompatible = 0;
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
	FREAnimationImportSettings* Settings;
	TStrongObjectPtr<USkeleton> TargetSkeleton;
	TSharedRef<TAtomic<bool>> Cancel = MakeShared<TAtomic<bool>>(false);
	TArray<FContainer> Containers;
	TArray<TSharedPtr<FClipRow>> Visible;
	TSharedPtr<SListView<TSharedPtr<FClipRow>>> List;
	FString Search;
	EREMotbankImportMode DisplayedMode;
	bool IsActive(const FContainer& Container) const;
	void Refresh();
	void PublishLoaded(float DeltaTime);
	FReply SelectVisible(bool bSelected);
	TSharedRef<ITableRow> BuildRow(TSharedPtr<FClipRow> Row, const TSharedRef<STableViewBase>& Table);
};
