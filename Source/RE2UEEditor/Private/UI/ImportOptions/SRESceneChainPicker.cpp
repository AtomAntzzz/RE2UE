#include "SRESceneChainPicker.h"
#include "Async/Async.h"
#include "Framework/Application/SlateApplication.h"
#include "Animation/AnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "UObject/SoftObjectPath.h"
#include "Formats/REChainReader.h"
#include "Formats/RESceneReader.h"
#include "Library/REAssetLibrary.h"
#include "HAL/FileManager.h"
#include "Import/REChainBuilder.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "RE2UE"

SRESceneChainPicker::SRESceneChainPicker() = default;

void SRESceneChainPicker::Construct(const FArguments& Args)
{
	const bool bScene = Args._SceneSettings != nullptr;
	ChainSettings = Args._ChainSettings;
	TargetMeshPath = Args._TargetMeshPath;
	NumSources = Args._AssetKeys.Num();
	Selections = bScene ? &Args._SceneSettings->NodeSelections : &Args._ChainSettings->GroupSelections;
	const auto Title = bScene ? LOCTEXT("ChooseSceneNodes", "Choose Scene Subtrees") : LOCTEXT("ChooseChainGroups", "Choose Chain Groups");
	StartReading = FOnClicked::CreateLambda([this, bScene, Library = Args._Library, Binding = Args._Binding, Keys = Args._AssetKeys]()
	{
		bLoadingStarted = true;
		Status = LOCTEXT("ReadingSceneChainSelection", "Reading source selection…");
		Preview = Async(EAsyncExecution::ThreadPool, [Stop = Stop, bScene, Library, Binding, Keys]
		{
			FPreview Result;
			for (const FString& Key : Keys)
			{
				if (Stop->Load())
				{
					break;
				}
				const auto& Entry = *Library->ByKey.FindChecked(Key);
				auto Source = MakeShared<FRow>();
				Source->Key = Key;
				Source->Label = Entry.Path;
				FString Error;
				if (ReadSource(*Library, Binding, Entry, bScene, *Stop, *Source, Error))
				{
					Result.Roots.Add(Source);
				}
				else if (!Stop->Load())
				{
					Result.Errors.Add(Entry.Path + TEXT(" — ") + Error);
				}
			}
			return Result;
		});
		return FReply::Handled();
	});
	FSlateApplication::Get().GetOnModalLoopTickEvent().AddSP(this, &SRESceneChainPicker::PublishPreview);

	// clang-format off
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]
			{
				if (!TargetMeshPath || TargetMeshPath->IsEmpty()) return FText::GetEmpty();
				const auto Action = !ChainSettings->bAssignToTargetMesh ? LOCTEXT("ChainGenerateOnlyPreview", "Generate assets and keep the current mesh assignments.") :
				    ChainSettings->bGeneratePostProcessAnimBP ? LOCTEXT("ChainAssignBothPreview", "Assign the imported Physics Asset and Post Process Anim Blueprint to this mesh.") :
				    LOCTEXT("ChainAssignPhysicsPreview", "Assign the imported Physics Asset and keep the current Post Process Anim Blueprint.");
				return FText::Format(LOCTEXT("ChainAssignmentPreview", "{0}\n{1}"), AssignmentStatus, Action);
			})
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Left)
		[SNew(SButton).Tag("RE2UE.LoadSceneChainSelection").Text(Title).IsEnabled_Lambda([this] { return !bLoadingStarted; })
			.Visibility_Lambda([this] { return Sources.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
			.OnClicked(StartReading)]
		+ SVerticalBox::Slot().AutoHeight()
		[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]
		{
			return Status.IsEmpty() && !Search.IsEmpty() && VisibleSources.IsEmpty() ? LOCTEXT("NoMatchingSceneChainRows", "No matching items.") : Status;
		})]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SSearchBox).HintText(bScene ? LOCTEXT("SearchSceneNodes", "Search scene nodes") : LOCTEXT("SearchChainGroups", "Search chain groups or bones"))
			.Visibility_Lambda([this] { return Sources.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			.OnTextChanged(this, &SRESceneChainPicker::ApplySearch)
		]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(165)
			.Visibility_Lambda([this] { return Sources.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			[
				SAssignNew(Tree, STreeView<FItem>).TreeItemsSource(&VisibleSources)
				.SelectionMode(ESelectionMode::None)
				.OnGetChildren_Lambda([](FItem Row, TArray<FItem>& Children) { Children.Append(Row->VisibleChildren); })
				.OnGenerateRow(this, &SRESceneChainPicker::BuildRow)
			]
		]
	];
	// clang-format on
}

bool SRESceneChainPicker::ReadSource(const FREAssetLibrary& Library, const FRESourceBinding& Binding, const FREAssetEntry& Entry, bool bScene, const TAtomic<bool>& Stop, FRow& Source, FString& Error)
{
	FString Path;
	if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, Path, Error))
	{
		return false;
	}
	TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path));
	if (Stop.Load()) return false;
	if (!File || File->TotalSize() > MAX_int32)
	{
		Error = LOCTEXT("SelectionFileUnavailable", "Could not read the source file.").ToString();
		return false;
	}
	TArray<uint8> Bytes;
	Bytes.SetNumUninitialized(static_cast<int32>(File->TotalSize()));
	for (int64 Offset = 0; Offset < Bytes.Num();)
	{
		if (Stop.Load()) return false;
		const int64 Count = FMath::Min<int64>(1024 * 1024, Bytes.Num() - Offset);
		File->Serialize(Bytes.GetData() + Offset, Count);
		if (File->IsError())
		{
			Error = LOCTEXT("SelectionFileUnavailable", "Could not read the source file.").ToString();
			return false;
		}
		Offset += Count;
	}
	if (bScene)
	{
		FREScene Scene;
		if (!RE2UE::ReadScene(Bytes, Path, Scene, Error, &Stop))
		{
			return false;
		}

		TArray<FItem> Nodes;
		for (const auto& Node : Scene.Nodes)
		{
			if (Stop.Load()) return false;
			auto Row = MakeShared<FRow>();
			Row->Key = Entry.Key;
			Row->Index = Nodes.Num();
			Row->Label = FString::Printf(TEXT("[%d] %s"), Row->Index, *Node.Name);
			if (!Node.NestedScene.IsEmpty())
			{
				Row->Label += TEXT("  ·  ") + Node.NestedScene;
			}
			Nodes.Add(Row);
		}
		for (int32 I = 0; I < Nodes.Num(); ++I)
		{
			if (Stop.Load()) return false;
			const int32 Parent = Scene.Nodes[I].Parent;
			(Parent == INDEX_NONE ? Source.Children : Nodes[Parent]->Children).Add(Nodes[I]);
		}
	}
	else
	{
		FREChainFile Chain;
		if (!RE2UE::ReadChain(Bytes, Path, Chain, Error))
		{
			return false;
		}

		for (const auto& Group : Chain.Groups)
		{
			if (Stop.Load()) return false;
			auto Row = MakeShared<FRow>();
			Row->Key = Entry.Key;
			Row->Index = Group.Index;
			const FString Bone = Group.TerminateBoneName.IsEmpty() ? FString::Printf(TEXT("0x%08X"), Group.TerminateBoneHash) : Group.TerminateBoneName;
			Row->Label = FText::Format(LOCTEXT("ChainGroupRow", "Group {0} · {1} · {2} nodes"), FText::AsNumber(Group.Index), FText::FromString(Bone), FText::AsNumber(Group.Nodes.Num())).ToString();
			Source.Children.Add(Row);
		}
		Source.Chain = MakeShared<FREChainFile>();
		Source.Chain->Groups = MoveTemp(Chain.Groups);
		Source.Chain->Settings = MoveTemp(Chain.Settings);
	}
	return true;
}

TSharedRef<ITableRow> SRESceneChainPicker::BuildRow(FItem Row, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(STableRow<FItem>, Owner)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([this, Row]{ return CheckState(Row); })
			.OnCheckStateChanged_Lambda([this, Row](ECheckBoxState) { SelectSubtree(Row, CheckState(Row) != ECheckBoxState::Checked); })
			[
				SNew(STextBlock).Text_Lambda([Row]
				{
					return Row->Compatibility.IsEmpty() ? FText::FromString(Row->Label) :
					    FText::Format(LOCTEXT("ChainGroupBindingRow", "{0} · {1}"), FText::FromString(Row->Label), Row->Compatibility);
				}).ToolTipText_Lambda([Row]{ return Row->Compatibility.IsEmpty() ? FText::FromString(Row->Label) : Row->Compatibility; })
			]
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[SNew(SButton).Visibility(Row->Index == INDEX_NONE ? EVisibility::Visible : EVisibility::Collapsed)
			.Text(LOCTEXT("SourceSelectAll", "Select All")).OnClicked_Lambda([this, Row] { SelectSubtree(Row, true); return FReply::Handled(); })]
		+ SHorizontalBox::Slot().AutoWidth()
		[SNew(SButton).Visibility(Row->Index == INDEX_NONE ? EVisibility::Visible : EVisibility::Collapsed)
			.Text(LOCTEXT("SourceSelectNone", "Select None")).OnClicked_Lambda([this, Row] { SelectSubtree(Row, false); return FReply::Handled(); })]
	];
}

void SRESceneChainPicker::SelectSubtree(FItem Row, bool bSelected)
{
	auto& Excluded = Selections->FindOrAdd(Row->Key).ExcludedIndices;
	TArray<FItem> Pending{Row};
	while (!Pending.IsEmpty())
	{
		auto Item = Pending.Pop(EAllowShrinking::No);
		if (Item->Index != INDEX_NONE)
		{
			if (bSelected) Excluded.Remove(Item->Index);
			else Excluded.Add(Item->Index);
		}
		Pending.Append(Item->Children);
	}
	if (Excluded.IsEmpty()) Selections->Remove(Row->Key);
	RefreshSelection();
}

FText SRESceneChainPicker::GetValidationError() const
{
	if (ChainSettings && ChainSettings->bAssignToTargetMesh && NumSources > 1)
	{
		return LOCTEXT("ChainMultipleMounts", "A Skeletal Mesh has one Physics Asset assignment. Choose one chain file to assign, or turn off Assign to Target Mesh.");
	}
	if (TargetMeshPath && !TargetMeshPath->IsEmpty())
	{
		if (PreviewMeshPath != *TargetMeshPath || bLoadingMesh || !bLoadingStarted || Preview.IsValid())
		{
			return LOCTEXT("CheckingChainCompatibility", "Checking chain groups against the selected Skeletal Mesh…");
		}
		if (!PreviewMesh.IsValid()) return AssignmentStatus;
		if (ChainSettings->bGeneratePostProcessAnimBP && ChainSettings->SimulationSpace == EREChainSimulationSpace::BaseBoneSpace &&
		    PreviewMesh->GetRefSkeleton().FindBoneIndex(ChainSettings->BaseBone) == INDEX_NONE)
		{
			return LOCTEXT("InvalidChainBaseBone", "The base bone is missing from the target Skeletal Mesh.");
		}
	}
	for (const auto& Source : Sources)
	{
		const auto* Selection = Selections->Find(Source->Key);
		if (Selection && !Source->NumSelected)
		{
			return FText::Format(LOCTEXT("EmptySceneChainSourceSelection", "Select at least one item from {0}."), FText::FromString(Source->Label));
		}
		if (Source->Chain && PreviewMesh.IsValid() && Source->NumSelected && !Source->NumCompatibleSelected)
		{
			return FText::Format(LOCTEXT("NoSelectedChainMatches", "No selected group in {0} can be simulated on the target mesh."), FText::FromString(Source->Label));
		}
	}
	return FText::GetEmpty();
}

void SRESceneChainPicker::RefreshMeshPreview()
{
	if (!TargetMeshPath || *TargetMeshPath == PreviewMeshPath) return;
	PreviewMeshPath = *TargetMeshPath;
	PreviewMesh.Reset();
	UpdateCompatibility();
	bLoadingMesh = !PreviewMeshPath.IsEmpty();
	AssignmentStatus = FText::GetEmpty();
	if (!bLoadingMesh) return;
	if (!bLoadingStarted) StartReading.Execute();

	const auto Loaded = [Weak = TWeakPtr<SRESceneChainPicker>(SharedThis(this)), ExpectedPath = PreviewMeshPath](const FSoftObjectPath&, UObject* Object)
	{
		const auto Widget = Weak.Pin();
		if (!Widget || Widget->Stop->Load() || Widget->PreviewMeshPath != ExpectedPath) return;
		Widget->bLoadingMesh = false;
		if (auto* Mesh = Cast<USkeletalMesh>(Object))
		{
			Widget->PreviewMesh.Reset(Mesh);
			Widget->UpdateCompatibility();
			const FText None = LOCTEXT("NoChainAssignment", "None");
			const auto* Physics = Mesh->GetPhysicsAsset();
			const auto Blueprint = Mesh->GetPostProcessAnimBlueprint();
			Widget->AssignmentStatus = FText::Format(LOCTEXT("CurrentChainAssignments", "Current Physics Asset: {0}\nCurrent Post Process Anim Blueprint: {1}"),
			    Physics ? FText::FromString(Physics->GetPathName()) : None, Blueprint ? FText::FromString(Blueprint->GetPathName()) : None);
		}
		else
		{
			Widget->AssignmentStatus = LOCTEXT("UnavailableChainAssignment", "Could not load the selected mesh to read its current assignments.");
		}
	};
	const FSoftObjectPath Path(PreviewMeshPath);
	if (UObject* Mesh = Path.ResolveObject())
	{
		Loaded(Path, Mesh);
	}
	else
	{
		AssignmentStatus = LOCTEXT("ReadingChainAssignments", "Reading current mesh assignments…");
		Path.LoadAsync(FLoadSoftObjectPathAsyncDelegate::CreateLambda(Loaded));
	}
}

void SRESceneChainPicker::Tick(const FGeometry& Geometry, double Time, float Delta)
{
	SCompoundWidget::Tick(Geometry, Time, Delta);
	PublishPreview(Delta);
}

void SRESceneChainPicker::PublishPreview(float)
{
	if (Stop->Load()) return;
	RefreshMeshPreview();
	// The editor main loop is paused while the import window is modal.
	if (bLoadingMesh)
	{
		ProcessAsyncLoading(true, false, 0.001);
	}
	if (Preview.IsValid() && Preview.IsReady())
	{
		auto Result = Preview.Consume();
		Sources = MoveTemp(Result.Roots);
		Rows = Sources;
		for (int32 I = 0; I < Rows.Num(); ++I)
		{
			const auto Row = Rows[I];
			Rows.Append(Row->Children);
		}
		RefreshSelection();
		ApplySearch(FText::FromString(Search));
		Status = FText::FromString(FString::Join(Result.Errors, TEXT("\n")));
		Tree->RequestTreeRefresh();
		for (const auto& Source : Sources) Tree->SetItemExpansion(Source, true);
	}
}

void SRESceneChainPicker::RefreshSelection()
{
	for (int32 I = Rows.Num() - 1; I >= 0; --I)
	{
		const auto& Row = Rows[I];
		const auto* Selection = Selections->Find(Row->Key);
		Row->NumSelectable = Row->Index == INDEX_NONE ? 0 : 1;
		Row->NumSelected = Row->NumSelectable && (!Selection || !Selection->ExcludedIndices.Contains(Row->Index)) ? 1 : 0;
		for (const auto& Child : Row->Children)
		{
			Row->NumSelectable += Child->NumSelectable;
			Row->NumSelected += Child->NumSelected;
		}
	}
	UpdateCompatibility();
}

ECheckBoxState SRESceneChainPicker::CheckState(const FItem& Row) const
{
	if (!Row->NumSelected) return ECheckBoxState::Unchecked;
	return Row->NumSelected == Row->NumSelectable ? ECheckBoxState::Checked : ECheckBoxState::Undetermined;
}

void SRESceneChainPicker::UpdateCompatibility()
{
	for (const auto& Source : Sources)
	{
		if (!Source->Chain) continue;
		TMap<int32, FText> Problems;
		const auto* Selection = Selections->Find(Source->Key);
		const TSet<int32> Empty;
		if (PreviewMesh.IsValid())
		{
			RE2UE::PreviewChainGroups(*Source->Chain, PreviewMesh.Get(), Selection ? Selection->ExcludedIndices : Empty, Problems);
		}
		Source->NumCompatibleSelected = 0;
		for (const auto& Group : Source->Children)
		{
			if (!PreviewMesh.IsValid()) Group->Compatibility = FText::GetEmpty();
			else if (const FText* Problem = Problems.Find(Group->Index)) Group->Compatibility = *Problem;
			else
			{
				Group->Compatibility = LOCTEXT("ChainGroupCompatible", "Compatible");
				Source->NumCompatibleSelected += Group->NumSelected;
			}
		}
		Source->Compatibility = PreviewMesh.IsValid() ? FText::Format(LOCTEXT("ChainSelectedCompatibility", "{0} of {1} selected groups compatible"),
		    FText::AsNumber(Source->NumCompatibleSelected), FText::AsNumber(Source->NumSelected)) : FText::GetEmpty();
	}
}

void SRESceneChainPicker::ApplySearch(const FText& Text)
{
	const FString Next = Text.ToString().TrimStartAndEnd();
	const bool bRestoreExpansion = !Search.IsEmpty() && Next.IsEmpty();
	if (Search.IsEmpty() && !Next.IsEmpty())
	{
		for (const auto& Row : Rows)
		{
			if (Tree->IsItemExpanded(Row)) ExpandedBeforeSearch.Add(Row);
		}
	}
	Search = Next;
	VisibleSources.Reset();
	for (const auto& Row : Rows)
	{
		const bool bShowSubtree = Row->bMatchesAncestor || (!Search.IsEmpty() && Row->Label.Contains(Search));
		for (const auto& Child : Row->Children)
		{
			Child->bMatchesAncestor = bShowSubtree;
		}
	}
	for (int32 I = Rows.Num() - 1; I >= 0; --I)
	{
		const auto& Row = Rows[I];
		Row->VisibleChildren.Reset();
		for (const auto& Child : Row->Children)
		{
			if (Search.IsEmpty() || Child->bMatchesAncestor || Child->Label.Contains(Search) || !Child->VisibleChildren.IsEmpty()) Row->VisibleChildren.Add(Child);
		}
	}
	for (const auto& Source : Sources)
	{
		if (Search.IsEmpty() || Source->Label.Contains(Search) || !Source->VisibleChildren.IsEmpty()) VisibleSources.Add(Source);
	}
	if (!Search.IsEmpty())
	{
		for (const auto& Row : Rows)
		{
			if (!Row->bMatchesAncestor && !Row->VisibleChildren.IsEmpty()) Tree->SetItemExpansion(Row, true);
		}
	}
	else if (bRestoreExpansion)
	{
		Tree->ClearExpandedItems();
		for (const auto& Row : ExpandedBeforeSearch) Tree->SetItemExpansion(Row, true);
		ExpandedBeforeSearch.Reset();
	}
	Tree->RequestTreeRefresh();
}

void SRESceneChainPicker::CancelPending()
{
	Stop->Store(true);
}

SRESceneChainPicker::~SRESceneChainPicker()
{
	CancelPending();
	FSlateApplication::Get().GetOnModalLoopTickEvent().RemoveAll(this);
}

#undef LOCTEXT_NAMESPACE
