#include "SREAssetBrowser.h"
#include "SSearchToggleButton.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Styling/SlateStyleRegistry.h"
#include "Styling/StyleColors.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SScrollBorder.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Text/STextBlock.h"

// clang-format off
TSharedRef<SWidget> SREAssetBrowser::MakeSourcesPanel()
{
	const ISlateStyle* CB = FSlateStyleRegistry::FindSlateStyle(TEXT("ContentBrowser"));
	return SAssignNew(SourcesSplitter, SSplitter)
		.Orientation(Orient_Vertical)
		.Style(&CB->GetWidgetStyle<FSplitterStyle>(TEXT("ContentBrowser.Splitter")))
		.Clipping(EWidgetClipping::ClipToBounds)
		.PhysicalSplitterHandleSize(2)
		.HitDetectionSplitterHandleSize(8)
		.MinimumSlotHeight(32.f)
		.OnSplitterFinishedResizing_Lambda([this]
		{
			const float FavoritesSize = SourcesSplitter->SlotAt(0).GetSizeValue();
			const float PathsSize = SourcesSplitter->SlotAt(1).GetSizeValue();
			const float CollectionsSize = SourcesSplitter->SlotAt(2).GetSizeValue();
			FavoritesFraction = FavoritesSize / (FavoritesSize + PathsSize);
			CollectionsFraction = CollectionsSize / (FavoritesSize + PathsSize + CollectionsSize);
			SaveViewSettings();
		})
		+ SSplitter::Slot()
		.Value(FavoritesFraction * (1.f - CollectionsFraction))
		.SizeRule_Lambda([this] { return bShowFavorites && bFavoritesExpanded ? SSplitter::FractionOfParent : SSplitter::SizeToContent; })
		.MinSize_Lambda([this] { return bShowFavorites ? (bFavoritesExpanded ? 120.f : 32.f) : 0.f; })
		[
			SNew(SBox).Visibility_Lambda([this] { return bShowFavorites ? EVisibility::Visible : EVisibility::Collapsed; })
			[
				MakeSourceArea(true)
			]
		]
		+ SSplitter::Slot()
		.Value((1.f - FavoritesFraction) * (1.f - CollectionsFraction))
		.SizeRule_Lambda([this] { return bSourcesExpanded ? SSplitter::FractionOfParent : SSplitter::SizeToContent; })
		.MinSize_Lambda([this] { return bSourcesExpanded ? 120.f : 32.f; })
		[
			MakeSourceArea(false)
		]
		+ SSplitter::Slot()
		.Value(CollectionsFraction)
		.SizeRule_Lambda([this] { return bCollectionsExpanded ? SSplitter::FractionOfParent : SSplitter::SizeToContent; })
		.MinSize_Lambda([this] { return bCollectionsExpanded ? 120.f : 32.f; })
		[
			MakeCollectionArea()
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
// clang-format on

void SREAssetBrowser::DirectorySearchChanged(const FText& Text)
{
	if (DirectorySearch.IsEmpty() && !Text.IsEmpty())
	{
		Tree->GetExpandedItems(SearchExpansion);
	}
	DirectorySearch = Text.ToString();
	RefreshDirectoryFilter();
	if (DirectorySearch.IsEmpty())
	{
		Tree->ClearExpandedItems();
		for (const auto& Item : SearchExpansion)
		{
			Tree->SetItemExpansion(Item, true);
		}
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
		bool bMatch = (Item->LibraryId + TEXT("/") + Item->Path).Contains(DirectorySearch) || Item->DisplayPath.Contains(DirectorySearch);
		for (const auto& Child : Item->Children)
		{
			bMatch = Match(Child) || bMatch;
		}
		if (bMatch)
		{
			MatchingDirectories.Add(Item);
			if (!DirectorySearch.IsEmpty())
			{
				Tree->SetItemExpansion(Item, true);
			}
		}
		return bMatch;
	};
	for (const auto& Root : Roots)
	{
		if (DirectorySearch.IsEmpty() || Match(Root))
		{
			FilteredRoots.Add(Root);
		}
	}
	Tree->RequestTreeRefresh();
}

void SREAssetBrowser::RefreshFavorites()
{
	Favorites.Reset();
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	for (const auto& Root : Roots)
	{
		TArray<FString> Paths;
		GConfig->GetArray(*(TEXT("Browser.Favorites.") + Root->LibraryId), TEXT("Paths"), Paths, Config);
		for (const auto& Path : Paths)
		{
			auto Item = MakeShared<FREDirectory>();
			Item->LibraryId = Root->LibraryId;
			Item->Path = Path;
			Item->DisplayPath = Library && Root->LibraryId == Library->Id ? Library->GetDisplayDirectory(Path) : Path;
			Favorites.Add(Item);
		}
	}
	FilterFavorites();
}

void SREAssetBrowser::FilterFavorites()
{
	VisibleFavorites = Favorites.FilterByPredicate(
	    [this](const auto& Item) { return (Item->LibraryId + TEXT("/") + Item->Path).Contains(FavoriteSearch) || Item->DisplayPath.Contains(FavoriteSearch); });
	FavoriteTree->RequestTreeRefresh();
}

void SREAssetBrowser::SelectDirectory(TSharedPtr<FREDirectory> Item, ESelectInfo::Type Cause)
{
	if (!Item || Cause == ESelectInfo::Direct)
	{
		return;
	}
	if (Loading.IsValid())
	{
		SyncTreeSelection();
		return;
	}
	if (!Library || Item->LibraryId != Library->Id)
	{
		ActiveCollectionName.Reset();
		PendingCollectionName.Reset();
		PendingCollectionLibraryId.Reset();
		PendingDirectory = Item;
		LoadAssetLibrary(FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries") /
		                (Item->LibraryId + TEXT(".reassetlib")),
		    false);
	}
	else if (Item->Path.IsEmpty() || Library->Directories.Contains(Item->Path))
	{
		Navigate(Item->Path);
	}
	else
	{
		Status = NSLOCTEXT("RE2UE",
		    "ThisFavoriteFolderIsNoLongerInTheLibrary",
		    "This favorite folder is no longer in the library; remove it from Favorites")
		             .ToString();
	}
}

TSharedPtr<SWidget> SREAssetBrowser::DirectoryMenu(bool bFavorites)
{
	const auto Selected = (bFavorites ? FavoriteTree : Tree)->GetSelectedItems();
	if (Selected.IsEmpty())
	{
		return nullptr;
	}
	const auto Item = Selected[0];
	const bool bSaved = Favorites.ContainsByPredicate(
	    [&](const auto& F) { return F->LibraryId == Item->LibraryId && F->Path == Item->Path; });
	FMenuBuilder Menu(true, nullptr);
	Menu.AddMenuEntry(bSaved ? NSLOCTEXT("RE2UE", "RemoveFromFavorites", "Remove from Favorites")
	                         : NSLOCTEXT("RE2UE", "AddToFavorites", "Add to Favorites"),
	    FText(),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this, [this, Item] { ToggleFavorite(Item); })));
	if (!bFavorites)
	{
		Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "SetGameExtractPaths", "Set Game Extract Paths"),
		    FText(),
		    FSlateIcon(),
		    FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::BindSource),
		        FCanExecuteAction::CreateSPLambda(
		            this, [this, Item] { return Library && Item->LibraryId == Library->Id && !Loading.IsValid(); })));
	}
	return Menu.MakeWidget();
}

void SREAssetBrowser::ToggleFavorite(const TSharedPtr<FREDirectory>& Item)
{
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	const FString Section = TEXT("Browser.Favorites.") + Item->LibraryId;
	TArray<FString> Paths;
	GConfig->GetArray(*Section, TEXT("Paths"), Paths, Config);
	if (Paths.Contains(Item->Path))
	{
		Paths.Remove(Item->Path);
	}
	else
	{
		Paths.Add(Item->Path);
	}
	GConfig->SetArray(*Section, TEXT("Paths"), Paths, Config);
	GConfig->FindConfigFile(Config)->Write(Config);
	RefreshFavorites();
	SyncTreeSelection();
}
TSharedRef<SWidget> SREAssetBrowser::MakeCollectionArea()
{
	const ISlateStyle* CB = FSlateStyleRegistry::FindSlateStyle(TEXT("ContentBrowser"));
	const TSharedRef<SSearchBox> Search = SNew(SSearchBox)
		.HintText(NSLOCTEXT("RE2UE", "SearchCollections", "Search Collections"))
		.OnTextChanged_Lambda([this](const FText& Text)
		{
			CollectionSearch = Text.ToString();
			BuildCollectionTree();
		});
	const TSharedRef<SSearchToggleButton> SearchToggle = SNew(SSearchToggleButton, Search)
		.OnSearchBoxShown_Lambda([this] { CollectionsArea->SetExpanded(true); });
	const TSharedRef<STreeView<TSharedPtr<FRECollection>>> TreeWidget = SAssignNew(CollectionTree, STreeView<TSharedPtr<FRECollection>>)
		.TreeItemsSource(&VisibleCollections)
		.SelectionMode(ESelectionMode::Single)
		.ClearSelectionOnClick(false)
		.OnGetChildren_Lambda([](const TSharedPtr<FRECollection>&, TArray<TSharedPtr<FRECollection>>&) {})
		.OnGenerateRow(this, &SREAssetBrowser::MakeCollectionRow)
		.OnSelectionChanged(this, &SREAssetBrowser::SelectCollection)
		.OnContextMenuOpening(this, &SREAssetBrowser::CollectionMenu);

	return SAssignNew(CollectionsArea, SExpandableArea)
		.Style(&CB->GetWidgetStyle<FExpandableAreaStyle>(TEXT("ContentBrowser.AssetTreeExpandableArea")))
		.BorderImage(CB->GetBrush(TEXT("ContentBrowser.AssetTreeHeaderBrush")))
		.BodyBorderImage(CB->GetBrush(TEXT("ContentBrowser.AssetTreeBodyBrush")))
		.HeaderPadding(FMargin(10, 4))
		.Padding(FMargin(0, 1, 0, 0))
		.AllowAnimatedTransition(true)
		.InitiallyCollapsed(!bCollectionsExpanded)
		.OnAreaExpansionChanged_Lambda([this, SearchToggle](bool bExpanded)
		{
			bCollectionsExpanded = bExpanded;
			if (!bExpanded)
			{
				SearchToggle->SetExpanded(false);
			}
			SaveViewSettings();
		})
		.HeaderContent()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Visibility(EVisibility::HitTestInvisible)
				.Text(NSLOCTEXT("RE2UE", "Collections", "Collections"))
				.TextStyle(FAppStyle::Get(), TEXT("ButtonText"))
				.Font(FAppStyle::GetFontStyle(TEXT("NormalFontBold")))
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), TEXT("SimpleButton"))
				.ToolTipText(NSLOCTEXT("RE2UE", "NewCollection_Tooltip", "Create a collection."))
				.OnClicked_Lambda([this]
				{
					CreateCollection();
					return FReply::Handled();
				})
				[
					SNew(SImage).Image(FAppStyle::GetBrush(TEXT("Icons.PlusCircle")))
				]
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
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 2)
			[
				SNew(STextBlock)
				.Text_Lambda([this]
				{
					return CollectionSearch.IsEmpty()
					           ? NSLOCTEXT("RE2UE", "CollectionsEmpty", "Click the + in the section header to create a collection.")
					           : NSLOCTEXT("RE2UE", "NoCollectionsFound", "No collections found.");
				})
				.AutoWrapText(true)
				.Justification(ETextJustify::Center)
				.Visibility_Lambda([this] { return VisibleCollections.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
			]
			+ SVerticalBox::Slot().FillHeight(1).Padding(0, 1)
			[
				SNew(SScrollBorder, TreeWidget)
				[
					TreeWidget
				]
			]
		];
}

TSharedRef<ITableRow> SREAssetBrowser::MakeCollectionRow(
    TSharedPtr<FRECollection> Collection, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(STableRow<TSharedPtr<FRECollection>>, Owner)
		.Padding(FMargin(2, 2))
		.ToolTipText(FText::FromString(Collection->Name))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 4, 0)
			[
				SNew(SBox).WidthOverride(16).HeightOverride(16)
				[
					SNew(SImage).Image(FAppStyle::GetBrush(TEXT("ContentBrowser.Sources.Collections")))
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle(TEXT("NormalFont")))
				.Text(FText::FromString(Collection->Name))
				.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
		];
}

void SREAssetBrowser::BuildCollectionTree()
{
	VisibleCollections.Reset();
	if (Library)
	{
		const TArray<TSharedPtr<FRECollection>> AllCollections = Collections.GetForLibrary(Library->Id);
		for (const TSharedPtr<FRECollection>& Collection : AllCollections)
		{
			if (CollectionSearch.IsEmpty() || Collection->Name.Contains(CollectionSearch))
			{
				VisibleCollections.Add(Collection);
			}
		}
	}
	if (CollectionTree.IsValid())
	{
		CollectionTree->RequestTreeRefresh();
		if (!ActiveCollectionName.IsEmpty())
		{
			for (const TSharedPtr<FRECollection>& Collection : VisibleCollections)
			{
				if (Collection->Name == ActiveCollectionName)
				{
					CollectionTree->SetSelection(Collection, ESelectInfo::Direct);
					break;
				}
			}
		}
	}
	if (!ActiveCollectionName.IsEmpty() && !FindActiveCollection().IsValid())
	{
		ActiveCollectionName.Reset();
		if (CollectionTree.IsValid())
		{
			CollectionTree->ClearSelection();
		}
	}
}

void SREAssetBrowser::SelectCollection(TSharedPtr<FRECollection> Collection, ESelectInfo::Type Cause)
{
	if (!Collection.IsValid() || Cause == ESelectInfo::Direct || !Library)
	{
		return;
	}
	if (Collection->LibraryId != Library->Id)
	{
		PendingDirectory.Reset();
		PendingCollectionName = Collection->Name;
		PendingCollectionLibraryId = Collection->LibraryId;
		LoadAssetLibrary(FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries") /
		                (Collection->LibraryId + TEXT(".reassetlib")), false);
		return;
	}
	ActiveCollectionName = Collection->Name;
	FilterQuery.CatalogPath.Reset();
	Tree->ClearSelection();
	FavoriteTree->ClearSelection();
	Refresh();
}

TSharedPtr<SWidget> SREAssetBrowser::CollectionMenu()
{
	TSharedPtr<FRECollection> Selected;
	if (CollectionTree.IsValid())
	{
		const TArray<TSharedPtr<FRECollection>> Items = CollectionTree->GetSelectedItems();
		if (!Items.IsEmpty())
		{
			Selected = Items[0];
		}
	}

	FMenuBuilder Menu(true, nullptr);
	Menu.BeginSection(TEXT("Collections"), NSLOCTEXT("RE2UE", "Collections", "Collections"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "NewCollection", "New Collection…"),
	    NSLOCTEXT("RE2UE", "NewCollection_Tooltip", "Create a collection."),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this, [this] { CreateCollection(); })));
	if (Selected.IsValid())
	{
		Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "Rename", "Rename…"),
		    NSLOCTEXT("RE2UE", "RenameCollectionTooltip", "Rename this collection."),
		    FSlateIcon(),
		    FUIAction(FExecuteAction::CreateSPLambda(this, [this, Selected] { RenameCollection(Selected); })));
		Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "Delete", "Delete"),
		    NSLOCTEXT("RE2UE", "DeleteCollectionTooltip", "Delete this collection."),
		    FSlateIcon(),
		    FUIAction(FExecuteAction::CreateSPLambda(this, [this, Selected] { DeleteCollection(Selected); })));
	}
	Menu.EndSection();
	return Menu.MakeWidget();
}

void SREAssetBrowser::CreateCollection(const TArray<FString>& InitialAssets)
{
	if (!Library)
	{
		Status = NSLOCTEXT("RE2UE", "SelectALibraryFirst", "Select a library first").ToString();
		return;
	}
	const FString LibraryId = Library->Id;
	ShowCollectionNameDialog(NSLOCTEXT("RE2UE", "NewCollectionTitle", "New Collection"), FString(),
	    [this, LibraryId, InitialAssets](const FString& Name, FString& Error)
	{
		if (!Collections.Create(LibraryId, Name, Error))
		{
			return false;
		}
		const FString Trimmed = Name.TrimStartAndEnd();
		if (!InitialAssets.IsEmpty())
		{
			Collections.AddAssets(LibraryId, Trimmed, InitialAssets);
		}
		Collections.Save();
		ActiveCollectionName = Trimmed;
		FilterQuery.CatalogPath.Reset();
		BuildCollectionTree();
		Refresh();
		return true;
	});
}

void SREAssetBrowser::RenameCollection(const TSharedPtr<FRECollection>& Collection)
{
	if (!Collection.IsValid())
	{
		return;
	}
	const FString LibraryId = Collection->LibraryId;
	const FString OldName = Collection->Name;
	ShowCollectionNameDialog(NSLOCTEXT("RE2UE", "RenameCollection", "Rename Collection"), OldName,
	    [this, LibraryId, OldName](const FString& Name, FString& Error)
	{
		if (!Collections.Rename(LibraryId, OldName, Name, Error))
		{
			return false;
		}
		Collections.Save();
		const FString Trimmed = Name.TrimStartAndEnd();
		if (ActiveCollectionName == OldName)
		{
			ActiveCollectionName = Trimmed;
		}
		BuildCollectionTree();
		Refresh();
		return true;
	});
}

void SREAssetBrowser::DeleteCollection(const TSharedPtr<FRECollection>& Collection)
{
	if (!Collection.IsValid())
	{
		return;
	}
	if (FMessageDialog::Open(
	        EAppMsgType::YesNo,
	        FText::Format(NSLOCTEXT("RE2UE", "DeleteCollectionConfirm", "Delete collection \"{0}\"?"),
	            FText::FromString(Collection->Name))) != EAppReturnType::Yes)
	{
		return;
	}
	const FString Name = Collection->Name;
	const FString LibraryId = Collection->LibraryId;
	Collections.Remove(LibraryId, Name);
	Collections.Save();
	if (Library && Library->Id == LibraryId && ActiveCollectionName == Name)
	{
		ActiveCollectionName.Reset();
		Refresh();
	}
	BuildCollectionTree();
}

void SREAssetBrowser::ShowCollectionNameDialog(
    const FText& Title, const FString& InitialName, TFunction<bool(const FString&, FString&)> Commit)
{
	const TSharedPtr<FString> Name = MakeShared<FString>(InitialName);
	const TSharedPtr<FString> Error = MakeShared<FString>();
	auto Window = SNew(SWindow)
		.Title(Title)
		.SizingRule(ESizingRule::Autosized)
		.SupportsMaximize(false)
		.SupportsMinimize(false);
	Window->SetContent(SNew(SBorder).Padding(0).BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Panel")))
	[
		SNew(SBox).MinDesiredWidth(420)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(16, 16, 16, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0, 0, 16, 0)
				[
					SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CollectionName", "Collection Name"))
				]
				+ SHorizontalBox::Slot().FillWidth(2)
				[
					SNew(SEditableTextBox)
					.Text(FText::FromString(InitialName))
					.SelectAllTextWhenFocused(true)
					.OnTextChanged_Lambda([Name](const FText& Text) { *Name = Text.ToString(); })
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(16, 4)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.ColorAndOpacity(FStyleColors::Warning)
				.Text_Lambda([Error] { return FText::FromString(*Error); })
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(8, 16)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(5, 0)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), TEXT("PrimaryButton"))
					.TextStyle(FAppStyle::Get(), TEXT("DialogButtonText"))
					.Text(NSLOCTEXT("RE2UE", "Save", "Save"))
					.OnClicked_Lambda([WeakWindow = TWeakPtr<SWindow>(Window), Name, Error, Commit]
					{
						FString CommitError;
						if (!Commit(*Name, CommitError))
						{
							*Error = CommitError;
							return FReply::Handled();
						}
						if (const TSharedPtr<SWindow> WindowPinned = WeakWindow.Pin())
						{
							WindowPinned->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(5, 0)
				[
					SNew(SButton)
					.TextStyle(FAppStyle::Get(), TEXT("DialogButtonText"))
					.Text(NSLOCTEXT("RE2UE", "Cancel", "Cancel"))
					.OnClicked_Lambda([WeakWindow = TWeakPtr<SWindow>(Window)]
					{
						if (const TSharedPtr<SWindow> WindowPinned = WeakWindow.Pin())
						{
							WindowPinned->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
			]
		]
	]);
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}

TArray<FString> SREAssetBrowser::GetSelectedAssetKeys() const
{
	TArray<FString> Keys;
	for (const TSharedPtr<FREAssetEntry>& Item : GetSelectedAssets())
	{
		if (Item->Type != TEXT("folder") && !Item->Key.IsEmpty())
		{
			Keys.Add(Item->Key);
		}
	}
	return Keys;
}

TArray<FString> SREAssetBrowser::GetAssetCollections(const FString& Key) const
{
	return Library ? Collections.GetCollectionsForAsset(Library->Id, Key) : TArray<FString>();
}

TSharedPtr<FRECollection> SREAssetBrowser::FindActiveCollection() const
{
	return Library && !ActiveCollectionName.IsEmpty() ? Collections.Find(Library->Id, ActiveCollectionName) : nullptr;
}
