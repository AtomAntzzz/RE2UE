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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5BrowserDropTest, "RE2UE.DMC5.Browser.DropAndPlace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FREDmc5BrowserDropTest::RunTest(const FString&)
{
    const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_BROWSER_PACKAGE"));
    if (Package.IsEmpty())
    {
        AddWarning(TEXT("Set RE2UE_TEST_DMC5_BROWSER_PACKAGE to run the installed DMC5 browser workflow"));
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
    if (!TestTrue(TEXT("Loaded installed DMC5 library"), Browser->Library.IsValid() && Browser->Library->Game == TEXT("DMC5"))) return false;
    const FString Key = TEXT("DMC5|DMC5|character/orb/orb000_low/orb000_0_low.mesh||");
    const auto Entry = Browser->Library->ByKey.FindRef(Key);
    if (!TestTrue(TEXT("Catalog contains the orb model"), Entry.IsValid())) return false;
    Browser->Navigate(Entry->Category);
    Browser->SetAssetItemSelection(Entry, true);
    if (!TestTrue(TEXT("Card selected in native browser"), Browser->SelectionRequest().AssetKeys.Contains(Key))) return false;
    const FPointerEvent Mouse(0, FVector2D::ZeroVector, FVector2D::ZeroVector, TSet<FKey>{EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0, FModifierKeysState());
    const auto Op = StaticCastSharedPtr<FREAssetDragDropOp>(Browser->BeginDrag(FGeometry(), Mouse).GetDragDropContent());
    const FString Folder = TEXT("/Game/RE2UEAcceptance/DMC5_Browser24901913");
    const FName Target = IContentBrowserDataModule::Get().GetSubsystem()->ConvertInternalPathToVirtual(FName(*Folder));
    if (!TestTrue(TEXT("Content Browser accepts native card drag"), FREContentBrowserDrop::CanAccept(Op, TArray<FName>{Target}))) return false;
    Browser->bOverride = false;
    Op->Import(true, Folder);
    const double Deadline = FPlatformTime::Seconds() + 180;
    auto Check = [this, Browser, Folder, Deadline, bPlacing = false]() mutable
    {
        auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
        const FRETaskResult* Task = Service->FindTask(Browser->LastTask);
        if (!TestNotNull(TEXT("Browser submitted import"), Task)) return true;
        if (Task->State == ERETaskState::Preparing || Task->State == ERETaskState::Running)
        {
            if (FPlatformTime::Seconds() < Deadline) return false;
            Service->CancelTask(Browser->LastTask);
            AddError(TEXT("DMC5 browser import timed out"));
            return true;
        }
        if (!TestEqual(TEXT("One selected source"), Task->Items.Num(), 1)) return true;
        const auto& Row = Task->Items[0];
        if (!TestTrue(TEXT("Flat destination contains the imported main mesh"), Row.MainAsset.StartsWith(Folder / TEXT("SM_orb000_0_low")))) return true;
        if (!bPlacing)
        {
            bPlacing = true;
            Browser->Tick(FGeometry(), FPlatformTime::Seconds(), 0);
            Browser->RunSelection(false, true, Folder, false, true);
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

