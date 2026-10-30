#include "SREAssetBrowser.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Widgets/Input/SButton.h"
#include "Filters/SBasicFilterBar.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Framework/Application/SlateApplication.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Misc/PackageName.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

bool SREAssetBrowser::CanRunSelection() const
{
	return Library && !Loading.IsValid() && !bTaskWasRunning && !GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(BindingId).Root.IsEmpty()
		&& !SelectionRequest().ImportRoot.IsEmpty() && !SelectionRequest().AssetKeys.IsEmpty();
}

FText SREAssetBrowser::ActionHint(bool bImport) const
{
	if (Loading.IsValid()) return NSLOCTEXT("RE2UE", "WaitForTheLibraryToFinishLoading", "Wait for the library to finish loading");
	if (bTaskWasRunning) return NSLOCTEXT("RE2UE", "ATaskIsRunningWaitOrCancelBeforeRunning", "A task is running; wait or cancel before running again");
	if (!Library) return NSLOCTEXT("RE2UE", "SelectAnAssetLibraryFirst", "Select an asset library first");
	if (GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(BindingId).Root.IsEmpty() || SelectionRequest().ImportRoot.IsEmpty()) return NSLOCTEXT("RE2UE", "UseTheBottomRightLibraryMenuSourceToBind", "Use the bottom-right library menu → Source to bind an extracted folder; choose the UE import target in Settings → Import options");
	if (SelectionRequest().AssetKeys.IsEmpty()) return NSLOCTEXT("RE2UE", "SelectAssetsFirst", "Select assets first");
	if (!bImport)return NSLOCTEXT("RE2UE", "ValidateSourcesDependenciesAndImportMappingsForTheSelected", "Validate sources, dependencies and import mappings for the selected assets");
	return FText::FromString(NSLOCTEXT("RE2UE", "OriginalPathImportRoot", "Original-path import root: ").ToString() + SelectionRequest().ImportRoot + TEXT("\n") +
		(bOverride ? NSLOCTEXT("RE2UE", "OverrideEnabledUpdateMatchingMainAssetsAndDependencies", "Override enabled: update matching main assets and dependencies").ToString() : NSLOCTEXT("RE2UE", "OverrideDisabledKeepExistingAssets", "Override disabled: keep existing assets").ToString()));
}

void SREAssetBrowser::BuildFilterOptions()
{
	TypeOptions.Reset();
	CategoryOptions.Reset();
	TagOptions.Reset();
	for (const auto& Entry : Library->BrowseEntries)
	{
		TypeOptions.AddUnique(Entry->Type);
		if (!Entry->Category.IsEmpty()) CategoryOptions.AddUnique(Entry->Category);
		TArray<FString> Tags;
		Entry->Tags.ParseIntoArray(Tags,TEXT(","), true);
		for (FString& TagValue : Tags)
		{
			TagValue.TrimStartAndEndInline();
			if (!TagValue.IsEmpty()) TagOptions.AddUnique(TagValue);
		}
	}
	TypeOptions.Sort();
	CategoryOptions.Sort();
	TagOptions.Sort();
}

TSharedRef<SWidget> SREAssetBrowser::FilterMenu()
{
	FMenuBuilder Menu(true, nullptr);
	const FString Labels[] = {NSLOCTEXT("RE2UE", "Type", "Type").ToString(),NSLOCTEXT("RE2UE", "Category", "Category").ToString(),NSLOCTEXT("RE2UE", "Tags", "Tags").ToString()};
	const TArray<FString>* Options[] = {&TypeOptions, &CategoryOptions, &TagOptions};
	FString* Values[] = {&FilterValues[0], &FilterValues[1], &FilterValues[2]};
	for (int32 I = 0; I < 3; ++I)
	{
		Menu.AddSubMenu(FText::FromString(Labels[I]), FText(), FNewMenuDelegate::CreateSPLambda(this, [this,I,Options=Options[I],Value=Values[I]](FMenuBuilder& Sub)
		{
			for (const FString& Option : *Options)
				Sub.AddMenuEntry(FText::FromString(Option), FText(), FSlateIcon(), FUIAction(
					                 FExecuteAction::CreateSPLambda(this, [this,I,Value,Option]
					                 {
						                 *Value = *Value == Option ? FString() : Option;
						                 FilterEnabled[I] = !Value->IsEmpty();
						                 ApplyFilters();
					                 }), FCanExecuteAction(),
					                 FIsActionChecked::CreateLambda([Value,Option] { return *Value == Option; })), NAME_None, EUserInterfaceActionType::ToggleButton);
		}));
	}
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "KnownLocalAvailability", "Known local availability"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this]
	{
		FilterValues[3] = FilterValues[3].IsEmpty() ? NSLOCTEXT("RE2UE", "KnownLocalAvailability", "Known local availability").ToString() : FString();
		FilterEnabled[3] = !FilterValues[3].IsEmpty();
		ApplyFilters();
	}), FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this] { return !FilterValues[3].IsEmpty(); })), NAME_None, EUserInterfaceActionType::ToggleButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "ClearAllFilters", "Clear all filters"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this]
	{
		for (int32 I = 0; I < 4; ++I)
		{
			FilterValues[I].Reset();
			FilterEnabled[I] = false;
		}
		ApplyFilters();
	})));
	return Menu.MakeWidget();
}

TSharedRef<SWidget> SREAssetBrowser::SortMenu()
{
	FMenuBuilder Menu(true, nullptr);
	for (bool Descending : {false, true})
		Menu.AddMenuEntry(Descending ? NSLOCTEXT("RE2UE", "SourcePathDescending", "Source path descending") : NSLOCTEXT("RE2UE", "SourcePathAscending", "Source path ascending"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this,Descending]
		{
			bDescending = Descending;
			Refresh();
		}), FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this,Descending] { return bDescending == Descending; })), NAME_None, EUserInterfaceActionType::RadioButton);
	return Menu.MakeWidget();
}

TSharedRef<SWidget> SREAssetBrowser::SettingsMenu()
{
	FMenuBuilder Menu(false, nullptr);
	Menu.BeginSection(TEXT("View"),NSLOCTEXT("RE2UE", "ViewAndSearch", "View and search"));
	Menu.AddSubMenu(NSLOCTEXT("RE2UE", "ThumbnailSize", "Thumbnail Size"), FText(), FNewMenuDelegate::CreateSPLambda(this, [this](FMenuBuilder& Sub)
	{
		const FString Labels[] = {NSLOCTEXT("RE2UE", "Tiny", "Tiny").ToString(),NSLOCTEXT("RE2UE", "Small", "Small").ToString(),NSLOCTEXT("RE2UE", "Medium", "Medium").ToString(),NSLOCTEXT("RE2UE", "Large", "Large").ToString(),NSLOCTEXT("RE2UE", "XLarge", "X Large").ToString(),NSLOCTEXT("RE2UE", "Huge", "Huge").ToString()};
		for (int32 I = 0; I < 6; ++I)
			Sub.AddMenuEntry(FText::FromString(Labels[I]), FText(), FSlateIcon(), FUIAction(
				                 FExecuteAction::CreateSPLambda(this, [this,I] { SetThumbnailSize(I); }), FCanExecuteAction(),
				                 FIsActionChecked::CreateSPLambda(this, [this,I] { return ThumbnailPreset == I; })), NAME_None, EUserInterfaceActionType::RadioButton);
	}));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "IncludeSubcategories", "Include subcategories"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this]
	{
		Query.bRecursive = !Query.bRecursive;
		Refresh();
	}), FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this] { return Query.bRecursive; })), NAME_None, EUserInterfaceActionType::ToggleButton);
	Menu.EndSection();
	Menu.BeginSection(TEXT("Import"),NSLOCTEXT("RE2UE", "ImportOptions", "Import options"));
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "OverrideReplaceMatchingAssets", "Override · Replace matching assets"),NSLOCTEXT("RE2UE", "ReplaceMainAssetsAndDependenciesKeepExistingAssetsWhen", "Replace main assets and dependencies; keep existing assets when disabled"), FSlateIcon(), FUIAction(FExecuteAction::CreateSPLambda(this, [this]
	{
		bOverride = !bOverride;
		GEditor->GetEditorSubsystem<URE2UESubsystem>()->SetOverridePreference(bOverride);
	}), FCanExecuteAction(), FIsActionChecked::CreateSPLambda(this, [this] { return bOverride; })), NAME_None, EUserInterfaceActionType::ToggleButton);
	Menu.AddMenuEntry(NSLOCTEXT("RE2UE", "UEImportTarget", "UE import target…"),NSLOCTEXT("RE2UE", "RootFolderForOriginalPathImportsFlatImportAsks", "Root folder for original-path imports; Flat Import asks for a separate target"), FSlateIcon(), FUIAction(
		                  FExecuteAction::CreateSP(this, &SREAssetBrowser::ChooseImportTarget), FCanExecuteAction::CreateSPLambda(this, [this] { return Library && !Loading.IsValid(); })));
	Menu.EndSection();
	return Menu.MakeWidget();
}

// Expose the public widget API of the protected native pill type without copying its behavior.
class FREFilterAccess : public SBasicFilterBar<FString>
{
public:
	using FNativeFilter = SBasicFilterBar<FString>::SFilter;
};

class SREFilter : public FREFilterAccess::FNativeFilter
{
public:
	using FNativeFilter = FREFilterAccess::FNativeFilter;

	void Construct(const FArguments& Args, const FString& InLabel, const FLinearColor& Color)
	{
		Label = InLabel;
		FNativeFilter::Construct(Args);
		FilterColor = Color;
	}

	virtual FText GetFilterDisplayName() const override { return FText::FromString(Label); }
	virtual FString GetFilterName() const override { return Label; }

private:
	FString Label;
};

bool SREAssetBrowser::HasFilters() const
{
	for (const auto& Value : FilterValues) if (!Value.IsEmpty()) return true;
	return false;
}

void SREAssetBrowser::ApplyFilters()
{
	Query.Type = FilterEnabled[0] ? FilterValues[0] : FString();
	Query.Category = FilterEnabled[1] ? FilterValues[1] : FString();
	Query.Tag = FilterEnabled[2] ? FilterValues[2] : FString();
	bAvailableOnly = FilterEnabled[3] && !FilterValues[3].IsEmpty();
	Refresh();
}

void SREAssetBrowser::UpdateNavigation()
{
	Breadcrumbs->ClearCrumbs();
	FilterChips->ClearChildren();
	if (!Library) return;
	Breadcrumbs->PushCrumb(FText::FromString(Library->Id), FString());
	TArray<FString> Parts;
	Query.CatalogPath.ParseIntoArray(Parts,TEXT("/"), true);
	FString Path;
	for (const auto& Part : Parts)
	{
		Path = Path.IsEmpty() ? Part : Path + TEXT("/") + Part;
		Breadcrumbs->PushCrumb(FText::FromString(Part), Path);
	}
	Breadcrumbs->ScrollToEnd();
	const FLinearColor Colors[] = {FStyleColors::AccentBlue.GetSpecifiedColor(), FStyleColors::AccentPurple.GetSpecifiedColor(), FStyleColors::AccentOrange.GetSpecifiedColor(), FStyleColors::AccentGreen.GetSpecifiedColor()};
	for (int32 I = 0; I < 4; ++I)
		if (!FilterValues[I].IsEmpty())
		{
			auto Pill = SNew(SREFilter, FilterValues[I], Colors[I])
				.FilterPillStyle(EFilterPillStyle::Default)
				.OnFilterChanged_Lambda([this,I]
				{
					FilterEnabled[I] = !FilterEnabled[I];
					ApplyFilters();
				})
				.OnRequestRemove_Lambda([this,I](auto)
				{
					FilterValues[I].Reset();
					FilterEnabled[I] = false;
					ApplyFilters();
				})
				.OnRequestEnableOnly_Lambda([this,I](auto)
				{
					for (int32 N = 0; N < 4; ++N)FilterEnabled[N] = N == I;
					ApplyFilters();
				})
				.OnRequestEnableAll_Lambda([this]
				{
					for (int32 N = 0; N < 4; ++N)FilterEnabled[N] = !FilterValues[N].IsEmpty();
					ApplyFilters();
				})
				.OnRequestDisableAll_Lambda([this]
				{
					for (auto& Enabled : FilterEnabled)Enabled = false;
					ApplyFilters();
				})
				.OnRequestRemoveAll_Lambda([this]
				{
					for (int32 N = 0; N < 4; ++N)
					{
						FilterValues[N].Reset();
						FilterEnabled[N] = false;
					}
					ApplyFilters();
				})
				.OnRequestRemoveAllButThis_Lambda([this,I](auto)
				{
					for (int32 N = 0; N < 4; ++N)if (N != I)
					{
						FilterValues[N].Reset();
						FilterEnabled[N] = false;
					}
					ApplyFilters();
				});
			Pill->SetEnabled(FilterEnabled[I], false);
			FilterChips->AddSlot().AutoHeight().Padding(2)[Pill];
		}
}

void SREAssetBrowser::SaveViewSettings()
{
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	GConfig->SetInt(TEXT("Browser"),TEXT("ThumbnailPreset"), ThumbnailPreset, Config);
	GConfig->SetFloat(TEXT("Browser"),TEXT("ZoomScale"), ZoomScale, Config);
	GConfig->SetFloat(TEXT("Browser"),TEXT("TreeWidth"), TreeWidth, Config);
	GConfig->SetFloat(TEXT("Browser"),TEXT("FilterWidth"), FilterWidth, Config);
	GConfig->SetBool(TEXT("Browser"),TEXT("FavoritesExpanded"), bFavoritesExpanded, Config);
	GConfig->SetBool(TEXT("Browser"),TEXT("SourcesExpanded"), bSourcesExpanded, Config);
	GConfig->SetFloat(TEXT("Browser"),TEXT("FavoritesFraction"), FavoritesFraction, Config);
	GConfig->FindConfigFile(Config)->Write(Config);
}

void SREAssetBrowser::SetThumbnailSize(int32 Size)
{
	ThumbnailPreset = Size;
	ZoomScale = 1;
	UpdateThumbnailSize();
	SaveViewSettings();
}

void SREAssetBrowser::UpdateThumbnailSize()
{
	const float Min[] = {64, 80, 96, 112, 128, 136}, Max[] = {80, 96, 112, 128, 136, 160};
	ThumbnailSize = FMath::Lerp(Min[ThumbnailPreset], Max[ThumbnailPreset], ZoomScale);
	if (Tiles) Tiles->RebuildList();
}

FReply SREAssetBrowser::ZoomThumbnails(const FGeometry&, const FPointerEvent& Event)
{
	if (!Event.IsControlDown()) return FReply::Unhandled();
	const int32 Delta = Event.GetWheelDelta() > 0 ? 1 : -1;
	if (Event.IsShiftDown())
	{
		ThumbnailPreset = FMath::Clamp(ThumbnailPreset + Delta, 0, 5);
		ZoomScale = 1;
	}
	else if ((ZoomScale == 1 && Delta > 0) || (ZoomScale == 0 && Delta < 0))
	{
		const int32 Next = FMath::Clamp(ThumbnailPreset + Delta, 0, 5);
		if (Next != ThumbnailPreset)
		{
			ThumbnailPreset = Next;
			ZoomScale = Delta > 0 ? 0 : 1;
		}
	}
	else ZoomScale = FMath::Clamp(ZoomScale + Delta * .4f, 0.f, 1.f);
	UpdateThumbnailSize();
	SaveViewSettings();
	return FReply::Handled();
}

void SREAssetBrowser::SaveHistorySelection()
{
	if (!History.IsValidIndex(HistoryIndex)) return;
	auto& Keys = History[HistoryIndex].Selection;
	Keys.Reset();
	for (const auto& Item : Tiles->GetSelectedItems()) if (!Item->Key.IsEmpty())Keys.Add(Item->Key);
}

void SREAssetBrowser::RememberPath()
{
	RecentPaths.Remove(Query.CatalogPath);
	RecentPaths.Insert(Query.CatalogPath, 0);
	if (RecentPaths.Num() > 300)RecentPaths.SetNum(300);
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	GConfig->SetArray(*(TEXT("Browser.Recent.") + Library->Id),TEXT("Paths"), RecentPaths, Config);
	GConfig->FindConfigFile(Config)->Write(Config);
}

void SREAssetBrowser::MoveHistory(int32 Delta)
{
	if (Loading.IsValid() || !History.IsValidIndex(HistoryIndex + Delta))return;
	SaveHistorySelection();
	HistoryIndex += Delta;
	Query.CatalogPath = History[HistoryIndex].Path;
	Tiles->ClearSelection();
	SyncTreeSelection();
	RememberPath();
	Refresh();
	for (const auto& Item : Visible)if (History[HistoryIndex].Selection.Contains(Item->Key))Tiles->SetItemSelection(Item, true);
}

FReply SREAssetBrowser::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.IsAltDown() && (Event.GetKey() == EKeys::Left || Event.GetKey() == EKeys::Right))
	{
		MoveHistory(Event.GetKey() == EKeys::Left ? -1 : 1);
		return FReply::Handled();
	}
	return SCompoundWidget::OnKeyDown(Geometry, Event);
}

FReply SREAssetBrowser::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	if (Event.GetEffectingButton() == EKeys::ThumbMouseButton || Event.GetEffectingButton() == EKeys::ThumbMouseButton2)
	{
		MoveHistory(Event.GetEffectingButton() == EKeys::ThumbMouseButton ? -1 : 1);
		return FReply::Handled();
	}
	return SCompoundWidget::OnMouseButtonDown(Geometry, Event);
}

TSharedRef<SWidget> SREAssetBrowser::PathMenu(const FString& Parent, bool bRecent)
{
	FMenuBuilder Menu(true, nullptr);
	TArray<FString> Paths;
	if (bRecent) Paths = RecentPaths;
	else if (Library)
	{
		for (const auto& Path : Library->Directories)if (FPaths::GetPath(Path) == Parent)Paths.Add(Path);
		Paths.Sort();
	}
	for (const auto& Path : Paths)
		Menu.AddMenuEntry(FText::FromString(Path.IsEmpty() ? Library->Id : (bRecent ? Path : FPaths::GetCleanFilename(Path))), FText::FromString(Path),
		                  FSlateIcon(FAppStyle::GetAppStyleSetName(), bRecent ? TEXT("Icons.Recent") : TEXT("Icons.FolderClosed")),
		                  FUIAction(FExecuteAction::CreateSPLambda(this, [this,Path] { Navigate(Path); })));
	return Menu.MakeWidget();
}

TSharedRef<SWidget> SREAssetBrowser::LibraryMenu()
{
	FMenuBuilder Menu(true, nullptr);
	const FString Directory = FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries");
	TArray<FString> Installed;
	IFileManager::Get().FindFiles(Installed, *(Directory / TEXT("*.reassetlib")), true, false);
	for (const auto& Name : Installed)
		Menu.AddMenuEntry(FText::FromString(FPaths::GetBaseFilename(Name)), FText(), FSlateIcon(), FUIAction(
			                  FExecuteAction::CreateSPLambda(this, [this,Directory,Name] { LoadLibrary(Directory / Name, false); }), FCanExecuteAction::CreateSPLambda(this, [this] { return !Loading.IsValid(); }),
			                  FIsActionChecked::CreateSPLambda(this, [this,Name] { return Library && Library->Id == FPaths::GetBaseFilename(Name); })), NAME_None, EUserInterfaceActionType::RadioButton);
	Menu.AddSubMenu(NSLOCTEXT("RE2UE", "Source", "Source"), FText(), FNewMenuDelegate::CreateSPLambda(this, [this](FMenuBuilder& Sub)
	{
		const auto Binding = GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(BindingId);
		Sub.AddWidget(SNew(SBox).MaxDesiredWidth(400)
		[
			SNew(STextBlock)
			.AutoWrapText(true)
			.Text(FText::FromString(Binding.Root.IsEmpty() ? NSLOCTEXT("RE2UE", "NoExtractedFolderBoundYet", "No extracted folder bound yet").ToString() : NSLOCTEXT("RE2UE", "CurrentSource", "Current source: ").ToString() + Binding.Game + TEXT(" / ") + Binding.Platform + TEXT("\n") + Binding.Root))
		], FText(), true);
		Sub.AddMenuEntry(NSLOCTEXT("RE2UE", "BindExistingExtractedFolder3", "Bind existing extracted folder…"), FText(), FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SREAssetBrowser::BindSource), FCanExecuteAction::CreateSPLambda(this, [this] { return Library && !Loading.IsValid(); })));
	}));
	return Menu.MakeWidget();
}

void SREAssetBrowser::ChooseImportTarget()
{
	auto Window = SNew(SWindow).Title(NSLOCTEXT("RE2UE", "UEImportTarget2", "UE import target")).ClientSize(FVector2D(500, 500));
	const FString Id = BindingId;
	auto Selected = MakeShared<FString>(GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetBinding(Id).ImportRoot);
	auto Error = MakeShared<FString>();
	FPathPickerConfig Config;
	Config.DefaultPath = *Selected;
	Config.bAllowReadOnlyFolders = false;
	Config.bAddDefaultPath = true;
	Config.OnPathSelected = FOnPathSelected::CreateLambda([Selected](const FString& Path) { *Selected = Path; });
	Window->SetContent(SNew(SVerticalBox)
	+ SVerticalBox::Slot().AutoHeight().Padding(8)
	[
		SNew(STextBlock).Text(NSLOCTEXT("RE2UE", "RootFolderForOriginalPathImportsFlatImportAsks", "Root folder for original-path imports; Flat Import asks for a separate target"))
	]
	+ SVerticalBox::Slot().FillHeight(1)
	[
		FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser")).Get().CreatePathPicker(Config)
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8)
	[
		SNew(STextBlock).Text_Lambda([Error] { return FText::FromString(*Error); })
	]
	+ SVerticalBox::Slot().AutoHeight().Padding(8)
	[
		SNew(SButton).Text(NSLOCTEXT("RE2UE", "Save", "Save")).OnClicked_Lambda([Id,Selected,Error,Weak=TWeakPtr<SWindow>(Window)]
		{
			auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
			auto Binding = Service->GetBinding(Id);
			Binding.ImportRoot = *Selected;
			if (Service->SetBinding(Binding, *Error))Weak.Pin()->RequestDestroyWindow();
			return FReply::Handled();
		})
	]);
	Windows.Add(Window);
	FSlateApplication::Get().AddWindow(Window);
}
