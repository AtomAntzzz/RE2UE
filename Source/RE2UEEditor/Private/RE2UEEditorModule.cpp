#include "Modules/ModuleManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "Integration/REContentBrowserDrop.h"
#include "Integration/REAutomation.h"
#include "UI/SREAssetBrowser.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "ToolMenus.h"
#include "HAL/IConsoleManager.h"

class FRE2UEEditorModule : public IModuleInterface
{
    void* FreeImageHandle = nullptr;
    FREContentBrowserDrop Drop;
    FREAutomation Automation;
    IConsoleObject* OpenCommand = nullptr;
    TWeakPtr<SDockTab> BrowserTab;
    TWeakPtr<SREAssetBrowser> Browser;
    void RegisterMenus()
    {
        FToolMenuOwnerScoped Owner(this);
        UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Window"));
        Menu->FindOrAddSection(TEXT("WindowLayout")).AddMenuEntry(TEXT("REAssetBrowser"), FText::FromString(TEXT("RE Asset Browser")),
            FText::FromString(TEXT("浏览和导入 RE 资产")), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("REAssetBrowser"))); })));
    }
public:
    virtual void StartupModule() override
    {
        FreeImageHandle = FPlatformProcess::GetDllHandle(*(FPaths::EngineDir() / TEXT("Binaries/ThirdParty/FreeImage/Win64/FreeImage.dll")));
        checkf(FreeImageHandle, TEXT("RE2UE requires the engine FreeImage library"));
        Drop.Register();
        Automation.Register();
        FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TEXT("REAssetBrowser"), FOnSpawnTab::CreateLambda([this](const FSpawnTabArgs&)
        {
            auto Widget=SNew(SREAssetBrowser); Browser=Widget;
            auto Tab = SNew(SDockTab).TabRole(ETabRole::NomadTab)[Widget];
            BrowserTab = Tab;
            return Tab;
        })).SetDisplayName(FText::FromString(TEXT("RE Asset Browser")));
        OpenCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("RE2UE.Open"), TEXT("Open RE Asset Browser"),
            FConsoleCommandDelegate::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("REAssetBrowser"))); }));
        UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this,&FRE2UEEditorModule::RegisterMenus));
    }
    virtual void ShutdownModule() override
    {
        Drop.Unregister();
        Automation.Unregister();
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
        if (auto Widget = Browser.Pin()) Widget->Shutdown();
        if (auto Tab = BrowserTab.Pin()) Tab->RequestCloseTab();
        FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TEXT("REAssetBrowser"));
        IConsoleManager::Get().UnregisterConsoleObject(OpenCommand);
        FPlatformProcess::FreeDllHandle(FreeImageHandle);
    }
};
IMPLEMENT_MODULE(FRE2UEEditorModule, RE2UEEditor)
