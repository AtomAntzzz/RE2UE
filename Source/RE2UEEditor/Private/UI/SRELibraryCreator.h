#pragma once

#include "Async/Future.h"
#include "Formats/REFormats.h"
#include "Library/RELibraryCreation.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

DECLARE_DELEGATE_OneParam(FOnRELibraryCreated, const FString&);

class SRELibraryCreator : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SRELibraryCreator)
		{
		}
		SLATE_ARGUMENT(FString, DestinationDirectory)
		SLATE_EVENT(FOnRELibraryCreated, OnCreated)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override;
	virtual ~SRELibraryCreator() override;

private:
	friend class FRELibraryCreatorStateTest;
	friend class FRELibraryCreatorRenderTest;

	enum class EOperation : uint8
	{
		Idle,
		Preview,
		ReadMesh,
		WriteThumbnail,
		Package
	};

	struct FResult
	{
		bool bSucceeded = false;
		FString Error;
		FRELibraryCreationPreview Preview;
		FREMesh Mesh;
	};

	FRELibraryCreationRequest Request;
	FRELibraryCreationPreview Preview;
	FOnRELibraryCreated Created;
	FString DestinationDirectory, PackagePath, MeshSource, ThumbnailPath;
	FText Status;
	TArray<TSharedPtr<ERELibraryCreationSource>> SourceOptions;
	TArray<TSharedPtr<FREAssetEntry>> VisibleEntries, ThumbnailEntries;
	TArray<TSharedPtr<FString>> ThumbnailErrors;
	TSharedPtr<SListView<TSharedPtr<FREAssetEntry>>> EntryList;
	TSharedPtr<SListView<TSharedPtr<FString>>> ErrorList;
	TSharedPtr<FRELibraryWork, ESPMode::ThreadSafe> Work;
	TFuture<FResult> Future;
	EOperation Operation = EOperation::Idle;
	FString Search;
	int32 ThumbnailIndex = 0, GeneratedThumbnails = 0, ExistingThumbnails = 0;
	bool bHasPreview = false, bGenerateThumbnails = false;
	bool bCloseRequested = false, bWindowHooked = false;

	bool IsBusy() const;
	bool CanGenerateThumbnails() const;
	void InvalidatePreview();
	void RefreshEntries();
	FText PreviewSummary() const;
	FText ProgressText() const;
	FText ThumbnailSummary() const;
	FReply BrowseSource();
	FReply BrowseThumbnails();
	FReply StartPreview();
	FReply StartCreation();
	FReply Cancel();
	void StartPackage();
	void StartNextThumbnail();
	void RenderThumbnail(FREMesh&& Mesh);
	void RecordThumbnailError(const FString& Error);
	TSharedRef<ITableRow> MakeEntry(TSharedPtr<FREAssetEntry> Entry, const TSharedRef<STableViewBase>& Owner);
};
