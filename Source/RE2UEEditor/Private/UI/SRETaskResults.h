#pragma once

#include "RE2UETypes.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

DECLARE_DELEGATE_RetVal(const FRETaskResult&, FGetRETaskResult);

class SRETaskResults : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRETaskResults) : _Validate(true) {}
		SLATE_ARGUMENT(FText, Header)
		SLATE_ARGUMENT(bool, Validate)
		SLATE_EVENT(FGetRETaskResult, OnGetTask)
		SLATE_EVENT(FSimpleDelegate, OnCancel)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args);
	void PaintStage();

private:
	friend class FRETaskResultsTest;
	friend class FRETaskResultsCaptureCommand;
	using FRowIndex = TSharedPtr<int32>;
	TSharedRef<ITableRow> MakeRow(FRowIndex Index, const TSharedRef<STableViewBase>& Owner);
	FText RowStatus(int32 Index) const;
	FText Details(int32 Index) const;
	EActiveTimerReturnType Refresh(double CurrentTime, float DeltaTime);
	FGetRETaskResult GetTask;
	bool bValidate = true;
	bool bExpandFirstActive = true;
	double LastPaint = 0;
	TArray<FRowIndex> Rows;
	TSet<int32> Expanded;
	TSharedPtr<SListView<FRowIndex>> List;
	TSharedPtr<class STextBlock> ProcessedText, Message;
	TSharedPtr<class SProgressBar> Progress;
	TSharedPtr<class SButton> CancelButton;
};
