#include "UI/SREGameExtractor.h"
#include "Formats/REPakCategories.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Library/RELibraryCreation.h"
#include "Operations/REExtractionCatalog.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// Find controls by the label users see, so the test exercises their real change delegates.
	bool ContainsText(const TSharedRef<SWidget>& Widget, const FText& Text)
	{
		if (Widget->GetTypeAsString() == TEXT("STextBlock") && StaticCastSharedRef<STextBlock>(Widget)->GetText().EqualTo(Text))
		{
			return true;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Index < Children->Num(); ++Index)
		{
			if (ContainsText(Children->GetChildAt(Index), Text))
			{
				return true;
			}
		}
		return false;
	}

	TSharedPtr<SWidget> FindControl(const TSharedRef<SWidget>& Widget, const FString& Type, const FText& Label = FText::GetEmpty(), FName Tag = NAME_None)
	{
		if (Widget->GetTypeAsString() == Type && (Label.IsEmpty() || ContainsText(Widget, Label)) && (Tag.IsNone() || Widget->GetTag() == Tag))
		{
			return Widget;
		}
		FChildren* Children = Widget->GetChildren();
		for (int32 Index = 0; Index < Children->Num(); ++Index)
		{
			TSharedPtr<SWidget> Found = FindControl(Children->GetChildAt(Index), Type, Label, Tag);
			if (Found)
			{
				return Found;
			}
		}
		return nullptr;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGameExtractorInteractionTest, "RE2UE.UI.GameExtractorSelectionAndOutput", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGameExtractorInteractionTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/ExtractorUI") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	const TArray<FString> Resources{TEXT("natives/stm/characters/hero.mesh.1"),
	    TEXT("natives/stm/characters/rival.mesh.1"),
	    TEXT("natives/stm/characters/hero.tex.2"),
	    TEXT("natives/stm/streaming/characters/hero.tex.2"),
	    TEXT("natives/stm/props/box.mesh.1"),
	    TEXT("natives/stm/characters/hero.chain.3")};
	// An uncompressed v4 archive: 16-byte header, 48-byte directory entries, one distinct byte per resource.
	// Codec and hash correctness are independently covered by REPakFixtures; this fixture tests UI selection.
	TArray<uint8> PakBytes;
	FMemoryWriter Writer(PakBytes);
	uint32 Magic = 0x414b504b;
	uint32 Version = 4;
	uint32 Count = Resources.Num();
	uint32 Reserved = 0;
	Writer << Magic << Version << Count << Reserved;
	for (int32 Index = 0; Index < Resources.Num(); ++Index)
	{
		const uint64 Hash = FREPakArchive::HashPath(Resources[Index]);
		uint32 UpperHash = uint32(Hash >> 32);
		uint32 LowerHash = uint32(Hash);
		uint64 Offset = 16 + Resources.Num() * 48 + Index;
		uint64 Size = 1;
		uint64 Flags = 0;
		uint64 Checksum = 0;
		Writer << UpperHash << LowerHash << Offset << Size << Size << Flags << Checksum;
	}
	for (uint8 Index = 0; Index < Resources.Num(); ++Index)
	{
		uint8 Payload = Index + 0x10;
		Writer << Payload;
	}
	Writer.Close();
	const FString PakPath = Root / TEXT("re_chunk_000.pak");
	if (!TestTrue(TEXT("Write UI fixture PAK"), FFileHelper::SaveArrayToFile(PakBytes, *PakPath)))
	{
		return false;
	}
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("TEST");
	Library->Game = TEXT("TEST");
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("1")}, {TEXT("TEX_VERSION"), TEXT("2")}, {TEXT("CHAIN_VERSION"), TEXT("3")}};
	FString Error;
	if (!TestTrue(TEXT("Parse UI fixture catalog"),
	        Library->ParseCatalog(TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\n") TEXT("characters/hero.mesh\tHero\tCharacters\t\t\t\n")
	                                  TEXT("characters/rival.mesh\tRival\tCharacters\t\t\t\n") TEXT("characters/hero.tex\tHero texture\tCharacters\t\t\t\n") TEXT("props/box.mesh\tBox\tProps\t\t\t\n")
	                                      TEXT("characters/hero.chain\tHero chain\tCharacters\t\t\t\n"),
	            Error)))
	{
		AddError(Error);
		return false;
	}
	const TSharedPtr<FREAssetEntry>* Selected = Library->Entries.FindByPredicate([](const TSharedPtr<FREAssetEntry>& Entry) { return Entry->Path == TEXT("characters/hero.tex"); });
	if (!TestNotNull(TEXT("Selected texture exists in catalog"), Selected))
	{
		return false;
	}
	FRESourceBinding Binding;
	Binding.Game = TEXT("TEST");
	Binding.Platform = TEXT("stm");
	Binding.GameExecutable = Root / TEXT("fixture.exe");
	Binding.Root = Root / TEXT("Extracted");
	int32 RefreshCount = 0;
	auto Extractor = SNew(SREGameExtractor).Library(Library).Binding(Binding).SelectedKeys(TArray<FString>{(*Selected)->Key}).OnExtracted_Lambda([&RefreshCount] { ++RefreshCount; });
	Extractor->bOpenFolderWhenFinished = false;
	TestEqual(TEXT("All reference extraction groups are offered"), Extractor->CategoryChoices.Num(), 12);
	TestEqual(TEXT("Unknown suffixes remain selectable in Other"), RE2UE::PakCategory(TEXT("unknown_new_format")), FString(TEXT("Other Files")));
	TestEqual(TEXT("Animation group"), RE2UE::PakCategory(TEXT("motlist")), FString(TEXT("Animation Files")));
	TestEqual(TEXT("Audio group"), RE2UE::PakCategory(TEXT("sbnk")), FString(TEXT("Audio Files")));
	TestEqual(TEXT("Effect group"), RE2UE::PakCategory(TEXT("efx")), FString(TEXT("Effect Files")));
	auto MeshToggle = StaticCastSharedPtr<SCheckBox>(FindControl(Extractor, TEXT("SCheckBox"), FText::FromString(TEXT("Model Files"))));
	auto SelectedToggle = StaticCastSharedPtr<SCheckBox>(FindControl(Extractor, TEXT("SCheckBox"), NSLOCTEXT("RE2UE", "ExtractSelectedOnly", "Only assets selected in the browser")));
	auto ReplaceToggle = StaticCastSharedPtr<SCheckBox>(FindControl(Extractor, TEXT("SCheckBox"), NSLOCTEXT("RE2UE", "ExtractReplaceExisting", "Replace existing files")));
	auto PakToggle = StaticCastSharedPtr<SCheckBox>(FindControl(Extractor, TEXT("SCheckBox"), FText::FromString(FPaths::GetCleanFilename(PakPath))));
	auto Filter = StaticCastSharedPtr<SEditableTextBox>(FindControl(Extractor, TEXT("SEditableTextBox"), FText::GetEmpty(), TEXT("RE2UE.ExtractPathFilter")));
	if (!TestTrue(TEXT("Find user-facing extraction controls"), MeshToggle && SelectedToggle && ReplaceToggle && PakToggle && Filter))
	{
		return false;
	}
	auto Preview = [&]()
	{
		Extractor->Preview();
		if (Extractor->Future.IsValid())
		{
			Extractor->Future.Wait();
			Extractor->Tick(FGeometry(), 0, 0);
		}
		if (!TestTrue(TEXT("Preview completes: ") + Extractor->Status.ToString(), Extractor->bPreviewReady))
		{
			return false;
		}
		return true;
	};
	if (!Preview())
	{
		return false;
	}
	TestEqual(TEXT("Default categories include all resources and streaming payload"), Extractor->Plan.Items.Num(), 6);
	TestTrue(TEXT("All selected paths resolve inside fixture archive"), Extractor->Plan.MissingPaths.IsEmpty());
	MeshToggle->ToggleCheckedState();
	TestFalse(TEXT("Changing file types invalidates preview through the checkbox delegate"), Extractor->bPreviewReady);
	TestTrue(TEXT("Old planned files are removed"), Extractor->Plan.Items.IsEmpty());
	if (!Preview())
	{
		return false;
	}
	TestEqual(TEXT("Other selected categories keep model-related and streaming resources"), Extractor->Plan.Items.Num(), 3);
	MeshToggle->ToggleCheckedState();
	if (!Preview())
	{
		return false;
	}
	Filter->SetText(FText::FromString(TEXT("characters/hero")));
	TestFalse(TEXT("Path editing invalidates preview"), Extractor->bPreviewReady);
	if (!Preview())
	{
		return false;
	}
	TestEqual(TEXT("Path filter retains mesh, chain and textures"), Extractor->Plan.Items.Num(), 4);
	SelectedToggle->ToggleCheckedState();
	TestFalse(TEXT("Browser selection toggle invalidates preview"), Extractor->bPreviewReady);
	if (!Preview())
	{
		return false;
	}
	TestEqual(TEXT("Selected browser key restricts output to texture and its streaming companion"), Extractor->Plan.Items.Num(), 2);
	TestTrue(TEXT("Selected regular texture is planned"), Extractor->Plan.Items.ContainsByPredicate([&](const FREPakExtractItem& Item) { return Item.ResourcePath == Resources[2]; }));
	TestTrue(TEXT("Selected streaming texture is planned"), Extractor->Plan.Items.ContainsByPredicate([&](const FREPakExtractItem& Item) { return Item.ResourcePath == Resources[3]; }));
	PakToggle->ToggleCheckedState();
	TestFalse(TEXT("Changing archives invalidates preview"), Extractor->bPreviewReady);
	Extractor->Preview();
	TestFalse(TEXT("No archives cannot start extraction preview"), Extractor->IsBusy());
	PakToggle->ToggleCheckedState();
	if (!Preview())
	{
		return false;
	}
	Extractor->Extract();
	Extractor->Future.Wait();
	Extractor->Tick(FGeometry(), 0, 0);
	TestFalse(TEXT("Extraction returns to idle"), Extractor->IsBusy());
	TestEqual(TEXT("Successful extraction refreshes browser"), RefreshCount, 1);
	TestEqual(TEXT("Both selected resources written"), Extractor->Work->CompletedFiles.load(), 2);
	for (int32 Index = 0; Index < Resources.Num(); ++Index)
	{
		const FString Output = Binding.Root / Resources[Index];
		if (Index == 2 || Index == 3)
		{
			TArray<uint8> Actual;
			TestTrue(TEXT("Read selected output: ") + Resources[Index], FFileHelper::LoadFileToArray(Actual, *Output));
			TestTrue(TEXT("Output matches selected PAK bytes"), Actual == TArray<uint8>{uint8(Index + 0x10)});
		}
		else
		{
			TestFalse(TEXT("Unselected resource not written: ") + Resources[Index], IFileManager::Get().FileExists(*Output));
		}
	}
	const FString TextureOutput = Binding.Root / Resources[2];
	const TArray<uint8> Sentinel{0xaa, 0xbb};
	TestTrue(TEXT("Set existing user content"), FFileHelper::SaveArrayToFile(Sentinel, *TextureOutput));
	Extractor->Extract();
	Extractor->Future.Wait();
	Extractor->Tick(FGeometry(), 0, 0);
	TestEqual(TEXT("Default mode skips both existing files"), Extractor->Work->SkippedFiles.load(), 2);
	TestEqual(TEXT("Skipped files are not counted as writes"), Extractor->Work->CompletedFiles.load(), 0);
	TArray<uint8> Actual;
	FFileHelper::LoadFileToArray(Actual, *TextureOutput);
	TestTrue(TEXT("Default mode preserves existing user content"), Actual == Sentinel);
	ReplaceToggle->ToggleCheckedState();
	Extractor->Extract();
	Extractor->Future.Wait();
	Extractor->Tick(FGeometry(), 0, 0);
	FFileHelper::LoadFileToArray(Actual, *TextureOutput);
	TestTrue(TEXT("Explicit replace checkbox restores archive content"), Actual == TArray<uint8>{0x12});

	Extractor->Preview();
	Extractor->Future.Wait();
	// A completed worker can still be awaiting the next UI tick when the user presses Cancel.
	Extractor->Work->bCancel = true;
	Extractor->Tick(FGeometry(), 0, 0);
	TestFalse(TEXT("Cancellation before UI consumption does not publish a stale preview"), Extractor->bPreviewReady);
	TestFalse(TEXT("Cancelled preview returns to idle"), Extractor->IsBusy());
	TestTrue(TEXT("Cancelled preview has no extractable plan"), Extractor->Plan.Items.IsEmpty());
	TArray<FString> Pending;
	IFileManager::Get().FindFilesRecursive(Pending, *Binding.Root, TEXT("*.pending"), true, false);
	TestTrue(TEXT("Workflow leaves no partial output files"), Pending.IsEmpty());
	// A failed middle file must not block later good files, and the UI must expose the report.
	FREPakSet Archives;
	TestTrue(TEXT("Reopen UI fixture"), Archives.Open({PakPath}, Error));
	TestTrue(TEXT("Plan mixed extraction"), Archives.MakePlan({Resources[0], Resources[1], Resources[4], TEXT("natives/stm/missing.mesh.1")}, Extractor->Plan, Error));
	Extractor->Plan.Items[1].Entry.Compression = 99;
	Extractor->Extract();
	Extractor->Future.Wait();
	Extractor->Tick(FGeometry(), 0, 0);
	TestEqual(TEXT("Good files on both sides of failure are extracted"), Extractor->Work->CompletedFiles.load(), 2);
	TestEqual(TEXT("Failed resource counted separately"), Extractor->Work->FailedFiles.load(), 1);
	TestTrue(TEXT("UI says partial results explicitly"), Extractor->Status.ToString().Contains(TEXT("1 failed, 1 missing")));
	FString Report;
	TestTrue(TEXT("Detailed report exists"), FFileHelper::LoadFileToString(Report, *Extractor->ReportPath));
	TestTrue(TEXT("Report identifies failed file and reason"), Report.Contains(Resources[1]) && Report.Contains(TEXT("compression 99")));
	IFileManager::Get().Delete(*Extractor->ReportPath);
	// A readable but malformed supplement must not be replaced by a successful preview.
	Library->Id = TEXT("UnreadableCatalogTest-") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Library->Game = TEXT("DD2");
	Binding.Game = TEXT("DD2");
	const FString CatalogPath = RE2UE::ExtractionCatalogPath(*Library, Binding);
	const FString BrokenCatalog = TEXT("{ malformed catalog: retain this content }");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(CatalogPath), true);
	TestTrue(TEXT("Write malformed supplemental catalog"), FFileHelper::SaveStringToFile(BrokenCatalog, *CatalogPath));
	auto InvalidCatalogExtractor = SNew(SREGameExtractor).Library(Library).Binding(Binding).SelectedKeys(TArray<FString>{(*Selected)->Key});
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*CatalogPath);
		IFileManager::Get().Delete(*InvalidCatalogExtractor->ReportPath);
	};
	InvalidCatalogExtractor->bOnlySelected = true;
	InvalidCatalogExtractor->Preview();
	InvalidCatalogExtractor->Future.Wait();
	InvalidCatalogExtractor->Tick(FGeometry(), 0, 0);
	TestTrue(TEXT("Catalog load failure does not block usable files"), InvalidCatalogExtractor->bPreviewReady && InvalidCatalogExtractor->Plan.Items.Num() == 2);
	FString PreservedCatalog;
	TestTrue(TEXT("Original malformed supplement still exists"), FFileHelper::LoadFileToString(PreservedCatalog, *CatalogPath));
	TestEqual(TEXT("Catalog load failure never overwrites original contents"), PreservedCatalog, BrokenCatalog);
	TestTrue(TEXT("Ignored supplemental catalog is reported"), InvalidCatalogExtractor->Plan.Issues.ContainsByPredicate([&](const FREPakIssue& Issue) { return Issue.ResourcePath == CatalogPath; }));

	// Verify browser-selected default and direct one-click Extract (auto-preview then extract).
	FRESourceBinding DirectBinding = Binding;
	DirectBinding.Game = TEXT("TEST");
	DirectBinding.Root = Root / TEXT("DirectExtract");
	auto DirectExtractor = SNew(SREGameExtractor).Library(Library).Binding(DirectBinding).SelectedKeys(TArray<FString>{(*Selected)->Key}).DefaultToSelected(true);
	DirectExtractor->bOpenFolderWhenFinished = false;
	TestTrue(TEXT("Browser selection defaults to Only Selected when requested"), DirectExtractor->bOnlySelected);
	TestFalse(TEXT("Preview is not ready initially"), DirectExtractor->bPreviewReady);
	TestTrue(TEXT("Direct Extract is enabled before manual Preview"), DirectExtractor->CanRunExtract());
	DirectExtractor->StartExtractAction();
	TestTrue(TEXT("Direct Extract starts preview phase"), DirectExtractor->Future.IsValid() && DirectExtractor->bAutoExtractAfterPreview);
	DirectExtractor->Future.Wait();
	DirectExtractor->Tick(FGeometry(), 0, 0);
	TestTrue(TEXT("Preview phase transitions automatically into Extract"), DirectExtractor->Future.IsValid() && DirectExtractor->bExtracting);
	DirectExtractor->Future.Wait();
	DirectExtractor->Tick(FGeometry(), 0, 0);
	TestFalse(TEXT("Direct Extract finishes cleanly"), DirectExtractor->IsBusy());
	TestEqual(TEXT("Direct Extract writes selected texture and streaming companion"), DirectExtractor->Work->CompletedFiles.load(), 2);
	if (!DirectExtractor->ReportPath.IsEmpty())
	{
		IFileManager::Get().Delete(*DirectExtractor->ReportPath);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGameExtractorDD2Test, "RE2UE.UI.GameExtractorDD2", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGameExtractorDD2Test::RunTest(const FString&)
{
	const FString ListPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DD2_LIST"));
	if (ListPath.IsEmpty())
	{
		AddInfo(TEXT("Set RE2UE_TEST_DD2_LIST and RE2UE_TEST_PAK_REFERENCE_DIR to verify the current DD2 library and extraction workflow."));
		return true;
	}
	const FString References = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PAK_REFERENCE_DIR"));
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/DD2Workflow") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FRELibraryCreationRequest Request;
	Request.Name = TEXT("DD2 Current");
	Request.Game = TEXT("DD2");
	Request.Source = ERELibraryCreationSource::ListFile;
	Request.SourcePath = ListPath;
	FRELibraryCreationPreview LibraryPreview;
	FString Error;
	if (!TestTrue(TEXT("Build current DD2 index: ") + Error, RE2UE::PreviewLibraryCreation(Request, LibraryPreview, Error)))
	{
		AddError(Error);
		return false;
	}
	const FString Package = Root / TEXT("DD2_Current.reassetlib");
	if (!TestTrue(TEXT("Package current DD2 library"), RE2UE::CreateLibraryPackage(Request, LibraryPreview, Package, Error)))
	{
		AddError(Error);
		return false;
	}
	auto Library = MakeShared<FREAssetLibrary>();
	if (!TestTrue(TEXT("Reload current DD2 package"), Library->Load(Package, TEXT("DD2_Current"), Error)))
	{
		AddError(Error);
		return false;
	}
	TMap<FString, FString> ExpectedPaths;
	FString GameDirectory;
	for (const TCHAR* Name : {TEXT("DD2_Mesh"), TEXT("DD2_Mdf"), TEXT("DD2_Tex"), TEXT("DD2_StreamingTex"), TEXT("dd2-resource-cipher")})
	{
		FString Json;
		TSharedPtr<FJsonObject> Reference;
		if (!TestTrue(TEXT("Read DD2 reference"), FFileHelper::LoadFileToString(Json, *(References / FString(Name) + TEXT(".json")))) ||
		    !TestTrue(TEXT("Parse DD2 reference"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Reference)))
		{
			return false;
		}
		ExpectedPaths.Add(Reference->GetStringField(TEXT("resource")), References / FString(Name) + TEXT(".bin"));
		GameDirectory = FPaths::GetPath(Reference->GetStringField(TEXT("pak")));
		FPaths::NormalizeDirectoryName(GameDirectory);
	}
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.GameExecutable = GameDirectory / TEXT("DD2.exe");
	Binding.Root = Root / TEXT("Extracted");
	TArray<FString> SelectedKeys;
	for (const auto& Entry : Library->Entries)
	{
		FString Path;
		if (!Library->SourcePath(*Entry, Binding.Root, Binding.Platform, Path, Error))
		{
			AddError(Error);
			return false;
		}
		FPaths::MakePathRelativeTo(Path, *(Binding.Root / TEXT("")));
		if (ExpectedPaths.Contains(Path))
		{
			SelectedKeys.Add(Entry->Key);
		}
	}
	TestEqual(TEXT("Current catalog resolves model, material, texture and encrypted user data"), SelectedKeys.Num(), 4);
	auto Extractor = SNew(SREGameExtractor).Library(Library).Binding(Binding).SelectedKeys(SelectedKeys);
	Extractor->bOpenFolderWhenFinished = false;
	Extractor->PathFilter = TEXT("wp20_000_02");
	Extractor->Preview();
	Extractor->Future.Wait();
	Extractor->Tick(FGeometry(), 0, 0);
	for (const FString& Missing : Extractor->Plan.MissingPaths)
	{
		AddInfo(TEXT("DD2 path preview missing: ") + Missing);
	}
	TestTrue(TEXT("DD2 path preview contains the reference mesh"),
	    Extractor->Plan.Items.ContainsByPredicate([](const FREPakExtractItem& Item) { return Item.ResourcePath.EndsWith(TEXT("wp20_000_02.mesh.260421070")); }));
	Extractor->PathFilter.Reset();
	Extractor->bOnlySelected = true;
	TestTrue(TEXT("Discover the DD2 base archive"), Extractor->PakChoices.ContainsByPredicate([](const auto& Choice) { return FPaths::GetCleanFilename(Choice->Value) == TEXT("re_chunk_000.pak"); }));
	AddInfo(FString::Printf(TEXT("DD2 archives discovered (including DLC): %d"), Extractor->PakChoices.Num()));
	Extractor->Preview();
	Extractor->Future.Wait();
	Extractor->Tick(FGeometry(), 0, 0);
	if (!TestTrue(TEXT("Preview current DD2: ") + Extractor->Status.ToString(), Extractor->bPreviewReady))
	{
		return false;
	}
	TestTrue(TEXT("Selected assets, streaming companion and material texture dependencies are planned"), Extractor->Plan.Items.Num() >= 5);
	TestTrue(TEXT("All selected assets found"), Extractor->Plan.MissingPaths.IsEmpty());
	Extractor->Extract();
	Extractor->Future.Wait();
	Extractor->Tick(FGeometry(), 0, 0);
	TestEqual(TEXT("All DD2 files including material dependencies and encrypted user data written"), Extractor->Work->CompletedFiles.load(), Extractor->Plan.Items.Num());
	for (const auto& Pair : ExpectedPaths)
	{
		TArray<uint8> Actual, Expected;
		TestTrue(TEXT("Read extracted DD2 asset: ") + Pair.Key, FFileHelper::LoadFileToArray(Actual, *(Binding.Root / Pair.Key)));
		TestTrue(TEXT("Read independent DD2 reference"), FFileHelper::LoadFileToArray(Expected, *Pair.Value));
		TestTrue(TEXT("UI extraction matches independent bytes: ") + Pair.Key, Actual == Expected);
	}
	// Keep real-game evidence outside the plugin source tree for inspection and library installation.
	AddInfo(TEXT("DD2 current library and extracted evidence: ") + FPaths::ConvertRelativePathToFull(Root));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGameExtractorDependencyReportTest, "RE2UE.UI.GameExtractorDependencyReport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGameExtractorDependencyReportTest::RunTest(const FString&)
{
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("DependencyReportTest-") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Library->Game = TEXT("DD2");
	Library->Versions.Add(TEXT("MDF_VERSION"), TEXT("40"));
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.GameExecutable = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/no-game/fixture.exe");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/DependencyReport");
	const FString CatalogPath = RE2UE::ExtractionCatalogPath(*Library, Binding);
	auto Extractor = SNew(SREGameExtractor).Library(Library).Binding(Binding);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().Delete(*CatalogPath);
		if (!Extractor->ReportPath.IsEmpty())
		{
			IFileManager::Get().Delete(*Extractor->ReportPath);
		}
	};
	// Slate visibility attributes are evaluated during the layout pass, not by GetVisibility or Tick.
	Extractor->SlatePrepass(1.f);
	auto Details = StaticCastSharedPtr<SExpandableArea>(FindControl(Extractor, TEXT("SExpandableArea")));
	TestTrue(TEXT("Dependency details are initially collapsed"), Details && !Details->IsExpanded());
	TestTrue(TEXT("Dependency counts stay hidden until a successful DD2 preview"), Details && Details->GetVisibility() == EVisibility::Collapsed);
	const FString Material = TEXT("natives/stm/test/hero.mdf2.40");
	const FString OldMaterial = TEXT("natives/stm/test/old.mdf2.40");
	auto Publish = [&](bool bCancel)
	{
		Extractor->InvalidatePreview();
		Extractor->Work = MakeShared<FREPakWorkState>();
		Extractor->Work->bCancel = bCancel;
		SREGameExtractor::FResult Result;
		Result.bSuccess = true;
		Result.bCatalogLoaded = true;
		Result.CatalogPaths = {OldMaterial, Material, Material};
		Result.DependencyReport.Records.Add({Material, TEXT("natives/stm/test/hero.mesh.230517984"), TEXT("Material"), TEXT("Added"), false});
		Result.DependencyReport.DiscoveredPaths = {Material};
		Result.DependencyReport.AddedFiles = 1;
		TPromise<SREGameExtractor::FResult> Promise;
		Extractor->Future = Promise.GetFuture();
		Promise.SetValue(MoveTemp(Result));
		Extractor->Tick(FGeometry(), 0, 0);
		Extractor->SlatePrepass(1.f);
	};
	Publish(true);
	TestFalse(TEXT("Cancelled preview never writes a catalog"), IFileManager::Get().FileExists(*CatalogPath));
	TestTrue(TEXT("Cancelled preview never publishes dependency records"), Extractor->DependencyReport.Records.IsEmpty());
	Publish(false);
	TestTrue(TEXT("Successful preview remains available"), Extractor->bPreviewReady);
	TestTrue(TEXT("Successful DD2 preview exposes dependency counts"), Details && Details->GetVisibility() == EVisibility::Visible);
	TArray<FString> Saved;
	FString Error, Report;
	TestTrue(TEXT("Successful preview saves the supplement"), RE2UE::LoadExtractionCatalog(CatalogPath, *Library, Binding, Saved, Error));
	TestTrue(TEXT("Old and newly discovered paths survive together without duplicates"), Saved == TArray<FString>({Material, OldMaterial}));
	TestTrue(TEXT("Preview report is available before Extract"), FFileHelper::LoadFileToString(Report, *Extractor->ReportPath));
	TestTrue(TEXT("Report identifies dependency and its referring mesh"), Report.Contains(Material) && Report.Contains(TEXT("natives/stm/test/hero.mesh.230517984")));
	TestTrue(TEXT("Report distinguishes omitted catalog entries"), Report.Contains(TEXT("Not in catalog")));
	TestEqual(TEXT("Dependency statistics are published"), Extractor->DependencyReport.AddedFiles, 1);
	const FString FirstReport = Extractor->ReportPath;
	Publish(true);
	TestFalse(TEXT("Cancel after a previous success clears preview availability"), Extractor->bPreviewReady);
	TestTrue(TEXT("Invalidation removes old dependency details"), Extractor->DependencyReport.Records.IsEmpty());
	TestTrue(TEXT("Cancelled preview hides dependency counts"), Details && Details->GetVisibility() == EVisibility::Collapsed);
	IFileManager::Get().Delete(*FirstReport);
	// A file at the parent path makes persistence fail without relying on platform-specific permissions.
	Extractor->CatalogPath = CatalogPath / TEXT("cannot-write.json");
	Publish(false);
	TestTrue(TEXT("A catalog save failure preserves the available extraction preview"), Extractor->bPreviewReady);
	TestTrue(TEXT("A catalog save failure is reported in the UI"), Extractor->Status.ToString().Contains(TEXT("Cannot save supplemental extraction catalog")));
	TestTrue(TEXT("A catalog save failure appears in the detailed report"),
	    Extractor->Plan.Issues.ContainsByPredicate([&](const FREPakIssue& Issue) { return Issue.ResourcePath == Extractor->CatalogPath; }));
	return true;
}
