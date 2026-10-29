#include "Misc/AutomationTest.h"
#include "HAL/PlatformMisc.h"
#include "Library/RELibraryIO.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "TextureFormatManager.h"
#include "Interfaces/ITextureFormat.h"
#include "Library/REAssetLibrary.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRENativeIOTest, "RE2UE.Native.LibraryIO", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRENativeIOTest::RunTest(const FString&)
{
    const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE"));
    if (!TestFalse(TEXT("Real package supplied"), Package.IsEmpty())) return false;
    TArray<uint8> Data;
    FString Error;
    if (!TestTrue(TEXT("Read compressed GameInfo: ") + Error, RE2UE::ReadArchiveFile(Package, TEXT("DD2/GameInfo_DD2.json"), Data, Error))) return false;
    TestTrue(TEXT("GameInfo has content"), Data.Num() > 100);
    if (!TestTrue(TEXT("Read thumbnail"), RE2UE::ReadArchiveFile(Package, TEXT("DD2/REAssetLibrary_DD2_thumbnails/wp05_009.mesh-878868016.jp2"), Data, Error))) return false;
    FImage Image;
    if (!TestTrue(TEXT("Decode actual JP2"), RE2UE::DecodeThumbnail(Data, Image, Error))) return false;
    TestEqual(TEXT("Thumbnail width"), Image.SizeX, 256);
    TestEqual(TEXT("Thumbnail height"), Image.SizeY, 256);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECatalogTest, "RE2UE.Library.CatalogAndPaths", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECatalogTest::RunTest(const FString&)
{
    FREAssetLibrary Library;
    FString Error;
    if (!TestTrue(TEXT("Load complete DD2 catalog"), Library.Load(FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE")), TEXT("DD2"), Error))) return false;
    TestEqual(TEXT("All metadata entries retained"), Library.Entries.Num(), 239411);
    int32 Variants = 0;
    for (const auto& Entry : Library.Entries) Variants += !Entry->Platform.IsEmpty() || !Entry->Language.IsEmpty();
    TestEqual(TEXT("Variants stay separate"), Variants, 7430);
    FRELibraryQuery Query;
    Query.Directory = TEXT("character/wp/wp05/009");
    Query.Search = TEXT("wp05_009.mesh");
    auto Found = Library.Query(Query);
    if (!TestEqual(TEXT("Scoped weapon search"), Found.Num(), 1)) return false;
    FString Path;
    TestTrue(TEXT("Resolve exact version"), Library.SourcePath(*Found[0], TEXT("C:/Extracted"), TEXT("stm"), Path, Error));
    TestEqual(TEXT("Exact source path"), Path, FString(TEXT("C:/Extracted/natives/stm/character/wp/wp05/009/wp05_009.mesh.240423143")));
    TestEqual(TEXT("Upstream thumbnail identity"), Library.ThumbnailMember(*Found[0]), FString(TEXT("DD2/REAssetLibrary_DD2_thumbnails/wp05_009.mesh-878868016.jp2")));
    Query.Directory = TEXT("environment");
    TestEqual(TEXT("No search outside selected directory"), Library.Query(Query).Num(), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECatalogBoundaryTest, "RE2UE.Library.InvalidCatalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECatalogBoundaryTest::RunTest(const FString&)
{
    FREAssetLibrary Library;
    Library.Id = Library.Game = TEXT("Test");
    FString Error;
    const FString Header = TEXT("File Path\tDisplay Name\tCategory (Forward Slash Separated)\tTags (Comma Separated)\tPlatform Extension\tLanguage Extension\n");
    TestFalse(TEXT("Reject missing columns"), Library.ParseCatalog(Header + TEXT("x.mesh\tx\n"), Error));
    TestFalse(TEXT("Reject traversal"), Library.ParseCatalog(Header + TEXT("../x.mesh\tx\tc\tt\t\t\n"), Error));
    TestFalse(TEXT("Reject normalized duplicates"), Library.ParseCatalog(Header + TEXT("A/x.mesh\tx\tc\tt\t\t\na/X.mesh\tx\tc\tt\t\t\n"), Error));
    TestTrue(TEXT("Unknown type remains browsable"), Library.ParseCatalog(Header + TEXT("a/x.unknown\tx\tc\tt\t\t\n"), Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMeshAPITest, "RE2UE.Native.MeshAndCodecAPI", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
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
        TestTrue(TEXT("Native BC7 decoding"), Format->CanDecodeFormat(PF_BC7));
    return true;
}
