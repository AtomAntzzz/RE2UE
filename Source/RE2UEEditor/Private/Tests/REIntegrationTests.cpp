#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformFileManager.h"
#include "Internationalization/Culture.h"
#include "Integration/REContentBrowserDrop.h"
#include "Import/RETextureDecoder.h"
#include "IContentBrowserDataModule.h"
#include "ContentBrowserDataSubsystem.h"
#include "SSearchToggleButton.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Layout/SSplitter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDropTest, "RE2UE.Native.DropTargets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDropTest::RunTest(const FString&)
{
	auto Op = MakeShared<FREAssetDragDropOp>();
	auto* Data = IContentBrowserDataModule::Get().GetSubsystem();
	for (const auto& Pair : TArray<TPair<FString, bool>>{{TEXT("/Game/RE2UEAcceptance"), true}, {TEXT("/Engine/Materials"), false}, {TEXT("/Game/../Engine"), false}, {TEXT("/Unknown"), false}})
	{
		const TArray<FName> Paths{Data->ConvertInternalPathToVirtual(FName(Pair.Key))};
		TestEqual(*Pair.Key, FREContentBrowserDrop::CanAccept(Op, Paths), Pair.Value);
	}
	const FName Virtual = IContentBrowserDataModule::Get().GetSubsystem()->ConvertInternalPathToVirtual(FName(TEXT("/Game/RE2UEAcceptance")));
	TestTrue(TEXT("Actual Content Browser virtual path accepted"), FREContentBrowserDrop::CanAccept(Op, TArray<FName>{Virtual}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBC7Test, "RE2UE.Native.RealBC7", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBC7Test::RunTest(const FString&)
{
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Read fixed real BC7 fixture"), FFileHelper::LoadFileToArray(Bytes, *FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_BC7")))))
	{
		return false;
	}
	FImage Image;
	FString Error;
	if (!TestTrue(TEXT("Decode source BC7 through Oodle"), RE2UE::DecodeBC(Bytes, 512, 1024, PF_BC7, false, Image, Error, false)))
	{
		return false;
	}
	TestEqual(TEXT("Decoded width"), Image.SizeX, 512);
	TestEqual(TEXT("Decoded height"), Image.SizeY, 1024);
	TestEqual(TEXT("BGRA8 buffer length"), Image.RawData.Num(), int64(512 * 1024 * 4));
	TestFalse(TEXT("Truncated BC7 rejected"), RE2UE::DecodeBC(MakeArrayView(Bytes).Left(16), 512, 1024, PF_BC7, false, Image, Error, false));
	return true;
}

#include "Misc/AutomationTest.h"
#include "UI/SREAssetBrowser.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Input/Events.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBrowserInteractionTest, "RE2UE.Native.BrowserNavigationAndZoom", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBrowserInteractionTest::RunTest(const FString&)
{
	auto Browser = SNew(SREAssetBrowser);
	if (Browser->Loading.IsValid())
	{
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
	}
	if (!TestTrue(TEXT("Installed library loaded"), Browser->Library.IsValid()))
	{
		return false;
	}
	const int32 SavedPreset = Browser->ThumbnailPreset;
	const float SavedZoom = Browser->ZoomScale;
	const auto SavedRecent = Browser->RecentPaths;
	Browser->Navigate(TEXT("Items"));
	Browser->Navigate(TEXT("Equipment"));
	Browser->Navigate(TEXT("Equipment/Weapons"));
	const FModifierKeysState Alt(false, false, false, false, true, false, false, false, false);
	Browser->OnKeyDown(FGeometry(), FKeyEvent(EKeys::Left, Alt, 0, false, 0, 0));
	TestEqual(TEXT("Alt-left returns to previous category"), Browser->FilterQuery.CatalogPath, FString(TEXT("Equipment")));
	Browser->Navigate(TEXT("Characters"));
	Browser->OnKeyDown(FGeometry(), FKeyEvent(EKeys::Right, Alt, 0, false, 0, 0));
	TestEqual(TEXT("New navigation truncates forward history"), Browser->FilterQuery.CatalogPath, FString(TEXT("Characters")));
	const int32 HistoryCount = Browser->History.Num();
	Browser->Navigate(TEXT("Characters"));
	TestEqual(TEXT("Same category does not duplicate history"), Browser->History.Num(), HistoryCount);
	const auto CurrentLibrary = Browser->Library;
	Browser->LoadAssetLibrary(FPaths::ProjectSavedDir() / TEXT("RE2UE/does-not-exist.reassetlib"), false);
	Browser->Loading.Wait();
	Browser->Tick(FGeometry(), 0, 0);
	TestTrue(TEXT("Failed library load retains current library"), Browser->Library == CurrentLibrary);
	TestEqual(TEXT("Failed library load retains history"), Browser->History.Num(), HistoryCount);
	Browser->Navigate(TEXT(""));
	Browser->FilterValues[0].Add(TEXT("chain"), true);
	Browser->ApplyFilters();
	TestTrue(TEXT("Enabled filter limits source type"), !Browser->Visible.IsEmpty() && Browser->Visible.ContainsByPredicate([](const auto& E) { return E->Type == TEXT("chain"); }));
	TestFalse(TEXT("Enabled filter excludes meshes"), Browser->Visible.ContainsByPredicate([](const auto& E) { return E->Type == TEXT("mesh"); }));
	Browser->FilterValues[0].FindChecked(TEXT("chain")) = false;
	Browser->ApplyFilters();
	TestTrue(TEXT("Disabled filter remains pinned"), Browser->HasFilters());
	TestTrue(TEXT("Disabled filter restores meshes"), Browser->Visible.ContainsByPredicate([](const auto& E) { return E->Type == TEXT("mesh"); }));
	Browser->FilterValues[0].Reset();
	Browser->ApplyFilters();
	TestFalse(TEXT("Removed filter collapses filter column"), Browser->HasFilters());
	Browser->Navigate(TEXT("Items"));
	Browser->Navigate(TEXT("Equipment"));
	Browser->Navigate(TEXT("Items"));
	Browser->Navigate(TEXT("Equipment/Weapons"));
	Browser->MoveHistory(-1);
	const int32 RepeatedPathIndex = Browser->HistoryIndex;
	Browser->LoadAssetLibrary(Browser->Library->PackagePath, false);
	Browser->Loading.Wait();
	Browser->Tick(FGeometry(), 0, 0);
	TestEqual(TEXT("Reload preserves repeated-path history cursor"), Browser->HistoryIndex, RepeatedPathIndex);
	Browser->FilterValues[0].Add(TEXT("mesh"), true);
	Browser->ApplyFilters();
	Browser->TreeWidth = 900;
	Browser->FilterWidth = 500;
	Browser->Tick(FGeometry::MakeRoot(FVector2D(800, 500), FSlateLayoutTransform()), 0, 0);
	TestTrue(TEXT("Shrinking keeps asset pane usable"), Browser->TreeWidth + Browser->FilterWidth <= 500);
	Browser->TreeWidth = 230;
	Browser->FilterWidth = 180;
	Browser->FilterValues[0].Reset();
	Browser->ApplyFilters();
	Browser->ThumbnailPreset = 2;
	Browser->ZoomScale = .4f;
	Browser->UpdateThumbnailSize();
	const float Before = Browser->ThumbnailSize;
	const FModifierKeysState Ctrl(false, false, true, false, false, false, false, false, false);
	const TSet<FKey> Buttons;
	Browser->ZoomThumbnails(FGeometry(), FPointerEvent(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::MouseWheelAxis, 1, Ctrl));
	TestTrue(TEXT("Ctrl wheel increases thumbnail size"), Browser->ThumbnailSize > Before);
	const float Zoomed = Browser->ThumbnailSize;
	Browser->ZoomThumbnails(FGeometry(), FPointerEvent(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::MouseWheelAxis, 1, FModifierKeysState()));
	TestEqual(TEXT("Plain wheel only scrolls"), Browser->ThumbnailSize, Zoomed);
	Browser->SetThumbnailSize(5);
	Browser->ZoomThumbnails(FGeometry(), FPointerEvent(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::MouseWheelAxis, 1, Ctrl));
	TestEqual(TEXT("Zoom maximum"), Browser->ThumbnailSize, 160.f);
	Browser->ThumbnailPreset = 0;
	Browser->ZoomScale = 0;
	Browser->UpdateThumbnailSize();
	Browser->ZoomThumbnails(FGeometry(), FPointerEvent(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::MouseWheelAxis, -1, Ctrl));
	TestEqual(TEXT("Zoom minimum"), Browser->ThumbnailSize, 64.f);
	const FModifierKeysState CtrlShift(true, false, true, false, false, false, false, false, false);
	Browser->ZoomThumbnails(FGeometry(), FPointerEvent(0, FVector2D::ZeroVector, FVector2D::ZeroVector, Buttons, EKeys::MouseWheelAxis, 1, CtrlShift));
	TestEqual(TEXT("Ctrl Shift wheel moves one preset"), Browser->ThumbnailPreset, 1);
	Browser->ThumbnailPreset = SavedPreset;
	Browser->ZoomScale = SavedZoom;
	Browser->RecentPaths = SavedRecent;
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	GConfig->SetArray(*(TEXT("Browser.Recent.") + Browser->Library->Id), TEXT("Paths"), SavedRecent, Config);
	Browser->Shutdown();
	return true;
}
#include "UI/SRELibraryInstaller.h"
#include "Framework/Application/SlateApplication.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Layout/ArrangedChildren.h"
#include "Widgets/SBoxPanel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBrowserChromeLayoutTest, "RE2UE.UI.BrowserChromeLayout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBrowserChromeLayoutTest::RunTest(const FString&)
{
	auto Browser = SNew(SREAssetBrowser);
	Browser->NavigationRow->SlatePrepass(1.f);
	Browser->AssetSearchRow->SlatePrepass(1.f);
	for (float Width : {2000.f, 800.f, 350.f})
	{
		FArrangedChildren Nav(EVisibility::Visible), Search(EVisibility::Visible);
		Browser->NavigationRow->ArrangeChildren(FGeometry::MakeRoot(FVector2D(Width, 32), FSlateLayoutTransform()), Nav);
		Browser->AssetSearchRow->ArrangeChildren(FGeometry::MakeRoot(FVector2D(Width, 32), FSlateLayoutTransform()), Search);
		if (TestEqual(TEXT("Navigation has actions, back, forward, path, settings"), Nav.Num(), 5))
		{
			const float PathRight = Nav[3].Geometry.GetLocalPositionAtCoordinates(FVector2f::ZeroVector).X + Nav[3].Geometry.GetLocalSize().X;
			const float SettingsLeft = Nav[4].Geometry.GetLocalPositionAtCoordinates(FVector2f::ZeroVector).X;
			TestTrue(TEXT("Path uses the remaining row up to settings padding"), SettingsLeft - PathRight <= 10.f);
			TestTrue(TEXT("Toolbar stays within content width"), Nav[0].Geometry.GetLocalSize().X <= Nav[0].Widget->GetDesiredSize().X + 1.f);
			if (Width == 2000.f)
			{
				TestTrue(TEXT("Full width belongs to path, not blank toolbar space"), Nav[3].Geometry.GetLocalSize().X > 1400.f);
				TestEqual(TEXT("Wide toolbar retains full button content"), Nav[0].Geometry.GetLocalSize().X, Nav[0].Widget->GetDesiredSize().X);
			}
			if (Width == 350.f)
			{
				TestTrue(TEXT("Narrow layout still clips actions"), Nav[0].Geometry.GetLocalSize().X < Nav[0].Widget->GetDesiredSize().X);
			}
		}
		if (TestEqual(TEXT("Search row has filter, search, sort"), Search.Num(), 3))
		{
			TestTrue(TEXT("Asset search is capped at native 640"), Search[1].Geometry.GetLocalSize().X <= 640.f);
			if (Width == 2000.f)
			{
				TestEqual(TEXT("Wide search reaches 640"), Search[1].Geometry.GetLocalSize().X, 640.f);
			}
			if (Width == 350.f)
			{
				TestTrue(TEXT("Search shrinks in a narrow row"), Search[1].Geometry.GetLocalSize().X < 350.f);
			}
		}
	}
	Browser->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECollectionPersistenceTest, "RE2UE.UI.CollectionPersistence", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECollectionPersistenceTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests") / FGuid::NewGuid().ToString();
	const FString Path = Root / TEXT("Collections.json");
	ON_SCOPE_EXIT { FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*Path, false); IFileManager::Get().DeleteDirectory(*Root, false, true); };
	FRECollectionStore Store;
	FString Error;
	TestTrue(TEXT("Missing file is an empty collection store"), Store.Load(Path).IsEmpty());
	if (!TestTrue(TEXT("Create collection and initial membership"), Store.Create(TEXT("Game"), TEXT("First"), {TEXT("asset")}, Error))) return false;
	TestTrue(TEXT("Rename and save"), Store.Rename(TEXT("Game"), TEXT("First"), TEXT("Second"), Error));
	TestTrue(TEXT("Add and save membership"), Store.SetMembership(TEXT("Game"), TEXT("Second"), {TEXT("more")}, true, Error));
	TestTrue(TEXT("Remove and save membership"), Store.SetMembership(TEXT("Game"), TEXT("Second"), {TEXT("asset")}, false, Error));
	TestTrue(TEXT("Reload saved edits"), Store.Load(Path).IsEmpty());
	const auto Collection = Store.Find(TEXT("Game"), TEXT("Second"));
	if (!TestTrue(TEXT("Saved collection exists"), Collection.IsValid())) return false;
	TestTrue(TEXT("Only requested key remains"), Collection->AssetKeys.Num() == 1 && Collection->AssetKeys.Contains(TEXT("more")));
	if (!TestTrue(TEXT("Make destination read-only"), FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*Path, true))) return false;
	TestFalse(TEXT("Failed replacement is reported"), Store.Remove(TEXT("Game"), TEXT("Second"), Error));
	TestFalse(TEXT("Write failure has a reason"), Error.IsEmpty());
	TestTrue(TEXT("Failed replacement preserved in-memory state"), Store.Find(TEXT("Game"), TEXT("Second")).IsValid());
	TestTrue(TEXT("Failed replacement preserved disk state"), Store.Load(Path).IsEmpty() && Store.Find(TEXT("Game"), TEXT("Second")).IsValid());
	FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*Path, false);
	TestTrue(TEXT("Remove and save collection"), Store.Remove(TEXT("Game"), TEXT("Second"), Error));
	TestTrue(TEXT("Removed collection stays absent"), Store.Load(Path).IsEmpty() && Store.GetForLibrary(TEXT("Game")).IsEmpty());
	for (const FString Original : {FString(TEXT("[")), FString(TEXT(R"([{"Name":"First","LibraryId":"Game"},{"Name":"Bad","LibraryId":"Game","Assets":[42]}])"))})
	{
		if (!TestTrue(TEXT("Write damaged collection file"), FFileHelper::SaveStringToFile(Original, *Path))) return false;
		TestFalse(TEXT("Loading damaged collections gives a reason"), Store.Load(Path).IsEmpty());
		TestFalse(TEXT("Damaged collections cannot be overwritten"), Store.Create(TEXT("Game"), TEXT("New"), {}, Error));
		FString After;
		TestTrue(TEXT("Original damaged file preserved"), FFileHelper::LoadFileToString(After, *Path) && After == Original);
		TestTrue(TEXT("Partial entries are not published"), Store.GetForLibrary(TEXT("Game")).IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBrowserSourcesTest, "RE2UE.UI.BrowserSources", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBrowserSourcesTest::RunTest(const FString&)
{
	auto Browser = SNew(SREAssetBrowser);
	if (Browser->Loading.IsValid())
	{
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
	}
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	const FConfigFile SavedSettings = *GConfig->FindConfigFile(Config);
	// Exercise the actual Collections controls, including an empty library.
	Browser->bCollectionsExpanded = true;
	Browser->CollectionsFraction = .25f;
	Browser->bShowFavorites = true;
	Browser->bFavoritesExpanded = true;
	Browser->bSourcesExpanded = true;
	Browser->FavoritesFraction = .35f;
	Browser->Library = MakeShared<FREAssetLibrary>();
	Browser->Library->Id = TEXT("RE2UE_CollectionControlsFixture");
	const TSharedRef<SSplitter> SourcesSplitter = StaticCastSharedRef<SSplitter>(Browser->MakeSourcesPanel());
	TestEqual(TEXT("Favorites, paths and collections share one native splitter"), SourcesSplitter->GetChildren()->Num(), 3);
	Browser->BuildCollectionTree();
	TSharedPtr<SSearchToggleButton> CollectionToggle;
	TSharedPtr<SSearchBox> CollectionSearchBox;
	TFunction<void(const TSharedRef<SWidget>&)> FindCollectionSearch = [&](const TSharedRef<SWidget>& Widget)
	{
		if (Widget->GetType() == TEXT("SSearchToggleButton"))
		{
			CollectionToggle = StaticCastSharedRef<SSearchToggleButton>(Widget);
		}
		if (Widget->GetType() == TEXT("SSearchBox"))
		{
			CollectionSearchBox = StaticCastSharedRef<SSearchBox>(Widget);
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 I = 0; I < Children->Num(); ++I)
		{
			FindCollectionSearch(Children->GetChildAt(I));
		}
	};
	FindCollectionSearch(Browser->CollectionsArea.ToSharedRef());
	if (TestTrue(TEXT("Collections has native search toggle"), CollectionToggle.IsValid()) && TestTrue(TEXT("Collections has search box"), CollectionSearchBox.IsValid()))
	{
		CollectionSearchBox->SlatePrepass(1.f);
		TestEqual(TEXT("Collection search initially hidden"), CollectionSearchBox->GetVisibility(), EVisibility::Collapsed);
		CollectionToggle->SetExpanded(true);
		CollectionSearchBox->SlatePrepass(1.f);
		TestEqual(TEXT("Toggle reveals collection search"), CollectionSearchBox->GetVisibility(), EVisibility::Visible);
		CollectionSearchBox->SetText(FText::FromString(TEXT("NoMatch")));
		CollectionToggle->SetExpanded(false);
		CollectionSearchBox->SlatePrepass(1.f);
		TestEqual(TEXT("Hiding search collapses its widget"), CollectionSearchBox->GetVisibility(), EVisibility::Collapsed);
		TestTrue(TEXT("Hiding search clears collection filter"), Browser->CollectionSearch.IsEmpty());
		CollectionToggle->SetExpanded(true);
		Browser->CollectionsArea->SetExpanded(false);
		TestFalse(TEXT("Collapsing Collections also collapses search"), CollectionToggle->IsExpanded());
		CollectionToggle->SetExpanded(true);
		TestTrue(TEXT("Showing search expands Collections"), Browser->CollectionsArea->IsExpanded());
		CollectionToggle->SetExpanded(false);
	}
	const FGeometry SplitterGeometry = FGeometry::MakeRoot(FVector2D(300, 800), FSlateLayoutTransform());
	auto DragDivider = [&](int32 SlotIndex, float Distance)
	{
		SourcesSplitter->SlatePrepass(1.f);
		FArrangedChildren Before(EVisibility::Visible);
		SourcesSplitter->ArrangeChildren(SplitterGeometry, Before);
		const FVector2D Start(150, Before[SlotIndex].Geometry.GetAbsolutePosition().Y + Before[SlotIndex].Geometry.GetLocalSize().Y + 1);
		const FVector2D End = Start + FVector2D(0, Distance);
		const TSet<FKey> Buttons{EKeys::LeftMouseButton};
		SourcesSplitter->OnMouseMove(SplitterGeometry, FPointerEvent(0, Start, Start, {}, EKeys::Invalid, 0, FModifierKeysState()));
		TestTrue(TEXT("Expanded divider accepts mouse drag"),
		    SourcesSplitter->OnMouseButtonDown(SplitterGeometry, FPointerEvent(0, Start, Start, Buttons, EKeys::LeftMouseButton, 0, FModifierKeysState())).IsEventHandled());
		SourcesSplitter->OnMouseMove(SplitterGeometry, FPointerEvent(0, End, Start, Buttons, EKeys::Invalid, 0, FModifierKeysState()));
		SourcesSplitter->OnMouseButtonUp(SplitterGeometry, FPointerEvent(0, End, End, {}, EKeys::LeftMouseButton, 0, FModifierKeysState()));
		SourcesSplitter->SlatePrepass(1.f);
		FArrangedChildren After(EVisibility::Visible);
		SourcesSplitter->ArrangeChildren(SplitterGeometry, After);
		TestTrue(TEXT("Dragging resizes the pane by the mouse distance"),
		    FMath::IsNearlyEqual(After[SlotIndex].Geometry.GetLocalSize().Y - Before[SlotIndex].Geometry.GetLocalSize().Y, Distance, 1.f));
		const int32 UnchangedIndex = SlotIndex == 0 ? 2 : 0;
		TestTrue(TEXT("Dragging one boundary leaves the third pane unchanged"),
		    FMath::IsNearlyEqual(After[UnchangedIndex].Geometry.GetLocalSize().Y, Before[UnchangedIndex].Geometry.GetLocalSize().Y, 1.f));
		float SavedFraction = 0;
		GConfig->GetFloat(TEXT("Browser"), TEXT("CollectionsFraction"), SavedFraction, Config);
		TestEqual(TEXT("Resized collection fraction persisted"), SavedFraction, Browser->CollectionsFraction);
		GConfig->GetFloat(TEXT("Browser"), TEXT("FavoritesFraction"), SavedFraction, Config);
		TestEqual(TEXT("Resized favorite fraction persisted"), SavedFraction, Browser->FavoritesFraction);
	};
	// Empty panels follow the same native resizing rules as populated panels.
	Browser->Favorites.Reset();
	DragDivider(0, 40.f);
	DragDivider(1, -40.f);
	FString CollectionError;
	const FString Fixture = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests") / FGuid::NewGuid().ToString();
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Fixture, false, true); };
	Browser->Collections.Load(Fixture / TEXT("Collections.json"));
	TestTrue(TEXT("Create fixture collection"), Browser->Collections.Create(Browser->Library->Id, TEXT("Test"), {}, CollectionError));
	Browser->BuildCollectionTree();
	DragDivider(1, -40.f);
	for (int32 Mask = 0; Mask < 8; ++Mask)
	{
		Browser->FavoritesArea->SetExpanded((Mask & 1) != 0);
		Browser->SourcesArea->SetExpanded((Mask & 2) != 0);
		Browser->CollectionsArea->SetExpanded((Mask & 4) != 0);
		SourcesSplitter->SlatePrepass(1.f);
		FArrangedChildren Arranged(EVisibility::Visible);
		SourcesSplitter->ArrangeChildren(SplitterGeometry, Arranged);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const bool bExpanded = (Mask & (1 << Index)) != 0;
			TestEqual(TEXT("Only expanded source panes can resize"), SourcesSplitter->SlotAt(Index).CanBeResized(), bExpanded);
			if (!bExpanded)
			{
				TestTrue(TEXT("Collapsed source pane only takes header height"), Arranged[Index].Geometry.GetLocalSize().Y < 80);
			}
		}
	}
	Browser->FavoritesArea->SetExpanded(true);
	Browser->SourcesArea->SetExpanded(true);
	Browser->CollectionsArea->SetExpanded(true);
	auto A = MakeShared<FREDirectory>();
	A->LibraryId = TEXT("RE2UE_SourcesFixtureA");
	auto B = MakeShared<FREDirectory>();
	B->LibraryId = TEXT("RE2UE_SourcesFixtureB");
	auto Parent = MakeShared<FREDirectory>();
	Parent->LibraryId = A->LibraryId;
	Parent->Path = TEXT("Characters");
	auto Hero = MakeShared<FREDirectory>();
	Hero->LibraryId = A->LibraryId;
	Hero->Path = TEXT("Characters/Hero");
	auto Items = MakeShared<FREDirectory>();
	Items->LibraryId = A->LibraryId;
	Items->Path = TEXT("Items");
	Parent->Children = {Hero};
	A->Children = {Parent, Items};
	Browser->Roots = {A, B};
	Browser->Library = MakeShared<FREAssetLibrary>();
	Browser->Library->Id = A->LibraryId;
	Browser->Library->Directories = {Parent->Path, Hero->Path, Items->Path};
	Browser->RefreshDirectoryFilter();
	Browser->Tree->SetItemExpansion(A, true);
	Browser->DirectorySearchChanged(FText::FromString(TEXT("hero")));
	TestEqual(TEXT("Search retains only matching library"), Browser->FilteredRoots.Num(), 1);
	TestTrue(TEXT("Search retains ancestor chain"), Browser->MatchingDirectories.Contains(A) && Browser->MatchingDirectories.Contains(Parent) && Browser->MatchingDirectories.Contains(Hero));
	TestFalse(TEXT("Unrelated branch excluded"), Browser->MatchingDirectories.Contains(Items));
	TestTrue(TEXT("Matching ancestors expanded"), Browser->Tree->IsItemExpanded(Parent));
	Browser->DirectorySearchChanged(FText::GetEmpty());
	TestEqual(TEXT("Clearing search restores all libraries"), Browser->FilteredRoots.Num(), 2);
	TestFalse(TEXT("Clearing search restores prior expansion"), Browser->Tree->IsItemExpanded(Parent));
	Browser->DirectorySearchChanged(FText::FromString(TEXT("no-such-directory")));
	TestTrue(TEXT("No search match is empty"), Browser->FilteredRoots.IsEmpty());
	Browser->DirectorySearchChanged(FText::GetEmpty());
	GConfig->EmptySection(*(TEXT("Browser.Favorites.") + A->LibraryId), Config);
	GConfig->EmptySection(*(TEXT("Browser.Favorites.") + B->LibraryId), Config);
	Browser->RefreshFavorites();
	Browser->ToggleFavorite(Hero);
	auto OtherHero = MakeShared<FREDirectory>();
	OtherHero->LibraryId = B->LibraryId;
	OtherHero->Path = Hero->Path;
	Browser->ToggleFavorite(OtherHero);
	Browser->RefreshFavorites();
	TestEqual(TEXT("Same path in two libraries remains two favorites"), Browser->Favorites.Num(), 2);
	TArray<FString> SavedPaths;
	GConfig->GetArray(*(TEXT("Browser.Favorites.") + A->LibraryId), TEXT("Paths"), SavedPaths, Config);
	TestTrue(TEXT("Favorite persisted under its library"), SavedPaths.Contains(Hero->Path));
	Browser->FavoriteSearch = B->LibraryId;
	Browser->FilterFavorites();
	TestEqual(TEXT("Favorites search filters libraries"), Browser->VisibleFavorites.Num(), 1);
	Browser->FavoriteSearch.Reset();
	Browser->FilterFavorites();
	Browser->SelectDirectory(Hero, ESelectInfo::OnMouseClick);
	TestEqual(TEXT("Favorite navigates to category"), Browser->FilterQuery.CatalogPath, Hero->Path);
	Browser->ToggleFavorite(Hero);
	TestEqual(TEXT("Removing a favorite retains the other library"), Browser->Favorites.Num(), 1);
	TestEqual(TEXT("Other library favorite identity"), Browser->Favorites[0]->LibraryId, B->LibraryId);
	Browser->Shutdown();
	*GConfig->FindConfigFile(Config) = SavedSettings;
	GConfig->FindConfigFile(Config)->Write(Config);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBrowserToolbarLayoutTest, "RE2UE.UI.BrowserToolbarClipping", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBrowserToolbarLayoutTest::RunTest(const FString&)
{
	auto Browser = SNew(SREAssetBrowser);
	TSharedPtr<SWidget> Toolbar, ToolbarRoot;
	TFunction<void(const TSharedRef<SWidget>&)> FindToolbar = [&](const TSharedRef<SWidget>& Widget)
	{
		if (Widget->GetType() == TEXT("SMultiBoxWidget"))
		{
			ToolbarRoot = Widget;
		}
		if (Widget->GetType() == TEXT("SClippingHorizontalBox"))
		{
			Toolbar = Widget;
			return;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 I = 0; I < Children->Num() && !Toolbar; ++I)
		{
			FindToolbar(Children->GetChildAt(I));
		}
	};
	FindToolbar(Browser);
	if (TestTrue(TEXT("Find actual browser toolbar"), Toolbar.IsValid()))
	{
		Toolbar->SlatePrepass(1.f);
		TestEqual(TEXT("Toolbar clips painting at its bounds"), ToolbarRoot->GetClipping(), EWidgetClipping::ClipToBounds);
		FArrangedChildren Wide(EVisibility::Visible);
		Toolbar->ArrangeChildren(FGeometry::MakeRoot(FVector2D(1000, 40), FSlateLayoutTransform()), Wide);
		TestEqual(TEXT("Exactly four action widgets, no overflow button"), Wide.Num(), 4);
		// Cut through the middle of each button: keep its geometry, crop only the pixels outside the panel.
		for (int32 CutIndex = 0; CutIndex < Wide.Num(); ++CutIndex)
		{
			const auto& Cut = Wide[CutIndex].Geometry;
			const float Width = Cut.GetLocalPositionAtCoordinates(FVector2f::ZeroVector).X + Cut.GetLocalSize().X * .5f;
			FArrangedChildren Narrow(EVisibility::Visible);
			Toolbar->ArrangeChildren(FGeometry::MakeRoot(FVector2D(Width, 40), FSlateLayoutTransform()), Narrow);
			TestEqual(FString::Printf(TEXT("Partial button %d is not removed"), CutIndex), Narrow.Num(), Wide.Num());
			for (int32 I = 0; I < Narrow.Num() && I < Wide.Num(); ++I)
			{
				TestTrue(TEXT("Button identity is retained"), Narrow[I].Widget == Wide[I].Widget);
				TestEqual(TEXT("Button does not shrink"), Narrow[I].Geometry.GetLocalSize(), Wide[I].Geometry.GetLocalSize());
				TestEqual(TEXT("Button stays in the same row and position"),
				    Narrow[I].Geometry.GetLocalPositionAtCoordinates(FVector2f::ZeroVector),
				    Wide[I].Geometry.GetLocalPositionAtCoordinates(FVector2f::ZeroVector));
			}
		}
		FArrangedChildren Restored(EVisibility::Visible);
		Toolbar->ArrangeChildren(FGeometry::MakeRoot(FVector2D(1000, 40), FSlateLayoutTransform()), Restored);
		TestEqual(TEXT("Expanding restores all four buttons"), Restored.Num(), 4);
	}
	Browser->Shutdown();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREInstallerVisualTest, "RE2UE.UI.InstallerVisualFixture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREInstallerVisualTest::RunTest(const FString&)
{
	if (!FApp::CanEverRender())
	{
		AddInfo(TEXT("Visual fixture requires a rendering editor; not captured under NullRHI."));
		return true;
	}
	auto Installer = SNew(SRELibraryInstaller);
	const auto ConfiguredCards = Installer->Cards;
	for (const auto& Card : ConfiguredCards)
	{
		Card->Job->Cancel();
		Card->Job = MakeShared<FRELibraryDownload>();
		Card->Job->Status = TEXT("可下载");
		TestTrue(*Card->Info.Id, IFileManager::Get().FileExists(*Card->Thumbnail->GetResourceName().ToString()) && IFileManager::Get().FileExists(*Card->Screenshot->GetResourceName().ToString()));
		TestNotEqual(TEXT("Card and detail use separate files"), Card->Thumbnail->GetResourceName(), Card->Screenshot->GetResourceName());
	}
	Installer->Cards.Reset();
	Installer->VisibleCards.Reset();
	Installer->Selected.Reset();
	for (int32 I = 0; I < 2; ++I)
	{
		auto Card = MakeShared<SRELibraryInstaller::FCard>();
		Card->Info.Id = I == 0 ? TEXT("FixtureA") : TEXT("FixtureB");
		Card->Info.Name = I == 0 ? TEXT("Fixture A — long library display name for clipping verification") : TEXT("Fixture B (test data)");
		Card->Job = MakeShared<FRELibraryDownload>();
		Card->Job->Status = TEXT("可下载");
		Card->Thumbnail = ConfiguredCards[I]->Thumbnail;
		Card->Screenshot = ConfiguredCards[I]->Screenshot;
		Installer->Cards.Add(Card);
	}
	Installer->VisibleCards = Installer->Cards;
	Installer->Selected = Installer->Cards[0];
	Installer->TileView->RequestListRefresh();
	Installer->TileView->SetSelection(Installer->Selected);
	auto Window = SNew(SWindow).Title(FText::FromString(TEXT("RE2UE UI fixture — synthetic states"))).ClientSize(FVector2D(900, 500))[Installer];
	FSlateApplication::Get().AddWindow(Window);
	const FString Output = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/2026-10-30-library-art/ui");
	IFileManager::Get().MakeDirectory(*Output, true);
	const TCHAR* Names[] = {TEXT("available"), TEXT("querying"), TEXT("downloading"), TEXT("installed"), TEXT("update"), TEXT("failed")};
	const TCHAR* Labels[] = {TEXT("可下载"), TEXT("读取上游版本信息…"), TEXT("下载中 50%"), TEXT("已安装 · 测试夹具"), TEXT("可更新 · 测试夹具"), TEXT("更新状态未知：测试失败状态")};
	for (int32 I = 0; I < 6; ++I)
	{
		auto& Job = *Installer->Cards[0]->Job;
		Job.bBusy = I == 1 || I == 2;
		Job.bInstalled = I == 3 || I == 4;
		Job.bUpdateAvailable = I == 4;
		Job.bFailed = I == 5;
		Job.Received = I == 2 ? 50 : 0;
		Job.Total = I == 2 ? 100 : 0;
		Job.Status = Labels[I];
		FSlateApplication::Get().Tick();
		TArray<FColor> Pixels;
		FIntVector Size;
		if (TestTrue(Names[I], FSlateApplication::Get().TakeScreenshot(Window, Pixels, Size)))
		{
			TArray64<uint8> PNG;
			FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, PNG);
			TestTrue(TEXT("Write fixture PNG"), FFileHelper::SaveArrayToFile(PNG, *(Output / (FString(TEXT("fixture-")) + Names[I] + TEXT(".png")))));
		}
	}
	Installer->Cards[0]->Job->bBusy = false;
	Installer->TileView->SetSelection(Installer->Cards[1]);
	TestTrue(TEXT("Selecting second card updates detail context"), Installer->Selected == Installer->Cards[1]);
	TestEqual(TEXT("Second card retains its own status"), Installer->Selected->Job->Status, FString(TEXT("可下载")));
	Installer->Cards = ConfiguredCards;
	Installer->VisibleCards = ConfiguredCards;
	Installer->TileView->RequestListRefresh();
	for (const auto& Card : ConfiguredCards)
	{
		Installer->TileView->SetSelection(Card);
		Installer->TileView->RequestScrollIntoView(Card);
		TestTrue(TEXT("Detail follows selected library"), Installer->Selected == Card);
		FSlateApplication::Get().Tick();
		TArray<FColor> Pixels;
		FIntVector Size;
		if (TestTrue(*Card->Info.Id, FSlateApplication::Get().TakeScreenshot(Window, Pixels, Size)))
		{
			TArray64<uint8> PNG;
			FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, PNG);
			TestTrue(TEXT("Write library art PNG"), FFileHelper::SaveArrayToFile(PNG, *(Output / (Card->Info.Id + TEXT(".png")))));
		}
	}
	Window->SetRequestDestroyWindowOverride(FRequestDestroyWindowOverride());
	Window->RequestDestroyWindow();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBrowserStartupTest, "RE2UE.UI.BrowserStartup", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBrowserStartupTest::RunTest(const FString&)
{
	auto Browser = SNew(SREAssetBrowser);
	if (Browser->Loading.IsValid())
	{
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
	}
	const FString LegacyPackage = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_V3_INDEX_PACKAGE"));
	if (!LegacyPackage.IsEmpty())
	{
		FREAssetLibrary Cached;
		Cached.PackagePath = LegacyPackage;
		Cached.Id = FPaths::GetBaseFilename(LegacyPackage);
		if (TestTrue(TEXT("Existing v3 index is usable without invalidating validation results"), Cached.ReadCache(LegacyPackage + TEXT(".index"))))
		{
			TestFalse(TEXT("Existing index contains assets"), Cached.Entries.IsEmpty());
			AddInfo(FString::Printf(TEXT("Read existing index for %s with %d entries"), *Cached.Id, Cached.Entries.Num()));
		}
	}
	const FString OnimushaPackage = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_ONIMUSHA_BILINGUAL_PACKAGE"));
	if (!OnimushaPackage.IsEmpty())
	{
		Browser->LoadAssetLibrary(OnimushaPackage, false);
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
		if (TestTrue(TEXT("Opened the requested formal library"), Browser->Library.IsValid() && Browser->Library->PackagePath == OnimushaPackage))
		{
			FRELibraryQuery Query;
			Query.CatalogPath = TEXT("Characters/Miyamoto Musashi");
			Query.bSearchAssetPaths = false;
			Query.Search = TEXT("ch001_00_10.mesh");
			const auto Matches = Browser->Library->Query(Query);
			if (TestEqual(TEXT("Head found by its source basename"), Matches.Num(), 1))
			{
				const auto& Head = Matches[0];
				TestEqual(TEXT("English head name"), Head->DisplayName, FString(TEXT("Miyamoto Musashi · Head")));
				TestEqual(TEXT("Chinese head name"), Head->DisplayNameZhHans, FString(TEXT("宫本武藏 · 头部")));
				for (const FString& Term : {Head->DisplayName, Head->DisplayNameZhHans, FString(TEXT("Musashi Miyamoto"))})
				{
					Query.Search = Term;
					TestTrue(TEXT("Find the same head using ") + Term, Browser->Library->Query(Query).Contains(Head));
				}
			}
			AddInfo(FString::Printf(TEXT("Opened %s with %d entries"), *OnimushaPackage, Browser->Library->Entries.Num()));
		}
	}
	const FString Dmc5Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_BROWSER_PACKAGE"));
	if (!Dmc5Package.IsEmpty())
	{
		Browser->LoadAssetLibrary(Dmc5Package, false);
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
		if (!TestTrue(TEXT("Opened installed DMC5 library"), Browser->Library.IsValid() && Browser->Library->PackagePath == Dmc5Package)) return false;
		TestEqual(TEXT("All catalog entries retained"), Browser->Library->Entries.Num(), 60573);
		const FString OriginalLanguage = FInternationalization::Get().GetCurrentLanguage()->GetName();
		const FString Evidence = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DMC5_UI_CAPTURE"));
		for (const FString Culture : {FString(TEXT("en")), FString(TEXT("zh-Hans"))})
		{
			FInternationalization::Get().SetCurrentLanguage(Culture);
			Browser->Navigate(TEXT("Characters/Nero"));
			FRELibraryQuery Query;
			Query.CatalogPath = TEXT("Characters/Nero");
			Query.Types = {TEXT("mesh")};
			Query.bSearchAssetPaths = false;
			for (const FString Term : {FString(TEXT("Nero · Cutscene Head")), FString(TEXT("尼禄 · 过场头部")), FString(TEXT("pl0000_11"))})
			{
				Query.Search = Term;
				const auto Matches = Browser->Library->Query(Query);
				if (TestEqual(TEXT("Source and bilingual search return both cutscene mesh variants: ") + Term, Matches.Num(), 2))
				{
					TestEqual(TEXT("Localized card label"), Matches[0]->GetDisplayName(), FString(Culture == TEXT("en") ? TEXT("Nero · Cutscene Head") : TEXT("尼禄 · 过场头部")));
					TestTrue(TEXT("Separate source identity"), Matches[0]->Key != Matches[1]->Key);
				}
			}
			Query.CatalogPath = TEXT("Weapons/Swords");
			for (const FString Term : {FString(TEXT("Red Queen")), FString(TEXT("绯红女皇")), FString(TEXT("wp00_001.mesh"))})
			{
				Query.Search = Term;
				const auto Matches = Browser->Library->Query(Query);
				TestTrue(TEXT("Gallery weapon found by ") + Term, Matches.ContainsByPredicate([](const auto& Entry){ return Entry->Path == TEXT("character/weapon/wp00_001/wp00_001.mesh"); }));
			}
			Browser->SetViewType(EREAssetViewType::Grid);
			if (!Evidence.IsEmpty())
			{
				auto Window = SNew(SWindow).Title(FText::FromString(TEXT("RE Asset Browser — DMC5"))).ClientSize(FVector2D(1250, 780))[Browser];
				FSlateApplication::Get().AddWindow(Window);
				for (int32 Frame = 0; Frame < 30; ++Frame)
				{
					Browser->Thumbnails->Tick();
					FSlateApplication::Get().Tick();
					FPlatformProcess::Sleep(.02f);
				}
				TArray<FColor> Pixels;
				FIntVector Size;
				if (TestTrue(TEXT("Capture live DMC5 browser"), FSlateApplication::Get().TakeScreenshot(Window, Pixels, Size)))
				{
					TArray64<uint8> Png;
					FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
					TestTrue(TEXT("Save localized browser"), FFileHelper::SaveArrayToFile(Png, *(Evidence / (Culture + TEXT(".png")))));
				}
				Window->SetContent(SNullWidget::NullWidget);
				Window->RequestDestroyWindow();
				FSlateApplication::Get().Tick();
			}
		}
		FInternationalization::Get().SetCurrentLanguage(OriginalLanguage);
	}
	// Full prepass/arrange of the browser, as happens when the editor restores its layout.
	Browser->SlatePrepass(1.f);
	FArrangedChildren Arranged(EVisibility::Visible);
	Browser->ArrangeChildren(FGeometry::MakeRoot(FVector2D(1600, 900), FSlateLayoutTransform()), Arranged);
	Browser->Shutdown();
	return true;
}
