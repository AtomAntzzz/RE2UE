#include "Library/RELibraryCreation.h"
#include "Library/RELibraryWorkspace.h"
#include "Library/RELibraryIO.h"
#include "FileUtilities/ZipArchiveReader.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStreamingTextureRowsTest, "RE2UE.Library.StreamingTextureRows",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStreamingTextureRowsTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Versions.Add(TEXT("TEX_VERSION"), TEXT("34"));
	const FString Rows = FREAssetLibrary::CatalogHeader(false) +
	    TEXT("\nstreaming/prop.tex\tHD\tPaired\t\t\t\t34")
	    TEXT("\nprop.tex\tBody\tProps\t\t\t\t")
	    TEXT("\nstreaming/prop.tex\tOlder\tOld\t\t\t\t30")
	    TEXT("\nstreaming/prop.tex\tLocalized\tLocalized\t\t\tja\t34")
	    TEXT("\nstreaming/only.tex\tOnly\tOnly\t\t\t\t34");
	FString Error;
	if (!TestTrue(TEXT("Open a legacy catalog with streaming rows"), Library.ParseCatalog(Rows, Error))) return false;
	TestEqual(TEXT("All source records retained"), Library.Entries.Num(), 5);
	Library.SetBrowseTypes({TEXT("tex")});
	TestEqual(TEXT("Only the matching companion is hidden"), Library.Query({}).Num(), 4);
	TestFalse(TEXT("Companion folder hidden"), Library.Directories.Contains(TEXT("Paired")));
	TestTrue(TEXT("Base remains visible"), Library.Directories.Contains(TEXT("Props")));
	TestTrue(TEXT("Different version remains visible"), Library.Directories.Contains(TEXT("Old")));
	TestTrue(TEXT("Different language remains visible"), Library.Directories.Contains(TEXT("Localized")));
	TestTrue(TEXT("Unpaired texture remains visible"), Library.Directories.Contains(TEXT("Only")));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibrarySourceVersionsTest, "RE2UE.Library.SourceVersions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibrarySourceVersionsTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/SourceVersions") / FGuid::NewGuid().ToString();
	const FString Native = Root / TEXT("natives/stm/assets");
	IFileManager::Get().MakeDirectory(*Native, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	const TCHAR* Sources[] = {TEXT("hero.mesh.221108797"), TEXT("hero.mesh.241111606"), TEXT("old.tex.34"),
	    TEXT("new.tex.241106027"), TEXT("old.mdf2.32"), TEXT("new.mdf2.45")};
	for (const TCHAR* Source : Sources)
		TestTrue(TEXT("Create versioned source fixture"), FFileHelper::SaveStringToFile(TEXT("fixture"), *(Native / Source)));
	FRELibraryCreationRequest Request;
	Request.Name = TEXT("Mixed versions");
	Request.Game = TEXT("VERSIONS");
	Request.Source = ERELibraryCreationSource::NativesDirectory;
	Request.SourcePath = Root;
	FRELibraryCreationPreview Preview;
	FString Error;
	if (!TestTrue(TEXT("Preview mixed directory"), RE2UE::PreviewLibraryCreation(Request, Preview, Error))) return false;
	TestEqual(TEXT("No original version is discarded"), Preview.Library.Entries.Num(), int32(UE_ARRAY_COUNT(Sources)));
	TestEqual(TEXT("Different versions are not duplicate files"), Preview.DuplicateFiles, 0);
	const FString Package = Root / TEXT("original.reassetlib");
	if (!TestTrue(TEXT("Package mixed versions"), RE2UE::CreateLibraryPackage(Request, Preview, Package, Error))) return false;
	FREAssetLibrary Library;
	if (!TestTrue(TEXT("Reload original package"), Library.Load(Package, Request.Game, Error))) return false;
	TSet<FString> Resolved;
	for (const auto& Entry : Library.Entries)
	{
		FString Source;
		if (TestTrue(TEXT("Resolve exact entry version"), Library.SourcePath(*Entry, Root, TEXT("stm"), Source, Error)))
		{
			TestTrue(TEXT("Resolved original file exists"), IFileManager::Get().FileExists(*Source));
			Resolved.Add(FPaths::GetCleanFilename(Source));
		}
	}
	TestEqual(TEXT("All source suffixes survive reload"), Resolved.Num(), int32(UE_ARRAY_COUNT(Sources)));
	for (const TCHAR* Source : Sources) TestTrue(TEXT("Retained source filename"), Resolved.Contains(Source));
	FREAssetEntry Reference;
	Reference.Path = TEXT("assets/old.tex");
	Reference.Type = TEXT("tex");
	FString Version;
	Library.Versions.Add(TEXT("TEX_VERSION"), TEXT("241106027"));
	TestTrue(TEXT("Temporary dependency reference finds its catalog entry"), Library.ResolveVersion(Reference, Version, Error));
	TestEqual(TEXT("Old dependency does not inherit the new global suffix"), Version, FString(TEXT("34")));
	Reference.Path = TEXT("assets/hero.mesh");
	Reference.Type = TEXT("mesh");
	TestFalse(TEXT("Ambiguous versionless reference is rejected"), Library.ResolveVersion(Reference, Version, Error));
	TestTrue(TEXT("Ambiguity is explained"), Error.Contains(TEXT("Ambiguous source versions")));
	Reference.Version = TEXT("221108797");
	TestTrue(TEXT("An explicit old version resolves the ambiguity"), Library.ResolveVersion(Reference, Version, Error));
	TestEqual(TEXT("Explicit suffix wins"), Version, Reference.Version);
	const FString Cache = Root / TEXT("versions.index");
	TestTrue(TEXT("Save version-aware cache"), Library.SaveCache(Cache));
	FREAssetLibrary Cached;
	Cached.Id = Library.Id;
	Cached.PackagePath = Package;
	if (!TestTrue(TEXT("Read version-aware cache"), Cached.ReadCache(Cache))) return false;
	TestEqual(TEXT("Cache retains all versioned rows"), Cached.Entries.Num(), Library.Entries.Num());
	for (const auto& Entry : Library.Entries)
	{
		const auto* RoundTrip = Cached.ByKey.Find(Entry->Key);
		if (TestNotNull(TEXT("Cache retains stable keys"), RoundTrip))
			TestEqual(TEXT("Cache retains original version"), (*RoundTrip)->Version, Entry->Version);
	}
	FRELibraryWorkspace Workspace;
	if (!TestTrue(TEXT("Open versioned editor workspace"), Workspace.Open(Library, Error))) return false;
	const FString OldKey = TEXT("VERSIONS|VERSIONS|assets/hero.mesh|||221108797");
	const auto* OldEntry = Workspace.GetLibrary().ByKey.Find(OldKey);
	if (!TestNotNull(TEXT("Old same-path version has its own identity"), OldEntry)) return false;
	(*OldEntry)->DisplayName = TEXT("User's old model name");
	TestTrue(TEXT("Save edits without losing suffixes"), Workspace.Save(Error));
	int32 Changed = 0;
	const FString Diff = Root / TEXT("edited.zip");
	if (TestTrue(TEXT("Export versioned edit"), Workspace.ExportDiff(Diff, Changed, Error)))
	{
		TestEqual(TEXT("Only the edited version is in the diff"), Changed, 1);
		FZipArchiveReader Archive(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Diff));
		TArray<uint8> Bytes;
		TestTrue(TEXT("Read exported diff"), Archive.TryReadFile(Archive.GetFileNames()[0], Bytes));
		FString Text;
		FFileHelper::BufferToString(Text, Bytes.GetData(), Bytes.Num());
		FREAssetLibrary Edited;
		Edited.Id = Library.Id;
		Edited.Game = Library.Game;
		if (TestTrue(TEXT("Parse exported version column"), Edited.ParseCatalog(Text, Error)))
		{
			TestEqual(TEXT("Diff retains exact old suffix"), Edited.Entries[0]->Version, FString(TEXT("221108797")));
			TestEqual(TEXT("Diff retains user metadata"), Edited.Entries[0]->DisplayName, FString(TEXT("User's old model name")));
		}
	}
	const FString Repacked = Root / TEXT("edited.reassetlib");
	if (!TestTrue(TEXT("Repackage edited versions"), Workspace.Package(Repacked, Error))) return false;
	FREAssetLibrary Reloaded;
	if (TestTrue(TEXT("Reload edited package"), Reloaded.Load(Repacked, Request.Game, Error)))
	{
		TestEqual(TEXT("Repack preserves all variants"), Reloaded.Entries.Num(), Library.Entries.Num());
		TestEqual(TEXT("Repack preserves the user's old-version name"), Reloaded.ByKey.FindChecked(OldKey)->DisplayName, FString(TEXT("User's old model name")));
	}
	FREAssetLibrary Legacy;
	Legacy.Id = TEXT("VERSIONS");
	Legacy.Game = TEXT("VERSIONS");
	Legacy.Versions.Add(TEXT("MESH_VERSION"), TEXT("241111606"));
	const FString Header = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage");
	const FString Row = TEXT("assets/hero.mesh\tExisting user name\tCharacter\tHero\t\t");
	if (!TestTrue(TEXT("Old six-column catalogs remain supported"), Legacy.ParseCatalog(Header + TEXT("\n") + Row + TEXT("\n"), Error))) return false;
	const FString LegacyKey = Legacy.Entries[0]->Key;
	TestTrue(TEXT("Old catalogs retain their declared suffix"), Legacy.ResolveVersion(*Legacy.Entries[0], Version, Error));
	TestEqual(TEXT("Legacy global version"), Version, FString(TEXT("241111606")));
	TestTrue(TEXT("Add version to existing row"), Legacy.ParseCatalog(Header + TEXT("\tVersion\n") + Row + TEXT("\t241111606\n"), Error));
	TestEqual(TEXT("Adding a version preserves saved identity and mappings"), Legacy.Entries[0]->Key, LegacyKey);
	TestEqual(TEXT("Adding a version preserves user metadata"), Legacy.Entries[0]->DisplayName, FString(TEXT("Existing user name")));
	TestFalse(TEXT("Reject unsafe version field"), Legacy.ParseCatalog(Header + TEXT("\tVersion\n") + Row + TEXT("\t../241111606\n"), Error));
	return true;
}
