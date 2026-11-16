#include "Import/REAssetBuilder.h"
#include "Import/REMotionSourceData.h"
#include "REMotionLibrarySource.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
FString UnboundImportManifest()
{
	return IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motion-offline-2026-11-17/unbound-import-manifest.json");
}

bool CheckUnboundSourceValues(FAutomationTestBase& Test, const TSharedPtr<FJsonObject>& Data)
{
	bool bValid = Test.TestFalse(TEXT("Unbound source data does not claim runtime evaluation"), Data->GetBoolField(TEXT("runtimeEvaluated")));
	bValid &= Test.TestEqual(TEXT("No placeholder playable clips"), Data->GetArrayField(TEXT("boundClips")).Num(), 0);
	bValid &= Test.TestEqual(TEXT("Named empty source slot is retained"), Data->GetArrayField(TEXT("emptyActions")).Num(), 1);
	const auto& Unbound = Data->GetArrayField(TEXT("unboundActions"));
	if (!Test.TestEqual(TEXT("All three real unbound source actions retained"), Unbound.Num(), 3)) return false;
	const auto& Clip = Unbound[0]->AsObject();
	bValid &= Test.TestEqual(TEXT("First source identity"), Clip->GetStringField(TEXT("name")), FString(TEXT("wp00_105_c01")));
	bValid &= Test.TestFalse(TEXT("Missing default pose remains explicit"), Clip->GetBoolField(TEXT("hasHierarchyAndDefaultPose")));
	const auto& Tracks = Clip->GetArrayField(TEXT("tracks"));
	if (!Test.TestEqual(TEXT("All three unbound source tracks restored"), Tracks.Num(), 3)) return false;
	const auto& Root = Tracks[0]->AsObject();
	bValid &= Test.TestEqual(TEXT("Original source bone index"), int32(Root->GetNumberField(TEXT("sourceBoneIndex"))), 0);
	bValid &= Test.TestEqual(TEXT("Original root hash retained exactly"), uint32(Root->GetNumberField(TEXT("boneHash"))), uint32(0xaba7de3c));
	const auto& Keys = Root->GetArrayField(TEXT("translations"));
	if (!Test.TestEqual(TEXT("All sparse root translation keys survive strip and reload"), Keys.Num(), 21)) return false;
	const auto& First = Keys[0]->AsArray();
	if (!Test.TestEqual(TEXT("Source vector key retains frame and XYZ"), First.Num(), 4)) return false;
	bValid &= Test.TestEqual(TEXT("First source key time"), First[0]->AsNumber(), 0.);
	// Independent 13-bit source bytes for c01 root: 7e5a02e000, with its six
	// unpack coefficients. These values remain in source axes and metres.
	bValid &= Test.TestTrue(TEXT("Raw source XYZ retained without target Skeleton defaults"),
		FVector(First[1]->AsNumber(), First[2]->AsNumber(), First[3]->AsNumber()).Equals(FVector(.998908519744873, .868308957149048, .530609996025415), 1.e-6));
	const auto& Diagnostics = Data->GetArrayField(TEXT("diagnostics"));
	bValid &= Test.TestEqual(TEXT("All real missing-binding diagnostics retained"), Diagnostics.Num(), 3);
	for (const auto& Value : Diagnostics)
		bValid &= Test.TestTrue(TEXT("Source diagnostic explains unresolved binding"), Value->AsObject()->GetStringField(TEXT("message")).Contains(TEXT("BindingRequired")));
	return bValid;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionUnboundImportTest, "RE2UE.MotionOffline.UnboundImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionUnboundImportTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions.Add(TEXT("MOTLIST_VERSION"), TEXT("1057"));
	FRESourceBinding Binding;
	Binding.Id = TEXT("DD2UnboundAcceptance");
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Real DD2 source root configured"), Binding.Root.IsEmpty())) return false;
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("event/cutscene/cs/cs6500/cs6500_s00/props/wp00_105_00/wp00_105.motlist");
	Entry.Type = TEXT("motlist");
	FREPreparedAsset Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Real source-only list prepares through the normal path"), Prepared.Result.Outcome, EREItemOutcome::Validated))
	{
		for (const auto& Issue : Prepared.Result.Issues) AddError(Issue.Message);
		return false;
	}
	TestTrue(TEXT("Real source stamps support batch reloading"), !Prepared.Files.IsEmpty());
	TestTrue(TEXT("Real source has no playable clips"), Prepared.Motions.Clips.IsEmpty());
	if (!TestEqual(TEXT("Real source has three unresolved actions"), Prepared.Motions.UnboundActions.Num(), 3)) return false;
	const TSharedRef<FJsonObject> Expected = RE2UE::MotionSourceData(Prepared);
	if (!CheckUnboundSourceValues(*this, Expected)) return false;
	// This is the batch preparation boundary: keep source identities and stamps,
	// release decoded curves, then require ImportPrepared to reread the source.
	for (FREMotionClip& Clip : Prepared.Motions.UnboundActions) Clip.Tracks.Reset();
	Prepared.bAnimationMetadataOnly = true;
	FREOperationRequest Request;
	Request.LibraryId = Library.Id;
	Request.BindingId = Binding.Id;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/UnboundMotion_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TestTrue(TEXT("No target Skeleton is supplied for source data"), Request.AnimationSkeleton.IsEmpty());
	const auto Targets = RE2UE::Targets(Prepared, Request);
	if (!TestEqual(TEXT("Only one source-data target is planned"), Targets.Num(), 1)) return false;
	TestEqual(TEXT("Target is a source library, not an AnimSequence"), Targets[0].Class, UREMotionLibrarySource::StaticClass());
	TSet<FString> Completed;
	FREItemResult Result;
	if (!TestTrue(TEXT("Metadata-only unbound source imports without a Skeleton"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		for (const auto& Issue : Result.Issues) AddError(Issue.Message);
		return false;
	}
	TestEqual(TEXT("Only the source library is created"), Result.Assets.Num(), 1);
	auto* Asset = Cast<UREMotionLibrarySource>(RE2UE::ExistingAsset(Targets[0].Package));
	if (!TestNotNull(TEXT("Saved source library exists"), Asset)) return false;
	TestTrue(TEXT("Source library is persisted"), FPackageName::DoesPackageExist(Targets[0].Package));
	TSharedPtr<FJsonObject> Actual;
	if (!TestTrue(TEXT("Source JSON is readable"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Asset->LibraryJson), Actual))) return false;
	TestTrue(TEXT("Every source curve and diagnostic survives batch strip and reread"), FJsonValue::CompareEqual(FJsonValueObject(Expected), FJsonValueObject(Actual)));
	CheckUnboundSourceValues(*this, Actual);
	auto Manifest = MakeShared<FJsonObject>();
	Manifest->SetStringField(TEXT("object_path"), Asset->GetPathName());
	Manifest->SetStringField(TEXT("source"), Prepared.Source);
	Manifest->SetNumberField(TEXT("import_process_id"), FPlatformProcess::GetCurrentProcessId());
	Manifest->SetObjectField(TEXT("expected_data"), Expected);
	FString Json;
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(UnboundImportManifest()), true);
	TestTrue(TEXT("Write independent unbound reload manifest"), FJsonSerializer::Serialize(Manifest, TJsonWriterFactory<>::Create(&Json)) && FFileHelper::SaveStringToFile(Json, *UnboundImportManifest()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionUnboundReloadTest, "RE2UE.MotionOfflineReload.Unbound", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionUnboundReloadTest::RunTest(const FString&)
{
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read independent unbound manifest"), FFileHelper::LoadFileToString(Json, *UnboundImportManifest())) ||
		!TestTrue(TEXT("Parse independent unbound manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest))) return false;
	if (!TestNotEqual(TEXT("Unbound source reload runs in a new process"), FPlatformProcess::GetCurrentProcessId(), uint32(Manifest->GetNumberField(TEXT("import_process_id"))))) return false;
	auto* Asset = LoadObject<UREMotionLibrarySource>(nullptr, *Manifest->GetStringField(TEXT("object_path")));
	if (!TestNotNull(TEXT("Reload saved unbound source library"), Asset)) return false;
	TestTrue(TEXT("Unbound source remains an editor-only inspection asset"), Asset->IsEditorOnly());
	TestEqual(TEXT("Reloaded source identity is unchanged"), Asset->SourcePath, Manifest->GetStringField(TEXT("source")));
	TSharedPtr<FJsonObject> Actual;
	if (!TestTrue(TEXT("Reload all source JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Asset->LibraryJson), Actual))) return false;
	TestTrue(TEXT("All curves and source diagnostics survive disk reload"), FJsonValue::CompareEqual(FJsonValueObject(Manifest->GetObjectField(TEXT("expected_data"))), FJsonValueObject(Actual)));
	return CheckUnboundSourceValues(*this, Actual);
}
