#include "Import/REAssetBuilder.h"
#include "Import/REMotionSourceData.h"
#include "REMotionLibrarySource.h"
#include "REMotbankFixture.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
FString EmptyMotionEvidence()
{
	return FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/empty-motion-source.json");
}

TArray<uint8> EmptyMotionList(int32 Count)
{
	TArray<uint8> Bytes;
	Bytes.AddZeroed(64 + Count * 80 + 2);
	REMotbankTest::Put<uint32>(Bytes, 0, 992);
	REMotbankTest::Put<uint32>(Bytes, 4, 0x74736c6d);
	REMotbankTest::Put<uint64>(Bytes, 16, 64);
	REMotbankTest::Put<uint64>(Bytes, 24, 64 + Count * 8);
	REMotbankTest::Put<uint64>(Bytes, 32, Bytes.Num() - 2);
	REMotbankTest::Put<uint32>(Bytes, 48, Count);
	for (int32 I = 0; I < Count; ++I)
	{
		const int32 Record = 64 + Count * 8 + I * 72;
		REMotbankTest::Put<uint32>(Bytes, Record + 8, 71 + I);
		REMotbankTest::Put<uint16>(Bytes, Record + 20, 0x120 + I);
		Bytes[Record + 63] = 0xa0 + I; // Unknown identity fields must survive unchanged too.
	}
	return Bytes;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREEmptyMotionSourceTest, "RE2UE.ThreeGameMotion.EmptySource", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREEmptyMotionSourceTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("MHWILDS");
	Library.Versions = {{TEXT("MOTLIST_VERSION"), TEXT("992")}, {TEXT("MOTBANK_VERSION"), TEXT("4")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/EmptyMotionFixture") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Binding.Root, false, true); };
	IFileManager::Get().MakeDirectory(*(Binding.Root / TEXT("natives/stm")), true);
	const TMap<FString, TArray<uint8>> Files{
	    {TEXT("zero.motlist.992"), EmptyMotionList(0)},
	    {TEXT("nulls.motlist.992"), EmptyMotionList(2)},
	    {TEXT("zero.motbank.4"), REMotbankTest::Bank({})},
	    {TEXT("nulls.motbank.4"), REMotbankTest::Bank({TEXT("nulls.motlist"), TEXT("nulls.motlist")})},
	    {TEXT("marked.motbank.4"), REMotbankTest::Bank({TEXT("@Nulls.motlist")})},
	    {TEXT("partial.motbank.4"), REMotbankTest::Bank({TEXT("nulls.motlist"), TEXT("absent.motlist")})},
	    {TEXT("missing.motbank.4"), REMotbankTest::Bank({TEXT("absent.motlist")})}};
	for (const auto& File : Files)
		if (!TestTrue(TEXT("Write isolated empty source"), FFileHelper::SaveArrayToFile(File.Value, *(Binding.Root / TEXT("natives/stm") / File.Key)))) return false;
	TArray<TSharedPtr<FJsonValue>> Evidence;
	for (const FString Logical : {TEXT("zero.motlist"), TEXT("nulls.motlist"), TEXT("zero.motbank"), TEXT("nulls.motbank"), TEXT("marked.motbank")})
	{
		FREAssetEntry Entry;
		Entry.Key = Entry.Path = Logical;
		Entry.Type = FPaths::GetExtension(Logical);
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(TEXT("Legal empty container validates as source data"), Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;
		TestTrue(TEXT("No playable animation claim"), Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("MotionSourceDataOnly"); }));
		const int32 ExpectedCount = Logical == TEXT("nulls.motlist") || Logical == TEXT("marked.motbank") ? 2 : Logical == TEXT("nulls.motbank") ? 4 : 0;
		TestEqual(TEXT("Null source identity count"), Prepared.Motions.NullSlots.Num(), ExpectedCount);
		for (int32 I = 0; I < ExpectedCount; ++I)
		{
			const auto& Slot = Prepared.Motions.NullSlots[I];
			TestEqual(TEXT("Original slot index"), Slot.SlotIndex, I % 2);
			TestEqual(TEXT("Original motion ID"), Slot.MotionId, uint32(71 + I % 2));
			TestEqual(TEXT("Original slot flags"), Slot.SlotFlags, uint16(0x120 + I % 2));
			TestEqual(TEXT("Repeated bank entries remain distinct"), Slot.BankEntryIndex, Entry.Type == TEXT("motbank") ? I / 2 : INDEX_NONE);
			TestEqual(TEXT("Whole raw identity record retained"), Slot.IdRecord.Num(), 72);
			TestEqual(TEXT("Unknown identity byte retained"), Slot.IdRecord[63], uint8(0xa0 + I % 2));
		}
		FREOperationRequest Request;
		Request.Mode = EREImportMode::Flat;
		Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/EmptyMotion/") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const auto Targets = RE2UE::Targets(Prepared, Request);
		if (!TestEqual(TEXT("Exactly one source asset and no placeholder sequence"), Targets.Num(), 1)) return false;
		TestEqual(TEXT("Source asset class"), Targets[0].Class->GetName(), FString(TEXT("REMotionLibrarySource")));
		TSet<FString> Completed;
		FREItemResult Result;
		Prepared.bAnimationMetadataOnly = true; // Exercise the batch import's source re-read as well.
		if (!TestTrue(TEXT("Empty source imports without a Skeleton"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
		auto* Source = Cast<UREMotionLibrarySource>(RE2UE::ExistingAsset(Targets[0].Package));
		if (!TestNotNull(TEXT("Saved empty source asset"), Source)) return false;
		TSharedPtr<FJsonObject> Data;
		if (!TestTrue(TEXT("Saved source JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source->LibraryJson), Data))) return false;
		TestEqual(TEXT("Saved null slot count"), int32(Data->GetNumberField(TEXT("nullSlotCount"))), ExpectedCount);
		TestEqual(TEXT("Saved null identities"), Data->GetArrayField(TEXT("nullSlots")).Num(), ExpectedCount);
		if (Logical == TEXT("marked.motbank"))
		{
			const auto& SavedEntry = Data->GetArrayField(TEXT("entries"))[0]->AsObject();
			TestEqual(TEXT("Original marker and case survive source export"), SavedEntry->GetStringField(TEXT("rawPath")), FString(TEXT("@Nulls.motlist")));
			TestEqual(TEXT("Resource lookup uses the verified unmarked path"), SavedEntry->GetStringField(TEXT("path")), FString(TEXT("nulls.motlist")));
		}
		for (int32 I = 0; I < ExpectedCount; ++I)
			TestEqual(TEXT("Saved raw identity bytes"), Data->GetArrayField(TEXT("nullSlots"))[I]->AsObject()->GetStringField(TEXT("idRecordHex")),
			    BytesToHex(Prepared.Motions.NullSlots[I].IdRecord.GetData(), 72));
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("asset"), Source->GetPathName());
		Row->SetStringField(TEXT("sourceJson"), Source->LibraryJson);
		Evidence.Add(MakeShared<FJsonValueObject>(Row));
	}
	FREAssetEntry Missing;
	Missing.Key = Missing.Path = TEXT("missing.motbank");
	Missing.Type = TEXT("motbank");
	const auto MissingResult = RE2UE::Prepare(Library, Missing, Binding, true);
	TestEqual(TEXT("All missing dependencies still fail"), MissingResult.Result.Outcome, EREItemOutcome::Failed);
	TestTrue(TEXT("Missing dependency remains visible"), MissingResult.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("MissingSource"); }));
	Missing.Key = Missing.Path = TEXT("partial.motbank");
	const auto Partial = RE2UE::Prepare(Library, Missing, Binding, true);
	TestEqual(TEXT("Readable null source survives a missing sibling"), Partial.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Mixed bank preserves the readable null identities"), Partial.Motions.NullSlots.Num(), 2);
	TestTrue(TEXT("Mixed bank still reports the missing sibling"), Partial.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("MissingSource"); }));
	// A nonnull invalid action cannot be reclassified as a legal null slot.
	auto Invalid = EmptyMotionList(2);
	REMotbankTest::Put<uint64>(Invalid, 64, 1);
	TestTrue(TEXT("Write invalid nonnull action"), FFileHelper::SaveArrayToFile(Invalid, *(Binding.Root / TEXT("natives/stm/invalid.motlist.992"))));
	FREAssetEntry Bad;
	Bad.Key = Bad.Path = TEXT("invalid.motlist");
	Bad.Type = TEXT("motlist");
	TestEqual(TEXT("No valid nonnull action still fails"), RE2UE::Prepare(Library, Bad, Binding, true).Result.Outcome, EREItemOutcome::Failed);
	FREMotionBank Marked;
	FString Error;
	TestFalse(TEXT("Resource marker cannot bypass traversal validation"), RE2UE::ReadMotbank(REMotbankTest::Bank({TEXT("@../unsafe.motlist")}), TEXT("marked traversal"), Marked, Error));
	auto Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("pid"), FPlatformProcess::GetCurrentProcessId());
	Report->SetArrayField(TEXT("assets"), Evidence);
	FString Json;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(EmptyMotionEvidence()), true);
	TestTrue(TEXT("Save independent-process reload evidence"), FFileHelper::SaveStringToFile(Json, *EmptyMotionEvidence()));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREEmptyMotionCorpusTest, "RE2UE.ThreeGameMotion.EmptyCorpus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREEmptyMotionCorpusTest::RunTest(const FString&)
{
	const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_EMPTY_MOTION_ORACLE"));
	FString Json;
	TSharedPtr<FJsonObject> Oracle;
	if (!TestTrue(TEXT("Read independently decoded empty-source corpus"), FFileHelper::LoadFileToString(Json, *Path)) ||
	    !TestTrue(TEXT("Parse empty-source corpus"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Oracle))) return false;
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("MHWILDS");
	Library.Versions = {{TEXT("MOTLIST_VERSION"), TEXT("992")}, {TEXT("MOTBANK_VERSION"), TEXT("4")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Oracle->GetStringField(TEXT("sourceRoot"));
	for (const auto& Value : Oracle->GetArrayField(TEXT("entries")))
	{
		const auto& Row = Value->AsObject();
		FREAssetEntry Entry;
		Entry.Key = Entry.Path = Row->GetStringField(TEXT("logical"));
		Entry.Type = Row->GetStringField(TEXT("type"));
		Entry.Platform = Row->GetStringField(TEXT("platform"));
		Entry.Language = Row->GetStringField(TEXT("language"));
		const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		TestEqual(TEXT("Exact physical source including language variant"), Prepared.Source, Row->GetStringField(TEXT("source")));
		if (!TestEqual(TEXT("Real empty source validates: ") + Entry.Path, Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;
		const auto Data = RE2UE::MotionSourceData(Prepared);
		TestEqual(TEXT("Independent slot count"), int32(Data->GetNumberField(TEXT("slotCount"))), int32(Row->GetNumberField(TEXT("slotCount"))));
		const auto& Actual = Data->GetArrayField(TEXT("nullSlots"));
		const auto& Expected = Row->GetArrayField(TEXT("nullSlots"));
		if (!TestEqual(TEXT("Independent null identity count"), Actual.Num(), Expected.Num())) return false;
		for (int32 I = 0; I < Actual.Num(); ++I)
		{
			const auto& A = Actual[I]->AsObject();
			const auto& E = Expected[I]->AsObject();
			for (const TCHAR* Key : {TEXT("bankEntryIndex"), TEXT("slotIndex"), TEXT("motionId"), TEXT("slotFlags")})
				TestEqual(TEXT("Independent identity field: ") + FString(Key), A->GetNumberField(Key), E->GetNumberField(Key));
			FString ActualSource = A->GetStringField(TEXT("motlistSource"));
			FPaths::NormalizeFilename(ActualSource);
			TestEqual(TEXT("Exact source file identity"), ActualSource, E->GetStringField(TEXT("motlistSource")));
			TestEqual(TEXT("All 72 raw ID bytes independently preserved"), A->GetStringField(TEXT("idRecordHex")), E->GetStringField(TEXT("idRecordHex")));
		}
	}
	AddInfo(FString::Printf(TEXT("Verified %d actual empty containers"), Oracle->GetArrayField(TEXT("entries")).Num()));
	FREAssetEntry Mixed;
	Mixed.Key = Mixed.Path = TEXT("motion/player/common/plc_basemove_mir/plc_basemove_mir.motlist");
	Mixed.Type = TEXT("motlist");
	const auto MixedSource = RE2UE::Prepare(Library, Mixed, Binding, true);
	TestEqual(TEXT("Actual mixed source validates"), MixedSource.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Independent mixed source clip count"), MixedSource.Motions.Clips.Num(), 2);
	TestEqual(TEXT("Independent mixed source null count"), MixedSource.Motions.NullSlots.Num(), 269);
	TestTrue(TEXT("Mixed clips and null slots require a source asset"), RE2UE::HasMotionSourceData(MixedSource));
	FREOperationRequest MixedRequest;
	MixedRequest.Mode = EREImportMode::Flat;
	MixedRequest.FlatTarget = TEXT("/Game/RE2UEAcceptance/MixedMotionPlanning");
	const auto MixedTargets = RE2UE::Targets(MixedSource, MixedRequest);
	TestEqual(TEXT("Two sequences plus one source identity asset"), MixedTargets.Num(), 3);
	TestTrue(TEXT("Mixed source plan includes the source data class"), MixedTargets.ContainsByPredicate([](const FREAssetTarget& T) { return T.Class == UREMotionLibrarySource::StaticClass(); }));
	TestEqual(TEXT("Mixed source JSON preserves every null identity"), RE2UE::MotionSourceData(MixedSource)->GetArrayField(TEXT("nullSlots")).Num(), 269);
	FREAssetEntry Marked;
	Marked.Key = Marked.Path = TEXT("gamedesign/event/evc/evc0032/evc0032_50/chara/npc102_00_010_00/evc0032_50_npc102_00_010_00.motbank");
	Marked.Type = TEXT("motbank");
	const auto Prepared = RE2UE::Prepare(Library, Marked, Binding, true);
	TestEqual(TEXT("Actual marked-path bank resolves its two PAK-verified sources"), Prepared.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Both marked references were read"), Prepared.MotionBankSources.Num(), 2);
	TestFalse(TEXT("No manufactured @ directory is required"), Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("MissingSource"); }));
	for (const auto& Entry : Prepared.MotionBank.Entries)
	{
		TestTrue(TEXT("Original @ resource identity retained"), Entry.RawPath.StartsWith(TEXT("@GameDesign/")));
		TestEqual(TEXT("Lookup changes only the leading marker and case"), Entry.Path, Entry.RawPath.Mid(1).ToLower());
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREEmptyMotionReloadTest, "RE2UE.ThreeGameMotion.EmptySourceReload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREEmptyMotionReloadTest::RunTest(const FString&)
{
	FString Json;
	TSharedPtr<FJsonObject> Report;
	if (!TestTrue(TEXT("Read previous empty source evidence"), FFileHelper::LoadFileToString(Json, *EmptyMotionEvidence())) ||
	    !TestTrue(TEXT("Parse empty source evidence"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Report))) return false;
	if (!TestNotEqual(TEXT("Reload uses a different Editor process"), uint32(Report->GetNumberField(TEXT("pid"))), FPlatformProcess::GetCurrentProcessId())) return false;
	for (const auto& Value : Report->GetArrayField(TEXT("assets")))
	{
		const auto& Row = Value->AsObject();
		auto* Source = LoadObject<UREMotionLibrarySource>(nullptr, *Row->GetStringField(TEXT("asset")));
		if (!TestNotNull(TEXT("Reload saved empty source asset"), Source)) return false;
		TestEqual(TEXT("Entire source JSON survives independent reload"), Source->LibraryJson, Row->GetStringField(TEXT("sourceJson")));
	}
	return !HasAnyErrors();
}
