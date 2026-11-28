#include "SRESceneChainPicker.h"
#include "Async/Async.h"
#include "Animation/AnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "UObject/SoftObjectPath.h"
#include "Formats/REChainReader.h"
#include "Formats/RESceneReader.h"
#include "Library/REAssetLibrary.h"
#include "Misc/FileHelper.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "RE2UE"

void SRESceneChainPicker::Construct(const FArguments& Args)
{
	const bool bScene = Args._SceneSettings != nullptr;
	ChainSettings = Args._ChainSettings;
	TargetMeshPath = Args._TargetMeshPath;
	NumSources = Args._AssetKeys.Num();
	Selections = bScene ? &Args._SceneSettings->NodeSelections : &Args._ChainSettings->GroupSelections;
	const auto Title = bScene ? LOCTEXT("ChooseSceneNodes", "Choose Scene Subtrees") : LOCTEXT("ChooseChainGroups", "Choose Chain Groups");
	const auto Load = [this, bScene, Library = Args._Library, Binding = Args._Binding, Keys = Args._AssetKeys]()
	{
		bLoadingStarted = true;
		Status = LOCTEXT("ReadingSceneChainSelection", "Reading source selection…");
		const TWeakPtr<SRESceneChainPicker> Weak = SharedThis(this);
		Preview = Async(EAsyncExecution::ThreadPool, [Weak, bScene, Library, Binding, Keys]
		{
			FPreview Result;
			for (const FString& Key : Keys)
			{
				if (!Weak.IsValid())
				{
					break;
				}
				const auto& Entry = *Library->ByKey.FindChecked(Key);
				auto Source = MakeShared<FRow>();
				Source->Key = Key;
				Source->Label = Entry.Path;
				FString Error;
				if (ReadSource(*Library, Binding, Entry, bScene, *Source, Error))
				{
					Result.Roots.Add(Source);
				}
				else
				{
					Result.Errors.Add(Entry.Path + TEXT(" — ") + Error);
				}
			}
			return Result;
		});
		return FReply::Handled();
	};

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
		[SNew(SButton).Text(Title).IsEnabled_Lambda([this] { return !bLoadingStarted; }).OnClicked_Lambda(Load)]
		+ SVerticalBox::Slot().AutoHeight()
		[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return Status; })]
		+ SVerticalBox::Slot().AutoHeight()
		[
			SNew(SBox).HeightOverride(165)
			.Visibility_Lambda([this] { return Sources.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			[
				SAssignNew(Tree, STreeView<FItem>).TreeItemsSource(&Sources)
				.SelectionMode(ESelectionMode::None)
				.OnGetChildren_Lambda([](FItem Row, TArray<FItem>& Children) { Children.Append(Row->Children); })
				.OnGenerateRow(this, &SRESceneChainPicker::BuildRow)
			]
		]
	];
	// clang-format on
}

bool SRESceneChainPicker::ReadSource(const FREAssetLibrary& Library, const FRESourceBinding& Binding, const FREAssetEntry& Entry, bool bScene, FRow& Source, FString& Error)
{
	FString Path;
	if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, Path, Error))
	{
		return false;
	}
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		Error = LOCTEXT("SelectionFileUnavailable", "Could not read the source file.").ToString();
		return false;
	}
	if (bScene)
	{
		FREScene Scene;
		if (!RE2UE::ReadScene(Bytes, Path, Scene, Error))
		{
			return false;
		}
		Source.NumSelectable = Scene.Nodes.Num();
		TArray<FItem> Nodes;
		for (const auto& Node : Scene.Nodes)
		{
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
		Source.NumSelectable = Chain.Groups.Num();
		for (const auto& Group : Chain.Groups)
		{
			auto Row = MakeShared<FRow>();
			Row->Key = Entry.Key;
			Row->Index = Group.Index;
			const FString Bone = Group.TerminateBoneName.IsEmpty() ? FString::Printf(TEXT("0x%08X"), Group.TerminateBoneHash) : Group.TerminateBoneName;
			Row->Label = FText::Format(LOCTEXT("ChainGroupRow", "Group {0} · {1} · {2} nodes"), FText::AsNumber(Group.Index), FText::FromString(Bone), FText::AsNumber(Group.Nodes.Num())).ToString();
			Source.Children.Add(Row);
		}
	}
	return true;
}

TSharedRef<ITableRow> SRESceneChainPicker::BuildRow(FItem Row, const TSharedRef<STableViewBase>& Owner)
{
	// Source header offers whole-file selection, including deeply nested scene trees.
	if (Row->Index == INDEX_NONE)
	{
		return SNew(STableRow<FItem>, Owner)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[SNew(STextBlock).Text(FText::FromString(Row->Label)).ToolTipText(FText::FromString(Row->Label))]
			+ SHorizontalBox::Slot().AutoWidth()
			[SNew(SButton).Text(LOCTEXT("SourceSelectAll", "Select All")).OnClicked_Lambda([this, Row] { SelectSubtree(Row, true); return FReply::Handled(); })]
			+ SHorizontalBox::Slot().AutoWidth()
			[SNew(SButton).Text(LOCTEXT("SourceSelectNone", "Select None")).OnClicked_Lambda([this, Row] { SelectSubtree(Row, false); return FReply::Handled(); })]
		];
	}
	return SNew(STableRow<FItem>, Owner)
	[
		SNew(SCheckBox)
		.IsChecked_Lambda([this, Row]
		{
			const auto* Selection = Selections->Find(Row->Key);
			return Selection && Selection->ExcludedIndices.Contains(Row->Index) ? ECheckBoxState::Unchecked : ECheckBoxState::Checked;
		})
		.OnCheckStateChanged_Lambda([this, Row](ECheckBoxState State) { SelectSubtree(Row, State == ECheckBoxState::Checked); })
		[SNew(STextBlock).Text(FText::FromString(Row->Label)).ToolTipText(FText::FromString(Row->Label))]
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
}

FText SRESceneChainPicker::GetValidationError() const
{
	if (ChainSettings && ChainSettings->bAssignToTargetMesh && NumSources > 1)
	{
		return LOCTEXT("ChainMultipleMounts", "A Skeletal Mesh has one Physics Asset assignment. Choose one chain file to assign, or turn off Assign to Target Mesh.");
	}
	for (const auto& Source : Sources)
	{
		const auto* Selection = Selections->Find(Source->Key);
		if (Selection && Selection->ExcludedIndices.Num() == Source->NumSelectable)
		{
			return FText::Format(LOCTEXT("EmptySceneChainSourceSelection", "Select at least one item from {0}."), FText::FromString(Source->Label));
		}
	}
	return FText::GetEmpty();
}

void SRESceneChainPicker::RefreshMeshPreview()
{
	if (!TargetMeshPath || *TargetMeshPath == PreviewMeshPath) return;
	PreviewMeshPath = *TargetMeshPath;
	bLoadingMesh = !PreviewMeshPath.IsEmpty();
	AssignmentStatus = FText::GetEmpty();
	if (!bLoadingMesh) return;

	const auto Loaded = [Weak = TWeakPtr<SRESceneChainPicker>(SharedThis(this)), ExpectedPath = PreviewMeshPath](const FSoftObjectPath&, UObject* Object)
	{
		const auto Widget = Weak.Pin();
		if (!Widget || Widget->PreviewMeshPath != ExpectedPath) return;
		Widget->bLoadingMesh = false;
		if (const auto* Mesh = Cast<USkeletalMesh>(Object))
		{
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
		Status = FText::FromString(FString::Join(Result.Errors, TEXT("\n")));
		Tree->RequestTreeRefresh();
		for (const auto& Source : Sources) Tree->SetItemExpansion(Source, true);
	}
}

void SRESceneChainPicker::RefreshSelection()
{
	Tree->RequestTreeRefresh();
}

#undef LOCTEXT_NAMESPACE
