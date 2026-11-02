#pragma once
#include "Widgets/SCompoundWidget.h"
#include "Library/RELibraryDownload.h"
#include "Widgets/Views/STileView.h"
DECLARE_DELEGATE_OneParam(FOnREBrowseLibrary, const FString&);

class SRELibraryInstaller : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRELibraryInstaller)
		{
		}

		SLATE_EVENT(FOnREBrowseLibrary, OnBrowse)
		SLATE_EVENT(FOnREBrowseLibrary, OnInstalled)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual void Tick(const FGeometry&, double, float) override;
	virtual ~SRELibraryInstaller() override;

private:
	friend class FREInstallerVisualTest;

	struct FCard
	{
		FRELibraryCard Info;
		TSharedPtr<FRELibraryDownload> Job;
		TSharedPtr<FSlateBrush> Thumbnail, Screenshot;
		bool bReported = false;
	};

	TArray<TSharedPtr<FCard>> Cards, VisibleCards;
	TSharedPtr<FCard> Selected, ActiveDownload;
	TSharedPtr<STileView<TSharedPtr<FCard>>> TileView;
	FOnREBrowseLibrary Browse, Installed;
	bool bCloseRequested = false, bWindowHooked = false;
	TSharedRef<ITableRow> MakeCard(TSharedPtr<FCard> Card, const TSharedRef<STableViewBase>& Owner);
	static FLinearColor CardStatusColor(const TSharedPtr<FCard>& Card);
	static const FSlateBrush* CardStatusIcon(const TSharedPtr<FCard>& Card);
	FReply PrimaryAction();
	bool IsDownloading() const;
};
