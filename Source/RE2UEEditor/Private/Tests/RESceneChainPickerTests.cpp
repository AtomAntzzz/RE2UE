#include "UI/ImportOptions/SRESceneChainPicker.h"
#include "Operations/REScenePreparation.h"
#include "Misc/AutomationTest.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "Import/REAssetBuilder.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Misc/FileHelper.h"
#include "RHI.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/SWindow.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FRESceneChainPickerSelectionTest, "RE2UE.UI.SceneChainPicker", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FRESceneChainPickerSelectionTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = {TEXT("Selection"), TEXT("RE9.Scene"), TEXT("RE9.Prefab")};
	Commands = {TEXT("Selection"), TEXT("light/scene/chap4/stagelight/chap4_00_light_pt_param.scn"),
	    TEXT("animation/ch/ch02/ch0200/grapple/ch0200g6000/ch0200g6000.pfb")};
}

bool FRESceneChainPickerSelectionTest::RunTest(const FString& Case)
{
	if (Case != TEXT("Selection"))
	{
		auto Library = MakeShared<FREAssetLibrary>();
		Library->Id = Library->Game = TEXT("RE9");
		Library->Versions = {{TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("PFB_VERSION"), TEXT("18")}};
		FRESourceBinding Binding;
		Binding.LibraryId = Library->Id;
		Binding.Game = Library->Game;
		Binding.Platform = TEXT("stm");
		Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SOURCE"));
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Key = Entry->Path = Case;
		Entry->Type = FPaths::GetExtension(Case);
		Library->ByKey.Add(Case, Entry);
		FREOperationRequest Request;
		Request.Mode = EREImportMode::Flat;
		Request.FlatTarget = TEXT("/Game/RE9Acceptance/ScenePicker");
		Request.bReplaceExisting = true;
		Request.SceneOptions.bImportMeshes = false;
		auto Picker = SNew(SRESceneChainPicker).Library(Library).Binding(Binding).AssetKeys(TArray<FString>{Case}).SceneSettings(&Request.SceneOptions);
		Picker->Preview.Wait();
		Picker->PublishPreview(0.f);
		if (!TestTrue(Case + Picker->GetValidationError().ToString(), Picker->GetValidationError().IsEmpty()) ||
		    !TestEqual(TEXT("Source and three scene nodes"), Picker->Rows.Num(), 4)) return false;
		const auto* Found = Picker->Rows.FindByPredicate([](const auto& Row) { return Row->Children.IsEmpty(); });
		if (!TestNotNull(TEXT("Selectable leaf"), Found)) return false;
		const auto Leaf = *Found;
		Picker->SelectSubtree(Picker->Sources[0], false);
		TestFalse(TEXT("Empty selection blocks import"), Picker->GetValidationError().IsEmpty());
		Picker->SelectSubtree(Leaf, true);
		if (!TestTrue(TEXT("Selected node enables import"), Picker->GetValidationError().IsEmpty())) return false;
		const auto& Excluded = Request.SceneOptions.NodeSelections.FindChecked(Case).ExcludedIndices;
		TestEqual(TEXT("Other two nodes are excluded"), Excluded.Num(), 2);
		TestFalse(TEXT("Selected leaf is included"), Excluded.Contains(Leaf->Index));
		auto Prepared = RE2UE::Prepare(*Library, *Entry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &Request);
		if (!TestEqual(TEXT("Validate selected hierarchy"), Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;
		TSet<FString> Completed;
		auto Result = Prepared.Result;
		if (!TestTrue(TEXT("Import selected hierarchy"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
		TestTrue(TEXT("Saved level"), IFileManager::Get().FileExists(*FPackageName::LongPackageNameToFilename(Result.MainAsset, FPackageName::GetMapPackageExtension())));
		auto* World = Cast<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
		if (!TestNotNull(TEXT("Imported world"), World)) return false;
		const int32 SceneActors = World->PersistentLevel->Actors.FilterByPredicate([](const auto& Actor)
		{
			return Actor && Actor->Tags.Contains(TEXT("RE2UE.SceneNode"));
		}).Num();
		TestEqual(TEXT("Level contains only the leaf and its transform ancestors"), SceneActors, Entry->Type == TEXT("scn") ? 1 : 2);
		return TestTrue(TEXT("Level contains the selected node"), World->PersistentLevel->Actors.ContainsByPredicate([&](const auto& Actor)
		{
			return Actor && Actor->Tags.Contains(TEXT("RE2UE.SceneNode")) && Leaf->Label == FString::Printf(TEXT("[%d] %s"), Leaf->Index, *Actor->GetActorLabel());
		}));
	}
	FRESceneImportSettings Settings;
	auto Picker = SNew(SRESceneChainPicker).SceneSettings(&Settings);
	TestFalse(TEXT("Source validation is pending before the first Slate update"), Picker->GetValidationError().IsEmpty());
	Picker->Preview.Wait();
	Picker->PublishPreview(0.f);
	using FRow = SRESceneChainPicker::FRow;
	auto MakeRow = [](const TCHAR* Label, int32 Index)
	{
		auto Row = MakeShared<FRow>();
		Row->Key = TEXT("source.scn");
		Row->Index = Index;
		Row->Label = Label;
		return Row;
	};
	const auto File = MakeRow(TEXT("source.scn"), INDEX_NONE);
	const auto Parent = MakeRow(TEXT("Lights"), 0);
	const auto Spot = MakeRow(TEXT("SpotLight"), 1);
	const auto Point = MakeRow(TEXT("PointLight"), 2);
	const auto Other = MakeRow(TEXT("Mesh"), 3);
	File->Children = {Parent, Other};
	Parent->Children = {Spot, Point};
	Picker->Sources = {File};
	Picker->Rows = {File, Parent, Other, Spot, Point};
	Picker->RefreshSelection();
	Picker->ApplySearch(FText::GetEmpty());

	TestEqual(TEXT("All scene nodes initially included"), Picker->CheckState(File), ECheckBoxState::Checked);
	Picker->SelectSubtree(File, false);
	TestEqual(TEXT("Deselecting the source clears every descendant"), Picker->CheckState(Parent), ECheckBoxState::Unchecked);
	TestFalse(TEXT("An empty source selection blocks import"), Picker->GetValidationError().IsEmpty());
	Picker->ApplySearch(FText::FromString(TEXT("sPot")));
	TestEqual(TEXT("Search retains source file"), Picker->VisibleSources.Num(), 1);
	TestTrue(TEXT("Search preserves the matching branch"), File->VisibleChildren.Num() == 1 && File->VisibleChildren[0] == Parent);
	TestTrue(TEXT("Search hides unmatched siblings"), Parent->VisibleChildren.Num() == 1 && Parent->VisibleChildren[0] == Spot);
	Picker->SelectSubtree(Spot, true);
	TestTrue(TEXT("Restoring one matching child enables import"), Picker->GetValidationError().IsEmpty());
	TestEqual(TEXT("Source is partly selected"), Picker->CheckState(File), ECheckBoxState::Undetermined);
	TestEqual(TEXT("Parent is partly selected"), Picker->CheckState(Parent), ECheckBoxState::Undetermined);
	TestEqual(TEXT("Hidden sibling keeps its original state"), Picker->CheckState(Point), ECheckBoxState::Unchecked);
	Picker->ApplySearch(FText::GetEmpty());
	TestEqual(TEXT("Clearing search restores both siblings"), Parent->VisibleChildren.Num(), 2);
	TestEqual(TEXT("Clearing search keeps the selected child"), Picker->CheckState(Spot), ECheckBoxState::Checked);

	FREScene Scene;
	Scene.Nodes.SetNum(4);
	Scene.Nodes[0].Meshes.AddDefaulted();
	Scene.Nodes[1].Parent = 0;
	Scene.Nodes[2].Parent = 0;
	Scene.Nodes[1].Lights.AddDefaulted();
	RE2UE::FilterSceneNodes(Scene, Settings.NodeSelections.FindChecked(File->Key).ExcludedIndices);
	if (!TestEqual(TEXT("Only the selected node and its transform ancestor survive"), Scene.Nodes.Num(), 2)) return false;
	TestTrue(TEXT("Unchecked ancestor contributes only its transform"), Scene.Nodes[0].Meshes.IsEmpty());
	TestTrue(TEXT("Selected light keeps its attachment"), Scene.Nodes[1].Parent == 0 && Scene.Nodes[1].Lights.Num() == 1);
	Picker->SelectSubtree(File, true);
	TestTrue(TEXT("Restoring the entire selection recovers import defaults"), Settings.NodeSelections.IsEmpty());
	Picker->ApplySearch(FText::FromString(TEXT("Spot")));
	Picker->SelectSubtree(File, false);
	TestEqual(TEXT("Filtered Select None clears the matching leaf"), Picker->CheckState(Spot), ECheckBoxState::Unchecked);
	TestEqual(TEXT("Filtered Select None preserves a hidden sibling"), Picker->CheckState(Point), ECheckBoxState::Checked);
	TestEqual(TEXT("Filtered Select None preserves a hidden branch"), Picker->CheckState(Other), ECheckBoxState::Checked);
	TestFalse(TEXT("A context ancestor keeps its own contents"), Settings.NodeSelections.FindChecked(File->Key).ExcludedIndices.Contains(Parent->Index));
	Picker->ApplySearch(FText::GetEmpty());
	Picker->SelectSubtree(File, false);
	Picker->ApplySearch(FText::FromString(TEXT("Lights")));
	Picker->SelectSubtree(File, true);
	TestEqual(TEXT("A matching parent includes its descendants"), Picker->CheckState(Parent), ECheckBoxState::Checked);
	TestEqual(TEXT("Filtered Select All leaves other branches excluded"), Picker->CheckState(Other), ECheckBoxState::Unchecked);
	Picker->ApplySearch(FText::GetEmpty());
	TestEqual(TEXT("Clearing the filter restores the partial source"), Picker->CheckState(File), ECheckBoxState::Undetermined);
	FREChainImportSettings ChainSettings;
	auto OldMesh = TStrongObjectPtr<USkeletalMesh>(NewObject<USkeletalMesh>());
	auto NewMesh = TStrongObjectPtr<USkeletalMesh>(NewObject<USkeletalMesh>());
	FString Target = OldMesh->GetPathName();
	auto Chains = SNew(SRESceneChainPicker).ChainSettings(&ChainSettings).TargetMeshPath(&Target);
	Chains->Preview.Wait();
	Chains->PublishPreview(0.f);
	Chains->PreviewMesh.Reset(OldMesh.Get());
	Chains->PreviewMeshPath = Target;
	Target = NewMesh->GetPathName();
	const FText PendingError = Chains->GetValidationError();
	TestFalse(TEXT("Immediately switching targets blocks confirmation before the first Slate tick"), PendingError.IsEmpty());
	auto Source = MakeRow(TEXT("source.chain"), INDEX_NONE);
	Source->Chain = MakeShared<FREChainFile>();
	Source->Chain->Groups.AddDefaulted_GetRef().Index = 0;
	Source->Children.Add(MakeRow(TEXT("Group 0"), 0));
	Source->Chain->Groups.AddDefaulted_GetRef().Index = 1;
	Source->Children.Add(MakeRow(TEXT("Group 1"), 1));
	TPromise<SRESceneChainPicker::FPreview> Complete;
	Chains->Preview = Complete.GetFuture();
	SRESceneChainPicker::FPreview Preview;
	Preview.Roots.Add(Source);
	Complete.SetValue(MoveTemp(Preview));
	// The modal-loop callback is also invoked when this widget is detached from the visible tab.
	Chains->PublishPreview(0.f);
	TestEqual(TEXT("Background preview now refers to the new target"), Chains->PreviewMesh.Get(), NewMesh.Get());
	TestFalse(TEXT("Hidden picker consumed its source future"), Chains->Preview.IsValid());
	TestTrue(TEXT("Unbindable chain reports a concrete failure after reading"), !Chains->GetValidationError().IsEmpty() && !Chains->GetValidationError().EqualTo(PendingError));
	TestFalse(TEXT("Group explains the target skeleton problem"), Source->Children[0]->Compatibility.IsEmpty());

	Chains->ApplySearch(FText::FromString(TEXT("Group 0")));
	Chains->SelectSubtree(Source, false);
	TestEqual(TEXT("Filtered chain group is unchecked"), Chains->CheckState(Source->Children[0]), ECheckBoxState::Unchecked);
	TestEqual(TEXT("Hidden chain group remains selected"), Chains->CheckState(Source->Children[1]), ECheckBoxState::Checked);
	Chains->SelectSubtree(Source);
	TestEqual(TEXT("The source checkbox can restore all matches"), Chains->CheckState(Source->Children[0]), ECheckBoxState::Checked);
	Chains->SelectSubtree(Source);
	TestEqual(TEXT("The source checkbox can clear the same matches"), Chains->CheckState(Source->Children[0]), ECheckBoxState::Unchecked);
	TestEqual(TEXT("Toggling twice preserves the hidden chain group"), Chains->CheckState(Source->Children[1]), ECheckBoxState::Checked);
	Picker->CancelPending();
	TestTrue(TEXT("Closing signals the source reader"), Picker->Stop->Load());
	const FString CaptureFolder = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_PICKER_CAPTURE_DIR"));
	if (!CaptureFolder.IsEmpty() && !GUsingNullRHI)
	{
		FRESourceBinding Binding;
		Binding.Platform = TEXT("stm");
		Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
		auto Library = MakeShared<FREAssetLibrary>();
		Library->Game = TEXT("DD2");
		Library->Versions.Add(TEXT("SCN_VERSION"), TEXT("21"));
		Library->Versions.Add(TEXT("CHAIN2_VERSION"), TEXT("17"));
		for (int32 View = 0; View < 3; ++View)
		{
			const bool bScene = View == 0;
			auto Entry = MakeShared<FREAssetEntry>();
			Entry->Type = bScene ? TEXT("scn") : TEXT("chain2");
			Entry->Key = Entry->Path = bScene ? TEXT("editdata/lightcommon.scn") : TEXT("character/ch/ch54_000/ch54_000.chain2");
			Library->ByKey.Add(Entry->Key, Entry);
			FRESceneImportSettings SceneOptions;
			FREChainImportSettings ChainOptions;
			const FString MeshPath = FPlatformMisc::GetEnvironmentVariable(View == 1 ? TEXT("RE2UE_PICKER_MATCH") : TEXT("RE2UE_PICKER_MISMATCH"));
			auto Actual = SNew(SRESceneChainPicker).SceneSettings(bScene ? &SceneOptions : nullptr).ChainSettings(bScene ? nullptr : &ChainOptions)
			    .TargetMeshPath(bScene ? nullptr : &MeshPath).AssetKeys(TArray<FString>{Entry->Key}).Library(Library).Binding(Binding);
			const FString Name = bScene ? TEXT("Scene subtree") : View == 1 ? TEXT("Chain groups - compatible mesh") : TEXT("Chain groups - different mesh");
			auto Window = SNew(SWindow).Title(FText::FromString(Name)).ClientSize(FVector2D(940, 325))[Actual];
			auto& Slate = FSlateApplication::Get();
			const double Deadline = FPlatformTime::Seconds() + 60;
			int32 ReadyTicks = 0;
			const auto Hook = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
			{
				if (FPlatformTime::Seconds() > Deadline)
				{
					AddError(TEXT("Timed out waiting for real source selection preview: ") + Name + TEXT(" ") + Actual->SourceReadStatus.ToString());
					Window->RequestDestroyWindow();
					return;
				}
				if (Actual->Sources.IsEmpty() || (!bScene && !Actual->PreviewMesh.IsValid())) return;
				if (++ReadyTicks == 1 && bScene)
				{
					const auto RootRow = Actual->Sources[0];
					const auto* Leaf = Actual->Rows.FindByPredicate([](const auto& Row){ return Row->Index != INDEX_NONE && Row->Children.IsEmpty(); });
					if (!Leaf) return;
					Actual->SelectSubtree(RootRow, false);
					Actual->SelectSubtree(*Leaf, true);
					TArray<TSharedRef<SWidget>> Widgets{Actual};
					for (int32 I = 0; I < Widgets.Num(); ++I)
					{
						const auto Widget = Widgets[I];
						if (Widget->GetType() == TEXT("SSearchBox"))
						{
							StaticCastSharedRef<SSearchBox>(Widget)->SetText(FText::FromString((*Leaf)->Label));
							break;
						}
						auto* Children = Widget->GetChildren();
						for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
					}
				}
				if (ReadyTicks < 8) return;
				TArray<FColor> Pixels;
				FIntVector Size;
				if (TestTrue(TEXT("Render actual scene/chain picker"), Slate.TakeScreenshot(Window, Pixels, Size)))
				{
					TArray64<uint8> Png;
					FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
					TestTrue(TEXT("Save picker image"), FFileHelper::SaveArrayToFile(Png, *(CaptureFolder / (Name + TEXT(".png")))));
				}
				Window->RequestDestroyWindow();
			});
			Slate.AddModalWindow(Window, nullptr);
			Slate.GetOnModalLoopTickEvent().Remove(Hook);
			Actual->CancelPending();
		}
	}
	return true;
}
