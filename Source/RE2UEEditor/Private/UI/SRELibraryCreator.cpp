#include "SRELibraryCreator.h"
#include "Async/Async.h"
#include "DesktopPlatformModule.h"
#include "Engine/StaticMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "IDesktopPlatform.h"
#include "Import/REMeshBuilder.h"
#include "Library/RELibraryThumbnailWriter.h"
#include "Materials/Material.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/ObjectThumbnail.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ObjectTools.h"
#include "SPrimaryButton.h"
#include "Styling/AppStyle.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	FText SourceLabel(ERELibraryCreationSource Source)
	{
		return Source == ERELibraryCreationSource::NativesDirectory ? NSLOCTEXT("RE2UE", "CreatorDirectorySource", "Extracted natives directory")
		                                                            : NSLOCTEXT("RE2UE", "CreatorListSource", "RE asset list (.list)");
	}
} // namespace

// clang-format off
void SRELibraryCreator::Construct(const FArguments& Args)
{
	DestinationDirectory = Args._DestinationDirectory;
	Created = Args._OnCreated;
	SourceOptions.Add(MakeShared<ERELibraryCreationSource>(ERELibraryCreationSource::NativesDirectory));
	SourceOptions.Add(MakeShared<ERELibraryCreationSource>(ERELibraryCreationSource::ListFile));
	Status = NSLOCTEXT("RE2UE", "CreatorInitialStatus", "Choose a source and preview its index before creating a library.");

	ChildSlot
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Panel"))).Padding(16)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SVerticalBox).IsEnabled_Lambda([this] { return !IsBusy(); })
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
					[
						SNew(SBox).WidthOverride(135).HAlign(HAlign_Right)
						[
							SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CreatorLibraryName", "Library name"))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(SEditableTextBox).Text_Lambda([this] { return FText::FromString(Request.Name); })
						.OnTextChanged_Lambda([this](const FText& Text)
						{
							Request.Name = Text.ToString();
							InvalidatePreview();
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(16, 0)
					[
						SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CreatorGameID", "Game ID"))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SBox).WidthOverride(110)
						[
							SNew(SEditableTextBox).Text_Lambda([this] { return FText::FromString(Request.Game); })
							.HintText(NSLOCTEXT("RE2UE", "CreatorGameIDHint", "e.g. DD2"))
							.OnTextChanged_Lambda([this](const FText& Text)
							{
								Request.Game = Text.ToString();
								InvalidatePreview();
							})
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
					[
						SNew(SBox).WidthOverride(135).HAlign(HAlign_Right)
						[
							SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CreatorSourceType", "Source type"))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(SComboBox<TSharedPtr<ERELibraryCreationSource>>)
						.OptionsSource(&SourceOptions).InitiallySelectedItem(SourceOptions[0])
						.OnGenerateWidget_Lambda([](TSharedPtr<ERELibraryCreationSource> Source)
						{
							return SNew(STextBlock).Text(SourceLabel(*Source));
						})
						.OnSelectionChanged_Lambda([this](TSharedPtr<ERELibraryCreationSource> Source, ESelectInfo::Type)
						{
							Request.Source = *Source;
							Request.SourcePath.Reset();
							InvalidatePreview();
						})
						[
							SNew(STextBlock).Text_Lambda([this] { return SourceLabel(Request.Source); })
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
					[
						SNew(SBox).WidthOverride(135).HAlign(HAlign_Right)
						[
							SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CreatorSource", "Source"))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(SEditableTextBox).Text_Lambda([this] { return FText::FromString(Request.SourcePath); })
						.ToolTipText(NSLOCTEXT("RE2UE", "CreatorSourceTip", "Choose natives or its parent directory, or a list containing natives/<platform>/ paths. Lists index names without verifying local files."))
						.OnTextChanged_Lambda([this](const FText& Text)
						{
							Request.SourcePath = Text.ToString();
							InvalidatePreview();
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(5, 0, 0, 0)
					[
						SNew(SButton).ButtonStyle(FAppStyle::Get(), TEXT("SimpleButton"))
						.ToolTipText(NSLOCTEXT("RE2UE", "CreatorBrowseSource", "Choose source"))
						.OnClicked(this, &SRELibraryCreator::BrowseSource)
						[
							SNew(SImage).Image(FAppStyle::GetBrush(TEXT("Icons.FolderOpen")))
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
					[
						SNew(SBox).WidthOverride(135).HAlign(HAlign_Right)
						[
							SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CreatorThumbnailDirectory", "JP2 thumbnails"))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(SEditableTextBox).Text_Lambda([this] { return FText::FromString(Request.ThumbnailDirectory); })
						.HintText(NSLOCTEXT("RE2UE", "CreatorThumbnailHint", "Optional existing folder"))
						.ToolTipText(NSLOCTEXT("RE2UE", "CreatorThumbnailDirectoryTip", "Existing JP2 thumbnails use the RE Asset Library filename and path CRC32 convention. Generated thumbnails are also saved here."))
						.OnTextChanged_Lambda([this](const FText& Text)
						{
							Request.ThumbnailDirectory = Text.ToString();
							InvalidatePreview();
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(5, 0, 0, 0)
					[
						SNew(SButton).ButtonStyle(FAppStyle::Get(), TEXT("SimpleButton"))
						.ToolTipText(NSLOCTEXT("RE2UE", "CreatorBrowseThumbnails", "Choose thumbnail directory"))
						.OnClicked(this, &SRELibraryCreator::BrowseThumbnails)
						[
							SNew(SImage).Image(FAppStyle::GetBrush(TEXT("Icons.FolderOpen")))
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(151, 0, 0, 10)
				[
					SNew(SCheckBox).IsEnabled(this, &SRELibraryCreator::CanGenerateThumbnails)
					.IsChecked_Lambda([this] { return bGenerateThumbnails ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bGenerateThumbnails = State == ECheckBoxState::Checked; })
					.ToolTipText(NSLOCTEXT("RE2UE", "CreatorGenerateThumbnailsTip", "Requires a preview of one native platform and a thumbnail folder. Renders supported DD2 meshes using a neutral material; other mesh formats are reported as skipped. Existing JP2 files are preserved. Generated files remain in this folder if you cancel. No Unreal assets are saved."))
					[
						SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CreatorGenerateThumbnails", "Generate missing model thumbnails (supported DD2 meshes only)"))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(STextBlock).AutoWrapText(true).Text(this, &SRELibraryCreator::PreviewSummary)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 5)
			[
				SNew(SSearchBox).HintText(NSLOCTEXT("RE2UE", "CreatorSearchPreview", "Search preview paths"))
				.OnTextChanged_Lambda([this](const FText& Text)
				{
					Search = Text.ToString();
					RefreshEntries();
				})
			]
			+ SVerticalBox::Slot().FillHeight(1).MinHeight(120)
			[
				SAssignNew(EntryList, SListView<TSharedPtr<FREAssetEntry>>)
				.ListItemsSource(&VisibleEntries).OnGenerateRow(this, &SRELibraryCreator::MakeEntry)
				.SelectionMode(ESelectionMode::Single)
			]
			+ SVerticalBox::Slot().AutoHeight().MaxHeight(90).Padding(0, 5)
			[
				SAssignNew(ErrorList, SListView<TSharedPtr<FString>>).ListItemsSource(&ThumbnailErrors)
				.Visibility_Lambda([this] { return ThumbnailErrors.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
				.OnGenerateRow_Lambda([](TSharedPtr<FString> Error, const TSharedRef<STableViewBase>& Owner)
				{
					return SNew(STableRow<TSharedPtr<FString>>, Owner)
					[
						SNew(STextBlock).Text(FText::FromString(*Error)).ToolTipText(FText::FromString(*Error))
						.ColorAndOpacity(FStyleColors::Warning).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
					];
				})
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 6)
			[
				SNew(STextBlock).AutoWrapText(true).Text(this, &SRELibraryCreator::ProgressText)
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(SProgressBar)
				.Visibility_Lambda([this] { return IsBusy() ? EVisibility::Visible : EVisibility::Collapsed; })
				.Percent_Lambda([this]() -> TOptional<float>
				{
					if (Operation == EOperation::ReadMesh || Operation == EOperation::WriteThumbnail)
					{
						return float(ThumbnailIndex) / FMath::Max(1, ThumbnailEntries.Num());
					}
					if (Work && Work->Total.Load() > 0)
					{
						return FMath::Clamp(float(Work->Completed.Load()) / Work->Total.Load(), 0.f, 1.f);
					}
					return {};
				})
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SSeparator)
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 12, 0, 0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Text(NSLOCTEXT("RE2UE", "CreatorPreview", "Preview index"))
					.IsEnabled_Lambda([this] { return !IsBusy(); }).OnClicked(this, &SRELibraryCreator::StartPreview)
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)
				[
					SNew(SPrimaryButton).Text(NSLOCTEXT("RE2UE", "CreatorCreate", "Create and add to browser"))
					.IsEnabled_Lambda([this] { return bHasPreview && !IsBusy(); }).OnClicked(this, &SRELibraryCreator::StartCreation)
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton).Text(NSLOCTEXT("RE2UE", "Cancel", "Cancel"))
					.IsEnabled_Lambda([this] { return !IsBusy() || Work->CanCancel(); }).OnClicked(this, &SRELibraryCreator::Cancel)
				]
			]
		]
	];
}
// clang-format on

bool SRELibraryCreator::IsBusy() const
{
	return Operation != EOperation::Idle;
}

bool SRELibraryCreator::CanGenerateThumbnails() const
{
	return bHasPreview && Request.Source == ERELibraryCreationSource::NativesDirectory && Preview.NativePlatforms.Num() == 1 && !Request.ThumbnailDirectory.IsEmpty() && FApp::CanEverRender();
}

void SRELibraryCreator::InvalidatePreview()
{
	bHasPreview = false;
	bGenerateThumbnails = false;
	Preview = FRELibraryCreationPreview();
	ThumbnailErrors.Reset();
	if (ErrorList)
	{
		ErrorList->RequestListRefresh();
	}
	RefreshEntries();
	Status = NSLOCTEXT("RE2UE", "CreatorChangedStatus", "Preview the index to check the updated settings.");
}

void SRELibraryCreator::RefreshEntries()
{
	VisibleEntries.Reset();
	for (const TSharedPtr<FREAssetEntry>& Entry : Preview.Library.BrowseEntries)
	{
		if (Search.IsEmpty() || Entry->Path.Contains(Search))
		{
			VisibleEntries.Add(Entry);
		}
	}
	if (EntryList)
	{
		EntryList->RequestListRefresh();
	}
}

FText SRELibraryCreator::PreviewSummary() const
{
	if (!bHasPreview)
	{
		return NSLOCTEXT("RE2UE", "CreatorPreviewEmpty", "The preview will show versions, platforms, languages and browsable entries. File types: mesh, chain, chain2.");
	}
	TArray<FString> Versions;
	for (const TPair<FString, FString>& Pair : Preview.Library.Versions)
	{
		Versions.Add(Pair.Key + TEXT(" = ") + Pair.Value);
	}
	Versions.Sort();
	return FText::Format(NSLOCTEXT("RE2UE",
	                         "CreatorPreviewSummary",
	                         "{0} indexed entries / {1} browsable entries / {2} existing thumbnails\nVersions: {3}\nNative platforms: {4} | Languages: {5}\nIgnored files: {6} | Duplicate paths: {7}"),
	    FText::AsNumber(Preview.Library.Entries.Num()),
	    FText::AsNumber(Preview.Library.BrowseEntries.Num()),
	    FText::AsNumber(Preview.ThumbnailCount),
	    FText::FromString(FString::Join(Versions, TEXT(", "))),
	    FText::FromString(FString::Join(Preview.NativePlatforms, TEXT(", "))),
	    Preview.Languages.IsEmpty() ? NSLOCTEXT("RE2UE", "CreatorLanguageNeutral", "language-neutral") : FText::FromString(FString::Join(Preview.Languages, TEXT(", "))),
	    FText::AsNumber(Preview.SkippedFiles),
	    FText::AsNumber(Preview.DuplicateFiles));
}

FText SRELibraryCreator::ThumbnailSummary() const
{
	return FText::Format(NSLOCTEXT("RE2UE", "CreatorThumbnailSummary", "Thumbnails: {0} generated, {1} existing, {2} skipped (see details above)."),
	    FText::AsNumber(GeneratedThumbnails),
	    FText::AsNumber(ExistingThumbnails),
	    FText::AsNumber(ThumbnailErrors.Num()));
}

FText SRELibraryCreator::ProgressText() const
{
	if (!IsBusy())
	{
		return Status;
	}
	if (Work->bCancel.Load())
	{
		return NSLOCTEXT("RE2UE", "CreatorCancelling", "Cancelling…");
	}
	if (Operation == EOperation::ReadMesh || Operation == EOperation::WriteThumbnail)
	{
		return FText::Format(NSLOCTEXT("RE2UE", "CreatorRendering", "Model thumbnails: {0} / {1}\n{2}"), FText::AsNumber(ThumbnailIndex), FText::AsNumber(ThumbnailEntries.Num()), ThumbnailSummary());
	}
	return FText::Format(NSLOCTEXT("RE2UE", "CreatorWorking", "{0} ({1} processed)"),
	    Operation == EOperation::Preview ? NSLOCTEXT("RE2UE", "CreatorScanning", "Scanning and indexing source") : NSLOCTEXT("RE2UE", "CreatorPackaging", "Writing and validating library package"),
	    FText::AsNumber(Work->Completed.Load()));
}

FReply SRELibraryCreator::BrowseSource()
{
	IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
	if (!Desktop)
	{
		Status = NSLOCTEXT("RE2UE", "CreatorNoDesktopDialogs", "File dialogs are unavailable; enter the path directly.");
		return FReply::Handled();
	}
	const void* Parent = FSlateApplication::Get().FindBestParentWindowHandleForDialogs(SharedThis(this));
	FString Selected;
	bool bSelected = false;
	if (Request.Source == ERELibraryCreationSource::NativesDirectory)
	{
		bSelected = Desktop->OpenDirectoryDialog(Parent, NSLOCTEXT("RE2UE", "CreatorChooseNatives", "Choose natives or its parent directory").ToString(), Request.SourcePath, Selected);
	}
	else
	{
		TArray<FString> Files;
		bSelected = Desktop->OpenFileDialog(Parent,
		    NSLOCTEXT("RE2UE", "CreatorChooseList", "Choose asset list").ToString(),
		    FPaths::GetPath(Request.SourcePath),
		    FString(),
		    NSLOCTEXT("RE2UE", "CreatorListFilter", "Asset lists (*.list;*.txt)|*.list;*.txt|All files (*.*)|*.*").ToString(),
		    EFileDialogFlags::None,
		    Files);
		if (bSelected)
		{
			Selected = Files[0];
		}
	}
	if (bSelected)
	{
		Request.SourcePath = MoveTemp(Selected);
		InvalidatePreview();
	}
	return FReply::Handled();
}

FReply SRELibraryCreator::BrowseThumbnails()
{
	IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
	if (!Desktop)
	{
		Status = NSLOCTEXT("RE2UE", "CreatorNoDesktopDialogs", "File dialogs are unavailable; enter the path directly.");
		return FReply::Handled();
	}
	FString Selected;
	if (Desktop->OpenDirectoryDialog(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(SharedThis(this)),
	        NSLOCTEXT("RE2UE", "CreatorChooseThumbnailDirectory", "Choose JP2 thumbnail directory").ToString(),
	        Request.ThumbnailDirectory,
	        Selected))
	{
		Request.ThumbnailDirectory = MoveTemp(Selected);
		InvalidatePreview();
	}
	return FReply::Handled();
}

FReply SRELibraryCreator::StartPreview()
{
	InvalidatePreview();
	Operation = EOperation::Preview;
	Work = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
	Future = Async(EAsyncExecution::ThreadPool,
	    [Input = Request, Job = Work]
	{
		FResult Result;
		Result.bSucceeded = RE2UE::PreviewLibraryCreation(Input, Result.Preview, Result.Error, Job.Get());
		return Result;
	});
	return FReply::Handled();
}

FReply SRELibraryCreator::StartCreation()
{
	FString Filename = FPaths::MakeValidFileName(Request.Name.TrimStartAndEnd());
	if (Filename.IsEmpty())
	{
		Filename = Request.Game;
	}
	PackagePath = DestinationDirectory / (Filename + TEXT(".reassetlib"));
	if (IFileManager::Get().FileExists(*PackagePath))
	{
		Status = NSLOCTEXT("RE2UE", "CreatorPackageAlreadyExists", "A package with this library name already exists. Choose another name and preview again.");
		return FReply::Handled();
	}
	Work = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
	ThumbnailIndex = GeneratedThumbnails = ExistingThumbnails = 0;
	ThumbnailErrors.Reset();
	ErrorList->RequestListRefresh();
	ThumbnailEntries.Reset();
	if (bGenerateThumbnails)
	{
		TSet<FString> ThumbnailNames;
		for (const TSharedPtr<FREAssetEntry>& Entry : Preview.Library.BrowseEntries)
		{
			if (Entry->Type == TEXT("mesh"))
			{
				const FString Name = Preview.Library.ThumbnailMember(*Entry);
				if (!ThumbnailNames.Contains(Name))
				{
					ThumbnailNames.Add(Name);
					ThumbnailEntries.Add(Entry);
				}
			}
		}
		StartNextThumbnail();
	}
	else
	{
		StartPackage();
	}
	return FReply::Handled();
}

void SRELibraryCreator::StartPackage()
{
	Operation = EOperation::Package;
	Future = Async(EAsyncExecution::ThreadPool,
	    [Input = Request, Index = Preview, Output = PackagePath, Job = Work]
	{
		FResult Result;
		Result.bSucceeded = RE2UE::CreateLibraryPackage(Input, Index, Output, Result.Error, Job.Get());
		return Result;
	});
}

void SRELibraryCreator::RecordThumbnailError(const FString& Error)
{
	ThumbnailErrors.Add(
	    MakeShared<FString>(FText::Format(NSLOCTEXT("RE2UE", "CreatorThumbnailFailure", "{0}: {1}"), FText::FromString(ThumbnailEntries[ThumbnailIndex]->Path), FText::FromString(Error)).ToString()));
	ErrorList->RequestListRefresh();
}

void SRELibraryCreator::StartNextThumbnail()
{
	if (Work->bCancel.Load())
	{
		Operation = EOperation::Idle;
		Status = FText::Format(NSLOCTEXT("RE2UE", "CreatorThumbnailCancelled", "Cancelled. {0}"), ThumbnailSummary());
		return;
	}
	FString Root = FPaths::ConvertRelativePathToFull(Request.SourcePath);
	FPaths::NormalizeDirectoryName(Root);
	if (FPaths::GetCleanFilename(Root).Equals(TEXT("natives"), ESearchCase::IgnoreCase))
	{
		Root = FPaths::GetPath(Root);
	}
	while (ThumbnailIndex < ThumbnailEntries.Num())
	{
		const FREAssetEntry& Entry = *ThumbnailEntries[ThumbnailIndex];
		ThumbnailPath = Request.ThumbnailDirectory / FPaths::GetCleanFilename(Preview.Library.ThumbnailMember(Entry));
		if (IFileManager::Get().FileExists(*ThumbnailPath))
		{
			++ExistingThumbnails;
			++ThumbnailIndex;
			continue;
		}
		FString Error;
		if (!Preview.Library.SourcePath(Entry, Root, Preview.NativePlatforms[0], MeshSource, Error))
		{
			RecordThumbnailError(Error);
			++ThumbnailIndex;
			continue;
		}
		Operation = EOperation::ReadMesh;
		Future = Async(EAsyncExecution::ThreadPool,
		    [Source = MeshSource, Job = Work]
		{
			FResult Result;
			TArray<uint8> Bytes;
			if (Job->CheckCancelled(Result.Error))
			{
				return Result;
			}
			if (!FFileHelper::LoadFileToArray(Bytes, *Source))
			{
				Result.Error = NSLOCTEXT("RE2UE", "CreatorUnreadableMesh", "Cannot read model file").ToString();
				return Result;
			}
			Result.bSucceeded = RE2UE::ReadMesh(Bytes, Source, Result.Mesh, Result.Error);
			return Result;
		});
		return;
	}
	StartPackage();
}

void SRELibraryCreator::RenderThumbnail(FREMesh&& Mesh)
{
	TStrongObjectPtr<UStaticMesh> Asset(NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient));
	TArray<UMaterialInterface*> Materials;
	Materials.Init(UMaterial::GetDefaultMaterial(MD_Surface), Mesh.Materials.Num());
	FString Error;
	if (!RE2UE::BuildStatic(Asset.Get(), Mesh, Materials, MeshSource, Error))
	{
		RecordThumbnailError(Error);
		++ThumbnailIndex;
		StartNextThumbnail();
		return;
	}
	FObjectThumbnail Thumbnail;
	ThumbnailTools::RenderThumbnail(Asset.Get(), 256, 256, ThumbnailTools::EThumbnailTextureFlushMode::AlwaysFlush, nullptr, &Thumbnail);
	const int32 Width = Thumbnail.GetImageWidth();
	const int32 Height = Thumbnail.GetImageHeight();
	TArray<uint8> Pixels = Thumbnail.GetUncompressedImageData();
	if (Width <= 0 || Height <= 0 || Pixels.Num() != int64(Width) * Height * 4)
	{
		RecordThumbnailError(NSLOCTEXT("RE2UE", "CreatorEmptyRender", "The editor did not return a rendered thumbnail").ToString());
		++ThumbnailIndex;
		StartNextThumbnail();
		return;
	}
	Operation = EOperation::WriteThumbnail;
	Future = Async(EAsyncExecution::ThreadPool,
	    [Pixels = MoveTemp(Pixels), Width, Height, Output = ThumbnailPath, Job = Work]() mutable
	{
		FResult Result;
		TArray<uint8> Encoded;
		if (Job->CheckCancelled(Result.Error) || !RE2UE::EncodeLibraryThumbnail(FImageView(Pixels.GetData(), Width, Height, 1, ERawImageFormat::BGRA8, EGammaSpace::sRGB), Encoded, Result.Error) ||
		    Job->CheckCancelled(Result.Error))
		{
			return Result;
		}
		const FString Temporary = Output + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".pending");
		ON_SCOPE_EXIT
		{
			IFileManager::Get().Delete(*Temporary, false, true);
		};
		if (!FFileHelper::SaveArrayToFile(Encoded, *Temporary, &IFileManager::Get(), FILEWRITE_NoReplaceExisting))
		{
			Result.Error = FText::Format(NSLOCTEXT("RE2UE", "CreatorCannotWriteThumbnailTemporary", "Cannot write thumbnail temporary file: {0}"), FText::FromString(Temporary)).ToString();
			return Result;
		}
		if (Job->CheckCancelled(Result.Error))
		{
			return Result;
		}
		Result.bSucceeded = IFileManager::Get().Move(*Output, *Temporary, false, false, false, true);
		if (!Result.bSucceeded)
		{
			Result.Error = FText::Format(NSLOCTEXT("RE2UE", "CreatorCannotWriteThumbnail", "Cannot write thumbnail (existing files are not replaced): {0}"), FText::FromString(Output)).ToString();
		}
		return Result;
	});
}

FReply SRELibraryCreator::Cancel()
{
	if (IsBusy())
	{
		Work->bCancel = true;
	}
	else
	{
		const TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(SharedThis(this));
		if (Window)
		{
			Window->RequestDestroyWindow();
		}
	}
	return FReply::Handled();
}

void SRELibraryCreator::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
	SCompoundWidget::Tick(Geometry, Time, DeltaTime);
	const TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(SharedThis(this));
	if (Window && !bWindowHooked)
	{
		Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride::CreateSPLambda(this,
		    [this](const TSharedRef<SWindow>& Closing)
		{
			if (IsBusy())
			{
				bCloseRequested = true;
				Work->bCancel = true;
			}
			else
			{
				Closing->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());
				Closing->RequestDestroyWindow();
			}
		}));
		bWindowHooked = true;
	}
	if (IsBusy() && Future.IsReady())
	{
		FResult Result = Future.Get();
		const EOperation FinishedOperation = Operation;
		Operation = EOperation::Idle;
		if (FinishedOperation == EOperation::Preview)
		{
			if (Result.bSucceeded && !Work->bCancel.Load())
			{
				Preview = MoveTemp(Result.Preview);
				bHasPreview = true;
				RefreshEntries();
				Status = NSLOCTEXT("RE2UE", "CreatorPreviewReady", "Preview ready. Review the entries, then create the package.");
			}
			else
			{
				Status = Work->bCancel.Load() ? NSLOCTEXT("RE2UE", "CreatorPreviewCancelled", "Preview cancelled.") : FText::FromString(Result.Error);
			}
		}
		else if (FinishedOperation == EOperation::Package)
		{
			if (Result.bSucceeded)
			{
				Status = bGenerateThumbnails ? FText::Format(NSLOCTEXT("RE2UE", "CreatorCreatedWithThumbnails", "Created: {0}\n{1}"), FText::FromString(PackagePath), ThumbnailSummary())
				                             : FText::Format(NSLOCTEXT("RE2UE", "CreatorCreated", "Created: {0}"), FText::FromString(PackagePath));
				Created.ExecuteIfBound(PackagePath);
			}
			else
			{
				Status = FText::FromString(Result.Error);
			}
		}
		else if (Work->bCancel.Load())
		{
			if (FinishedOperation == EOperation::WriteThumbnail && Result.bSucceeded)
			{
				++GeneratedThumbnails;
			}
			Status = FText::Format(NSLOCTEXT("RE2UE", "CreatorThumbnailCancelled", "Cancelled. {0}"), ThumbnailSummary());
		}
		else if (!Result.bSucceeded)
		{
			RecordThumbnailError(Result.Error);
			++ThumbnailIndex;
			StartNextThumbnail();
		}
		else if (FinishedOperation == EOperation::ReadMesh)
		{
			RenderThumbnail(MoveTemp(Result.Mesh));
		}
		else
		{
			++GeneratedThumbnails;
			++ThumbnailIndex;
			StartNextThumbnail();
		}
	}
	if (bCloseRequested && !IsBusy() && Window)
	{
		Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());
		Window->RequestDestroyWindow();
	}
}

// clang-format off
TSharedRef<ITableRow> SRELibraryCreator::MakeEntry(TSharedPtr<FREAssetEntry> Entry, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(STableRow<TSharedPtr<FREAssetEntry>>, Owner).Padding(FMargin(4, 2))
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1)
		[
			SNew(STextBlock).Text(FText::FromString(Entry->Path)).ToolTipText(FText::FromString(Entry->Path))
			.OverflowPolicy(ETextOverflowPolicy::Ellipsis)
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(10, 0)
		[
			SNew(STextBlock).Text(FText::FromString(Entry->Type)).ColorAndOpacity(FSlateColor::UseSubduedForeground())
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(STextBlock).Text(FText::FromString(Entry->Platform + TEXT(" ") + Entry->Language))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		]
	];
}
// clang-format on

SRELibraryCreator::~SRELibraryCreator()
{
	if (Work)
	{
		Work->bCancel = true;
	}
	if (Future.IsValid())
	{
		Future.Wait();
	}
}
