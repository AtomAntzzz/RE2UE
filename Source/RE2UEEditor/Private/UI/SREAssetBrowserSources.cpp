#include "SREAssetBrowser.h"
#include "SSearchToggleButton.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Styling/SlateStyleRegistry.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBorder.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Text/STextBlock.h"

TSharedRef<SWidget> SREAssetBrowser::MakeSourcesPanel()
{
	const ISlateStyle* CB = FSlateStyleRegistry::FindSlateStyle(TEXT("ContentBrowser"));
	return SNew(SSplitter)
		.Orientation(Orient_Vertical)
		.Style(&CB->GetWidgetStyle<FSplitterStyle>(TEXT("ContentBrowser.Splitter")))
		.Clipping(EWidgetClipping::ClipToBounds)
		.PhysicalSplitterHandleSize(2)
		.HitDetectionSplitterHandleSize(8)
		+ SSplitter::Slot()
		.Value_Lambda([this] { return FavoritesFraction; })
		.SizeRule(TAttribute<SSplitter::ESizeRule>::CreateLambda([this] { return !bFavoritesExpanded || Favorites.IsEmpty() ? SSplitter::SizeToContent : SSplitter::FractionOfParent; }))
		.MinSize_Lambda([this] { return bFavoritesExpanded ? 124.f : 36.f; })
		.OnSlotResized_Lambda([this](float Value)
		{
			FavoritesFraction = Value;
			SaveViewSettings();
		})
		[
			MakeSourceArea(true)
		]
		+ SSplitter::Slot()
		.Value_Lambda([this] { return 1.f - FavoritesFraction; })
		.SizeRule(TAttribute<SSplitter::ESizeRule>::CreateLambda([this] { return bSourcesExpanded ? SSplitter::FractionOfParent : SSplitter::SizeToContent; }))
		.MinSize_Lambda([this] { return bSourcesExpanded ? 124.f : 36.f; })
		[
			MakeSourceArea(false)
		];
}

TSharedRef<SWidget> SREAssetBrowser::MakeSourceArea(bool bFavorites)
{
	const ISlateStyle* CB = FSlateStyleRegistry::FindSlateStyle(TEXT("ContentBrowser"));
	auto Search = SNew(SSearchBox)
		.HintText(bFavorites ? NSLOCTEXT("RE2UE", "SearchFavorites", "Search Favorites") : NSLOCTEXT("RE2UE", "SearchPaths", "Search Paths"))
		.OnTextChanged_Lambda([this,bFavorites](const FText& Text)
		{
			if (bFavorites)
			{
				FavoriteSearch = Text.ToString();
				FilterFavorites();
			}
			else DirectorySearchChanged(Text);
		});
	auto SearchToggle = SNew(SSearchToggleButton, Search)
		.OnSearchBoxShown_Lambda([this,bFavorites] { (bFavorites ? FavoritesArea : SourcesArea)->SetExpanded(true); });
	auto& View = bFavorites ? FavoriteTree : Tree;
	SAssignNew(View, STreeView<TSharedPtr<FREDirectory>>)
	.TreeItemsSource(bFavorites ? &VisibleFavorites : &FilteredRoots)
	.SelectionMode(ESelectionMode::Single)
	.OnGenerateRow(this, &SREAssetBrowser::MakeDirectory)
	.OnGetChildren_Lambda([this,bFavorites](const auto& Item, auto& Out)
	{
		if (!bFavorites)for (const auto& Child : Item->Children)if (DirectorySearch.IsEmpty() || MatchingDirectories.Contains(Child))Out.Add(Child);
	})
	.OnSelectionChanged(this, &SREAssetBrowser::SelectDirectory)
	.OnContextMenuOpening(this, &SREAssetBrowser::DirectoryMenu, bFavorites);
	auto& Area = bFavorites ? FavoritesArea : SourcesArea;
	return SAssignNew(Area, SExpandableArea)
		.Style(&CB->GetWidgetStyle<FExpandableAreaStyle>(TEXT("ContentBrowser.AssetTreeExpandableArea")))
		.BorderImage(CB->GetBrush(TEXT("ContentBrowser.AssetTreeHeaderBrush")))
		.BodyBorderImage(CB->GetBrush(TEXT("ContentBrowser.AssetTreeBodyBrush")))
		.HeaderPadding(FMargin(10, 4))
		.Padding(FMargin(0, 1, 0, 0))
		.AllowAnimatedTransition(true)
		.InitiallyCollapsed(!(bFavorites ? bFavoritesExpanded : bSourcesExpanded))
		.OnAreaExpansionChanged_Lambda([this,bFavorites](bool bExpanded)
		{
			(bFavorites ? bFavoritesExpanded : bSourcesExpanded) = bExpanded;
			SaveViewSettings();
		})
		.HeaderContent()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Visibility(EVisibility::HitTestInvisible)
				.Text(bFavorites ? NSLOCTEXT("RE2UE", "Favorites", "Favorites") : NSLOCTEXT("RE2UE", "REAssetLibraries", "RE Asset Libraries"))
				.TextStyle(FAppStyle::Get(),TEXT("ButtonText"))
				.Font(FAppStyle::GetFontStyle(TEXT("NormalFontBold")))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(10, 0, 0, 0)
			[
				SearchToggle
			]
		]
		.BodyContent()
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Header")))
				.Padding(10, 2)
				.Visibility_Lambda([SearchToggle] { return SearchToggle->IsExpanded() ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					Search
				]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SBox)
				.HeightOverride(88)
				.Padding(8)
				.VAlign(VAlign_Top)
				.Visibility_Lambda([this,bFavorites] { return bFavorites && Favorites.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
				[
					SNew(STextBlock)
					.Text(NSLOCTEXT("RE2UE", "RightClickAFolderToAddItToYour", "Right click a folder to add it to your favorites."))
					.TextStyle(FAppStyle::Get(),TEXT("RichTextBlock.Italic"))
					.AutoWrapText(true)
					.Justification(ETextJustify::Center)
				]
			]
			+ SVerticalBox::Slot().FillHeight(1).Padding(0, 1)
			[
				SNew(SScrollBorder, View.ToSharedRef())
				.Visibility_Lambda([this,bFavorites] { return bFavorites && Favorites.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				[
					View.ToSharedRef()
				]
			]
		];
}

void SREAssetBrowser::DirectorySearchChanged(const FText& Text)
{
	if (DirectorySearch.IsEmpty() && !Text.IsEmpty()) Tree->GetExpandedItems(SearchExpansion);
	DirectorySearch = Text.ToString();
	RefreshDirectoryFilter();
	if (DirectorySearch.IsEmpty())
	{
		Tree->ClearExpandedItems();
		for (const auto& Item : SearchExpansion) Tree->SetItemExpansion(Item, true);
		SearchExpansion.Reset();
		SyncTreeSelection();
	}
}

void SREAssetBrowser::RefreshDirectoryFilter()
{
	MatchingDirectories.Reset();
	FilteredRoots.Reset();
	TFunction<bool(const TSharedPtr<FREDirectory>&)> Match = [&](const auto& Item)
	{
		bool bMatch = (Item->LibraryId + TEXT("/") + Item->Path).Contains(DirectorySearch);
		for (const auto& Child : Item->Children) bMatch = Match(Child) || bMatch;
		if (bMatch)
		{
			MatchingDirectories.Add(Item);
			if (!DirectorySearch.IsEmpty())Tree->SetItemExpansion(Item, true);
		}
		return bMatch;
	};
	for (const auto& Root : Roots) if (DirectorySearch.IsEmpty() || Match(Root)) FilteredRoots.Add(Root);
	Tree->RequestTreeRefresh();
}

void SREAssetBrowser::RefreshFavorites()
{
	Favorites.Reset();
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	for (const auto& Root : Roots)
	{
		TArray<FString> Paths;
		GConfig->GetArray(*(TEXT("Browser.Favorites.") + Root->LibraryId),TEXT("Paths"), Paths, Config);
		for (const auto& Path : Paths)
		{
			auto Item = MakeShared<FREDirectory>();
			Item->LibraryId = Root->LibraryId;
			Item->Path = Path;
			Favorites.Add(Item);
		}
	}
	FilterFavorites();
}

void SREAssetBrowser::FilterFavorites()
{
	VisibleFavorites = Favorites.FilterByPredicate([this](const auto& Item) { return (Item->LibraryId + TEXT("/") + Item->Path).Contains(FavoriteSearch); });
	FavoriteTree->RequestTreeRefresh();
}

void SREAssetBrowser::SelectDirectory(TSharedPtr<FREDirectory> Item, ESelectInfo::Type Cause)
{
	if (!Item || Cause == ESelectInfo::Direct) return;
	if (Loading.IsValid())
	{
		SyncTreeSelection();
		return;
	}
	if (!Library || Item->LibraryId != Library->Id)
	{
		PendingDirectory = Item;
		LoadLibrary(FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries") / (Item->LibraryId + TEXT(".reassetlib")), false);
	}
	else if (Item->Path.IsEmpty() || Library->Directories.Contains(Item->Path)) Navigate(Item->Path);
	else Status = NSLOCTEXT("RE2UE", "ThisFavoriteFolderIsNoLongerInTheLibrary", "This favorite folder is no longer in the library; remove it from Favorites").ToString();
}

TSharedPtr<SWidget> SREAssetBrowser::DirectoryMenu(bool bFavorites)
{
	const auto Selected = (bFavorites ? FavoriteTree : Tree)->GetSelectedItems();
	if (Selected.IsEmpty()) return nullptr;
	const auto Item = Selected[0];
	const bool bSaved = Favorites.ContainsByPredicate([&](const auto& F) { return F->LibraryId == Item->LibraryId && F->Path == Item->Path; });
	FMenuBuilder Menu(true, nullptr);
	Menu.AddMenuEntry(bSaved ? NSLOCTEXT("RE2UE", "RemoveFromFavorites", "Remove from Favorites") : NSLOCTEXT("RE2UE", "AddToFavorites", "Add to Favorites"), FText(), FSlateIcon(),
	                  FUIAction(FExecuteAction::CreateSPLambda(this, [this,Item] { ToggleFavorite(Item); })));
	if (!bFavorites)
		Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "BindExistingExtractedFolder", "Bind existing extracted folder"), FText(), FSlateIcon(),
		                  FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::BindSource), FCanExecuteAction::CreateSPLambda(this, [this,Item] { return Library && Item->LibraryId == Library->Id && !Loading.IsValid(); })));
	return Menu.MakeWidget();
}

void SREAssetBrowser::ToggleFavorite(const TSharedPtr<FREDirectory>& Item)
{
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	const FString Section = TEXT("Browser.Favorites.") + Item->LibraryId;
	TArray<FString> Paths;
	GConfig->GetArray(*Section,TEXT("Paths"), Paths, Config);
	if (Paths.Contains(Item->Path)) Paths.Remove(Item->Path);
	else Paths.Add(Item->Path);
	GConfig->SetArray(*Section,TEXT("Paths"), Paths, Config);
	GConfig->FindConfigFile(Config)->Write(Config);
	RefreshFavorites();
	SyncTreeSelection();
}
