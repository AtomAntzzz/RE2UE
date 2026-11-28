#include "SREAssetBrowser.h"
#include "SREGameExtractor.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Widgets/Input/SButton.h"
#include "Filters/SBasicFilterBar.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Settings/ContentBrowserSettings.h"
#include "ISettingsModule.h"
#include "HAL/PlatformProcess.h"
#include "Framework/Application/SlateApplication.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Misc/PackageName.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

bool SREAssetBrowser::CanRunSelection() const
{
	const TSharedPtr<SREGameExtractor> ExtractWidget = Extractor.Pin();
	return Library && !Loading.IsValid() && !bTaskWasRunning && (!ExtractWidget || !ExtractWidget->IsBusy()) &&
	       !GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(BindingId).Root.IsEmpty() &&
	       !SelectionRequest().ImportRoot.IsEmpty() && !SelectionRequest().AssetKeys.IsEmpty();
}

FText SREAssetBrowser::ActionHint(bool bImport) const
{
	if (Loading.IsValid())
	{
		return NSLOCTEXT("RE2UE", "WaitForTheLibraryToFinishLoading", "Wait for the library to finish loading");
	}
	const TSharedPtr<SREGameExtractor> ExtractWidget = Extractor.Pin();
	if (bTaskWasRunning || (ExtractWidget && ExtractWidget->IsBusy()))
	{
		return NSLOCTEXT("RE2UE",
		    "ATaskIsRunningWaitOrCancelBeforeRunning",
		    "A task is running; wait or cancel before running again");
	}
	if (!Library)
	{
		return NSLOCTEXT("RE2UE", "SelectAnAssetLibraryFirst", "Select an asset library first");
	}
	if (GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(BindingId).Root.IsEmpty() ||
	    SelectionRequest().ImportRoot.IsEmpty())
	{
		return NSLOCTEXT("RE2UE",
		    "UseAddBindExistingExtractedFolder",
		    "Use Add → Set Game Extract Paths to configure the game; choose the UE import target in Settings → Import Options");
	}
	if (SelectionRequest().AssetKeys.IsEmpty())
	{
		return NSLOCTEXT("RE2UE", "SelectAssetsFirst", "Select assets first");
	}
	if (!bImport)
	{
		return NSLOCTEXT("RE2UE",
		    "ValidateSourcesDependenciesAndImportMappingsForTheSelected",
		    "Validate sources, dependencies and import mappings for the selected assets");
	}
	return FText::Format(NSLOCTEXT("RE2UE", "OriginalPathImportRoot", "Original-path import root: {0}\n{1}"),
	    FText::FromString(SelectionRequest().ImportRoot),
	    bOverride
	        ? NSLOCTEXT("RE2UE",
	              "OverrideEnabledUpdateMatchingMainAssetsAndDependencies",
	              "Override enabled: update matching main assets and dependencies")
	        : NSLOCTEXT("RE2UE", "OverrideDisabledKeepExistingAssets", "Override disabled: keep existing assets"));
}

void SREAssetBrowser::BuildFilterOptions()
{
	CategoryOptions.Reset();
	TagOptions.Reset();
	for (const auto& Entry : Library->BrowseEntries)
	{
		if (!Entry->Category.IsEmpty())
		{
			CategoryOptions.AddUnique(Entry->Category);
		}
		TArray<FString> Tags;
		Entry->Tags.ParseIntoArray(Tags, TEXT(","), true);
		for (FString& TagValue : Tags)
		{
			TagValue.TrimStartAndEndInline();
			if (!TagValue.IsEmpty())
			{
				TagOptions.AddUnique(TagValue);
			}
		}
	}
	CategoryOptions.Sort([this](const FString& A, const FString& B)
	{
		return Library->GetDisplayDirectory(A) < Library->GetDisplayDirectory(B);
	});
	TagOptions.Sort();
}

TSharedRef<SWidget> SREAssetBrowser::FilterMenu()
{
	FMenuBuilder Menu(true, nullptr);

	Menu.BeginSection(TEXT("Manage"), NSLOCTEXT("RE2UE", "FilterManageSection", "Manage"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ResetFilters", "Reset Filters"),
	    NSLOCTEXT("RE2UE", "ResetFiltersToolTip", "Resets the current filter selection"),
	    FSlateIcon(FAppStyle::GetAppStyleSetName(), TEXT("PropertyWindow.DiffersFromDefault")),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		for (int32 I = 0; I < 4; ++I)
		{
			FilterValues[I].Reset();
		}
		ApplyFilters();
	}),
	        FCanExecuteAction::CreateSPLambda(this, [this] { return HasFilters(); })));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "FilterRecursively", "Filter Recursively"),
	    NSLOCTEXT("RE2UE",
	        "FilterRecursivelyToolTip",
	        "Apply the current filter selection recursively, relevant to the current path"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		FilterQuery.bRecursive = !FilterQuery.bRecursive;
		Refresh();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return FilterQuery.bRecursive; })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "FilterBySelection", "Filter by Selection"),
	    NSLOCTEXT("RE2UE", "FilterBySelectionToolTip", "Filter the view by the type of the selected assets"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		TSet<FString> Types;
		for (const auto& Item : GetSelectedAssets())
		{
			if (Item->Type != TEXT("folder"))
			{
				Types.Add(Item->Type);
			}
		}
		for (int32 I = 0; I < 4; ++I)
		{
			FilterValues[I].Reset();
		}
		for (const FString& Type : Types)
		{
			FilterValues[0].Add(Type, true);
		}
		ApplyFilters();
	}),
	        FCanExecuteAction::CreateSPLambda(this,
	            [this]
	{
		return GetSelectedAssets().ContainsByPredicate([](const auto& Item) { return Item->Type != TEXT("folder"); });
	})));
	Menu.EndSection();

	Menu.BeginSection(TEXT("FilterDisplay"), NSLOCTEXT("RE2UE", "FilterDisplaySection", "Filter Display"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "FilterListHorizontalLayout", "Horizontal"),
	    NSLOCTEXT("RE2UE",
	        "FilterListHorizontalLayoutToolTip",
	        "Swap to a Horizontal layout for the filter bar"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		if (!bHorizontalFilterLayout)
		{
			bHorizontalFilterLayout = true;
			UpdateNavigation();
			SaveViewSettings();
		}
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return bHorizontalFilterLayout; })),
	    NAME_None,
	    EUserInterfaceActionType::RadioButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "FilterListVerticalLayout", "Vertical"),
	    NSLOCTEXT("RE2UE",
	        "FilterListVerticalLayoutToolTip",
	        "Swap to a vertical layout for the filter bar"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		if (bHorizontalFilterLayout)
		{
			bHorizontalFilterLayout = false;
			UpdateNavigation();
			SaveViewSettings();
		}
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return !bHorizontalFilterLayout; })),
	    NAME_None,
	    EUserInterfaceActionType::RadioButton);
	Menu.EndSection();

	Menu.BeginSection(TEXT("CommonFilters"), NSLOCTEXT("RE2UE", "FilterCommonSection", "Common Filters"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "KnownLocalAvailability", "Known local availability"),
	    FText(),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		const FString Value = NSLOCTEXT("RE2UE", "KnownLocalAvailability", "Known local availability").ToString();
		if (FilterValues[3].Remove(Value) == 0)
		{
			FilterValues[3].Add(Value, true);
		}
		ApplyFilters();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return !FilterValues[3].IsEmpty(); })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.AddMenuSeparator();
	TArray<FString> Types;
	if (Library)
	{
		for (const auto& Entry : Library->BrowseEntries)
		{
			Types.AddUnique(Entry->Type);
		}
	}
	Types.Sort();
	for (const FString& TypeValue : Types)
	{
		Menu.AddMenuEntry(FText::FromString(TypeValue),
		    FText(),
		    FSlateIcon(),
		    FUIAction(FExecuteAction::CreateSPLambda(this,
		                  [this, TypeValue]
		{
			if (FilterValues[0].Remove(TypeValue) == 0)
			{
				FilterValues[0].Add(TypeValue, true);
			}
			ApplyFilters();
		}),
		        FCanExecuteAction(),
		        FIsActionChecked::CreateSPLambda(this,
		            [this, TypeValue] { return FilterValues[0].Contains(TypeValue); })),
		    NAME_None,
		    EUserInterfaceActionType::ToggleButton);
	}
	Menu.EndSection();

	Menu.BeginSection(TEXT("Advanced"), NSLOCTEXT("RE2UE", "FilterAdvancedSection", "Advanced"));
	auto AddOptionSubMenu = [this, &Menu](const FText& Label, int32 Index, const TArray<FString>* Options)
	{
		Menu.AddSubMenu(Label,
		    FText(),
		    FNewMenuDelegate::CreateSPLambda(this,
		        [this, Index, Options](FMenuBuilder& Sub)
		{
			for (const FString& Option : *Options)
			{
				Sub.AddMenuEntry(FText::FromString(Index == 1 ? Library->GetDisplayDirectory(Option) : Option),
				    FText(),
				    FSlateIcon(),
				    FUIAction(FExecuteAction::CreateSPLambda(this,
				                  [this, Index, Option]
				{
					if (FilterValues[Index].Remove(Option) == 0)
					{
						FilterValues[Index].Add(Option, true);
					}
					ApplyFilters();
				}),
				        FCanExecuteAction(),
				        FIsActionChecked::CreateSPLambda(this,
				            [this, Index, Option] { return FilterValues[Index].Contains(Option); })),
				    NAME_None,
				    EUserInterfaceActionType::ToggleButton);
			}
		}));
	};
	AddOptionSubMenu(NSLOCTEXT("RE2UE", "Category", "Category"), 1, &CategoryOptions);
	AddOptionSubMenu(NSLOCTEXT("RE2UE", "Tags", "Tags"), 2, &TagOptions);
	Menu.EndSection();

	return Menu.MakeWidget();
}

TSharedRef<SWidget> SREAssetBrowser::SortMenu()
{
	FMenuBuilder Menu(true, nullptr);
	const FText NameLabel = NSLOCTEXT("RE2UE", "SortByOptionLabel_Name", "Name");
	const FText SourcePathLabel = NSLOCTEXT("RE2UE", "SortByOptionLabel_SourcePath", "Source Path");
	const FText SortByToolTip = NSLOCTEXT("RE2UE", "SortByOptionToolTip", "Sorts the items by {0}");

	Menu.BeginSection(TEXT("SortBy"), NSLOCTEXT("RE2UE", "SortByHeading", "Sort By"));
	Menu.AddMenuEntry(NameLabel,
	    FText::Format(SortByToolTip, NameLabel),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		bSortByName = true;
		Refresh();
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return bSortByName; })),
	    NAME_None,
	    EUserInterfaceActionType::RadioButton);
	Menu.AddMenuEntry(SourcePathLabel,
	    FText::Format(SortByToolTip, SourcePathLabel),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		bSortByName = false;
		Refresh();
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return !bSortByName; })),
	    NAME_None,
	    EUserInterfaceActionType::RadioButton);
	Menu.EndSection();

	Menu.BeginSection(TEXT("SortType"), NSLOCTEXT("RE2UE", "SortTypeHeading", "Sort Type"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "AscendingOrder", "Ascending"),
	    NSLOCTEXT("RE2UE", "AscendingOrderToolTip", "Sort the items in Ascending order"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		bDescending = false;
		Refresh();
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return !bDescending; })),
	    NAME_None,
	    EUserInterfaceActionType::RadioButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "DescendingOrder", "Descending"),
	    NSLOCTEXT("RE2UE", "DescendingOrderToolTip", "Sort the items in Descending order"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		bDescending = true;
		Refresh();
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return bDescending; })),
	    NAME_None,
	    EUserInterfaceActionType::RadioButton);
	Menu.EndSection();

	return Menu.MakeWidget();
}

TSharedRef<SWidget> SREAssetBrowser::SettingsMenu()
{
	FMenuBuilder Menu(false, nullptr);

	Menu.AddMenuEntry(NSLOCTEXT("UObjectDisplayNames", "RE2UEBrowserSettings:DefaultVisibleAssetTypes", "Default Visible Asset Types"),
	    NSLOCTEXT("RE2UE", "OpenBrowserProjectSettings", "Choose the asset types shown in all libraries in this project."),
	    FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([]
	    {
		    FModuleManager::LoadModuleChecked<ISettingsModule>("Settings").ShowViewer("Project", "Plugins", "RE2UE");
	    })));

	Menu.BeginSection(TEXT("ViewType"), NSLOCTEXT("RE2UE", "ViewTypeHeading", "View Type"));
	auto AddViewType = [this, &Menu](const FText& Label, const FText& ToolTip, EREAssetViewType Type)
	{
		Menu.AddMenuEntry(Label,
		    ToolTip,
		    FSlateIcon(),
		    FUIAction(FExecuteAction::CreateSPLambda(this, [this, Type] { SetViewType(Type); }),
		        FCanExecuteAction(),
		        FIsActionChecked::CreateSPLambda(this, [this, Type] { return ViewType == Type; })),
		    NAME_None,
		    EUserInterfaceActionType::RadioButton);
	};
	AddViewType(NSLOCTEXT("RE2UE", "TileViewOption", "Grid"),
	    NSLOCTEXT("RE2UE", "TileViewOptionToolTip", "View assets as tiles in a grid."),
	    EREAssetViewType::Grid);
	AddViewType(NSLOCTEXT("RE2UE", "ListViewOption", "List"),
	    NSLOCTEXT("RE2UE", "ListViewOptionToolTip", "View assets in a list with thumbnails."),
	    EREAssetViewType::List);
	AddViewType(NSLOCTEXT("RE2UE", "ColumnViewOption", "Column"),
	    NSLOCTEXT("RE2UE", "ColumnViewOptionToolTip", "View assets in a list with columns of details."),
	    EREAssetViewType::Column);
	Menu.EndSection();

	Menu.BeginSection(TEXT("Show"), NSLOCTEXT("RE2UE", "ShowHeading", "Show"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ToggleSourcesView_NewStyle", "Sources Panel"),
	    NSLOCTEXT("RE2UE", "ToggleSourcesView_Tooltip", "Show or hide the sources panel"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		bShowSourcesPanel = !bShowSourcesPanel;
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return bShowSourcesPanel; })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ShowFavoriteOptions_NewStyle", "Favorites"),
	    NSLOCTEXT("RE2UE", "ShowFavoriteOptionsToolTip", "Show or hide favorite folders"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		bShowFavorites = !bShowFavorites;
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return bShowFavorites; })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ShowFoldersOption_NewStyle", "Folders"),
	    NSLOCTEXT("RE2UE", "ShowFoldersOptionToolTip", "Show folders in the view as well as assets?"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		bShowFolders = !bShowFolders;
		Refresh();
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return bShowFolders; })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.EndSection();

	Menu.BeginSection(TEXT("InstalledLibraries"),
	    NSLOCTEXT("RE2UE", "InstalledLibrariesHeading", "Installed Libraries"));
	const TArray<FInstalledLibrary> InstalledLibraries = GetInstalledLibraries();
	if (InstalledLibraries.IsEmpty())
	{
		Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "NoLibrariesInstalled", "No Libraries Installed"),
		    FText(),
		    FSlateIcon(),
		    FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([] { return false; })));
	}
	for (const FInstalledLibrary& Installed : InstalledLibraries)
	{
		Menu.AddMenuEntry(FText::FromString(Installed.Id + TEXT(" Content")),
		    FText(),
		    FSlateIcon(),
		    FUIAction(FExecuteAction::CreateSPLambda(this,
		                  [this, Installed]
		{
			if (Library && Library->Id == Installed.Id)
			{
				Navigate(FString());
			}
			else
			{
				LoadAssetLibrary(FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries") /
				                (Installed.Id + TEXT(".reassetlib")), false);
			}
		})));
	}
	Menu.EndSection();

	Menu.BeginSection(TEXT("Search"), NSLOCTEXT("RE2UE", "SearchHeading", "Search"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "IncludeAssetTypeOption", "Search Asset Type Names"),
	    NSLOCTEXT("RE2UE",
	        "IncludeAssetTypeOptionTooltip",
	        "Include asset type names in search criteria? (e.g. mesh, mdf2, tex)"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		FilterQuery.bSearchClassNames = !FilterQuery.bSearchClassNames;
		Refresh();
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return FilterQuery.bSearchClassNames; })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "IncludeSourcePathOption", "Search Source Paths"),
	    NSLOCTEXT("RE2UE", "IncludeSourcePathOptionTooltip", "Include source paths in search criteria?"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		FilterQuery.bSearchAssetPaths = !FilterQuery.bSearchAssetPaths;
		Refresh();
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return FilterQuery.bSearchAssetPaths; })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "IncludeCategoryTagOption", "Search Category and Tag Names"),
	    NSLOCTEXT("RE2UE",
	        "IncludeCategoryTagOptionTooltip",
	        "Include category and tag names in search criteria?"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		FilterQuery.bSearchCollectionNames = !FilterQuery.bSearchCollectionNames;
		Refresh();
		SaveViewSettings();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return FilterQuery.bSearchCollectionNames; })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.EndSection();

	Menu.BeginSection(TEXT("Thumbnails"), NSLOCTEXT("RE2UE", "ThumbnailsHeading", "Thumbnails"));
	Menu.AddSubMenu(NSLOCTEXT("RE2UE", "ThumbnailSize", "Thumbnail Size"),
	    FText(),
	    FNewMenuDelegate::CreateSPLambda(this,
	        [this](FMenuBuilder& Sub)
	{
		const FString Labels[] = {NSLOCTEXT("RE2UE", "Tiny", "Tiny").ToString(),
		    NSLOCTEXT("RE2UE", "Small", "Small").ToString(),
		    NSLOCTEXT("RE2UE", "Medium", "Medium").ToString(),
		    NSLOCTEXT("RE2UE", "Large", "Large").ToString(),
		    NSLOCTEXT("RE2UE", "XLarge", "X Large").ToString(),
		    NSLOCTEXT("RE2UE", "Huge", "Huge").ToString()};
		for (int32 I = 0; I < 6; ++I)
		{
			Sub.AddMenuEntry(FText::FromString(Labels[I]),
			    FText(),
			    FSlateIcon(),
			    FUIAction(FExecuteAction::CreateSPLambda(this, [this, I] { SetThumbnailSize(I); }),
			        FCanExecuteAction(),
			        FIsActionChecked::CreateSPLambda(this, [this, I] { return ThumbnailPreset == I; })),
			    NAME_None,
			    EUserInterfaceActionType::RadioButton);
		}
	}));
	Menu.EndSection();

	Menu.BeginSection(TEXT("AssetDetails"), NSLOCTEXT("RE2UE", "AssetDetailsName", "Asset Details"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ThumbnailTooltipExpanded", "Always Expand Tooltips"),
	    NSLOCTEXT("RE2UE",
	        "ThumbnailTooltipExpandedTooltip",
	        "Toggle Asset and Folder tooltip expansion default state"),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		UContentBrowserSettings* Settings = GetMutableDefault<UContentBrowserSettings>();
		Settings->SetAlwaysExpandTooltips(!Settings->GetAlwaysExpandTooltips());
		Settings->PostEditChange();
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this,
	            [] { return GetDefault<UContentBrowserSettings>()->GetAlwaysExpandTooltips(); })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.EndSection();

	Menu.BeginSection(TEXT("ImportOptions"),
	    NSLOCTEXT("RE2UE", "ImportOptionsHeading", "Import Options"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "OverrideReplaceMatchingAssets", "Replace Existing Assets"),
	    NSLOCTEXT("RE2UE",
	        "ReplaceMainAssetsAndDependenciesKeepExistingAssetsWhen",
	        "Update matching Unreal assets and their dependencies during import. Turn this off to keep existing assets."),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this,
	                  [this]
	{
		bOverride = !bOverride;
		GEditor->GetEditorSubsystem<URE2UESubsystem>()->SetOverridePreference(bOverride);
	}),
	        FCanExecuteAction(),
	        FIsActionChecked::CreateSPLambda(this, [this] { return bOverride; })),
	    NAME_None,
	    EUserInterfaceActionType::ToggleButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "UEImportTarget", "Import Folder…"),
	    NSLOCTEXT("RE2UE",
	        "RootFolderForOriginalPathImportsFlatImportAsks",
	        "Choose the Content Browser folder for original-path imports. Flat Import asks for its own folder."),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::ChooseImportTarget),
	        FCanExecuteAction::CreateSPLambda(this, [this] { return Library && !Loading.IsValid(); })));
	Menu.EndSection();

	return Menu.MakeWidget();
}

// Expose the public widget API of the protected native pill type without copying its behavior.
class FREFilterAccess : public SBasicFilterBar<FString>
{
public:
	using FNativeFilter = SBasicFilterBar<FString>::SFilter;
};

class SREFilter : public FREFilterAccess::FNativeFilter
{
public:
	using FNativeFilter = FREFilterAccess::FNativeFilter;

	void Construct(const FArguments& Args, const FString& InLabel, const FLinearColor& Color)
	{
		Label = InLabel;
		FNativeFilter::Construct(Args);
		FilterColor = Color;
	}

	virtual FText GetFilterDisplayName() const override
	{
		return FText::FromString(Label);
	}
	virtual FString GetFilterName() const override
	{
		return Label;
	}

private:
	FString Label;
};

bool SREAssetBrowser::HasFilters() const
{
	for (const auto& Value : FilterValues)
	{
		if (!Value.IsEmpty())
		{
			return true;
		}
	}
	return false;
}

void SREAssetBrowser::ApplyFilters()
{
	TArray<FString>* QueryValues[] = {&FilterQuery.Types, &FilterQuery.Categories, &FilterQuery.Tags};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(QueryValues); ++Index)
	{
		QueryValues[Index]->Reset();
		for (const auto& Filter : FilterValues[Index])
		{
			if (Filter.Value)
			{
				QueryValues[Index]->Add(Filter.Key);
			}
		}
	}
	bAvailableOnly = false;
	for (const auto& Filter : FilterValues[3])
	{
		bAvailableOnly |= Filter.Value;
	}
	Refresh();
}

TSharedRef<SWidget> SREAssetBrowser::MakeFilterPill(int32 Index, const FString& Value)
{
	const FLinearColor Colors[] = {FStyleColors::AccentBlue.GetSpecifiedColor(),
	    FStyleColors::AccentPurple.GetSpecifiedColor(),
	    FStyleColors::AccentOrange.GetSpecifiedColor(),
	    FStyleColors::AccentGreen.GetSpecifiedColor()};
	const FString Label = Index == 1 ? Library->GetDisplayDirectory(Value) : Value;
	auto Pill = SNew(SREFilter, Label, Colors[Index])
		.FilterPillStyle(EFilterPillStyle::Default)
		.OnFilterChanged_Lambda([this, Index, Value]
		{
			bool& bEnabled = FilterValues[Index].FindChecked(Value);
			bEnabled = !bEnabled;
			ApplyFilters();
		})
		.OnRequestRemove_Lambda([this, Index, Value](auto)
		{
			FilterValues[Index].Remove(Value);
			ApplyFilters();
		})
		.OnRequestEnableOnly_Lambda([this, Index, Value](auto)
		{
			for (int32 N = 0; N < 4; ++N)
			{
				for (auto& Filter : FilterValues[N])
				{
					Filter.Value = N == Index && Filter.Key == Value;
				}
			}
			ApplyFilters();
		})
		.OnRequestEnableAll_Lambda([this]
		{
			for (auto& Group : FilterValues)
			{
				for (auto& Filter : Group)
				{
					Filter.Value = true;
				}
			}
			ApplyFilters();
		})
		.OnRequestDisableAll_Lambda([this]
		{
			for (auto& Group : FilterValues)
			{
				for (auto& Filter : Group)
				{
					Filter.Value = false;
				}
			}
			ApplyFilters();
		})
		.OnRequestRemoveAll_Lambda([this]
		{
			for (auto& Group : FilterValues)
			{
				Group.Reset();
			}
			ApplyFilters();
		})
		.OnRequestRemoveAllButThis_Lambda([this, Index, Value](auto)
		{
			const bool bEnabled = FilterValues[Index].FindChecked(Value);
			for (auto& Group : FilterValues)
			{
				Group.Reset();
			}
			FilterValues[Index].Add(Value, bEnabled);
			ApplyFilters();
		});
	Pill->SetEnabled(FilterValues[Index].FindChecked(Value), false);
	return Pill;
}

// clang-format off
void SREAssetBrowser::UpdateNavigation()
{
	Breadcrumbs->ClearCrumbs();
	FilterChips->ClearChildren();
	if (HorizontalFilterChips.IsValid())
	{
		HorizontalFilterChips->ClearChildren();
	}
	if (!Library) return;
	Breadcrumbs->PushCrumb(FText::FromString(Library->Id), FString());
	if (!ActiveCollectionName.IsEmpty())
	{
		Breadcrumbs->PushCrumb(NSLOCTEXT("RE2UE", "Collections", "Collections"), FString());
		Breadcrumbs->PushCrumb(FText::FromString(ActiveCollectionName), FString());
	}
	else
	{
		TArray<FString> Parts;
		FilterQuery.CatalogPath.ParseIntoArray(Parts,TEXT("/"), true);
		FString Path;
		for (const auto& Part : Parts)
		{
			Path = Path.IsEmpty() ? Part : Path + TEXT("/") + Part;
			Breadcrumbs->PushCrumb(FText::FromString(FPaths::GetCleanFilename(Library->GetDisplayDirectory(Path))), Path);
		}
	}
	Breadcrumbs->ScrollToEnd();
	for (int32 I = 0; I < 4; ++I)
	{
		for (const auto& Filter : FilterValues[I])
		{
			TSharedRef<SWidget> Pill = MakeFilterPill(I, Filter.Key);
			if (bHorizontalFilterLayout && HorizontalFilterChips.IsValid())
			{
				HorizontalFilterChips->AddSlot().Padding(2)[Pill];
			}
			else
			{
				FilterChips->AddSlot().AutoHeight().Padding(2)[Pill];
			}
		}
	}
}
// clang-format on

void SREAssetBrowser::SaveViewSettings()
{
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	GConfig->SetInt(TEXT("Browser"), TEXT("ThumbnailPreset"), ThumbnailPreset, Config);
	GConfig->SetFloat(TEXT("Browser"), TEXT("ZoomScale"), ZoomScale, Config);
	GConfig->SetFloat(TEXT("Browser"), TEXT("TreeWidth"), TreeWidth, Config);
	GConfig->SetFloat(TEXT("Browser"), TEXT("FilterWidth"), FilterWidth, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("FavoritesExpanded"), bFavoritesExpanded, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("SourcesExpanded"), bSourcesExpanded, Config);
	GConfig->SetFloat(TEXT("Browser"), TEXT("FavoritesFraction"), FavoritesFraction, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("HorizontalFilterLayout"), bHorizontalFilterLayout, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("SortByName"), bSortByName, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("SortDescending"), bDescending, Config);
	GConfig->SetInt(TEXT("Browser"), TEXT("ViewType"), int32(ViewType), Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("ShowSourcesPanel"), bShowSourcesPanel, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("ShowFavorites"), bShowFavorites, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("ShowFolders"), bShowFolders, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("SearchClassNames"), FilterQuery.bSearchClassNames, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("SearchAssetPaths"), FilterQuery.bSearchAssetPaths, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("SearchCollectionNames"), FilterQuery.bSearchCollectionNames, Config);
	GConfig->SetBool(TEXT("Browser"), TEXT("CollectionsExpanded"), bCollectionsExpanded, Config);
	GConfig->SetFloat(TEXT("Browser"), TEXT("CollectionsFraction"), CollectionsFraction, Config);
	GConfig->FindConfigFile(Config)->Write(Config);
}

void SREAssetBrowser::SetThumbnailSize(int32 Size)
{
	ThumbnailPreset = Size;
	ZoomScale = 1;
	UpdateThumbnailSize();
	SaveViewSettings();
}

void SREAssetBrowser::UpdateThumbnailSize()
{
	const float Min[] = {64, 80, 96, 112, 128, 136}, Max[] = {80, 96, 112, 128, 136, 160};
	ThumbnailSize = FMath::Lerp(Min[ThumbnailPreset], Max[ThumbnailPreset], ZoomScale);
	if (Tiles)
	{
		RebuildAssetList();
	}
}

FReply SREAssetBrowser::ZoomThumbnails(const FGeometry&, const FPointerEvent& Event)
{
	if (!Event.IsControlDown())
	{
		return FReply::Unhandled();
	}
	const int32 Delta = Event.GetWheelDelta() > 0 ? 1 : -1;
	if (Event.IsShiftDown())
	{
		ThumbnailPreset = FMath::Clamp(ThumbnailPreset + Delta, 0, 5);
		ZoomScale = 1;
	}
	else if ((ZoomScale == 1 && Delta > 0) || (ZoomScale == 0 && Delta < 0))
	{
		const int32 Next = FMath::Clamp(ThumbnailPreset + Delta, 0, 5);
		if (Next != ThumbnailPreset)
		{
			ThumbnailPreset = Next;
			ZoomScale = Delta > 0 ? 0 : 1;
		}
	}
	else
	{
		ZoomScale = FMath::Clamp(ZoomScale + Delta * .4f, 0.f, 1.f);
	}
	UpdateThumbnailSize();
	SaveViewSettings();
	return FReply::Handled();
}

void SREAssetBrowser::SaveHistorySelection()
{
	if (!History.IsValidIndex(HistoryIndex))
	{
		return;
	}
	auto& Keys = History[HistoryIndex].Selection;
	Keys.Reset();
	for (const auto& Item : GetSelectedAssets())
	{
		if (!Item->Key.IsEmpty())
		{
			Keys.Add(Item->Key);
		}
	}
}

void SREAssetBrowser::RememberPath()
{
	RecentPaths.Remove(FilterQuery.CatalogPath);
	RecentPaths.Insert(FilterQuery.CatalogPath, 0);
	if (RecentPaths.Num() > 300)
	{
		RecentPaths.SetNum(300);
	}
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	GConfig->SetArray(*(TEXT("Browser.Recent.") + Library->Id), TEXT("Paths"), RecentPaths, Config);
	GConfig->FindConfigFile(Config)->Write(Config);
}

void SREAssetBrowser::MoveHistory(int32 Delta)
{
	if (Loading.IsValid() || !History.IsValidIndex(HistoryIndex + Delta))
	{
		return;
	}
	SaveHistorySelection();
	HistoryIndex += Delta;
	FilterQuery.CatalogPath = History[HistoryIndex].Path;
	ActiveCollectionName.Reset();
	if (CollectionTree.IsValid())
	{
		CollectionTree->ClearSelection();
	}
	if (!bTaskWasRunning)
	{
		Status.Reset();
	}
	ClearAssetSelection();
	SyncTreeSelection();
	RememberPath();
	Refresh();
	for (const auto& Item : Visible)
	{
		if (History[HistoryIndex].Selection.Contains(Item->Key))
		{
			SetAssetItemSelection(Item, true);
		}
	}
}

FReply SREAssetBrowser::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.IsAltDown() && (Event.GetKey() == EKeys::Left || Event.GetKey() == EKeys::Right))
	{
		MoveHistory(Event.GetKey() == EKeys::Left ? -1 : 1);
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(Geometry, Event);
}

FReply SREAssetBrowser::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::ThumbMouseButton || Event.GetEffectingButton() == EKeys::ThumbMouseButton2)
	{
		MoveHistory(Event.GetEffectingButton() == EKeys::ThumbMouseButton ? -1 : 1);
		return FReply::Handled();
	}
	return SCompoundWidget::OnMouseButtonDown(Geometry, Event);
}

TSharedRef<SWidget> SREAssetBrowser::PathMenu(const FString& Parent, bool bRecent)
{
	FMenuBuilder Menu(true, nullptr);
	TArray<FString> Paths;
	if (bRecent)
	{
		Paths = RecentPaths;
	}
	else if (Library)
	{
		for (const auto& Path : Library->Directories)
		{
			if (FPaths::GetPath(Path) == Parent)
			{
				Paths.Add(Path);
			}
		}
		Paths.Sort([this](const FString& A, const FString& B)
		{
			return Library->GetDisplayDirectory(A) < Library->GetDisplayDirectory(B);
		});
	}
	for (const auto& Path : Paths)
	{
		const FString Label = Library->GetDisplayDirectory(Path);
		Menu.AddMenuEntry(
		    FText::FromString(Path.IsEmpty() ? Library->Id : (bRecent ? Label : FPaths::GetCleanFilename(Label))),
		    FText::FromString(Path),
		    FSlateIcon(FAppStyle::GetAppStyleSetName(), bRecent ? TEXT("Icons.Recent") : TEXT("Icons.FolderClosed")),
		    FUIAction(FExecuteAction::CreateSPLambda(this, [this, Path] { Navigate(Path); })));
	}
	return Menu.MakeWidget();
}

// clang-format off
void SREAssetBrowser::ChooseImportTarget()
{
	auto Window = SNew(SWindow).Title(NSLOCTEXT("RE2UE", "UEImportTarget2", "UE import target")).ClientSize(FVector2D(500, 500));
	const FString Id = BindingId;
	auto Selected = MakeShared<FString>(GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(Id).ImportRoot);
	auto Error = MakeShared<FString>();
	FPathPickerConfig Config;
	Config.DefaultPath = *Selected;
	Config.bAllowReadOnlyFolders = false;
	Config.bAddDefaultPath = true;
	Config.OnPathSelected = FOnPathSelected::CreateLambda([Selected](const FString& Path) { *Selected = Path; });
	Window->SetContent(SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(8)
	[
		SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "RootFolderForOriginalPathImportsFlatImportAsks", "Choose the Content Browser folder for original-path imports. Flat Import asks for its own folder."))
	]
	+ SVerticalBox::Slot().FillHeight(1)
	[
		FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser")).Get().CreatePathPicker(Config)
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8)
	[
		SNew(STextBlock).Text_Lambda([Error] { return FText::FromString(*Error); })
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8)
	[
		SNew(SButton).Text(NSLOCTEXT("RE2UE", "Save", "Save")).OnClicked_Lambda([Id,Selected,Error,Weak=TWeakPtr<SWindow>(Window)]
		{
			auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
			auto Binding = Service->GetBinding(Id);
			Binding.ImportRoot = *Selected;
			if (Service->SetBinding(Binding, *Error))Weak.Pin()->RequestDestroyWindow();
			return FReply::Handled();
		})
	]);
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}
// clang-format on
