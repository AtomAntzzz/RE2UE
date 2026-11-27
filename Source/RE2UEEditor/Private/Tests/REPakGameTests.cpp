#include "Misc/AutomationTest.h"
#include "Async/Async.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Formats/REPakReader.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakGameWorkflowTest, "RE2UE.Pak.RealGameWorkflow", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakGameWorkflowTest::RunTest(const FString&)
{
	const FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PAK_WORKFLOW"));
	if (ManifestPath.IsEmpty())
	{
		AddInfo(TEXT("Actual-game PAK workflow not configured; set RE2UE_TEST_PAK_WORKFLOW. This is not actual-game acceptance."));
		return true;
	}
	FString Text;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read actual PAK workflow manifest"), FFileHelper::LoadFileToString(Text, *ManifestPath)) ||
	    !TestTrue(TEXT("Parse actual PAK workflow manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest)))
	{
		return false;
	}
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/RealPakWorkflow") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	for (const TSharedPtr<FJsonValue>& GameValue : Manifest->GetArrayField(TEXT("games")))
	{
		const TSharedPtr<FJsonObject> Game = GameValue->AsObject();
		const FString Name = Game->GetStringField(TEXT("game"));
		FString Error;
		TArray<FString> Paths, ExpectedPaths;
		for (const TSharedPtr<FJsonValue>& Path : Game->GetArrayField(TEXT("ordered_paks")))
		{
			ExpectedPaths.Add(Path->AsString());
		}
		if (!TestTrue(Name + TEXT(" scan installed archives"), FREPakSet::ScanDirectory(Game->GetStringField(TEXT("directory")), Paths, Error)))
		{
			AddError(Error);
			return false;
		}
		TestTrue(Name + TEXT(" base, numeric patch and DLC precedence matches independent manifest"), Paths == ExpectedPaths);
		FREPakSet Set;
		if (!TestTrue(Name + TEXT(" open installed archive set"), Set.Open(Paths, Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(Name + TEXT(" all scanned archives opened"), Set.GetArchiveCount(), Paths.Num());
		TestEqual(Name + TEXT(" no unreadable directory entries"), Set.GetIssues().Num(), 0);
		TArray<FString> Resources;
		uint64 ExpectedBytes = 0;
		const TArray<TSharedPtr<FJsonValue>>& Selected = Game->GetArrayField(TEXT("selected"));
		for (const TSharedPtr<FJsonValue>& Value : Selected)
		{
			const TSharedPtr<FJsonObject> Item = Value->AsObject();
			const FString Resource = Item->GetStringField(TEXT("resource"));
			Resources.Add(Resource);
			ExpectedBytes += uint64(Item->GetNumberField(TEXT("bytes")));
			FString Owner;
			TestNotNull(Name + TEXT(" selected path exists: ") + Resource, Set.Find(Resource, &Owner));
			TestEqual(Name + TEXT(" winning PAK: ") + Resource, Owner, Item->GetStringField(TEXT("pak")));
		}
		if (!TestFalse(Name + TEXT(" actual selection is nonempty"), Resources.IsEmpty()))
		{
			return false;
		}
		Resources.Add(Resources[0].ToUpper());
		Resources.Add(TEXT("natives/stm/re2ue_acceptance_intentionally_missing.bin"));
		FREPakExtractPlan Plan;
		TestTrue(Name + TEXT(" preview selected extraction"), Set.MakePlan(Resources, Plan, Error));
		TestEqual(Name + TEXT(" preview deduplicates selection"), Plan.Items.Num(), Selected.Num());
		TestEqual(Name + TEXT(" preview reports missing selection"), Plan.MissingPaths.Num(), 1);
		TestEqual(Name + TEXT(" preview exact output byte count"), Plan.TotalBytes, ExpectedBytes);
		const FString Output = Root / Name / TEXT("Extracted");
		FREPakWorkState State;
		TestTrue(Name + TEXT(" extract selected actual files"), FREPakSet::Extract(Plan, Output, State, Error));
		TestEqual(Name + TEXT(" completed selected files"), State.CompletedFiles.load(), Selected.Num());
		TestEqual(Name + TEXT(" no selected extraction failures"), State.FailedFiles.load(), 0);
		TestEqual(Name + TEXT(" completed byte count"), State.CompletedBytes.load(), ExpectedBytes);
		for (const TSharedPtr<FJsonValue>& Value : Selected)
		{
			const TSharedPtr<FJsonObject> Item = Value->AsObject();
			TArray<uint8> Actual, Expected;
			TestTrue(Name + TEXT(" load selected output"), FFileHelper::LoadFileToArray(Actual, *(Output / Item->GetStringField(TEXT("resource")))));
			TestTrue(Name + TEXT(" load independent reference"), FFileHelper::LoadFileToArray(Expected, *Item->GetStringField(TEXT("reference"))));
			TestTrue(Name + TEXT(" selected output matches independently decoded current PAK: ") + Item->GetStringField(TEXT("resource")), Actual == Expected);
		}
		TArray<FString> WrittenPaths;
		IFileManager::Get().FindFilesRecursive(WrittenPaths, *Output, TEXT("*"), true, false);
		TestEqual(Name + TEXT(" only selected files published"), WrittenPaths.Num(), Selected.Num());
		TestTrue(Name + TEXT(" rerun skips existing actual output"), FREPakSet::Extract(Plan, Output, State, Error));
		TestEqual(Name + TEXT(" rerun skipped count"), State.SkippedFiles.load(), Selected.Num());
		TestEqual(Name + TEXT(" rerun writes no files"), State.CompletedFiles.load(), 0);
		if (Game->HasField(TEXT("exercise_overwrite_and_cancel")))
		{
			const FString FirstPath = Selected[0]->AsObject()->GetStringField(TEXT("resource"));
			const FString Marker = Output / FirstPath;
			if (!TestTrue(TEXT("Seed modified output"), FFileHelper::SaveStringToFile(TEXT("RE2UE overwrite fixture"), *Marker))) return false;
			TestTrue(TEXT("Explicit overwrite of selected real files"), FREPakSet::Extract(Plan, Output, State, Error, true));
			TestEqual(TEXT("Overwrite complete"), State.CompletedFiles.load(), Selected.Num());
			TArray<uint8> Restored, Reference;
			TestTrue(TEXT("Re-read replaced output"), FFileHelper::LoadFileToArray(Restored, *Marker));
			TestTrue(TEXT("Load independent reference for replaced output"), FFileHelper::LoadFileToArray(Reference, *Selected[0]->AsObject()->GetStringField(TEXT("reference"))));
			TestTrue(TEXT("Overwrite restores independent bytes"), Restored == Reference);
			FREPakWorkState Active;
			const FString PartialRoot = Root / Name / TEXT("Interrupted");
			auto Future = Async(EAsyncExecution::Thread, [&]() { return FREPakSet::Extract(Plan, PartialRoot, Active, Error); });
			while (!Future.IsReady() && Active.CompletedFiles.load() == 0) FPlatformProcess::Sleep(0.001f);
			Active.bCancel = true;
			TestFalse(TEXT("Cancel a running extraction"), Future.Get());
			const int32 Finished = Active.CompletedFiles.load();
			TestTrue(TEXT("Cancellation preserved completed work and stopped remaining files"), Finished > 0 && Finished < Selected.Num());
			TArray<FString> Published;
			IFileManager::Get().FindFilesRecursive(Published, *PartialRoot, TEXT("*"), true, false);
			TestEqual(TEXT("Partial directory contains exactly the committed outputs"), Published.Num(), Finished);
			AddInfo(FString::Printf(TEXT("Cancelled after %d/%d real files; preview %llu bytes"), Finished, Selected.Num(), ExpectedBytes));
		}
		State.bCancel = true;
		const FString CancelledOutput = Root / Name / TEXT("Cancelled");
		TestFalse(Name + TEXT(" cancel actual selected plan before publishing"), FREPakSet::Extract(Plan, CancelledOutput, State, Error));
		TestFalse(Name + TEXT(" cancelled plan creates no output directory"), IFileManager::Get().DirectoryExists(*CancelledOutput));
		TestEqual(Name + TEXT(" cancelled plan publishes zero files"), State.CompletedFiles.load(), 0);
		AddInfo(Name + TEXT(" actual PAK workflow output: ") + Output);
	}
	return true;
}
