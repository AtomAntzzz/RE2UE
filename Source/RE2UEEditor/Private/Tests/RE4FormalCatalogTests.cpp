#include "Library/REAssetLibrary.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE4FormalCatalogTest, "RE2UE.RE4.Library.FormalCatalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRE4FormalCatalogTest::RunTest(const FString&)
{
	const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE4_LIBRARY"));
	if (Package.IsEmpty())
	{
		AddInfo(TEXT("Set RE2UE_TEST_RE4_LIBRARY to check the installed RE4 catalog."));
		return true;
	}
	FREAssetLibrary Library;
	FString Error;
	if (!Library.Load(Package, TEXT("RE4"), Error))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Installed catalog entries"), Library.Entries.Num(), 154021);
	TestTrue(TEXT("Chinese metadata available"), Library.HasLocalizedMetadata());
	FRELibraryQuery Query;
	Query.Types.Add(TEXT("mesh"));
	Query.bSearchAssetPaths = false;
	for (const auto& Sample : {
	         TPair<FString, FString>(TEXT("里昂"), TEXT("RE4|RE4|_chainsaw/character/ch/cha0/cha000/00/cha000_00.mesh||")),
	         TPair<FString, FString>(TEXT("红九"), TEXT("RE4|RE4|_chainsaw/character/wp/wp40/wp4002/00/wp4002_00.mesh||")),
	         TPair<FString, FString>(TEXT("Red9"), TEXT("RE4|RE4|_chainsaw/character/wp/wp40/wp4002/00/wp4002_00.mesh||")),
	         TPair<FString, FString>(TEXT("wp4002_00.mesh"), TEXT("RE4|RE4|_chainsaw/character/wp/wp40/wp4002/00/wp4002_00.mesh||"))})
	{
		Query.Search = Sample.Key;
		TestTrue(Sample.Key, Library.Query(Query).ContainsByPredicate([&](const auto& Entry) { return Entry->Key == Sample.Value; }));
	}
	Query.Search.Empty();
	Query.CatalogPath = TEXT("Characters/Leon");
	const auto Leon = Library.Query(Query);
	TestTrue(TEXT("Leon directory has models"), !Leon.IsEmpty());
	for (const auto& Entry : Leon)
	{
		TestEqual(TEXT("Chinese directory for Leon"), Entry->CategoryZhHans, FString(TEXT("角色/里昂")));
	}
	Query.CatalogPath.Empty();
	Query.Types = {TEXT("mesh"), TEXT("stmesh")};
	TestEqual(TEXT("Both visible model types"), Library.Query(Query).Num(), 7215);
	return true;
}

#include "UI/SREAssetBrowser.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Internationalization/Internationalization.h"
#include "Internationalization/Culture.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE4BrowserAcceptance, "RE2UE.RE4.Library.Browser", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FRE4BrowserAcceptance::RunTest(const FString&)
{
	const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE4_LIBRARY"));
	const FString Capture = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_RE4_BROWSER_CAPTURE"));
	if (Capture.IsEmpty() || Package.IsEmpty())
	{
		AddInfo(TEXT("Set RE2UE_RE4_BROWSER_CAPTURE and RE2UE_TEST_RE4_LIBRARY for the installed browser/RHI fixture."));
		return true;
	}
	auto& I18N = FInternationalization::Get();
	const FString PreviousLanguage = I18N.GetCurrentLanguage()->GetName();
	ON_SCOPE_EXIT { I18N.SetCurrentLanguage(PreviousLanguage); };
	auto Open = [&]()
	{
		auto Browser = SNew(SREAssetBrowser);
		if (Browser->Loading.IsValid())
		{
			Browser->Loading.Wait();
			Browser->Tick(FGeometry(), 0, 0);
		}
		Browser->LoadAssetLibrary(Package, false);
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
		return Browser;
	};
	const FString Path = TEXT("Weapons/Pistols");
	auto Folder = MakeShared<FREDirectory>();
	Folder->Path = Path;
	Folder->LibraryId = TEXT("RE4");
	bool bAddedFavorite = false;
	for (const TCHAR* Language : {TEXT("zh-Hans"), TEXT("en")})
	{
		const bool bChinese = FCString::Strcmp(Language, TEXT("zh-Hans")) == 0;
		I18N.SetCurrentLanguage(Language);
		auto Browser = Open();
		ON_SCOPE_EXIT { Browser->Shutdown(); };
		if (!TestTrue(TEXT("Opened formal library"), Browser->Library && Browser->Library->Game == TEXT("RE4"))) return false;
		TestEqual(TEXT("Language-specific folder"), Browser->Library->GetDisplayDirectory(Path), bChinese ? FString(TEXT("武器/手枪")) : Path);
		auto IsPistols = [&](const TSharedPtr<FREDirectory>& Item) { return Item->LibraryId == Folder->LibraryId && Item->Path == Path; };
		const bool bFavorite = Browser->Favorites.ContainsByPredicate(IsPistols);
		if (bChinese && !bFavorite)
		{
			Browser->ToggleFavorite(Folder);
			bAddedFavorite = true;
		}
		TestTrue(TEXT("Favorite available in this newly opened browser"), Browser->Favorites.ContainsByPredicate(IsPistols));
		ON_SCOPE_EXIT { if (!bChinese && bAddedFavorite) Browser->ToggleFavorite(Folder); };
		Browser->SelectDirectory(Folder, ESelectInfo::OnNavigation);
		Browser->SetViewType(EREAssetViewType::Grid);
		Browser->FilterValues[0].Reset();
		Browser->FilterValues[0].Add(TEXT("mesh"), true);
		Browser->ApplyFilters();
		const auto Box = Browser->AssetSearchRow->GetChildren()->GetChildAt(1);
		if (!TestEqual(TEXT("Asset search field"), Box->GetTypeAsString(), FString(TEXT("SSearchBox")))) return false;
		StaticCastSharedRef<SSearchBox>(Box)->SetText(FText::FromString(bChinese ? TEXT("红九") : TEXT("Red9")));
		const auto Red9 = Browser->Visible.FindByPredicate([](const auto& E) { return E->Key.EndsWith(TEXT("wp4002/00/wp4002_00.mesh||")); });
		if (!TestNotNull(TEXT("Search box shows the Red9 model"), Red9)) return false;
		TestEqual(TEXT("Language-specific card label"), (*Red9)->GetDisplayName(), FString(bChinese ? TEXT("红九") : TEXT("Red9")));
		auto Image = Browser->Thumbnails->Request(Package, Browser->Library->ThumbnailMember(**Red9));
		const double Deadline = FPlatformTime::Seconds() + 30;
		while (!Image->Brush && Image->Error.IsEmpty() && FPlatformTime::Seconds() < Deadline)
		{
			Browser->Thumbnails->Tick();
			FPlatformProcess::Sleep(.01f);
		}
		TestTrue(TEXT("Catalog thumbnail decoded for grid"), Image->Brush.IsValid());
		auto Window = SNew(SWindow).Title(FText::FromString(TEXT("RE Asset Browser"))).ClientSize(FVector2D(1120, 720))[Browser];
		FSlateApplication::Get().AddWindow(Window);
		FSlateApplication::Get().Tick();
		TArray<FColor> Pixels;
		FIntVector Size;
		if (TestTrue(TEXT("Capture RE Asset Browser"), FSlateApplication::Get().TakeScreenshot(Window, Pixels, Size)))
		{
			TArray64<uint8> Bytes;
			FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Bytes);
			TestTrue(TEXT("Write native browser screenshot"), FFileHelper::SaveArrayToFile(Bytes, *(Capture / (FString(Language) + TEXT(".png")))));
		}
		Window->RequestDestroyWindow();
	}
	return true;
}
