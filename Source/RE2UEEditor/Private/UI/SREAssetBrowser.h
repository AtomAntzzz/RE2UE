#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STreeView.h"
#include "Widgets/Views/STileView.h"
#include "Widgets/Views/SListView.h"
#include "Async/Future.h"
#include "Library/REAssetLibrary.h"
#include "Library/REThumbnailCache.h"
#include "RE2UETypes.h"
#include "Widgets/Navigation/SBreadcrumbTrail.h"
#include "RECollections.h"

struct FREDirectory
{
	FString Path, DisplayPath;
	FString LibraryId;
	TArray<TSharedPtr<FREDirectory>> Children;
};

enum class EREAssetViewType : uint8
{
	Grid,
	List,
	Column
};

class SREAssetBrowser : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SREAssetBrowser)
		{
		}

	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SREAssetBrowser() override;
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;
	void Shutdown();
	virtual bool SupportsKeyboardFocus() const override
	{
		return true;
	}
	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	FReply ZoomThumbnails(const FGeometry& Geometry, const FPointerEvent& Event);

private:
	friend class FREBrowserInteractionTest;
	friend class FRERealTaskWindowTest;
	friend class FREBrowserSourcesTest;
	friend class FREBrowserChromeLayoutTest;
	friend class FREBrowserStartupTest;
	friend class FREBrowserDropWorkflow;
	friend class FREImportOptionsTest;
	friend class FREBrowserFiltersTest;
	friend class FRE4BrowserAcceptance;
	friend class FREStrandsCatalogTest;
	friend class FREBrowserStatusCommand;
	friend class FREAssetToolTipLayoutTest;
	friend class SREAssetToolTip;

	// Window and library lifetime.
	TArray<TWeakPtr<SWindow>> Windows;
	TWeakPtr<SWindow> BindingWindow, InstallerWindow;
	TWeakPtr<SWindow> ExtractWindow, CreatorWindow;
	TWeakPtr<SWindow> LibraryEditorWindow, ThumbnailWindow;
	TWeakPtr<class SREGameExtractor> Extractor;
	TSharedPtr<class SRELibraryCreator> InlineThumbnailRunner;
	TArray<FString> InlineThumbnailMembers;
	bool bShutdown = false;
	TSharedPtr<FREAssetLibrary> Library;
	TSharedPtr<FREThumbnailCache> Thumbnails;

	// Source tree, search and favorites.
	TSharedPtr<STreeView<TSharedPtr<FREDirectory>>> Tree;
	TSharedPtr<STreeView<TSharedPtr<FREDirectory>>> FavoriteTree;
	TSharedPtr<class SExpandableArea> FavoritesArea, SourcesArea, CollectionsArea;
	TSharedPtr<class SSplitter> SourcesSplitter;
	TSharedPtr<STreeView<TSharedPtr<FRECollection>>> CollectionTree;
	TArray<TSharedPtr<FRECollection>> VisibleCollections;
	FString CollectionSearch;
	FString ActiveCollectionName;
	FString PendingCollectionName;
	FString PendingCollectionLibraryId;
	bool bCollectionsExpanded = true;
	float CollectionsFraction = .25f;
	FRECollectionStore Collections;
	TSharedPtr<class SHorizontalBox> NavigationRow, AssetSearchRow;
	TArray<TSharedPtr<FREDirectory>> FilteredRoots, Favorites, VisibleFavorites;
	TSet<TSharedPtr<FREDirectory>> MatchingDirectories, SearchExpansion;
	FString DirectorySearch, FavoriteSearch;
	TSharedPtr<FREDirectory> PendingDirectory;
	bool bFavoritesExpanded = true, bSourcesExpanded = true;
	float FavoritesFraction = .2f;
	TSharedRef<SWidget> MakeSourcesPanel();
	TSharedRef<SWidget> MakeSourceArea(bool bFavorites);
	TSharedRef<SWidget> MakeCollectionArea();
	TSharedRef<ITableRow> MakeCollectionRow(TSharedPtr<FRECollection>, const TSharedRef<STableViewBase>&);
	void BuildCollectionTree();
	void SelectCollection(TSharedPtr<FRECollection>, ESelectInfo::Type);
	TSharedPtr<SWidget> CollectionMenu();
	void CreateCollection(const TArray<FString>& InitialAssets = TArray<FString>());
	void RenameCollection(const TSharedPtr<FRECollection>& Collection);
	void DeleteCollection(const TSharedPtr<FRECollection>& Collection);
	void ShowCollectionNameDialog(const FText& Title, const FString& InitialName, TFunction<bool(const FString&, FString&)> Commit);
	TArray<FString> GetSelectedAssetKeys() const;
	TArray<FString> GetAssetCollections(const FString& Key) const;
	TSharedPtr<FRECollection> FindActiveCollection() const;
	void RefreshDirectoryFilter();
	void DirectorySearchChanged(const FText&);
	void RefreshFavorites();
	void FilterFavorites();
	void SelectDirectory(TSharedPtr<FREDirectory>, ESelectInfo::Type);
	TSharedPtr<SWidget> DirectoryMenu(bool bFavorites);
	void ToggleFavorite(const TSharedPtr<FREDirectory>&);
	TSharedPtr<STileView<TSharedPtr<FREAssetEntry>>> Tiles;
	TSharedPtr<class SWidgetSwitcher> AssetViewSwitcher;
	TSharedPtr<SListView<TSharedPtr<FREAssetEntry>>> AssetListView;
	TSharedPtr<SListView<TSharedPtr<FREAssetEntry>>> AssetColumnView;
	EREAssetViewType ViewType = EREAssetViewType::Grid;
	TArray<TSharedPtr<FREAssetEntry>> GetSelectedAssets() const;
	int32 GetNumSelectedAssets() const;
	bool IsAssetItemSelected(const TSharedPtr<FREAssetEntry>& Item) const;
	void ClearAssetSelection();
	void SetAssetItemSelection(TSharedPtr<FREAssetEntry> Item, bool bSelected);
	void RebuildAssetList();
	void SetViewType(EREAssetViewType NewType);
	TSharedRef<ITableRow> MakeListRow(TSharedPtr<FREAssetEntry>, const TSharedRef<STableViewBase>&);
	TSharedRef<ITableRow> MakeColumnRow(TSharedPtr<FREAssetEntry>, const TSharedRef<STableViewBase>&);
	TSharedRef<SWidget> MakeColumnView();
	TArray<TSharedPtr<FREDirectory>> Roots;
	TArray<TSharedPtr<FREAssetEntry>> Visible;
	TSharedPtr<SBreadcrumbTrail<FString>> Breadcrumbs;
	TSharedPtr<class SVerticalBox> FilterChips;
	TSharedPtr<class SWrapBox> HorizontalFilterChips;
	// Each pinned value keeps its own enabled state, including disabled pills.
	TMap<FString, bool> FilterValues[4];
	bool bHorizontalFilterLayout = false;

	struct FHistoryEntry
	{
		FString Path;
		TArray<FString> Selection;
	};

	TArray<FHistoryEntry> History;
	int32 HistoryIndex = INDEX_NONE;
	TArray<FString> RecentPaths;
	void SaveHistorySelection();
	void PruneNavigationHistory(bool bCategoryRemoved);
	void MoveHistory(int32 Delta);
	void RememberPath();
	TSharedRef<SWidget> PathMenu(const FString& Parent, bool bRecent);

	// Filters and view preferences.
	bool HasFilters() const;
	void ApplyFilters();
	TSharedRef<SWidget> MakeFilterPill(int32 Index, const FString& Value);
	void SetThumbnailSize(int32 Size);
	void UpdateThumbnailSize();
	void SaveViewSettings();
	int32 ThumbnailPreset = 3;
	float ZoomScale = 1;
	float TreeWidth = 230, FilterWidth = 180;

	struct FStatusPresentation
	{
		FName Badge;
		FString Text;
	};

	FStatusPresentation EntryPresentation(const FString& Key) const;
	TSharedRef<SWidget> StatusIcon(const FStatusPresentation&) const;
	static FLinearColor AssetTypeColor(const FString& Type);
	TArray<FString> CategoryOptions;
	float ThumbnailSize = 128;
	bool CanRunSelection() const;
	FText ActionHint(bool bImport) const;
	TSharedRef<SWidget> FilterMenu();
	TSharedRef<SWidget> SettingsMenu();
	TSharedRef<SWidget> SortMenu();
	void UpdateNavigation();
	void BuildFilterOptions();
	FRELibraryQuery FilterQuery;

	// Task feedback and current source binding.
	FString Status;
	FString BindingId;
	FString LastTask;
	FREOperationRequest LastRequest;
	bool bLastValidate = false;
	bool bTaskWasRunning = false;
	bool bResultsDirty = false;
	FString LibraryPath;
	bool bAvailableOnly = false;
	bool bDescending = false;
	bool bSortByName = true;
	bool bShowSourcesPanel = true;
	bool bShowFavorites = true;
	bool bShowFolders = true;

	// Asynchronous library loading and installation.

	struct FLoaded
	{
		TSharedPtr<FREAssetLibrary> Library;
		FString Error;
		FString Warning;
		double Seconds = 0;
		bool bRebuilt = false;
	};

	TFuture<FLoaded> Loading;
	TSharedPtr<FRELibraryWork, ESPMode::ThreadSafe> LibraryWork;
	bool bInstallingLocal = false;
	void Navigate(const FString& CatalogPath);
	void SyncTreeSelection();
	void LibraryInstalled(const FString& Path);
	void LoadAssetLibrary(const FString& Path, bool bInstall);
	void Refresh();
	void BuildTree();
	void BindSource(FSimpleDelegate OnSaved = FSimpleDelegate());
	bool SaveSourceRootBinding(const FString& Root);
	void ExtractGameFiles();
	void CreateLibrary();
	void EditLibrary();
	void ManageThumbnails();
	void RegenerateSelectedThumbnails();
	void InstallLocal();

	struct FInstalledLibrary
	{
		FString Id;
		FString Game;
	};
	TArray<FInstalledLibrary> GetInstalledLibraries() const;

	// Widget construction and explicit asset operations.
	TSharedRef<SWidget> AddMenu();
	TSharedRef<ITableRow> MakeDirectory(TSharedPtr<FREDirectory>, const TSharedRef<STableViewBase>&);
	TSharedRef<ITableRow> MakeTile(TSharedPtr<FREAssetEntry>, const TSharedRef<STableViewBase>&);
	FReply BeginDrag(const FGeometry&, const FPointerEvent&);
	void RunSelection(bool bValidate, bool bFlat, const FString& Target = FString(), bool bRecheck = false, bool bPlace = false);
	FREOperationRequest SelectionRequest() const;
	bool ShowImportOptions(FREOperationRequest& Request);
	void Submit(FREOperationRequest Request, bool bValidate);
	void ShowTask(const FString& Id, const FREOperationRequest& Request, bool bValidate);
	TSharedPtr<SWidget> SelectionMenu();
	void ShowEntryResults();
};
