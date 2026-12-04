#include "UI/SREAssetBrowser.h"
#include "UI/ImportOptions/SREImportOptionsWindow.h"
#include "UI/ImportOptions/REImportOptionLabels.h"
#include "Widgets/Input/SComboButton.h"
#include "Integration/REContentBrowserDrop.h"
#include "RE2UESubsystem.h"
#include "ContentBrowserDataSubsystem.h"
#include "Editor.h"
#include "Animation/Skeleton.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "IContentBrowserDataModule.h"
#include "Misc/AutomationTest.h"

#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Misc/ConfigCacheIni.h"
#include "Library/RE2UEBrowserSettings.h"
#include "Misc/ScopeExit.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "ImageUtils.h"
#include "RHI.h"
#include "Misc/FileHelper.h"

static TSharedPtr<SWidget> DialogWidget(const TSharedRef<SWindow>& Window, FName Tag)
{
	TArray<TSharedRef<SWidget>> Widgets{Window};
	for (int32 I = 0; I < Widgets.Num(); ++I)
	{
		if (Widgets[I]->GetTag() == Tag) return Widgets[I];
		auto* Children = Widgets[I]->GetChildren();
		for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
	}
	return nullptr;
}

static void WithImportConfirmation(TFunctionRef<void()> Open, bool bReset = false)
{
	auto& Slate = FSlateApplication::Get();
	const FDelegateHandle Handle = Slate.GetOnModalLoopTickEvent().AddLambda([&Slate, bReset, Ticks = 0](float) mutable
	{
		++Ticks;
		const auto Window = Slate.GetActiveModalWindow();
		if (!Window) return;
		TArray<TSharedRef<SWidget>> Widgets = {Window.ToSharedRef()};
		for (int32 I = 0; I < Widgets.Num(); ++I)
		{
			if (bReset && Ticks == 1)
			{
				if (Widgets[I]->GetTag() == TEXT("RE2UE.ResetImportOptions"))
				{
					StaticCastSharedRef<SButton>(Widgets[I])->SimulateClick();
					return;
				}
			}
			else if (Widgets[I]->GetTag() == TEXT("RE2UE.ConfirmImport"))
			{
				if (Widgets[I]->IsEnabled()) StaticCastSharedRef<SButton>(Widgets[I])->SimulateClick();
				else if (Ticks >= 240) Window->RequestDestroyWindow();
				return;
			}
			FChildren* Children = Widgets[I]->GetChildren();
			for (int32 J = 0; J < Children->Num(); ++J)
			{
				Widgets.Add(Children->GetChildAt(J));
			}
		}
		Window->RequestDestroyWindow();
	});
	Open();
	Slate.GetOnModalLoopTickEvent().Remove(Handle);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREImportOptionsTest, "RE2UE.UI.ImportOptions.Window", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FREImportOptionsTest::RunTest(const FString&)
{
	auto Browser = SNew(SREAssetBrowser);
	if (Browser->Loading.IsValid())
	{
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
	}
	Browser->Library = MakeShared<FREAssetLibrary>();
	FREOperationRequest Request = Browser->SelectionRequest();
	TestTrue(TEXT("New browser imports replace by default"), Request.bReplaceExisting);
	Request.ImportRoot = TEXT("/Game/Characters");
	for (const TCHAR* Type : {TEXT("mesh"), TEXT("mdf2"), TEXT("tex"), TEXT("motlist"), TEXT("chain2"), TEXT("motfsm2"), TEXT("scn")})
	{
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Type = Type;
		Entry->Path = TEXT("appsystem/ch/ch000/motionfsm/ch000000.motfsm2");
		Request.AssetKeys.Add(Type);
		Browser->Library->ByKey.Add(Type, Entry);
	}
	auto& Slate = FSlateApplication::Get();
	auto Window = SNew(SWindow).ClientSize(FVector2D(800, 500))[Browser];
	Slate.AddWindow(Window);
	int32 Ticks = 0;
	const auto Handle = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
	{
		++Ticks;
		if (Ticks % 3 != 0) return;
		const int32 Page = Ticks / 3 - 1;
		if (Page > 7) return;
		const auto Dialog = Slate.GetActiveModalWindow().ToSharedRef();
		TArray<TSharedRef<SWidget>> Widgets = {Dialog};
		int32 Pages = 0, MarkedPages = 0;
		TSharedPtr<SCheckBox> NextPage;
		const FName NextTag(*FString::Printf(TEXT("RE2UE.ImportPage.%d"), Page + 1));
		for (int32 I = 0; I < Widgets.Num(); ++I)
		{
			if (Widgets[I]->GetTag() == NextTag) NextPage = StaticCastSharedRef<SCheckBox>(Widgets[I]);
			Pages += Widgets[I]->GetTag().ToString().StartsWith(TEXT("RE2UE.ImportPage."));
			MarkedPages += Widgets[I]->GetTag().ToString().StartsWith(TEXT("RE2UE.ImportIssue.")) && Widgets[I]->GetVisibility().IsVisible();
			if (Widgets[I]->GetTag() == TEXT("RE2UE.ConfirmImport"))
			{
				TestFalse(TEXT("Chain and locomotion targets are required"), Widgets[I]->IsEnabled());
			}
			FChildren* Children = Widgets[I]->GetChildren();
			for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
		}
		TestEqual(TEXT("Mixed selection groups all seven formats and common settings"), Pages, 8);
		if (Page == 0)
		{
			TestTrue(TEXT("Missing physics, movement and animation inputs mark separate tabs"), MarkedPages >= 3);
			const FText Problems = StaticCastSharedPtr<STextBlock>(DialogWidget(Dialog, "RE2UE.Validation"))->GetText();
			TestTrue(TEXT("Simultaneous validation messages are visible together"), Problems.ToString().Contains(TEXT("\n")));
		}
		if (!GUsingNullRHI)
		{
			TArray<FColor> Pixels;
			FIntVector Size;
			if (TestTrue(TEXT("Capture import options"), Slate.TakeScreenshot(Dialog, Pixels, Size)))
			{
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
				FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / (Page == 0 ? FString(TEXT("ImportOptions.png")) : FString::Printf(TEXT("ImportOptions-%d.png"), Page))));
			}
		}
		if (NextPage) NextPage->ToggleCheckedState();
		else Dialog->RequestDestroyWindow();
	});
	TestFalse(TEXT("Closing options cancels import"), Browser->ShowImportOptions(Request));
	Slate.GetOnModalLoopTickEvent().Remove(Handle);
	TestTrue(TEXT("Modal dialog opened"), Ticks > 0);
	Request.AssetKeys = {TEXT("mesh")};
	bool bConfirmed = false;
	WithImportConfirmation([&] { bConfirmed = Browser->ShowImportOptions(Request); });
	TestTrue(TEXT("Mesh can import with generated Skeleton"), bConfirmed);
	Request.AssetKeys = {TEXT("tex")};
	const FString Section = TEXT("RE2UE.ImportOptions.") + FRETextureImportSettings::StaticStruct()->GetName();
	const TCHAR* Field = TEXT("bUseStreamingTextures");
	FString Previous;
	const bool bHadPreference = GConfig->GetString(*Section, Field, Previous, GEditorPerProjectIni);
	GConfig->SetBool(*Section, Field, false, GEditorPerProjectIni);
	// Simulate a real Return press on the dialog's default focus.
	int32 KeyTicks = 0;
	const auto PressReturn = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
	{
		if (++KeyTicks == 3)
		{
			const FKeyEvent Enter(EKeys::Enter, FModifierKeysState(), 0, false, 0, 0);
			Slate.ProcessKeyDownEvent(Enter);
			Slate.ProcessKeyUpEvent(Enter);
		}
		if (KeyTicks > 30) Slate.GetActiveModalWindow()->RequestDestroyWindow();
	});
	bConfirmed = Browser->ShowImportOptions(Request);
	Slate.GetOnModalLoopTickEvent().Remove(PressReturn);
	TestTrue(TEXT("Standalone texture opens and confirms with Return"), bConfirmed);
	TestFalse(TEXT("Texture panel uses its saved preference"), Request.TextureOptions.bUseStreamingTextures);
	FString SavedValue;
	GConfig->GetString(*Section, Field, SavedValue, GEditorPerProjectIni);
	TestEqual(TEXT("An unchecked default-on option is saved explicitly"), SavedValue, FString(TEXT("False")));
	Request.TextureOptions = {};
	WithImportConfirmation([&] { bConfirmed = Browser->ShowImportOptions(Request); }, true);
	TestTrue(TEXT("Reset restores the default texture settings"), bConfirmed && Request.TextureOptions.bUseStreamingTextures);
	if (bHadPreference) GConfig->SetString(*Section, Field, *Previous, GEditorPerProjectIni);
	else GConfig->RemoveKey(*Section, Field, GEditorPerProjectIni);
	GConfig->Flush(false, GEditorPerProjectIni);
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget.Reset();
	int32 FolderTicks = 0;
	const auto CheckFolder = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
	{
		if (++FolderTicks != 3) return;
		auto Dialog = Slate.GetActiveModalWindow().ToSharedRef();
		auto Button = StaticCastSharedPtr<SButton>(DialogWidget(Dialog, "RE2UE.ConfirmImport"));
		TestFalse(TEXT("Flat import needs an explicitly chosen folder"), Button->IsEnabled());
		Button->SimulateClick();
		Dialog->RequestDestroyWindow();
	});
	TestFalse(TEXT("An empty flat target cannot submit"), Browser->ShowImportOptions(Request));
	Slate.GetOnModalLoopTickEvent().Remove(CheckFolder);
	Request.FlatTarget = TEXT("/Game/Characters/Props");
	WithImportConfirmation([&] { bConfirmed = Browser->ShowImportOptions(Request); });
	TestTrue(TEXT("Explicit drop destination is already valid"), bConfirmed && Request.FlatTarget == TEXT("/Game/Characters/Props"));
	Window->RequestDestroyWindow();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneChainSourceErrorsTest, "RE2UE.UI.ImportOptions.SceneChainSourceErrors", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneChainSourceErrorsTest::RunTest(const FString&)
{
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = Library->Game = TEXT("DD2");
	Library->Versions = {{TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("CHAIN2_VERSION"), TEXT("17")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library->Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/SceneChainSourceErrors") / FGuid::NewGuid().ToString();
	const FString Native = Binding.Root / TEXT("natives/stm");
	IFileManager::Get().MakeDirectory(*Native, true);
	const FString RealScene = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT")) / TEXT("natives/stm/editdata/lightcommon.scn.21");
	if (!TestEqual(TEXT("Copy valid scene fixture"), IFileManager::Get().Copy(*(Native / TEXT("valid.scn.21")), *RealScene), uint32(COPY_OK))) return false;
	const TArray<uint8> BrokenBytes = {0, 1, 2, 3};
	if (!TestTrue(TEXT("Write damaged chain fixture"), FFileHelper::SaveArrayToFile(BrokenBytes, *(Native / TEXT("broken.chain2.17"))))) return false;

	FREOperationRequest Request;
	Request.ImportRoot = TEXT("/Game/RE2UEAcceptance");
	auto& Slate = FSlateApplication::Get();
	for (const TCHAR* Path : {TEXT("valid.scn"), TEXT("missing.scn"), TEXT("broken.chain2")})
	{
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Key = Entry->Path = Path;
		Entry->Type = FPaths::GetExtension(Entry->Path);
		Library->ByKey.Add(Path, Entry);
		Request.AssetKeys.Add(Path);
		const bool bValid = Request.AssetKeys.Num() == 1;
		const bool bMixed = Request.AssetKeys.Num() == 3;
		const double Deadline = FPlatformTime::Seconds() + 5;
		const auto Hook = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
		{
			const auto Window = Slate.GetActiveModalWindow().ToSharedRef();
			const auto Button = StaticCastSharedPtr<SButton>(DialogWidget(Window, "RE2UE.ConfirmImport"));
			const auto Message = StaticCastSharedPtr<STextBlock>(DialogWidget(Window, "RE2UE.Validation"))->GetText().ToString();
			const bool bReported = Message.Contains(TEXT("missing.scn")) && (!bMixed || Message.Contains(TEXT("broken.chain2")));
			if ((bValid ? !Button->IsEnabled() : !bReported) && FPlatformTime::Seconds() < Deadline) return;
			TestEqual(TEXT("Only a batch of readable sources enables Import"), Button->IsEnabled(), bValid);
			if (!bValid)
			{
				TestTrue(TEXT("Every unreadable source is named without opening its page"), bReported);
				Button->SimulateClick();
			}
			Window->RequestDestroyWindow();
		});
		TestFalse(TEXT("A failed read cannot confirm the request"), RE2UE::ShowImportOptionsWindow(Request, Library, Binding, nullptr));
		Slate.GetOnModalLoopTickEvent().Remove(Hook);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESourceOptionsWindowTest, "RE2UE.UI.RealSourceOptions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRESourceOptionsWindowTest::RunTest(const FString&)
{
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Game = Library->Id = TEXT("DD2");
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("MOTBANK_VERSION"), TEXT("4")},
	    {TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("CHAIN2_VERSION"), TEXT("17")},
	    {TEXT("MOTLIST_VERSION"), TEXT("1057")}, {TEXT("UVAR_VERSION"), TEXT("3")}, {TEXT("JMAP_VERSION"), TEXT("29")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library->Game;
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	Binding.Platform = TEXT("stm");
	if (!TestFalse(TEXT("DD2 source configured"), Binding.Root.IsEmpty())) return false;
	auto& Slate = FSlateApplication::Get();
	for (const FString Source : {FString(TEXT("environment/props/sm5x/sm50/sm50_029/sm50_029_00.mesh")),
	                             FString(TEXT("appsystem/ch/ch220/motionbank/ch220000.motbank"))})
	{
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Type = FPaths::GetExtension(Source);
		Entry->Key = Entry->Path = Source;
		Library->ByKey.Add(Source, Entry);
		FREOperationRequest Request;
		Request.ImportRoot = TEXT("/Game/Characters");
		Request.bReplaceExisting = true;
		Request.AssetKeys = {Source};
		int32 Ticks = 0;
		const bool bMotion = Entry->Type == TEXT("motbank");
		const auto Handle = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
		{
			++Ticks;
			if (Ticks < 8) return;
			const auto Dialog = Slate.GetActiveModalWindow().ToSharedRef();
			TArray<TSharedRef<SWidget>> Widgets{Dialog};
			bool bClip = false, bConfirmEnabled = false, bShowsShadow = false, bHasSplitter = false;
			for (int32 I = 0; I < Widgets.Num(); ++I)
			{
				bClip |= Widgets[I]->GetTag() == TEXT("RE2UE.MotionClip");
				bHasSplitter |= Widgets[I]->GetTag() == TEXT("RE2UE.MotionClipSplitter");
				if (Widgets[I]->GetTypeAsString() == TEXT("STextBlock"))
					bShowsShadow |= StaticCastSharedRef<STextBlock>(Widgets[I])->GetText().EqualTo(RE2UE::ImportOptionLabel(TEXT("bImportShadowMesh")));
				if (Widgets[I]->GetTag() == TEXT("RE2UE.ConfirmImport")) bConfirmEnabled = Widgets[I]->IsEnabled();
				auto* Children = Widgets[I]->GetChildren();
				for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
			}
			if ((bMotion ? !bClip : !bConfirmEnabled) && Ticks < 360) return;
			TestEqual(TEXT("Motion list uses a vertical splitter while mesh does not"), bHasSplitter, bMotion);
			if (!bMotion) TestFalse(TEXT("MPLY without dedicated shadow never presents a shadow option"), bShowsShadow);
			TestTrue(TEXT("Source-specific options and required target match the real source"), bMotion ? bClip && !bConfirmEnabled : bConfirmEnabled);
			if (!GUsingNullRHI)
			{
				TArray<FColor> Pixels;
				FIntVector Size;
				if (TestTrue(TEXT("Render standalone import dialog"), Slate.TakeScreenshot(Dialog, Pixels, Size)))
				{
					TArray64<uint8> Png;
					FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
					const FString Name = bMotion ? TEXT("MotionImportOptions.png") : TEXT("MeshImportOptions.png");
					TestTrue(TEXT("Save dialog image"), FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / Name)));
				}
			}
			Dialog->RequestDestroyWindow();
		});
		TestFalse(TEXT("Cancel standalone window"), RE2UE::ShowImportOptionsWindow(Request, Library, Binding, nullptr));
		Slate.GetOnModalLoopTickEvent().Remove(Handle);
		if (bMotion)
		{
			Request.AssetKeys.Add(TEXT("environment/props/sm5x/sm50/sm50_029/sm50_029_00.mesh"));
			// Open the General tab on real records so the capture shows the three actionable target warnings together.
			FREOperationRequest FullBatch = Request;
			for (const FString Path : {FString(TEXT("environment/props/sm5x/sm50/sm50_001/sm50_001_01.mdf2")),
			                           FString(TEXT("environment/textures/tx_072_albd.tex")), FString(TEXT("editdata/lightcommon.scn")),
			                           FString(TEXT("character/ch/ch54_000/ch54_000.chain2")), FString(TEXT("appsystem/ch/ch000/motionfsm/ch000000.motfsm2"))})
			{
				auto Extra = MakeShared<FREAssetEntry>();
				Extra->Key = Extra->Path = Path;
				Extra->Type = FPaths::GetExtension(Path);
				Library->ByKey.Add(Path, Extra);
				FullBatch.AssetKeys.Add(Path);
			}
			int32 BatchTicks = 0;
			const auto InspectBatch = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
			{
				const auto Dialog = Slate.GetActiveModalWindow().ToSharedRef();
				if (++BatchTicks > 360) { AddError(TEXT("Real batch target warnings timed out")); Dialog->RequestDestroyWindow(); return; }
				const auto Problems = StaticCastSharedPtr<STextBlock>(DialogWidget(Dialog, "RE2UE.Validation"))->GetText().ToString();
				const FText NeedSkeleton = NSLOCTEXT("RE2UE", "MotionSkeletonNeeded", "Choose an Animation Skeleton for the selected playable clips.");
				if (!Problems.Contains(NeedSkeleton.ToString())) return;
				for (const FName Tag : {FName("RE2UE.ImportIssue.4"), FName("RE2UE.ImportIssue.5"), FName("RE2UE.ImportIssue.6")})
					TestTrue(TEXT("Each missing target marks its format page"), DialogWidget(Dialog, Tag)->GetVisibility().IsVisible());
				if (!GUsingNullRHI)
				{
					TArray<FColor> Pixels;
					FIntVector Size;
					if (TestTrue(TEXT("Render mixed-source target warnings"), Slate.TakeScreenshot(Dialog, Pixels, Size)))
					{
						TArray64<uint8> Png;
						FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
						TestTrue(TEXT("Save mixed-source dialog image"), FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("RealBatchImportOptions.png"))));
					}
				}
				Dialog->RequestDestroyWindow();
			});
			TestFalse(TEXT("Cancel mixed-source target preview"), RE2UE::ShowImportOptionsWindow(FullBatch, Library, Binding, nullptr));
			Slate.GetOnModalLoopTickEvent().Remove(InspectBatch);
			const FString Section = TEXT("RE2UE.ImportOptions.") + FREAnimationImportSettings::StaticStruct()->GetName();
			const TCHAR* Field = TEXT("bImportMotionSourceData");
			FString Previous;
			const bool bHadValue = GConfig->GetString(*Section, Field, Previous, GEditorPerProjectIni);
			GConfig->SetBool(*Section, Field, false, GEditorPerProjectIni);
			int32 Phase = 0, Attempts = 0;
			const auto CheckMixed = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
			{
				auto Dialog = Slate.GetActiveModalWindow().ToSharedRef();
				if (++Attempts > 360) { AddError(TEXT("Mixed animation picker timed out")); Dialog->RequestDestroyWindow(); return; }
				if (Phase == 0)
				{
					StaticCastSharedPtr<SCheckBox>(DialogWidget(Dialog, "RE2UE.ImportPage.4"))->ToggleCheckedState();
					++Phase;
				}
				else if (Phase == 1 && DialogWidget(Dialog, "RE2UE.MotionClip"))
				{
					StaticCastSharedPtr<SButton>(DialogWidget(Dialog, "RE2UE.MotionSelectNone"))->SimulateClick();
					++Phase;
				}
				else if (Phase == 2)
				{
					const FText Problems = StaticCastSharedPtr<STextBlock>(DialogWidget(Dialog, "RE2UE.Validation"))->GetText();
					if (!Problems.ToString().Contains(Source)) return;
					auto Button = StaticCastSharedPtr<SButton>(DialogWidget(Dialog, "RE2UE.ConfirmImport"));
					TestFalse(TEXT("An empty animation selection blocks a mixed mesh and animation batch"), Button->IsEnabled());
					Button->SimulateClick();
					Dialog->RequestDestroyWindow();
				}
			});
			TestFalse(TEXT("Empty animation group cannot be submitted"), RE2UE::ShowImportOptionsWindow(Request, Library, Binding, nullptr));
			Slate.GetOnModalLoopTickEvent().Remove(CheckMixed);
			if (bHadValue) GConfig->SetString(*Section, Field, *Previous, GEditorPerProjectIni);
			else GConfig->RemoveKey(*Section, Field, GEditorPerProjectIni);
		}
		else
		{
			TStrongObjectPtr<USkeleton> Incompatible(NewObject<USkeleton>());
			Request.MeshSkeleton = Incompatible->GetPathName();
			int32 WaitTicks = 0, Stage = 0;
			const auto CheckConflict = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
			{
				const auto Dialog = Slate.GetActiveModalWindow().ToSharedRef();
				TArray<TSharedRef<SWidget>> Widgets{Dialog};
				bool bFoundConflict = false;
				++WaitTicks;
				TSharedPtr<SButton> ConfirmButton;
				for (int32 I = 0; I < Widgets.Num(); ++I)
				{
					if (Widgets[I]->GetTag() == TEXT("RE2UE.ConfirmImport")) ConfirmButton = StaticCastSharedRef<SButton>(Widgets[I]);
					if (Widgets[I]->GetTypeAsString() == TEXT("STextBlock"))
						bFoundConflict |= StaticCastSharedRef<STextBlock>(Widgets[I])->GetText().ToString().StartsWith(Source + TEXT(" — "));
					auto* Children = Widgets[I]->GetChildren();
					for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
				}
				const auto Heading = StaticCastSharedPtr<STextBlock>(DialogWidget(Dialog, "RE2UE.ImportTypeHeading"));
				if (Stage == 0)
				{
					// ModalLoopTick fires before the first Slate attribute update. Exercise the click guard, then check the rendered button.
					if (WaitTicks == 1) ConfirmButton->SimulateClick();
					else TestFalse(TEXT("Pending or incompatible skeleton blocks confirmation"), ConfirmButton->IsEnabled());
					if ((!bFoundConflict || WaitTicks == 1) && WaitTicks < 240) return;
					TestTrue(TEXT("Dialog identifies the conflicting mesh before import"), bFoundConflict);
					const auto SkeletalToggle = StaticCastSharedPtr<SCheckBox>(DialogWidget(Dialog, "RE2UE.MeshSkeletalToggle"));
					const FText SkelHeading = NSLOCTEXT("RE2UE", "ImportHeadingSkeletalMesh", "Import Skeletal Mesh");
					if (!TestTrue(TEXT("Skinned mesh shows Import Skeletal Mesh heading, Skeletal Mesh checkbox, and Skeleton picker"),
					        Heading.IsValid() && Heading->GetText().EqualTo(SkelHeading) && SkeletalToggle.IsValid() && SkeletalToggle->IsChecked() && DialogWidget(Dialog, "RE2UE.MeshSkeletonPicker").IsValid()))
					{
						Dialog->RequestDestroyWindow();
						return;
					}
					SkeletalToggle->ToggleCheckedState();
					Stage = 1;
				}
				else if (Stage == 1)
				{
					const FText StaticHeading = NSLOCTEXT("RE2UE", "ImportHeadingStaticMesh", "Import Static Mesh");
					if ((DialogWidget(Dialog, "RE2UE.MeshSkeletonPicker").IsValid() || !ConfirmButton->IsEnabled() || !Heading->GetText().EqualTo(StaticHeading)) && WaitTicks < 240) return;
					const auto SkeletalToggle = StaticCastSharedPtr<SCheckBox>(DialogWidget(Dialog, "RE2UE.MeshSkeletalToggle"));
					TestTrue(TEXT("Unchecking Skeletal Mesh switches heading to Import Static Mesh, hides Skeleton, and clears skeleton conflict"),
					    Heading->GetText().EqualTo(StaticHeading) && SkeletalToggle.IsValid() && !SkeletalToggle->IsChecked() && !DialogWidget(Dialog, "RE2UE.MeshSkeletonPicker").IsValid() && ConfirmButton->IsEnabled());
					if (!GUsingNullRHI)
					{
						TArray<FColor> Pixels;
						FIntVector Size;
						if (Slate.TakeScreenshot(Dialog, Pixels, Size))
						{
							TArray64<uint8> Png;
							FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
							FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("MeshImportOptions-Static.png")));
						}
					}
					if (SkeletalToggle.IsValid()) SkeletalToggle->ToggleCheckedState();
					Stage = 2;
				}
				else
				{
					const FText SkelHeading = NSLOCTEXT("RE2UE", "ImportHeadingSkeletalMesh", "Import Skeletal Mesh");
					if ((!DialogWidget(Dialog, "RE2UE.MeshSkeletonPicker").IsValid() || ConfirmButton->IsEnabled() || !Heading->GetText().EqualTo(SkelHeading)) && WaitTicks < 240) return;
					TestTrue(TEXT("Re-checking Skeletal Mesh restores Import Skeletal Mesh heading, Skeleton picker, and re-validates conflict"),
					    Heading->GetText().EqualTo(SkelHeading) && DialogWidget(Dialog, "RE2UE.MeshSkeletonPicker").IsValid() && !ConfirmButton->IsEnabled());
					Dialog->RequestDestroyWindow();
				}
			});
			TestFalse(TEXT("Incompatible shared skeleton dismissed"), RE2UE::ShowImportOptionsWindow(Request, Library, Binding, nullptr));
			Slate.GetOnModalLoopTickEvent().Remove(CheckConflict);
		}
	}
	return true;
}

class FREBrowserDropWorkflow : public FAutomationTestBase
{
public:
    using FAutomationTestBase::FAutomationTestBase;
protected:
    bool CheckBatchWindow();
    bool CheckDrop(const FString& Package, const FString& Game, const FString& Source, const FString& Folder);
};

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FREDmc5BrowserDropTest, FREBrowserDropWorkflow, "RE2UE.DMC5.Browser.DropAndPlace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRE4BrowserDropTest, FREBrowserDropWorkflow, "RE2UE.RE4.Browser.DropAndPlace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRE9BrowserDropTest, FREBrowserDropWorkflow, "RE2UE.RE9.Browser.DropAndPlace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9BrowserDropTest::RunTest(const FString&)
{
    return CheckDrop(FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_LIBRARY")), TEXT("RE9"),
        TEXT("environment/sm/sm2x/sm24/sm24_134/sm24_134_00.mesh"), TEXT("/Game/RE9Acceptance/Operations/BrowserDrop"));
}

bool FREDmc5BrowserDropTest::RunTest(const FString&)
{
    return CheckDrop(FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_BROWSER_PACKAGE")), TEXT("DMC5"),
        TEXT("character/orb/orb000_low/orb000_0_low.mesh"), TEXT("/Game/RE2UEAcceptance/DMC5_Browser24901913"));
}

bool FRE4BrowserDropTest::RunTest(const FString&)
{
    return CheckDrop(FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE4_LIBRARY")), TEXT("RE4"),
        TEXT("_chainsaw/environment/sm/sm2x/sm23/sm23_352/sm23_352_00.mesh"), TEXT("/Game/RE4Acceptance/Operations/BrowserDrop"));
}

bool FREBrowserDropWorkflow::CheckDrop(const FString& Package, const FString& Game, const FString& Source, const FString& Folder)
{
    if (Package.IsEmpty())
    {
        AddWarning(TEXT("Set the game's package fixture to run its installed browser workflow."));
        return true;
    }
    auto Browser = SNew(SREAssetBrowser);
    if (Browser->Loading.IsValid())
    {
        Browser->Loading.Wait();
        Browser->Tick(FGeometry(), 0, 0);
    }
    Browser->LoadAssetLibrary(Package, false);
    Browser->Loading.Wait();
    Browser->Tick(FGeometry(), 0, 0);
    if (!TestTrue(TEXT("Loaded installed game library"), Browser->Library.IsValid() && Browser->Library->Game == Game)) return false;
    const FString Key = Game + TEXT("|") + Game + TEXT("|") + Source + TEXT("||");
    const auto Entry = Browser->Library->ByKey.FindRef(Key);
    if (!TestTrue(TEXT("Catalog contains the model"), Entry.IsValid())) return false;
    Browser->Navigate(Entry->Category);
    Browser->SetAssetItemSelection(Entry, true);
    if (!TestTrue(TEXT("Card selected in native browser"), Browser->SelectionRequest().AssetKeys.Contains(Key))) return false;
    const FPointerEvent Mouse(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>{EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0, FModifierKeysState());
    const auto Op = StaticCastSharedPtr<FREAssetDragDropOp>(Browser->BeginDrag(FGeometry(), Mouse).GetDragDropContent());
    const FString ExpectedMesh = Folder / (TEXT("SM_") + FPaths::GetBaseFilename(Source));
    const FName Target = IContentBrowserDataModule::Get().GetSubsystem()->ConvertInternalPathToVirtual(FName(*Folder));
    if (!TestTrue(TEXT("Content Browser accepts native card drag"), FREContentBrowserDrop::CanAccept(Op, TArray<FName>{Target}))) return false;
    WithImportConfirmation([&] { Op->Import(true, Folder); });
    const double Deadline = FPlatformTime::Seconds() + 180;
    auto Check = [this, Browser, Folder, ExpectedMesh, Deadline, bPlacing = false]() mutable
    {
        auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
        const FRETaskResult* Task = Service->FindTask(Browser->LastTask);
        if (!TestNotNull(TEXT("Browser submitted import"), Task)) return true;
        if (Task->State == ERETaskState::Preparing || Task->State == ERETaskState::Running)
        {
            if (FPlatformTime::Seconds() < Deadline) return false;
            Service->CancelTask(Browser->LastTask);
            AddError(TEXT("Browser import timed out"));
            return true;
        }
        if (!TestEqual(TEXT("One selected source"), Task->Items.Num(), 1)) return true;
        const auto& Row = Task->Items[0];
        if (!TestTrue(TEXT("Flat destination contains the imported main mesh"), Row.MainAsset == ExpectedMesh)) return true;
        if (!bPlacing)
        {
            bPlacing = true;
            Browser->Tick(FGeometry(), FPlatformTime::Seconds(), 0);
            WithImportConfirmation([&] { Browser->RunSelection(false, true, Folder, false, true); });
            return false;
        }
        bool bFoundMesh = false;
        for (TActorIterator<AStaticMeshActor> It(GEditor->GetEditorWorldContext().World()); It; ++It)
        {
            const UStaticMesh* Mesh = It->GetStaticMeshComponent()->GetStaticMesh();
            if (Mesh && Mesh->GetPackage()->GetName() == Row.MainAsset)
            {
                bFoundMesh = true;
                break;
            }
        }
        TestTrue(TEXT("Explicit place produces actor using the saved mesh"), bFoundMesh);
        AddInfo(FString::Printf(TEXT("Flat drop and place: %s (%s)"), *Row.MainAsset, *Row.PlacementResult));
        Browser->Shutdown();
        return true;
    };
    struct FWaitForBrowserTask : IAutomationLatentCommand
    {
        explicit FWaitForBrowserTask(TFunction<bool()> InCheck) : Check(MoveTemp(InCheck)) {}
        TFunction<bool()> Check;
        bool Update() override { return Check(); }
    };
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWaitForBrowserTask>(MoveTemp(Check)));
    return true;
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRE9BatchWindowTest, FREBrowserDropWorkflow, "RE2UE.RE9.Browser.BatchCancel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9BatchWindowTest::RunTest(const FString&)
{
	return CheckBatchWindow();
}

bool FREBrowserDropWorkflow::CheckBatchWindow()
{
	const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_LIBRARY"));
	if (Package.IsEmpty())
	{
		AddInfo(TEXT("Installed RE9 library fixture not configured."));
		return true;
	}
	auto Browser = SNew(SREAssetBrowser);
	if (Browser->Loading.IsValid())
	{
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
	}
	Browser->LoadAssetLibrary(Package, false);
	Browser->Loading.Wait();
	Browser->Tick(FGeometry(), 0, 0);
	if (!TestTrue(TEXT("Installed RE9 loaded"), Browser->Library.IsValid())) return false;
	auto* Settings = GetMutableDefault<URE2UEBrowserSettings>();
	const auto OriginalTypes = Settings->DefaultVisibleAssetTypes;
	FPropertyChangedEvent Changed(FindFProperty<FProperty>(Settings->GetClass(), GET_MEMBER_NAME_CHECKED(URE2UEBrowserSettings, DefaultVisibleAssetTypes)));
	Settings->DefaultVisibleAssetTypes.AddUnique(TEXT("tex"));
	Settings->OnSettingChanged().Broadcast(Settings, Changed);
	ON_SCOPE_EXIT
	{
		Settings->DefaultVisibleAssetTypes = OriginalTypes;
		Settings->OnSettingChanged().Broadcast(Settings, Changed);
	};
	Browser->Navigate(TEXT("Weapons/Pistols"));
	Browser->FilterValues[0].Reset();
	Browser->FilterValues[0].Add(TEXT("tex"), true);
	Browser->ApplyFilters();
	for (const TCHAR* Suffix : {TEXT("albd"), TEXT("atoc"), TEXT("msr"), TEXT("nrmr")})
	{
		const FString Key = FString(TEXT("RE9|RE9|character/wp/wp01/0100/00/wp0100_00_customa_")) + Suffix + TEXT(".tex||");
		auto Entry = Browser->Library->ByKey.FindRef(Key);
		if (!TestTrue(TEXT("Visible texture card"), Browser->Visible.Contains(Entry))) return false;
		Browser->SetAssetItemSelection(Entry, true);
	}
	auto Request = Browser->SelectionRequest();
	if (!TestEqual(TEXT("Four selected cards in primary request"), Request.AssetKeys.Num(), 4)) return false;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE9Acceptance/Operations/BatchWindow");
	Request.bReplaceExisting = true;
	WithImportConfirmation([&] { Browser->Submit(Request, false); });
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	const FString Id = Browser->LastTask;
	if (!TestNotNull(TEXT("Task submitted"), Service->FindTask(Id)) || !TestTrue(TEXT("Native task window opened"), !Browser->Windows.IsEmpty())) return false;
	auto Window = Browser->Windows.Last().Pin().ToSharedRef();
	const FText Caption = NSLOCTEXT("RE2UE", "Cancel", "Cancel");
	TSharedPtr<SButton> Cancel;
	TArray<TSharedRef<SWidget>> Pending{Window->GetContent()};
	while (!Pending.IsEmpty() && !Cancel)
	{
		const auto Widget = Pending.Pop();
		if (Widget->GetTypeAsString() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Widget)->GetText().EqualTo(Caption))
		{
			auto Parent = Widget->GetParentWidget();
			while (Parent && Parent->GetTypeAsString() != TEXT("SButton")) Parent = Parent->GetParentWidget();
			Cancel = StaticCastSharedPtr<SButton>(Parent);
		}
		auto* Children = Widget->GetChildren();
		for (int32 Index = 0; Index < Children->Num(); ++Index) Pending.Add(Children->GetChildAt(Index));
	}
	if (!TestTrue(TEXT("Found Cancel in task window"), Cancel.IsValid())) return false;
	const double Deadline = FPlatformTime::Seconds() + 180;
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>([this, Browser, Window, Service, Id, Cancel, Deadline, bClicked = false]() mutable
	{
		const auto& Task = *Service->FindTask(Id);
		int32 Done = 0, Cancelled = 0;
		for (const auto& Item : Task.Items)
		{
			Done += Item.Outcome == EREItemOutcome::Imported;
			Cancelled += Item.Outcome == EREItemOutcome::Cancelled;
		}
		if (Task.State == ERETaskState::Preparing || Task.State == ERETaskState::Running)
		{
			if (FPlatformTime::Seconds() > Deadline)
			{
				Service->CancelTask(Id);
				AddError(TEXT("Timed out waiting for RE9 batch"));
			}
			else
			{
				if (Done && !bClicked && Cancel->IsEnabled())
				{
					Cancel->SimulateClick();
					bClicked = true;
				}
				return false;
			}
		}
		TestTrue(TEXT("Cancel invoked after a real primary asset was saved"), bClicked && Done > 0 && Cancelled > 0);
		TestEqual(TEXT("Task counts primary requests"), Task.Total, 4);
		TestEqual(TEXT("All primary items accounted for"), Done + Cancelled, 4);
		AddInfo(FString::Printf(TEXT("Primary items: %d imported, %d cancelled"), Done, Cancelled));
		Window->RequestDestroyWindow();
		if (const auto* Imported = Task.Items.FindByPredicate([](const auto& Item) { return Item.Outcome == EREItemOutcome::Imported; }))
		{
			Browser->ClearAssetSelection();
			Browser->SetAssetItemSelection(Browser->Library->ByKey.FindChecked(Imported->Key), true);
			Browser->ShowEntryResults();
			auto Detail = Browser->Windows.Last().Pin().ToSharedRef();
			const FString Report = StaticCastSharedRef<SMultiLineEditableTextBox>(Detail->GetContent())->GetText().ToString();
			TestTrue(TEXT("Dependency window locates selected source and saved asset"), Report.Contains(Imported->Key) && Report.Contains(Imported->MainAsset) && Report.Contains(TEXT(".tex.250813143")));
			Detail->RequestDestroyWindow();
		}
		Browser->Shutdown();
		return true;
	}));
	return true;
}
