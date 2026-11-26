#include "SRELibraryEditor.h"
#include "Async/Async.h"
#include "DesktopPlatformModule.h"
#include "Framework/Application/SlateApplication.h"
#include "IDesktopPlatform.h"
#include "Misc/MessageDialog.h"
#include "Misc/Paths.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/SWindow.h"

namespace
{
	class SRELibraryEditRow : public SMultiColumnTableRow<TSharedPtr<FREAssetEntry>>
	{
	public:
		SLATE_BEGIN_ARGS(SRELibraryEditRow) {}
			SLATE_ARGUMENT(TSharedPtr<FREAssetEntry>, Entry)
			SLATE_EVENT(FSimpleDelegate, OnEdited)
		SLATE_END_ARGS()

		void Construct(const FArguments& Args, const TSharedRef<STableViewBase>& Owner)
		{
			Entry = Args._Entry;
			Edited = Args._OnEdited;
			SMultiColumnTableRow::Construct(FSuperRowType::FArguments().Padding(2), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			if (Column == TEXT("Path"))
			{
				FString Path = Entry->Path;
				if (!Entry->Platform.IsEmpty()) { Path += TEXT(".") + Entry->Platform; }
				if (!Entry->Language.IsEmpty()) { Path += TEXT(".") + Entry->Language; }
				return SNew(STextBlock).Text(FText::FromString(Path)).ToolTipText(FText::FromString(Path));
			}
			FString FREAssetEntry::* Field = Column == TEXT("Name") ? &FREAssetEntry::DisplayName :
				Column == TEXT("Category") ? &FREAssetEntry::Category :
				Column == TEXT("NameZhHans") ? &FREAssetEntry::DisplayNameZhHans :
				Column == TEXT("CategoryZhHans") ? &FREAssetEntry::CategoryZhHans : &FREAssetEntry::Tags;
			return SNew(SEditableTextBox)
				.Text(FText::FromString(Entry.Get()->*Field))
				.OnTextChanged_Lambda([Item = Entry, Field, Changed = Edited](const FText& Text)
				{
					Item.Get()->*Field = Text.ToString();
					Changed.ExecuteIfBound();
				});
		}

	private:
		TSharedPtr<FREAssetEntry> Entry;
		FSimpleDelegate Edited;
	};
}

// clang-format off
void SRELibraryEditor::Construct(const FArguments& Args)
{
	const bool bHasTranslations = Args._Library->HasLocalizedMetadata();
	const FText NameLabel = NSLOCTEXT("RE2UE", "LibraryEditorName", "Display name");
	const FText CategoryLabel = NSLOCTEXT("RE2UE", "LibraryEditorCategory", "Category / subcategory");
	auto LanguageLabel = [](const FText& Field, const TCHAR* Language)
	{
		return FText::Join(FText::FromString(TEXT(" · ")), Field, FText::AsCultureInvariant(Language));
	};
	Saved = Args._OnSaved;
	Workspace = MakeShared<FRELibraryWorkspace, ESPMode::ThreadSafe>();
	// Only immutable metadata crosses threads. The worker parses its own catalog
	// entries rather than sharing the browser's mutable arrays or shared pointers.
	FREAssetLibrary Source;
	Source.Id = Args._Library->Id;
	Source.Game = Args._Library->Game;
	Source.Revision = Args._Library->Revision;
	Source.PackagePath = Args._Library->PackagePath;
	Source.Versions = Args._Library->Versions;
	Source.FileTypeWhiteList = Args._Library->FileTypeWhiteList;
	Operation = EOperation::Open;
	Status = NSLOCTEXT("RE2UE", "LibraryEditorOpening", "Opening library catalog…");
	Future = Async(EAsyncExecution::ThreadPool, [Job = Workspace, Source = MoveTemp(Source)]
	{
		FResult Result;
		Result.bSucceeded = Job->Open(Source, Result.Error);
		return Result;
	});
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(8)
		[
			SNew(STextBlock).Text(FText::Format(NSLOCTEXT("RE2UE", "LibraryEditorTitle", "Maintain Library — {0}"), FText::FromString(Args._Library->Game)))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 8)
		[
			SNew(SSearchBox)
			.IsEnabled_Lambda([this] { return bReady && Operation == EOperation::Idle; })
			.HintText(NSLOCTEXT("RE2UE", "LibraryEditorSearch", "Search all catalog records, including dependency files"))
			.OnTextChanged_Lambda([this](const FText& Text) { Search = Text.ToString(); RefreshEntries(); })
		]
		+ SVerticalBox::Slot().FillHeight(1).Padding(8, 0)
		[
			SAssignNew(EntryList, SListView<TSharedPtr<FREAssetEntry>>)
			.IsEnabled_Lambda([this] { return bReady && Operation == EOperation::Idle; })
			.ListItemsSource(&VisibleEntries)
			.SelectionMode(ESelectionMode::None)
			.OnGenerateRow(this, &SRELibraryEditor::MakeEntry)
			.HeaderRow
			(
				SNew(SHeaderRow)
				+ SHeaderRow::Column(TEXT("Path")).DefaultLabel(NSLOCTEXT("RE2UE", "LibraryEditorPath", "File / variant")).FillWidth(.4f)
				+ SHeaderRow::Column(TEXT("Name")).DefaultLabel(bHasTranslations ? LanguageLabel(NameLabel, TEXT("en")) : NameLabel).FillWidth(.2f)
				+ SHeaderRow::Column(TEXT("NameZhHans")).ShouldGenerateWidget(bHasTranslations).DefaultLabel(LanguageLabel(NameLabel, TEXT("zh-Hans"))).FillWidth(.2f)
				+ SHeaderRow::Column(TEXT("Category")).DefaultLabel(bHasTranslations ? LanguageLabel(CategoryLabel, TEXT("en")) : CategoryLabel).FillWidth(.2f)
				+ SHeaderRow::Column(TEXT("CategoryZhHans")).ShouldGenerateWidget(bHasTranslations).DefaultLabel(LanguageLabel(CategoryLabel, TEXT("zh-Hans"))).FillWidth(.2f)
				+ SHeaderRow::Column(TEXT("Tags")).DefaultLabel(NSLOCTEXT("RE2UE", "LibraryEditorTags", "Tags (comma-separated)")).FillWidth(.2f)
			)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
			[
				SNew(SButton).Text(NSLOCTEXT("RE2UE", "LibraryEditorSave", "Save Changes to Catalog"))
				.IsEnabled_Lambda([this] { return bReady && Operation == EOperation::Idle; })
				.OnClicked_Lambda([this] { return Start(EOperation::Save); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
			[
				SNew(SButton).Text(NSLOCTEXT("RE2UE", "LibraryEditorDiff", "Generate Library Diff"))
				.IsEnabled_Lambda([this] { return bReady && Operation == EOperation::Idle; })
				.OnClicked_Lambda([this] { return Start(EOperation::Diff); })
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton).Text(NSLOCTEXT("RE2UE", "LibraryEditorPackage", "Package Library"))
				.IsEnabled_Lambda([this] { return bReady && Operation == EOperation::Idle; })
				.OnClicked_Lambda([this] { return Start(EOperation::Package); })
			]
			+ SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Right)
			[
				SNew(STextBlock).Text_Lambda([this]
				{
					return FText::Format(NSLOCTEXT("RE2UE", "LibraryEditorCount", "{0} of {1} records{2}"), FText::AsNumber(VisibleEntries.Num()), FText::AsNumber(TotalEntries), bDirty ? NSLOCTEXT("RE2UE", "LibraryEditorUnsaved", " — unsaved") : FText::GetEmpty());
				})
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 8)
		[
			SNew(STextBlock).AutoWrapText(true).Text_Lambda([this] { return Status; })
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(8, 0, 8, 8)
		[
			SNew(SBox).MaxDesiredHeight(120)
			.Visibility_Lambda([this] { return WarningItems.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible; })
			[
				SAssignNew(WarningList, SListView<TSharedPtr<FString>>)
				.ListItemsSource(&WarningItems)
				.SelectionMode(ESelectionMode::None)
				.OnGenerateRow_Lambda([](TSharedPtr<FString> Warning, const TSharedRef<STableViewBase>& Owner)
				{
					return SNew(STableRow<TSharedPtr<FString>>, Owner)
					[
						SNew(STextBlock).Text(FText::FromString(*Warning)).ToolTipText(FText::FromString(*Warning))
					];
				})
			]
		]
	];
}
// clang-format on

void SRELibraryEditor::RefreshEntries()
{
	VisibleEntries.Reset();
	for (const TSharedPtr<FREAssetEntry>& Entry : Workspace->GetLibrary().Entries)
	{
		if (Search.IsEmpty() || Entry->Path.Contains(Search) || Entry->DisplayName.Contains(Search) || Entry->Category.Contains(Search) ||
		    Entry->DisplayNameZhHans.Contains(Search) || Entry->CategoryZhHans.Contains(Search) || Entry->Aliases.Contains(Search) || Entry->Tags.Contains(Search))
		{
			VisibleEntries.Add(Entry);
		}
	}
	EntryList->RequestListRefresh();
}

void SRELibraryEditor::MarkEdited()
{
	bDirty = true;
}

TSharedRef<ITableRow> SRELibraryEditor::MakeEntry(TSharedPtr<FREAssetEntry> Entry, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(SRELibraryEditRow, Owner).Entry(Entry).OnEdited(FSimpleDelegate::CreateSP(this, &SRELibraryEditor::MarkEdited));
}

FReply SRELibraryEditor::Start(EOperation Requested)
{
	OutputPath.Reset();
	if (Requested != EOperation::Save)
	{
		IDesktopPlatform* Desktop = FDesktopPlatformModule::Get();
		if (!Desktop)
		{
			Status = NSLOCTEXT("RE2UE", "LibraryEditorNoDialogs", "File dialogs are unavailable.");
			return FReply::Handled();
		}
		const bool bPackage = Requested == EOperation::Package;
		TArray<FString> Files;
		const FString DefaultName = (bPackage ? Workspace->GetLibrary().Game : TEXT("Diff_REAssetCatalog_") + Workspace->GetLibrary().Game) + TEXT("_") + FDateTime::UtcNow().ToString(TEXT("%Y%m%d_%H%M%S")) + (bPackage ? TEXT(".reassetlib") : TEXT(".zip"));
		if (!Desktop->SaveFileDialog(FSlateApplication::Get().FindBestParentWindowHandleForDialogs(SharedThis(this)),
			(bPackage ? NSLOCTEXT("RE2UE", "LibraryEditorPackageDialog", "Export library package") : NSLOCTEXT("RE2UE", "LibraryEditorDiffDialog", "Export library diff")).ToString(),
			FPaths::GetPath(Workspace->GetLibrary().PackagePath), DefaultName,
			bPackage ? TEXT("RE Asset Library (*.reassetlib)|*.reassetlib") : TEXT("Library Diff (*.zip)|*.zip"), EFileDialogFlags::None, Files))
		{
			return FReply::Handled();
		}
		OutputPath = Files[0];
	}
	Operation = Requested;
	Status = NSLOCTEXT("RE2UE", "LibraryEditorWorking", "Saving catalog and preparing output…");
	Future = Async(EAsyncExecution::ThreadPool, [Job = Workspace, Requested, Destination = OutputPath]
	{
		FResult Result;
		if (Requested == EOperation::Save) { Result.bSucceeded = Job->Save(Result.Error); }
		else if (Requested == EOperation::Package) { Result.bSucceeded = Job->Package(Destination, Result.Error); }
		else { Result.bSucceeded = Job->ExportDiff(Destination, Result.Changed, Result.Error); }
		return Result;
	});
	return FReply::Handled();
}

void SRELibraryEditor::Tick(const FGeometry& Geometry, double Time, float DeltaTime)
{
	SCompoundWidget::Tick(Geometry, Time, DeltaTime);
	const TSharedPtr<SWindow> Window = FSlateApplication::Get().FindWidgetWindow(SharedThis(this));
	if (Window && !bWindowHooked)
	{
		Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride::CreateSPLambda(this, [this](const TSharedRef<SWindow>& Closing)
		{
			if (Operation != EOperation::Idle)
			{
				bCloseRequested = true;
				return;
			}
			if (bDirty && FMessageDialog::Open(EAppMsgType::YesNo, NSLOCTEXT("RE2UE", "LibraryEditorDiscard", "Close without saving the catalog edits?")) != EAppReturnType::Yes)
			{
				return;
			}
			Closing->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());
			Closing->RequestDestroyWindow();
		}));
		bWindowHooked = true;
	}
	if (Operation != EOperation::Idle && Future.IsReady())
	{
		const EOperation Finished = Operation;
		const FResult Result = Future.Get();
		Operation = EOperation::Idle;
		if (Finished == EOperation::Open)
		{
			bReady = Result.bSucceeded;
			TotalEntries = Workspace->GetLibrary().Entries.Num();
		}
		if (Result.bSucceeded)
		{
			bDirty = false;
			Status = Finished == EOperation::Open ? NSLOCTEXT("RE2UE", "LibraryEditorReady", "Edit names, categories and comma-separated tags. Save Changes writes the catalog; Package exports a new library and resets its diff baseline.") :
				Finished == EOperation::Save ? NSLOCTEXT("RE2UE", "LibraryEditorSaved", "Saved catalog changes. The installed package is unchanged.") :
				FText::Format(NSLOCTEXT("RE2UE", "LibraryEditorExported", "Saved: {0}"), FText::FromString(OutputPath));
		}
		else
		{
			Status = FText::FromString(Result.Error);
		}
		if (bReady) { RefreshEntries(); }
		WarningItems.Reset();
		for (const FString& Warning : Workspace->GetWarnings()) { WarningItems.Add(MakeShared<FString>(Warning)); }
		WarningList->RequestListRefresh();
		// Package/diff may save successfully before a later output error. Refresh the
		// browser from the saved catalog even when that later operation failed.
		if (Finished != EOperation::Open) { Saved.ExecuteIfBound(); }
		if (bCloseRequested && Window)
		{
			bCloseRequested = false;
			Window->RequestDestroyWindow();
		}
	}
}
