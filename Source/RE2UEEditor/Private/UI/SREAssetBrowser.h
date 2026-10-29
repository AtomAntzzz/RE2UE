#pragma once
#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/STreeView.h"
#include "Widgets/Views/STileView.h"
#include "Async/Future.h"
#include "Library/REAssetLibrary.h"
#include "Library/REThumbnailCache.h"
#include "RE2UETypes.h"

struct FREDirectory
{
    FString Path;
    FString LibraryId;
    TArray<TSharedPtr<FREDirectory>> Children;
};

class SREAssetBrowser : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SREAssetBrowser) {} SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    virtual ~SREAssetBrowser() override;
    virtual void Tick(const FGeometry&, double, float) override;
    void Shutdown();
private:
    friend class SREAssetToolTip;
    TArray<TWeakPtr<SWindow>> Windows;
    bool bShutdown=false;
    TSharedPtr<FREAssetLibrary> Library;
    TSharedPtr<FREThumbnailCache> Thumbnails;
    TSharedPtr<STreeView<TSharedPtr<FREDirectory>>> Tree;
    TSharedPtr<STileView<TSharedPtr<FREAssetEntry>>> Tiles;
    TArray<TSharedPtr<FREDirectory>> Roots;
    TArray<TSharedPtr<FREAssetEntry>> Visible;
    TSharedPtr<class SHorizontalBox> Breadcrumbs;
    TSharedPtr<class SWrapBox> FilterChips;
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
    FString Status = TEXT("使用 Add 安装现有 .reassetlib 库包");
    FString BindingId;
    FString LastTask;
    FREOperationRequest LastRequest;
    bool bLastValidate = false;
    bool bTaskWasRunning = false;
    bool bResultsDirty = false;
    FString LibraryPath;
    bool bOverride = false, bAvailableOnly = false, bDescending = false;
    struct FLoaded { TSharedPtr<FREAssetLibrary> Library; FString Error; double Seconds = 0; bool bRebuilt = false; };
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
