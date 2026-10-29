#pragma once
#include "Widgets/SCompoundWidget.h"
#include "Library/RELibraryDownload.h"
#include "Library/REThumbnailCache.h"
DECLARE_DELEGATE_OneParam(FOnREBrowseLibrary, const FString&);

class SRELibraryInstaller : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SRELibraryInstaller) {} SLATE_EVENT(FOnREBrowseLibrary, OnBrowse) SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    virtual void Tick(const FGeometry&, double, float) override;
    virtual ~SRELibraryInstaller() override;
    TSharedPtr<FRELibraryDownload> Download;
    FString SelectedPath;
private:
    TArray<FRELibraryCard> Cards;
    int32 Selected = 0;
    FOnREBrowseLibrary Browse;
    bool bCloseRequested=false, bWindowHooked=false, bInstallReported=false;
    FString PreviewFor;
    TSharedPtr<FREThumbnailCache> PreviewCache;
    TSharedPtr<FREThumbnail> Preview;
};
