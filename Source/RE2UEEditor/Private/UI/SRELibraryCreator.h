#pragma once

#include "Async/Future.h"
#include "Operations/REValidation.h"
#include "Library/RELibraryCreation.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SComboBox.h"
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
		SLATE_ARGUMENT(TSharedPtr<FREAssetLibrary>, MaintenanceLibrary)
		SLATE_ARGUMENT(FString, MeshSourceRoot)
		SLATE_ARGUMENT(FString, NativePlatform)
		SLATE_ARGUMENT(FString, ThumbnailDirectory)
		SLATE_EVENT(FSimpleDelegate, OnThumbnailsUpdated)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	static void RenderThumbnailList(const TArray<FString>& Args);
	static void StopThumbnailList();
	virtual void Tick(const FGeometry& Geometry, double Time, float DeltaTime) override;
	virtual ~SRELibraryCreator() override;

private:
	struct FThumbnailList;
	static TUniquePtr<FThumbnailList> ActiveThumbnailList;
	friend class FRELibraryCreatorStateTest;
	friend class FRELibraryCreatorRenderTest;
	friend class FRELibraryCreatorMeshReadTest;

	enum class EOperation : uint8
	{
		Idle,
		Preview,
		ReadMesh,
		WriteThumbnail,
		Package,
		ImportThumbnails
	};

	struct FResult
	{
		bool bSucceeded = false;
		FString Error;
		FRELibraryCreationPreview Preview;
		FREMesh Mesh;
		TArray<FREPreparedMaterial> Materials;
		TArray<FREPreparedTexture> Textures;
		TArray<FString> Warnings;
		int32 ImportedThumbnails = 0;
	};

	struct FGameOption
	{
		FString Id;
		FText Name;
	};
	TArray<TSharedPtr<FGameOption>> GameOptions;
	TSharedPtr<FREAssetLibrary> MaintenanceLibrary;
	FSimpleDelegate ThumbnailsUpdated;
	FString NativePlatform;
	TArray<TSharedPtr<FString>> NativePlatformOptions;
	TSharedPtr<SComboBox<TSharedPtr<FString>>> NativePlatformCombo;
	FRELibraryCreationRequest Request;
	FRELibraryCreationPreview Preview;
	FOnRELibraryCreated Created;
	FString DestinationDirectory, PackagePath, MeshSource, ThumbnailPath;
	FText Status;
	TArray<TSharedPtr<ERELibraryCreationSource>> SourceOptions;
	TArray<TSharedPtr<FREAssetEntry>> VisibleEntries, ThumbnailEntries;
	TArray<TSharedPtr<FString>> ThumbnailErrors, SourceWarnings;
	TSharedPtr<SListView<TSharedPtr<FString>>> WarningList;
	TSharedPtr<SListView<TSharedPtr<FREAssetEntry>>> EntryList;
	TSharedPtr<SListView<TSharedPtr<FString>>> ErrorList;
	TSharedPtr<FRELibraryWork, ESPMode::ThreadSafe> Work;
	TSharedPtr<FREMaterialResolver> ThumbnailMaterialResolver;
	TSharedPtr<class FRELibraryThumbnailScene> ThumbnailScene;
	TMap<FString, TStrongObjectPtr<class UMaterialInstanceConstant>> ThumbnailMaterialRoutes;
	TFuture<FResult> Future;
	EOperation Operation = EOperation::Idle;
	FString Search;
	int32 ThumbnailIndex = 0, GeneratedThumbnails = 0, ExistingThumbnails = 0;
	bool bHasPreview = false, bGenerateThumbnails = false;
	bool bCloseRequested = false, bWindowHooked = false;

	bool IsBusy() const;
	bool CanGenerateThumbnails() const;
	void InvalidatePreview();
	void RefreshNativePlatforms();
	void RefreshEntries();
	FText PreviewSummary() const;
	FText ProgressText() const;
	FText ThumbnailSummary() const;
	FReply BrowseSource();
	FReply BrowseThumbnails();
	FReply BrowseThumbnailImport();
	void StartThumbnailImport(const FString& Directory);
	FReply StartPreview();
	FReply StartCreation();
	FReply Cancel();
	void StartPackage();
	void StartNextThumbnail();
	void RenderThumbnail(FResult&& Model);
	void RecordThumbnailError(const FString& Error);
	TSharedRef<ITableRow> MakeEntry(TSharedPtr<FREAssetEntry> Entry, const TSharedRef<STableViewBase>& Owner);
};
