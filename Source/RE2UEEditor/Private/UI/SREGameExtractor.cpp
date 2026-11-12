#include "SREGameExtractor.h"
#include "RE2UELog.h"
#include "Formats/REPakCategories.h"
#include "Operations/REExtractionDependencies.h"
#include "Operations/REExtractionCatalog.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Async/Async.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"

// clang-format off
void SREGameExtractor::Construct(const FArguments& Args)
{
	Library = Args._Library;
	Binding = Args._Binding;
	CatalogPath = RE2UE::ExtractionCatalogPath(*Library, Binding);
	SelectedKeys.Append(Args._SelectedKeys);
	OnExtracted = Args._OnExtracted;
	TArray<FString> PakPaths;
	FString Error;
	FREPakSet::ScanDirectory(FPaths::GetPath(Binding.GameExecutable), PakPaths, Error);
	for (const FString& Path : PakPaths)
	{
		auto Choice = MakeShared<FChoice>();
		Choice->Value = Path;
		Choice->Label = FText::FromString(FPaths::GetCleanFilename(Path));
		PakChoices.Add(Choice);
	}
	TArray<FString> Categories;
	RE2UE::PakCategories().GetKeys(Categories);
	Categories.Sort();
	for (const FString& Category : Categories)
	{
		auto Choice = MakeShared<FChoice>();
		Choice->Value = Category;
		Choice->Label = FText::FromString(Category);
		CategoryChoices.Add(Choice);
	}
	Status = Error.IsEmpty() ? NSLOCTEXT("RE2UE", "ExtractChoose", "Choose categories and archives, then preview the extraction.") : FText::FromString(Error);
	ChildSlot
	[
		SNew(SBorder).Padding(16).BorderImage(FAppStyle::GetBrush("Brushes.Panel"))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(STextBlock).Text(FText::Format(NSLOCTEXT("RE2UE", "ExtractTarget", "{0} → {1}"), FText::FromString(Binding.Game), FText::FromString(Binding.Root)))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(SEditableTextBox)
				.IsEnabled_Lambda([this] { return !Future.IsValid(); })
				.HintText(NSLOCTEXT("RE2UE", "ExtractPathFilter", "Filter by source path (optional)"))
				.OnTextChanged_Lambda([this](const FText& Text) { PathFilter = Text.ToString(); InvalidatePreview(); })
			]
			+ SVerticalBox::Slot().FillHeight(1)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 8, 0)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "ExtractCategories", "Categories"))]
					+ SVerticalBox::Slot().FillHeight(1)[MakeChoices(CategoryChoices)]
				]
				+ SHorizontalBox::Slot().FillWidth(2)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "ExtractArchives", "Archives (patches take priority)"))]
					+ SVerticalBox::Slot().FillHeight(1)[MakeChoices(PakChoices)]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SNew(STextBlock).AutoWrapText(true)
				.Text(NSLOCTEXT("RE2UE", "ExtractDependencyFilterHint", "Categories, paths and browser selection choose the starting files. DD2 material and texture dependencies are included automatically."))
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8)
			[
				SNew(SCheckBox)
				.IsEnabled_Lambda([this] { return !Future.IsValid() && !SelectedKeys.IsEmpty(); })
				.IsChecked_Lambda([this] { return bOnlySelected ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bOnlySelected = State == ECheckBoxState::Checked; InvalidatePreview(); })
				[SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "ExtractSelectedOnly", "Only assets selected in the browser"))]
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SCheckBox)
				.IsEnabled_Lambda([this] { return !Future.IsValid(); })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bReplaceExisting = State == ECheckBoxState::Checked; })
				[SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "ExtractReplaceExisting", "Replace existing files"))]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8)
			[
				SNew(SCheckBox)
				.IsChecked(ECheckBoxState::Checked)
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bOpenFolderWhenFinished = State == ECheckBoxState::Checked; })
				[SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "ExtractOpenWhenFinished", "Open extract folder when finished"))]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 8)
			[
				SNew(SProgressBar)
				.Visibility_Lambda([this] { return Future.IsValid() ? EVisibility::Visible : EVisibility::Collapsed; })
				.Percent_Lambda([this]() -> TOptional<float>
				{
					return bExtracting && !Plan.Items.IsEmpty() ? TOptional<float>(float(Work->CompletedFiles.load() + Work->SkippedFiles.load() + Work->FailedFiles.load()) / Plan.Items.Num()) : TOptional<float>();
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]
				{
					if (Future.IsValid() && bExtracting)
					{
						return FText::Format(NSLOCTEXT("RE2UE", "ExtractLiveProgress", "Extracting: {0} written, {1} skipped, {2} failed / {3} files"),
							FText::AsNumber(Work->CompletedFiles.load()), FText::AsNumber(Work->SkippedFiles.load()),
							FText::AsNumber(Work->FailedFiles.load()), FText::AsNumber(Plan.Items.Num()));
					}
					return Status;
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SNew(SExpandableArea)
				.Visibility_Lambda([this] { return bPreviewReady && Binding.Game.Equals(TEXT("DD2"), ESearchCase::IgnoreCase) ? EVisibility::Visible : EVisibility::Collapsed; })
				.InitiallyCollapsed(true)
				.HeaderContent()
				[
					SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]
					{
						return FText::Format(NSLOCTEXT("RE2UE", "ExtractDependencySummary", "Dependencies: {0} added, {1} missing, {2} absent from catalog; {3} meshes unresolved, {4} ambiguous"),
							FText::AsNumber(DependencyReport.AddedFiles), FText::AsNumber(DependencyReport.MissingFiles),
							FText::AsNumber(DependencyReport.DiscoveredPaths.Num()),
							FText::AsNumber(DependencyReport.UnresolvedMeshes), FText::AsNumber(DependencyReport.AmbiguousMeshes));
					})
				]
				.BodyContent()
				[
					SNew(SBox).MaxDesiredHeight(160)
					[
						SNew(SScrollBox)
						+ SScrollBox::Slot()[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return FText::FromString(DependencyDetails); })]
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 8, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton).Text(NSLOCTEXT("RE2UE", "ExtractOpenCatalog", "Open Supplemental Catalog"))
					.IsEnabled_Lambda([this] { return IFileManager::Get().FileExists(*CatalogPath); })
					.OnClicked_Lambda([this] { FPlatformProcess::LaunchFileInDefaultExternalApplication(*CatalogPath); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton).Text(NSLOCTEXT("RE2UE", "ExtractOpenReport", "Open Report"))
					.IsEnabled_Lambda([this] { return !ReportPath.IsEmpty(); })
					.OnClicked_Lambda([this] { FPlatformProcess::LaunchFileInDefaultExternalApplication(*ReportPath); return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton).Text(NSLOCTEXT("RE2UE", "ExtractPreview", "Preview"))
					.IsEnabled_Lambda([this] { return !Future.IsValid() && !PakChoices.IsEmpty(); }).OnClicked(this, &SREGameExtractor::Preview)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton).ButtonStyle(FAppStyle::Get(), "PrimaryButton").Text(NSLOCTEXT("RE2UE", "ExtractNow", "Extract"))
					.IsEnabled_Lambda([this] { return !Future.IsValid() && bPreviewReady && !Plan.Items.IsEmpty(); }).OnClicked(this, &SREGameExtractor::Extract)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton).Text(NSLOCTEXT("RE2UE", "CancelTask", "Cancel"))
					.IsEnabled_Lambda([this] { return Future.IsValid() && !Work->bCancel.load(); })
					.OnClicked_Lambda([this] { Work->bCancel = true; return FReply::Handled(); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
				[
					SNew(SButton).Text(NSLOCTEXT("RE2UE", "OpenExtractFolder", "Open Extract Folder"))
					.OnClicked_Lambda([this] { FPlatformProcess::ExploreFolder(*Binding.Root); return FReply::Handled(); })
				]
			]
		]
	];
}

TSharedRef<SWidget> SREGameExtractor::MakeChoices(const TArray<TSharedPtr<FChoice>>& Choices)
{
	auto Rows = SNew(SVerticalBox);
	Rows->AddSlot().AutoHeight().Padding(0, 4)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SButton).Text(NSLOCTEXT("RE2UE", "SelectAllChoices", "All"))
			.OnClicked_Lambda([this, Choices]
			{
				for (const auto& Choice : Choices)
				{
					Choice->bSelected = true;
				}
				InvalidatePreview();
				return FReply::Handled();
			})
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(4, 0)
		[
			SNew(SButton).Text(NSLOCTEXT("RE2UE", "SelectNoChoices", "None"))
			.OnClicked_Lambda([this, Choices]
			{
				for (const auto& Choice : Choices)
				{
					Choice->bSelected = false;
				}
				InvalidatePreview();
				return FReply::Handled();
			})
		]
	];
	for (const auto& Choice : Choices)
	{
		Rows->AddSlot().AutoHeight().Padding(0, 2)
		[
			SNew(SCheckBox)
			.IsChecked_Lambda([Choice] { return Choice->bSelected ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
			.OnCheckStateChanged_Lambda([this, Choice](ECheckBoxState State) { Choice->bSelected = State == ECheckBoxState::Checked; InvalidatePreview(); })
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(Choice->Label)]
				+ SHorizontalBox::Slot().AutoWidth().Padding(6, 0)
				[
					SNew(STextBlock).Text_Lambda([Choice] { return Choice->Bytes ? FText::AsMemory(Choice->Bytes) : FText::GetEmpty(); })
				]
			]
		];
	}
	return SNew(SScrollBox).IsEnabled_Lambda([this] { return !Future.IsValid(); })
		+ SScrollBox::Slot()[Rows];
}
// clang-format on

SREGameExtractor::~SREGameExtractor()
{
	if (Future.IsValid())
	{
		Work->bCancel = true;
		Future.Wait();
	}
}

void SREGameExtractor::InvalidatePreview()
{
	bPreviewReady = false;
	Plan = FREPakExtractPlan();
	DependencyReport = FREExtractionDependencyReport();
	DependencyDetails.Reset();
	ReportPath.Reset();
	for (const auto& Choice : CategoryChoices)
	{
		Choice->Bytes = 0;
	}
	for (const auto& Choice : PakChoices)
	{
		Choice->Bytes = 0;
	}
}

FReply SREGameExtractor::Preview()
{
	TArray<FString> Paths;
	for (const auto& Choice : PakChoices)
	{
		if (Choice->bSelected)
		{
			Paths.Add(Choice->Value);
		}
	}
	TSet<FString> Categories;
	for (const auto& Choice : CategoryChoices)
	{
		if (Choice->bSelected)
		{
			Categories.Add(Choice->Value);
		}
	}
	if (Paths.IsEmpty() || Categories.IsEmpty())
	{
		Status = NSLOCTEXT("RE2UE", "ExtractNothingSelected", "Select at least one archive and category.");
		return FReply::Handled();
	}
	InvalidatePreview();
	Work = MakeShared<FREPakWorkState>();
	bExtracting = false;
	Status = NSLOCTEXT("RE2UE", "ExtractReadingArchives", "Reading archive indexes and checking selected files…");
	Future = Async(EAsyncExecution::ThreadPool,
	    [Paths = MoveTemp(Paths), Categories = MoveTemp(Categories), Source = Library, Config = Binding, Filter = PathFilter, Keys = SelectedKeys, bSelectionOnly = bOnlySelected, State = Work]
	{
		FResult Result;
		FREPakSet Archives;
		if (!Archives.Open(Paths, Result.Error, State.Get()))
		{
			Result.Plan.Issues = Archives.GetIssues();
			State->Issues = Result.Plan.Issues;
			return Result;
		}
		TArray<FString> Resources;
		for (const auto& Entry : Source->Entries)
		{
			if (State->bCancel.load())
			{
				Result.Error = NSLOCTEXT("RE2UE", "ExtractionCancelled", "Extraction cancelled.").ToString();
				return Result;
			}
			if (!Categories.Contains(RE2UE::PakCategory(Entry->Type)) || (!Filter.IsEmpty() && !Entry->Path.Contains(Filter)) || (bSelectionOnly && !Keys.Contains(Entry->Key)))
			{
				continue;
			}
			FString Path;
			if (!Source->SourcePath(*Entry, Config.Root, Config.Platform, Path, Result.Error))
			{
				State->Issues.Add({Entry->Path, FString(), Result.Error});
				Result.Error.Reset();
				continue;
			}
			FPaths::MakePathRelativeTo(Path, *(Config.Root / TEXT("")));
			Resources.Add(Path);
			const FString Streaming = Path.Replace(*(TEXT("natives/") + Config.Platform + TEXT("/")), *(TEXT("natives/") + Config.Platform + TEXT("/streaming/")));
			if (Archives.Find(Streaming))
			{
				Resources.Add(Streaming);
			}
		}
		Result.bSuccess = Archives.MakePlan(Resources, Result.Plan, Result.Error);
		if (Result.bSuccess && Config.Game.Equals(TEXT("DD2"), ESearchCase::IgnoreCase))
		{
			FString CatalogError;
			const FString SupplementalPath = RE2UE::ExtractionCatalogPath(*Source, Config);
			Result.bCatalogLoaded = RE2UE::LoadExtractionCatalog(SupplementalPath, *Source, Config, Result.CatalogPaths, CatalogError);
			if (!Result.bCatalogLoaded)
			{
				State->Issues.Add({SupplementalPath, FString(), NSLOCTEXT("RE2UE", "ExtractCatalogIgnored", "Supplemental catalog ignored: ").ToString() + CatalogError});
			}
			Result.bSuccess = RE2UE::AddDD2ExtractionDependencies(Archives, *Source, Config, Result.CatalogPaths, Result.Plan, *State, Result.DependencyReport, Result.Error);
			Result.CatalogPaths.Append(Result.DependencyReport.DiscoveredPaths);
		}
		Result.Plan.Issues.Append(State->Issues);
		if (!Result.Plan.MissingPaths.IsEmpty())
		{
			UE_LOG(LogRE2UE,
			    Display,
			    TEXT("PAK preview for %s: %d files found, %d missing; first missing path: %s"),
			    *Source->Id,
			    Result.Plan.Items.Num(),
			    Result.Plan.MissingPaths.Num(),
			    *Result.Plan.MissingPaths[0]);
		}
		return Result;
	});
	return FReply::Handled();
}

FReply SREGameExtractor::Extract()
{
	Work = MakeShared<FREPakWorkState>();
	bExtracting = true;
	Status = NSLOCTEXT("RE2UE", "ExtractRunning", "Extracting files…");
	Future = Async(EAsyncExecution::ThreadPool,
	    [ExtractionPlan = Plan, Root = Binding.Root, State = Work, bReplace = bReplaceExisting]
	{
		FResult Result;
		Result.bSuccess = FREPakSet::Extract(ExtractionPlan, Root, *State, Result.Error, bReplace);
		return Result;
	});
	return FReply::Handled();
}

void SREGameExtractor::Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime)
{
	SCompoundWidget::Tick(Geometry, CurrentTime, DeltaTime);
	if (!Future.IsValid() || !Future.IsReady())
	{
		return;
	}
	FResult Result = Future.Get();
	Future = TFuture<FResult>();
	if (bExtracting)
	{
		const FText Outcome = Work->bCancel.load() ? NSLOCTEXT("RE2UE", "ExtractOutcomeCancelled", "Cancelled")
		                                           : (!Result.bSuccess ? NSLOCTEXT("RE2UE", "ExtractOutcomeStopped", "Stopped") : NSLOCTEXT("RE2UE", "ExtractOutcomeFinished", "Finished"));
		Status = FText::Format(NSLOCTEXT("RE2UE", "ExtractResultSummary", "{0}: {1} extracted, {2} existing files skipped, {3} failed, {4} missing; {5} preview issues. See Open Report for details."),
		    Outcome,
		    FText::AsNumber(Work->CompletedFiles.load()),
		    FText::AsNumber(Work->SkippedFiles.load()),
		    FText::AsNumber(Work->FailedFiles.load()),
		    FText::AsNumber(Plan.MissingPaths.Num()),
		    FText::AsNumber(Plan.Issues.Num()));
		WriteReport(Result.Error);
		if (Work->CompletedFiles.load() > 0)
		{
			OnExtracted.ExecuteIfBound();
		}
		if (Result.bSuccess && bOpenFolderWhenFinished)
		{
			FPlatformProcess::ExploreFolder(*Binding.Root);
		}
	}
	else if (Work->bCancel.load())
	{
		Status = NSLOCTEXT("RE2UE", "ExtractionCancelled", "Extraction cancelled.");
	}
	else if (!Result.bSuccess)
	{
		Plan = MoveTemp(Result.Plan);
		Status = FText::FromString(Result.Error);
		WriteReport(Result.Error);
	}
	else
	{
		Plan = MoveTemp(Result.Plan);
		DependencyReport = MoveTemp(Result.DependencyReport);
		for (int32 Index = 0; Index < FMath::Min(DependencyReport.Records.Num(), 100); ++Index)
		{
			const FREExtractionDependency& Dependency = DependencyReport.Records[Index];
			DependencyDetails += Dependency.Kind + TEXT(" | ") + Dependency.Status + TEXT(" | ") + Dependency.ResourcePath + TEXT("\n  ") + Dependency.ReferencedBy + TEXT("\n");
		}
		if (DependencyReport.Records.Num() > 100)
		{
			DependencyDetails += NSLOCTEXT("RE2UE", "ExtractDependencyMore", "Showing the first 100 dependency records. Choose Open Report to view all records.").ToString();
		}
		if (Result.bCatalogLoaded)
		{
			FString CatalogError;
			if (!RE2UE::SaveExtractionCatalog(CatalogPath, *Library, Binding, Result.CatalogPaths, CatalogError))
			{
				Plan.Issues.Add({CatalogPath, FString(), CatalogError});
			}
		}
		bPreviewReady = true;
		for (const FREPakExtractItem& Item : Plan.Items)
		{
			const FString* Type = nullptr;
			// Match the logical extension before the numeric version and optional variants.
			TArray<FString> Parts;
			FPaths::GetCleanFilename(Item.ResourcePath).ParseIntoArray(Parts, TEXT("."));
			for (int32 Index = Parts.Num() - 1; Index >= 2; --Index)
			{
				if (Parts[Index].IsNumeric())
				{
					Type = &Parts[Index - 1];
					break;
				}
			}
			const FString Category = Type ? RE2UE::PakCategory(*Type) : TEXT("Other Files");
			for (const auto& Choice : CategoryChoices)
			{
				if (Choice->Value == Category)
				{
					Choice->Bytes += Item.Entry.UncompressedSize;
					break;
				}
			}
			for (const auto& Choice : PakChoices)
			{
				if (Choice->Value == Item.PakPath)
				{
					Choice->Bytes += Item.Entry.UncompressedSize;
					break;
				}
			}
		}
		Status = FText::Format(NSLOCTEXT("RE2UE", "ExtractPreviewWithIssues", "{0} files, {1} unpacked. {2} missing, {3} issues. Available files can still be extracted."),
		    FText::AsNumber(Plan.Items.Num()),
		    FText::AsMemory(Plan.TotalBytes),
		    FText::AsNumber(Plan.MissingPaths.Num()),
		    FText::AsNumber(Plan.Issues.Num()));
		for (const FREPakIssue& Issue : Plan.Issues)
		{
			if (Issue.ResourcePath == CatalogPath)
			{
				Status = FText::FromString(Status.ToString() + TEXT("\n") + Issue.Message);
			}
		}
		WriteReport(FString());
	}
}

void SREGameExtractor::WriteReport(const FString& OverallError)
{
	FString Report = Status.ToString() + TEXT("\nOutput: ") + Binding.Root + TEXT("\n");
	if (!OverallError.IsEmpty())
	{
		Report += OverallError + TEXT("\n");
	}
	Report += FString::Printf(TEXT("\nDependencies: %d added, %d missing; %d meshes unresolved, %d ambiguous\n"),
	    DependencyReport.AddedFiles,
	    DependencyReport.MissingFiles,
	    DependencyReport.UnresolvedMeshes,
	    DependencyReport.AmbiguousMeshes);
	Report += TEXT("Resource\tReferenced by\tKind\tStatus\tCatalog\n");
	for (const FREExtractionDependency& Dependency : DependencyReport.Records)
	{
		Report += Dependency.ResourcePath + TEXT("\t") + Dependency.ReferencedBy + TEXT("\t") + Dependency.Kind + TEXT("\t") + Dependency.Status +
		          (Dependency.bInCatalog ? TEXT("\tIn catalog\n") : TEXT("\tNot in catalog\n"));
	}
	Report += TEXT("\nSource\tArchive\tReason\n");
	const auto AppendIssues = [&Report](const TArray<FREPakIssue>& Issues)
	{
		for (const FREPakIssue& Issue : Issues)
		{
			Report += Issue.ResourcePath + TEXT("\t") + Issue.PakPath + TEXT("\t") + Issue.Message + TEXT("\n");
		}
	};
	// Extract copies plan issues to the worker report; a preview has its own plan instead.
	AppendIssues(bExtracting ? Work->Issues : Plan.Issues);
	if (!bExtracting)
	{
		for (const FString& Path : Plan.MissingPaths)
		{
			Report += Path + TEXT("\t\tNot found in selected archives\n");
		}
	}
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("RE2UE/ExtractionReports");
	ReportPath = FPaths::ConvertRelativePathToFull(Directory / (FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S-")) + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".txt")));
	if (!IFileManager::Get().MakeDirectory(*Directory, true) || !FFileHelper::SaveStringToFile(Report, *ReportPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogRE2UE, Warning, TEXT("Could not save extraction report: %s\n%s"), *ReportPath, *Report);
		ReportPath.Reset();
		Status = FText::FromString(Status.ToString() + TEXT(" Report could not be saved; see Output Log."));
	}
}
