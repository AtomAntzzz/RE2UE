#include "Misc/AutomationTest.h"
#include "HAL/PlatformMisc.h"
#include "Library/RELibraryIO.h"
#include "Library/RELibraryDownload.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "TextureFormatManager.h"
#include "Interfaces/ITextureFormat.h"
#include "Library/REAssetLibrary.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "FileUtilities/ZipArchiveWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREWhitelistSchemaTest,
    "RE2UE.Library.WhitelistSchema",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREWhitelistSchemaTest::RunTest(const FString&)
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Whitelist.reassetlib");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	const TArray<FString> Fields = {TEXT(""),
	    TEXT(",\"fileTypeWhiteList\":7"),
	    TEXT(",\"fileTypeWhiteList\":[7]"),
	    TEXT(",\"fileTypeWhiteList\":[]"),
	    TEXT(",\"fileTypeWhiteList\":[\"unknown\"]")};
	for (int32 I = 0; I < Fields.Num(); ++I)
	{
		{
			FZipArchiveWriter Writer(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Path));
			auto Add = [&](const FString& Name, const FString& Text)
			{
				FTCHARToUTF8 Utf8(*Text);
				Writer.AddFile(
				    Name, MakeArrayView(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length()), FDateTime::Now());
			};
			Add(TEXT("Test/GameInfo_Test.json"),
			    TEXT("{\"GameName\":\"Test\",\"GameInfoVersion\":1,\"fileVersionDict\":{\"MESH_VERSION\":\"1\"}") +
			        Fields[I] + TEXT("}"));
			Add(TEXT("Test/packageInfo_Test.json"), TEXT("{\"timestamp\":\"fixture\"}"));
			Add(TEXT("Test/REAssetCatalog_Test.tsv"),
			    TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\na/x.unknown\tx\tCat\t\t\t\n"));
		}
		FREAssetLibrary Library;
		FString Error;
		TestEqual(
		    *FString::Printf(TEXT("Whitelist schema case %d"), I), Library.Load(Path, TEXT("Test"), Error), I >= 3);
		if (I >= 3)
		{
			TestEqual(
			    TEXT("Empty or explicit unknown whitelist is browsable"), Library.Query(FRELibraryQuery()).Num(), 1);
		}
		else
		{
			TestTrue(TEXT("Boundary error identifies whitelist"), Error.Contains(TEXT("fileTypeWhiteList")));
		}
	}
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRERepeatedCatalogTest,
    "RE2UE.Library.RepeatedCatalogRows",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRERepeatedCatalogTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("MHWILDS");
	Library.FileTypeWhiteList = {TEXT("chain2")};
	FString Error;
	const FString Header = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\n");
	// The first duplicate in the published MHWILDS catalog, plus a visible type and distinct variants.
	const FString Hidden =
	    TEXT("Ace/Data/CCS/CCSPassThrough.csdf\tCCSPassThrough.csdf\tCSDF Files\tCCSPassThrough.csdf\t\t\n");
	const FString Visible = TEXT("character/test.chain2\tTest\tCharacters\ttag\t\t\n");
	const FString Variants = TEXT(
	    "character/test.chain2\tPlatform\tCharacters\ttag\tstm\t\ncharacter/test.chain2\tLanguage\tCharacters\ttag\t\teng\n");
	if (!TestTrue(TEXT("Identical upstream rows do not block the library"),
	        Library.ParseCatalog(Header + Hidden + Hidden + Visible + Visible + Variants, Error)))
	{
		AddInfo(Error);
		return false;
	}
	TestEqual(TEXT("One entry per stable key"), Library.Entries.Num(), 4);
	TestEqual(TEXT("Visible repeats collapse; variants remain"), Library.BrowseEntries.Num(), 3);
	TestEqual(TEXT("Lookup agrees with entries"), Library.ByKey.Num(), 4);
	TestEqual(TEXT("Duplicate categories do not create extra directories"), Library.Directories.Num(), 1);
	const FString Cache = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/RepeatedCatalog.index");
	TestTrue(TEXT("Write deduplicated cache"), Library.SaveCache(Cache));
	FREAssetLibrary Cached;
	Cached.Id = Library.Id;
	TestTrue(TEXT("Read deduplicated cache"), Cached.ReadCache(Cache));
	TestEqual(TEXT("Cache retains unique rows and variants"), Cached.Entries.Num(), 4);
	IFileManager::Get().Delete(*Cache);
	for (const FString& Conflict : {Visible.Replace(TEXT("Test"), TEXT("Other"), ESearchCase::CaseSensitive),
	         Visible.Replace(TEXT("Characters"), TEXT("Other")),
	         Visible.Replace(TEXT("tag"), TEXT("other")),
	         Visible.Replace(TEXT("character/"), TEXT("Character/"))})
	{
		Error.Reset();
		TestFalse(TEXT("Different content under the same key is still rejected"),
		    Library.ParseCatalog(Header + Visible + Conflict, Error));
		TestTrue(TEXT("Conflict identifies the duplicate key"),
		    Error.Contains(TEXT("Duplicate catalog entry: MHWILDS|MHWILDS|character/test.chain2")));
	}
	const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_REPEATED_PACKAGE"));
	if (!Package.IsEmpty())
	{
		// Optional integration fixture: the published 2026-04-07 MHWILDS package.
		FRELibraryCard Card;
		Card.Id = Card.Game = TEXT("MHWILDS");
		Card.Size = 336038214;
		Card.CRC = 3113742214u;
		const FString Installed = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/MHWILDS.reassetlib");
		Error = FRELibraryDownload::InstallDownloaded(Package, Installed, Card);
		if (!TestTrue(TEXT("Install full MHWILDS after size and CRC verification: ") + Error, Error.IsEmpty()))
		{
			return false;
		}
		FREAssetLibrary Reopened;
		if (!TestTrue(TEXT("Reopen installed MHWILDS"), Reopened.Load(Installed, Card.Id, Error)))
		{
			return false;
		}
		TestEqual(TEXT("All unique metadata retained"), Reopened.Entries.Num(), 280817);
		TestEqual(TEXT("Unique whitelisted assets"), Reopened.BrowseEntries.Num(), 11739);
		TestTrue(TEXT("Save full MHWILDS cache"), Reopened.SaveCache(Installed + TEXT(".index")));
		FREAssetLibrary Hot;
		Hot.Id = Card.Id;
		Hot.PackagePath = Installed;
		TestTrue(TEXT("Reopen full MHWILDS cache"), Hot.ReadCache(Installed + TEXT(".index")));
		TestEqual(TEXT("Cache retains all unique metadata"), Hot.Entries.Num(), Reopened.Entries.Num());
		TestEqual(TEXT("Cache retains browse set"), Hot.BrowseEntries.Num(), Reopened.BrowseEntries.Num());
		IFileManager::Get().Delete(*(Installed + TEXT(".index")));
		IFileManager::Get().Delete(*Installed);
		AddInfo(TEXT(
		    "Full MHWILDS fixture: CRC verified; installed/reopened/cached; 280817 unique entries, 11739 browsable assets."));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FRENativeIOTest, "RE2UE.Native.LibraryIO", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRENativeIOTest::RunTest(const FString&)
{
	const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE"));
	if (!TestFalse(TEXT("Real package supplied"), Package.IsEmpty()))
	{
		return false;
	}
	TArray<uint8> Data;
	FString Error;
	if (!TestTrue(TEXT("Read compressed GameInfo: ") + Error,
	        RE2UE::ReadArchiveFile(Package, TEXT("DD2/GameInfo_DD2.json"), Data, Error)))
	{
		return false;
	}
	TestTrue(TEXT("GameInfo has content"), Data.Num() > 100);
	if (!TestTrue(TEXT("Read thumbnail"),
	        RE2UE::ReadArchiveFile(
	            Package, TEXT("DD2/REAssetLibrary_DD2_thumbnails/wp05_009.mesh-878868016.jp2"), Data, Error)))
	{
		return false;
	}
	FImage Image;
	if (!TestTrue(TEXT("Decode actual JP2"), RE2UE::DecodeThumbnail(Data, Image, Error)))
	{
		return false;
	}
	TestEqual(TEXT("Thumbnail width"), Image.SizeX, 256);
	TestEqual(TEXT("Thumbnail height"), Image.SizeY, 256);
	TestFalse(TEXT("Missing thumbnail reports an error"),
	    RE2UE::ReadArchiveFile(Package, TEXT("DD2/missing-acceptance.jp2"), Data, Error));
	TestFalse(TEXT("Missing thumbnail has a reason"), Error.IsEmpty());
	Data = {0, 1, 2, 3};
	Error.Reset();
	TestFalse(TEXT("Invalid image is rejected"), RE2UE::DecodeThumbnail(Data, Image, Error));
	TestFalse(TEXT("Invalid image has a reason"), Error.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECatalogTest,
    "RE2UE.Library.CatalogAndPaths",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECatalogTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	FString Error;
	if (!TestTrue(TEXT("Load complete DD2 catalog"),
	        Library.Load(FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE")), TEXT("DD2"), Error)))
	{
		return false;
	}
	TestEqual(TEXT("All metadata entries retained"), Library.Entries.Num(), 239411);
	int32 Variants = 0;
	for (const auto& Entry : Library.Entries)
	{
		Variants += !Entry->Platform.IsEmpty() || !Entry->Language.IsEmpty();
	}
	TestEqual(TEXT("Variants stay separate"), Variants, 7430);
	FRELibraryQuery Query;
	TestEqual(TEXT("Whitelist browse count"), Library.Query(Query).Num(), 9726);
	TestEqual(TEXT("Visible category nodes"), Library.Directories.Num(), 24);
	Query.Types = {TEXT("tex")};
	TestEqual(TEXT("Hidden texture type cannot be queried"), Library.Query(Query).Num(), 0);
	Query.Types.Reset();
	Query.bRecursive = false;
	TestEqual(TEXT("Unclassified entries at root"), Library.Query(Query).Num(), 29);
	Query.bRecursive = true;
	Query.CatalogPath = TEXT("Equipment/Weapons");
	Query.Search = TEXT("wp05_009.mesh");
	auto Found = Library.Query(Query);
	if (!TestEqual(TEXT("Scoped weapon search"), Found.Num(), 1))
	{
		return false;
	}
	FString Path;
	TestTrue(
	    TEXT("Resolve exact version"), Library.SourcePath(*Found[0], TEXT("C:/Extracted"), TEXT("stm"), Path, Error));
	TestEqual(TEXT("Exact source path"),
	    Path,
	    FString(TEXT("C:/Extracted/natives/stm/character/wp/wp05/009/wp05_009.mesh.240423143")));
	TestEqual(TEXT("Upstream thumbnail identity"),
	    Library.ThumbnailMember(*Found[0]),
	    FString(TEXT("DD2/REAssetLibrary_DD2_thumbnails/wp05_009.mesh-878868016.jp2")));
	Query.CatalogPath = TEXT("Items");
	TestEqual(TEXT("No search outside selected directory"), Library.Query(Query).Num(), 0);
	const FString CachePath = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Catalog.bin");
	TestTrue(TEXT("Write versioned cache"), Library.SaveCache(CachePath));
	FREAssetLibrary Cached;
	Cached.PackagePath = Library.PackagePath;
	Cached.Id = Library.Id;
	if (TestTrue(TEXT("Read versioned cache"), Cached.ReadCache(CachePath)))
	{
		TestEqual(TEXT("Cache preserves entry count"), Cached.Entries.Num(), 239411);
		TestEqual(TEXT("Cache preserves browse count"), Cached.BrowseEntries.Num(), 9726);
		Query.CatalogPath = TEXT("Equipment/Weapons");
		TestEqual(TEXT("Cache preserves scoped query"), Cached.Query(Query).Num(), 1);
	}
	TArray<uint8> InvalidCache{0, 0, 0, 0};
	FFileHelper::SaveArrayToFile(InvalidCache, *CachePath);
	TestFalse(TEXT("Old/broken cache rejected"), Cached.ReadCache(CachePath));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECatalogPerformanceTest,
    "RE2UE.Library.QueryPerformance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECatalogPerformanceTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	FString Error;
	const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE"));
	const double LoadStart = FPlatformTime::Seconds();
	if (!TestTrue(TEXT("Full catalog loaded"), Library.Load(Package, TEXT("DD2"), Error)))
	{
		return false;
	}
	const double Cold = FPlatformTime::Seconds() - LoadStart;
	const FString Cache = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Performance.index");
	Library.SaveCache(Cache);
	FREAssetLibrary Cached;
	Cached.Id = Library.Id;
	Cached.PackagePath = Package;
	const double CacheStart = FPlatformTime::Seconds();
	TestTrue(TEXT("Hot cache loaded"), Cached.ReadCache(Cache));
	const double Hot = FPlatformTime::Seconds() - CacheStart;
	TArray<double> Times;
	for (int32 I = 0; I < 40; ++I)
	{
		FRELibraryQuery Q;
		switch (I % 5)
		{
		case 0:
			Q.Search = TEXT("wp05_009");
			break;
		case 1:
			Q.Types = {TEXT("mesh")};
			break;
		case 2:
			Q.CatalogPath = TEXT("Items");
			break;
		case 3:
			Q.Tags = {TEXT("weapon")};
			break;
		case 4:
			Q.CatalogPath = TEXT("Equipment/Weapons");
			Q.Search = TEXT("009");
			break;
		}
		const double Start = FPlatformTime::Seconds();
		auto Found = Cached.Query(Q);
		Found.Sort([](const auto& A, const auto& B) { return A->Path < B->Path; });
		Times.Add((FPlatformTime::Seconds() - Start) * 1000.);
	}
	Times.Sort();
	const double P95 = Times[FMath::CeilToInt(Times.Num() * .95) - 1];
	AddInfo(FString::Printf(
	    TEXT("239411 entries; package %.3fs; hot cache %.3fs; 40 query+sort p95 %.2fms; peak process %.1fMiB"),
	    Cold,
	    Hot,
	    P95,
	    FPlatformMemory::GetStats().PeakUsedPhysical / 1048576.));
	TestTrue(TEXT("Hot cache below 3 seconds"), Hot <= 3.);
	TestTrue(TEXT("Query+sort p95 below 500ms"), P95 <= 500.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREInstallTest,
    "RE2UE.Library.InstallProtection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREInstallTest::RunTest(const FString&)
{
	FString Error;
	const FString Destination = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Installed.reassetlib");
	TestTrue(TEXT("Install actual library"),
	    FREAssetLibrary::Install(
	        FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE")), TEXT("DD2"), Destination, Error));
	const int64 Before = IFileManager::Get().FileSize(*Destination);
	const FString Invalid = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Invalid.reassetlib");
	FFileHelper::SaveStringToFile(TEXT("not zip"), *Invalid);
	TestFalse(TEXT("Reject invalid replacement"), FREAssetLibrary::Install(Invalid, TEXT("DD2"), Destination, Error));
	TestEqual(TEXT("Previous install retained"), IFileManager::Get().FileSize(*Destination), Before);
	FRELibraryWork Work;
	Work.bCancel = true;
	Error.Reset();
	TestFalse(TEXT("Cancelled install fails"),
	    FREAssetLibrary::Install(
	        FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE")), TEXT("DD2"), Destination, Error, &Work));
	TestEqual(TEXT("Cancelled install preserves old package"), IFileManager::Get().FileSize(*Destination), Before);
	TestFalse(TEXT("No pending file after cancel"), IFileManager::Get().FileExists(*(Destination + TEXT(".pending"))));
	IFileManager::Get().Delete(*Destination);
	IFileManager::Get().Delete(*Invalid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECatalogBoundaryTest,
    "RE2UE.Library.InvalidCatalog",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECatalogBoundaryTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("Test");
	FString Error;
	const FString Header = TEXT(
	    "File Path\tDisplay Name\tCategory (Forward Slash Separated)\tTags (Comma Separated)\tPlatform Extension\tLanguage Extension\n");
	TestFalse(TEXT("Reject missing columns"), Library.ParseCatalog(Header + TEXT("x.mesh\tx\n"), Error));
	TestFalse(TEXT("Reject traversal"), Library.ParseCatalog(Header + TEXT("../x.mesh\tx\tc\tt\t\t\n"), Error));
	TestFalse(TEXT("Reject normalized duplicates"),
	    Library.ParseCatalog(Header + TEXT("A/x.mesh\tx\tc\tt\t\t\na/X.mesh\tx\tc\tt\t\t\n"), Error));
	TestTrue(TEXT("Unknown type remains browsable"),
	    Library.ParseCatalog(Header + TEXT("a/x.unknown\tx\tc\tt\t\t\n"), Error));
	TestEqual(TEXT("Empty whitelist allows unknown type"), Library.Query(FRELibraryQuery()).Num(), 1);
	Library.FileTypeWhiteList = {TEXT("mesh")};
	const FString Catalog = Header + TEXT("a/one.mesh\tOne\t Equipment/Weapons \tx\t\t\n") +
	                        TEXT("b/two.mesh\tTwo\tEquipmentOther\t\t\t\n") + TEXT("c/root.mesh\tRoot\t\t\t\t\n") +
	                        TEXT("d/hide.tex\tHidden\tHiddenCategory\t\t\t\n");
	TestTrue(TEXT("Read categorized catalog"), Library.ParseCatalog(Catalog, Error));
	TestEqual(TEXT("Full index retains hidden dependency"), Library.ByKey.Num(), 4);
	TestFalse(TEXT("Hidden-only category absent"), Library.Directories.Contains(TEXT("HiddenCategory")));
	FRELibraryQuery Q;
	Q.CatalogPath = TEXT("Equipment");
	TestEqual(TEXT("Recursion uses slash boundary"), Library.Query(Q).Num(), 1);
	Q.bRecursive = false;
	TestEqual(TEXT("Nonrecursive parent has no direct asset"), Library.Query(Q).Num(), 0);
	Q.CatalogPath.Reset();
	TestEqual(TEXT("Root holds empty category"), Library.Query(Q).Num(), 1);
	Q.bRecursive = true;
	Q.Search = TEXT("d/hide");
	TestEqual(TEXT("Path search respects whitelist"), Library.Query(Q).Num(), 0);
	FRELibraryWork Work;
	Work.bCancel = true;
	Error.Reset();
	TestFalse(TEXT("Index reading can be cancelled"), Library.ParseCatalog(Catalog, Error, &Work));
	TestTrue(TEXT("Cancellation has a reason"),
	    Error == NSLOCTEXT("RE2UE",
	                 "OperationCancelledTheOriginalLibraryWasPreserved",
	                 "Operation cancelled; the original library was preserved")
	                 .ToString());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMeshAPITest,
    "RE2UE.Native.MeshAndCodecAPI",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMeshAPITest::RunTest(const FString&)
{
	UStaticMesh* Static = NewObject<UStaticMesh>();
	Static->AddSourceModel();
	TestNotNull(TEXT("Static MeshDescription"), Static->CreateMeshDescription(0));
	USkeletalMesh* Skeletal = NewObject<USkeletalMesh>();
	Skeletal->AddLODInfo();
	TestNotNull(TEXT("Skeletal MeshDescription"), Skeletal->CreateMeshDescription(0));
	const ITextureFormat* Format = GetTextureFormatManager()->FindTextureFormat(TEXT("TFO_BC7"));
	if (TestNotNull(TEXT("Native Oodle BC7"), Format))
	{
		TestTrue(TEXT("Native BC7 decoding"), Format->CanDecodeFormat(PF_BC7));
	}
	return true;
}
