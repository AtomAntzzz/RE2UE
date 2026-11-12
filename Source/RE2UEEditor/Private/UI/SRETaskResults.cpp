#include "SRETaskResults.h"
#include "Styling/AppStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

// clang-format off
void SRETaskResults::Construct(const FArguments& Args)
{
	GetTask = Args._OnGetTask;
	bValidate = Args._Validate;
	const FText Labels[] = {
		bValidate ? NSLOCTEXT("RE2UE", "TaskReadyToImport", "Ready to Import") : NSLOCTEXT("RE2UE", "OutcomeImported", "Imported"),
		NSLOCTEXT("RE2UE", "OutcomeSkipped", "Skipped"),
		NSLOCTEXT("RE2UE", "TaskWarnings", "Warnings"),
		NSLOCTEXT("RE2UE", "OutcomeFailed", "Failed"),
		NSLOCTEXT("RE2UE", "OutcomePending", "Pending"),
		NSLOCTEXT("RE2UE", "OutcomeCancelled", "Cancelled")
	};
	const FName Icons[] = {
		bValidate ? TEXT("SourceControl.StatusIcon.On") : TEXT("Perforce.CheckedOut"),
		TEXT("Icons.Next"), TEXT("Icons.WarningWithColor"), TEXT("Perforce.MarkedForDelete"),
		TEXT("SourceControl.StatusIcon.Unknown"), TEXT("Icons.XCircle")
	};
	auto Summary = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(24, 12));
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Labels); ++Index)
	{
		Summary->AddSlot()
		[
			SNew(SVerticalBox)
			.Visibility(bValidate && Index == 1 ? EVisibility::Collapsed : EVisibility::Visible)
			.ToolTipText(Index == 2
				? NSLOCTEXT("RE2UE", "TaskWarningsHelp", "Assets with warnings that can still be imported. These are also included in the successful asset counts.")
				: FText::Format(NSLOCTEXT("RE2UE", "TaskCountHelp", "{0}: assets / total assets in this task"), Labels[Index]))
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock).Text(Labels[Index])
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 6, 0)
				[
					SNew(SImage).Image(FAppStyle::GetBrush(Icons[Index])).DesiredSizeOverride(FVector2D(16))
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SAssignNew(CountTexts[Index], STextBlock).Font(FAppStyle::GetFontStyle("BoldFont"))
				]
			]
		];
	}
	ChildSlot
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush("Brushes.Panel")).Padding(16)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)
			[
				SNew(STextBlock).Text(Args._Header).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 16)[Summary]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)[SAssignNew(Progress, SProgressBar)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
			[
				SAssignNew(Message, STextBlock).AutoWrapText(true)
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SAssignNew(LogArea, SExpandableArea)
				.BorderImage(FAppStyle::GetBrush("NoBorder"))
				.InitiallyCollapsed(true)
				.OnAreaExpansionChanged_Lambda([this](bool bExpanded)
				{
					if (bExpanded && bLogDirty) UpdateLog(GetTask.Execute());
				})
				.HeaderContent()
				[
					SNew(STextBlock).Text(bValidate
						? NSLOCTEXT("RE2UE", "ValidationLog", "Validation Log")
						: NSLOCTEXT("RE2UE", "ImportLog", "Import Log"))
				]
				.BodyContent()
				[
					SNew(SBorder).BorderImage(FAppStyle::GetBrush("Brushes.Recessed")).Padding(0)
					[
						SNew(SBox).HeightOverride(250)
						[
							SAssignNew(LogText, SMultiLineEditableTextBox).IsReadOnly(true)
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 16, 0, 0)
			[
				SAssignNew(CancelButton, SButton)
				.Text(NSLOCTEXT("RE2UE", "CancelRemainingItems", "Cancel remaining items"))
				.OnClicked_Lambda([Cancel = Args._OnCancel]
				{
					Cancel.Execute();
					return FReply::Handled();
				})
			]
		]
	];
	if (Refresh(0, 0) == EActiveTimerReturnType::Continue)
	{
		RegisterActiveTimer(0.25f, FWidgetActiveTimerDelegate::CreateSP(this, &SRETaskResults::Refresh));
	}
}
// clang-format on

EActiveTimerReturnType SRETaskResults::Refresh(double, float)
{
	const FRETaskResult& Task = GetTask.Execute();
	const bool bRunning = Task.State == ERETaskState::Preparing || Task.State == ERETaskState::Running;
	Progress->SetPercent(Task.Progress);
	Message->SetText(FText::FromString(Task.Message));
	CancelButton->SetEnabled(bRunning);
	if (LastCurrent != Task.Current || LastState != Task.State)
	{
		int32 Counts[6] = {};
		Counts[4] = Task.Total;
		for (const FREItemResult& Item : Task.Items)
		{
			Counts[0] += Item.Outcome == (bValidate ? EREItemOutcome::Validated : EREItemOutcome::Imported);
			Counts[1] += Item.Outcome == EREItemOutcome::Skipped;
			const bool bSuccessful = Item.Outcome == EREItemOutcome::Validated || Item.Outcome == EREItemOutcome::Imported || Item.Outcome == EREItemOutcome::Skipped;
			Counts[2] += bSuccessful && (Item.Check == ERECheckState::Warning || !Item.Issues.IsEmpty());
			Counts[3] += Item.Outcome == EREItemOutcome::Failed;
			Counts[4] -= Item.Outcome != EREItemOutcome::Pending && (bValidate || Item.Outcome != EREItemOutcome::Validated);
			Counts[5] += Item.Outcome == EREItemOutcome::Cancelled;
		}
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Counts); ++Index)
		{
			CountTexts[Index]->SetText(FText::Format(NSLOCTEXT("RE2UE", "TaskFraction", "{0} / {1}"), FText::AsNumber(Counts[Index]), FText::AsNumber(Task.Total)));
		}
		LastCurrent = Task.Current;
		LastState = Task.State;
		bLogDirty = true;
		if (LogArea->IsExpanded()) UpdateLog(Task);
	}
	return bRunning ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
}

void SRETaskResults::UpdateLog(const FRETaskResult& Task)
{
	const FText Outcomes[] = {
		NSLOCTEXT("RE2UE", "OutcomePending", "Pending"), NSLOCTEXT("RE2UE", "OutcomeValidated", "Validated"),
		NSLOCTEXT("RE2UE", "OutcomeImported", "Imported"), NSLOCTEXT("RE2UE", "OutcomeSkipped", "Skipped"),
		NSLOCTEXT("RE2UE", "OutcomeFailed", "Failed"), NSLOCTEXT("RE2UE", "OutcomeCancelled", "Cancelled")
	};
	FString Text;
	for (const FREItemResult& Item : Task.Items)
	{
		Text += Item.Key + TEXT("\n") + Outcomes[int32(Item.Outcome)].ToString() + TEXT(" ") + Item.MainAsset + TEXT("\n");
		for (const FREIssue& Issue : Item.Issues)
		{
			Text += Issue.Code + TEXT(" / ") + Issue.Stage + TEXT("\n") + Issue.Path + TEXT("\n") + Issue.Message + TEXT("\n") + Issue.Action + TEXT("\n");
		}
		for (const FString& Path : Item.Assets) Text += TEXT("  ") + Path + TEXT("\n");
		for (const FREDependencyInfo& Dependency : Item.Dependencies)
		{
			Text += FText::Format(NSLOCTEXT("RE2UE", "TaskDependencyLine", "{0} · {1} · {2}\n  {3}\n"),
				Dependency.bRequired ? NSLOCTEXT("RE2UE", "TaskDependencyRequired", "Required") : NSLOCTEXT("RE2UE", "TaskDependencyOptional", "Optional"),
				!Dependency.bChecked ? NSLOCTEXT("RE2UE", "TaskDependencyNotChecked", "Not checked")
					: (Dependency.bAvailable ? NSLOCTEXT("RE2UE", "TaskDependencyFound", "Found") : NSLOCTEXT("RE2UE", "TaskDependencyMissing", "Missing")),
				FText::FromString(Dependency.Path), FText::FromString(Dependency.Reason)).ToString();
		}
		Text += Item.PlacementResult + TEXT("\n\n");
	}
	LogText->SetText(FText::FromString(Text));
	bLogDirty = false;
}
