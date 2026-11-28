#include "SREMotionClipPicker.h"
#include "Async/Async.h"
#include "Import/REMotionSourceData.h"
#include "Framework/Application/SlateApplication.h"
#include "Operations/RELocomotionPreparation.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "RE2UE"

void SREMotionClipPicker::Construct(const FArguments& Args)
{
	Settings = Args._Settings;
	DisplayedMode = Settings->MotbankImportMode;
	TArray<TSharedPtr<FREAssetEntry>> Entries;
	for (const FString& Key : Args._AssetKeys)
	{
		const auto Entry = Args._Library->ByKey.FindRef(Key);
		if (!Entry || (Entry->Type != TEXT("motbank") && Entry->Type != TEXT("motlist") && Entry->Type != TEXT("mot"))) continue;
		FContainer& Container = Containers.AddDefaulted_GetRef();
		Container.Source = Entry->Path;
		Container.bPlayer = RE2UE::IsPlayerLocomotionBank(Entry->Path);
		Entries.Add(Entry);
	}
	// clang-format off
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(2)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1)
			[
				SNew(SSearchBox).HintText(LOCTEXT("MotionSearchClips", "Search motion clips"))
				.OnTextChanged_Lambda([this](const FText& Text) { Search = Text.ToString(); Refresh(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
			[SNew(SButton).Text(LOCTEXT("MotionSelectAllClips", "Select All")).OnClicked(this, &SREMotionClipPicker::SelectVisible, true)]
			+ SHorizontalBox::Slot().AutoWidth()
			[SNew(SButton).Text(LOCTEXT("MotionSelectNoClips", "Select None")).OnClicked(this, &SREMotionClipPicker::SelectVisible, false)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(2)
		[
			SNew(SBox).HeightOverride(165)
			[
				SAssignNew(List, SListView<TSharedPtr<FClipRow>>)
				.ListItemsSource(&Visible).SelectionMode(ESelectionMode::None)
				.OnGenerateRow(this, &SREMotionClipPicker::BuildRow)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(2)
		[SNew(STextBlock).AutoWrapText(true).Text(this, &SREMotionClipPicker::Status)]
	];
	// clang-format on

	// A modal window runs Slate while the ordinary game-thread task graph is paused.
	// This event still fires while another format tab is visible.
	FSlateApplication::Get().GetOnModalLoopTickEvent().AddSP(this, &SREMotionClipPicker::PublishLoaded);
	Async(EAsyncExecution::ThreadPool,
	    [Results = Results, Stop = Cancel, Library = Args._Library, Binding = Args._Binding, Entries = MoveTemp(Entries)]
	    {
		    const FREOperationRequest ClipPreviewRequest;
		    for (int32 Index = 0; Index < Entries.Num() && !Stop->Load(); ++Index)
		    {
			    const auto& Entry = *Entries[Index];
			    const auto Prepared = RE2UE::Prepare(*Library, Entry, Binding, false, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &ClipPreviewRequest);
			    TArray<TSharedPtr<FClipRow>> Rows;
			    for (const auto& Clip : Prepared.Motions.Clips)
			    {
				    auto Row = MakeShared<FClipRow>();
				    Row->Key = FREAnimationImportSettings::ClipKey(Entry.Key, Clip.BankEntryIndex, Clip.SlotIndex, Clip.MotionId);
				    const FText Slot = FText::Format(LOCTEXT("MotionClipSlotAndId", "Slot {0}, ID {1}"), FText::AsNumber(Clip.SlotIndex), FText::AsNumber(Clip.MotionId));
				    FString Location = Entry.Path;
				    if (Clip.BankEntryIndex != INDEX_NONE)
				    {
					    Location += TEXT(" / ") + FText::Format(LOCTEXT("MotionClipBankEntry", "Bank entry {0}"), FText::AsNumber(Clip.BankEntryIndex)).ToString()
					        + TEXT(" / ") + Prepared.MotionBank.Entries[Clip.BankEntryIndex].Path;
				    }
				    Row->Description = Clip.Name + TEXT("   ·   ") + Slot.ToString() + TEXT("   ·   ") + Location;
				    Rows.Add(MoveTemp(Row));
			    }
			    FString Error;
			    if (Prepared.Result.Outcome != EREItemOutcome::Validated && !Prepared.Result.Issues.IsEmpty())
			    {
				    Error = Prepared.Result.Issues.Last().Message;
			    }
			    const bool bHasSourceData = Prepared.Result.Outcome == EREItemOutcome::Validated && RE2UE::HasMotionSourceData(Prepared);
			    Results->Enqueue(FLoadedContainer{Index, bHasSourceData, MoveTemp(Error), MoveTemp(Rows)});
		    }
	    });
}

SREMotionClipPicker::~SREMotionClipPicker()
{
	Cancel->Store(true);
	FSlateApplication::Get().GetOnModalLoopTickEvent().RemoveAll(this);
}

bool SREMotionClipPicker::IsActive(const FContainer& Container) const
{
	return !Container.bPlayer || Settings->MotbankImportMode != EREMotbankImportMode::LocomotionSetup;
}

void SREMotionClipPicker::Tick(const FGeometry& Geometry, double Time, float Delta)
{
	SCompoundWidget::Tick(Geometry, Time, Delta);
	PublishLoaded(Delta);
}

void SREMotionClipPicker::PublishLoaded(float)
{
	bool bChanged = DisplayedMode != Settings->MotbankImportMode;
	FLoadedContainer Loaded;
	while (Results->Dequeue(Loaded))
	{
		auto& Container = Containers[Loaded.Index];
		Container.Rows = MoveTemp(Loaded.Rows);
		Container.Error = MoveTemp(Loaded.Error);
		Container.bReady = true;
		Container.bHasSourceData = Loaded.bHasSourceData;
		bChanged = true;
	}
	if (bChanged) Refresh();
}

void SREMotionClipPicker::Refresh()
{
	DisplayedMode = Settings->MotbankImportMode;
	Visible.Reset();
	for (const auto& Container : Containers)
	{
		if (!IsActive(Container)) continue;
		for (const auto& Row : Container.Rows)
		{
			if (Search.IsEmpty() || Row->Description.Contains(Search)) Visible.Add(Row);
		}
	}
	List->RequestListRefresh();
}

FText SREMotionClipPicker::GetValidationError() const
{
	for (const auto& Container : Containers)
	{
		if (IsActive(Container) && !Container.bReady)
		{
			return FText::Format(LOCTEXT("MotionClipsLoading", "Reading motion clips from {0}…"), FText::FromString(Container.Source));
		}
	}
	return FText::GetEmpty();
}

bool SREMotionClipPicker::HasSelectedPlayableClips() const
{
	for (const auto& Container : Containers)
	{
		if (IsActive(Container) && Container.Rows.ContainsByPredicate([this](const auto& Row) { return !Settings->ExcludedClips.Contains(Row->Key); })) return true;
	}
	return false;
}

bool SREMotionClipPicker::HasImportableOutput() const
{
	return HasSelectedPlayableClips() || (Settings->bImportMotionSourceData &&
	    Containers.ContainsByPredicate([this](const auto& Container) { return IsActive(Container) && Container.bHasSourceData; }));
}

FText SREMotionClipPicker::Status() const
{
	if (FText Loading = GetValidationError(); !Loading.IsEmpty()) return Loading;
	FString Problems;
	for (const auto& Container : Containers)
	{
		if (IsActive(Container) && !Container.Error.IsEmpty())
		{
			Problems += TEXT("\n") + Container.Source + TEXT(" — ") + Container.Error;
		}
	}
	return FText::Format(LOCTEXT("MotionClipsShown", "{0} matching playable clips{1}"), FText::AsNumber(Visible.Num()), FText::FromString(Problems));
}

FReply SREMotionClipPicker::SelectVisible(bool bSelected)
{
	for (const auto& Row : Visible)
	{
		if (bSelected) Settings->ExcludedClips.Remove(Row->Key);
		else Settings->ExcludedClips.Add(Row->Key);
	}
	return FReply::Handled();
}

// clang-format off
TSharedRef<ITableRow> SREMotionClipPicker::BuildRow(TSharedPtr<FClipRow> Row, const TSharedRef<STableViewBase>& Table)
{
	return SNew(STableRow<TSharedPtr<FClipRow>>, Table)
	[
		SNew(SCheckBox).Tag("RE2UE.MotionClip")
		.IsChecked_Lambda([this, Row] { return Settings->ExcludedClips.Contains(Row->Key) ? ECheckBoxState::Unchecked : ECheckBoxState::Checked; })
		.OnCheckStateChanged_Lambda([this, Row](ECheckBoxState State)
		{
			if (State == ECheckBoxState::Checked) Settings->ExcludedClips.Remove(Row->Key);
			else Settings->ExcludedClips.Add(Row->Key);
		})
		[SNew(STextBlock).Text(FText::FromString(Row->Description)).ToolTipText(FText::FromString(Row->Description))]
	];
}
// clang-format on

#undef LOCTEXT_NAMESPACE
