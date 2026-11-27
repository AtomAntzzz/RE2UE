#include "Library/RELibraryCreation.h"
#include "Library/RELibraryIO.h"
#include "Library/RELibraryThumbnailWriter.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryCreationRoundTripTest, "RE2UE.Library.Creation.RoundTrip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryCreationRoundTripTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Creation") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	FRELibraryCreationRequest Request;
	Request.Name = TEXT("Local sample");
	Request.Game = TEXT("TEST");
	Request.Source = ERELibraryCreationSource::ListFile;
	Request.SourcePath = Root / TEXT("sample.list");
	TestTrue(TEXT("Write source list"),
	    FFileHelper::SaveStringToFile(TEXT("natives/stm/characters/hero.mesh.240423143\n") TEXT("natives/stm/characters/hero.mesh.240423143.stm.en\n")
	                                      TEXT("natives/stm/characters/hero.mesh.240423143\n") TEXT("natives/stm/characters/hero.tex.760230703\n")
	                                          TEXT("natives/stm/streaming/characters/hero.tex.760230703\n"),
	        *Request.SourcePath));
	FString Error;
	FRELibraryCreationPreview Preview;
	if (!TestTrue(TEXT("Preview list: ") + Error, RE2UE::PreviewLibraryCreation(Request, Preview, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Complete index retains dependencies"), Preview.Library.Entries.Num(), 3);
	TestEqual(TEXT("Whitelist controls browser"), Preview.Library.BrowseEntries.Num(), 2);
	TestEqual(TEXT("Duplicate source collapsed"), Preview.DuplicateFiles, 1);
	TestEqual(TEXT("Streaming file excluded"), Preview.SkippedFiles, 1);
	TestEqual(TEXT("Native platform detected"), Preview.NativePlatforms[0], FString(TEXT("stm")));
	TestEqual(TEXT("Language detected"), Preview.Languages[0], FString(TEXT("en")));
	TestEqual(TEXT("Missing title uses filename"), Preview.Library.Entries[0]->DisplayName, FString(TEXT("hero.mesh")));
	Request.SourcePath = TEXT("  \"") + Request.SourcePath + TEXT("\"  ");
	TestTrue(TEXT("Accept source path copied with quotes"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	const FString Package = Root / TEXT("created.reassetlib");
	if (!TestTrue(TEXT("Create package"), RE2UE::CreateLibraryPackage(Request, Preview, Package, Error)))
	{
		AddError(Error);
		return false;
	}
	FREAssetLibrary Loaded;
	if (!TestTrue(TEXT("Load created package"), Loaded.Load(Package, Request.Game, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Round trip index"), Loaded.Entries.Num(), 3);
	TestEqual(TEXT("Round trip whitelist"), Loaded.BrowseEntries.Num(), 2);
	TestEqual(TEXT("Round trip version"), Loaded.Versions.FindChecked(TEXT("MESH_VERSION")), FString(TEXT("240423143")));
	TestTrue(TEXT("Stable key preserves variant"), Loaded.ByKey.Contains(TEXT("TEST|TEST|characters/hero.mesh|stm|en")));
	TArray<uint8> Original, After;
	FFileHelper::LoadFileToArray(Original, *Package);
	TestFalse(TEXT("Existing destination is never replaced"), RE2UE::CreateLibraryPackage(Request, Preview, Package, Error));
	FFileHelper::LoadFileToArray(After, *Package);
	TestTrue(TEXT("Original package bytes preserved"), Original == After);
	FRELibraryWork Work;
	Work.bCancel = true;
	const FString CancelledPackage = Root / TEXT("cancelled.reassetlib");
	TestFalse(TEXT("Creation can be cancelled"), RE2UE::CreateLibraryPackage(Request, Preview, CancelledPackage, Error, &Work));
	TestFalse(TEXT("Cancellation does not publish output"), IFileManager::Get().FileExists(*CancelledPackage));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryCreationThumbnailTest, "RE2UE.Library.Creation.ThumbnailRoundTrip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryCreationThumbnailTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Creation") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	FRELibraryCreationRequest Request;
	Request.Name = TEXT("Thumbnail test");
	Request.Game = TEXT("TEST");
	Request.Source = ERELibraryCreationSource::ListFile;
	Request.SourcePath = Root / TEXT("source.list");
	Request.ThumbnailDirectory = Root;
	FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.1\nnatives/stm/a.mesh.1.en\n"), *Request.SourcePath);
	FString Error;
	FRELibraryCreationPreview Preview;
	if (!TestTrue(TEXT("Preview thumbnail fixture"), RE2UE::PreviewLibraryCreation(Request, Preview, Error)))
	{
		AddError(Error);
		return false;
	}
	FImage Source(64, 64, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	for (int32 Y = 0; Y < 64; ++Y)
	{
		for (int32 X = 0; X < 64; ++X)
		{
			FColor* Colors = reinterpret_cast<FColor*>(Source.RawData.GetData());
			Colors[Y * 64 + X] = Y < 32 ? FColor::Red : FColor::Blue;
		}
	}
	TArray<uint8> Encoded;
	if (!TestTrue(TEXT("Encode rendered image"), RE2UE::EncodeLibraryThumbnail(Source, Encoded, Error)))
	{
		AddError(Error);
		return false;
	}
	FImage Decoded;
	if (!TestTrue(TEXT("Decode generated JP2"), RE2UE::DecodeThumbnail(Encoded, Decoded, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Image width preserved"), Decoded.SizeX, 64);
	TestEqual(TEXT("Image height preserved"), Decoded.SizeY, 64);
	const FColor* Colors = reinterpret_cast<const FColor*>(Decoded.RawData.GetData());
	TestTrue(TEXT("Top remains red, not vertically flipped"), Colors[16 * 64 + 32].R > 200 && Colors[16 * 64 + 32].B < 50);
	TestTrue(TEXT("Bottom remains blue"), Colors[48 * 64 + 32].B > 200 && Colors[48 * 64 + 32].R < 50);
	const FString Member = Preview.Library.ThumbnailMember(*Preview.Library.Entries[0]);
	const FString ThumbnailFile = Root / FPaths::GetCleanFilename(Member);
	TestTrue(TEXT("Save thumbnail"), FFileHelper::SaveArrayToFile(Encoded, *ThumbnailFile));
	TestTrue(TEXT("Preview sees thumbnail added after initial scan"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	TestEqual(TEXT("Language variants count their shared thumbnail once"), Preview.ThumbnailCount, 1);
	const FString Package = Root / TEXT("thumbnail.reassetlib");
	if (!TestTrue(TEXT("Package thumbnail"), RE2UE::CreateLibraryPackage(Request, Preview, Package, Error)))
	{
		AddError(Error);
		return false;
	}
	TArray<uint8> Packaged;
	TestTrue(TEXT("Read thumbnail from standard member"), RE2UE::ReadArchiveFile(Package, Member, Packaged, Error));
	TestTrue(TEXT("JP2 bytes preserved"), Packaged == Encoded);
	FFileHelper::SaveStringToFile(TEXT("invalid image"), *ThumbnailFile);
	const FString InvalidPackage = Root / TEXT("invalid.reassetlib");
	TArray<FString> Warnings;
	TestTrue(TEXT("Invalid optional thumbnail does not discard catalog"), RE2UE::CreateLibraryPackage(Request, Preview, InvalidPackage, Error, nullptr, &Warnings));
	TestEqual(TEXT("Bad shared thumbnail reports once"), Warnings.Num(), 1);
	FREAssetLibrary WithoutThumbnail;
	TestTrue(TEXT("Catalog remains loadable after thumbnail failure"), WithoutThumbnail.Load(InvalidPackage, Request.Game, Error));
	Request.ThumbnailDirectory = Root / TEXT("missing-optional-thumbnails");
	TestTrue(TEXT("Missing optional thumbnail folder does not prevent preview"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	TestEqual(TEXT("Missing thumbnail folder has zero matches"), Preview.ThumbnailCount, 0);
	TestTrue(TEXT("Missing optional thumbnail folder does not prevent creation"), RE2UE::CreateLibraryPackage(Request, Preview, Root / TEXT("without-thumbnails.reassetlib"), Error));
	TArray<FString> Pending;
	IFileManager::Get().FindFiles(Pending, *(Root / TEXT("*.pending")), true, false);
	TestTrue(TEXT("Temporary packages cleaned after failure"), Pending.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryCreationBoundaryTest, "RE2UE.Library.Creation.InputBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryCreationBoundaryTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Creation") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	FRELibraryCreationRequest Request;
	Request.Name = TEXT("Test");
	Request.Game = TEXT("TEST");
	Request.Source = ERELibraryCreationSource::ListFile;
	Request.SourcePath = Root / TEXT("source.list");
	FString Error;
	FRELibraryCreationPreview Preview;
	FFileHelper::SaveStringToFile(TEXT("natives/stm/z.mesh.2\nnatives/stm/a.mesh.9\nnatives/stm/z.mesh.1\n"), *Request.SourcePath);
	if (TestTrue(TEXT("Mixed versions preserve their exact source records"), RE2UE::PreviewLibraryCreation(Request, Preview, Error)))
	{
		TestEqual(TEXT("Later sorted record wins, not greatest version or last input line"), Preview.Library.Versions.FindChecked(TEXT("MESH_VERSION")), FString(TEXT("2")));
		TestEqual(TEXT("Version variants retain separate catalog identities"), Preview.Library.Entries.Num(), 3);
	}
	FFileHelper::SaveStringToFile(TEXT("natives/stm/../a.mesh.1\n"), *Request.SourcePath);
	TestFalse(TEXT("Reject path traversal"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.1.unrecognized\n"), *Request.SourcePath);
	TestTrue(TEXT("Preserve unknown suffix"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	FFileHelper::SaveStringToFile(TEXT("readme.txt\n"), *Request.SourcePath);
	TestFalse(TEXT("Reject list without natives paths"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	Request.Source = ERELibraryCreationSource::NativesDirectory;
	Request.SourcePath = Root;
	const FString NativePath = Root / TEXT("natives/stm/characters");
	IFileManager::Get().MakeDirectory(*NativePath, true);
	FFileHelper::SaveStringToFile(TEXT("fixture"), *(NativePath / TEXT("hero.part.mesh.7")));
	TestTrue(TEXT("Scan extracted natives directory"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	if (Preview.Library.Entries.Num() == 1)
	{
		TestEqual(TEXT("Dots in filename preserved"), Preview.Library.Entries[0]->Path, FString(TEXT("characters/hero.part.mesh")));
	}
	else
	{
		AddError(TEXT("Directory scan should return exactly one entry"));
	}
	Request.Game = TEXT("../TEST");
	TestFalse(TEXT("Reject unsafe game identifier"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryCreationReferenceTest, "RE2UE.Library.Creation.ReferenceMetadata", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryCreationReferenceTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Creation") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	FRELibraryCreationRequest Request;
	Request.Name = TEXT("Reference metadata");
	Request.Game = TEXT("TEST");
	Request.Source = ERELibraryCreationSource::ListFile;
	Request.SourcePath = Root / TEXT("source.list");
	Request.FileTypeWhiteList = {TEXT("mesh"), TEXT("pfb"), TEXT("user"), TEXT("scn")};
	FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.1.stm.en\n") TEXT("natives/stm/b.pfb.1\n") TEXT("natives/stm/c.user.1\n") TEXT("natives/stm/d.scn.1\n") TEXT("natives/stm/e.fbxskel.1\n")
	                                  TEXT("natives/stm/f.chain.1\n") TEXT("natives/stm/g.chain2.1\n"),
	    *Request.SourcePath);
	FRELibraryCreationPreview Preview;
	FString Error;
	if (!TestTrue(TEXT("Preview reference metadata"), RE2UE::PreviewLibraryCreation(Request, Preview, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Custom whitelist determines browser contents"), Preview.Library.BrowseEntries.Num(), 4);
	TestEqual(TEXT("Platform and language are human-readable in display name"), Preview.Library.Entries[0]->DisplayName, FString(TEXT("a.mesh (Steam) (English)")));
	TestEqual(TEXT("Tags retain unqualified filename"), Preview.Library.Entries[0]->Tags, FString(TEXT("a.mesh")));
	TestEqual(TEXT("Prefab category"), Preview.Library.Entries[1]->Category, FString(TEXT("Prefab Files")));
	TestEqual(TEXT("UserData category"), Preview.Library.Entries[2]->Category, FString(TEXT("UserData Files")));
	TestEqual(TEXT("Scene category"), Preview.Library.Entries[3]->Category, FString(TEXT("Scene Files")));
	for (int32 Index : {0, 4, 5, 6})
	{
		TestTrue(TEXT("Related model files keep a blank category"), Preview.Library.Entries[Index]->Category.IsEmpty());
	}
	FFileHelper::SaveStringToFile(TEXT("readme.txt\n") TEXT("natives/stm/../bad.mesh.1\n") TEXT("natives/stm/bad.mesh.1.unknown|unsafe\n") TEXT("natives/stm/bad..mesh.1\n")
	                                  TEXT("natives/stm/valid.mesh.1\n"),
	    *Request.SourcePath);
	if (TestTrue(TEXT("Malformed individual records do not discard usable catalog"), RE2UE::PreviewLibraryCreation(Request, Preview, Error)))
	{
		TestEqual(TEXT("Only valid row remains"), Preview.Library.Entries.Num(), 1);
		TestEqual(TEXT("Malformed rows counted"), Preview.SkippedFiles, 4);
		TestEqual(TEXT("Every malformed row is reported"), Preview.Warnings.Num(), 4);
		TestTrue(TEXT("Successful preview has no fatal error"), Error.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryCreationUnknownVariantTest, "RE2UE.Library.Creation.UnknownVariants", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryCreationUnknownVariantTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Creation") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	FRELibraryCreationRequest Request;
	Request.Name = TEXT("Unknown variants");
	Request.Game = TEXT("TEST");
	Request.SourcePath = Root / TEXT("source.list");
	FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.1.custom\nnatives/stm/b.mesh.1.mystm.dialect\nnatives/stm/c.mesh.1.console.dialect.extra.2\n"), *Request.SourcePath);
	FRELibraryCreationPreview Preview;
	FString Error;
	if (!TestTrue(TEXT("Safe unknown variants remain indexed"), RE2UE::PreviewLibraryCreation(Request, Preview, Error)))
	{
		return false;
	}
	TestEqual(TEXT("All unknown variants retained"), Preview.Library.Entries.Num(), 3);
	if (Preview.Library.Entries.Num() != 3)
	{
		return false;
	}
	TestEqual(TEXT("Unknown language remains visible"), Preview.Library.Entries[0]->DisplayName, FString(TEXT("a.mesh (custom)")));
	TestEqual(TEXT("Unknown platform remains visible"), Preview.Library.Entries[1]->DisplayName, FString(TEXT("b.mesh (mystm) (dialect)")));
	const FString Package = Root / TEXT("unknown.reassetlib");
	if (!TestTrue(TEXT("Package unknown variants"), RE2UE::CreateLibraryPackage(Request, Preview, Package, Error)))
	{
		return false;
	}
	FREAssetLibrary Loaded;
	if (!TestTrue(TEXT("Load unknown variants"), Loaded.Load(Package, Request.Game, Error)))
	{
		return false;
	}
	const TCHAR* Expected[] = {TEXT("a.mesh.1.custom"), TEXT("b.mesh.1.mystm.dialect"), TEXT("c.mesh.1.console.dialect.extra.2")};
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FString Source;
		TestTrue(TEXT("Resolve unknown variant after round trip"), Loaded.SourcePath(*Loaded.Entries[Index], Root, TEXT("x64"), Source, Error));
		TestTrue(TEXT("Variant suffix chain preserved exactly"), Source.EndsWith(Expected[Index]));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryPurposeFoldersTest, "RE2UE.Library.Creation.PurposeFolders", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryPurposeFoldersTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PurposeFolders") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	struct FCase { const TCHAR* Game; const TCHAR* Path; const TCHAR* Folder; };
	for (const FCase& Example : {
	         FCase{TEXT("MHWILDS"), TEXT("ART/Model/Item/it03/weapon.mesh"), TEXT("Weapons/Long Sword")},
	         FCase{TEXT("MHWILDS"), TEXT("art/model/character/ch02/027/300/3/ch02_027_3003.mesh"), TEXT("Armors/Male/Helmet")},
	         FCase{TEXT("MHWILDS"), TEXT("art/model/character/ch03/000/900/ch03_000_9000.fbxskel"), TEXT("Player/Skeleton/Female")},
	         FCase{TEXT("PRAGMATA"), TEXT("character/ch/ch01/ch0100.mesh"), TEXT("Characters/Diana")},
	         FCase{TEXT("PRAG"), TEXT("environment/sm/sm01.stmesh"), TEXT("Props")},
	         FCase{TEXT("ONIMUSHA"), TEXT("motion/enemy/ch200/move.motlist"), TEXT("Animations/Enemies")}})
	{
		FRELibraryCreationRequest Request;
		Request.Source = ERELibraryCreationSource::ListFile;
		Request.Game = Example.Game;
		Request.Name = Request.Game;
		Request.SourcePath = Root / TEXT("files.list");
		Request.FileTypeWhiteList.Reset();
		FString Error;
		const FString Line = FString(TEXT("natives/stm/")) + Example.Path + TEXT(".1");
		if (!FFileHelper::SaveStringToFile(Line, *Request.SourcePath)) return false;
		FRELibraryCreationPreview Preview;
		if (!TestTrue(TEXT("Preview categorized source list"), RE2UE::PreviewLibraryCreation(Request, Preview, Error))) return false;
		TestEqual(Example.Path, Preview.Library.Entries[0]->Category, FString(Example.Folder));
		const FString Output = Root / (FGuid::NewGuid().ToString() + TEXT(".reassetlib"));
		if (!TestTrue(TEXT("Package categorized library"), RE2UE::CreateLibraryPackage(Request, Preview, Output, Error))) return false;
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Read physical catalog"), RE2UE::ReadArchiveFile(Output, Request.Game / (TEXT("REAssetCatalog_") + Request.Game + TEXT(".tsv")), Bytes, Error))) return false;
		FString Catalog;
		FFileHelper::BufferToString(Catalog, Bytes.GetData(), Bytes.Num());
		TestTrue(TEXT("Folder is written in exported TSV"), Catalog.Contains(FString(TEXT("\t")) + Example.Folder + TEXT("\t")));
	}
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("PRAGMATA");
	const FString Catalog = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\n")
	    TEXT("character/ch/ch00/hero.mesh\tHero\t\t\t\t\n")
	    TEXT("environment/sm/custom.mesh\tCustom\tFavorites/Drawings\t\t\t\n")
	    TEXT("character/ch/ch01/albedo.tex\tMap\tTEX Files\t\t\t\n")
	    TEXT("unknown/file.user\tUnknown\tUserData Files\t\t\t\n");
	FString Error;
	if (!TestTrue(TEXT("Read existing six-column catalog"), Library.ParseCatalog(Catalog, Error))) return false;
	TestTrue(TEXT("Preserve explicit folder"), Library.Directories.Contains(TEXT("Favorites/Drawings")));
	TestEqual(TEXT("Unknown path keeps type folder"), Library.Entries.Last()->Category, FString(TEXT("UserData Files")));
	FRELibraryQuery Query;
	Query.CatalogPath = TEXT("Characters");
	TestEqual(TEXT("Recursive parent includes both characters"), Library.Query(Query).Num(), 2);
	Query.CatalogPath = TEXT("Characters/Diana");
	TestEqual(TEXT("Specific character includes matching map"), Library.Query(Query).Num(), 1);

	// Optional full catalogs exercise the installed-package and existing-cache paths.
	FString Installed = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PURPOSE_LIBRARIES"));
	FPaths::NormalizeDirectoryName(Installed);
	if (!Installed.IsEmpty())
	{
		struct FInstalledCase { const TCHAR* Id; const TCHAR* Folder; };
		for (const FInstalledCase& Sample : {FInstalledCase{TEXT("MHWILDS_Local"), TEXT("Weapons/Great Sword")},
		         FInstalledCase{TEXT("ONIMUSHA"), TEXT("Stage/Set Models")}, FInstalledCase{TEXT("PRAGMATA"), TEXT("Characters/Hugh")}})
		{
			FREAssetLibrary Packed;
			const FString Package = Installed / (FString(Sample.Id) + TEXT(".reassetlib"));
			if (!TestTrue(FString(TEXT("Read installed library ")) + Sample.Id, Packed.Load(Package, Sample.Id, Error))) return false;
			FRELibraryQuery Purpose;
			Purpose.CatalogPath = Sample.Folder;
			const int32 Matching = Packed.Query(Purpose).Num();
			TestTrue(TEXT("Installed library contains assets under purpose"), Matching > 0);
			AddInfo(FString::Printf(TEXT("%s: %d entries, %d visible, %d folders; %s contains %d visible records"),
			    Sample.Id, Packed.Entries.Num(), Packed.BrowseEntries.Num(), Packed.Directories.Num(), Sample.Folder, Matching));
			FREAssetLibrary Cached;
			Cached.Id = Sample.Id;
			Cached.PackagePath = Package;
			if (!TestTrue(TEXT("Read pre-existing local index"), Cached.ReadCache(Package + TEXT(".index")))) return false;
			TestEqual(TEXT("Cached and packed folder results agree"), Cached.Query(Purpose).Num(), Matching);
		}
	}
	return true;
}
