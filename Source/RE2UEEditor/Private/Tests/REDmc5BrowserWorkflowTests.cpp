#include "UI/SREAssetBrowser.h"
#include "UI/ImportOptions/SREImportOptionsWindow.h"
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
#include "ImageUtils.h"
#include "RHI.h"
#include "Misc/FileHelper.h"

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
		int32 Pages = 0;
		TSharedPtr<SCheckBox> NextPage;
		const FName NextTag(*FString::Printf(TEXT("RE2UE.ImportPage.%d"), Page + 1));
		for (int32 I = 0; I < Widgets.Num(); ++I)
		{
			if (Widgets[I]->GetTag() == NextTag) NextPage = StaticCastSharedRef<SCheckBox>(Widgets[I]);
			Pages += Widgets[I]->GetTag().ToString().StartsWith(TEXT("RE2UE.ImportPage."));
			if (Widgets[I]->GetTag() == TEXT("RE2UE.ConfirmImport"))
			{
				TestFalse(TEXT("Chain and locomotion targets are required"), Widgets[I]->IsEnabled());
			}
			FChildren* Children = Widgets[I]->GetChildren();
			for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
		}
		TestEqual(TEXT("Mixed selection groups all seven formats and common settings"), Pages, 8);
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
	WithImportConfirmation([&] { bConfirmed = Browser->ShowImportOptions(Request); });
	TestTrue(TEXT("Standalone texture opens and confirms"), bConfirmed);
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
	Window->RequestDestroyWindow();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESourceOptionsWindowTest, "RE2UE.UI.RealSourceOptions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRESourceOptionsWindowTest::RunTest(const FString&)
{
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Game = Library->Id = TEXT("DD2");
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("MOTBANK_VERSION"), TEXT("4")},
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
			bool bClip = false, bConfirmEnabled = false;
			for (int32 I = 0; I < Widgets.Num(); ++I)
			{
				bClip |= Widgets[I]->GetTag() == TEXT("RE2UE.MotionClip");
				if (Widgets[I]->GetTag() == TEXT("RE2UE.ConfirmImport")) bConfirmEnabled = Widgets[I]->IsEnabled();
				auto* Children = Widgets[I]->GetChildren();
				for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
			}
			if (bMotion && !bClip && Ticks < 360) return;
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
		if (!bMotion)
		{
			TStrongObjectPtr<USkeleton> Incompatible(NewObject<USkeleton>());
			Request.MeshSkeleton = Incompatible->GetPathName();
			int32 WaitTicks = 0;
			const auto CheckConflict = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
			{
				const auto Dialog = Slate.GetActiveModalWindow().ToSharedRef();
				TArray<TSharedRef<SWidget>> Widgets{Dialog};
				bool bFoundConflict = false;
				++WaitTicks;
				for (int32 I = 0; I < Widgets.Num(); ++I)
				{
					if (Widgets[I]->GetTag() == TEXT("RE2UE.ConfirmImport"))
					{
						// ModalLoopTick fires before the first Slate attribute update. Exercise the click guard, then check the rendered button.
						if (WaitTicks == 1) StaticCastSharedRef<SButton>(Widgets[I])->SimulateClick();
						else TestFalse(TEXT("Pending or incompatible skeleton blocks confirmation"), Widgets[I]->IsEnabled());
					}
					if (Widgets[I]->GetTypeAsString() == TEXT("STextBlock"))
						bFoundConflict |= StaticCastSharedRef<STextBlock>(Widgets[I])->GetText().ToString().StartsWith(Source + TEXT(" — "));
					auto* Children = Widgets[I]->GetChildren();
					for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
				}
				if ((!bFoundConflict || WaitTicks == 1) && WaitTicks < 240) return;
				TestTrue(TEXT("Dialog identifies the conflicting mesh before import"), bFoundConflict);
				Dialog->RequestDestroyWindow();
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
    bool CheckDrop(const FString& Package, const FString& Game, const FString& Source, const FString& Folder);
};

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FREDmc5BrowserDropTest, FREBrowserDropWorkflow, "RE2UE.DMC5.Browser.DropAndPlace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRE4BrowserDropTest, FREBrowserDropWorkflow, "RE2UE.RE4.Browser.DropAndPlace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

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

