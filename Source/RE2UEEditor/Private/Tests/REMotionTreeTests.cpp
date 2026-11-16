#include "Formats/REMotlistReader.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Import/REAssetBuilder.h"
#include "Formats/REMotionTreeReader.h"
#include "Interfaces/IPluginManager.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonReader.h"
#include "REMotionLibrarySource.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionTreeSourceTest, "RE2UE.MotionTree.Source", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionTreeSourceTest::RunTest(const FString&)
{
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT")) / TEXT("natives/stm/animation/ch/ch00/motlist/ch00_000_com_tree.motlist.1057");
	TArray<uint8> Bytes;
	FString Error;
	FREMotionList List;
	if (!TestTrue(TEXT("Load real ch00 motion trees"), FFileHelper::LoadFileToArray(Bytes, *Source)) || !TestTrue(TEXT("Read motion tree container"), RE2UE::ReadMotlist(Bytes, Source, List, Error)))
	{
		return false;
	}
	TestTrue(TEXT("MTRE is retained as source graphs"), List.Trees.Num() > 0);
	TestEqual(TEXT("MTRE does not become placeholder animations"), List.Clips.Num(), 0);
	TestEqual(TEXT("Supported tree structures are not skipped"), List.Diagnostics.Num(), 0);
	for (const auto& Tree : List.Trees)
	{
		TestFalse(TEXT("Source graph is not evaluated"), Tree->GetBoolField(TEXT("evaluated")));
		TestTrue(TEXT("Nodes are available for inspection"), Tree->GetArrayField(TEXT("nodes")).Num() > 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionTreeBoundaryTest, "RE2UE.MotionTree.Boundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionTreeBoundaryTest::RunTest(const FString&)
{
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT")) / TEXT("natives/stm/animation/ch/ch00/motlist/ch00_000_com_tree.motlist.1057");
	TArray<uint8> Container;
	if (!TestTrue(TEXT("Load real tree source"), FFileHelper::LoadFileToArray(Container, *Source)))
	{
		return false;
	}
	uint64 Table, At;
	FMemory::Memcpy(&Table, Container.GetData() + 16, 8);
	FMemory::Memcpy(&At, Container.GetData() + Table, 8);
	TArray<uint8> Tree;
	Tree.Append(Container.GetData() + At, Container.Num() - At);
	FString Error;
	TSharedPtr<FJsonObject> Parsed;
	if (!TestTrue(TEXT("Original source is valid"), RE2UE::ReadMotionTree(Tree, Source, Parsed, Error)))
	{
		return false;
	}
	TestFalse(TEXT("Truncated header rejected"), RE2UE::ReadMotionTree(MakeArrayView(Tree).Left(87), Source, Parsed, Error));
	auto Invalid = Tree;
	const uint32 Version = 23;
	FMemory::Memcpy(Invalid.GetData(), &Version, 4);
	TestFalse(TEXT("Unknown tree version rejected"), RE2UE::ReadMotionTree(Invalid, Source, Parsed, Error));
	Invalid = Tree;
	const uint64 BadOffset = MAX_uint64;
	FMemory::Memcpy(Invalid.GetData() + 32, &BadOffset, 8);
	TestFalse(TEXT("Overflowing node table rejected"), RE2UE::ReadMotionTree(Invalid, Source, Parsed, Error));
	Invalid = Tree;
	FMemory::Memcpy(Invalid.GetData() + 48, &BadOffset, 8);
	TestFalse(TEXT("Out-of-file tree name rejected"), RE2UE::ReadMotionTree(Invalid, Source, Parsed, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionTreeImportTest, "RE2UE.MotionTree.SourceImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionTreeImportTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions.Add(TEXT("MOTLIST_VERSION"), TEXT("1057"));
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("animation/ch/ch00/motlist/ch00_000_com_tree.motlist");
	Entry.Type = TEXT("motlist");
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Tree-only source is valid data, not an animation failure"), Prepared.Result.Outcome, EREItemOutcome::Validated);
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/MotionOffline/") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const auto Targets = RE2UE::Targets(Prepared, Request);
	if (!TestEqual(TEXT("One source-data asset for tree-only list"), Targets.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Distinct source class"), Targets[0].Class->GetName(), FString(TEXT("REMotionLibrarySource")));
	TSet<FString> Completed;
	FREItemResult Result;
	TestTrue(TEXT("Source data imports without a Skeleton"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestEqual(TEXT("One source asset, no placeholder animations"), Result.Assets.Num(), 1);
	auto* SourceAsset = Cast<UREMotionLibrarySource>(RE2UE::ExistingAsset(Targets[0].Package));
	if (!TestNotNull(TEXT("Load saved source asset"), SourceAsset))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Saved;
	if (!TestTrue(TEXT("Source JSON remains inspectable"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SourceAsset->LibraryJson), Saved)))
	{
		return false;
	}
	TestEqual(TEXT("All 62 tree identities preserved"), Saved->GetArrayField(TEXT("trees")).Num(), 62);
	TestFalse(TEXT("No runtime evaluation claimed"), Saved->GetBoolField(TEXT("runtimeEvaluated")));
	const FString Evidence = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motion-offline-2026-11-17/tree-asset.txt");
	TestTrue(TEXT("Write reload target"), FFileHelper::SaveStringToFile(SourceAsset->GetPathName(), *Evidence));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionTreeSurveyTest, "RE2UE.MotionTree.Oracle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionTreeSurveyTest::RunTest(const FString&)
{
	const FString File = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motion-offline-2026-11-17/tree-oracle.json");
	FString Text, Error;
	TArray<TSharedPtr<FJsonValue>> Rows;
	if (!TestTrue(TEXT("Load independent tree oracle"), FFileHelper::LoadFileToString(Text, *File)) ||
	    !TestTrue(TEXT("Parse oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rows)))
	{
		return false;
	}
	TestEqual(TEXT("289 occupied tree slots"), Rows.Num(), 289);
	for (const auto& Value : Rows)
	{
		const auto Row = Value->AsObject();
		TArray<uint8> Bytes;
		const FString Source = Row->GetStringField(TEXT("source"));
		if (!TestTrue(*Source, FFileHelper::LoadFileToArray(Bytes, *Source)))
		{
			return false;
		}
		const int32 At = int32(Row->GetNumberField(TEXT("offset")));
		TSharedPtr<FJsonObject> Actual;
		if (!TestTrue(*(Source + Error), RE2UE::ReadMotionTree(MakeArrayView(Bytes).RightChop(At), Source, Actual, Error)))
		{
			return false;
		}
		auto Expected = Row->GetObjectField(TEXT("tree"));
		Expected->RemoveField(TEXT("slotIndex"));
		Expected->RemoveField(TEXT("motionId"));
		TestTrue(TEXT("Every decoded field matches independent source layout"), FJsonValue::CompareEqual(FJsonValueObject(Actual), FJsonValueObject(Expected)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionSourceReloadTest, "RE2UE.MotionOfflineReload.Source", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionSourceReloadTest::RunTest(const FString&)
{
	FString Path;
	const FString File = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motion-offline-2026-11-17/tree-asset.txt");
	if (!TestTrue(TEXT("Read previous process manifest"), FFileHelper::LoadFileToString(Path, *File)))
	{
		return false;
	}
	auto* Asset = LoadObject<UREMotionLibrarySource>(nullptr, *Path);
	if (!TestNotNull(TEXT("Load source in new process"), Asset))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Data;
	if (!TestTrue(TEXT("Reload complete source data"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Asset->LibraryJson), Data)))
	{
		return false;
	}
	TestEqual(TEXT("Reload all tree identities"), Data->GetArrayField(TEXT("trees")).Num(), 62);
	TestTrue(TEXT("Source data stays editor-only"), Asset->IsEditorOnly());
	return true;
}
