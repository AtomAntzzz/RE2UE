#include "UI/SREGameExtractor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGameExtractorActualTest, "RE2UE.UI.GameExtractorActualGames", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGameExtractorActualTest::RunTest(const FString&)
{
	const FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_GAME_EXTRACTOR_MANIFEST"));
	if (ManifestPath.IsEmpty())
	{
		AddInfo(TEXT("Actual-game extractor checks not configured; set RE2UE_TEST_GAME_EXTRACTOR_MANIFEST. This is not actual-game acceptance."));
		return true;
	}
	FString Text;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read actual extractor manifest"), FFileHelper::LoadFileToString(Text, *ManifestPath)) ||
	    !TestTrue(TEXT("Parse actual extractor manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest)))
	{
		return false;
	}
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/ActualExtractor") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	for (const TSharedPtr<FJsonValue>& Value : Manifest->GetArrayField(TEXT("games")))
	{
		const TSharedPtr<FJsonObject> Game = Value->AsObject();
		const FString Name = Game->GetStringField(TEXT("game"));
		const FString Directory = Root / Name;
		IFileManager::Get().MakeDirectory(*Directory, true);
		// Loading a package may create its workspace/index. Copy into Saved first.
		const FString Package = Directory / TEXT("Acceptance.reassetlib");
		if (!TestEqual(Name + TEXT(" copy library into isolated Saved directory"), IFileManager::Get().Copy(*Package, *Game->GetStringField(TEXT("library"))), uint32(0)))
		{
			return false;
		}
		auto Library = MakeShared<FREAssetLibrary>();
		FString Error;
		if (!TestTrue(Name + TEXT(" load actual source library"), Library->Load(Package, Name + TEXT("-ExtractorAcceptance"), Error)))
		{
			AddError(Error);
			return false;
		}
		FRESourceBinding Binding;
		Binding.Game = Game->GetStringField(TEXT("game_id"));
		Binding.Platform = TEXT("stm");
		Game->TryGetStringField(TEXT("platform"), Binding.Platform);
		Binding.GameExecutable = Game->GetStringField(TEXT("directory")) / Game->GetStringField(TEXT("executable"));
		Binding.Root = Directory / TEXT("Extracted");
		TMap<FString, FString> Expected;
		TArray<FString> SelectedKeys;
		for (const TSharedPtr<FJsonValue>& ItemValue : Game->GetArrayField(TEXT("selected")))
		{
			const TSharedPtr<FJsonObject> Item = ItemValue->AsObject();
			const FString Resource = Item->GetStringField(TEXT("resource"));
			Expected.Add(Resource, Item->GetStringField(TEXT("reference")));
			FString Logical = Resource;
			if (!TestTrue(TEXT("Source is on the bound platform"), Logical.RemoveFromStart(TEXT("natives/") + Binding.Platform + TEXT("/")))) return false;
			int32 VersionDot;
			if (!Logical.FindLastChar(TEXT('.'), VersionDot))
			{
				AddError(Name + TEXT(" selected path has no version: ") + Resource);
				return false;
			}
			Logical.LeftInline(VersionDot);
			for (const auto& Entry : Library->Entries)
			{
				if (Entry->Path != Logical)
				{
					continue;
				}
				FString Source;
				if (!Library->SourcePath(*Entry, Binding.Root, Binding.Platform, Source, Error))
				{
					AddError(Error);
					return false;
				}
				FPaths::MakePathRelativeTo(Source, *(Binding.Root / TEXT("")));
				if (Source == Resource)
				{
					SelectedKeys.Add(Entry->Key);
				}
			}
		}
		if (!TestEqual(Name + TEXT(" actual SCN, chain and mesh selected in library"), SelectedKeys.Num(), Expected.Num()))
		{
			return false;
		}
		auto Extractor = SNew(SREGameExtractor).Library(Library).Binding(Binding).SelectedKeys(SelectedKeys);
		Extractor->bOpenFolderWhenFinished = false;
		Extractor->bOnlySelected = true;
		Extractor->CatalogPath = Directory / TEXT("extraction-catalog.json");
		TestEqual(Name + TEXT(" actual installed PAKs shown"), Extractor->PakChoices.Num(), Game->GetArrayField(TEXT("ordered_paks")).Num());
		auto Finish = [&]()
		{
			Extractor->Future.Wait();
			Extractor->Tick(FGeometry(), 0, 0);
		};
		Extractor->Preview();
		if (!TestTrue(Name + TEXT(" preview worker starts"), Extractor->Future.IsValid()))
		{
			return false;
		}
		Finish();
		if (!TestTrue(Name + TEXT(" actual selected preview ready: ") + Extractor->Status.ToString(), Extractor->bPreviewReady))
		{
			return false;
		}
		for (const auto& Pair : Expected)
		{
			TestTrue(Name + TEXT(" selected source appears in preview: ") + Pair.Key,
			    Extractor->Plan.Items.ContainsByPredicate([&](const FREPakExtractItem& Item) { return Item.ResourcePath == Pair.Key; }));
		}
		TestEqual(Name + TEXT(" no unresolved selected/dependent paths"), Extractor->Plan.MissingPaths.Num(), 0);
		const int32 PlannedFiles = Extractor->Plan.Items.Num();
		const uint64 PlannedBytes = Extractor->Plan.TotalBytes;
		Extractor->Extract();
		Finish();
		TestEqual(Name + TEXT(" all selected files and dependencies extracted"), Extractor->Work->CompletedFiles.load(), PlannedFiles);
		TestEqual(Name + TEXT(" actual extraction has no failed files"), Extractor->Work->FailedFiles.load(), 0);
		TestEqual(Name + TEXT(" actual UI preview agrees with output byte progress"), Extractor->Work->CompletedBytes.load(), PlannedBytes);
		for (const auto& Pair : Expected)
		{
			TArray<uint8> Actual, Reference;
			TestTrue(Name + TEXT(" read selected UI output"), FFileHelper::LoadFileToArray(Actual, *(Binding.Root / Pair.Key)));
			TestTrue(Name + TEXT(" read independent PAK reference"), FFileHelper::LoadFileToArray(Reference, *Pair.Value));
			TestTrue(Name + TEXT(" actual UI extraction bytes match: ") + Pair.Key, Actual == Reference);
		}
		AddInfo(Name + TEXT(" successful extraction report: ") + Extractor->ReportPath);
		Extractor->Extract();
		Finish();
		TestEqual(Name + TEXT(" actual UI rerun skips every existing file"), Extractor->Work->SkippedFiles.load(), PlannedFiles);
		TestEqual(Name + TEXT(" actual UI rerun writes no files"), Extractor->Work->CompletedFiles.load(), 0);
		// Request cancellation after the actual async task has been launched. This
		// tests the task/UI path, but does not claim cancellation inside a data block.
		Extractor->Binding.Root = Directory / TEXT("Cancelled");
		Extractor->Extract();
		TestTrue(Name + TEXT(" extraction task is active when cancellation is requested"), Extractor->IsBusy());
		Extractor->Work->bCancel = true;
		Finish();
		TestFalse(Name + TEXT(" cancelled extraction task returns to idle"), Extractor->IsBusy());
		TestTrue(Name + TEXT(" cancellation stops before publishing the complete selection"), Extractor->Work->CompletedFiles.load() < PlannedFiles);
		TArray<FString> TemporaryFiles;
		IFileManager::Get().FindFilesRecursive(TemporaryFiles, *Extractor->Binding.Root, TEXT("*.tmp"), true, false);
		TestTrue(Name + TEXT(" cancellation leaves no extraction temporary file"), TemporaryFiles.IsEmpty());
		AddInfo(Name + TEXT(" cancellation report: ") + Extractor->ReportPath);
		Extractor->Preview();
		Extractor->Future.Wait();
		Extractor->Work->bCancel = true;
		Extractor->Tick(FGeometry(), 0, 0);
		TestFalse(Name + TEXT(" cancelled completed preview is not published"), Extractor->bPreviewReady);
		TestTrue(Name + TEXT(" cancelled preview clears extractable plan"), Extractor->Plan.Items.IsEmpty());
		AddInfo(Name + TEXT(" actual extractor evidence: ") + Directory);
	}
	return true;
}

class FRE4ExtractorPurposesTest : public FAutomationTestBase
{
public:
	using FAutomationTestBase::FAutomationTestBase;
protected:
	bool CheckPurposes(const FString& Game);
};

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRE4InstalledPak, FRE4ExtractorPurposesTest, "RE2UE.RE4.Pak.ExtractorPurposesAndIsolation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE4InstalledPak::RunTest(const FString&)
{
	return CheckPurposes(TEXT("RE4"));
}

IMPLEMENT_CUSTOM_SIMPLE_AUTOMATION_TEST(FRE9InstalledPak, FRE4ExtractorPurposesTest, "RE2UE.RE9.Pak.ExtractorPurposesAndIsolation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9InstalledPak::RunTest(const FString&)
{
	return CheckPurposes(TEXT("RE9"));
}

bool FRE4ExtractorPurposesTest::CheckPurposes(const FString& Game)
{
	const FString Input = FPlatformMisc::GetEnvironmentVariable(*(TEXT("RE2UE_") + Game + TEXT("_PAK_PURPOSES")));
	if (Input.IsEmpty()) { AddInfo(TEXT("Installed PAK fixtures not configured.")); return true; }
	FString Text, Error;
	TSharedPtr<FJsonObject> Data;
	if (!TestTrue(TEXT("Read real PAK samples"), FFileHelper::LoadFileToString(Text, *Input) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Data))) return false;
	auto Library = MakeShared<FREAssetLibrary>();
	if (!Library->Load(Data->GetStringField(TEXT("library")), Game, Error)) { AddError(Error); return false; }
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Game;
	Binding.Platform = TEXT("stm");
	Binding.GameExecutable = Data->GetStringField(TEXT("executable"));
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests") / (Game + TEXT("Pak")) / FGuid::NewGuid().ToString());
	TArray<FString> Keys;
	const auto& Samples = Data->GetArrayField(TEXT("samples"));
	for (const auto& Value : Samples) Keys.Add(Value->AsObject()->GetStringField(TEXT("key")));
	auto Widget = SNew(SREGameExtractor).Library(Library).Binding(Binding).SelectedKeys(Keys);
	Widget->bOnlySelected = true;
	Widget->bOpenFolderWhenFinished = false;
	Widget->CatalogPath = Binding.Root / TEXT("catalog.json");
	if (!TestEqual(TEXT("Every extractor purpose has a real sample"), Widget->CategoryChoices.Num(), Samples.Num())) return false;
	auto Finish = [&]() { Widget->Future.Wait(); Widget->Tick(FGeometry(), 0, 0); };
	for (const auto& Sample : Samples)
	{
		const FString Category = Sample->AsObject()->GetStringField(TEXT("category"));
		for (auto& Choice : Widget->CategoryChoices) Choice->bSelected = Choice->Value == Category;
		Widget->Preview();
		if (!TestTrue(Category, Widget->Future.IsValid())) return false;
		Finish();
		if (!TestTrue(Category + TEXT(" preview"), Widget->bPreviewReady)) return false;
		for (const auto& Value : Samples)
		{
			const FString Path = Value->AsObject()->GetStringField(TEXT("path"));
			const bool bFound = Widget->Plan.Items.ContainsByPredicate([&](const auto& Item) { return Item.ResourcePath == Path; });
			TestEqual(Category + TEXT(" filters ") + Path, bFound, Value == Sample);
		}
	}
	// A directory with the same name as a destination file cannot be replaced by MoveFileExW.
	// All originals stay read-only. Other actual resources still have writable destinations.
	for (auto& Choice : Widget->CategoryChoices) Choice->bSelected = true;
	Widget->Preview();
	Finish();
	if (!TestTrue(TEXT("Combined selection ready"), Widget->bPreviewReady)) return false;
	const FString Blocked = Samples[0]->AsObject()->GetStringField(TEXT("path"));
	if (!TestTrue(TEXT("Create single blocked output"), IFileManager::Get().MakeDirectory(*(Binding.Root / Blocked), true))) return false;
	Widget->Extract();
	Finish();
	TestEqual(TEXT("One individually failed output"), Widget->Work->FailedFiles.load(), 1);
	TestEqual(TEXT("Other planned files complete"), Widget->Work->CompletedFiles.load(), Widget->Plan.Items.Num()-1);
	TestTrue(TEXT("Report identifies blocked output"), Widget->Work->Issues.ContainsByPredicate([&](const auto& Issue) { return Issue.ResourcePath == Blocked && Issue.Message.Contains(TEXT("Cannot install")); }));
	for (int32 I=1; I<Samples.Num(); ++I)
	{
		const auto& Sample = Samples[I]->AsObject();
		const FString Path = Sample->GetStringField(TEXT("path"));
		TArray<uint8> Actual, Expected;
		TestTrue(Path, FFileHelper::LoadFileToArray(Actual, *(Binding.Root / Path)) && FFileHelper::LoadFileToArray(Expected, *Sample->GetStringField(TEXT("reference"))) && Actual == Expected);
	}
	AddInfo(FString::Printf(TEXT("Real-purpose report: %s (planned %d, extracted %d, failed %d)"), *Widget->ReportPath, Widget->Plan.Items.Num(), int32(Widget->Work->CompletedFiles.load()), int32(Widget->Work->FailedFiles.load())));
	if (Game == TEXT("RE9"))
	{
		TestEqual(TEXT("Build 23634047 archives"), Widget->PakChoices.Num(), 12);
		const int32 Planned = Widget->Plan.Items.Num();
		if (!TestTrue(TEXT("Release blocked fixture destination"), IFileManager::Get().DeleteDirectory(*(Binding.Root / Blocked), false, false))) return false;
		Widget->Extract();
		Finish();
		TestEqual(TEXT("Retry completes previously blocked file"), Widget->Work->CompletedFiles.load(), 1);
		TestEqual(TEXT("Retry keeps successful outputs"), Widget->Work->SkippedFiles.load(), Planned - 1);
		Widget->bReplaceExisting = true;
		Widget->Extract();
		Finish();
		TestEqual(TEXT("Explicit overwrite rewrites all planned files"), Widget->Work->CompletedFiles.load(), Planned);
		Widget->Binding.Root = Binding.Root / TEXT("Cancel");
		Widget->Extract();
		TestTrue(TEXT("Extraction worker active"), Widget->IsBusy());
		Widget->Work->bCancel = true;
		Finish();
		TestTrue(TEXT("Cancellation stops remaining files"), Widget->Work->CompletedFiles.load() < Planned);
		Widget->Binding.Root = Binding.Root;
		Widget->PathFilter = Library->ByKey[Keys[0]]->Path;
		Widget->Preview();
		Finish();
		TestTrue(TEXT("Path and selection filter retain requested model"), Widget->Plan.Items.ContainsByPredicate([&](const auto& Item) { return Item.ResourcePath == Blocked; }));
		TestFalse(TEXT("Path filter excludes independent movie"), Widget->Plan.Items.ContainsByPredicate([&](const auto& Item) { return Item.ResourcePath.Contains(TEXT(".mov.")); }));
	}
	return true;
}
