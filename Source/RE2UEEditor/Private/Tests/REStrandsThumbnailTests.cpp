#include "Algo/Count.h"
#include "Library/REAssetLibrary.h"
#include "Library/RE2UEBrowserSettings.h"
#include "Library/RELibraryIO.h"
#include "Library/RELibraryThumbnailScene.h"
#include "Library/RELibraryThumbnailWriter.h"
#include "Library/RESourceThumbnail.h"
#include "RE2UETypes.h"
#include "UI/SREAssetBrowser.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "ImageUtils.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Textures/SlateIcon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStrandsThumbnailTest, "RE2UE.Library.StrandsThumbnails", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStrandsThumbnailTest::RunTest(const FString&)
{
	for (const TCHAR* Icon : {TEXT("ClassIcon.GroomAsset"), TEXT("ClassThumbnail.GroomAsset")})
	{
		const FSlateBrush* Brush = FSlateIcon(TEXT("Groom"), Icon).GetOptionalIcon();
		TestTrue(Icon, Brush && Brush->GetResourceName().ToString().Contains(TEXT("S_Groom_")));
	}

	FString Samples, PragNative, RE9Native;
	const bool bRE9 = FParse::Value(FCommandLine::Get(), TEXT("RE2UERE9StrandNative="), RE9Native);
	if (!FParse::Value(FCommandLine::Get(), TEXT("RE2UEStrandSamples="), Samples) ||
	    (!bRE9 && !FParse::Value(FCommandLine::Get(), TEXT("RE2UEPragmataNative="), PragNative)))
	{
		AddInfo(TEXT("Real-source previews require -RE2UEStrandSamples and -RE2UEPragmataNative."));
		return true;
	}
	const FString Previews = Samples / TEXT("Previews");
	IFileManager::Get().MakeDirectory(*Previews, true);
	const TArray<FString> Games = bRE9 ? TArray<FString>{TEXT("RE9")} : TArray<FString>{TEXT("RE4"), TEXT("PRAGMATA")};
	for (const FString& Game : Games)
	{
		const FString Native = (bRE9 ? RE9Native : Game == TEXT("RE4") ? Samples / TEXT("RE4/natives/stm") : PragNative) + TEXT("/");
		TArray<FString> Files;
		IFileManager::Get().FindFilesRecursive(Files, *Native, TEXT("*.strands.*"), true, false);
		TestEqual(Game + TEXT(" source set"), Files.Num(), bRE9 ? 32 : Game == TEXT("RE4") ? 12 : 6);
		FREAssetLibrary Library;
		Library.Game = Game;
		for (const FString& File : Files)
		{
			FREAssetEntry Entry;
			Entry.Path = File;
			FPaths::MakePathRelativeTo(Entry.Path, *Native);
			Entry.Path = FPaths::ChangeExtension(Entry.Path, TEXT(""));
			Entry.Type = TEXT("strands");

			FString Error;
			TArray<FColor> Pixels;
			FRELibraryWork Work;
			if (!RE2UE::RenderSourceThumbnail(Library, Entry, FRESourceBinding(), File, Work, Pixels, Error))
			{
				AddError(File + TEXT(": ") + Error);
				continue;
			}
			TestTrue(File + TEXT(" has transparent background"), Pixels.Contains(FColor::Transparent));
			TestTrue(File + TEXT(" has opaque curves"), Pixels.ContainsByPredicate([](FColor C) { return C.A == 255; }));
			constexpr int32 Size = FRELibraryThumbnailScene::Size;
			const FImageView Image(Pixels.GetData(), Size, Size, 1, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
			TArray<uint8> Encoded;
			if (!RE2UE::EncodeLibraryThumbnail(Image, Encoded, Error))
			{
				AddError(Error);
				continue;
			}
			const FString Output = Previews / FPaths::GetCleanFilename(Library.ThumbnailMember(Entry));
			TestTrue(Output, FFileHelper::SaveArrayToFile(Encoded, *Output));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStrandsCatalogTest, "RE2UE.Library.InstalledStrands", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStrandsCatalogTest::RunTest(const FString&)
{
	FString Installed;
	if (!FParse::Value(FCommandLine::Get(), TEXT("RE2UEStrandLibraries="), Installed))
	{
		AddInfo(TEXT("Installed catalog checks require -RE2UEStrandLibraries."));
		return true;
	}
	const auto Types = GetDefault<URE2UEBrowserSettings>()->VisibleTypes();
	TestTrue(TEXT("Browser shows strands by default"), Types.Contains(TEXT("strands")));
	const bool bRE9 = FParse::Param(FCommandLine::Get(), TEXT("RE2UERE9StrandCatalog"));
	const TArray<FString> Games = bRE9 ? TArray<FString>{TEXT("RE9")} :
	    TArray<FString>{TEXT("RE4"), TEXT("PRAGMATA"), TEXT("DD2"), TEXT("DMC5"), TEXT("MHWILDS"), TEXT("ONIMUSHA")};
	for (const FString& Game : Games)
	{
		const FString Package = Installed / (Game + TEXT(".reassetlib"));
		FREAssetLibrary Library;
		FString Error;
		if (!Library.Load(Package, Game, Error))
		{
			AddError(Error);
			continue;
		}
		Library.SetBrowseTypes(Types);
		int32 NumStrands = 0, MissingSource = INDEX_NONE;
		for (const auto& Entry : Library.BrowseEntries)
		{
			if (Entry->Type != TEXT("strands")) continue;
			++NumStrands;
			TestTrue(Entry->Path, Entry->Category.EndsWith(TEXT("/Hair")) && !Entry->DisplayNameZhHans.IsEmpty());
			TArray<uint8> Bytes;
			FImage Image;
			if (bRE9 && Entry->Path == TEXT("character/ch/ch02/0253/21/00/ch0253_21_00_strand_hair.strands"))
			{
				MissingSource = NumStrands - 1;
				TestFalse(TEXT("Unshipped hair has no invented preview"), RE2UE::ReadArchiveFile(Package, Library.ThumbnailMember(*Entry), Bytes, Error));
				Error.Reset();
				continue;
			}
			if (!RE2UE::ReadArchiveFile(Package, Library.ThumbnailMember(*Entry), Bytes, Error) || !RE2UE::DecodeThumbnail(Bytes, Image, Error))
			{
				AddError(Entry->Path + TEXT(": ") + Error);
				continue;
			}
			TestEqual(Entry->Path + TEXT(" width"), Image.SizeX, FRELibraryThumbnailScene::Size);
			TestEqual(Entry->Path + TEXT(" height"), Image.SizeY, FRELibraryThumbnailScene::Size);
		}
		TestEqual(Game, NumStrands, bRE9 ? 33 : Game == TEXT("RE4") ? 12 : Game == TEXT("PRAGMATA") ? 6 : 0);
		FString Capture;
		if (!NumStrands || !FParse::Value(FCommandLine::Get(), TEXT("RE2UEStrandScreenshots="), Capture)) continue;
		auto Browser = SNew(SREAssetBrowser);
		ON_SCOPE_EXIT { Browser->Shutdown(); };
		if (Browser->Loading.IsValid())
		{
			Browser->Loading.Wait();
			Browser->Tick(FGeometry(), 0, 0);
		}
		Browser->LoadAssetLibrary(Package, false);
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
		if (!TestTrue(Game + TEXT(" opened in browser"), Browser->Library && Browser->Library->Game == Game)) continue;
		Browser->Navigate(TEXT(""));
		Browser->SetViewType(EREAssetViewType::Grid);
		for (auto& Group : Browser->FilterValues) Group.Reset();
		Browser->FilterValues[0].Add(TEXT("strands"), true);
		Browser->ApplyFilters();
		if (!TestEqual(Game + TEXT(" visible cards"), Browser->Visible.Num(), NumStrands)) continue;

		auto Window = SNew(SWindow).Title(FText::FromString(TEXT("RE Asset Browser"))).ClientSize(FVector2D(1320, 780))[Browser];
		auto& Slate = FSlateApplication::Get();
		Slate.AddWindow(Window);
		ON_SCOPE_EXIT { Window->RequestDestroyWindow(); };
		Slate.Tick();
		TArray<TSharedPtr<FREThumbnail>> Thumbs;
		for (const auto& Entry : Browser->Visible)
		{
			Thumbs.Add(Browser->Thumbnails->Request(Package, Browser->Library->ThumbnailMember(*Entry)));
		}
		const double Deadline = FPlatformTime::Seconds() + 30;
		while (Thumbs.ContainsByPredicate([](const auto& T) { return !T->Brush && T->Error.IsEmpty(); }) && FPlatformTime::Seconds() < Deadline)
		{
			Browser->Thumbnails->Tick();
			FPlatformProcess::Sleep(.01f);
		}
		const int32 MissingCards = Algo::CountIf(Thumbs, [](const auto& T) { return !T->Brush; });
		TestEqual(Game + TEXT(" missing thumbnail count"), MissingCards, bRE9 ? 1 : 0);
		if (bRE9) TestTrue(TEXT("Catalog retains the missing source"), MissingSource != INDEX_NONE);
		for (const bool bShowMissingThumbnail : {false, true})
		{
			if (bShowMissingThumbnail) Thumbs[0]->Brush.Reset();
			Slate.Tick();
			TArray<FColor> Pixels;
			FIntVector Size;
			if (TestTrue(Game, Slate.TakeScreenshot(Window, Pixels, Size)))
			{
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
				IFileManager::Get().MakeDirectory(*Capture, true);
				const FString CaptureName = Game + (bShowMissingThumbnail ? TEXT("-icon.png") : TEXT("-hair.png"));
				TestTrue(CaptureName, FFileHelper::SaveArrayToFile(Png, *(Capture / CaptureName)));
			}
		}
	}
	return true;
}
