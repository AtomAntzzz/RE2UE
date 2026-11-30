#include "SRELibraryCreator.h"
#include "RE2UELog.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "DesktopPlatformModule.h"
#include "Engine/StaticMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "FileUtilities/ZipArchiveReader.h"
#include "HAL/PlatformProcess.h"
#include "Library/RELibraryIO.h"
#include "Library/RELibraryWorkspace.h"
#include "IDesktopPlatform.h"
#include "Import/REMeshBuilder.h"
#include "Import/REAssetBuilder.h"
#include "Operations/REMaterialResolver.h"
#include "Library/RELibraryThumbnailScene.h"
#include "Library/RELibraryThumbnailWriter.h"
#include "Library/RESourceThumbnail.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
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
	bool WriteThumbnailFile(const TArray<uint8>& Data, const FString& Output, FRELibraryWork& Work, FString& Error, bool bReplaceExisting = false)
	{
		const FString Temporary = Output + TEXT(".") + FGuid::NewGuid().ToString(EGuidFormats::Digits) + TEXT(".pending");
		ON_SCOPE_EXIT
		{
			IFileManager::Get().Delete(*Temporary, false, true);
		};
		if (!FFileHelper::SaveArrayToFile(Data, *Temporary, &IFileManager::Get(), FILEWRITE_NoReplaceExisting))
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "CreatorCannotWriteThumbnailTemporary", "Cannot write thumbnail temporary file: {0}"), FText::FromString(Temporary)).ToString();
			return false;
		}
		if (Work.CheckCancelled(Error))
		{
			return false;
		}
		const bool bWritten = IFileManager::Get().Move(*Output, *Temporary, bReplaceExisting, false, false, true);
		if (!bWritten)
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "CreatorCannotWriteThumbnail", "Cannot write thumbnail (existing files are not replaced): {0}"), FText::FromString(Output)).ToString();
		}
		return bWritten;
	}
	bool IsThumbnailType(const FString& Type)
	{
		return Type == TEXT("mesh") || Type == TEXT("stmesh") || Type == TEXT("strands") || Type == TEXT("scn") ||
		    Type == TEXT("mot") || Type == TEXT("motlist") || Type == TEXT("motbank") || Type == TEXT("mov");
	}

	bool SaveThumbnailPixels(TArray<FColor>& Pixels, const FString& Output, FRELibraryWork& Work, FString& Error, bool bReplaceExisting = false)
	{
		TArray<uint8> Encoded;
		const FImageView Image(Pixels.GetData(), FRELibraryThumbnailScene::Size, FRELibraryThumbnailScene::Size, 1, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		return !Work.CheckCancelled(Error) && RE2UE::EncodeLibraryThumbnail(Image, Encoded, Error) && !Work.CheckCancelled(Error)
		    && WriteThumbnailFile(Encoded, Output, Work, Error, bReplaceExisting);
	}
} // namespace

bool SRELibraryCreator::IsSupportedThumbnailType(const FString& Type)
{
	return IsThumbnailType(Type);
}

// clang-format off
void SRELibraryCreator::Construct(const FArguments& Args)
{
	DestinationDirectory = Args._DestinationDirectory;
	Created = Args._OnCreated;
	Request.Game = TEXT("DMC5");
	Request.Name = TEXT("RE Assets - DMC5");
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("DMC5"), NSLOCTEXT("RE2UE", "CreatorGameDMC5", "Devil May Cry 5") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("RE2"), NSLOCTEXT("RE2UE", "CreatorGameRE2", "Resident Evil 2") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("RE3"), NSLOCTEXT("RE2UE", "CreatorGameRE3", "Resident Evil 3") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("RE8"), NSLOCTEXT("RE2UE", "CreatorGameRE8", "Resident Evil 8") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("RE2RT"), NSLOCTEXT("RE2UE", "CreatorGameRE2RT", "Resident Evil 2 Ray Tracing") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("RE3RT"), NSLOCTEXT("RE2UE", "CreatorGameRE3RT", "Resident Evil 3 Ray Tracing") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("RE7RT"), NSLOCTEXT("RE2UE", "CreatorGameRE7RT", "Resident Evil 7 Ray Tracing") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("MHRSB"), NSLOCTEXT("RE2UE", "CreatorGameMHRSB", "Monster Hunter Rise") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("SF6"), NSLOCTEXT("RE2UE", "CreatorGameSF6", "Street Fighter 6") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("RE4"), NSLOCTEXT("RE2UE", "CreatorGameRE4", "Resident Evil 4") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("DD2"), NSLOCTEXT("RE2UE", "CreatorGameDD2", "Dragon's Dogma 2") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("KG"), NSLOCTEXT("RE2UE", "CreatorGameKG", "Kunitsu-Gami") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("DR"), NSLOCTEXT("RE2UE", "CreatorGameDR", "Dead Rising") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("ONI2"), NSLOCTEXT("RE2UE", "CreatorGameONI2", "Onimusha 2") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("ONIMUSHA"), NSLOCTEXT("RE2UE", "CreatorGameONIMUSHA", "Onimusha: Way of the Sword") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("PRAGMATA"), NSLOCTEXT("RE2UE", "CreatorGamePRAG", "Pragmata") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("MHWILDS"), NSLOCTEXT("RE2UE", "CreatorGameMHWILDS", "Monster Hunter Wilds") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("MHS3"), NSLOCTEXT("RE2UE", "CreatorGameMHS3", "Monster Hunter Stories 3") }));
	GameOptions.Add(MakeShared<FGameOption>(FGameOption{TEXT("RE9"), NSLOCTEXT("RE2UE", "CreatorGameRE9", "Resident Evil 9") }));

	SourceOptions.Add(MakeShared<ERELibraryCreationSource>(ERELibraryCreationSource::ListFile));
	SourceOptions.Add(MakeShared<ERELibraryCreationSource>(ERELibraryCreationSource::NativesDirectory));
	Status = NSLOCTEXT("RE2UE", "CreatorInitialStatus", "Choose a source and preview its index before creating a library.");
	MaintenanceLibrary = Args._MaintenanceLibrary;
	ThumbnailsUpdated = Args._OnThumbnailsUpdated;
	SourceRootChanged = Args._OnSourceRootChanged;
	NativePlatform = Args._NativePlatform;
	if (MaintenanceLibrary)
	{
		Preview.Library = *MaintenanceLibrary;
		Request.Game = MaintenanceLibrary->Game;
		Request.Source = ERELibraryCreationSource::NativesDirectory;
		Request.SourcePath = Args._MeshSourceRoot;
		Request.ThumbnailDirectory = Args._ThumbnailDirectory;
		bHasPreview = bGenerateThumbnails = true;
		RefreshNativePlatforms();
		RefreshEntries();
		Status = NSLOCTEXT("RE2UE", "CreatorMaintainThumbnails", "Generate missing thumbnails for models, scenes, animations, and videos. Existing files are preserved.");
	}

	TSharedRef<SVerticalBox> Body = SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(SVerticalBox).IsEnabled_Lambda([this] { return !IsBusy(); })
				.Visibility(MaintenanceLibrary ? EVisibility::Collapsed : EVisibility::Visible)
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
						SNew(SBox).WidthOverride(240)
						[
							SNew(SComboBox<TSharedPtr<FGameOption>>).OptionsSource(&GameOptions).InitiallySelectedItem(GameOptions[0])
							.OnGenerateWidget_Lambda([](TSharedPtr<FGameOption> Game) { return SNew(STextBlock).Text(Game->Name); })
							.OnSelectionChanged_Lambda([this](TSharedPtr<FGameOption> Game, ESelectInfo::Type)
							{
								if (Request.Name == TEXT("RE Assets - ") + Request.Game) { Request.Name = TEXT("RE Assets - ") + Game->Id; }
								Request.Game = Game->Id;
								InvalidatePreview();
							})
							[
								SNew(STextBlock).Text_Lambda([this]
								{
									for (const TSharedPtr<FGameOption>& Game : GameOptions) { if (Game->Id == Request.Game) { return Game->Name; } }
									return FText::FromString(Request.Game);
								})
							]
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
							Request.SourcePath = Text.ToString().TrimStartAndEnd().TrimQuotes();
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
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0, 0, 0, 10)
				[
					SNew(SButton).Text(NSLOCTEXT("RE2UE", "CreatorDownloadLists", "Download List Files"))
					.OnClicked_Lambda([] { FPlatformProcess::LaunchURL(TEXT("https://github.com/Ekey/REE.PAK.Tool/tree/main/Projects"), nullptr, nullptr); return FReply::Handled(); })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 0, 16, 0)
					[
						SNew(SBox).WidthOverride(135).HAlign(HAlign_Right)
						[
							SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CreatorFileTypes", "Package file types"))
						]
					]
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(SEditableTextBox).Text_Lambda([this] { return FText::FromString(FString::Join(Request.FileTypeWhiteList, TEXT(", "))); })
						.ToolTipText(NSLOCTEXT("RE2UE", "CreatorFileTypesTip", "Comma-separated extensions for the package preview. An empty list includes all types. The installed browser uses the project setting. All types stay indexed for dependencies."))
						.OnTextCommitted_Lambda([this](const FText& Text, ETextCommit::Type)
						{
							TArray<FString> Types;
							Text.ToString().ParseIntoArray(Types, TEXT(","), true);
							Request.FileTypeWhiteList.Reset();
							for (FString Type : Types) { Type.TrimStartAndEndInline(); if (!Type.IsEmpty()) { Request.FileTypeWhiteList.AddUnique(Type.ToLower()); } }
							InvalidatePreview();
						})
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
					.ToolTipText(NSLOCTEXT("RE2UE", "CreatorGenerateThumbnailsTip", "Requires a preview of one native platform and a thumbnail folder. Generates previews from supported source assets; other mesh formats are reported as skipped. Existing JP2 files are preserved. Generated files remain in this folder if you cancel. No Unreal assets are saved."))
					[
						SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CreatorGenerateThumbnails", "Generate missing asset thumbnails"))
					]
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
			[
				SNew(SVerticalBox).Visibility(MaintenanceLibrary ? EVisibility::Visible : EVisibility::Collapsed)
				.IsEnabled_Lambda([this] { return !IsBusy(); })
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
				[
					SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "CreatorMaintenanceSource", "Extracted natives directory (used to generate thumbnails)"))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1)
					[
						SNew(SEditableTextBox).Text_Lambda([this] { return FText::FromString(Request.SourcePath); })
						.OnTextChanged_Lambda([this](const FText& Text) { Request.SourcePath = Text.ToString().TrimStartAndEnd().TrimQuotes(); })
						.OnTextCommitted_Lambda([this](const FText&, ETextCommit::Type) { RefreshNativePlatforms(); NotifySourceRootChanged(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)
					[
						SNew(SBox).WidthOverride(150)
						[
							SAssignNew(NativePlatformCombo, SComboBox<TSharedPtr<FString>>).OptionsSource(&NativePlatformOptions)
							.OnGenerateWidget_Lambda([](TSharedPtr<FString> Platform) { return SNew(STextBlock).Text(FText::FromString(*Platform)); })
							.OnSelectionChanged_Lambda([this](TSharedPtr<FString> Platform, ESelectInfo::Type)
							{
								if (Platform) { NativePlatform = *Platform; Preview.NativePlatforms = {NativePlatform}; }
							})
							[
								SNew(STextBlock).Text_Lambda([this] { return NativePlatform.IsEmpty() ? NSLOCTEXT("RE2UE", "CreatorChooseNativePlatform", "Choose Platform") : FText::FromString(NativePlatform); })
							]
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0, 0, 0)
					[
						SNew(SButton).Text(NSLOCTEXT("RE2UE", "CreatorChooseSource", "Browse…"))
						.ToolTipText(NSLOCTEXT("RE2UE", "CreatorChooseSourceTip", "Choose the extracted natives directory or its parent to generate asset thumbnails."))
						.OnClicked(this, &SRELibraryCreator::BrowseSource)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0, 5, 0, 0)
				[
					SNew(STextBlock).AutoWrapText(true)
					.Visibility_Lambda([this] { return NativePlatform.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
					.Text_Lambda([this] { return NativePlatformOptions.IsEmpty()
						? NSLOCTEXT("RE2UE", "CreatorNoNativePlatforms", "Choose a natives directory (or its parent) containing a platform folder such as stm.")
						: NSLOCTEXT("RE2UE", "CreatorMultipleNativePlatforms", "Several native platforms were found. Choose the platform containing the models to render."); })
				]
			]
			+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
			[
				SNew(STextBlock).AutoWrapText(true).Text(this, &SRELibraryCreator::PreviewSummary)
			];
	if (!MaintenanceLibrary)
	{
		Body->AddSlot().AutoHeight().Padding(0, 0, 0, 5)
		[
			SNew(SSearchBox).HintText(NSLOCTEXT("RE2UE", "CreatorSearchPreview", "Search preview paths"))
			.OnTextChanged_Lambda([this](const FText& Text)
			{
				Search = Text.ToString();
				RefreshEntries();
			})
		];
		Body->AddSlot().FillHeight(1).MinHeight(120)
		[
			SAssignNew(EntryList, SListView<TSharedPtr<FREAssetEntry>>)
			.ListItemsSource(&VisibleEntries).OnGenerateRow(this, &SRELibraryCreator::MakeEntry)
			.SelectionMode(ESelectionMode::Single)
		];
	}
	Body->AddSlot().AutoHeight().Padding(0, 6)
	[
		SNew(STextBlock).AutoWrapText(true).Text(this, &SRELibraryCreator::ProgressText)
	];
	Body->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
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
	];
	Body->AddSlot().AutoHeight()
	[
		SNew(SSeparator)
	];
	Body->AddSlot().AutoHeight().Padding(0, 12, 0, 0)
	[
		SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), TEXT("SimpleButton"))
			.Visibility(MaintenanceLibrary ? EVisibility::Visible : EVisibility::Collapsed)
			.IsEnabled_Lambda([this] { return !IsBusy(); })
			.Text(NSLOCTEXT("RE2UE", "CreatorImportJp2Folder", "Import JP2 Folder…"))
			.ToolTipText(NSLOCTEXT("RE2UE", "CreatorImportThumbnailsTip", "Choose a folder of JP2 thumbnails. Copy matching images into the library workspace and keep existing thumbnails."))
			.OnClicked(this, &SRELibraryCreator::BrowseThumbnailImport)
		]
		+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(4, 0, 0, 0)
		[
			SNew(SButton).ButtonStyle(FAppStyle::Get(), TEXT("SimpleButton"))
			.Visibility_Lambda([this] { return ThumbnailErrors.IsEmpty() && SourceWarnings.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			.Text(NSLOCTEXT("RE2UE", "OpenOutputLog", "Open Output Log"))
			.OnClicked_Lambda([] { FGlobalTabmanager::Get()->TryInvokeTab(FName(TEXT("OutputLog"))); return FReply::Handled(); })
		]
		+ SHorizontalBox::Slot().FillWidth(1)
		[
			SNullWidget::NullWidget
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SButton).Text(NSLOCTEXT("RE2UE", "CreatorPreview", "Preview Index"))
			.Visibility(MaintenanceLibrary ? EVisibility::Collapsed : EVisibility::Visible)
			.IsEnabled_Lambda([this] { return !IsBusy(); }).OnClicked(this, &SRELibraryCreator::StartPreview)
		]
		+ SHorizontalBox::Slot().AutoWidth().Padding(8, 0)
		[
			SNew(SPrimaryButton).Text(MaintenanceLibrary ? NSLOCTEXT("RE2UE", "CreatorRenderMissing", "Generate Missing") : NSLOCTEXT("RE2UE", "CreatorCreate", "Create Library"))
			.ToolTipText(MaintenanceLibrary ? NSLOCTEXT("RE2UE", "CreatorRenderMissingTip", "Generate missing model, scene, animation, and video thumbnails in this library.") : NSLOCTEXT("RE2UE", "CreatorCreateTip", "Create an editable asset library from the previewed index."))
			.IsEnabled_Lambda([this] { return !IsBusy() && (MaintenanceLibrary ? CanGenerateThumbnails() : bHasPreview); }).OnClicked(this, &SRELibraryCreator::StartCreation)
		]
		+ SHorizontalBox::Slot().AutoWidth()
		[
			SNew(SButton).Text_Lambda([this] { return IsBusy() ? NSLOCTEXT("RE2UE", "Cancel", "Cancel") : NSLOCTEXT("RE2UE", "Close", "Close"); })
			.IsEnabled_Lambda([this] { return !IsBusy() || Work->CanCancel(); }).OnClicked(this, &SRELibraryCreator::Cancel)
		]
	];

	ChildSlot
	[
		SNew(SBorder).BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Panel"))).Padding(16)
		[
			SNew(SBox).MinDesiredWidth(MaintenanceLibrary ? 620.f : 0.f)
			[
				Body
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
	return bHasPreview && !Request.SourcePath.IsEmpty() && Request.Source == ERELibraryCreationSource::NativesDirectory && Preview.NativePlatforms.Num() == 1 &&
	       !Request.ThumbnailDirectory.IsEmpty() && FApp::CanEverRender();
}

void SRELibraryCreator::RefreshNativePlatforms()
{
	FString Root = Request.SourcePath;
	FPaths::NormalizeDirectoryName(Root);
	if (!FPaths::GetCleanFilename(Root).Equals(TEXT("natives"), ESearchCase::IgnoreCase))
	{
		Root /= TEXT("natives");
	}
	TArray<FString> Platforms;
	if (!Request.SourcePath.IsEmpty())
	{
		IFileManager::Get().FindFiles(Platforms, *(Root / TEXT("*")), false, true);
	}
	Platforms.Sort();
	NativePlatformOptions.Reset();
	for (const FString& Platform : Platforms)
	{
		NativePlatformOptions.Add(MakeShared<FString>(Platform));
	}
	if (!Platforms.Contains(NativePlatform))
	{
		NativePlatform = Platforms.Num() == 1 ? Platforms[0] : FString();
	}
	Preview.NativePlatforms.Reset();
	if (!NativePlatform.IsEmpty())
	{
		Preview.NativePlatforms.Add(NativePlatform);
	}
	if (NativePlatformCombo)
	{
		NativePlatformCombo->RefreshOptions();
	}
}

void SRELibraryCreator::NotifySourceRootChanged()
{
	if (!MaintenanceLibrary || !SourceRootChanged.IsBound() || Request.SourcePath.IsEmpty())
	{
		return;
	}
	FString Root = FPaths::ConvertRelativePathToFull(Request.SourcePath);
	FPaths::NormalizeDirectoryName(Root);
	if (FPaths::GetCleanFilename(Root).Equals(TEXT("natives"), ESearchCase::IgnoreCase))
	{
		Root = FPaths::GetPath(Root);
	}
	if (IFileManager::Get().DirectoryExists(*Root))
	{
		SourceRootChanged.Execute(Root);
	}
}

void SRELibraryCreator::InvalidatePreview()
{
	bHasPreview = false;
	bGenerateThumbnails = false;
	Preview = FRELibraryCreationPreview();
	ThumbnailErrors.Reset();
	SourceWarnings.Reset();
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
	if (MaintenanceLibrary)
	{
		return FText::Format(NSLOCTEXT("RE2UE", "CreatorMaintenanceSummary", "{0}: {1} indexed entries. Imported and generated thumbnails are saved to this library's editable folder."),
		    FText::FromString(Request.Game),
		    FText::AsNumber(Preview.Library.Entries.Num()));
	}
	if (!bHasPreview)
	{
		return NSLOCTEXT("RE2UE", "CreatorPreviewEmpty", "The preview shows versions, platforms, languages and the selected browsable file types.");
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
	if (ThumbnailErrors.IsEmpty())
	{
		return FText::Format(NSLOCTEXT("RE2UE", "CreatorThumbnailSummaryClean", "Thumbnails: {0} generated, {1} existing."),
		    FText::AsNumber(GeneratedThumbnails),
		    FText::AsNumber(ExistingThumbnails));
	}
	return FText::Format(NSLOCTEXT("RE2UE", "CreatorThumbnailSummaryLog", "Thumbnails: {0} generated, {1} existing, {2} skipped (see Output Log)."),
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
		return FText::Format(NSLOCTEXT("RE2UE", "CreatorRendering", "Asset thumbnails: {0} / {1}\n{2}"), FText::AsNumber(ThumbnailIndex), FText::AsNumber(ThumbnailEntries.Num()), ThumbnailSummary());
	}
	return FText::Format(NSLOCTEXT("RE2UE", "CreatorWorking", "{0} ({1} processed)"),
	    Operation == EOperation::Preview            ? NSLOCTEXT("RE2UE", "CreatorScanning", "Scanning and indexing source")
	    : Operation == EOperation::ImportThumbnails ? NSLOCTEXT("RE2UE", "CreatorImportingThumbnails", "Importing existing thumbnails")
	                                                : NSLOCTEXT("RE2UE", "CreatorPackaging", "Creating the editable library"),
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
		bSelected = Desktop->OpenDirectoryDialog(Parent, NSLOCTEXT("RE2UE", "CreatorChooseNatives", "Choose Natives or Its Parent Directory").ToString(), Request.SourcePath, Selected);
	}
	else
	{
		TArray<FString> Files;
		bSelected = Desktop->OpenFileDialog(Parent,
		    NSLOCTEXT("RE2UE", "CreatorChooseList", "Choose Asset List").ToString(),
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
		if (MaintenanceLibrary)
		{
			RefreshNativePlatforms();
			NotifySourceRootChanged();
		}
		else
		{
			InvalidatePreview();
		}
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
	        NSLOCTEXT("RE2UE", "CreatorChooseThumbnailDirectory", "Choose JP2 Thumbnail Directory").ToString(),
	        Request.ThumbnailDirectory,
	        Selected))
	{
		Request.ThumbnailDirectory = MoveTemp(Selected);
		InvalidatePreview();
	}
	return FReply::Handled();
}

FReply SRELibraryCreator::BrowseThumbnailImport()
{
	IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
	if (!Desktop)
	{
		Status = NSLOCTEXT("RE2UE", "CreatorImportNoDialog", "Folder selection is unavailable.");
		return FReply::Handled();
	}
	FString Directory;
	if (Desktop->OpenDirectoryDialog(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(SharedThis(this)),
	        NSLOCTEXT("RE2UE", "CreatorImportFolder", "Choose Existing JP2 Thumbnails").ToString(),
	        FString(),
	        Directory))
	{
		StartThumbnailImport(Directory);
	}
	return FReply::Handled();
}

void SRELibraryCreator::StartThumbnailImport(const FString& Directory)
{
	if (!IFileManager::Get().MakeDirectory(*Request.ThumbnailDirectory, true))
	{
		Status = NSLOCTEXT("RE2UE", "CreatorThumbnailFolderFailed", "Cannot create the thumbnail output folder.");
		return;
	}
	SourceWarnings.Reset();
	Operation = EOperation::ImportThumbnails;
	Work = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
	Future = Async(EAsyncExecution::ThreadPool,
	    [Library = Preview.Library, Directory, Destination = Request.ThumbnailDirectory, Job = Work]
	{
		FResult Result;
		Job->Phase = ERELibraryPhase::Copying;
		Job->Total = Library.Entries.Num();
		TSet<FString> Names;
		for (const TSharedPtr<FREAssetEntry>& Entry : Library.Entries)
		{
			if (Job->CheckCancelled(Result.Error))
			{
				return Result;
			}
			++Job->Completed;
			const FString Name = FPaths::GetCleanFilename(Library.ThumbnailMember(*Entry));
			if (Names.Contains(Name))
			{
				continue;
			}
			Names.Add(Name);
			const FString Source = Directory / Name;
			const FString Output = Destination / Name;
			if (!IFileManager::Get().FileExists(*Source) || IFileManager::Get().FileExists(*Output))
			{
				continue;
			}
			TArray<uint8> Data;
			FImage Image;
			FString Error;
			if (!FFileHelper::LoadFileToArray(Data, *Source) || !RE2UE::DecodeThumbnail(Data, Image, Error))
			{
				Result.Warnings.Add(FText::Format(NSLOCTEXT("RE2UE", "CreatorInvalidImportedThumbnail", "Skipped invalid JP2 thumbnail: {0}"), FText::FromString(Source)).ToString());
				continue;
			}
			if (!WriteThumbnailFile(Data, Output, *Job, Error))
			{
				Result.Warnings.Add(Error);
				continue;
			}
			++Result.ImportedThumbnails;
		}
		Result.bSucceeded = true;
		return Result;
	});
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
	if (!MaintenanceLibrary)
	{
		FString Filename = FPaths::MakeValidFileName(Request.Name.TrimStartAndEnd());
		if (Filename.IsEmpty())
		{
			Filename = Request.Game;
		}
		PackagePath = DestinationDirectory / (Filename + TEXT(".reassetlib"));
		if (IFileManager::Get().FileExists(*PackagePath))
		{
			Status = NSLOCTEXT("RE2UE", "CreatorPackageAlreadyExists", "A library with this name already exists. Choose another name and preview again.");
			return FReply::Handled();
		}
	}

	Work = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
	ThumbnailIndex = GeneratedThumbnails = ExistingThumbnails = 0;
	bOverwriteThumbnails = false;
	ThumbnailErrors.Reset();
	ThumbnailEntries.Reset();
	ThumbnailMaterialResolver.Reset();
	ThumbnailMaterialRoutes.Reset();
	if (bGenerateThumbnails)
	{
		if (!IFileManager::Get().MakeDirectory(*Request.ThumbnailDirectory, true))
		{
			Status = NSLOCTEXT("RE2UE", "CreatorThumbnailFolderFailed", "Cannot create the thumbnail output folder.");
			UE_LOG(LogRE2UE, Warning, TEXT("%s: %s"), *Status.ToString(), *Request.ThumbnailDirectory);
			if (!MaintenanceLibrary)
			{
				SourceWarnings.Add(MakeShared<FString>(Status.ToString()));
				StartPackage();
			}
			return FReply::Handled();
		}
		TSet<FString> ArchivedThumbnails;
		if (MaintenanceLibrary)
		{
			FZipArchiveReader Archive(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*MaintenanceLibrary->PackagePath));
			if (!Archive.IsValid())
			{
				Status = NSLOCTEXT("RE2UE", "CreatorUnreadableLibrary", "Cannot read the existing library package.");
				return FReply::Handled();
			}
			for (FString Member : Archive.GetFileNames())
			{
				Member.ReplaceInline(TEXT("\\"), TEXT("/"));
				ArchivedThumbnails.Add(MoveTemp(Member));
			}
		}
		TSet<FString> ThumbnailNames;
		for (const TSharedPtr<FREAssetEntry>& Entry : Preview.Library.BrowseEntries)
		{
			if (IsThumbnailType(Entry->Type))
			{
				const FString Name = Preview.Library.ThumbnailMember(*Entry);
				if (!ThumbnailNames.Contains(Name))
				{
					ThumbnailNames.Add(Name);
					if (ArchivedThumbnails.Contains(Name))
					{
						++ExistingThumbnails;
					}
					else
					{
						ThumbnailEntries.Add(Entry);
					}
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

bool SRELibraryCreator::StartSelectedThumbnails(const TArray<TSharedPtr<FREAssetEntry>>& Entries, bool bOverwriteExisting)
{
	if (!MaintenanceLibrary || IsBusy() || !CanGenerateThumbnails())
	{
		return false;
	}
	if (!IFileManager::Get().MakeDirectory(*Request.ThumbnailDirectory, true))
	{
		Status = NSLOCTEXT("RE2UE", "CreatorThumbnailFolderFailed", "Cannot create the thumbnail output folder.");
		UE_LOG(LogRE2UE, Warning, TEXT("%s: %s"), *Status.ToString(), *Request.ThumbnailDirectory);
		return false;
	}
	Work = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
	ThumbnailIndex = GeneratedThumbnails = ExistingThumbnails = 0;
	bOverwriteThumbnails = bOverwriteExisting;
	ThumbnailErrors.Reset();
	ThumbnailEntries.Reset();
	ThumbnailMaterialResolver.Reset();
	ThumbnailMaterialRoutes.Reset();
	TSet<FString> SeenMembers;
	for (const TSharedPtr<FREAssetEntry>& Entry : Entries)
	{
		if (!Entry || !IsThumbnailType(Entry->Type))
		{
			continue;
		}
		const FString Member = Preview.Library.ThumbnailMember(*Entry);
		if (!SeenMembers.Contains(Member))
		{
			SeenMembers.Add(Member);
			ThumbnailEntries.Add(Entry);
		}
	}
	if (ThumbnailEntries.IsEmpty())
	{
		return false;
	}
	StartNextThumbnail();
	return true;
}

void SRELibraryCreator::StartPackage()
{
	Operation = EOperation::Package;
	Future = Async(EAsyncExecution::ThreadPool,
	    [Input = Request, Index = Preview, Output = PackagePath, Job = Work]
	{
		FResult Result;
		Result.bSucceeded = RE2UE::CreateLibraryPackage(Input, Index, Output, Result.Error, Job.Get(), &Result.Warnings);
		if (Result.bSucceeded)
		{
			FREAssetLibrary CreatedLibrary = Index.Library;
			CreatedLibrary.PackagePath = Output;
			CreatedLibrary.Id = FPaths::GetBaseFilename(Output);
			FRELibraryWorkspace Workspace;
			FString WorkspaceError;
			if (!Workspace.Open(CreatedLibrary, WorkspaceError) || !Workspace.Save(WorkspaceError))
			{
				Result.Warnings.Add(WorkspaceError);
			}
		}
		return Result;
	});
}

void SRELibraryCreator::RecordThumbnailError(const FString& Error)
{
	const FString Message = FText::Format(NSLOCTEXT("RE2UE", "CreatorThumbnailFailure", "{0}: {1}"), FText::FromString(ThumbnailEntries[ThumbnailIndex]->Path), FText::FromString(Error)).ToString();
	ThumbnailErrors.Add(MakeShared<FString>(Message));
	UE_LOG(LogRE2UE, Warning, TEXT("Thumbnail skipped: %s"), *Message);
}

void SRELibraryCreator::StartNextThumbnail()
{
	if (Work->bCancel.Load())
	{
		Operation = EOperation::Idle;
		Status = FText::Format(NSLOCTEXT("RE2UE", "CreatorThumbnailCancelled", "Cancelled. {0}"), ThumbnailSummary());
		if (MaintenanceLibrary)
		{
			ThumbnailsUpdated.ExecuteIfBound();
		}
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
		if (!bOverwriteThumbnails && IFileManager::Get().FileExists(*ThumbnailPath))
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
		FRESourceBinding Binding;
		Binding.Root = Root;
		Binding.Game = Preview.Library.Game;
		Binding.Platform = Preview.NativePlatforms[0];
		Binding.LibraryId = Preview.Library.Id;
		if (Entry.Type != TEXT("mesh") && Entry.Type != TEXT("stmesh"))
		{
			Operation = EOperation::WriteThumbnail;
			Future = Async(EAsyncExecution::ThreadPool, [this, Entry, Binding, Source = MeshSource, Output = ThumbnailPath, bReplace = bOverwriteThumbnails, Job = Work]
			{
				FResult Result;
				TArray<FColor> Pixels;
				Result.bSucceeded = !Job->CheckCancelled(Result.Error) &&
				    RE2UE::RenderSourceThumbnail(Preview.Library, Entry, Binding, Source, *Job, Pixels, Result.Error) &&
				    SaveThumbnailPixels(Pixels, Output, *Job, Result.Error, bReplace);
				return Result;
			});
			return;
		}
		FREAssetEntry Mdf = Entry;
		Mdf.Type = TEXT("mdf2");
		Mdf.Path = FPaths::ChangeExtension(Entry.Path, Mdf.Type);
		Mdf.Version.Reset();
		FString MdfVersion;
		const bool bLoadMaterials = Binding.Platform == Preview.Library.NativePlatform() && RE2UE::HasImportProfile(Binding.Game) && Preview.Library.ResolveVersion(Mdf, MdfVersion, Error);
		if (bLoadMaterials && !ThumbnailMaterialResolver)
		{
			ThumbnailMaterialResolver = MakeShared<FREMaterialResolver>(Root / TEXT("natives") / Binding.Platform, Preview.Library);
		}
		Operation = EOperation::ReadMesh;
		Future = Async(EAsyncExecution::ThreadPool,
		    [this, Source = MeshSource, Entry, Binding, bLoadMaterials, Job = Work]
		{
			FResult Result;
			TArray<uint8> Bytes;
			if (Job->CheckCancelled(Result.Error))
			{
				return Result;
			}
			if (bLoadMaterials)
			{
				auto Prepared = RE2UE::Prepare(Preview.Library, Entry, Binding, true, nullptr, ThumbnailMaterialResolver.Get(), FString(), false, EREMeshReadMode::StaticThumbnail);
				Result.bSucceeded = Prepared.Result.Outcome == EREItemOutcome::Validated;
				if (!Result.bSucceeded)
				{
					Result.Error = Prepared.Result.Issues.Last().Message;
					return Result;
				}
				Result.Mesh = MoveTemp(Prepared.Mesh);
				Result.Materials = MoveTemp(Prepared.Materials);
				Result.Textures = MoveTemp(Prepared.Textures);
				return Result;
			}
			if (!FFileHelper::LoadFileToArray(Bytes, *Source))
			{
				Result.Error = NSLOCTEXT("RE2UE", "CreatorUnreadableMesh", "Cannot read model file").ToString();
				return Result;
			}
			const bool bMply = Bytes.Num() >= 4 && FMemory::Memcmp(Bytes.GetData(), "MPLY", 4) == 0;
			Result.bSucceeded = Entry.Type == TEXT("stmesh") ? RE2UE::ReadStmesh(Bytes, Source, Result.Mesh, Result.Error, EREMeshReadMode::StaticThumbnail) :
			    bMply ? RE2UE::ReadMply(Bytes, Source, Result.Mesh, Result.Error, EREMeshReadMode::StaticThumbnail) : RE2UE::ReadMesh(Bytes, Source, Result.Mesh, Result.Error, EREMeshReadMode::StaticThumbnail);
			return Result;
		});
		return;
	}
	if (MaintenanceLibrary)
	{
		Operation = EOperation::Idle;
		Status = ThumbnailSummary();
		ThumbnailsUpdated.ExecuteIfBound();
	}
	else
	{
		StartPackage();
	}
}

void SRELibraryCreator::RenderThumbnail(FResult&& Model)
{
	TStrongObjectPtr<UStaticMesh> Asset(NewObject<UStaticMesh>(GetTransientPackage(), NAME_None, RF_Transient));
	TArray<UMaterialInterface*> Materials;
	auto& Mesh = Model.Mesh;
	Mesh.Bones.Reset(); // The thumbnail mesh is static even when the source carries a skeleton.
	if (Model.Materials.IsEmpty())
	{
		Materials.Init(UMaterial::GetDefaultMaterial(MD_Surface), Mesh.Materials.Num());
	}
	FString Error;
	if (!RE2UE::BuildThumbnailMaterials(Model.Materials, Model.Textures, ThumbnailMaterialRoutes, Materials, Error))
	{
		RecordThumbnailError(Error);
		++ThumbnailIndex;
		StartNextThumbnail();
		return;
	}
	RE2UE::BuildThumbnailMesh(Asset.Get(), Mesh, Materials);
	if (!ThumbnailScene)
	{
		ThumbnailScene = MakeShared<FRELibraryThumbnailScene>();
	}
	TArray<FColor> Pixels;
	if (!ThumbnailScene->Render(Asset.Get(), Mesh.LODs[0], MeshSource, Pixels))
	{
		RecordThumbnailError(NSLOCTEXT("RE2UE", "CreatorEmptyRender", "The editor did not return a rendered thumbnail").ToString());
		++ThumbnailIndex;
		StartNextThumbnail();
		return;
	}
	Operation = EOperation::WriteThumbnail;
	Future = Async(EAsyncExecution::ThreadPool,
	    [Pixels = MoveTemp(Pixels), Output = ThumbnailPath, bReplace = bOverwriteThumbnails, Job = Work]() mutable
	{
		FResult Result;
		Result.bSucceeded = SaveThumbnailPixels(Pixels, Output, *Job, Result.Error, bReplace);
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
			for (const FString& Warning : Result.Preview.Warnings)
			{
				SourceWarnings.Add(MakeShared<FString>(Warning));
				UE_LOG(LogRE2UE, Warning, TEXT("%s"), *Warning);
			}
			if (Result.bSucceeded && !Work->bCancel.Load())
			{
				Preview = MoveTemp(Result.Preview);
				bHasPreview = true;
				RefreshEntries();
				Status = NSLOCTEXT("RE2UE", "CreatorPreviewReady", "Preview ready. Review the entries, then create the editable library.");
			}
			else
			{
				Status = Work->bCancel.Load() ? NSLOCTEXT("RE2UE", "CreatorPreviewCancelled", "Preview cancelled.") : FText::FromString(Result.Error);
			}
		}
		else if (FinishedOperation == EOperation::Package)
		{
			for (const FString& Warning : Result.Warnings)
			{
				if (!SourceWarnings.ContainsByPredicate([&Warning](const TSharedPtr<FString>& Existing) { return *Existing == Warning; }))
				{
					SourceWarnings.Add(MakeShared<FString>(Warning));
					UE_LOG(LogRE2UE, Warning, TEXT("%s"), *Warning);
				}
			}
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
		else if (FinishedOperation == EOperation::ImportThumbnails)
		{
			for (const FString& Warning : Result.Warnings)
			{
				SourceWarnings.Add(MakeShared<FString>(Warning));
				UE_LOG(LogRE2UE, Warning, TEXT("%s"), *Warning);
			}
			Status = Result.Warnings.IsEmpty()
			    ? FText::Format(NSLOCTEXT("RE2UE", "CreatorImportedThumbnailsClean", "Imported {0} thumbnails."), FText::AsNumber(Result.ImportedThumbnails))
			    : FText::Format(NSLOCTEXT("RE2UE", "CreatorImportedThumbnailsLog", "Imported {0} thumbnails. {1} files skipped with errors (see Output Log)."),
			          FText::AsNumber(Result.ImportedThumbnails),
			          FText::AsNumber(Result.Warnings.Num()));
			if (!Result.bSucceeded)
			{
				Status = FText::Format(NSLOCTEXT("RE2UE", "CreatorImportInterrupted", "{0} {1}"), FText::FromString(Result.Error), Status);
			}
			ThumbnailsUpdated.ExecuteIfBound();
		}
		else if (Work->bCancel.Load())
		{
			if (FinishedOperation == EOperation::WriteThumbnail && Result.bSucceeded)
			{
				++GeneratedThumbnails;
			}
			Status = FText::Format(NSLOCTEXT("RE2UE", "CreatorThumbnailCancelled", "Cancelled. {0}"), ThumbnailSummary());
			if (MaintenanceLibrary)
			{
				ThumbnailsUpdated.ExecuteIfBound();
			}
		}
		else if (!Result.bSucceeded)
		{
			RecordThumbnailError(Result.Error);
			++ThumbnailIndex;
			StartNextThumbnail();
		}
		else if (FinishedOperation == EOperation::ReadMesh)
		{
			RenderThumbnail(MoveTemp(Result));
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

static FAutoConsoleCommand GRenderThumbnailList(
    TEXT("RE2UE.RenderThumbnailList"),
    TEXT("Render asset thumbnails using the library creator: <library> <source root> <platform> <output directory> <asset key list>"),
    FConsoleCommandWithArgsDelegate::CreateStatic(&SRELibraryCreator::RenderThumbnailList));

namespace
{
	void ExitAfterThumbnailList(bool bRequested, int32 Failures)
	{
		if (bRequested)
		{
			GLog->Flush();
			// Win64's graceful editor loop returns its initialization result. Automation
			// uses a forced exit on failure to preserve the process status.
			FPlatformMisc::RequestExitWithStatus(Failures != 0, Failures ? 1 : 0, TEXT("RE2UE.RenderThumbnailList"));
		}
	}
}

struct SRELibraryCreator::FThumbnailList : FTSTickerObjectBase
{
	FThumbnailList(TSharedRef<SRELibraryCreator> InCreator, TArray<FString>&& InKeys, bool bExit)
	    : Creator(InCreator), Keys(MoveTemp(InKeys)), bExitAfter(bExit)
	{
	}

	TSharedPtr<SRELibraryCreator> Creator;
	TArray<FString> Keys;
	int32 NextIndex = 0, Failed = 0;
	bool bExitAfter;

	virtual bool Tick(float DeltaTime) override
	{
		if (Creator->IsBusy())
		{
			Creator->Tick(FGeometry(), FApp::GetCurrentTime(), DeltaTime);
		}
		else if (NextIndex < Keys.Num())
		{
			const FString& Key = Keys[NextIndex++];
			const auto* Entry = Creator->MaintenanceLibrary->ByKey.Find(Key);
			if (!Entry || !IsThumbnailType((*Entry)->Type))
			{
				UE_LOG(LogRE2UE, Error, TEXT("Unsupported thumbnail key in this library: %s"), *Key);
				++Failed;
			}
			else
			{
				UE_LOG(LogRE2UE, Display, TEXT("Thumbnail %d/%d: %s"), NextIndex, Keys.Num(), *Key);
				Creator->ThumbnailEntries = {*Entry};
				Creator->ThumbnailIndex = 0;
				Creator->StartNextThumbnail();
			}
		}
		if (Creator->IsBusy()) return true;

		for (const auto& Failure : Creator->ThumbnailErrors)
		{
			UE_LOG(LogRE2UE, Error, TEXT("Thumbnail failed [%s] %s"), *Keys[NextIndex - 1], **Failure);
			++Failed;
		}
		Creator->ThumbnailErrors.Reset();
		if (NextIndex < Keys.Num()) return true;

		const int32 Generated = Creator->GeneratedThumbnails, Existing = Creator->ExistingThumbnails;
		Creator.Reset();
		Keys.Empty();
		if (bExitAfter && Failed) FlushRenderingCommands();
		UE_LOG(LogRE2UE, Display, TEXT("Thumbnail list finished: %d generated, %d existing, %d failed"), Generated, Existing, Failed);
		ExitAfterThumbnailList(bExitAfter, Failed);
		return false;
	}
};

TUniquePtr<SRELibraryCreator::FThumbnailList> SRELibraryCreator::ActiveThumbnailList;

void SRELibraryCreator::StopThumbnailList()
{
	// Destroy the hidden creator while its renderer and encoder are still loaded.
	// Its destructor cancels and joins the single outstanding worker.
	ActiveThumbnailList.Reset();
}

void SRELibraryCreator::RenderThumbnailList(const TArray<FString>& Args)
{
	if (ActiveThumbnailList && ActiveThumbnailList->Creator)
	{
		UE_LOG(LogRE2UE, Error, TEXT("A thumbnail list is already running"));
		return;
	}
	const bool bExitAfter = FParse::Param(FCommandLine::Get(), TEXT("unattended")) && FParse::Param(FCommandLine::Get(), TEXT("RE2UEExitAfterThumbnailList"));
	if (Args.Num() != 5)
	{
		UE_LOG(LogRE2UE, Error, TEXT("RE2UE.RenderThumbnailList expects: <library> <source root> <platform> <output directory> <asset key list>"));
		ExitAfterThumbnailList(bExitAfter, 1);
		return;
	}
	FString Error;
	auto Library = MakeShared<FREAssetLibrary>();
	if (!Library->Load(Args[0], FPaths::GetBaseFilename(Args[0]), Error) || !FRELibraryWorkspace::ApplySavedCatalog(*Library, Error))
	{
		UE_LOG(LogRE2UE, Error, TEXT("Thumbnail library: %s"), *Error);
		ExitAfterThumbnailList(bExitAfter, 1);
		return;
	}
	TArray<FString> Keys;
	if (!FFileHelper::LoadFileToStringArray(Keys, *Args[4]) || !IFileManager::Get().MakeDirectory(*Args[3], true))
	{
		UE_LOG(LogRE2UE, Error, TEXT("Cannot read thumbnail list %s or create %s"), *Args[4], *Args[3]);
		ExitAfterThumbnailList(bExitAfter, 1);
		return;
	}
	TSharedPtr<SRELibraryCreator> Creator = SNew(SRELibraryCreator).MaintenanceLibrary(Library).MeshSourceRoot(Args[1]).NativePlatform(Args[2]).ThumbnailDirectory(Args[3]);
	if (!Creator->CanGenerateThumbnails() || Creator->NativePlatform != Args[2])
	{
		Creator.Reset();
		UE_LOG(LogRE2UE, Error, TEXT("Thumbnail rendering needs a rendering device and a bound natives/%s directory"), *Args[2]);
		ExitAfterThumbnailList(bExitAfter, 1);
		return;
	}
	Creator->Work = MakeShared<FRELibraryWork>();
	ActiveThumbnailList = MakeUnique<FThumbnailList>(Creator.ToSharedRef(), MoveTemp(Keys), bExitAfter);
}
