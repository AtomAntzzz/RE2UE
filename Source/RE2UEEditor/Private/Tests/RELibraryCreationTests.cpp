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
	TestFalse(TEXT("Invalid external thumbnail rejects whole package"), RE2UE::CreateLibraryPackage(Request, Preview, InvalidPackage, Error));
	TestFalse(TEXT("Invalid thumbnail does not publish partial output"), IFileManager::Get().FileExists(*InvalidPackage));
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
	FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.1\nnatives/stm/b.mesh.2\n"), *Request.SourcePath);
	TestFalse(TEXT("Reject mixed versions instead of choosing largest"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	TestTrue(TEXT("Conflict identifies type and versions"), Error.Contains(TEXT("mesh")) && Error.Contains(TEXT("1")) && Error.Contains(TEXT("2")));
	FFileHelper::SaveStringToFile(TEXT("natives/stm/../a.mesh.1\n"), *Request.SourcePath);
	TestFalse(TEXT("Reject path traversal"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.1.unrecognized\n"), *Request.SourcePath);
	TestFalse(TEXT("Reject ambiguous suffix"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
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
