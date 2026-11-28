#include "Formats/REMotfsmReader.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5FsmCorpus, "RE2UE.DMC5.Fsm.Corpus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5FsmCorpus::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_ROOT"));
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Root, TEXT("*.motfsm2.31"), true, false);
	TArray<FString> Behaviors;
	IFileManager::Get().FindFilesRecursive(Behaviors, *Root, TEXT("*.fsmv2.30"), true, false);
	Files.Sort();
	if (!TestEqual(TEXT("Build 24901913 source count"), Files.Num(), 181)) return false;
	if (!TestEqual(TEXT("Build 24901913 behavior graph count"), Behaviors.Num(), 1982)) return false;
	Files.Append(Behaviors);
	const FString Report = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DMC5_FSM_REPORT"));
	TArray<FString> Rows;
	int32 Passed = 0;
	for (const FString& File : Files)
	{
		FString Error;
		TArray<uint8> Bytes;
		FREMotionFsm Fsm;
		const bool bMotion = File.EndsWith(TEXT(".motfsm2.31"));
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !(bMotion ? RE2UE::ReadMotfsm(Bytes, File, Fsm, Error) : RE2UE::ReadFsmv2(Bytes, File, 30, TEXT("DMC5"), Fsm, Error)))
		{
			Rows.Add(File + TEXT("\t") + Error);
			AddError(Rows.Last());
		}
		else
		{
			TestEqual(TEXT("Container version"), Fsm.Version, bMotion ? 31u : 30u);
			TestTrue(TEXT("Node graph decoded"), Fsm.Metadata.IsValid() && Fsm.Metadata->HasField(TEXT("nodes")));
			Rows.Add(FString::Printf(TEXT("%s\tOK\t%d\t%d"), *File, Fsm.Nodes.Num(), Fsm.ResourcePaths.Num()));
			const bool bMissingSourceMaps = File.EndsWith(TEXT("/em6100/em6100.motfsm2.31")) || File.EndsWith(TEXT("/pl0100/motfsm/pl0100.motfsm2.31"));
			TestEqual(TEXT("Source all-state references missing from transition table"), Fsm.UnresolvedTransitionMaps.Num(), bMissingSourceMaps ? 6 : 0);
			++Passed;
		}
	}
	if (!Report.IsEmpty()) TestTrue(TEXT("Write per-file outcomes"), FFileHelper::SaveStringArrayToFile(Rows, *Report, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	return TestEqual(TEXT("Decoded source graphs"), Passed, Files.Num());
}

#include "Library/REAssetLibrary.h"
#include "Operations/REExtractionCatalog.h"
#include "Operations/REExtractionDependencies.h"
#include "RE2UETypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5FsmPakTest, "RE2UE.DMC5.Fsm.ReferencedArchives", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5FsmPakTest::RunTest(const FString&)
{
	const FString LibraryFile = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_BROWSER_PACKAGE"));
	const FString GameDir = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_GAME"));
	FRESourceBinding Binding;
	Binding.Platform = TEXT("x64");
	Binding.Game = Binding.LibraryId = TEXT("DMC5");
	FREAssetLibrary Library;
	FREPakSet Archives;
	FString Error;
	TArray<FString> Paks, Graphs;
	FREPakWorkState State;
	if (!Library.Load(LibraryFile, Binding.LibraryId, Error) || !FREPakSet::ScanDirectory(GameDir, Paks, Error) || !Archives.Open(Paks, Error, &State))
	{
		AddError(Error);
		return false;
	}
	for (const auto& Entry : Library.Entries)
	{
		if (Entry->Type != TEXT("motfsm2") && Entry->Type != TEXT("fsmv2")) continue;
		FString Version;
		if (!Library.ResolveVersion(*Entry, Version, Error))
		{
			AddError(Error);
			return false;
		}
		Graphs.Add(TEXT("natives/x64/") + Entry->Path + TEXT(".") + Version);
	}
	FREPakExtractPlan Plan;
	FREExtractionDependencyReport Report;
	if (!TestEqual(TEXT("Cataloged graph sources"), Graphs.Num(), 2163) || !Archives.MakePlan(Graphs, Plan, Error) ||
	    !RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error))
	{
		AddError(Error);
		return false;
	}
	const FString Sample = TEXT("natives/x64/sound/resource/snd_state/bgm_state/snd_state_m20_sr_vm_playable.wss.2");
	TestTrue(TEXT("Unlisted sound state is found in the archives"), Report.DiscoveredPaths.Contains(Sample));
	const FString OutputDir = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DMC5_FSM_EXTRACT_REPORT"));
	if (!OutputDir.IsEmpty())
	{
		const FString Catalog = OutputDir / FPaths::GetCleanFilename(RE2UE::ExtractionCatalogPath(Library, Binding));
		if (!RE2UE::SaveExtractionCatalog(Catalog, Library, Binding, Report.DiscoveredPaths, Error))
		{
			AddError(Error);
			return false;
		}
		TArray<FString> Reloaded;
		if (!RE2UE::LoadExtractionCatalog(Catalog, Library, Binding, Reloaded, Error) || !TestTrue(TEXT("Discovered PAK state survives catalog reload"), Reloaded.Contains(Sample))) return false;
	}
	for (const FString& Path : Plan.MissingPaths) AddInfo(TEXT("Referenced path absent from the selected archives: ") + Path);
	AddInfo(FString::Printf(TEXT("%d selected graphs, %d total planned, %d discovered, %d missing"), Graphs.Num(), Plan.Items.Num(), Report.DiscoveredPaths.Num(), Plan.MissingPaths.Num()));
	return true;
}
