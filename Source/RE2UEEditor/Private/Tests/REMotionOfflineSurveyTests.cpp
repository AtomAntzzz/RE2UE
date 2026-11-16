#include "Formats/REMotlistReader.h"
#include "Operations/REValidation.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionOfflineSurveyTest, "RE2UE.MotionOffline.Survey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionOfflineSurveyTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	TArray<FString> Sources;
	IFileManager::Get().FindFilesRecursive(Sources, *Root, TEXT("*.motlist.1057"), true, false);
	Sources.Sort();
	TestEqual(TEXT("Declared source collection"), Sources.Num(), 2740);
	int32 Slots = 0, Nulls = 0, Bound = 0, Unbound = 0, Empty = 0, Trees = 0, Errors = 0, Readable = 0;
	TArray<TSharedPtr<FJsonValue>> Rows;
	for (const auto& Source : Sources)
	{
		TArray<uint8> Bytes;
		FREMotionList List;
		FString Error;
		const bool bRead = FFileHelper::LoadFileToArray(Bytes, *Source) && RE2UE::ReadMotlist(Bytes, Source, List, Error);
		TestTrue(*(Source + TEXT(": ") + Error), bRead);
		Readable += bRead;
		const int32 Classified = List.EmptySlotCount + List.Clips.Num() + List.UnboundActions.Num() + List.EmptyActions.Num() + List.Trees.Num();
		TestEqual(*(Source + TEXT(" every source slot classified")), Classified, List.SlotCount);
		Slots += List.SlotCount;
		Nulls += List.EmptySlotCount;
		Bound += List.Clips.Num();
		Unbound += List.UnboundActions.Num();
		Empty += List.EmptyActions.Num();
		Trees += List.Trees.Num();
		Errors += List.SlotCount - Classified;
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("source"), Source);
		Row->SetBoolField(TEXT("readable"), bRead);
		Row->SetNumberField(TEXT("slots"), List.SlotCount);
		Row->SetNumberField(TEXT("nulls"), List.EmptySlotCount);
		Row->SetNumberField(TEXT("boundClips"), List.Clips.Num());
		Row->SetNumberField(TEXT("unboundActions"), List.UnboundActions.Num());
		Row->SetNumberField(TEXT("emptyActions"), List.EmptyActions.Num());
		Row->SetNumberField(TEXT("trees"), List.Trees.Num());
		TArray<TSharedPtr<FJsonValue>> Issues;
		for (const auto& Issue : List.Diagnostics)
		{
			Issues.Add(MakeShared<FJsonValueString>(Issue.Message));
		}
		Row->SetArrayField(TEXT("diagnostics"), Issues);
		Rows.Add(MakeShared<FJsonValueObject>(Row));
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("containers"), Sources.Num());
	Report->SetNumberField(TEXT("readable"), Readable);
	Report->SetNumberField(TEXT("slots"), Slots);
	Report->SetNumberField(TEXT("nulls"), Nulls);
	Report->SetNumberField(TEXT("boundClips"), Bound);
	Report->SetNumberField(TEXT("unboundActions"), Unbound);
	Report->SetNumberField(TEXT("emptyActions"), Empty);
	Report->SetNumberField(TEXT("trees"), Trees);
	Report->SetNumberField(TEXT("unclassifiedSlots"), Errors);
	Report->SetArrayField(TEXT("files"), Rows);
	FString Json;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	const FString Directory = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motion-offline-2026-11-17");
	IFileManager::Get().MakeDirectory(*Directory, true);
	TestTrue(TEXT("Write differentiated coverage"), FFileHelper::SaveStringToFile(Json, *(Directory / TEXT("motlist-survey.json"))));
	return true;
}
