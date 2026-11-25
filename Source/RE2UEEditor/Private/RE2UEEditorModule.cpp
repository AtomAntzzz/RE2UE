#include "RE2UELog.h"
#include "Modules/ModuleManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "Misc/CoreDelegates.h"
#include "Integration/REContentBrowserDrop.h"
#include "Integration/REAutomation.h"
#include "UI/SREAssetBrowser.h"
#include "UI/SRELibraryCreator.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "ToolMenus.h"
#include "HAL/IConsoleManager.h"

DEFINE_LOG_CATEGORY(LogRE2UE);

class FRE2UEEditorModule : public IModuleInterface
{
	void* FreeImageHandle = nullptr;
	FREContentBrowserDrop Drop;
	FREAutomation Automation;
	FDelegateHandle ThumbnailPreExit;
	IConsoleObject* OpenCommand = nullptr;
	TWeakPtr<SDockTab> BrowserTab;
	TWeakPtr<SREAssetBrowser> Browser;

	void RegisterMenus()
	{
		FToolMenuOwnerScoped Owner(this);
		const FToolMenuEntry Entry = FToolMenuEntry::InitMenuEntry(TEXT("REAssetBrowser"),
		    NSLOCTEXT("RE2UE", "BrowserTitle", "RE Asset Browser"),
		    NSLOCTEXT("RE2UE", "BrowseAndImportREAssets", "Browse and import RE assets"),
		    FSlateIcon(TEXT("ContentBrowser"), TEXT("ContentBrowser.TabIcon")),
		    FUIAction(FExecuteAction::CreateLambda(
		        [] { FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("REAssetBrowser"))); })));
		auto* Menus = UToolMenus::Get();
		Menus->ExtendMenu(TEXT("LevelEditor.MainMenu.Window"))->FindOrAddSection(TEXT("GetContent")).AddEntry(Entry);
		Menus->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"))->FindOrAddSection(TEXT("RE2UE")).AddEntry(Entry);
	}

public:
	virtual void StartupModule() override
	{
		FreeImageHandle = FPlatformProcess::GetDllHandle(
		    *(FPaths::EngineDir() / TEXT("Binaries/ThirdParty/FreeImage/Win64/FreeImage.dll")));
		checkf(FreeImageHandle, TEXT("RE2UE requires the engine FreeImage library"));

		ThumbnailPreExit = FCoreDelegates::OnEnginePreExit.AddStatic(&SRELibraryCreator::StopThumbnailList);
		Drop.Register();
		Automation.Register();
		FGlobalTabmanager::Get()
		    ->RegisterNomadTabSpawner(TEXT("REAssetBrowser"),
		        FOnSpawnTab::CreateLambda(
		            [this](const FSpawnTabArgs&)
		{
			auto Widget = SNew(SREAssetBrowser);
			Browser = Widget;
			auto Tab = SNew(SDockTab).TabRole(ETabRole::NomadTab)[Widget];
			BrowserTab = Tab;
			return Tab;
		}))
		    .SetDisplayName(NSLOCTEXT("RE2UE", "BrowserTitle", "RE Asset Browser"))
		    .SetIcon(FSlateIcon(TEXT("ContentBrowser"), TEXT("ContentBrowser.TabIcon")))
		    .SetMenuType(ETabSpawnerMenuType::Hidden);
		OpenCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("RE2UE.Open"),
		    TEXT("Open RE Asset Browser"),
		    FConsoleCommandDelegate::CreateLambda(
		        [] { FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("REAssetBrowser"))); }));
		UToolMenus::RegisterStartupCallback(
		    FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FRE2UEEditorModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
		FCoreDelegates::OnEnginePreExit.Remove(ThumbnailPreExit);
		SRELibraryCreator::StopThumbnailList();
		Drop.Unregister();
		Automation.Unregister();
		UToolMenus::UnRegisterStartupCallback(this);
		UToolMenus::UnregisterOwner(this);
		if (auto Widget = Browser.Pin())
		{
			Widget->Shutdown();
		}
		if (auto Tab = BrowserTab.Pin())
		{
			Tab->RequestCloseTab();
		}
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TEXT("REAssetBrowser"));
		IConsoleManager::Get().UnregisterConsoleObject(OpenCommand);
		FPlatformProcess::FreeDllHandle(FreeImageHandle);
	}
};

IMPLEMENT_MODULE(FRE2UEEditorModule, RE2UEEditor)
