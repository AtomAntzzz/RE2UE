#include "Misc/AutomationTest.h"
#include "UI/SREAssetBrowser.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "ImageUtils.h"
#include "ISettingsModule.h"
#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Misc/FileHelper.h"
#include "Library/RE2UEBrowserSettings.h"
#include "UObject/UnrealType.h"
#include "PropertyEditorUtils.h"
#include "Framework/MultiBox/MultiBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Input/SMenuAnchor.h"
#include "Filters/SBasicFilterBar.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Widgets/Layout/SWrapBox.h"

class FRETestFilterBar : public SBasicFilterBar<FString>
{
public:
	using FNativeFilter = SBasicFilterBar<FString>::SFilter;
};

class FRETestFilter : public FRETestFilterBar::FNativeFilter
{
public:
	using FNativeFilter = FRETestFilterBar::FNativeFilter;

	static void EnableAll(FNativeFilter& Filter)
	{
		(Filter.*&FRETestFilter::EnableAllFilters)();
	}
	static void EnableOnlyThis(FNativeFilter& Filter)
	{
		(Filter.*&FRETestFilter::EnableOnly)();
	}
	static void Remove(FNativeFilter& Filter)
	{
		(Filter.*&FRETestFilter::RemoveFilter)();
	}
};

// Build native submenus without opening desktop windows during automation.
class FRETestMenuAnchor : public SMenuAnchor
{
public:
	static TSharedRef<SWidget> BuildMenu(SMenuAnchor& Anchor)
	{
		return (Anchor.*&FRETestMenuAnchor::OnGetMenuContent).Execute();
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBrowserFiltersTest, "RE2UE.UI.BrowserFilters", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBrowserFiltersTest::RunTest(const FString&)
{
	auto Browser = SNew(SREAssetBrowser);
	if (Browser->Loading.IsValid())
	{
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
	}
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	const FConfigFile SavedSettings = *GConfig->FindConfigFile(Config);
	Browser->Library = MakeShared<FREAssetLibrary>();
	Browser->Library->Id = TEXT("RE2UE_FilterFixture");
	Browser->Library->FileTypeWhiteList = {TEXT("mesh"), TEXT("tex"), TEXT("mdf2")};
	FString Error;
	TestTrue(TEXT("Parse filter fixture"),
	    Browser->Library->ParseCatalog(TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\n") TEXT("a.mesh\tMesh\tCharacters\tHero, Common\t\t\n")
	                                       TEXT("b.tex\tTexture\tItems\tWeapon, Common\t\t\n") TEXT("c.mdf2\tMaterial\tOther\tHeroic\t\t\n"),
	        Error));
	Browser->FilterQuery = FRELibraryQuery();
	Browser->bShowFolders = false;
	Browser->bHorizontalFilterLayout = false;
	Browser->BuildFilterOptions();
	Browser->Refresh();

	// Execute the actual menu actions, without relying on private filter storage.
	TMap<FString, FUIAction> Actions;
	const FString SelectionLabel = NSLOCTEXT("RE2UE", "FilterBySelection", "Filter by Selection").ToString();
	TFunction<bool(const TSharedRef<SWidget>&, const FString&)> HasText = [&](const TSharedRef<SWidget>& Widget, const FString& Text)
	{
		if (Widget->GetType() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Widget)->GetText().ToString() == Text)
		{
			return true;
		}
		for (int32 Index = 0; Index < Widget->GetChildren()->Num(); ++Index)
		{
			if (HasText(Widget->GetChildren()->GetChildAt(Index), Text))
			{
				return true;
			}
		}
		return false;
	};
	TFunction<void(const TSharedRef<SWidget>&)> FindActions = [&](const TSharedRef<SWidget>& Widget)
	{
		if (Widget->GetType() == TEXT("SMenuEntryBlock"))
		{
			for (const FString& Type :
			    {FString(TEXT("mesh")), FString(TEXT("tex")), FString(TEXT("Characters")), FString(TEXT("Items")), FString(TEXT("Hero")), FString(TEXT("Weapon")), SelectionLabel})
			{
				if (HasText(Widget, Type))
				{
					Actions.Add(Type, StaticCastSharedRef<SMultiBlockBaseWidget>(Widget)->GetBlock()->GetDirectActions());
				}
			}
		}
		if (Widget->GetType() == TEXT("SMenuAnchor"))
		{
			FindActions(FRETestMenuAnchor::BuildMenu(*StaticCastSharedRef<SMenuAnchor>(Widget)));
		}
		for (int32 Index = 0; Index < Widget->GetChildren()->Num(); ++Index)
		{
			FindActions(Widget->GetChildren()->GetChildAt(Index));
		}
	};
	FindActions(Browser->FilterMenu());
	if (TestEqual(TEXT("Type, selection and both Advanced groups have actions"), Actions.Num(), 7))
	{
		Actions[TEXT("mesh")].ExecuteAction.Execute();
		Actions[TEXT("tex")].ExecuteAction.Execute();
		TestEqual(TEXT("Selecting a second type keeps the first checked"), Actions[TEXT("mesh")].GetCheckState(), ECheckBoxState::Checked);
		TestEqual(TEXT("Second type checked"), Actions[TEXT("tex")].GetCheckState(), ECheckBoxState::Checked);
		TestEqual(TEXT("Each selected type has its own filter chip"), Browser->FilterChips->GetChildren()->Num(), 2);
		TestEqual(TEXT("Same-group filters match either type"), Browser->Visible.Num(), 2);
		Actions[TEXT("tex")].ExecuteAction.Execute();
		TestEqual(TEXT("Removing one type retains the other"), Actions[TEXT("mesh")].GetCheckState(), ECheckBoxState::Checked);
		TestEqual(TEXT("Only the mesh remains"), Browser->Visible.Num(), 1);
		if (Browser->Visible.Num() == 1)
		{
			TestEqual(TEXT("Remaining asset type"), Browser->Visible[0]->Type, FString(TEXT("mesh")));
		}
		// Return to the unfiltered state before exercising the two Advanced submenus.
		if (Actions[TEXT("mesh")].GetCheckState() == ECheckBoxState::Checked)
		{
			Actions[TEXT("mesh")].Execute();
		}
		Actions[TEXT("Characters")].Execute();
		Actions[TEXT("Items")].Execute();
		TestEqual(TEXT("Advanced Category retains its first selection"), Actions[TEXT("Characters")].GetCheckState(), ECheckBoxState::Checked);
		TestEqual(TEXT("Both categories contribute results"), Browser->Visible.Num(), 2);
		Actions[TEXT("Hero")].Execute();
		Actions[TEXT("Weapon")].Execute();
		TestEqual(TEXT("Advanced Tags retains its first selection"), Actions[TEXT("Hero")].GetCheckState(), ECheckBoxState::Checked);
		TestEqual(TEXT("Both tags match within the selected categories"), Browser->Visible.Num(), 2);
		TestEqual(TEXT("All four Advanced selections have independent chips"), Browser->FilterChips->GetChildren()->Num(), 4);
		if (Browser->FilterChips->GetChildren()->Num() == 4)
		{
			auto First = StaticCastSharedRef<FRETestFilterBar::FNativeFilter>(Browser->FilterChips->GetChildren()->GetChildAt(0));
			First->SetEnabled(false);
			TestEqual(TEXT("Disabling a chip retains its menu check"), Actions[TEXT("Characters")].GetCheckState(), ECheckBoxState::Checked);
			TestEqual(TEXT("Disabled chip remains pinned"), Browser->FilterChips->GetChildren()->Num(), 4);
			TestEqual(TEXT("Disabling one category keeps the other active"), Browser->Visible.Num(), 1);
			FRETestFilter::EnableAll(*First);
			TestEqual(TEXT("Enable all restores both matching assets"), Browser->Visible.Num(), 2);
			FRETestFilter::EnableOnlyThis(*First);
			TestEqual(TEXT("Enable only leaves every chip pinned"), Browser->FilterChips->GetChildren()->Num(), 4);
			TestEqual(TEXT("Enable only restricts to one category"), Browser->Visible.Num(), 1);
			FRETestFilter::EnableAll(*First);
			FRETestFilter::Remove(*First);
			TestEqual(TEXT("Removing a chip removes only that value"), Browser->FilterChips->GetChildren()->Num(), 3);
			TestEqual(TEXT("Removing a chip unchecks its menu item"), Actions[TEXT("Characters")].GetCheckState(), ECheckBoxState::Unchecked);
			TestEqual(TEXT("Other value in the same group stays checked"), Actions[TEXT("Items")].GetCheckState(), ECheckBoxState::Checked);
			Actions[TEXT("Characters")].Execute();
			Browser->bHorizontalFilterLayout = true;
			Browser->UpdateNavigation();
			TestEqual(TEXT("Horizontal layout preserves all four selections"), Browser->HorizontalFilterChips->GetChildren()->Num(), 4);
			Browser->bHorizontalFilterLayout = false;
			Browser->UpdateNavigation();
		}
		Actions[TEXT("Items")].Execute();
		TestEqual(TEXT("Different groups intersect"), Browser->Visible.Num(), 1);
		if (Browser->Visible.Num() == 1)
		{
			TestEqual(TEXT("Remaining category"), Browser->Visible[0]->Category, FString(TEXT("Characters")));
		}
		Actions[TEXT("Characters")].Execute();
		Actions[TEXT("Hero")].Execute();
		Actions[TEXT("Weapon")].Execute();
		for (const auto& Entry : Browser->Visible)
		{
			Browser->SetAssetItemSelection(Entry, Entry->Type == TEXT("mesh") || Entry->Type == TEXT("tex"));
		}
		TestTrue(TEXT("Filter by selection accepts multiple asset types"), Actions[SelectionLabel].Execute());
		TestEqual(TEXT("Selection filtering pins both types"), Browser->FilterChips->GetChildren()->Num(), 2);
		TestEqual(TEXT("Selection filtering matches both types"), Browser->Visible.Num(), 2);
	}
	// Exercise a project settings edit with the original package whitelist still in place.
	auto* Settings = GetMutableDefault<URE2UEBrowserSettings>();
	const auto OriginalTypes = Settings->DefaultVisibleAssetTypes;
	FPropertyChangedEvent Changed(FindFProperty<FProperty>(Settings->GetClass(), GET_MEMBER_NAME_CHECKED(URE2UEBrowserSettings, DefaultVisibleAssetTypes)));
	for (auto& Group : Browser->FilterValues) Group.Reset();
	Browser->ApplyFilters();
	Browser->Library->FileTypeWhiteList = {TEXT("mesh")};
	TestTrue(TEXT("Parse installed package with extraction-only movies"), Browser->Library->ParseCatalog(
	    TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\n")
	    TEXT("a.mesh\tMesh\tModels\t\t\t\nb.mov\tMovie\tVideos\t\t\t\nc.tex\tTexture\tTextures\t\t\t\n"), Error));
	Settings->DefaultVisibleAssetTypes = {TEXT(" customtype ")};
	TArray<UObject*> Containers{Settings};
	FString OptionsFunction = Changed.Property->GetMetaData(TEXT("GetOptions"));
	TArray<FString> Options;
	PropertyEditorUtils::GetPropertyOptions(Containers, OptionsFunction, Options, nullptr);
	TestTrue(TEXT("Picker offers unselected formats"), Options.Contains(TEXT("mesh")) && Options.Contains(TEXT("tex")) && Options.Contains(TEXT("strands")));
	TestTrue(TEXT("Picker retains configured library extensions"), Options.Contains(TEXT("customtype")));
	Settings->DefaultVisibleAssetTypes = {TEXT("mesh"), TEXT(" MOV ")};
	Settings->OnSettingChanged().Broadcast(Settings, Changed);
	TestEqual(TEXT("Existing browser shows model and formerly hidden movie"), Browser->Visible.Num(), 2);
	TestTrue(TEXT("Movie category appears"), Browser->Library->Directories.Contains(TEXT("Videos")));
	TestFalse(TEXT("Dependency-only folder stays hidden"), Browser->Library->Directories.Contains(TEXT("Textures")));
	TestEqual(TEXT("Index still contains all dependency keys"), Browser->Library->ByKey.Num(), 3);
	TestEqual(TEXT("Package whitelist stays intact"), Browser->Library->FileTypeWhiteList.Num(), 1);
	Settings->DefaultVisibleAssetTypes.Reset();
	Settings->OnSettingChanged().Broadcast(Settings, Changed);
	TestTrue(TEXT("An explicitly empty project selection shows no assets"), Browser->Visible.IsEmpty());
	Settings->DefaultVisibleAssetTypes = {TEXT("tex")};
	Settings->OnSettingChanged().Broadcast(Settings, Changed);
	TestEqual(TEXT("Texture opt-in updates the existing browser"), Browser->Visible.Num(), 1);
	if (!Browser->Visible.IsEmpty()) TestEqual(TEXT("Texture row"), Browser->Visible[0]->Type, FString(TEXT("tex")));
	Settings->DefaultVisibleAssetTypes = OriginalTypes;
	Settings->OnSettingChanged().Broadcast(Settings, Changed);
	// Optional real PRAGMATA fixture. Exercise the same package load and thumbnail cache used by the grid.
	const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PRAGMATA_BROWSER_PACKAGE"));
	if (!Package.IsEmpty())
	{
		Browser->LoadAssetLibrary(Package, false);
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
		Browser->FilterValues[0].Add(TEXT("mov"), true);
		Browser->ApplyFilters();
		Browser->SetViewType(EREAssetViewType::Grid);
		TestEqual(TEXT("All PRAGMATA movies are visible"), Browser->Visible.Num(), 112);
		TArray<TSharedPtr<FREThumbnail>> Thumbnails;
		for (const auto& Entry : Browser->Visible)
		{
			Thumbnails.Add(Browser->Thumbnails->Request(Package, Browser->Library->ThumbnailMember(*Entry)));
		}
		const double Deadline = FPlatformTime::Seconds() + 60.0;
		while (Thumbnails.ContainsByPredicate([](const auto& Item) { return !Item->Brush && Item->Error.IsEmpty(); })
		    && FPlatformTime::Seconds() < Deadline)
		{
			Browser->Thumbnails->Tick();
			FPlatformProcess::Sleep(0.005f);
		}
		TestFalse(TEXT("Every visible movie has a decoded Slate brush"), Thumbnails.ContainsByPredicate([](const auto& Item) { return !Item->Brush; }));
		auto Window = SNew(SWindow).Title(FText::FromString(TEXT("RE Asset Browser — PRAGMATA"))).ClientSize(FVector2D(1060, 660))[Browser];
		FSlateApplication::Get().AddWindow(Window);
		FSlateApplication::Get().Tick();
		auto Capture = [this](const TSharedRef<SWidget>& Widget, const TCHAR* File)
		{
			FSlateApplication::Get().Tick();
			TArray<FColor> Pixels;
			FIntVector Size;
			if (TestTrue(TEXT("Capture actual Slate widget"), FSlateApplication::Get().TakeScreenshot(Widget, Pixels, Size)))
			{
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
				TestTrue(TEXT("Save browser acceptance screenshot"), FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("RE2UE") / File)));
			}
		};
		Capture(Window, TEXT("PragmataBrowserMovies.png"));
		FModuleManager::LoadModuleChecked<ISettingsModule>("Settings").ShowViewer("Project", "Plugins", "RE2UE");
		const auto SettingsTab = FGlobalTabmanager::Get()->FindExistingLiveTab(FTabId("ProjectSettings"));
		if (TestTrue(TEXT("Project Settings opened"), SettingsTab.IsValid()))
		{
			Capture(SettingsTab->GetContent(), TEXT("DefaultVisibleAssetTypes.png"));
			SettingsTab->RequestCloseTab();
		}
		AddInfo(Changed.Property->GetFullGroupName(false) + TEXT(" = ") + Changed.Property->GetDisplayNameText().ToString());
		Window->RequestDestroyWindow();
	}
	Browser->Shutdown();
	*GConfig->FindConfigFile(Config) = SavedSettings;
	GConfig->FindConfigFile(Config)->Write(Config);
	return true;
}
