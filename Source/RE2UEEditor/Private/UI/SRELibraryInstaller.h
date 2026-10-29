#pragma once
#include "Widgets/SCompoundWidget.h"
#include "Library/RELibraryDownload.h"
#include "Library/REThumbnailCache.h"
#include "Widgets/Views/STileView.h"
DECLARE_DELEGATE_OneParam(FOnREBrowseLibrary, const FString&);

class SRELibraryInstaller : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SRELibraryInstaller) {} SLATE_EVENT(FOnREBrowseLibrary, OnBrowse) SLATE_EVENT(FOnREBrowseLibrary, OnInstalled) SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    virtual void Tick(const FGeometry&, double, float) override;
    virtual ~SRELibraryInstaller() override;
private:
    struct FCard
    {
        FRELibraryCard Info;
        TSharedPtr<FRELibraryDownload> Job;
        TSharedPtr<FSlateBrush> LocalPreview;
        TSharedPtr<FREThumbnail> Preview;
        bool bReported=false;
    };
    TArray<TSharedPtr<FCard>> Cards, VisibleCards;
    TSharedPtr<FCard> Selected, ActiveDownload;
    TSharedPtr<STileView<TSharedPtr<FCard>>> TileView;
    FOnREBrowseLibrary Browse, Installed;
    bool bCloseRequested=false, bWindowHooked=false;
    TSharedPtr<FREThumbnailCache> PreviewCache;
    TSharedRef<ITableRow> MakeCard(TSharedPtr<FCard> Card,const TSharedRef<STableViewBase>& Owner);
    const FSlateBrush* CardImage(const TSharedPtr<FCard>& Card) const;
    FReply PrimaryAction();
    bool IsDownloading() const;
};
