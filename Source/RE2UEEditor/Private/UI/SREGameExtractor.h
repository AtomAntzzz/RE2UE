#pragma once

#include "Async/Future.h"
#include "Formats/REPakReader.h"
#include "Library/REAssetLibrary.h"
#include "Operations/REExtractionDependencies.h"
#include "RE2UETypes.h"
#include "Widgets/SCompoundWidget.h"

DECLARE_DELEGATE(FOnREGameExtracted);
DECLARE_DELEGATE_RetVal_TwoParams(bool, FOnREBindingChanged, const FRESourceBinding&, FString&);

class SREGameExtractor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SREGameExtractor)
		: _DefaultToSelected(false)
		{
		}
		SLATE_ARGUMENT(TSharedPtr<FREAssetLibrary>, Library)
		SLATE_ARGUMENT(FRESourceBinding, Binding)
		SLATE_ARGUMENT(TArray<FString>, SelectedKeys)
		SLATE_ARGUMENT(bool, DefaultToSelected)
		SLATE_EVENT(FOnREGameExtracted, OnExtracted)
		SLATE_EVENT(FOnREBindingChanged, OnBindingChanged)
	SLATE_END_ARGS()

	void Construct(const FArguments& Args);
	virtual ~SREGameExtractor() override;
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;
	bool IsBusy() const
	{
		return Future.IsValid();
	}

private:
	friend class FREGameExtractorInteractionTest;
	friend class FREGameExtractorDD2Test;
	friend class FREGameExtractorActualTest;
	friend class FRE4ExtractorPurposesTest;
	friend class FREGameExtractorDependencyReportTest;
	struct FChoice
	{
		FString Value;
		FText Label;
		uint64 Bytes = 0;
		bool bSelected = true;
	};
	struct FResult
	{
		FREPakExtractPlan Plan;
		FREExtractionDependencyReport DependencyReport;
		TArray<FString> CatalogPaths;
		FString Error;
		bool bSuccess = false;
		bool bCatalogLoaded = false;
	};
	TSharedPtr<FREAssetLibrary> Library;
	FRESourceBinding Binding;
	TSet<FString> SelectedKeys;
	TArray<TSharedPtr<FChoice>> PakChoices, CategoryChoices;
	TSharedPtr<FREPakWorkState> Work;
	TFuture<FResult> Future;
	FREPakExtractPlan Plan;
	FREExtractionDependencyReport DependencyReport;
	FString DependencyDetails;
	FString CatalogPath;
	FOnREGameExtracted OnExtracted;
	FOnREBindingChanged OnBindingChanged;
	TSharedPtr<class SBox> PakChoicesContainer;
	FString PathFilter;
	FString PathError;
	FString ReportPath;
	FText Status;
	bool bOnlySelected = false;
	bool bReplaceExisting = false;
	bool bExtracting = false;
	bool bPreviewReady = false;
	bool bAutoExtractAfterPreview = false;
	bool bOpenFolderWhenFinished = true;
	bool bWindowHooked = false;
	bool bCloseRequested = false;

	FReply Preview();
	FReply Extract();
	FReply StartExtractAction();
	FReply BrowseExecutable();
	FReply BrowseExtractFolder();
	void RefreshArchives();
	void ApplyPathChanges(bool bRescanPaks);
	bool CanRunPreview() const;
	bool CanRunExtract() const;
	bool HasDependencySummary() const;
	void InvalidatePreview();
	void WriteReport(const FString& OverallError);
	TSharedRef<SWidget> MakeChoicePanel(const FText& Title, const FText& HeaderTooltip, const TArray<TSharedPtr<FChoice>>& Choices);
};
