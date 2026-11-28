#include "UI/SREAssetBrowser.h"
#include "Integration/REContentBrowserDrop.h"
#include "RE2UESubsystem.h"
#include "ContentBrowserDataSubsystem.h"
#include "Editor.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "IContentBrowserDataModule.h"
#include "Misc/AutomationTest.h"

#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SButton.h"
#include "ImageUtils.h"
#include "RHI.h"
#include "Misc/FileHelper.h"

static void WithImportConfirmation(TFunctionRef<void()> Open)
{
	auto& Slate = FSlateApplication::Get();
	const FDelegateHandle Handle = Slate.GetOnModalLoopTickEvent().AddLambda([&Slate](float)
	{
		const auto Window = Slate.GetActiveModalWindow();
		if (!Window) return;
		TArray<TSharedRef<SWidget>> Widgets = {Window.ToSharedRef()};
		for (int32 I = 0; I < Widgets.Num(); ++I)
		{
			if (Widgets[I]->GetTag() == TEXT("RE2UE.ConfirmImport"))
			{
				StaticCastSharedRef<SButton>(Widgets[I])->SimulateClick();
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREImportOptionsTest, "RE2UE.UI.ImportOptions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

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
	for (const TCHAR* Type : {TEXT("mesh"), TEXT("motlist"), TEXT("chain2"), TEXT("motfsm2")})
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
		if (++Ticks != 3) return;
		const auto Dialog = Slate.GetActiveModalWindow().ToSharedRef();
		TArray<TSharedRef<SWidget>> Widgets = {Dialog};
		int32 Pickers = 0;
		for (int32 I = 0; I < Widgets.Num(); ++I)
		{
			Pickers += Widgets[I]->GetType() == TEXT("SObjectPropertyEntryBox");
			if (Widgets[I]->GetTag() == TEXT("RE2UE.ConfirmImport"))
			{
				TestFalse(TEXT("Chain and locomotion targets are required"), Widgets[I]->IsEnabled());
			}
			FChildren* Children = Widgets[I]->GetChildren();
			for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
		}
		TestEqual(TEXT("Mixed selection shows all four target pickers"), Pickers, 4);
		if (!GUsingNullRHI)
		{
			TArray<FColor> Pixels;
			FIntVector Size;
			if (TestTrue(TEXT("Capture import options"), Slate.TakeScreenshot(Dialog, Pixels, Size)))
			{
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
				FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("ImportOptions.png")));
			}
		}
		Dialog->RequestDestroyWindow();
	});
	TestFalse(TEXT("Closing options cancels import"), Browser->ShowImportOptions(Request));
	Slate.GetOnModalLoopTickEvent().Remove(Handle);
	TestTrue(TEXT("Modal dialog opened"), Ticks > 0);
	Request.AssetKeys = {TEXT("mesh")};
	bool bConfirmed = false;
	WithImportConfirmation([&] { bConfirmed = Browser->ShowImportOptions(Request); });
	TestTrue(TEXT("Mesh can import with generated Skeleton"), bConfirmed);
	Window->RequestDestroyWindow();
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

