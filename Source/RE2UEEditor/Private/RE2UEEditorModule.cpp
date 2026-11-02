#include "RE2UELog.h"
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
#include "Styling/SlateStyle.h"
#include "Styling/SlateStyleRegistry.h"
#include "Brushes/SlateImageBrush.h"

DEFINE_LOG_CATEGORY(LogRE2UE);

class FRE2UEEditorModule : public IModuleInterface
{
	void* FreeImageHandle = nullptr;
	FREContentBrowserDrop Drop;
	FREAutomation Automation;
	IConsoleObject* OpenCommand = nullptr;
	TWeakPtr<SDockTab> BrowserTab;
	TWeakPtr<SREAssetBrowser> Browser;
	TSharedPtr<FSlateStyleSet> Style;

	void RegisterMenus()
	{
		FToolMenuOwnerScoped Owner(this);
		for (const TCHAR* Name : {TEXT("LevelEditor.MainMenu.Window"), TEXT("LevelEditor.MainMenu.Tools")})
		{
			UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(Name);
			Menu->FindOrAddSection(TEXT("RE2UE"))
			    .AddMenuEntry(TEXT("REAssetBrowser"),
			        NSLOCTEXT("RE2UE", "BrowserTitle", "RE Asset Browser"),
			        NSLOCTEXT("RE2UE", "BrowseAndImportREAssets", "Browse and import RE assets"),
			        FSlateIcon(TEXT("ContentBrowser"), TEXT("ContentBrowser.TabIcon")),
			        FUIAction(FExecuteAction::CreateLambda(
			            [] { FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("REAssetBrowser"))); })));
		}
	}

public:
	virtual void StartupModule() override
	{
		FreeImageHandle = FPlatformProcess::GetDllHandle(
		    *(FPaths::EngineDir() / TEXT("Binaries/ThirdParty/FreeImage/Win64/FreeImage.dll")));
		checkf(FreeImageHandle, TEXT("RE2UE requires the engine FreeImage library"));
		Style = MakeShared<FSlateStyleSet>(TEXT("RE2UE"));
		const FString Icons = FPaths::EngineContentDir() / TEXT("Slate/Starship/SourceControl/Status");
		Style->Set("Source", new FSlateVectorImageBrush(Icons / TEXT("RevisionControl.svg"), FVector2D(16)));
		Style->Set("Source.Connected",
		    new FSlateVectorImageBrush(
		        Icons / TEXT("RevisionControlBadgeConnected.svg"), FVector2D(16), FStyleColors::Success));
		Style->Set("Source.Warning",
		    new FSlateVectorImageBrush(
		        Icons / TEXT("RevisionControlBadgeWarning.svg"), FVector2D(16), FStyleColors::Warning));
		FSlateStyleRegistry::RegisterSlateStyle(*Style);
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
		    .SetIcon(FSlateIcon(TEXT("ContentBrowser"), TEXT("ContentBrowser.TabIcon")));
		OpenCommand = IConsoleManager::Get().RegisterConsoleCommand(TEXT("RE2UE.Open"),
		    TEXT("Open RE Asset Browser"),
		    FConsoleCommandDelegate::CreateLambda(
		        [] { FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("REAssetBrowser"))); }));
		UToolMenus::RegisterStartupCallback(
		    FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FRE2UEEditorModule::RegisterMenus));
	}

	virtual void ShutdownModule() override
	{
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
		FSlateStyleRegistry::UnRegisterSlateStyle(*Style);
		Style.Reset();
		FPlatformProcess::FreeDllHandle(FreeImageHandle);
	}
};

IMPLEMENT_MODULE(FRE2UEEditorModule, RE2UEEditor)
