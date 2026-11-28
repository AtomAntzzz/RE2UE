#include "SREMotionClipPicker.h"
#include "Async/Async.h"
#include "Import/REMotionSourceData.h"
#include "Import/REAnimationBuilder.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/STableRow.h"
#include "Framework/Application/SlateApplication.h"
#include "Operations/RELocomotionPreparation.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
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
	TSharedRef<SWidget> Table = SAssignNew(List, SListView<TSharedPtr<FClipRow>>)
		.ListItemsSource(&Visible).SelectionMode(ESelectionMode::None)
		.HeaderRow(SNew(SHeaderRow)
			+ SHeaderRow::Column("Name").DefaultLabel(LOCTEXT("ClipColumnName", "Clip Name")).FillWidth(0.48f)
			+ SHeaderRow::Column("Frames").DefaultLabel(LOCTEXT("ClipColumnFrames", "Frames")).FillWidth(0.13f)
			+ SHeaderRow::Column("Rate").DefaultLabel(LOCTEXT("ClipColumnRate", "FPS")).FillWidth(0.11f)
			+ SHeaderRow::Column("Compatibility").DefaultLabel(LOCTEXT("ClipColumnCompatibility", "Skeleton Compatibility")).FillWidth(0.28f))
		.OnGenerateRow(this, &SREMotionClipPicker::BuildRow);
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
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)
			[SNew(STextBlock).Tag("RE2UE.MotionSelectionSummary").Text(this, &SREMotionClipPicker::SelectionSummary)]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
			[SNew(SButton).Text(LOCTEXT("MotionSelectAllClips", "Select All")).OnClicked(this, &SREMotionClipPicker::SelectVisible, true)]
			+ SHorizontalBox::Slot().AutoWidth()
			[SNew(SButton).Tag("RE2UE.MotionSelectNone").Text(LOCTEXT("MotionSelectNoClips", "Select None")).OnClicked(this, &SREMotionClipPicker::SelectVisible, false)]
		]
		+ SVerticalBox::Slot().FillHeight(1).Padding(2)[Table]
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
			    auto Prepared = RE2UE::Prepare(*Library, Entry, Binding, false, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &ClipPreviewRequest);
			    const bool bHasSourceData = Prepared.Result.Outcome == EREItemOutcome::Validated && RE2UE::HasMotionSourceData(Prepared);
			    TArray<TSharedPtr<FClipRow>> Rows;
			    for (auto& Clip : Prepared.Motions.Clips)
			    {
				    auto Row = MakeShared<FClipRow>();
				    Row->Key = FREAnimationImportSettings::ClipKey(Entry.Key, Clip.BankEntryIndex, Clip.SlotIndex, Clip.MotionId);
				    const FText Slot = FText::Format(LOCTEXT("MotionClipSlotAndId", "Slot {0}, ID {1}"), FText::AsNumber(Clip.SlotIndex), FText::AsNumber(Clip.MotionId));
				    FString Location = Prepared.Source;
				    if (Clip.BankEntryIndex != INDEX_NONE)
				    {
					    Location += TEXT(" / ") + FText::Format(LOCTEXT("MotionClipBankEntry", "Bank entry {0}"), FText::AsNumber(Clip.BankEntryIndex)).ToString()
					        + TEXT("\n") + Clip.MotlistSource;
				    }
				    Row->SourceDetails = Location + TEXT("\n") + Slot.ToString();
				    // The importer's binding check uses hierarchy, default transforms, indexed branch
				    // identity and animated bone indices. Decoded animation keys can be released.
				    auto& Probe = Row->Binding;
				    Probe.Name = MoveTemp(Clip.Name);
				    Probe.EndFrame = Clip.EndFrame;
				    Probe.FrameRate = Clip.FrameRate;
				    Probe.Bones = MoveTemp(Clip.Bones);
				    Probe.IndexedBranchSource = MoveTemp(Clip.IndexedBranchSource);
				    Probe.Tracks.Reserve(Clip.Tracks.Num());
				    for (const auto& Track : Clip.Tracks) Probe.Tracks.AddDefaulted_GetRef().BoneIndex = Track.BoneIndex;
				    Rows.Add(MoveTemp(Row));
			    }
			    FString Error;
			    if (Prepared.Result.Outcome != EREItemOutcome::Validated && !Prepared.Result.Issues.IsEmpty())
			    {
				    Error = Prepared.Result.Issues.Last().Message;
			    }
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

void SREMotionClipPicker::SetTargetSkeleton(USkeleton* Skeleton)
{
	if (Skeleton == TargetSkeleton.Get()) return;
	TargetSkeleton.Reset(Skeleton);
	for (auto& Container : Containers)
	{
		Container.CheckedRows = 0;
		Container.SelectedCompatible = 0;
		for (auto& Row : Container.Rows)
		{
			Row->Compatibility = FText();
			Row->BindingDetail = FText();
			Row->bCompatible = false;
		}
	}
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
	if (!TargetSkeleton.IsValid()) return;

	// Skeleton UObjects are inspected on the game thread. Large banks share the
	// same binding check as import, spread over frames to keep the dialog interactive.
	const double Until = FPlatformTime::Seconds() + 0.003;
	for (auto& Container : Containers)
	{
		if (!IsActive(Container)) continue;
		while (Container.CheckedRows < Container.Rows.Num())
		{
			auto& Row = *Container.Rows[Container.CheckedRows++];
			FString Error;
			TArray<FString> Warnings;
			Row.bCompatible = RE2UE::CheckAnimationSkeleton(Row.Binding, TargetSkeleton.Get(), Error, Warnings);
			Row.Compatibility = Row.bCompatible
			    ? (Warnings.IsEmpty() ? LOCTEXT("ClipMatchesSkeleton", "Compatible") : LOCTEXT("ClipMatchesWithNotes", "Compatible with notes"))
			    : LOCTEXT("ClipSkeletonMismatch", "Incompatible");
			Row.BindingDetail = FText::FromString(Row.bCompatible ? FString::Join(Warnings, TEXT("\n")) : Error);
			Container.SelectedCompatible += Row.bCompatible && !Settings->ExcludedClips.Contains(Row.Key);
			if (FPlatformTime::Seconds() >= Until) return;
		}
	}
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
			if (Search.IsEmpty() || Row->Binding.Name.Contains(Search) || Row->SourceDetails.Contains(Search)) Visible.Add(Row);
		}
	}
	RefreshSelection();
}

void SREMotionClipPicker::RefreshSelection()
{
	if (DisplayedMode != Settings->MotbankImportMode)
	{
		Refresh();
		return;
	}
	for (auto& Container : Containers)
	{
		Container.Selected = 0;
		Container.SelectedCompatible = 0;
		for (const auto& Row : Container.Rows)
		{
			if (Settings->ExcludedClips.Contains(Row->Key)) continue;
			++Container.Selected;
			Container.SelectedCompatible += Row->bCompatible;
		}
	}
	List->RequestListRefresh();
}

FText SREMotionClipPicker::GetValidationError() const
{
	for (const auto& Container : Containers)
	{
		if (!IsActive(Container)) continue;
		const FText Source = FText::FromString(Container.Source);
		if (!Container.bReady)
		{
			return FText::Format(LOCTEXT("MotionClipsLoading", "Reading motion clips from {0}…"), Source);
		}
		if (!Container.Error.IsEmpty())
		{
			return FText::Format(LOCTEXT("ClipContainerReadError", "{0} — {1}"), Source, FText::FromString(Container.Error));
		}
		if (Container.Selected == 0 && !(Settings->bImportMotionSourceData && Container.bHasSourceData))
		{
			return FText::Format(LOCTEXT("ClipContainerNoOutput", "{0} has no selected output. Choose a clip or enable available motion reference data."), Source);
		}
		if (Container.Selected > 0 && TargetSkeleton.IsValid() && Container.SelectedCompatible == 0)
		{
			return FText::Format(Container.CheckedRows < Container.Rows.Num()
			    ? LOCTEXT("CheckingClipSkeleton", "Checking the selected skeleton against {0}…")
			    : LOCTEXT("ClipContainerIncompatible", "No selected clip in {0} can bind to the chosen skeleton."), Source);
		}
	}
	return FText::GetEmpty();
}

bool SREMotionClipPicker::HasSelectedPlayableClips() const
{
	return Containers.ContainsByPredicate([this](const auto& Container) { return IsActive(Container) && Container.Selected > 0; });
}

FText SREMotionClipPicker::SelectionSummary() const
{
	int32 Selected = 0, Total = 0;
	for (const auto& Container : Containers)
	{
		if (!IsActive(Container)) continue;
		Selected += Container.Selected;
		Total += Container.Rows.Num();
	}
	return FText::Format(LOCTEXT("ClipSelectionCount", "{0} of {1} selected"), FText::AsNumber(Selected), FText::AsNumber(Total));
}

FReply SREMotionClipPicker::SelectVisible(bool bSelected)
{
	for (const auto& Row : Visible)
	{
		if (bSelected) Settings->ExcludedClips.Remove(Row->Key);
		else Settings->ExcludedClips.Add(Row->Key);
	}
	RefreshSelection();
	return FReply::Handled();
}

// clang-format off
class SREMotionClipPicker::SClipTableRow : public SMultiColumnTableRow<TSharedPtr<FClipRow>>
{
public:
	SLATE_BEGIN_ARGS(SClipTableRow) {}
		SLATE_ARGUMENT(TSharedPtr<FClipRow>, Item)
		SLATE_ARGUMENT(SREMotionClipPicker*, Picker)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args, const TSharedRef<STableViewBase>& Table)
	{
		Item = Args._Item;
		Picker = Args._Picker;
		FSuperRowType::Construct(FTableRowArgs().Padding(2), Table);
	}

	TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
	{
		if (Column == "Name")
		{
			return SNew(SCheckBox).Tag("RE2UE.MotionClip")
				.ToolTipText(FText::FromString(Item->SourceDetails))
				.IsChecked_Lambda([this] { return Picker->Settings->ExcludedClips.Contains(Item->Key) ? ECheckBoxState::Unchecked : ECheckBoxState::Checked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State)
				{
					if (State == ECheckBoxState::Checked) Picker->Settings->ExcludedClips.Remove(Item->Key);
					else Picker->Settings->ExcludedClips.Add(Item->Key);
					Picker->RefreshSelection();
				})
				[SNew(STextBlock).OverflowPolicy(ETextOverflowPolicy::Ellipsis).Text(FText::FromString(Item->Binding.Name))];
		}
		if (Column == "Compatibility")
		{
			return SNew(STextBlock).Tag("RE2UE.MotionClipCompatibility").OverflowPolicy(ETextOverflowPolicy::Ellipsis)
				.Text_Lambda([this]
				{
					if (!Picker->TargetSkeleton.IsValid()) return LOCTEXT("ClipNoSkeleton", "No skeleton selected");
					return Item->Compatibility.IsEmpty() ? LOCTEXT("ClipSkeletonPending", "Checking…") : Item->Compatibility;
				})
				.ToolTipText_Lambda([this]
				{
					return Item->BindingDetail.IsEmpty() ? FText::FromString(Item->SourceDetails) :
					    FText::FromString(Item->SourceDetails + TEXT("\n") + Item->BindingDetail.ToString());
				});
		}
		const FText Value = Column == "Rate" ? FText::AsNumber(Item->Binding.FrameRate)
		                                     : FText::AsNumber(int64(FMath::CeilToInt(Item->Binding.EndFrame)) + 1);
		return SNew(STextBlock).Text(Value).ToolTipText(FText::FromString(Item->SourceDetails));
	}

private:
	TSharedPtr<FClipRow> Item;
	SREMotionClipPicker* Picker;
};

TSharedRef<ITableRow> SREMotionClipPicker::BuildRow(TSharedPtr<FClipRow> Row, const TSharedRef<STableViewBase>& Table)
{
	return SNew(SClipTableRow, Table).Item(Row).Picker(this);
}
// clang-format on

#undef LOCTEXT_NAMESPACE
