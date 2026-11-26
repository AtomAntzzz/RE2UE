#include "SREAssetBrowser.h"
#include "Library/RE2UEBrowserSettings.h"
#include "Operations/RELocomotionPreparation.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "RE2UELog.h"
#include "SREAssetToolTip.h"
#include "SRETaskResults.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "PropertyCustomizationHelpers.h"
#include "SPositiveActionButton.h"
#include "SActionButton.h"
#include "Styling/SlateStyleRegistry.h"
#include "Styling/ToolBarStyle.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Images/SLayeredImage.h"
#include "GenericPlatform/GenericWindow.h"
#include "Widgets/Colors/SColorBlock.h"
#include "Framework/Text/SlateTextRun.h"
#include "Framework/Text/SlateTextLayout.h"
#include "Internationalization/BreakIterator.h"
#include "Internationalization/Internationalization.h"
#include "Async/Async.h"
#include "DesktopPlatformModule.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Text/STextBlock.h"
#include "Integration/REContentBrowserDrop.h"
#include "Import/REAssetBuilder.h"
#include "SRELibraryInstaller.h"
#include "SRELibraryCreator.h"
#include "SRELibraryEditor.h"
#include "Library/RELibraryWorkspace.h"
#include "SREGameExtractor.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"

static bool IsStandaloneSkeleton(const FString& Type)
{
	return Type == TEXT("fbxskel") || Type == TEXT("refskel") || Type == TEXT("skeleton");
}

static bool UsesTypeIcon(const FString& Type)
{
	return Type == TEXT("folder") || IsStandaloneSkeleton(Type) || Type == TEXT("motfsm2") || Type == TEXT("fsmv2");
}

static FString LibraryDirectory()
{
	return FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries");
}
static URE2UESubsystem* Operations()
{
	return GEditor->GetEditorSubsystem<URE2UESubsystem>();
}

// The tile view consumes ordinary wheel events; intercept only its zoom gesture.
class SREAssetTileView : public STileView<TSharedPtr<FREAssetEntry>>
{
public:
	void Construct(const FArguments& Args, TFunction<FReply(const FGeometry&, const FPointerEvent&)> InZoom)
	{
		Zoom = MoveTemp(InZoom);
		STileView::Construct(Args);
	}

	virtual FReply OnMouseWheel(const FGeometry& Geometry, const FPointerEvent& Event) override
	{
		return Event.IsControlDown() ? Zoom(Geometry, Event) : STileView::OnMouseWheel(Geometry, Event);
	}

private:
	TFunction<FReply(const FGeometry&, const FPointerEvent&)> Zoom;
};

// clang-format off
void SREAssetBrowser::Construct(const FArguments&)
{
	GetMutableDefault<URE2UEBrowserSettings>()->OnSettingChanged().AddSPLambda(this, [this](UObject*, FPropertyChangedEvent&)
	{
		if (Library && !bShutdown)
		{
			Library->SetBrowseTypes(GetDefault<URE2UEBrowserSettings>()->VisibleTypes());
			const bool bCategoryRemoved = !FilterQuery.CatalogPath.IsEmpty() && !Library->Directories.Contains(FilterQuery.CatalogPath);
			if (bCategoryRemoved) FilterQuery.CatalogPath.Reset();
			PruneNavigationHistory(bCategoryRemoved);
			RecentPaths.RemoveAll([this](const FString& Path) { return !Path.IsEmpty() && !Library->Directories.Contains(Path); });
			BuildTree();
			BuildFilterOptions();
			Refresh();
		}
	});
	FInternationalization::Get().OnCultureChanged().AddSPLambda(this, [this]
	{
		if (Library && !bShutdown)
		{
			BuildTree();
			BuildFilterOptions();
			Refresh();
			AssetListView->RebuildList();
			AssetColumnView->RebuildList();
		}
	});
	Collections.Load();
	Thumbnails = MakeShared<FREThumbnailCache>();
	bOverride = Operations()->GetOverridePreference();
	Operations()->OnResultsChanged.AddSPLambda(this, [this] { bResultsDirty = true; });
	FSlimHorizontalToolBarBuilder Toolbar(nullptr, FMultiBoxCustomization::None);
	Toolbar.SetAllowWrapButton(false);
	// Keep each button's geometry; the toolbar widget clips pixels at its bounds, like Content Browser.
	FMenuEntryResizeParams ClipOnly;
	ClipOnly.AllowClipping = false;
	ClipOnly.VisibleInOverflow = false;
	FMenuEntryStyleParams AddStyle;
	AddStyle.HorizontalAlignment = HAlign_Fill;
	Toolbar.SetStyle(FSlateStyleRegistry::FindSlateStyle(TEXT("ContentBrowser")), TEXT("ContentBrowser.ToolBar"));
	Toolbar.AddWidget(SNew(SPositiveActionButton)
	.Text(NSLOCTEXT("RE2UE", "Add", "Add"))
	.Icon(FAppStyle::GetBrush(TEXT("Icons.Plus")))
	.OnGetMenuContent(this, &SREAssetBrowser::AddMenu)
	.IsEnabled_Lambda([this] { return !Loading.IsValid(); }), AddStyle, NAME_None, true, FNewMenuDelegate(), TAttribute<EVisibility>(), ClipOnly);
	auto CanRun = FCanExecuteAction::CreateSP(this, &SREAssetBrowser::CanRunSelection);
	Toolbar.AddToolBarButton(FUIAction(FExecuteAction::CreateSPLambda(this, [this] { RunSelection(true, false); }), CanRun), NAME_None,
	                         NSLOCTEXT("RE2UE", "Validate", "Validate"), TAttribute<FText>::CreateSP(this, &SREAssetBrowser::ActionHint, false), FSlateIcon(FAppStyle::GetAppStyleSetName(),TEXT("Icons.Check")),
	                         EUserInterfaceActionType::Button, NAME_None, TAttribute<EVisibility>(), TAttribute<FText>(), ClipOnly);
	Toolbar.AddToolBarButton(FUIAction(FExecuteAction::CreateSPLambda(this, [this] { RunSelection(false, false); }), CanRun), NAME_None,
	                         NSLOCTEXT("RE2UE", "Import", "Import"), TAttribute<FText>::CreateSP(this, &SREAssetBrowser::ActionHint, true), FSlateIcon(FAppStyle::GetAppStyleSetName(),TEXT("Icons.Import")),
	                         EUserInterfaceActionType::Button, NAME_None, TAttribute<EVisibility>(), TAttribute<FText>(), ClipOnly);
	Toolbar.AddToolBarButton(FUIAction(FExecuteAction::CreateSPLambda(this, [this] { RunSelection(false, true); }), CanRun), NAME_None,
	                         NSLOCTEXT("RE2UE", "FlatImport", "Flat Import"), TAttribute<FText>::CreateLambda([this] { return FText::Format(NSLOCTEXT("RE2UE", "FlatImportAsksForASeparateUETargetFolder", "Flat Import asks for a separate UE target folder.\n{0}"), ActionHint(true)); }), FSlateIcon(FAppStyle::GetAppStyleSetName(),TEXT("Icons.FolderOpen")),
	                         EUserInterfaceActionType::Button, NAME_None, TAttribute<EVisibility>(), TAttribute<FText>(), ClipOnly);
	const auto ToolbarWidget = Toolbar.MakeWidget();
	ToolbarWidget->SetClipping(EWidgetClipping::ClipToBounds);
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	GConfig->GetInt(TEXT("Browser"),TEXT("ThumbnailPreset"), ThumbnailPreset, Config);
	GConfig->GetFloat(TEXT("Browser"),TEXT("ZoomScale"), ZoomScale, Config);
	GConfig->GetFloat(TEXT("Browser"),TEXT("TreeWidth"), TreeWidth, Config);
	GConfig->GetFloat(TEXT("Browser"),TEXT("FilterWidth"), FilterWidth, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("FavoritesExpanded"), bFavoritesExpanded, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("SourcesExpanded"), bSourcesExpanded, Config);
	GConfig->GetFloat(TEXT("Browser"),TEXT("FavoritesFraction"), FavoritesFraction, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("HorizontalFilterLayout"), bHorizontalFilterLayout, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("SortByName"), bSortByName, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("SortDescending"), bDescending, Config);
	int32 ViewTypeIndex = int32(ViewType);
	GConfig->GetInt(TEXT("Browser"),TEXT("ViewType"), ViewTypeIndex, Config);
	ViewType = EREAssetViewType(FMath::Clamp(ViewTypeIndex, 0, 2));
	GConfig->GetBool(TEXT("Browser"),TEXT("ShowSourcesPanel"), bShowSourcesPanel, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("ShowFavorites"), bShowFavorites, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("ShowFolders"), bShowFolders, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("SearchClassNames"), FilterQuery.bSearchClassNames, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("SearchAssetPaths"), FilterQuery.bSearchAssetPaths, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("SearchCollectionNames"), FilterQuery.bSearchCollectionNames, Config);
	GConfig->GetBool(TEXT("Browser"),TEXT("CollectionsExpanded"), bCollectionsExpanded, Config);
	GConfig->GetFloat(TEXT("Browser"),TEXT("CollectionsFraction"), CollectionsFraction, Config);
	CollectionsFraction = FMath::Clamp(CollectionsFraction, KINDA_SMALL_NUMBER, 1.f - KINDA_SMALL_NUMBER);
	FavoritesFraction = FMath::Clamp(FavoritesFraction, KINDA_SMALL_NUMBER, 1.f - KINDA_SMALL_NUMBER);
	ThumbnailPreset = FMath::Clamp(ThumbnailPreset, 0, 5);
	ZoomScale = FMath::Clamp(ZoomScale, 0.f, 1.f);
	TreeWidth = FMath::Max(95.f, TreeWidth);
	FilterWidth = FMath::Max(95.f, FilterWidth);
	UpdateThumbnailSize();
	const ISlateStyle* CB = FSlateStyleRegistry::FindSlateStyle(TEXT("ContentBrowser"));
	const FMargin NavigationPadding = CB->GetWidgetStyle<FToolBarStyle>(TEXT("ContentBrowser.ToolBar")).BlockPadding;
	auto HistoryButton = [this](int32 Delta)
	{
		return SNew(SActionButton)
			.ActionButtonType(EActionButtonType::Simple)
			.IsEnabled_Lambda([this,Delta] { return !Loading.IsValid() && History.IsValidIndex(HistoryIndex + Delta); })
			.ToolTipText_Lambda([this,Delta] { return FText::FromString(History.IsValidIndex(HistoryIndex + Delta) ? (History[HistoryIndex + Delta].Path.IsEmpty() ? Library->Id : Library->GetDisplayDirectory(History[HistoryIndex + Delta].Path)) : FString()); })
			.OnClicked_Lambda([this,Delta]
			{
				MoveHistory(Delta);
				return FReply::Handled();
			})
			.Icon(FAppStyle::GetBrush(Delta < 0 ? TEXT("Icons.CircleArrowLeft") : TEXT("Icons.CircleArrowRight")));
	};
	auto FilterIcon = SNew(SLayeredImage).Image(FAppStyle::GetBrush(TEXT("Icons.Filter"))).ColorAndOpacity(FSlateColor::UseForeground());
	FilterIcon->AddLayer(TAttribute<const FSlateBrush*>::CreateLambda([this]() -> const FSlateBrush*
	{
		for (const auto& Group : FilterValues)
		{
			for (const auto& Filter : Group)
			{
				if (Filter.Value)
				{
					return FAppStyle::GetBrush(TEXT("Icons.BadgeModified"));
				}
			}
		}
		return nullptr;
	}));
	ChildSlot
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Panel"))).Padding(0)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SSeparator).Thickness(2)
			]
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SSplitter).PhysicalSplitterHandleSize(2)
				+ SSplitter::Slot()
				.SizeRule(SSplitter::SizeToContent)
				.MinSize_Lambda([this] { return bShowSourcesPanel ? 95.f : 0.f; })
				.Resizable(true)
				.OnSlotResized_Lambda([this](float Value)
				{
					TreeWidth = Value;
					SaveViewSettings();
				})
				[
					SNew(SBox).WidthOverride_Lambda([this] { return TreeWidth; }).Visibility_Lambda([this] { return bShowSourcesPanel ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						MakeSourcesPanel()
					]
				]
				+ SSplitter::Slot()
				.SizeRule(SSplitter::SizeToContent)
				.MinSize_Lambda([this] { return bHorizontalFilterLayout ? 0.f : 95.f; })
				.Resizable(true)
				.OnSlotResized_Lambda([this](float Value)
				{
					FilterWidth = Value;
					SaveViewSettings();
				})
				[
					SNew(SBox).WidthOverride_Lambda([this] { return FilterWidth; }).Visibility_Lambda([this] { return HasFilters() && !bHorizontalFilterLayout ? EVisibility::Visible : EVisibility::Collapsed; })
					[
						SNew(SBorder).BorderImage(CB->GetBrush(TEXT("ContentBrowser.VerticalFilterViewBodyBrush"))).Padding(0)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
							[
								SNew(SBorder).BorderImage(CB->GetBrush(TEXT("ContentBrowser.VerticalFilterViewHeaderBrush"))).Padding(10, 4)
								[
									SNew(SBox).HeightOverride(24).VAlign(VAlign_Center)
									[
										SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "Filters2", "Filters")).Font(FAppStyle::GetFontStyle(TEXT("NormalFontBold")))
									]
								]
							]
							+ SVerticalBox::Slot().FillHeight(1)
							[
								SNew(SScrollBox)
								+ SScrollBox::Slot()
								[
									SAssignNew(FilterChips, SVerticalBox)
								]
							]
						]
					]
				]
				+ SSplitter::Slot().Value(1)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(3, 4)
					[
						SAssignNew(NavigationRow, SHorizontalBox)
						+ SHorizontalBox::Slot().FillContentWidth(0.f, 1.f).VAlign(VAlign_Center).Padding(5, 0, 0, 0)
						[
							ToolbarWidget
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(NavigationPadding)
						[
							HistoryButton(-1)
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(NavigationPadding)
						[
							HistoryButton(1)
						]
						+ SHorizontalBox::Slot().FillContentWidth(1).MinWidth(100).VAlign(VAlign_Center).Padding(NavigationPadding)
						[
							SNew(SBox).HeightOverride(24)
							[
								SNew(SComboButton)
								.ComboButtonStyle(&FAppStyle::GetWidgetStyle<FComboBoxStyle>(TEXT("ComboBox")).ComboButtonStyle)
								.OnGetMenuContent_Lambda([this] { return PathMenu(FString(), true); })
								.ContentPadding(0)
								.ButtonContent()
								[
									SAssignNew(Breadcrumbs, SBreadcrumbTrail<FString>)
									.PersistentBreadcrumbs(true)
									.ButtonStyle(FAppStyle::Get(),TEXT("SimpleButton"))
									.TextStyle(FAppStyle::Get(),TEXT("NormalText"))
									.ButtonContentPadding(FMargin(2, 2))
									.DelimiterImage(FAppStyle::GetBrush(TEXT("Icons.ChevronRight")))
									.OnCrumbClicked(this, &SREAssetBrowser::Navigate)
									.HasCrumbMenuContent_Lambda([this](const FString& Parent)
									{
										if (!Library)return false;
										for (const auto& Path : Library->Directories)if (FPaths::GetPath(Path) == Parent)return true;
										return false;
									})
									.GetCrumbMenuContent_Lambda([this](const FString& Parent) { return PathMenu(Parent, false); })
								]
							]
						]
						+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(5, 2, 0, 0)
						[
							SNew(SComboButton)
							.ComboButtonStyle(FAppStyle::Get(),TEXT("SimpleComboButton"))
							.HasDownArrow(false)
							.OnGetMenuContent(this, &SREAssetBrowser::SettingsMenu)
							.ToolTipText(NSLOCTEXT("RE2UE", "Settings", "Settings"))
							.ButtonContent()
							[
								SNew(SImage).Image(FAppStyle::GetBrush(TEXT("Icons.Settings")))
							]
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
					[
						SAssignNew(AssetSearchRow, SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 6, 0)
						[
							SNew(SComboButton)
							.ComboButtonStyle(FAppStyle::Get(),TEXT("SimpleComboButtonWithIcon"))
							.ContentPadding(FMargin(1, 0))
							.ForegroundColor(FSlateColor::UseStyle())
							.OnGetMenuContent(this, &SREAssetBrowser::FilterMenu)
							.ButtonContent()
							[
								FilterIcon
							]
							.ToolTipText(NSLOCTEXT("RE2UE", "Filters", "Filters"))
						]
						+ SHorizontalBox::Slot().FillWidth(1).MaxWidth(640)
						[
							SNew(SSearchBox)
							.DelayChangeNotificationsWhileTyping(true)
							.HintText(NSLOCTEXT("RE2UE", "SearchNamesOrSourcePathsInTheCurrentCategory", "Search names or source paths in the current category"))
							.OnTextChanged_Lambda([this](const FText& Text)
							{
								FilterQuery.Search = Text.ToString();
								Refresh();
							})
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
						[
							SNew(SComboButton)
							.ComboButtonStyle(FAppStyle::Get(),TEXT("SimpleComboButton"))
							.OnGetMenuContent(this, &SREAssetBrowser::SortMenu)
							.ButtonContent()
							[
								SNew(SImage).Image_Lambda([this] { return FAppStyle::GetBrush(bDescending ? TEXT("Icons.SortUp") : TEXT("Icons.SortDown")); })
							]
							.ToolTipText(NSLOCTEXT("RE2UE", "SortToolTip", "Sorting options for the current asset view."))
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 4)
					[
						SAssignNew(HorizontalFilterChips, SWrapBox)
						.UseAllottedSize(true)
						.Visibility_Lambda([this] { return HasFilters() && bHorizontalFilterLayout ? EVisibility::Visible : EVisibility::Collapsed; })
					]
					+ SVerticalBox::Slot().FillHeight(1)
					[
						SAssignNew(AssetViewSwitcher, SWidgetSwitcher)
						.WidgetIndex_Lambda([this] { return int32(ViewType); })
						+ SWidgetSwitcher::Slot()
						[
							SAssignNew(Tiles, SREAssetTileView, [this](const FGeometry& G,const FPointerEvent& E){return ZoomThumbnails(G,E);})
							.ListItemsSource(&Visible)
							.ItemWidth_Lambda([this] { return ThumbnailSize + 8; })
							.ItemHeight_Lambda([this] { return ThumbnailSize + 9 + (ThumbnailPreset == 0 ? 0 : 67); })
							.ItemAlignment(EListItemAlignment::LeftAligned)
							.SelectionMode(ESelectionMode::Multi)
							.OnGenerateTile(this, &SREAssetBrowser::MakeTile)
							.OnMouseButtonDoubleClick_Lambda([this](auto Item) { if (Item->Type == TEXT("folder"))Navigate(Item->Path); })
							.OnContextMenuOpening(this, &SREAssetBrowser::SelectionMenu)
						]
						+ SWidgetSwitcher::Slot()
						[
							SAssignNew(AssetListView, SListView<TSharedPtr<FREAssetEntry>>)
							.ListItemsSource(&Visible)
							.SelectionMode(ESelectionMode::Multi)
							.OnGenerateRow(this, &SREAssetBrowser::MakeListRow)
							.OnMouseButtonDoubleClick_Lambda([this](auto Item) { if (Item->Type == TEXT("folder"))Navigate(Item->Path); })
							.OnContextMenuOpening(this, &SREAssetBrowser::SelectionMenu)
						]
						+ SWidgetSwitcher::Slot()
						[
							MakeColumnView()
						]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(8, 4)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)
				[
					SNew(STextBlock)
					.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					.Text_Lambda([this]
					{
						const int32 NumAssets = Visible.Num();
						const int32 NumSelected = GetNumSelectedAssets();
						FText Count;
						if (NumSelected == 0)
						{
							Count = NumAssets == 1
							            ? NSLOCTEXT("RE2UE", "AssetCountLabelSingular", "1 item")
							            : FText::Format(NSLOCTEXT("RE2UE", "AssetCountLabelPlural", "{0} items"),
							                  FText::AsNumber(NumAssets));
						}
						else
						{
							Count = NumAssets == 1
							            ? FText::Format(
							                  NSLOCTEXT("RE2UE", "AssetCountLabelSingularPlusSelection", "1 item ({0} selected)"),
							                  FText::AsNumber(NumSelected))
							            : FText::Format(
							                  NSLOCTEXT("RE2UE", "AssetCountLabelPluralPlusSelection", "{0} items ({1} selected)"),
							                  FText::AsNumber(NumAssets), FText::AsNumber(NumSelected));
						}
						return Status.IsEmpty()
						           ? Count
						           : FText::Format(NSLOCTEXT("RE2UE", "AssetCountWithStatus", "{0}   {1}"), Count,
						                 FText::FromString(Status));
					})
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.Text(NSLOCTEXT("RE2UE", "CancelLoading", "Cancel loading"))
					.Visibility_Lambda([this] { return Loading.IsValid() ? EVisibility::Visible : EVisibility::Collapsed; })
					.IsEnabled_Lambda([this] { return LibraryWork && LibraryWork->CanCancel(); })
					.OnClicked_Lambda([this]
					{
						LibraryWork->bCancel = true;
						return FReply::Handled();
					})
				]
			]
		]
	];
	TArray<FString> Installed;
	IFileManager::Get().FindFiles(Installed, *(LibraryDirectory() / TEXT("*.reassetlib")), true, false);
	if (!Installed.IsEmpty()) LoadAssetLibrary(LibraryDirectory() / Installed[0], false);
}
// clang-format on

SREAssetBrowser::~SREAssetBrowser()
{
	Shutdown();
}

void SREAssetBrowser::Shutdown()
{
	if (bShutdown)
	{
		return;
	}
	SaveViewSettings();
	bShutdown = true;
	if (LibraryWork && LibraryWork->CanCancel())
	{
		LibraryWork->bCancel = true;
	}
	if (Loading.IsValid())
	{
		Loading.Wait();
	}
	for (auto& Weak : Windows)
	{
		if (auto Window = Weak.Pin())
		{
			Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());
			Window->SetContent(SNullWidget::NullWidget);
			// Slate is already draining its global window queue during engine exit.
			// Re-entering that queue here can destroy other editors mid-destructor.
			if (!IsEngineExitRequested())
			{
				Window->RequestDestroyWindow();
			}
		}
	}
	Windows.Reset();
	ChildSlot[SNullWidget::NullWidget];
	Thumbnails.Reset();
}

void SREAssetBrowser::Tick(const FGeometry& Geometry, double, float)
{
	if (bShutdown)
	{
		return;
	}
	const float Width = Geometry.GetLocalSize().X;
	if (Width > 0)
	{
		const bool bShowFilterColumn = HasFilters() && !bHorizontalFilterLayout;
		const float FilterMinimum = bShowFilterColumn ? 95.f : 0.f;
		TreeWidth = FMath::Clamp(TreeWidth, 95.f, FMath::Max(95.f, Width - 300.f - FilterMinimum - 4.f));
		if (bShowFilterColumn)
		{
			FilterWidth = FMath::Clamp(FilterWidth, 95.f, FMath::Max(95.f, Width - 300.f - TreeWidth - 4.f));
		}
	}
	Thumbnails->Tick();
	if (bResultsDirty && !Loading.IsValid())
	{
		bResultsDirty = false;
		Refresh();
	}
	if (Loading.IsValid() && LibraryWork)
	{
		FText Stage;
		switch (LibraryWork->Phase.Load())
		{
		case ERELibraryPhase::Reading:
			Stage = NSLOCTEXT("RE2UE", "ReadingLibraryPackage", "Reading library package");
			break;
		case ERELibraryPhase::Indexing:
			Stage = NSLOCTEXT("RE2UE", "BuildingIndex", "Building index");
			break;
		case ERELibraryPhase::Copying:
			Stage = NSLOCTEXT("RE2UE", "CopyingLibraryPackage", "Copying library package");
			break;
		case ERELibraryPhase::Committing:
			Stage = NSLOCTEXT("RE2UE",
			    "FinishingInstallationCancellationIsTemporarilyUnavailable",
			    "Finishing installation; cancellation is temporarily unavailable");
			break;
		}
		Status = FString::Printf(
		    TEXT("%s · %d / %d"), *Stage.ToString(), LibraryWork->Completed.Load(), LibraryWork->Total.Load());
	}
	if (Loading.IsValid() && Loading.IsReady())
	{
		FLoaded Result = Loading.Consume();
		LibraryWork.Reset();
		if (!Result.Error.IsEmpty())
		{
			PendingDirectory.Reset();
			Status = Result.Error;
			SyncTreeSelection();
			return;
		}
		if (bInstallingLocal && (!Library || Library->Id != Result.Library->Id))
		{
			BuildTree();
			Status = NSLOCTEXT("RE2UE",
			    "InstallationCompleteSelectTheNewLibraryOnTheLeft",
			    "Installation complete; select the new library on the left")
			             .ToString();
			return;
		}
		Result.Library->SetBrowseTypes(GetDefault<URE2UEBrowserSettings>()->VisibleTypes());
		const bool bSameLibrary = Library && Library->Id == Result.Library->Id;
		const bool bCategoryRemoved = bSameLibrary && !FilterQuery.CatalogPath.IsEmpty() &&
		                              !Result.Library->Directories.Contains(FilterQuery.CatalogPath);
		if (!bSameLibrary || bCategoryRemoved)
		{
			FilterQuery.CatalogPath.Reset();
		}
		if (bSameLibrary)
		{
			SaveHistorySelection();
		}
		ClearAssetSelection();
		Library = Result.Library;
		if (Result.bRebuilt)
		{
			Operations()->InvalidateLibrary(Library->Id);
		}
		Operations()->RegisterLibrary(Library);
		BindingId = Library->Id;
		if (!PendingCollectionName.IsEmpty() && PendingCollectionLibraryId == Library->Id)
		{
			ActiveCollectionName = PendingCollectionName;
			PendingCollectionName.Reset();
			PendingCollectionLibraryId.Reset();
		}
		else if (!bSameLibrary)
		{
			ActiveCollectionName.Reset();
		}
		BuildCollectionTree();
		Thumbnails = MakeShared<FREThumbnailCache>();
		if (!bSameLibrary)
		{
			History.Reset();
			HistoryIndex = 0;
			History.Add({FilterQuery.CatalogPath, {}});
			RecentPaths.Reset();
			GConfig->GetArray(*(TEXT("Browser.Recent.") + Library->Id),
			    TEXT("Paths"),
			    RecentPaths,
			    FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini"));
			for (int32 I = 0; I < 4; ++I)
			{
				FilterValues[I].Reset();
			}
			ApplyFilters();
		}
		else
		{
			PruneNavigationHistory(bCategoryRemoved);
		}
		RecentPaths.RemoveAll(
		    [this](const FString& Path) { return !Path.IsEmpty() && !Library->Directories.Contains(Path); });
		RememberPath();
		BuildTree();
		BuildFilterOptions();
		Refresh();
		for (const auto& Item : Visible)
		{
			if (History[HistoryIndex].Selection.Contains(Item->Key))
			{
				SetAssetItemSelection(Item, true);
			}
		}
		FString LoadSummary =
		    FText::Format(NSLOCTEXT("RE2UE", "LibraryLoadSummary", "{0} · {1} browsable entries · loaded in {2} s{3}"),
		        FText::FromString(Library->Game),
		        Library->BrowseEntries.Num(),
		        FText::AsNumber(Result.Seconds),
		        bCategoryRemoved ? NSLOCTEXT("RE2UE",
		                               "CategoryRemovedSuffix",
		                               " · The previous category was removed; returned to the library root")
		                         : FText::GetEmpty())
		        .ToString();
		if (Result.bRebuilt)
		{
			LoadSummary +=
			    NSLOCTEXT("RE2UE", "IndexRebuiltFromTheLocalPackage", " · Index rebuilt from the local package: ")
			        .ToString() +
			    Library->CacheMissReason;
		}
		UE_LOG(LogRE2UE, Display, TEXT("%s · Package: %s"), *LoadSummary, *Library->PackagePath);
		// Keep load diagnostics in the log; the footer only retains actionable messages.
		Status = bCategoryRemoved ? NSLOCTEXT("RE2UE",
		                                "TheOriginalCategoryWasRemovedReturnedToTheLibrary2",
		                                "The original category was removed; returned to the library root")
		                                .ToString()
		                          : FString();
		if (!Result.Warning.IsEmpty())
		{
			Status = Result.Warning;
			UE_LOG(LogRE2UE, Warning, TEXT("%s"), *Status);
		}
		if (PendingDirectory)
		{
			const auto Target = PendingDirectory;
			PendingDirectory.Reset();
			if (Target->Path.IsEmpty() || Library->Directories.Contains(Target->Path))
			{
				Navigate(Target->Path);
			}
			else
			{
				Status = NSLOCTEXT("RE2UE",
				    "ThisFavoriteFolderIsNoLongerInTheLibrary",
				    "This favorite folder is no longer in the library; remove it from Favorites")
				             .ToString();
			}
		}
	}
	if (!LastTask.IsEmpty())
	{
		const FRETaskResult& Task = *Operations()->FindTask(LastTask);
		const bool bRunning = Task.State == ERETaskState::Preparing || Task.State == ERETaskState::Running;
		if (bTaskWasRunning && !bRunning)
		{
			Refresh();
		}
		if (bRunning || bTaskWasRunning)
		{
			Status = Task.Message;
		}
		bTaskWasRunning = bRunning;
	}
}

void SREAssetBrowser::LoadAssetLibrary(const FString& Path, bool bInstall)
{
	if (Loading.IsValid())
	{
		return;
	}
	bInstallingLocal = bInstall;
	LibraryWork = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
	Status = NSLOCTEXT("RE2UE", "ReadingLibrary", "Reading library…").ToString();
	Loading = Async(EAsyncExecution::ThreadPool,
	    [Path, bInstall, Work = LibraryWork]
	{
		FLoaded Result;
		const double Start = FPlatformTime::Seconds();
		auto NewLibrary = MakeShared<FREAssetLibrary>();
		const FString Id = FPaths::GetBaseFilename(Path);
		FString InstalledPath = Path;
		if (bInstall)
		{
			InstalledPath = LibraryDirectory() / (Id + TEXT(".reassetlib"));
			if (!FREAssetLibrary::Install(Path, Id, InstalledPath, Result.Error, Work.Get()))
			{
				return Result;
			}
		}
		NewLibrary->Id = Id;
		NewLibrary->PackagePath = InstalledPath;
		FRELibraryWork* ReadWork = bInstall ? nullptr : Work.Get();
		if (!NewLibrary->ReadCache(InstalledPath + TEXT(".index"), ReadWork))
		{
			Result.bRebuilt = true;
			if (!NewLibrary->Load(InstalledPath, Id, Result.Error, ReadWork))
			{
				return Result;
			}
			NewLibrary->SaveCache(InstalledPath + TEXT(".index"));
		}
		Result.Library = NewLibrary;
		FRELibraryWorkspace::ApplySavedCatalog(*NewLibrary, Result.Warning);
		Result.Seconds = FPlatformTime::Seconds() - Start;
		return Result;
	});
}

void SREAssetBrowser::BuildTree()
{
	Roots.Reset();
	TMap<FString, TSharedPtr<FREDirectory>> Nodes;
	auto Root = MakeShared<FREDirectory>();
	if (Library)
	{
		Root->LibraryId = Library->Id;
		Nodes.Add(TEXT(""), Root);
		Roots.Add(Root);
	}
	TArray<FString> Installed;
	IFileManager::Get().FindFiles(Installed, *(LibraryDirectory() / TEXT("*.reassetlib")), true, false);
	for (const auto& Name : Installed)
	{
		if (!Library || FPaths::GetBaseFilename(Name) != Library->Id)
		{
			auto Other = MakeShared<FREDirectory>();
			Other->LibraryId = FPaths::GetBaseFilename(Name);
			Roots.Add(Other);
		}
	}
	TArray<FString> Paths;
	if (Library)
	{
		Paths = Library->Directories.Array();
	}
	Paths.Sort();
	for (const FString& Path : Paths)
	{
		auto Node = MakeShared<FREDirectory>();
		Node->Path = Path;
		Node->DisplayPath = Library->GetDisplayDirectory(Path);
		Node->LibraryId = Library->Id;
		Nodes.Add(Path, Node);
		Nodes.FindChecked(FPaths::GetPath(Path))->Children.Add(Node);
	}
	for (const auto& Node : Nodes)
	{
		Node.Value->Children.Sort([](const auto& A, const auto& B) { return A->DisplayPath < B->DisplayPath; });
	}
	SearchExpansion.Reset();
	RefreshDirectoryFilter();
	RefreshFavorites();
	if (Library)
	{
		Tree->SetItemExpansion(Root, true);
	}
	SyncTreeSelection();
	BuildCollectionTree();
}

void SREAssetBrowser::PruneNavigationHistory(bool bCategoryRemoved)
{
	for (int32 I = History.Num() - 1; I >= 0; --I)
	{
		if (!History[I].Path.IsEmpty() && !Library->Directories.Contains(History[I].Path))
		{
			History.RemoveAt(I);
			if (I < HistoryIndex)
			{
				--HistoryIndex;
			}
		}
	}
	for (auto& H : History)
	{
		H.Selection.RemoveAll([this](const FString& Key) { return !Library->ByKey.Contains(Key); });
	}
	if (bCategoryRemoved)
	{
		History.SetNum(HistoryIndex);
		History.Add({FilterQuery.CatalogPath, {}});
		HistoryIndex = History.Num() - 1;
	}
}

void SREAssetBrowser::Navigate(const FString& CatalogPath)
{
	if (!Library || Loading.IsValid())
	{
		return;
	}
	const bool bWasCollection = !ActiveCollectionName.IsEmpty();
	ActiveCollectionName.Reset();
	if (CollectionTree.IsValid())
	{
		CollectionTree->ClearSelection();
	}
	if (FilterQuery.CatalogPath == CatalogPath && !bWasCollection)
	{
		return;
	}
	SaveHistorySelection();
	History.SetNum(HistoryIndex + 1);
	History.Add({CatalogPath, {}});
	if (History.Num() > 300)
	{
		History.RemoveAt(0);
	}
	HistoryIndex = History.Num() - 1;
	FilterQuery.CatalogPath = CatalogPath;
	RememberPath();
	ClearAssetSelection();
	SyncTreeSelection();
	Refresh();
}

void SREAssetBrowser::SyncTreeSelection()
{
	Tree->ClearSelection();
	FavoriteTree->ClearSelection();
	if (!Library)
	{
		return;
	}
	for (const auto& Item : VisibleFavorites)
	{
		if (Item->LibraryId == Library->Id && Item->Path == FilterQuery.CatalogPath)
		{
			FavoriteTree->SetSelection(Item, ESelectInfo::Direct);
		}
	}
	TArray<TSharedPtr<FREDirectory>> Pending = Roots;
	while (!Pending.IsEmpty())
	{
		auto Node = Pending.Pop();
		if (Node->LibraryId != Library->Id)
		{
			continue;
		}
		if (Node->Path == FilterQuery.CatalogPath && (DirectorySearch.IsEmpty() || MatchingDirectories.Contains(Node)))
		{
			Tree->SetSelection(Node, ESelectInfo::Direct);
			Tree->RequestScrollIntoView(Node);
		}
		if (Node->Path.IsEmpty() ||
		    FilterQuery.CatalogPath.StartsWith(Node->Path + TEXT("/"), ESearchCase::CaseSensitive))
		{
			Tree->SetItemExpansion(Node, true);
		}
		Pending.Append(Node->Children);
	}
}

void SREAssetBrowser::LibraryInstalled(const FString& Path)
{
	if (Library && Library->Id == FPaths::GetBaseFilename(Path))
	{
		LoadAssetLibrary(Path, false);
	}
	else
	{
		BuildTree();
	}
}

void SREAssetBrowser::Refresh()
{
	if (!Library)
	{
		return;
	}
	const TSharedPtr<FRECollection> ActiveCollection = FindActiveCollection();
	if (!ActiveCollectionName.IsEmpty() && !ActiveCollection.IsValid())
	{
		ActiveCollectionName.Reset();
	}
	FRELibraryQuery Query = FilterQuery;
	if (ActiveCollection.IsValid())
	{
		Query.CatalogPath.Reset();
		Query.bIgnoreCatalogPath = true;
		Query.bRestrictToKeys = true;
		Query.Keys = ActiveCollection->AssetKeys;
	}
	Visible = Library->Query(Query);
	// Availability is populated by explicit validation; browsing never probes every source file.
	if (bAvailableOnly)
	{
		const auto Available = Operations()->GetKnownAvailableKeys(BindingId);
		Visible.RemoveAll([&](const auto& Entry) { return !Available.Contains(Entry->Key); });
	}
	if (bShowFolders && !ActiveCollection.IsValid() && FilterQuery.Search.IsEmpty() && FilterQuery.Types.IsEmpty() &&
	    FilterQuery.Categories.IsEmpty() && FilterQuery.Tags.IsEmpty() && !bAvailableOnly)
	{
		for (const auto& Path : Library->Directories)
		{
			if (FPaths::GetPath(Path) == FilterQuery.CatalogPath)
			{
				auto FolderEntry = MakeShared<FREAssetEntry>();
				FolderEntry->Path = Path;
				FolderEntry->DisplayName = FPaths::GetCleanFilename(Library->GetDisplayDirectory(Path));
				FolderEntry->Type = TEXT("folder");
				Visible.Add(FolderEntry);
			}
		}
	}
	Visible.Sort([this](const auto& A, const auto& B)
	{
		if ((A->Type == TEXT("folder")) != (B->Type == TEXT("folder")))
		{
			return A->Type == TEXT("folder");
		}
		const int32 Compare = bSortByName
		                          ? A->GetDisplayName().Compare(B->GetDisplayName(), ESearchCase::IgnoreCase)
		                          : A->Path.Compare(B->Path, ESearchCase::IgnoreCase);
		return bDescending ? Compare > 0 : Compare < 0;
	});
	RebuildAssetList();
	UpdateNavigation();
	Status.Reset();
}

// clang-format off
TSharedRef<ITableRow> SREAssetBrowser::MakeDirectory(TSharedPtr<FREDirectory> Item, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(STableRow<TSharedPtr<FREDirectory>>, Owner).ToolTipText(FText::FromString(Item->LibraryId + TEXT("/") + Item->Path)).Padding(FMargin(2, Item->Path.IsEmpty() ? 3 : 0, 4, 0))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 2, 0)
			[
				SNew(SBox).WidthOverride(16).HeightOverride(16)
				[
					SNew(SImage).ColorAndOpacity(FStyleColors::AccentFolder).Image_Lambda([this,Item] { return FAppStyle::GetBrush(Tree->IsItemExpanded(Item) ? TEXT("ContentBrowser.AssetTreeFolderOpen") : TEXT("ContentBrowser.AssetTreeFolderClosed")); })
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Font(FAppStyle::GetFontStyle(TEXT("NormalFont")))
				.HighlightText_Lambda([this,bFavorite=Owner == FavoriteTree] { return FText::FromString(bFavorite ? FavoriteSearch : DirectorySearch); })
				.Text(FText::FromString(Item->Path.IsEmpty() ? Item->LibraryId : FPaths::GetCleanFilename(Item->DisplayPath)))
			]
		];
}
// clang-format on

SREAssetBrowser::FStatusPresentation SREAssetBrowser::EntryPresentation(const FString& Key) const
{
	const FREItemResult State = Operations()->GetEntryStatus(BindingId, Key);
	const FString Sources[] = {
	    NSLOCTEXT("RE2UE", "SourceUnknownRunValidate", "Source unknown; run Validate").ToString(),
	    NSLOCTEXT("RE2UE", "NoExtractedFolderBound", "No extracted folder bound").ToString(),
	    NSLOCTEXT("RE2UE", "LocalSourceAvailable", "Local source available").ToString(),
	    NSLOCTEXT("RE2UE", "SourceFileMissing", "Source file missing").ToString()};
	const FString Checks[] = {NSLOCTEXT("RE2UE", "NotValidatedRunValidate", "Not validated; run Validate").ToString(),
	    NSLOCTEXT("RE2UE", "ValidationPassedDoesNotMeanImported", "Validation passed (does not mean imported)")
	        .ToString(),
	    NSLOCTEXT("RE2UE", "ValidationHasWarnings", "Validation has warnings").ToString(),
	    NSLOCTEXT("RE2UE", "ValidationBlocked", "Validation blocked").ToString(),
	    NSLOCTEXT("RE2UE", "ImportIsNotSupportedForThisType", "Import is not supported for this type").ToString()};
	FStatusPresentation Result;
	Result.Text = FString(Sources[int32(State.Source)]) + TEXT(" · ") + Checks[int32(State.Check)];
	bool bMappingProblem = false;
	bool bImported = false;
	for (const auto& Mapping : Operations()->GetMappingDetails(Key))
	{
		if (Mapping.State == EREMappingState::Missing)
		{
			bMappingProblem = true;
			Result.Text +=
			    NSLOCTEXT("RE2UE", "NImportTargetMissing", "\nImport target missing: ").ToString() + Mapping.Target;
		}
		if (Mapping.State == EREMappingState::WrongType)
		{
			bMappingProblem = true;
			Result.Text +=
			    NSLOCTEXT("RE2UE", "NImportTargetTypeMismatch", "\nImport target type mismatch: ").ToString() +
			    Mapping.Target;
		}
		if (Mapping.bNeedsRecheck)
		{
			bMappingProblem = true;
			Result.Text += NSLOCTEXT("RE2UE", "NReimportRequired", "\nReimport required: ").ToString() + Mapping.Target;
		}
		bImported |= Mapping.State == EREMappingState::Valid && !Mapping.bNeedsRecheck;
	}
	if (State.Source == ERESourceState::Missing || State.Check == ERECheckState::Blocked)
	{
		Result.Badge = TEXT("Perforce.MarkedForDelete");
	}
	else if (State.Check == ERECheckState::Unsupported)
	{
		Result.Badge = TEXT("SourceControl.StatusIcon.Off");
	}
	else if (bMappingProblem)
	{
		Result.Badge = TEXT("Perforce.NotAtHeadRevision");
	}
	else if (bImported)
	{
		Result.Badge = TEXT("Perforce.CheckedOut");
	}
	else if (State.Check == ERECheckState::Passed || State.Check == ERECheckState::Warning)
	{
		Result.Badge = TEXT("SourceControl.StatusIcon.On");
		Result.Text = NSLOCTEXT("RE2UE", "ReadyToImport", "Ready to import").ToString() + TEXT(" · ") + Result.Text;
	}
	else
	{
		Result.Badge = TEXT("SourceControl.StatusIcon.Unknown");
	}
	return Result;
}

// clang-format off
TSharedRef<SWidget> SREAssetBrowser::StatusIcon(const FStatusPresentation& State) const
{
	return SNew(SBox).WidthOverride(16).HeightOverride(16)
		[
			SNew(SImage).Image(FAppStyle::GetBrush(State.Badge))
		];
}
// clang-format on

TArray<TSharedPtr<FREAssetEntry>> SREAssetBrowser::GetSelectedAssets() const
{
	switch (ViewType)
	{
	case EREAssetViewType::List:
		return AssetListView.IsValid() ? AssetListView->GetSelectedItems() : TArray<TSharedPtr<FREAssetEntry>>();
	case EREAssetViewType::Column:
		return AssetColumnView.IsValid() ? AssetColumnView->GetSelectedItems() : TArray<TSharedPtr<FREAssetEntry>>();
	default:
		return Tiles.IsValid() ? Tiles->GetSelectedItems() : TArray<TSharedPtr<FREAssetEntry>>();
	}
}

int32 SREAssetBrowser::GetNumSelectedAssets() const
{
	switch (ViewType)
	{
	case EREAssetViewType::List:
		return AssetListView.IsValid() ? AssetListView->GetNumItemsSelected() : 0;
	case EREAssetViewType::Column:
		return AssetColumnView.IsValid() ? AssetColumnView->GetNumItemsSelected() : 0;
	default:
		return Tiles.IsValid() ? Tiles->GetNumItemsSelected() : 0;
	}
}

bool SREAssetBrowser::IsAssetItemSelected(const TSharedPtr<FREAssetEntry>& Item) const
{
	switch (ViewType)
	{
	case EREAssetViewType::List:
		return AssetListView.IsValid() && AssetListView->IsItemSelected(Item);
	case EREAssetViewType::Column:
		return AssetColumnView.IsValid() && AssetColumnView->IsItemSelected(Item);
	default:
		return Tiles.IsValid() && Tiles->IsItemSelected(Item);
	}
}

void SREAssetBrowser::ClearAssetSelection()
{
	if (Tiles.IsValid())
	{
		Tiles->ClearSelection();
	}
	if (AssetListView.IsValid())
	{
		AssetListView->ClearSelection();
	}
	if (AssetColumnView.IsValid())
	{
		AssetColumnView->ClearSelection();
	}
}

void SREAssetBrowser::SetAssetItemSelection(TSharedPtr<FREAssetEntry> Item, bool bSelected)
{
	if (Tiles.IsValid())
	{
		Tiles->SetItemSelection(Item, bSelected);
	}
	if (AssetListView.IsValid())
	{
		AssetListView->SetItemSelection(Item, bSelected);
	}
	if (AssetColumnView.IsValid())
	{
		AssetColumnView->SetItemSelection(Item, bSelected);
	}
}

void SREAssetBrowser::RebuildAssetList()
{
	if (Tiles.IsValid())
	{
		Tiles->RebuildList();
	}
	if (AssetListView.IsValid())
	{
		AssetListView->RequestListRefresh();
	}
	if (AssetColumnView.IsValid())
	{
		AssetColumnView->RequestListRefresh();
	}
}

void SREAssetBrowser::SetViewType(EREAssetViewType NewType)
{
	if (ViewType == NewType)
	{
		return;
	}
	const TArray<TSharedPtr<FREAssetEntry>> Selected = GetSelectedAssets();
	ViewType = NewType;
	if (AssetViewSwitcher.IsValid())
	{
		AssetViewSwitcher->SetActiveWidgetIndex(int32(ViewType));
	}
	RebuildAssetList();
	ClearAssetSelection();
	for (const auto& Item : Selected)
	{
		SetAssetItemSelection(Item, true);
	}
	SaveViewSettings();
}

TSharedRef<SWidget> SREAssetBrowser::MakeColumnView()
{
	return SNew(SVerticalBox) +
	       SVerticalBox::Slot().AutoHeight()[SNew(SHeaderRow) + SHeaderRow::Column(TEXT("Name")).DefaultLabel(NSLOCTEXT("RE2UE", "ColumnName", "Name")).FillWidth(3.f) +
	                                         SHeaderRow::Column(TEXT("Type")).DefaultLabel(NSLOCTEXT("RE2UE", "ColumnType", "Type")).FillWidth(1.f) +
	                                         SHeaderRow::Column(TEXT("Path")).DefaultLabel(NSLOCTEXT("RE2UE", "ColumnPath", "Path")).FillWidth(3.f)] +
	       SVerticalBox::Slot().FillHeight(1)[SAssignNew(AssetColumnView, SListView<TSharedPtr<FREAssetEntry>>)
	               .ListItemsSource(&Visible)
	               .SelectionMode(ESelectionMode::Multi)
	               .OnGenerateRow(this, &SREAssetBrowser::MakeColumnRow)
	               .OnMouseButtonDoubleClick_Lambda([this](auto Item)
	{
		if (Item->Type == TEXT("folder"))
		{
			Navigate(Item->Path);
		}
	}).OnContextMenuOpening(this, &SREAssetBrowser::SelectionMenu)];
}

TSharedRef<ITableRow> SREAssetBrowser::MakeListRow(TSharedPtr<FREAssetEntry> Item, const TSharedRef<STableViewBase>& Owner)
{
	const bool bFolder = Item->Type == TEXT("folder");
	auto Thumbnail = UsesTypeIcon(Item->Type) ? MakeShared<FREThumbnail>() : Thumbnails->Request(Library->PackagePath, Library->ThumbnailMember(*Item));
	const FSlateBrush* Icon = FAppStyle::GetBrush(bFolder                                                            ? TEXT("ContentBrowser.ListViewFolderIcon")
	                                              : (Item->Type == TEXT("mesh") || Item->Type == TEXT("stmesh"))                                       ? TEXT("ClassIcon.StaticMesh")
	                                              : Item->Type == TEXT("scn")                                        ? TEXT("ClassIcon.World")
	                                              : IsStandaloneSkeleton(Item->Type)                                     ? TEXT("ClassIcon.Skeleton")
	                                              : Item->Type == TEXT("mov")                                         ? TEXT("ClassIcon.MediaPlayer")
	                                              : (Item->Type == TEXT("chain") || Item->Type == TEXT("chain2"))    ? TEXT("ClassIcon.PhysicsAsset")
	                                              : (Item->Type == TEXT("motfsm2") || Item->Type == TEXT("fsmv2"))                                    ? TEXT("ClassIcon.AnimBlueprint")
	                                              : (Item->Type == TEXT("motlist") || Item->Type == TEXT("motbank")) ? TEXT("ClassIcon.AnimSequence")
	                                                                                                                 : TEXT("ContentBrowser.ColumnViewAssetIcon"));
	auto Row = SNew(STableRow<TSharedPtr<FREAssetEntry>>, Owner).Padding(FMargin(2.f)).OnDragDetected(this, &SREAssetBrowser::BeginDrag);
	Row->SetContent(
	    SNew(SHorizontalBox) +
	    SHorizontalBox::Slot()
	        .AutoWidth()
	        .VAlign(VAlign_Center)
	        .Padding(4.f, 0.f)[SNew(SBox).WidthOverride(20.f).HeightOverride(20.f)[SNew(SImage).Image_Lambda([Thumbnail, Icon] { return Thumbnail->Brush ? Thumbnail->Brush.Get() : Icon; })]] +
	    SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Item->GetDisplayName())).OverflowPolicy(ETextOverflowPolicy::Ellipsis)] +
	    SHorizontalBox::Slot()
	        .AutoWidth()
	        .VAlign(VAlign_Center)
	        .Padding(8.f, 0.f)[SNew(STextBlock).Text(FText::FromString(Item->Type.ToUpper())).ColorAndOpacity(FSlateColor::UseSubduedForeground())]);
	if (bFolder)
	{
		Row->SetToolTipText(FText::FromString(Item->Path));
	}
	else
	{
		Row->SetToolTip(SNew(SREAssetToolTip).Browser(SharedThis(this)).Key(Item->Key));
	}
	return Row;
}

TSharedRef<ITableRow> SREAssetBrowser::MakeColumnRow(TSharedPtr<FREAssetEntry> Item, const TSharedRef<STableViewBase>& Owner)
{
	auto Row = SNew(STableRow<TSharedPtr<FREAssetEntry>>, Owner).Padding(FMargin(2.f)).OnDragDetected(this, &SREAssetBrowser::BeginDrag);
	Row->SetContent(
	    SNew(SHorizontalBox) +
	    SHorizontalBox::Slot().FillWidth(3.f).VAlign(VAlign_Center).Padding(4.f, 0.f)[SNew(STextBlock).Text(FText::FromString(Item->GetDisplayName())).OverflowPolicy(ETextOverflowPolicy::Ellipsis)] +
	    SHorizontalBox::Slot()
	        .FillWidth(1.f)
	        .VAlign(VAlign_Center)
	        .Padding(4.f, 0.f)[SNew(STextBlock).Text(FText::FromString(Item->Type.ToUpper())).ColorAndOpacity(FSlateColor::UseSubduedForeground())] +
	    SHorizontalBox::Slot()
	        .FillWidth(3.f)
	        .VAlign(VAlign_Center)
	        .Padding(4.f, 0.f)[SNew(STextBlock).Text(FText::FromString(Item->Path)).ColorAndOpacity(FSlateColor::UseSubduedForeground()).OverflowPolicy(ETextOverflowPolicy::Ellipsis)]);
	if (Item->Type == TEXT("folder"))
	{
		Row->SetToolTipText(FText::FromString(Item->Path));
	}
	else
	{
		Row->SetToolTip(SNew(SREAssetToolTip).Browser(SharedThis(this)).Key(Item->Key));
	}
	return Row;
}

// clang-format off
TSharedRef<ITableRow> SREAssetBrowser::MakeTile(TSharedPtr<FREAssetEntry> Item, const TSharedRef<STableViewBase>& Owner)
{
	const bool bFolder = Item->Type == TEXT("folder");
	auto Thumbnail = UsesTypeIcon(Item->Type) ? MakeShared<FREThumbnail>() : Thumbnails->Request(Library->PackagePath, Library->ThumbnailMember(*Item));
	const FSlateBrush* Icon = FAppStyle::GetBrush(bFolder ? TEXT("ContentBrowser.ListViewFolderIcon") :
	    (Item->Type == TEXT("mesh") || Item->Type == TEXT("stmesh")) ? TEXT("ClassThumbnail.StaticMesh") :
	    Item->Type == TEXT("scn") ? TEXT("ClassThumbnail.World") :
	    IsStandaloneSkeleton(Item->Type) ? TEXT("ClassThumbnail.Skeleton") :
	    Item->Type == TEXT("mov") ? TEXT("ClassThumbnail.MediaPlayer") :
	    (Item->Type == TEXT("chain") || Item->Type == TEXT("chain2")) ? TEXT("ClassThumbnail.PhysicsAsset") :
	    (Item->Type == TEXT("motfsm2") || Item->Type == TEXT("fsmv2")) ? TEXT("ClassThumbnail.AnimBlueprint") :
	    (Item->Type == TEXT("motlist") || Item->Type == TEXT("motbank")) ? TEXT("ClassThumbnail.AnimSequence") : TEXT("ContentBrowser.ColumnViewAssetIcon"));
	auto Row = SNew(STableRow<TSharedPtr<FREAssetEntry>>, Owner)
		.Style(FSlateStyleRegistry::FindSlateStyle(TEXT("ContentBrowser")),TEXT("ContentBrowser.AssetListView.TileTableRow"))
		.Padding(FMargin(1, 1, 0, 1))
		.OnDragDetected(this, &SREAssetBrowser::BeginDrag);
	TWeakPtr<STableRow<TSharedPtr<FREAssetEntry>>> WeakRow = Row;
	auto Background = [this,Item,WeakRow,bFolder]()-> const FSlateBrush*
	{
		const bool bSelected = IsAssetItemSelected(Item);
		const auto R = WeakRow.Pin();
		const bool bHovered = R && R->IsHovered();
		if (bFolder)return FAppStyle::GetBrush(bSelected ? (bHovered ? TEXT("ContentBrowser.AssetTileItem.FolderAreaSelectedHoverBackground") : TEXT("ContentBrowser.AssetTileItem.FolderAreaSelectedBackground")) : (bHovered ? TEXT("ContentBrowser.AssetTileItem.FolderAreaHoveredBackground") : TEXT("NoBrush")));
		if (ThumbnailPreset == 0)return FAppStyle::GetNoBrush();
		return FAppStyle::GetBrush(bSelected ? (bHovered ? TEXT("ContentBrowser.AssetTileItem.AssetContentSelectedHoverBackground") : TEXT("ContentBrowser.AssetTileItem.AssetContentSelectedBackground")) : (bHovered ? TEXT("ContentBrowser.AssetTileItem.AssetContentHoverBackground") : TEXT("ContentBrowser.AssetTileItem.AssetContent")));
	};
	TSharedRef<SWidget> Picture = SNew(SImage)
		.ColorAndOpacity(bFolder ? FStyleColors::AccentFolder : FSlateColor(FLinearColor::White))
		.Image_Lambda([Thumbnail,Icon] { return Thumbnail->Brush ? Thumbnail->Brush.Get() : Icon; });
	if (bFolder)
		Picture = SNew(SBox).Padding(5)
		[
			SNew(SBorder).Padding(FMargin(0, 0, 2, 2)).BorderImage(FAppStyle::GetBrush(TEXT("ContentBrowser.FolderItem.DropShadow")))
			[
				Picture
			]
		];
	auto ImageArea = SNew(SOverlay)
		+ SOverlay::Slot()
		[
			SNew(SBox).Padding(2).HeightOverride_Lambda([this] { return ThumbnailSize; })
			[
				Picture
			]
		];
	if (bFolder)
	{
		ImageArea->AddSlot().Padding(9, 0, 0, 0).HAlign(HAlign_Left).VAlign(VAlign_Center)
		[SNew(SBorder)
		.Padding(4, 2)
		.BorderImage(FAppStyle::GetBrush(TEXT("ContentBrowser.AssetTileItem.TinyFolderTextBorder")))
		.Visibility_Lambda([this] { return ThumbnailPreset == 0 ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
		[
			SNew(SBox).MaxDesiredWidth_Lambda([this] { return ThumbnailSize - 24; })
			[
				SNew(STextBlock).Font(FAppStyle::GetFontStyle(TEXT("SmallFont"))).Text(FText::FromString(Item->GetDisplayName())).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
			]
		]];
	}
	else
	{
		ImageArea->AddSlot().VAlign(VAlign_Bottom).Padding(2, 0, 2, 0)
		[SNew(SBox).HeightOverride(2).Visibility(EVisibility::HitTestInvisible)
		[
			SNew(SColorBlock).Color_Lambda([] { return FStyleColors::Foreground.GetSpecifiedColor(); })
		]];
		ImageArea->AddSlot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(4)
		[SNew(SBorder).Padding(2).Visibility(EVisibility::HitTestInvisible).BorderImage(FAppStyle::GetBrush(TEXT("AssetThumbnail.AssetThumbnailStatusBar")))
		[
			StatusIcon(EntryPresentation(Item->Key))
		]];
		ImageArea->AddSlot()[SNew(SImage).Visibility(EVisibility::HitTestInvisible).Image_Lambda([this,Item,WeakRow]
		{
			const bool bSelected = IsAssetItemSelected(Item);
			const auto R = WeakRow.Pin();
			const bool bHovered = R && R->IsHovered();
			return FAppStyle::GetBrush(bSelected ? (bHovered ? TEXT("ContentBrowser.AssetTileItem.AssetBorderSelectedHoverBackground") : TEXT("ContentBrowser.AssetTileItem.AssetBorderSelectedBackground")) : (bHovered ? TEXT("ContentBrowser.AssetTileItem.AssetBorderHoverBackground") : TEXT("AssetThumbnail.AssetBorder")));
		})];
	}
	Row->SetContent(SNew(SBorder).Padding(FMargin(3, 3, 4, 4)).BorderImage_Lambda([this,Item,WeakRow,bFolder]
	{
		const auto R = WeakRow.Pin();
		return FAppStyle::GetBrush(!bFolder || IsAssetItemSelected(Item) || (R && R->IsHovered()) ? TEXT("ContentBrowser.AssetTileItem.DropShadow") : TEXT("NoBrush"));
	})
	[
		SNew(SBorder).Padding(0).BorderImage_Lambda(Background)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				ImageArea
			]
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SBox).Padding(FMargin(4, 6, 4, 4)).Visibility_Lambda([this] { return ThumbnailPreset == 0 ? EVisibility::Collapsed : EVisibility::Visible; })
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(42)
						[
							SNew(STextBlock)
							.Text(FText::FromString(Item->GetDisplayName()))
							.Font(FAppStyle::GetFontStyle(TEXT("ContentBrowser.AssetTileViewNameFont")))
							.AutoWrapText(true)
							.LineBreakPolicy(FBreakIterator::CreateCamelCaseBreakIterator())
							.OverflowPolicy(ETextOverflowPolicy::MultilineEllipsis)
							.Justification(bFolder ? ETextJustify::Center : ETextJustify::Left)
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SBox).HeightOverride(14).Visibility(bFolder ? EVisibility::Collapsed : EVisibility::Visible)
						[
							SNew(STextBlock).Text(FText::FromString(Item->Type.ToUpper())).Font(FAppStyle::GetFontStyle(TEXT("ContentBrowser.AssetTileViewClassNameFont"))).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
						]
					]
				]
			]
		]
	]);
	if (bFolder)Row->SetToolTipText(FText::FromString(Item->Path));
	else Row->SetToolTip(SNew(SREAssetToolTip).Browser(SharedThis(this)).Key(Item->Key));
	return Row;
}
// clang-format on

// clang-format off
TSharedRef<SWidget> SREAssetBrowser::AddMenu()
{
	FMenuBuilder Menu(true, nullptr);
	Menu.BeginSection(TEXT("Get"), NSLOCTEXT("RE2UE", "GetSection", "Get"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "DownloadREAssetLibraries", "Download RE Asset Libraries"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this]
	{
		if (auto Existing = InstallerWindow.Pin())
		{
			Existing->BringToFront();
			return;
		}
		auto Installer = SNew(SRELibraryInstaller)
			.OnBrowse(FOnREBrowseLibrary::CreateSPLambda(this, [this](const FString& Path) { LoadAssetLibrary(Path, false); }))
			.OnInstalled(FOnREBrowseLibrary::CreateSP(this, &SREAssetBrowser::LibraryInstalled));
		auto Window = SNew(SWindow).Title(NSLOCTEXT("RE2UE", "AddREAssetLibraries", "Add RE Asset Libraries")).ClientSize(FVector2D(900, 500)).SupportsMinimize(false).SupportsMaximize(false)
			[
				Installer
			];
		InstallerWindow = Window;
		Window->SetOnWindowClosed(FOnWindowClosed::CreateSPLambda(this, [this](const TSharedRef<SWindow>&) { InstallerWindow.Reset(); }));
		Windows.Add(Window);
		FSlateApplication::Get().AddWindow(Window);
	})));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "InstallLocalLibraryPackage", "Install Library Package…"), NSLOCTEXT("RE2UE", "UseAddToInstallAnExistingReassetlibPackage", "Install a .reassetlib file."), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::InstallLocal)));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "CreateNewAssetLibrary", "Create Asset Library"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::CreateLibrary)));
	Menu.EndSection();
	Menu.BeginSection(TEXT("MaintainLibrary"), NSLOCTEXT("RE2UE", "MaintainLibrary", "Library"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "EditLibraryCatalog", "Edit Library Catalog"), FText(), FSlateIcon(), FUIAction(
		FExecuteAction::CreateSP(this, &SREAssetBrowser::EditLibrary),
		FCanExecuteAction::CreateSPLambda(this, [this] { return Library.IsValid() && !Loading.IsValid(); })));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ManageLibraryThumbnails", "Manage Thumbnails"), FText(), FSlateIcon(), FUIAction(
		FExecuteAction::CreateSP(this, &SREAssetBrowser::ManageThumbnails),
		FCanExecuteAction::CreateSPLambda(this, [this] { return Library.IsValid() && !Loading.IsValid(); })));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ReloadLibraryCatalog", "Reload Catalog and Thumbnails"), FText(), FSlateIcon(), FUIAction(
		FExecuteAction::CreateSPLambda(this, [this] { LoadAssetLibrary(Library->PackagePath, false); }),
		FCanExecuteAction::CreateSPLambda(this, [this] { return Library.IsValid() && !Loading.IsValid(); })));
	Menu.EndSection();
	Menu.BeginSection(TEXT("Unpack"), NSLOCTEXT("RE2UE", "Unpack", "Unpack"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "SetGameExtractPaths", "Set Game Extract Paths"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::BindSource), FCanExecuteAction::CreateSPLambda(this, [this] { return Library.IsValid(); })));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ExtractGameFiles", "Extract Game Files"), FText(), FSlateIcon(), FUIAction(
		FExecuteAction::CreateSP(this, &SREAssetBrowser::ExtractGameFiles),
		FCanExecuteAction::CreateSPLambda(this, [this] { return Library.IsValid() && !bTaskWasRunning && !Loading.IsValid(); })));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "OpenExtractFolder", "Open Extract Folder"), FText(), FSlateIcon(), FUIAction(
		FExecuteAction::CreateSPLambda(this, [this] { FPlatformProcess::ExploreFolder(*Operations()->GetBinding(BindingId).Root); }),
		FCanExecuteAction::CreateSPLambda(this, [this] { return Library.IsValid() && IFileManager::Get().DirectoryExists(*Operations()->GetBinding(BindingId).Root); })));
	Menu.EndSection();
	return Menu.MakeWidget();
}
// clang-format on

void SREAssetBrowser::CreateLibrary()
{
	if (const TSharedPtr<SWindow> Existing = CreatorWindow.Pin())
	{
		Existing->BringToFront();
		return;
	}
	const TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(NSLOCTEXT("RE2UE", "CreateNewAssetLibrary", "Create Asset Library"))
		.ClientSize(FVector2D(900, 820)).SupportsMinimize(false).SupportsMaximize(true);
	Window->SetContent(SNew(SRELibraryCreator)
		.DestinationDirectory(LibraryDirectory())
		.OnCreated(FOnRELibraryCreated::CreateSPLambda(this, [this](const FString& Path)
		{
			LibraryInstalled(Path);
			LoadAssetLibrary(Path, false);
		})));
	CreatorWindow = Window;
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}

void SREAssetBrowser::EditLibrary()
{
	if (const TSharedPtr<SWindow> Existing = LibraryEditorWindow.Pin())
	{
		Existing->BringToFront();
		return;
	}
	const FString Path = Library->PackagePath;
	const TSharedRef<SWindow> Window = SNew(SWindow).Title(FText::Format(NSLOCTEXT("RE2UE", "LibraryEditorTitle", "Edit Library Catalog — {0}"), FText::FromString(Library->Game))).ClientSize(FVector2D(1100, 700));
	Window->SetContent(SNew(SRELibraryEditor)
	        .Library(Library)
	        .OnSaved(FSimpleDelegate::CreateSPLambda(this,
	            [this, Path]
	{
		if (Library && Library->PackagePath == Path)
		{
			LoadAssetLibrary(Path, false);
		}
		else
		{
			BuildTree();
		}
	})));
	LibraryEditorWindow = Window;
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}

void SREAssetBrowser::ManageThumbnails()
{
	if (const TSharedPtr<SWindow> Existing = ThumbnailWindow.Pin())
	{
		Existing->BringToFront();
		return;
	}
	const FRESourceBinding Binding = Operations()->GetBinding(BindingId);
	const FString Path = Library->PackagePath;
	const TSharedRef<SWindow> Window = SNew(SWindow).Title(NSLOCTEXT("RE2UE", "ManageLibraryThumbnails", "Manage Thumbnails")).ClientSize(FVector2D(900, 820));
	Window->SetContent(SNew(SRELibraryCreator)
	        .MaintenanceLibrary(Library)
	        .MeshSourceRoot(Binding.Root)
	        .NativePlatform(Binding.Platform)
	        .ThumbnailDirectory(Path + TEXT(".workspace/Thumbnails"))
	        .OnThumbnailsUpdated(FSimpleDelegate::CreateSPLambda(this,
	            [this, Path]
	{
		if (Library && Library->PackagePath == Path)
		{
			LoadAssetLibrary(Path, false);
		}
		else
		{
			BuildTree();
		}
	})));
	ThumbnailWindow = Window;
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}

void SREAssetBrowser::ExtractGameFiles()
{
	if (const TSharedPtr<SWindow> Existing = ExtractWindow.Pin())
	{
		Existing->BringToFront();
		return;
	}
	const FRESourceBinding Binding = Operations()->GetBinding(BindingId);
	if (Binding.GameExecutable.IsEmpty() || Binding.Root.IsEmpty())
	{
		Status = NSLOCTEXT("RE2UE", "ExtractionNeedsPaths", "Set the game EXE and extract folder before extracting files.").ToString();
		BindSource();
		return;
	}
	const TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(NSLOCTEXT("RE2UE", "ExtractGameFiles", "Extract Game Files"))
		.ClientSize(FVector2D(780, 600)).SupportsMinimize(false).SupportsMaximize(true);
	const TSharedRef<SREGameExtractor> ExtractWidget = SNew(SREGameExtractor)
		.Library(Library).Binding(Binding).SelectedKeys(GetSelectedAssetKeys())
		.OnExtracted(FOnREGameExtracted::CreateSPLambda(this, [this, LibraryId = Library->Id]
		{
			Operations()->InvalidateLibrary(LibraryId);
			Refresh();
		}));
	Window->SetContent(ExtractWidget);
	Extractor = ExtractWidget;
	ExtractWindow = Window;
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}

void SREAssetBrowser::InstallLocal()
{
	TArray<FString> Files;
	if (FDesktopPlatformModule::Get()->OpenFileDialog(nullptr,
	        NSLOCTEXT("RE2UE", "InstallAnExistingREAssetLibrary", "Install an existing RE asset library").ToString(),
	        TEXT(""),
	        TEXT(""),
	        TEXT("RE Asset Library|*.reassetlib"),
	        0,
	        Files))
	{
		LoadAssetLibrary(Files[0], true);
	}
}

// clang-format off
TArray<SREAssetBrowser::FInstalledLibrary> SREAssetBrowser::GetInstalledLibraries() const
{
	TMap<FString, FString> ConfiguredGames;
	for (const FRELibraryCard& Card : FRELibraryDownload::ConfiguredCards())
	{
		if (!Card.Id.IsEmpty() && !Card.Game.IsEmpty())
		{
			ConfiguredGames.Add(Card.Id, Card.Game);
		}
	}
	TArray<FInstalledLibrary> Result;
	TArray<FString> Installed;
	IFileManager::Get().FindFiles(Installed, *(LibraryDirectory() / TEXT("*.reassetlib")), true, false);
	for (const FString& Name : Installed)
	{
		const FString Id = FPaths::GetBaseFilename(Name);
		const FString* Game = ConfiguredGames.Find(Id);
		Result.Add({Id, Game ? *Game : Id});
	}
	return Result;
}

void SREAssetBrowser::BindSource()
{
	if (auto Existing = BindingWindow.Pin())
	{
		Existing->BringToFront();
		return;
	}
	if (!Library)
	{
		Status = NSLOCTEXT("RE2UE", "SelectALibraryFirst", "Select a library first").ToString();
		return;
	}
	auto Binding = MakeShared<FRESourceBinding>(Operations()->GetBinding(BindingId));
	Binding->LibraryId = Library->Id;
	Binding->Game = Library->Game;
	if (Binding->Platform.IsEmpty())Binding->Platform = TEXT("stm");
	if (Binding->ImportRoot.IsEmpty())Binding->ImportRoot = TEXT("/Game/") + Library->Game;

	auto Window = SNew(SWindow)
		.Title(NSLOCTEXT("RE2UE", "SetGameExtractPaths", "Set Game Extract Paths"))
		.SizingRule(ESizingRule::Autosized)
		.SupportsMaximize(false)
		.SupportsMinimize(false);
	BindingWindow = Window;
	Window->SetOnWindowClosed(FOnWindowClosed::CreateSPLambda(this, [this](const TSharedRef<SWindow>&) { BindingWindow.Reset(); }));
	auto Fields = SNew(SVerticalBox);
	auto Field = [&](const FText& Label, TSharedRef<SWidget> Value)
	{
		Fields->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(0, 0, 16, 0)
		[
			SNew(STextBlock).Text(Label).WrapTextAt(180).Justification(ETextJustify::Right)
		]
		+ SHorizontalBox::Slot().FillWidth(2)
		[
			Value
		]];
	};
	auto PlatformChoice = [Binding]() -> TSharedRef<SWidget>
	{
		return SNew(SComboButton).ButtonContent()
			[
				SNew(STextBlock).Text_Lambda([Binding] { return Binding->Platform == TEXT("stm") ? NSLOCTEXT("RE2UE", "SteamStm", "Steam (stm)") : FText::FromString(Binding->Platform); })
			]
			.OnGetMenuContent_Lambda([Binding]
			{
				FMenuBuilder Menu(true, nullptr);
				Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "SteamStm", "Steam (stm)"), FText(), FSlateIcon(), FUIAction(
					FExecuteAction::CreateLambda([Binding] { Binding->Platform = TEXT("stm"); }),
					FCanExecuteAction(),
					FIsActionChecked::CreateLambda([Binding] { return Binding->Platform == TEXT("stm"); })), NAME_None, EUserInterfaceActionType::RadioButton);
				return Menu.MakeWidget();
			});
	};
	Field(NSLOCTEXT("RE2UE", "Game", "Game"), SNew(STextBlock).Text(FText::FromString(Binding->Game + TEXT(" (") + Binding->LibraryId + TEXT(")"))));
	Field(NSLOCTEXT("RE2UE", "Platform", "Platform"), PlatformChoice());
	Field(NSLOCTEXT("RE2UE", "GameExecutable", "Game EXE (optional for extracted files)"), SNew(SHorizontalBox)
	+ SHorizontalBox::Slot().FillWidth(1)
	[
		SNew(SEditableTextBox).MinDesiredWidth(260)
		.Text_Lambda([Binding] { return FText::FromString(Binding->GameExecutable); })
		.OnTextChanged_Lambda([Binding](const FText& Value) { Binding->GameExecutable = Value.ToString(); })
	]
	+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
	[
		SNew(SButton).Text(FText::FromString(TEXT("…")))
		.OnClicked_Lambda([Binding, WeakWindow = TWeakPtr<SWindow>(Window)]
		{
			TArray<FString> Files;
			if (FDesktopPlatformModule::Get()->OpenFileDialog(WeakWindow.Pin()->GetNativeWindow()->GetOSWindowHandle(),
				NSLOCTEXT("RE2UE", "SelectGameExecutable", "Select the game executable").ToString(),
				FPaths::GetPath(Binding->GameExecutable), TEXT(""), TEXT("Game EXE|*.exe"), 0, Files))
			{
				Binding->GameExecutable = FPaths::ConvertRelativePathToFull(Files[0]);
				if (Binding->Root.IsEmpty())
				{
					Binding->Root = FPaths::GetPath(Binding->GameExecutable) / (Binding->Game + TEXT("_EXTRACT")) / TEXT("re_chunk_000");
				}
			}
			return FReply::Handled();
		})
	]);
	Field(NSLOCTEXT("RE2UE", "ExtractedRootFolder", "Extracted Root Folder"),SNew(SHorizontalBox)
	+ SHorizontalBox::Slot().FillWidth(1)
	[
		SNew(SEditableTextBox)
		.MinDesiredWidth(260)
		.Text_Lambda([Binding] { return FText::FromString(Binding->Root); })
		.OnTextChanged_Lambda([Binding](const FText& Value) { Binding->Root = Value.ToString(); })
	]
	+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0, 0, 0)
	[
		SNew(SButton)
		.ButtonStyle(FAppStyle::Get(),TEXT("SimpleButton"))
		.ToolTipText(NSLOCTEXT("RE2UE", "SelectTheExtractedRootFolderContainingNatives", "Select the Extracted Root Folder Containing Natives"))
		.OnClicked_Lambda([Binding,Weak=TWeakPtr<SWindow>(Window)]
		{
			FString Selected;
			const auto Parent = Weak.Pin()->GetNativeWindow();
			if (FDesktopPlatformModule::Get()->OpenDirectoryDialog(Parent->GetOSWindowHandle(),NSLOCTEXT("RE2UE", "SelectTheExtractedRootFolderContainingNatives", "Select the Extracted Root Folder Containing Natives").ToString(), Binding->Root, Selected))Binding->Root = Selected;
			return FReply::Handled();
		})
		[
			SNew(SImage).Image(FAppStyle::GetBrush(TEXT("Icons.FolderOpen")))
		]
	]);
	auto Error = MakeShared<FString>();
	Window->SetContent(SNew(SBorder).Padding(0).BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Panel")))
	[
		SNew(SBox).MinDesiredWidth(480)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(16, 16, 16, 0)
			[
				Fields
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(16, 0)
			[
				SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FStyleColors::Warning).Text_Lambda([Error] { return FText::FromString(*Error); })
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(8, 16, 8, 16)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(5, 0)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(),TEXT("PrimaryButton"))
					.TextStyle(FAppStyle::Get(),TEXT("DialogButtonText"))
					.Text(NSLOCTEXT("RE2UE", "Save", "Save"))
					.OnClicked_Lambda([Weak=TWeakPtr<SREAssetBrowser>(SharedThis(this)),Binding,Error,WeakWindow=TWeakPtr<SWindow>(Window)]
					{
						// Preserve a target changed through Settings while this source draft was open.
						const auto Current = Operations()->GetBinding(Binding->Id);
						if (!Current.ImportRoot.IsEmpty())Binding->ImportRoot = Current.ImportRoot;
						if (Operations()->SetBinding(*Binding, *Error))
						{
							if (auto Browser = Weak.Pin())
							{
								Browser->Refresh();
								Browser->Status = NSLOCTEXT("RE2UE", "SourceBindingSaved", "Source binding saved").ToString();
							}
							WeakWindow.Pin()->RequestDestroyWindow();
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(5, 0)
				[
					SNew(SButton)
					.TextStyle(FAppStyle::Get(),TEXT("DialogButtonText"))
					.Text(NSLOCTEXT("RE2UE", "Cancel", "Cancel"))
					.OnClicked_Lambda([Weak=TWeakPtr<SWindow>(Window)]
					{
						Weak.Pin()->RequestDestroyWindow();
						return FReply::Handled();
					})
				]
			]
		]
	]);
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}
// clang-format on

FReply SREAssetBrowser::BeginDrag(const FGeometry&, const FPointerEvent& Event)
{
	auto Request = SelectionRequest();
	if (!Event.IsMouseButtonDown(EKeys::LeftMouseButton) || Request.AssetKeys.IsEmpty())
	{
		return FReply::Unhandled();
	}
	auto Op = FREAssetDragDropOp::New(Request.AssetKeys.Num(),
	    Request.ImportRoot,
	    [Weak = TWeakPtr<SREAssetBrowser>(SharedThis(this)), Request](bool bFlat, const FString& Target) mutable
	{
		Request.Mode = bFlat ? EREImportMode::Flat : EREImportMode::OriginalPath;
		Request.FlatTarget = Target;
		if (auto Browser = Weak.Pin())
		{
			Browser->Submit(Request, false);
		}
	});
	Op->bOverride = Request.bReplaceExisting;
	return FReply::Handled().BeginDragDrop(Op);
}

FREOperationRequest SREAssetBrowser::SelectionRequest() const
{
	FREOperationRequest Request;
	if (!Library)
	{
		return Request;
	}
	Request.LibraryId = Library->Id;
	Request.BindingId = BindingId;
	Request.ImportRoot = Operations()->GetBinding(BindingId).ImportRoot;
	Request.bReplaceExisting = bOverride;
	for (const auto& Item : GetSelectedAssets())
	{
		if (!Item->Key.IsEmpty())
		{
			Request.AssetKeys.Add(Item->Key);
		}
	}
	return Request;
}

// clang-format off
void SREAssetBrowser::RunSelection(bool bValidate, bool bFlat, const FString& Target, bool bRecheck, bool bPlace)
{
	auto Request = SelectionRequest();
	if (Request.AssetKeys.IsEmpty())
	{
		Status = NSLOCTEXT("RE2UE", "SelectAssetEntriesFirst", "Select asset entries first").ToString();
		return;
	}
	Request.bRecheck = bRecheck;
	Request.bPlace = bPlace;
	Request.Mode = bFlat ? EREImportMode::Flat : EREImportMode::OriginalPath;
	Request.FlatTarget = Target;
	if (bFlat && Target.IsEmpty())
	{
		auto Window = SNew(SWindow).Title(NSLOCTEXT("RE2UE", "SelectFlatImportFolder", "Select Flat Import folder")).ClientSize(FVector2D(500, 500));
		auto Selected = MakeShared<FString>(Request.ImportRoot);
		FPathPickerConfig Config;
		Config.DefaultPath = Request.ImportRoot;
		Config.bAllowReadOnlyFolders = false;
		Config.bAddDefaultPath = true;
		Config.OnPathSelected = FOnPathSelected::CreateLambda([Selected](const FString& Path) { *Selected = Path; });
		auto Picker = FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser")).Get().CreatePathPicker(Config);
		Window->SetContent(SNew(SVerticalBox)
		+ SVerticalBox::Slot().FillHeight(1)
		[
			Picker
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8)
		[
			SNew(STextBlock).Text(bOverride ? NSLOCTEXT("RE2UE", "OverrideEnabledUpdateMatchingMainAssetsAndDependencies2", "Override enabled: update matching main assets and dependencies") : NSLOCTEXT("RE2UE", "OverrideDisabledKeepMatchingAssets", "Override disabled: keep matching assets"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8)
		[
			SNew(SButton).Text_Lambda([Selected] { return FText::Format(NSLOCTEXT("RE2UE", "ImportTo", "Import to {0}"), FText::FromString(*Selected)); }).OnClicked_Lambda([Weak=TWeakPtr<SREAssetBrowser>(SharedThis(this)),Request,Selected,WeakWindow=TWeakPtr<SWindow>(Window)]() mutable
			{
				Request.FlatTarget = *Selected;
				if (auto Browser = Weak.Pin()) Browser->Submit(Request, false);
				WeakWindow.Pin()->RequestDestroyWindow();
				return FReply::Handled();
			})
		]);
		Windows.Add(Window);
		FSlateApplication::Get().AddWindow(Window);
		return;
	}
	Submit(Request, bValidate);
}
// clang-format on

void SREAssetBrowser::Submit(FREOperationRequest Request, bool bValidate)
{
	if (bTaskWasRunning || Loading.IsValid())
	{
		Status = NSLOCTEXT("RE2UE",
		    "ATaskIsAlreadyRunningWaitOrCancelBefore",
		    "A task is already running; wait or cancel before running again")
		             .ToString();
		return;
	}
	const bool bHasAnimations = Request.AssetKeys.ContainsByPredicate([this](const FString& Key)
	{
		const auto* Entry = Library->ByKey.Find(Key);
		return Entry && ((*Entry)->Type == TEXT("motlist") || (*Entry)->Type == TEXT("motbank"));
	});
	const bool bHasMotionFsm = Request.AssetKeys.ContainsByPredicate([this](const FString& Key)
	{
		const auto* Entry = Library->ByKey.Find(Key);
		return Entry && (*Entry)->Type == TEXT("motfsm2") && (*Entry)->Path.Equals(TEXT("appsystem/ch/ch000/motionfsm/ch000000.motfsm2"), ESearchCase::IgnoreCase);
	});
    const bool bHasPlayerBank = Request.AssetKeys.ContainsByPredicate([this](const FString& Key)
    {
        const auto* Entry = Library->ByKey.Find(Key);
        return Entry && (*Entry)->Type == TEXT("motbank") && RE2UE::IsPlayerLocomotionBank((*Entry)->Path);
    });
    const bool bHasProfile = bHasMotionFsm || bHasPlayerBank;
	if (!bValidate && ((bHasAnimations && Request.AnimationSkeleton.IsEmpty()) || (bHasMotionFsm && Request.LocomotionTargetMesh.IsEmpty())))
	{
		auto Selected = MakeShared<FString>(Request.AnimationSkeleton);
		auto SelectedMesh = MakeShared<FString>(Request.LocomotionTargetMesh);
		auto Window = SNew(SWindow)
		                  .Title(NSLOCTEXT("RE2UE", "AnimationImportOptions", "Animation Import Options"))
		                  .ClientSize(FVector2D(520, bHasProfile ? 290 : 180))
		                  .SupportsMaximize(false)
		                  .SupportsMinimize(false);
		Window->SetContent(
		    SNew(SVerticalBox) +
		    SVerticalBox::Slot().AutoHeight().Padding(12)[SNew(STextBlock)
		            .AutoWrapText(true)
		            .Text(
                    bHasPlayerBank
                        ? NSLOCTEXT("RE2UE", "PlayerBankLocomotionHelp", "Choose a Skeleton for motion clips, or select a Skeletal Mesh below to create a playable player demonstration. The generated movement graph is an editable UE approximation.")
                        : bHasMotionFsm
		                    ? NSLOCTEXT("RE2UE", "LocomotionSkeletonHelp", "Select the character's Skeletal Mesh. Its Skeleton is used to create the ch00 Animation Blueprint and playable character.")
		                    : NSLOCTEXT("RE2UE",
		                          "AnimationSkeletonHelp",
		                          "Select the character's Skeleton to import playable motions. Sources containing only motion trees, empty actions or unbound curves can leave this blank and import reference data. The selected Skeleton is not modified."))] +
		    SVerticalBox::Slot().AutoHeight().Padding(12, 0)[SNew(SObjectPropertyEntryBox)
		            .AllowedClass(USkeleton::StaticClass())
		            .Visibility(bHasAnimations ? EVisibility::Visible : EVisibility::Collapsed)
		            .ObjectPath_Lambda([Selected] { return *Selected; })
		            .OnObjectChanged_Lambda([Selected](const FAssetData& Asset) { *Selected = Asset.GetSoftObjectPath().ToString(); })] +
		    SVerticalBox::Slot().AutoHeight().Padding(12,
		        12,
		        12,
		        0)[SNew(STextBlock).Visibility(bHasProfile ? EVisibility::Visible : EVisibility::Collapsed).Text(NSLOCTEXT("RE2UE", "LocomotionTargetMesh", "Locomotion Skeletal Mesh"))] +
		    SVerticalBox::Slot().AutoHeight().Padding(12, 0)[SNew(SObjectPropertyEntryBox)
		            .AllowedClass(USkeletalMesh::StaticClass())
		            .Visibility(bHasProfile ? EVisibility::Visible : EVisibility::Collapsed)
		            .ObjectPath_Lambda([SelectedMesh] { return *SelectedMesh; })
		            .OnObjectChanged_Lambda(
		                [SelectedMesh, Selected, bHasAnimations](const FAssetData& Asset)
		{
			*SelectedMesh = Asset.GetSoftObjectPath().ToString();
			if (auto* Mesh = Cast<USkeletalMesh>(Asset.GetAsset()))
            {
                *Selected = Mesh->GetSkeleton() ? Mesh->GetSkeleton()->GetPathName() : FString();
            }
            else if (!bHasAnimations) Selected->Reset();
		})] +
		    SVerticalBox::Slot()
		        .AutoHeight()
		        .HAlign(HAlign_Right)
		        .Padding(12)[SNew(SButton)
		                .Text(NSLOCTEXT("RE2UE", "Import", "Import"))
		                .IsEnabled_Lambda([SelectedMesh, bHasMotionFsm] { return !bHasMotionFsm || !SelectedMesh->IsEmpty(); })
		                .OnClicked_Lambda([Weak = TWeakPtr<SREAssetBrowser>(SharedThis(this)), Request, Selected, SelectedMesh, WeakWindow = TWeakPtr<SWindow>(Window)]() mutable
		{
			Request.AnimationSkeleton = *Selected;
			Request.LocomotionTargetMesh = *SelectedMesh;
			if (auto Browser = Weak.Pin())
			{
				Browser->Submit(Request, false);
			}
			if (auto Dialog = WeakWindow.Pin())
			{
				Dialog->RequestDestroyWindow();
			}
			return FReply::Handled();
		})]);
		Windows.Add(Window);
		FSlateApplication::Get().AddWindow(Window);
		return;
	}
	const bool bHasChains = Request.AssetKeys.ContainsByPredicate([this](const FString& Key)
	{
		const auto* Entry = Library->ByKey.Find(Key);
		return Entry && ((*Entry)->Type == TEXT("chain") || (*Entry)->Type == TEXT("chain2"));
	});
	if (!bValidate && bHasChains && Request.ChainTargetMesh.IsEmpty())
	{
		auto Selected = MakeShared<FString>();
		auto Window = SNew(SWindow).Title(NSLOCTEXT("RE2UE", "ChainImportOptions", "Chain Import Options")).ClientSize(FVector2D(520, 210)).SupportsMaximize(false).SupportsMinimize(false);
		Window->SetContent(
		    SNew(SVerticalBox) +
		    SVerticalBox::Slot().AutoHeight().Padding(12)[SNew(STextBlock)
		            .AutoWrapText(true)
		            .Text(NSLOCTEXT("RE2UE",
		                "ChainMeshHelp",
		                "Select the character's Skeletal Mesh. Import creates a Physics Asset and a Post Process Animation Blueprint using Unreal Engine physics. The selected mesh's existing settings are preserved."))] +
		    SVerticalBox::Slot().AutoHeight().Padding(12, 0)[SNew(SObjectPropertyEntryBox)
		            .AllowedClass(USkeletalMesh::StaticClass())
		            .ObjectPath_Lambda([Selected] { return *Selected; })
		            .OnObjectChanged_Lambda([Selected](const FAssetData& Asset) { *Selected = Asset.GetSoftObjectPath().ToString(); })] +
		    SVerticalBox::Slot()
		        .AutoHeight()
		        .HAlign(HAlign_Right)
		        .Padding(12)[SNew(SButton)
		                .Text(NSLOCTEXT("RE2UE", "Import", "Import"))
		                .IsEnabled_Lambda([Selected] { return !Selected->IsEmpty(); })
		                .OnClicked_Lambda([Weak = TWeakPtr<SREAssetBrowser>(SharedThis(this)), Request, Selected, WeakWindow = TWeakPtr<SWindow>(Window)]() mutable
		{
			Request.ChainTargetMesh = *Selected;
			if (auto Browser = Weak.Pin())
			{
				Browser->Submit(Request, false);
			}
			if (auto Dialog = WeakWindow.Pin())
			{
				Dialog->RequestDestroyWindow();
			}
			return FReply::Handled();
		})]);
		Windows.Add(Window);
		FSlateApplication::Get().AddWindow(Window);
		return;
	}
	LastRequest = Request;
	bLastValidate = bValidate;
	LastTask = bValidate ? Operations()->StartValidate(Request) : Operations()->StartImport(Request);
	bTaskWasRunning = true;
	Status = Operations()->GetTask(LastTask).Message;
	ShowTask(LastTask, Request, bValidate);
}

// clang-format off
void SREAssetBrowser::ShowTask(const FString& Id, const FREOperationRequest& Request, bool bValidate)
{
	const FText Action = bValidate ? NSLOCTEXT("RE2UE", "Validate", "Validate")
		: FText::Format(NSLOCTEXT("RE2UE", "TaskImportTarget", "{0} → {1} · {2}"),
			Request.Mode == EREImportMode::Flat ? NSLOCTEXT("RE2UE", "FlatImport", "Flat Import") : NSLOCTEXT("RE2UE", "Import", "Import"),
			FText::FromString(Request.Mode == EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot),
			Request.bReplaceExisting ? NSLOCTEXT("RE2UE", "TaskOverrideEnabled", "Override enabled") : NSLOCTEXT("RE2UE", "TaskOverrideDisabled", "Override disabled"));
	const FText Header = FText::Format(NSLOCTEXT("RE2UE", "TaskHeader", "{0} · {1}"), FText::FromString(Request.LibraryId), Action);
	auto Window = SNew(SWindow)
		.Title(NSLOCTEXT("RE2UE", "RE2UETaskResults", "RE2UE Task Results"))
		.ClientSize(FVector2D(720, 440)).SupportsMaximize(true).SupportsMinimize(true);
	TSharedRef<SRETaskResults> Results = SNew(SRETaskResults).Header(Header).Validate(bValidate)
		.OnGetTask_Lambda([Id]() -> const FRETaskResult& { return *Operations()->FindTask(Id); })
		.OnCancel_Lambda([Id] { Operations()->CancelTask(Id); });
	Window->SetContent(Results);
	Operations()->OnTaskStage.AddSPLambda(&Results.Get(), [Id, Widget = &Results.Get()](const FString& ChangedId)
	{
		if (Id == ChangedId)
		{
			Widget->PaintStage();
		}
	});
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}
// clang-format on

TSharedPtr<SWidget> SREAssetBrowser::SelectionMenu()
{
	FMenuBuilder Menu(true, nullptr);
	auto CanSelect =
	    FCanExecuteAction::CreateSPLambda(this, [this] { return !SelectionRequest().AssetKeys.IsEmpty(); });
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ValidateAgainBypassCache", "Validate again (bypass cache)"),
	    FText(),
	    FSlateIcon(),
	    FUIAction(
	        FExecuteAction::CreateSPLambda(this, [this] { RunSelection(true, false, FString(), true); }), CanSelect));
	Menu.AddMenuEntry(
	    NSLOCTEXT("RE2UE", "ImportAndPlaceAtTheCurrentLevelOrigin", "Import and place at the current level origin"),
	    FText(),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSPLambda(this, [this] { RunSelection(false, false, FString(), false, true); }),
	        FCanExecuteAction::CreateSPLambda(this,
	            [this]
	{
		const auto Items = GetSelectedAssets();
		return !Items.IsEmpty() &&
		       !Items.ContainsByPredicate([](const auto& Item) { return Item->Type != TEXT("mesh") && Item->Type != TEXT("stmesh"); });
	})));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ViewValidationDependencyResults", "View validation / dependency results"),
	    FText(),
	    FSlateIcon(),
	    FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::ShowEntryResults), CanSelect));
	if (!LastTask.IsEmpty())
	{
		Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ViewLatestTask", "View latest task"),
		    FText(),
		    FSlateIcon(),
		    FUIAction(
		        FExecuteAction::CreateSPLambda(this, [this] { ShowTask(LastTask, LastRequest, bLastValidate); })));
	}
	for (bool bLocate : {false, true})
	{
		Menu.AddSubMenu(bLocate ? NSLOCTEXT("RE2UE", "FindInContentBrowser", "Find in Content Browser")
		                        : NSLOCTEXT("RE2UE", "OpenUEAsset", "Open UE asset"),
		    FText(),
		    FNewMenuDelegate::CreateSPLambda(this,
		        [this, bLocate](FMenuBuilder& Sub)
		{
			for (const auto& Key : SelectionRequest().AssetKeys)
			{
				for (const auto& Mapping : Operations()->GetMappingDetails(Key))
				{
					const bool bExists =
					    Mapping.State == EREMappingState::Valid || Mapping.State == EREMappingState::Unrecorded;
					Sub.AddMenuEntry(
					    FText::FromString(
					        Mapping.Mode + TEXT(" · ") + Mapping.Target +
					        (bExists
					                ? TEXT("")
					                : NSLOCTEXT("RE2UE", "MissingOrWrongType", " · Missing or wrong type").ToString())),
					    FText(),
					    FSlateIcon(),
					    FUIAction(FExecuteAction::CreateSPLambda(this,
					                  [Mapping, bLocate]
					{
						if (bLocate)
						{
							const auto Asset =
							    FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"))
							        .Get()
							        .GetAssetByObjectPath(FSoftObjectPath(
							            Mapping.Target + TEXT(".") + FPackageName::GetShortName(Mapping.Target)));
							FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser"))
							    .Get()
							    .SyncBrowserToAssets(TArray<FAssetData>{Asset});
						}
						else if (UObject* Asset = RE2UE::ExistingAsset(Mapping.Target))
						{
							GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Asset);
						}
					}),
					        FCanExecuteAction::CreateLambda([bExists] { return bExists; })));
				}
			}
		}));
	}
	const TArray<FString> SelectedKeys = GetSelectedAssetKeys();
	if (!SelectedKeys.IsEmpty() && Library)
	{
		const FString LibraryId = Library->Id;
		Menu.BeginSection(TEXT("AssetCollections"), NSLOCTEXT("RE2UE", "Collections", "Collections"));
		Menu.AddSubMenu(NSLOCTEXT("RE2UE", "ManageCollections", "Manage Collections"),
		    NSLOCTEXT("RE2UE",
		        "ManageCollectionsTooltip",
		        "Manage the collections that the selected items belong to."),
		    FNewMenuDelegate::CreateSPLambda(this,
		        [this, SelectedKeys, LibraryId](FMenuBuilder& Sub)
		{
			for (const TSharedPtr<FRECollection>& Collection : Collections.GetForLibrary(LibraryId))
			{
				Sub.AddMenuEntry(FText::FromString(Collection->Name),
				    FText(),
				    FSlateIcon(),
				    FUIAction(FExecuteAction::CreateSPLambda(this,
				                  [this, Collection, SelectedKeys, LibraryId]
				{
					bool bAllSelected = true;
					for (const FString& Key : SelectedKeys)
					{
						bAllSelected = bAllSelected && Collection->AssetKeys.Contains(Key);
					}
					if (bAllSelected)
					{
						Collections.RemoveAssets(LibraryId, Collection->Name, SelectedKeys);
					}
					else
					{
						Collections.AddAssets(LibraryId, Collection->Name, SelectedKeys);
					}
					Collections.Save();
					BuildCollectionTree();
					Refresh();
				}),
				        FCanExecuteAction(),
				        FIsActionChecked::CreateLambda([Collection, SelectedKeys]
				        {
					        for (const FString& Key : SelectedKeys)
					        {
						        if (!Collection->AssetKeys.Contains(Key))
						        {
							        return false;
						        }
					        }
					        return true;
				        })),
				    NAME_None,
				    EUserInterfaceActionType::ToggleButton);
			}
			Sub.AddMenuSeparator();
			Sub.AddMenuEntry(NSLOCTEXT("RE2UE", "NewCollection", "New Collection…"),
			    NSLOCTEXT("RE2UE", "NewCollection_Tooltip", "Create a collection."),
			    FSlateIcon(),
			    FUIAction(FExecuteAction::CreateSPLambda(this,
			                  [this, SelectedKeys] { CreateCollection(SelectedKeys); })));
		}));
		if (!ActiveCollectionName.IsEmpty())
		{
			Menu.AddMenuEntry(
			    FText::Format(NSLOCTEXT("RE2UE", "RemoveFromCollectionFmt", "Remove From {0}"),
			        FText::FromString(ActiveCollectionName)),
			    NSLOCTEXT("RE2UE",
			        "RemoveFromCollectionTooltip",
			        "Removes the selected items from the current collection."),
			    FSlateIcon(),
			    FUIAction(FExecuteAction::CreateSPLambda(this,
			                  [this, LibraryId]
			{
				const FString CollectionName = ActiveCollectionName;
				Collections.RemoveAssets(LibraryId, CollectionName, GetSelectedAssetKeys());
				Collections.Save();
				Refresh();
			})));
		}
		Menu.EndSection();
	}
	return Menu.MakeWidget();
}

// clang-format off
void SREAssetBrowser::ShowEntryResults()
{
	FString Text;
	const FText MappingLabels[] = {NSLOCTEXT("RE2UE", "Valid", "Valid"),NSLOCTEXT("RE2UE", "TargetMissing", "Target missing"),NSLOCTEXT("RE2UE", "WrongType", "Wrong type"),NSLOCTEXT("RE2UE", "TypeNotRecorded", "Type not recorded")};
	for (const auto& Key : SelectionRequest().AssetKeys)
	{
		const auto Result = Operations()->GetEntryStatus(BindingId, Key);
		Text += Key + TEXT("\n");
		for (const auto& Issue : Result.Issues) Text += Issue.Message + NSLOCTEXT("RE2UE", "NNextStep", "\nNext step: ").ToString() + Issue.Action + TEXT("\n");
		if (Result.Dependencies.IsEmpty()) Text += NSLOCTEXT("RE2UE", "NoDependencyAnalysisIsStoredRunValidateExplicitlyN", "No dependency analysis is stored; run Validate explicitly.\n").ToString();
		for (const auto& Dependency : Result.Dependencies)
			Text += FString(Dependency.bRequired ? NSLOCTEXT("RE2UE", "Required", "Required · ").ToString() : NSLOCTEXT("RE2UE", "Optional", "Optional · ").ToString()) + (Dependency.bChecked ? (Dependency.bAvailable ? NSLOCTEXT("RE2UE", "Found", "Found · ").ToString() : NSLOCTEXT("RE2UE", "Missing", "Missing · ").ToString()) : NSLOCTEXT("RE2UE", "NotChecked", "Not checked · ").ToString()) + Dependency.Path + TEXT("\n  ") + Dependency.Reason + TEXT("\n");
		for (const auto& Mapping : Operations()->GetMappingDetails(Key))
		{
			Text += TEXT("\n") + Mapping.Mode + TEXT(" → ") + Mapping.Target + TEXT(" · ") + MappingLabels[int32(Mapping.State)].ToString() + (Mapping.bNeedsRecheck ? NSLOCTEXT("RE2UE", "ReimportRequired", " · Reimport required").ToString() : TEXT(""));
			Text += NSLOCTEXT("RE2UE", "NSourceAtImport", "\nSource at import: ").ToString() + (Mapping.Source.Root.IsEmpty() ? NSLOCTEXT("RE2UE", "NotRecorded", "Not recorded").ToString() : Mapping.Source.SourcePath) + NSLOCTEXT("RE2UE", "NGameRevision", "\nGame / revision: ").ToString() + Mapping.Source.Game + TEXT(" / ") + Mapping.Source.LibraryRevision + TEXT("\n");
			for (const auto& Version : Mapping.Source.UsedVersions) Text += Version.Key + TEXT(" = ") + Version.Value + TEXT("\n");
		}
		Text += TEXT("\n\n");
	}
	auto Window = SNew(SWindow).Title(NSLOCTEXT("RE2UE", "RE2UEValidationAndDependencies", "RE2UE Validation and Dependencies")).ClientSize(FVector2D(860, 600))
		[
			SNew(SMultiLineEditableTextBox).IsReadOnly(true).Text(FText::FromString(Text))
		];
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}
// clang-format on
