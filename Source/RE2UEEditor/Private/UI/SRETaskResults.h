#pragma once

#include "RE2UETypes.h"
#include "Widgets/SCompoundWidget.h"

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

private:
	friend class FRETaskResultsTest;
	EActiveTimerReturnType Refresh(double CurrentTime, float DeltaTime);
	void UpdateLog(const FRETaskResult& Task);
	FGetRETaskResult GetTask;
	bool bValidate = true;
	bool bLogDirty = true;
	int32 LastCurrent = INDEX_NONE;
	ERETaskState LastState = ERETaskState::InvalidRequest;
	TSharedPtr<class STextBlock> CountTexts[6];
	TSharedPtr<class STextBlock> Message;
	TSharedPtr<class SProgressBar> Progress;
	TSharedPtr<class SExpandableArea> LogArea;
	TSharedPtr<class SMultiLineEditableTextBox> LogText;
	TSharedPtr<class SButton> CancelButton;
};
