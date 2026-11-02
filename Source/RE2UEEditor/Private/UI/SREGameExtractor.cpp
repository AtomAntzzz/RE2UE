#include "SREGameExtractor.h"
#include "RE2UELog.h"
#include "Async/Async.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"

// clang-format off
void SREGameExtractor::Construct(const FArguments& Args)
{
	Library = Args._Library;
	Binding = Args._Binding;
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
	TSet<FString> Types;
	for (const TSharedPtr<FREAssetEntry>& Entry : Library->Entries)
	{
		Types.Add(Entry->Type);
	}
	TArray<FString> SortedTypes = Types.Array();
	SortedTypes.Sort();
	for (const FString& Type : SortedTypes)
	{
		auto Choice = MakeShared<FChoice>();
		Choice->Value = Type;
		Choice->Label = FText::FromString(Type.ToUpper());
		Choice->bSelected = Type == TEXT("mesh") || Type == TEXT("mdf2") || Type == TEXT("tex");
		TypeChoices.Add(Choice);
	}
	Status = Error.IsEmpty() ? NSLOCTEXT("RE2UE", "ExtractChoose", "Choose file types and archives, then preview the extraction.") : FText::FromString(Error);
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
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "ExtractFileTypes", "File types"))]
					+ SVerticalBox::Slot().FillHeight(1)[MakeChoices(TypeChoices)]
				]
				+ SHorizontalBox::Slot().FillWidth(2)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "ExtractArchives", "Archives (patches take priority)"))]
					+ SVerticalBox::Slot().FillHeight(1)[MakeChoices(PakChoices)]
				]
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
				SNew(SProgressBar)
				.Visibility_Lambda([this] { return Future.IsValid() ? EVisibility::Visible : EVisibility::Collapsed; })
				.Percent_Lambda([this]() -> TOptional<float>
				{
					return bExtracting && !Plan.Items.IsEmpty() ? TOptional<float>(float(Work->CompletedFiles.load()) / Plan.Items.Num()) : TOptional<float>();
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
			[
				SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return Status; })
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 8, 0, 0)
			[
				SNew(SHorizontalBox)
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
			[SNew(STextBlock).Text(Choice->Label)]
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
	TSet<FString> Types;
	for (const auto& Choice : TypeChoices)
	{
		if (Choice->bSelected)
		{
			Types.Add(Choice->Value);
		}
	}
	if (Paths.IsEmpty() || Types.IsEmpty())
	{
		Status = NSLOCTEXT("RE2UE", "ExtractNothingSelected", "Select at least one archive and file type.");
		return FReply::Handled();
	}
	InvalidatePreview();
	Work = MakeShared<FREPakWorkState>();
	bExtracting = false;
	Status = NSLOCTEXT("RE2UE", "ExtractReadingArchives", "Reading archive indexes and checking selected files…");
	Future = Async(EAsyncExecution::ThreadPool,
	    [Paths = MoveTemp(Paths), Types = MoveTemp(Types), Source = Library, Config = Binding, Filter = PathFilter, Keys = SelectedKeys, bSelectionOnly = bOnlySelected, State = Work]
	{
		FResult Result;
		FREPakSet Archives;
		if (!Archives.Open(Paths, Result.Error, State.Get()))
		{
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
			if (!Types.Contains(Entry->Type) || (!Filter.IsEmpty() && !Entry->Path.Contains(Filter)) || (bSelectionOnly && !Keys.Contains(Entry->Key)))
			{
				continue;
			}
			FString Path;
			if (!Source->SourcePath(*Entry, Config.Root, Config.Platform, Path, Result.Error))
			{
				return Result;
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
		if (!Result.Plan.MissingPaths.IsEmpty())
		{
			UE_LOG(LogRE2UE, Display, TEXT("PAK preview for %s: %d files found, %d missing; first missing path: %s"),
			    *Source->Id, Result.Plan.Items.Num(), Result.Plan.MissingPaths.Num(), *Result.Plan.MissingPaths[0]);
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
	if (!bExtracting && Work->bCancel.load())
	{
		Status = NSLOCTEXT("RE2UE", "ExtractionCancelled", "Extraction cancelled.");
	}
	else if (!Result.bSuccess)
	{
		Status = FText::FromString(Result.Error);
	}
	else if (bExtracting)
	{
		Status = FText::Format(NSLOCTEXT("RE2UE", "ExtractFinished", "Processed {0} files; skipped {1} existing files. {2} requested files were not found in the selected archives."),
		    FText::AsNumber(Work->CompletedFiles.load()),
		    FText::AsNumber(Work->SkippedFiles.load()),
		    FText::AsNumber(Plan.MissingPaths.Num()));
	}
	else
	{
		Plan = MoveTemp(Result.Plan);
		bPreviewReady = true;
		Status = FText::Format(NSLOCTEXT("RE2UE", "ExtractPreviewSummary", "{0} files, {1} unpacked. {2} requested files not found in the selected archives."),
		    FText::AsNumber(Plan.Items.Num()),
		    FText::AsMemory(Plan.TotalBytes),
		    FText::AsNumber(Plan.MissingPaths.Num()));
	}
	if (bExtracting)
	{
		OnExtracted.ExecuteIfBound();
	}
}
