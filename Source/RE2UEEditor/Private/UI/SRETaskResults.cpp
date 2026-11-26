#include "SRETaskResults.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

static bool IsTaskFinishedItem(EREItemOutcome Outcome, bool bValidate)
{
	return Outcome != EREItemOutcome::Pending && (Outcome != EREItemOutcome::Validated || bValidate);
}

static int32 CountWarnings(const FREItemResult& Item)
{
	if (Item.Check != ERECheckState::Warning || Item.Outcome == EREItemOutcome::Cancelled)
	{
		return 0;
	}
	int32 Count = 0;
	for (const FREIssue& Issue : Item.Issues)
	{
		// These entries record an import decision or cache recheck, including in older cached results.
		if (Issue.Code != TEXT("KeptExisting") && Issue.Code != TEXT("ModelPartsContextChecked"))
		{
			++Count;
		}
	}
	return Count;
}

// clang-format off
void SRETaskResults::Construct(const FArguments& Args)
{
	GetTask = Args._OnGetTask;
	bValidate = Args._Validate;
	for (int32 I = 0; I < GetTask.Execute().Items.Num(); ++I)
	{
		Rows.Add(MakeShared<int32>(I));
	}
	if (GetTask.Execute().ActiveItem != INDEX_NONE)
	{
		Expanded.Add(GetTask.Execute().ActiveItem);
		bExpandFirstActive = false;
	}
	ChildSlot
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush("Brushes.Panel")).Padding(16)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)
				[
					SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont"))
					.Text(bValidate ? NSLOCTEXT("RE2UE", "Validate", "Validate") : NSLOCTEXT("RE2UE", "TaskImportToProject", "Import to Project"))
				]
				+ SHorizontalBox::Slot().AutoWidth()[SAssignNew(ProcessedText, STextBlock)]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0,8)[SAssignNew(Progress, SProgressBar)]
			+ SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[SAssignNew(Message, STextBlock).AutoWrapText(true)]
			+ SVerticalBox::Slot().FillContentHeight(0.f, 1.f)
			[
				SAssignNew(List, SListView<FRowIndex>)
				.ListItemsSource(&Rows).SelectionMode(ESelectionMode::None)
				.OnGenerateRow(this, &SRETaskResults::MakeRow)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0,12,0,0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().VAlign(VAlign_Center).Padding(0,0,10,0)
				[SNew(STextBlock).Text(Args._Header).AutoWrapText(true)]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
				[
					SAssignNew(CancelButton, SButton)
					.Text(NSLOCTEXT("RE2UE", "CancelRemainingItems", "Cancel remaining items"))
					.OnClicked_Lambda([this, Cancel = Args._OnCancel]
					{
						Cancel.Execute();
						Refresh(0,0);
						return FReply::Handled();
					})
				]
			]
		]
	];
	if (Refresh(0, 0) == EActiveTimerReturnType::Continue)
	{
		RegisterActiveTimer(0.25f, FWidgetActiveTimerDelegate::CreateSP(this, &SRETaskResults::Refresh));
	}
}

TSharedRef<ITableRow> SRETaskResults::MakeRow(FRowIndex Index, const TSharedRef<STableViewBase>& Owner)
{
	const int32 I = *Index;
	const FRETaskResult& Task = GetTask.Execute();
	const FString& Path = Task.RequestPaths.IsValidIndex(I) ? Task.RequestPaths[I] : Task.Items[I].Key;
	return SNew(STableRow<FRowIndex>, Owner)
	[
		SNew(SExpandableArea).InitiallyCollapsed(!Expanded.Contains(I)).AreaTitlePadding(FMargin(8,7))
		.OnAreaExpansionChanged_Lambda([this,I](bool bOpen)
		{
			bExpandFirstActive = false;
			if (bOpen) Expanded.Add(I);
			else Expanded.Remove(I);
		})
		.HeaderContent()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().VAlign(VAlign_Center)
			[
				SNew(STextBlock).Text(FText::FromString(FPaths::GetCleanFilename(Path))).ToolTipText(FText::FromString(Path))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(8,0)
			[
				SNew(STextBlock).Text_Lambda([this,I]{ return RowStatus(I); })
				.ColorAndOpacity_Lambda([this,I]() -> FSlateColor
				{
					const auto& Task = GetTask.Execute();
					const auto& Item = Task.Items[I];
					if (Item.Outcome == EREItemOutcome::Failed) return FStyleColors::Error;
					if (CountWarnings(Item) > 0) return FStyleColors::Warning;
					if (I == Task.ActiveItem) return FStyleColors::AccentBlue;
					if (Item.Outcome == EREItemOutcome::Imported || Item.Outcome == EREItemOutcome::Validated) return FStyleColors::Success;
					return FSlateColor::UseSubduedForeground();
				})
			]
		]
		.BodyContent()
		[
			SNew(SBorder).BorderImage(FAppStyle::GetBrush("Brushes.Recessed")).Padding(FMargin(20,8))
			[
				SNew(STextBlock).AutoWrapText(true)
				.Text_Lambda([this,I]{ return Expanded.Contains(I) ? Details(I) : FText::GetEmpty(); })
			]
		]
	];
}
// clang-format on

FText SRETaskResults::RowStatus(int32 I) const
{
	const auto& Task = GetTask.Execute();
	const auto& Item = Task.Items[I];
	if (I == Task.ActiveItem)
	{
		const auto* Stages = Task.Stages.Find(I);
		return Stages && !Stages->IsEmpty() ? Stages->Last().Label : NSLOCTEXT("RE2UE", "TaskStagePrepare", "Check source and dependencies");
	}
	const FText Outcomes[] = {NSLOCTEXT("RE2UE", "OutcomePending", "Pending"), NSLOCTEXT("RE2UE", "OutcomeValidated", "Validated"),
		NSLOCTEXT("RE2UE", "OutcomeImported", "Imported"), NSLOCTEXT("RE2UE", "OutcomeSkipped", "Skipped"),
		NSLOCTEXT("RE2UE", "OutcomeFailed", "Failed"), NSLOCTEXT("RE2UE", "OutcomeCancelled", "Cancelled")};
	FText Status = Outcomes[static_cast<int32>(Item.Outcome)];
	if (!bValidate && (Item.Outcome == EREItemOutcome::Validated ||
		(Item.Outcome == EREItemOutcome::Pending && Task.Stages.Contains(I) &&
			(Item.Check == ERECheckState::Passed || Item.Check == ERECheckState::Warning))))
	{
		Status = NSLOCTEXT("RE2UE", "TaskReadyToImport", "Ready to Import");
	}
	const int32 Warnings = CountWarnings(Item);
	if (Warnings > 0)
	{
		Status = FText::Format(NSLOCTEXT("RE2UE", "TaskRowWarnings", "{0} · {1} {1}|plural(one=warning,other=warnings)"), Status, Warnings);
	}
	return Status;
}

FText SRETaskResults::Details(int32 I) const
{
	const auto& Task = GetTask.Execute();
	const auto& Item = Task.Items[I];
	TArray<FString> Lines;
	Lines.Add(Task.RequestPaths.IsValidIndex(I) ? Task.RequestPaths[I] : Item.Key);
	if (const auto* Stages = Task.Stages.Find(I))
	{
		for (const auto& Stage : *Stages)
		{
			Lines.Add(FText::Format(NSLOCTEXT("RE2UE", "TaskStageCount", "{0}   {1} / {2}"), Stage.Label, Stage.Done, Stage.Total).ToString());
		}
	}
	for (const auto& D : Item.Dependencies)
	{
		Lines.Add(FText::Format(NSLOCTEXT("RE2UE", "TaskDependencyLine", "{0} · {1} · {2}\n  {3}\n"),
			D.bRequired ? NSLOCTEXT("RE2UE", "TaskDependencyRequired", "Required") : NSLOCTEXT("RE2UE", "TaskDependencyOptional", "Optional"),
			!D.bChecked ? NSLOCTEXT("RE2UE", "TaskDependencyNotChecked", "Not checked") :
			(D.bAvailable ? NSLOCTEXT("RE2UE", "TaskDependencyFound", "Found") : NSLOCTEXT("RE2UE", "TaskDependencyMissing", "Missing")),
			FText::FromString(D.Path), FText::FromString(D.Reason)).ToString().TrimEnd());
	}
	for (const auto& Issue : Item.Issues)
	{
		Lines.Append({Issue.Stage + TEXT(" / ") + Issue.Code, Issue.Path, Issue.Message, Issue.Action});
	}
	if (!Item.MainAsset.IsEmpty() && !Item.Assets.Contains(Item.MainAsset))
	{
		Lines.Add(Item.MainAsset);
	}
	Lines.Append(Item.Assets);
	if (!Item.PlacementResult.IsEmpty())
	{
		Lines.Add(Item.PlacementResult);
	}
	return FText::FromString(FString::Join(Lines,TEXT("\n")));
}

EActiveTimerReturnType SRETaskResults::Refresh(double, float)
{
	const auto& Task = GetTask.Execute();
	if (bExpandFirstActive && Task.ActiveItem != INDEX_NONE)
	{
		bExpandFirstActive = false;
		Expanded.Add(Task.ActiveItem);
		List->RebuildList();
	}
	int32 Done = 0;
	for (const auto& Item : Task.Items)
	{
		Done += IsTaskFinishedItem(Item.Outcome, bValidate);
	}
	ProcessedText->SetText(FText::Format(NSLOCTEXT("RE2UE", "TaskProcessed", "Processed {0} / {1}"), Done, Task.Total));
	Progress->SetPercent(Task.Total ? float(Done) / Task.Total : 0.f);
	const bool bRunning = Task.State == ERETaskState::Preparing || Task.State == ERETaskState::Running;
	const int32 Active = Task.ActiveItem == INDEX_NONE ? 0 : 1;
	const int32 Waiting = FMath::Max(0, Task.Total - Done - Active);
	Message->SetText(bRunning && !Task.bCancelRequested ?
		FText::Format(NSLOCTEXT("RE2UE", "TaskQueueStatus", "{0} active · {1} waiting"), Active, Waiting) : FText::FromString(Task.Message));
	CancelButton->SetEnabled(bRunning && Waiting > 0 && !Task.bCancelRequested);
	return bRunning ? EActiveTimerReturnType::Continue : EActiveTimerReturnType::Stop;
}

void SRETaskResults::PaintStage()
{
	const double Now = FPlatformTime::Seconds();
	if (Now - LastPaint < 0.12)
	{
		return;
	}
	LastPaint = Now;
	if (auto Window = FSlateApplication::Get().FindWidgetWindow(AsShared()))
	{
		Refresh(0, 0);
		FSlateApplication::Get().ForceRedrawWindow(Window.ToSharedRef());
	}
}
