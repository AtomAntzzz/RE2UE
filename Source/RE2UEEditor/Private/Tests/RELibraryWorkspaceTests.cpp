#include "Library/RELibraryWorkspace.h"
#include "Library/RELibraryIO.h"
#include "Library/RELibraryThumbnailWriter.h"
#include "Library/RELibraryCreation.h"
#include "FileUtilities/ZipArchiveReader.h"
#include "FileUtilities/ZipArchiveWriter.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Windows/WindowsHWrapper.h"
#include "zstd.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryWorkspaceRoundTripTest, "RE2UE.Library.Workspace.RoundTrip", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryWorkspaceRoundTripTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Workspace") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	FString Error;
	FImage OriginalImage(64, 64, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	FMemory::Memset(OriginalImage.RawData.GetData(), 80, OriginalImage.RawData.Num());
	TArray<uint8> OriginalThumbnail;
	if (!TestTrue(TEXT("Encode original thumbnail"), RE2UE::EncodeLibraryThumbnail(OriginalImage, OriginalThumbnail, Error))) { AddError(Error); return false; }
	const FString Source = Root / TEXT("original.reassetlib");
	const FString Catalog = FString(TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\n")
		TEXT("a.mesh\tOriginal\tPeople\told\t\t\n")
		TEXT("a.mesh\tEnglish\tPeople\tenglish\tstm\ten\n")
		TEXT("a.tex\tHidden dependency\tTextures\t")) + FString::ChrN(140000, TEXT('t')) + TEXT("\t\t\n");
	{
		FZipArchiveWriter Writer(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Source));
		auto Add = [&](const FString& Name, const FString& Text)
		{
			FTCHARToUTF8 Utf8(*Text);
			Writer.AddFile(Name, MakeArrayView(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length()), FDateTime::UtcNow());
		};
		Add(TEXT("TEST/GameInfo_TEST.json"), TEXT("{\"GameName\":\"TEST\",\"GameInfoVersion\":1,\"fileVersionDict\":{\"MESH_VERSION\":\"1\",\"TEX_VERSION\":\"2\"},\"fileTypeWhiteList\":[\"mesh\"],\"custom\":\"preserved\"}"));
		Add(TEXT("TEST/packageInfo_TEST.json"), TEXT("{\"timestamp\":\"baseline\",\"author\":\"Preserve Me\"}"));
		Add(TEXT("TEST/REAssetCatalog_TEST.tsv"), Catalog);
		Add(TEXT("TEST/REAssetThumbnails/original.jp2"), TEXT("opaque thumbnail bytes"));
		Writer.AddFile(TEXT("TEST/REAssetLibrary_TEST_thumbnails/a.mesh-3434088819.jp2"), OriginalThumbnail, FDateTime::UtcNow());
		Add(TEXT("TEST/extra.bin"), TEXT("unknown member bytes"));
	}
	FREAssetLibrary Original;
	if (!TestTrue(TEXT("Load fixture"), Original.Load(Source, TEXT("id"), Error))) { AddError(Error); return false; }
	FRELibraryWorkspace Workspace;
	if (!TestTrue(TEXT("Open editable workspace"), Workspace.Open(Original, Error))) { AddError(Error); return false; }
	Workspace.GetLibrary().Entries[0]->DisplayName = TEXT("Renamed 中文");
	Workspace.GetLibrary().Entries[0]->Category = TEXT("Characters/Heroes");
	Workspace.GetLibrary().Entries[0]->Tags = TEXT("hero,edited");
	TestEqual(TEXT("Unsaved editing does not mutate browser"), Original.Entries[0]->DisplayName, FString(TEXT("Original")));
	if (!TestTrue(TEXT("Save edited catalog"), Workspace.Save(Error))) { AddError(Error); return false; }
	FREAssetLibrary Reopened;
	TestTrue(TEXT("Original package still loads"), Reopened.Load(Source, TEXT("id"), Error));
	TestEqual(TEXT("Saving does not package automatically"), Reopened.Entries[0]->DisplayName, FString(TEXT("Original")));
	TestTrue(TEXT("Browser can overlay saved catalog"), FRELibraryWorkspace::ApplySavedCatalog(Reopened, Error));
	TestEqual(TEXT("Saved names reappear"), Reopened.Entries[0]->DisplayName, FString(TEXT("Renamed 中文")));
	TestEqual(TEXT("Hidden entries retained"), Reopened.Entries.Num(), 3);
	TestEqual(TEXT("Variant remains independent"), Reopened.Entries[1]->DisplayName, FString(TEXT("English")));
	FImage Image(64, 64, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	FMemory::Memset(Image.RawData.GetData(), 255, Image.RawData.Num());
	TArray<uint8> NewThumbnail;
	if (!TestTrue(TEXT("Encode new workspace thumbnail"), RE2UE::EncodeLibraryThumbnail(Image, NewThumbnail, Error))) { AddError(Error); return false; }
	IFileManager::Get().MakeDirectory(*Workspace.ThumbnailDirectory(), true);
	const FString NewThumbnailMember = Workspace.GetLibrary().ThumbnailMember(*Workspace.GetLibrary().Entries[0]);
	TestTrue(TEXT("Write loose rendered thumbnail"), FFileHelper::SaveArrayToFile(NewThumbnail, *(Workspace.ThumbnailDirectory() / FPaths::GetCleanFilename(NewThumbnailMember))));
	int32 Changed = 0;
	const FString Diff = Root / TEXT("changes.zip");
	if (!TestTrue(TEXT("Export changed rows"), Workspace.ExportDiff(Diff, Changed, Error))) { AddError(Error); return false; }
	TestEqual(TEXT("Only edited record in diff"), Changed, 1);
	{
		FZipArchiveReader Reader(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Diff));
		TArray<uint8> Data;
		TestEqual(TEXT("One upstream TSV diff member"), Reader.GetFileNames().Num(), 1);
		TestTrue(TEXT("Read diff"), Reader.TryReadFile(Reader.GetFileNames()[0], Data));
		FString Text;
		FFileHelper::BufferToString(Text, Data.GetData(), Data.Num());
		TestTrue(TEXT("Diff contains edited metadata"), Text.Contains(TEXT("a.mesh\tRenamed 中文\tCharacters/Heroes\thero,edited\t\t\t\n")));
		TestFalse(TEXT("Diff excludes hidden unchanged rows"), Text.Contains(TEXT("a.tex")));
		TestFalse(TEXT("Diff excludes unchanged variant"), Text.Contains(TEXT("English")));
	}
	const FString Exported = Root / TEXT("edited.reassetlib");
	if (!TestTrue(TEXT("Package edited workspace"), Workspace.Package(Exported, Error))) { AddError(Error); return false; }
	FREAssetLibrary Packaged;
	TestTrue(TEXT("Exported package loads"), Packaged.Load(Exported, TEXT("id"), Error));
	TestEqual(TEXT("Package contains saved edit"), Packaged.Entries[0]->DisplayName, FString(TEXT("Renamed 中文")));
	TestEqual(TEXT("Package retains hidden records"), Packaged.Entries.Num(), 3);
	TArray<uint8> PackagedThumbnail;
	TestTrue(TEXT("Package includes workspace thumbnail"), RE2UE::ReadArchiveFile(Exported, NewThumbnailMember, PackagedThumbnail, Error));
	TestTrue(TEXT("Workspace thumbnail bytes preserved"), PackagedThumbnail == NewThumbnail);
	TArray<uint8> PackedBaseline, CatalogBytes;
	TestTrue(TEXT("Package contains NSA diff baseline"), RE2UE::ReadArchiveFile(Exported, TEXT("TEST/packedAssetCat_TEST.zst"), PackedBaseline, Error));
	TestTrue(TEXT("Read packaged catalog"), RE2UE::ReadArchiveFile(Exported, TEXT("TEST/REAssetCatalog_TEST.tsv"), CatalogBytes, Error));
	TArray<uint8> DecodedBaseline;
	DecodedBaseline.SetNumUninitialized(CatalogBytes.Num());
	const size_t DecodedSize = ZSTD_decompress(DecodedBaseline.GetData(), DecodedBaseline.Num(), PackedBaseline.GetData(), PackedBaseline.Num());
	TestEqual(TEXT("Baseline Zstd decodes"), uint64(DecodedSize), uint64(CatalogBytes.Num()));
	TestTrue(TEXT("Packaged baseline equals edited catalog"), DecodedBaseline == CatalogBytes);
	TArray<uint8> PackageInfo;
	TestTrue(TEXT("Read updated package metadata"), RE2UE::ReadArchiveFile(Exported, TEXT("TEST/packageInfo_TEST.json"), PackageInfo, Error));
	FString PackageInfoText;
	FFileHelper::BufferToString(PackageInfoText, PackageInfo.GetData(), PackageInfo.Num());
	TestTrue(TEXT("Package metadata keeps custom author"), PackageInfoText.Contains(TEXT("Preserve Me")));
	for (const FString Member : {TEXT("TEST/GameInfo_TEST.json"), TEXT("TEST/extra.bin"), TEXT("TEST/REAssetThumbnails/original.jp2")})
	{
		TArray<uint8> Before, After;
		TestTrue(TEXT("Read original member"), RE2UE::ReadArchiveFile(Source, Member, Before, Error));
		TestTrue(TEXT("Read exported member"), RE2UE::ReadArchiveFile(Exported, Member, After, Error));
		TestTrue(TEXT("Untouched member preserved: ") + Member, Before == After);
	}
	TestFalse(TEXT("Packaging never replaces existing file"), Workspace.Package(Exported, Error));
	TestFalse(TEXT("Package advances diff baseline"), Workspace.ExportDiff(Root / TEXT("empty.zip"), Changed, Error));
	TestEqual(TEXT("No differences after packaging"), Changed, 0);
	FRELibraryWorkspace ReopenedWorkspace;
	TestTrue(TEXT("Reopen workspace after packaging"), ReopenedWorkspace.Open(Original, Error));
	TestFalse(TEXT("Diff baseline survives reopening"), ReopenedWorkspace.ExportDiff(Root / TEXT("reopened-empty.zip"), Changed, Error));
	TestEqual(TEXT("Reopened baseline has no differences"), Changed, 0);
	TestTrue(TEXT("Write broken optional thumbnail"), FFileHelper::SaveStringToFile(TEXT("broken JP2"), *(Workspace.ThumbnailDirectory() / FPaths::GetCleanFilename(NewThumbnailMember))));
	const FString PartialPackage = Root / TEXT("skipped-thumbnail.reassetlib");
	TestTrue(TEXT("Bad optional thumbnail does not abort package"), Workspace.Package(PartialPackage, Error));
	TestEqual(TEXT("Bad optional thumbnail is reported"), Workspace.GetWarnings().Num(), 1);
	TArray<uint8> RetainedThumbnail;
	TestTrue(TEXT("Read retained original thumbnail"), RE2UE::ReadArchiveFile(PartialPackage, NewThumbnailMember, RetainedThumbnail, Error));
	TestTrue(TEXT("Bad loose thumbnail keeps original thumbnail"), RetainedThumbnail == OriginalThumbnail);
	const FString SavedCatalogPath = Workspace.CatalogPath();
	TArray<uint8> BeforeLockedSave, AfterLockedSave;
	FFileHelper::LoadFileToArray(BeforeLockedSave, *SavedCatalogPath);
	HANDLE Locked = CreateFileW(*SavedCatalogPath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	if (TestTrue(TEXT("Lock saved catalog fixture"), Locked != INVALID_HANDLE_VALUE))
	{
		Workspace.GetLibrary().Entries[0]->DisplayName = TEXT("Cannot commit");
		TestFalse(TEXT("Locked catalog reports save failure"), Workspace.Save(Error));
		CloseHandle(Locked);
		FFileHelper::LoadFileToArray(AfterLockedSave, *SavedCatalogPath);
		TestTrue(TEXT("Failed replacement preserves previous bytes"), BeforeLockedSave == AfterLockedSave);
	}
	Workspace.GetLibrary().Entries[0]->Tags = TEXT("invalid\tcolumn");
	TestFalse(TEXT("TSV delimiter in metadata is rejected"), Workspace.Save(Error));
	FREAssetLibrary Unchanged;
	TestTrue(TEXT("Load original for failed-save check"), Unchanged.Load(Source, TEXT("id"), Error));
	TestTrue(TEXT("Failed save preserves previous catalog"), FRELibraryWorkspace::ApplySavedCatalog(Unchanged, Error));
	TestEqual(TEXT("Valid previous tags survive"), Unchanged.Entries[0]->Tags, FString(TEXT("hero,edited")));
	FREAssetLibrary NoWorkspace;
	TestTrue(TEXT("Load newly exported package"), NoWorkspace.Load(Exported, TEXT("id"), Error));
	TestTrue(TEXT("Missing sidecar leaves valid archive usable"), FRELibraryWorkspace::ApplySavedCatalog(NoWorkspace, Error));
	TestTrue(TEXT("Write corrupt sidecar fixture"), FFileHelper::SaveStringToFile(TEXT("invalid catalog"), *Workspace.CatalogPath()));
	TestFalse(TEXT("Corrupt sidecar reports failure"), FRELibraryWorkspace::ApplySavedCatalog(Unchanged, Error));
	TestEqual(TEXT("Corrupt sidecar leaves loaded records intact"), Unchanged.Entries.Num(), 3);
	TestEqual(TEXT("Corrupt sidecar leaves metadata intact"), Unchanged.Entries[0]->Tags, FString(TEXT("hero,edited")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryWorkspaceBaselineTest, "RE2UE.Library.Workspace.PackedBaseline", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryWorkspaceBaselineTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/WorkspaceBaseline") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	// Independent Zstandard fixture: two rows, with "Old name" in its baseline.
	TArray<uint8> Packed;
	FBase64::Decode(TEXT("KLUv/SBxiQMARmlsZSBQYXRoCURpc3BsYXkgTmFtZQlDYXRlZ29yeQlUYWdzCVBsYXRmb3JtCUxhbmd1YWdlCmEubWVzaAlPbGQgbmFtZQlQZW9wbGUJb2xkCQkKYS50ZXgJSGlkZGVuCVRleHR1cmVzCWtlZXAJCQo="), Packed);
	for (bool bCorrupt : {false, true})
	{
		const FString Source = Root / (bCorrupt ? TEXT("corrupt.reassetlib") : TEXT("valid.reassetlib"));
		{
			FZipArchiveWriter Writer(FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*Source));
			auto Add = [&](const FString& Name, const FString& Text)
			{
				FTCHARToUTF8 Utf8(*Text);
				Writer.AddFile(Name, MakeArrayView(reinterpret_cast<const uint8*>(Utf8.Get()), Utf8.Length()), FDateTime::UtcNow());
			};
			Add(TEXT("TEST/GameInfo_TEST.json"), TEXT("{\"GameName\":\"TEST\",\"GameInfoVersion\":1,\"fileVersionDict\":{\"MESH_VERSION\":\"1\"},\"fileTypeWhiteList\":[\"mesh\"]}"));
			Add(TEXT("TEST/packageInfo_TEST.json"), TEXT("{\"timestamp\":\"test\"}"));
			Add(TEXT("TEST/REAssetCatalog_TEST.tsv"), TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\na.mesh\tNew name\tPeople\told\t\t\na.tex\tHidden\tTextures\tkeep\t\t\n"));
			if (bCorrupt) { Add(TEXT("TEST/packedAssetCat_TEST.zst"), TEXT("broken baseline")); }
			else { Writer.AddFile(TEXT("TEST/packedAssetCat_TEST.zst"), Packed, FDateTime::UtcNow()); }
		}
		FString Error;
		FREAssetLibrary Library;
		if (!TestTrue(TEXT("Load baseline fixture"), Library.Load(Source, TEXT("id"), Error))) { AddError(Error); return false; }
		FRELibraryWorkspace Workspace;
		if (!TestTrue(TEXT("Open remains available with an optional baseline"), Workspace.Open(Library, Error))) { AddError(Error); return false; }
		int32 Changed = 0;
		if (!bCorrupt)
		{
			TestTrue(TEXT("Diff compares packed original instead of current TSV"), Workspace.ExportDiff(Root / TEXT("changes.zip"), Changed, Error));
			TestEqual(TEXT("Packed baseline reveals one renamed record"), Changed, 1);
			TestTrue(TEXT("Valid baseline has no warnings"), Workspace.GetWarnings().IsEmpty());
		}
		else
		{
			TestEqual(TEXT("Corrupt optional baseline is visible"), Workspace.GetWarnings().Num(), 1);
			TestFalse(TEXT("Corrupt baseline cannot silently generate misleading diff"), Workspace.ExportDiff(Root / TEXT("invalid.zip"), Changed, Error));
			TestTrue(TEXT("Diff reports baseline problem"), Error.Contains(TEXT("baseline")));
			Workspace.GetLibrary().Entries[0]->Tags = TEXT("edited");
			TestTrue(TEXT("Corrupt baseline does not block catalog editing"), Workspace.Save(Error));
			const FString Repacked = Root / TEXT("repaired.reassetlib");
			TestTrue(TEXT("Repack repairs optional baseline"), Workspace.Package(Repacked, Error));
			TestTrue(TEXT("Successful repack clears baseline warning"), Workspace.GetWarnings().IsEmpty());
			TestFalse(TEXT("Repaired baseline correctly has no changes"), Workspace.ExportDiff(Root / TEXT("empty.zip"), Changed, Error));
			TestEqual(TEXT("Repaired baseline has zero changes"), Changed, 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryWorkspaceSourceUpdateTest, "RE2UE.Library.Workspace.SourceUpdate", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryWorkspaceSourceUpdateTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/WorkspaceUpdate") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	FRELibraryCreationRequest Request;
	Request.Name = TEXT("Update fixture");
	Request.Game = TEXT("TEST");
	Request.Source = ERELibraryCreationSource::ListFile;
	Request.SourcePath = Root / TEXT("source.list");
	FRELibraryCreationPreview Preview;
	FString Error;
	FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.1\n"), *Request.SourcePath);
	if (!TestTrue(TEXT("Preview original"), RE2UE::PreviewLibraryCreation(Request, Preview, Error))) { AddError(Error); return false; }
	const FString Installed = Root / TEXT("installed.reassetlib");
	if (!TestTrue(TEXT("Create installed source"), RE2UE::CreateLibraryPackage(Request, Preview, Installed, Error))) { AddError(Error); return false; }
	FREAssetLibrary Library;
	TestTrue(TEXT("Load original source"), Library.Load(Installed, TEXT("id"), Error));
	FRELibraryWorkspace OldWorkspace;
	if (!TestTrue(TEXT("Open original workspace"), OldWorkspace.Open(Library, Error))) { AddError(Error); return false; }
	OldWorkspace.GetLibrary().Entries[0]->DisplayName = TEXT("Old local edit");
	TestTrue(TEXT("Save old local edit"), OldWorkspace.Save(Error));
	const FString OldCatalog = OldWorkspace.CatalogPath();
	TArray<uint8> OldBytes;
	FFileHelper::LoadFileToArray(OldBytes, *OldCatalog);
	FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.1\nnatives/stm/new.mesh.1\n"), *Request.SourcePath);
	TestTrue(TEXT("Preview newer source"), RE2UE::PreviewLibraryCreation(Request, Preview, Error));
	const FString Update = Root / TEXT("update.reassetlib");
	if (!TestTrue(TEXT("Create newer package"), RE2UE::CreateLibraryPackage(Request, Preview, Update, Error))) { AddError(Error); return false; }
	TestTrue(TEXT("Install update at same path"), FREAssetLibrary::Install(Update, TEXT("id"), Installed, Error));
	FREAssetLibrary Updated;
	TestTrue(TEXT("Load updated source"), Updated.Load(Installed, TEXT("id"), Error));
	TestFalse(TEXT("Old edits are not silently overlaid on new source"), FRELibraryWorkspace::ApplySavedCatalog(Updated, Error));
	TestTrue(TEXT("Source mismatch reports preserved edit location"), Error.Contains(OldCatalog));
	TestEqual(TEXT("New upstream records remain available"), Updated.Entries.Num(), 2);
	TestEqual(TEXT("New source metadata remains intact"), Updated.Entries[0]->DisplayName, FString(TEXT("a.mesh")));
	FRELibraryWorkspace Current;
	if (!TestTrue(TEXT("Updated library is editable despite old workspace"), Current.Open(Updated, Error))) { AddError(Error); return false; }
	TestEqual(TEXT("Previous edits warning is visible"), Current.GetWarnings().Num(), 1);
	Current.GetLibrary().Entries[0]->DisplayName = TEXT("Current local edit");
	TestTrue(TEXT("Save into a new source folder"), Current.Save(Error));
	TestTrue(TEXT("Old and new catalogs are separate"), OldCatalog != Current.CatalogPath());
	TArray<uint8> Retained;
	FFileHelper::LoadFileToArray(Retained, *OldCatalog);
	TestTrue(TEXT("Old edited TSV remains recoverable unchanged"), Retained == OldBytes);
	TestTrue(TEXT("Current edits apply to the current source"), FRELibraryWorkspace::ApplySavedCatalog(Updated, Error));
	TestEqual(TEXT("Current edit is loaded"), Updated.Entries[0]->DisplayName, FString(TEXT("Current local edit")));
	TestEqual(TEXT("Current edit keeps new asset"), Updated.Entries.Num(), 2);
	TestFalse(TEXT("Already-open old editor cannot mix old catalog with updated archive"), OldWorkspace.Package(Root / TEXT("wrong.reassetlib"), Error));
	TestTrue(TEXT("Source-change failure explains reopening"), Error.Contains(TEXT("Reopen")));
	TestFalse(TEXT("No mixed-source package is published"), IFileManager::Get().FileExists(*(Root / TEXT("wrong.reassetlib"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryLocalizedCatalogTest, "RE2UE.Library.Workspace.LocalizedCatalog",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryLocalizedCatalogTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/LocalizedCatalog") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	FRELibraryCreationRequest Request;
	Request.Name = TEXT("Localized fixture");
	Request.Game = TEXT("TEST");
	Request.Source = ERELibraryCreationSource::ListFile;
	Request.SourcePath = Root / TEXT("source.list");
	FFileHelper::SaveStringToFile(TEXT("natives/stm/models/ch123.mesh.1\nnatives/stm/models/other.mesh.1\n"), *Request.SourcePath);
	FRELibraryCreationPreview Preview;
	FString Error;
	if (!TestTrue(TEXT("Preview source"), RE2UE::PreviewLibraryCreation(Request, Preview, Error))) { return false; }
	const FString Folder = TEXT("Characters/Sasaki Kojiro");
	const FString FolderZh = TEXT("Characters/佐佐木小次郎");
	auto& Character = *Preview.Library.Entries[0];
	Character.DisplayName = TEXT("Kojiro Body");
	Character.DisplayNameZhHans = TEXT("小次郎 身体");
	Character.Category = Folder / TEXT("Model");
	Character.CategoryZhHans = FolderZh / TEXT("Model");
	Character.Aliases = TEXT("佐佐木小次郎;Sasaki");
	const FString Package = Root / TEXT("fixture.reassetlib");
	if (!TestTrue(TEXT("Create localized package"), RE2UE::CreateLibraryPackage(Request, Preview, Package, Error))) { return false; }
	FREAssetLibrary Library;
	if (!TestTrue(TEXT("Read localized catalog"), Library.Load(Package, TEXT("fixture"), Error))) { return false; }
	const FString CachePath = Package + TEXT(".index");
	TestTrue(TEXT("Write cache"), Library.SaveCache(CachePath));
	FREAssetLibrary Hot;
	Hot.PackagePath = Package;
	Hot.Id = Library.Id;
	if (!TestTrue(TEXT("Read cache"), Hot.ReadCache(CachePath))) { return false; }
	auto& I18n = FInternationalization::Get();
	const FString PreviousLanguage = I18n.GetCurrentLanguage()->GetName();
	ON_SCOPE_EXIT { I18n.SetCurrentLanguage(PreviousLanguage); };
	for (const TCHAR* Language : {TEXT("zh-Hans"), TEXT("en"), TEXT("zh-CN")})
	{
		const bool bChinese = FString(Language).StartsWith(TEXT("zh"));
		TestTrue(TEXT("Select editor language"), I18n.SetCurrentLanguage(Language));
		TestEqual(TEXT("Displayed item name"), Hot.Entries[0]->GetDisplayName(), bChinese ? Character.DisplayNameZhHans : Character.DisplayName);
		TestEqual(TEXT("Parent directory label"), Hot.GetDisplayDirectory(Folder), bChinese ? FolderZh : Folder);
		TestEqual(TEXT("Canonical directory is stable"), Hot.Entries[0]->Category, Character.Category);
		TestEqual(TEXT("Empty translation uses original name"), Hot.Entries[1]->GetDisplayName(), Hot.Entries[1]->DisplayName);
		FRELibraryQuery Query;
		Query.CatalogPath = Folder;
		Query.bSearchAssetPaths = false;
		for (const TCHAR* Search : {TEXT("ch123"), TEXT("小次郎 身体"), TEXT("佐佐木小次郎"), TEXT("Kojiro Body")})
		{
			Query.Search = Search;
			TestEqual(TEXT("Name or alias matches ") + Query.Search, Hot.Query(Query).Num(), 1);
		}
	}
	FRELibraryWorkspace Workspace;
	if (!TestTrue(TEXT("Open localized workspace"), Workspace.Open(Hot, Error))) { return false; }
	Workspace.GetLibrary().Entries[0]->Aliases += TEXT(";extra");
	int32 Changed = 0;
	TestTrue(TEXT("Alias-only edit produces a diff"), Workspace.ExportDiff(Root / TEXT("diff.zip"), Changed, Error));
	TestEqual(TEXT("One alias changed"), Changed, 1);
	TestTrue(TEXT("Apply saved localized workspace"), FRELibraryWorkspace::ApplySavedCatalog(Hot, Error));
	TestEqual(TEXT("Alias survived workspace save"), Hot.Entries[0]->Aliases, Character.Aliases + TEXT(";extra"));
	const FString Export = Root / TEXT("export.reassetlib");
	if (!TestTrue(TEXT("Repackage localized workspace"), Workspace.Package(Export, Error))) { return false; }
	FREAssetLibrary Reopened;
	if (!TestTrue(TEXT("Read repacked catalog"), Reopened.Load(Export, Hot.Id, Error))) { return false; }
	TestTrue(TEXT("All portable metadata preserved"), Hot.Entries[0]->HasSameMetadata(*Reopened.Entries[0]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9LibraryMaintenanceTest, "RE2UE.RE9.Library.Maintenance", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9LibraryMaintenanceTest::RunTest(const FString&)
{
	const FString Installed = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_LIBRARY"));
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_MAINTENANCE"));
	if (Installed.IsEmpty() || Root.IsEmpty())
	{
		AddInfo(TEXT("RE9 maintenance fixture not configured."));
		return true;
	}
	const FString Source = Root / TEXT("source.reassetlib");
	if (!TestEqual(TEXT("Copy installed package to new maintenance directory"), IFileManager::Get().Copy(*Source, *Installed, false), uint32(0))) return false;
	const FString Key = TEXT("RE9|RE9|character/ch/ch01/0100/01/00/ch0100_01_00.mesh||");
	const FString Packed = Root / TEXT("edited.reassetlib");
	FString Error;
	{
		FREAssetLibrary Library;
		FRELibraryWorkspace Workspace;
		if (!Library.Load(Source, TEXT("RE9"), Error) || !Workspace.Open(Library, Error))
		{
			AddError(Error);
			return false;
		}
		auto Entry = Workspace.GetLibrary().ByKey.FindRef(Key);
		if (!TestTrue(TEXT("Find real model"), Entry.IsValid())) return false;
		Entry->DisplayName = TEXT("RE9 edited right arm");
		Entry->Category = TEXT("Characters/Local");
		Entry->CategoryZhHans = TEXT("角色/本地");
		Entry->Tags = TEXT("local,edited");
		int32 Changed = 0;
		if (!Workspace.Save(Error) || !Workspace.ExportDiff(Root / TEXT("user-edits.zip"), Changed, Error) || !Workspace.Package(Packed, Error))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("One edited row in diff"), Changed, 1);
	}
	FREAssetLibrary Reopened;
	if (!Reopened.Load(Packed, TEXT("RE9"), Error))
	{
		AddError(Error);
		return false;
	}
	const auto Entry = Reopened.ByKey.FindRef(Key);
	if (!TestTrue(TEXT("Edited identity survives packaging"), Entry.IsValid())) return false;
	TestEqual(TEXT("Display name"), Entry->DisplayName, FString(TEXT("RE9 edited right arm")));
	TestEqual(TEXT("Category"), Entry->Category, FString(TEXT("Characters/Local")));
	TestEqual(TEXT("Tags"), Entry->Tags, FString(TEXT("local,edited")));
	TestEqual(TEXT("Source suffix"), Entry->Version, FString(TEXT("250925211")));
	return true;
}
