#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STreeView.h"
#include "Widgets/Views/STileView.h"
#include "Async/Future.h"
#include "Library/REAssetLibrary.h"
#include "Library/REThumbnailCache.h"
#include "RE2UETypes.h"
#include "Widgets/Navigation/SBreadcrumbTrail.h"

struct FREDirectory
{
	FString Path;
	FString LibraryId;
	TArray<TSharedPtr<FREDirectory>> Children;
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
	virtual void Tick(const FGeometry&, double, float) override;
	void Shutdown();
	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent&) override;
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
	FReply ZoomThumbnails(const FGeometry&, const FPointerEvent&);

private:
	friend class FREBrowserInteractionTest;
	friend class FREBrowserSourcesTest;
	friend class FREBrowserChromeLayoutTest;
	friend class SREAssetToolTip;
	TArray<TWeakPtr<SWindow>> Windows;
	TWeakPtr<SWindow> BindingWindow, InstallerWindow;
	bool bShutdown = false;
	TSharedPtr<FREAssetLibrary> Library;
	TSharedPtr<FREThumbnailCache> Thumbnails;
	TSharedPtr<STreeView<TSharedPtr<FREDirectory>>> Tree;
	TSharedPtr<STreeView<TSharedPtr<FREDirectory>>> FavoriteTree;
	TSharedPtr<class SExpandableArea> FavoritesArea, SourcesArea;
	TSharedPtr<class SHorizontalBox> NavigationRow, AssetSearchRow;
	TArray<TSharedPtr<FREDirectory>> FilteredRoots, Favorites, VisibleFavorites;
	TSet<TSharedPtr<FREDirectory>> MatchingDirectories, SearchExpansion;
	FString DirectorySearch, FavoriteSearch;
	TSharedPtr<FREDirectory> PendingDirectory;
	bool bFavoritesExpanded = true, bSourcesExpanded = true;
	float FavoritesFraction = .2f;
	TSharedRef<SWidget> MakeSourcesPanel();
	TSharedRef<SWidget> MakeSourceArea(bool bFavorites);
	void RefreshDirectoryFilter();
	void DirectorySearchChanged(const FText&);
	void RefreshFavorites();
	void FilterFavorites();
	void SelectDirectory(TSharedPtr<FREDirectory>, ESelectInfo::Type);
	TSharedPtr<SWidget> DirectoryMenu(bool bFavorites);
	void ToggleFavorite(const TSharedPtr<FREDirectory>&);
	TSharedPtr<STileView<TSharedPtr<FREAssetEntry>>> Tiles;
	TArray<TSharedPtr<FREDirectory>> Roots;
	TArray<TSharedPtr<FREAssetEntry>> Visible;
	TSharedPtr<SBreadcrumbTrail<FString>> Breadcrumbs;
	TSharedPtr<class SVerticalBox> FilterChips;
	FString FilterValues[4];
	bool FilterEnabled[4] = {false, false, false, false};

	struct FHistoryEntry
	{
		FString Path;
		TArray<FString> Selection;
	};

	TArray<FHistoryEntry> History;
	int32 HistoryIndex = INDEX_NONE;
	TArray<FString> RecentPaths;
	void SaveHistorySelection();
	void MoveHistory(int32 Delta);
	void RememberPath();
	TSharedRef<SWidget> PathMenu(const FString& Parent, bool bRecent);
	bool HasFilters() const;
	void ApplyFilters();
	void SetThumbnailSize(int32 Size);
	void UpdateThumbnailSize();
	void SaveViewSettings();
	int32 ThumbnailPreset = 3;
	float ZoomScale = 1;
	float TreeWidth = 230, FilterWidth = 180;
	TSharedRef<SWidget> LibraryMenu();
	void ChooseImportTarget();

	struct FStatusPresentation
	{
		FName Badge;
		FString Text;
	};

	FStatusPresentation EntryPresentation(const FString& Key) const;
	TSharedRef<SWidget> StatusIcon(const FStatusPresentation&) const;
	TArray<FString> TypeOptions, CategoryOptions, TagOptions;
	float ThumbnailSize = 128;
	bool CanRunSelection() const;
	FText ActionHint(bool bImport) const;
	TSharedRef<SWidget> FilterMenu();
	TSharedRef<SWidget> SettingsMenu();
	TSharedRef<SWidget> SortMenu();
	void UpdateNavigation();
	void BuildFilterOptions();
	FRELibraryQuery Query;
	FString Status = NSLOCTEXT("RE2UE", "UseAddToInstallAnExistingReassetlibPackage", "Use Add to install an existing .reassetlib package").ToString();
	FString BindingId;
	FString LastTask;
	FREOperationRequest LastRequest;
	bool bLastValidate = false;
	bool bTaskWasRunning = false;
	bool bResultsDirty = false;
	FString LibraryPath;
	bool bOverride = false, bAvailableOnly = false, bDescending = false;

	struct FLoaded
	{
		TSharedPtr<FREAssetLibrary> Library;
		FString Error;
		double Seconds = 0;
		bool bRebuilt = false;
	};

	TFuture<FLoaded> Loading;
	TSharedPtr<FRELibraryWork, ESPMode::ThreadSafe> LibraryWork;
	bool bInstallingLocal = false;
	void Navigate(const FString& CatalogPath);
	void SyncTreeSelection();
	void LibraryInstalled(const FString& Path);
	void LoadLibrary(const FString& Path, bool bInstall);
	void Refresh();
	void BuildTree();
	void BindSource();
	void InstallLocal();
	TSharedRef<SWidget> AddMenu();
	TSharedRef<ITableRow> MakeDirectory(TSharedPtr<FREDirectory>, const TSharedRef<STableViewBase>&);
	TSharedRef<ITableRow> MakeTile(TSharedPtr<FREAssetEntry>, const TSharedRef<STableViewBase>&);
	FReply BeginDrag(const FGeometry&, const FPointerEvent&);
	void RunSelection(bool bValidate, bool bFlat, const FString& Target = FString(), bool bRecheck = false, bool bPlace = false);
	FREOperationRequest SelectionRequest() const;
	void Submit(FREOperationRequest Request, bool bValidate);
	void ShowTask(const FString& Id, const FREOperationRequest& Request, bool bValidate);
	TSharedPtr<SWidget> SelectionMenu();
	void ShowEntryResults();
};
