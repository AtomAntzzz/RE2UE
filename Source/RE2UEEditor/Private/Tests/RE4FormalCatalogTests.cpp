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
		if (Entry->Category == Query.CatalogPath)
		{
			TestEqual(TEXT("Chinese directory for Leon"), Entry->CategoryZhHans, FString(TEXT("角色/里昂")));
		}
		else
		{
			TestTrue(TEXT("Leon costume retains its translated subdirectory"), Entry->CategoryZhHans.StartsWith(TEXT("角色/里昂/")));
		}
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
#include "Widgets/Images/SImage.h"
#include "Textures/SlateIcon.h"
#include "Library/RE2UEBrowserSettings.h"
#include "UObject/UnrealType.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"

class FREBrowserIconProbe : public SImage
{
public:
	static const FSlateBrush* Brush(const SImage& Image)
	{
		auto Attribute = (Image.*(&FREBrowserIconProbe::GetImageAttribute))();
		Attribute.UpdateValue();
		return Attribute.Get();
	}
};

class FRE4BrowserAcceptance : public FAutomationTestBase
{
public:
	using FAutomationTestBase::FAutomationTestBase;
protected:
	bool CheckBrowser(const FString& Game, const FString& Path, const FString& PathZh, const FString& Sample, const FString& English, const FString& Chinese);
};

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRE4InstalledBrowser, FRE4BrowserAcceptance, "RE2UE.RE4.Library.Browser", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE4InstalledBrowser::RunTest(const FString&)
{
	return CheckBrowser(TEXT("RE4"), TEXT("Weapons/Pistols"), TEXT("武器/手枪"), TEXT("wp4002/00/wp4002_00.mesh||"), TEXT("Red9"), TEXT("红九"));
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRE9InstalledBrowser, FRE4BrowserAcceptance, "RE2UE.RE9.Library.Browser", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9InstalledBrowser::RunTest(const FString&)
{
	return CheckBrowser(TEXT("RE9"), TEXT("Characters/Leon/Default"), TEXT("角色/里昂/默认"), TEXT("0100/01/00/ch0100_01_00.mesh||"), TEXT("Leon Default (R Arm) 00"), TEXT("里昂 默认 （右臂） 00"));
}

bool FRE4BrowserAcceptance::CheckBrowser(const FString& Game, const FString& Path, const FString& PathZh, const FString& Sample, const FString& English, const FString& Chinese)
{
	const FString Package = FPlatformMisc::GetEnvironmentVariable(*(TEXT("RE2UE_TEST_") + Game + TEXT("_LIBRARY")));
	const FString Capture = FPlatformMisc::GetEnvironmentVariable(*(TEXT("RE2UE_") + Game + TEXT("_BROWSER_CAPTURE")));
	if (Capture.IsEmpty() || Package.IsEmpty())
	{
		AddInfo(TEXT("Installed browser fixture not configured."));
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
	auto Folder = MakeShared<FREDirectory>();
	Folder->Path = Path;
	Folder->LibraryId = Game;
	bool bAddedFavorite = false;
	for (const TCHAR* Language : {TEXT("zh-Hans"), TEXT("en")})
	{
		const bool bChinese = FCString::Strcmp(Language, TEXT("zh-Hans")) == 0;
		I18N.SetCurrentLanguage(Language);
		auto Browser = Open();
		ON_SCOPE_EXIT { Browser->Shutdown(); };
		if (!TestTrue(TEXT("Opened formal library"), Browser->Library && Browser->Library->Game == Game)) return false;
		const FString Phase = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_RE9_STATE_PHASE"));
		const bool bRetail = Game == TEXT("RE9");
		const FString Collection = TEXT("RE9 Build 23634047 acceptance");
		const FString SourceKey = TEXT("RE9|RE9|character/ch/ch01/0100/01/00/ch0100_01_00.mesh||");
		if (bRetail)
		{
			const auto Installed = Browser->GetInstalledLibraries();
			for (const TCHAR* Id : {TEXT("DD2"), TEXT("DMC5"), TEXT("MHWILDS"), TEXT("ONIMUSHA"), TEXT("PRAGMATA"), TEXT("RE4"), TEXT("RE9")})
			{
				TestEqual(Id, Installed.FilterByPredicate([&](const auto& Lib) { return Lib.Id == Id; }).Num(), 1);
			}
			{
				auto* Settings = GetMutableDefault<URE2UEBrowserSettings>();
				const auto Original = Settings->DefaultVisibleAssetTypes;
				FPropertyChangedEvent Changed(FindFProperty<FProperty>(Settings->GetClass(), GET_MEMBER_NAME_CHECKED(URE2UEBrowserSettings, DefaultVisibleAssetTypes)));
				ON_SCOPE_EXIT
				{
					Settings->DefaultVisibleAssetTypes = Original;
					Settings->OnSettingChanged().Broadcast(Settings, Changed);
				};
				Settings->DefaultVisibleAssetTypes = {TEXT("strands"), TEXT("mot"), TEXT("scn")};
				Settings->OnSettingChanged().Broadcast(Settings, Changed);
				Browser->Navigate(FString());
				Browser->FilterQuery.bRecursive = true;
				Browser->FilterValues[0].Reset();
				for (const TCHAR* Type : {TEXT("strands"), TEXT("mot")}) Browser->FilterValues[0].Add(Type, true);
				Browser->ApplyFilters();
				for (const TCHAR* Type : {TEXT("strands"), TEXT("mot")})
				{
					TestTrue(Type, Browser->Visible.ContainsByPredicate([&](const auto& E) { return E->Type == Type; }));
				}
				TestFalse(TEXT("Two-type filter excludes scenes"), Browser->Visible.ContainsByPredicate([](const auto& E) { return E->Type == TEXT("scn"); }));
				Browser->FilterValues[0].Add(TEXT("scn"), true);
				Browser->ApplyFilters();
				TestTrue(TEXT("Project defaults expose all three types"), Browser->Visible.Num() > 6300);
				for (const TCHAR* Type : {TEXT("strands"), TEXT("scn"), TEXT("mot")})
				{
					const auto* Match = Browser->Library->Entries.FindByPredicate([&](const auto& E) { return E->Type == Type && (E->Type != TEXT("strands") || E->Path.Contains(TEXT("ch0253"))) && (E->Type != TEXT("scn") || E->Path == TEXT("develop/autoplay/scene/autoplay.scn")); });
					if (!TestNotNull(Type, Match)) return false;
					auto Row = Browser->MakeListRow(*Match, Browser->AssetListView.ToSharedRef())->AsWidget();
					const FSlateBrush* Expected = (*Match)->Type == TEXT("strands")
					    ? FSlateIcon(TEXT("Groom"), TEXT("ClassIcon.GroomAsset")).GetIcon()
					    : FAppStyle::GetBrush((*Match)->Type == TEXT("scn") ? TEXT("ClassIcon.World") : TEXT("ClassIcon.AnimSequence"));
					TArray<TSharedRef<SWidget>> Pending{Row};
					bool bIcon = false;
					while (!Pending.IsEmpty() && !bIcon)
					{
						const auto Widget = Pending.Pop();
						if (Widget->GetTypeAsString() == TEXT("SImage")) bIcon = FREBrowserIconProbe::Brush(*StaticCastSharedRef<SImage>(Widget)) == Expected;
						auto* Children = Widget->GetChildren();
						for (int32 Index = 0; Index < Children->Num(); ++Index) Pending.Add(Children->GetChildAt(Index));
					}
					TestTrue(FString(Type) + TEXT(" native icon"), bIcon);
					const auto ToolTip = Row->GetToolTip();
					if (TestTrue(TEXT("Native card has tooltip"), ToolTip.IsValid()))
					{
						ToolTip->OnOpening();
						TestFalse(TEXT("Tooltip resolves the installed source key"), ToolTip->IsEmpty());
						ToolTip->OnClosed();
					}
				}
			}
			Browser->LoadAssetLibrary(Browser->Library->PackagePath, false);
			Browser->Loading.Wait();
			Browser->Tick(FGeometry(), 0, 0);
			if (!TestTrue(TEXT("Reload preserves the installed source key"), Browser->Library && Browser->Library->ByKey.Contains(SourceKey))) return false;
			if (Phase == TEXT("write") && bChinese)
			{
				FString Error;
				TestTrue(TEXT("Store collection with selected card"), Browser->Collections.Create(Game, Collection, {SourceKey}, Error));
			}
			else if (Phase == TEXT("read"))
			{
				auto Saved = Browser->Collections.Find(Game, Collection);
				TestTrue(TEXT("Independent process loaded collection membership"), Saved && Saved->AssetKeys.Contains(SourceKey));
				if (!bChinese)
				{
					FString Error;
					TestTrue(TEXT("Remove acceptance collection"), Browser->Collections.Remove(Game, Collection, Error));
				}
			}
		}
		TestEqual(TEXT("Language-specific folder"), Browser->Library->GetDisplayDirectory(Path), bChinese ? PathZh : Path);
		auto IsPistols = [&](const TSharedPtr<FREDirectory>& Item) { return Item->LibraryId == Folder->LibraryId && Item->Path == Path; };
		const bool bFavorite = Browser->Favorites.ContainsByPredicate(IsPistols);
		if (Phase == TEXT("read") && bRetail) TestTrue(TEXT("Favorite survived editor restart"), bFavorite);
		if (bChinese && !bFavorite)
		{
			Browser->ToggleFavorite(Folder);
			bAddedFavorite = true;
		}
		TestTrue(TEXT("Favorite available in this newly opened browser"), Browser->Favorites.ContainsByPredicate(IsPistols));
		ON_SCOPE_EXIT { if (!bChinese && ((bAddedFavorite && Phase != TEXT("write")) || (bRetail && Phase == TEXT("read") && bFavorite))) Browser->ToggleFavorite(Folder); };
		Browser->SelectDirectory(Folder, ESelectInfo::OnNavigation);
		Browser->SetViewType(EREAssetViewType::Grid);
		Browser->FilterValues[0].Reset();
		Browser->FilterValues[0].Add(TEXT("mesh"), true);
		Browser->ApplyFilters();
		const auto Box = Browser->AssetSearchRow->GetChildren()->GetChildAt(1);
		if (!TestEqual(TEXT("Asset search field"), Box->GetTypeAsString(), FString(TEXT("SSearchBox")))) return false;
		if (bRetail)
		{
			Browser->FilterQuery.bSearchCollectionNames = false;
			for (const auto& Term : {FString(TEXT("里昂")), FString(TEXT("Leon")), FString(TEXT("角色")), FString(TEXT("ch0100_01_00.mesh")), Chinese, English})
			{
				StaticCastSharedRef<SSearchBox>(Box)->SetText(FText::FromString(Term));
				TestTrue(Term, Browser->Visible.ContainsByPredicate([&](const auto& Entry) { return Entry->Key == SourceKey; }));
			}
			StaticCastSharedRef<SSearchBox>(Box)->SetText(FText::FromString(TEXT("Leon Default (R Arm)")));
			for (const TCHAR* File : {TEXT("ch0100_01_00.mesh"), TEXT("ch0100_01_01.mesh")})
			{
				TestTrue(File, Browser->Visible.ContainsByPredicate([&](const auto& Entry) { return Entry->Path.EndsWith(File); }));
			}
		}
		StaticCastSharedRef<SSearchBox>(Box)->SetText(FText::FromString(bChinese ? Chinese : English));
		const auto Found = Browser->Visible.FindByPredicate([&](const auto& E) { return E->Key.EndsWith(Sample); });
		if (!TestNotNull(TEXT("Search box shows the selected model"), Found)) return false;
		TestEqual(TEXT("Language-specific card label"), (*Found)->GetDisplayName(), FString(bChinese ? Chinese : English));
		auto Image = Browser->Thumbnails->Request(Package, Browser->Library->ThumbnailMember(**Found));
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
