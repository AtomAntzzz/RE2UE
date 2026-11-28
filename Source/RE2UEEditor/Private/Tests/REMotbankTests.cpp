#include "Operations/REValidation.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "REMotbankFixture.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Import/REAssetBuilder.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/Skeleton.h"
#include "EditorFramework/AssetImportData.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"
#include "REMotionLibrarySource.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotbankSourceTest, "RE2UE.Motbank.SourceValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotbankSourceTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("MotbankFixture");
	Library.Game = TEXT("DD2");
	Library.Versions.Add(TEXT("MOTBANK_VERSION"), TEXT("4"));
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/AbsentBankFixture");
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("missing.motbank");
	Entry.Type = TEXT("motbank");
	const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
	TestEqual(TEXT("MOTBANK reaches source validation"), Prepared.Result.Source, ERESourceState::Missing);
	TestFalse(TEXT("MOTBANK is supported"), Prepared.Result.Check == ERECheckState::Unsupported);

	Library.Game = Binding.Game = TEXT("MHWILDS");
	Library.Versions.Add(TEXT("MOTLIST_VERSION"), TEXT("992"));
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/MissingPlayerProfile") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Binding.Root, false, true); };
	Entry.Key = Entry.Path = TEXT("motion/player/common/common.motbank");
	const FString BankPath = Binding.Root / TEXT("natives/stm") / (Entry.Path + TEXT(".4"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(BankPath), true);
	if (!TestTrue(TEXT("Write a readable bank without its player profile"), FFileHelper::SaveArrayToFile(REMotbankTest::Bank({}), *BankPath))) return false;
	for (bool bRequired : {false, true})
	{
		const auto Asset = RE2UE::Prepare(Library, Entry, Binding, false, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, bRequired);
		TestEqual(TEXT("Only requesting player locomotion blocks on a missing role source"), Asset.Result.Outcome, bRequired ? EREItemOutcome::Failed : EREItemOutcome::Validated);
		TestEqual(TEXT("A bank without a movement target remains usable"), Asset.Result.Check, bRequired ? ERECheckState::Blocked : ERECheckState::Warning);
		TestTrue(TEXT("Both outcomes identify the missing profile"), Asset.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("PlayerLocomotionSource"); }));
		const auto* Missing = Asset.Result.Dependencies.FindByPredicate([](const FREDependencyInfo& D) { return D.Path.EndsWith(TEXT("plc_basemove.motlist.992")); });
		if (!TestNotNull(TEXT("The first missing profile source is recorded"), Missing)) return false;
		TestEqual(TEXT("Role dependency follows the requested output"), Missing->bRequired, bRequired);
	}

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotbankReaderTest, "RE2UE.Motbank.Reader", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotbankReaderTest::RunTest(const FString&)
{
	using namespace REMotbankTest;
	FREMotionBank Parsed;
	FString Error;
	auto Bytes = Bank({TEXT("Animation/Test.motlist"), TEXT("Animation/Test.motlist")});
	if (!TestTrue(TEXT("Read repeated references"), RE2UE::ReadMotbank(Bytes, TEXT("fixture"), Parsed, Error)))
	{
		return false;
	}
	TestEqual(TEXT("Keep both bank identities"), Parsed.Entries.Num(), 2);
	TestEqual(TEXT("Canonical path"), Parsed.Entries[0].Path, FString(TEXT("animation/test.motlist")));
	TestEqual(TEXT("Preserve raw identity"), Parsed.Entries[1].Identity, uint64(6001));
	TestEqual(TEXT("Preserve attributes"), Parsed.Entries[1].Attributes, uint64(1));
	REMotbankTest::Put<uint32>(Bytes, 0, 3);
	REMotbankTest::Put<uint64>(Bytes, 56, 0x10000000000003e8ull);
	if (!TestTrue(TEXT("RE4 version 3 uses a count at 0x28 and 24-byte entries"), RE2UE::ReadMotbank(Bytes, TEXT("RE4"), Parsed, Error))) return false;
	if (!TestEqual(TEXT("RE4 entry count"), Parsed.Entries.Num(), 2)) return false;
	TestEqual(TEXT("Preserve all RE4 identity bits"), Parsed.Entries[0].Identity, uint64(0x10000000000003e8ull));
	TestEqual(TEXT("Read second RE4 entry attributes"), Parsed.Entries[1].Attributes, uint64(1));
	TestTrue(TEXT("Empty bank is structurally valid"), RE2UE::ReadMotbank(Bank({}), TEXT("empty"), Parsed, Error));
	TestFalse(TEXT("Truncated header"), RE2UE::ReadMotbank(MakeArrayView(Bytes).Left(43), TEXT("short"), Parsed, Error));
	REMotbankTest::Put<uint64>(Bytes, 16, MAX_uint64);
	TestFalse(TEXT("Out of bounds table"), RE2UE::ReadMotbank(Bytes, TEXT("table"), Parsed, Error));
	Bytes = Bank({TEXT("../escape.motlist")});
	TestFalse(TEXT("Reject escaping path before dependency reads"), RE2UE::ReadMotbank(Bytes, TEXT("unsafe"), Parsed, Error));
	Bytes = Bank({TEXT("test.motlist")});
	Bytes.Pop();
	TestFalse(TEXT("Unterminated UTF16"), RE2UE::ReadMotbank(Bytes, TEXT("string"), Parsed, Error));
	Bytes = Bank({});
	REMotbankTest::Put<uint32>(Bytes, 0, 2);
	TestFalse(TEXT("Other versions are not silently accepted"), RE2UE::ReadMotbank(Bytes, TEXT("version"), Parsed, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotbankPrepareTest, "RE2UE.Motbank.Prepare", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotbankPrepareTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("MOTLIST_VERSION"), TEXT("1057")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/MotbankFixture") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	IFileManager::Get().MakeDirectory(*(Binding.Root / TEXT("natives/stm")), true);
	TArray<uint8> Motion;
	if (!TestTrue(TEXT("Read actual motion"), FFileHelper::LoadFileToArray(Motion, *(Root / TEXT("natives/stm/animation/ch/ch20/motlist/ch20_000_comlu.motlist.1057")))))
	{
		return false;
	}
	TestTrue(TEXT("Write isolated motion"), FFileHelper::SaveArrayToFile(Motion, *(Binding.Root / TEXT("natives/stm/test.motlist.1057"))));
	const auto Bytes = REMotbankTest::Bank({TEXT("test.motlist"), TEXT("absent.motlist"), TEXT("test.motlist")});
	TestTrue(TEXT("Write bank fixture"), FFileHelper::SaveArrayToFile(Bytes, *(Binding.Root / TEXT("natives/stm/test.motbank.4"))));
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("test.motbank");
	Entry.Type = TEXT("motbank");
	const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Available references survive missing sibling"), Prepared.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Four independent outputs from repeated reference"), Prepared.Motions.Clips.Num(), 4);
	TestTrue(TEXT("Missing dependency is diagnosed"), Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("MissingSource"); }));
	TestEqual(TEXT("Includes missing dependency in stamps"), Prepared.Files.Num(), 4);
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/Test");
	TSet<FString> Packages, Identities;
	for (const auto& Target : RE2UE::Targets(Prepared, Request))
	{
		Packages.Add(Target.Package);
		Identities.Add(Target.Identity);
	}
	TestEqual(TEXT("Repeated references have distinct asset names"), Packages.Num(), 5);
	TestEqual(TEXT("Repeated references have distinct source identities"), Identities.Num(), 5);
	FFileHelper::SaveArrayToFile(REMotbankTest::Bank({TEXT("absent.motlist")}), *(Binding.Root / TEXT("natives/stm/test.motbank.4")));
	TestEqual(TEXT("No readable motions fails"), RE2UE::Prepare(Library, Entry, Binding, false).Result.Outcome, EREItemOutcome::Failed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotbankMetadataDependenciesTest, "RE2UE.Motbank.MetadataDependencies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotbankMetadataDependenciesTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("MOTLIST_VERSION"), TEXT("1057")}, {TEXT("UVAR_VERSION"), TEXT("3")}, {TEXT("JMAP_VERSION"), TEXT("29")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/MotbankMetadata") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Fixture = Binding.Root / TEXT("natives/stm");
	IFileManager::Get().MakeDirectory(*Fixture, true);
	TArray<uint8> Motion, Variables, JointMap;
	if (!TestTrue(TEXT("Read actual two-clip list"), FFileHelper::LoadFileToArray(Motion, *(Root / TEXT("natives/stm/animation/ch/ch20/motlist/ch20_000_comlu.motlist.1057")))) ||
	    !TestTrue(TEXT("Read actual UVAR dependency"), FFileHelper::LoadFileToArray(Variables, *(Root / TEXT("natives/stm/appsystem/ch/common/human/uservariables/humanmotionvariables.uvar.3")))) ||
	    !TestTrue(TEXT("Read actual JMAP dependency"), FFileHelper::LoadFileToArray(JointMap, *(Root / TEXT("natives/stm/appsystem/ch/common/human/jointmap/humanjointmap.jmap.29")))))
	{
		return false;
	}
	TestTrue(TEXT("Save isolated motion"), FFileHelper::SaveArrayToFile(Motion, *(Fixture / TEXT("test.motlist.1057"))));
	auto Bank = REMotbankTest::Bank({TEXT("test.motlist")});
	for (const auto& Reference : TArray<TPair<int32, FString>>{{24, TEXT("variables.uvar")}, {32, TEXT("joints.jmap")}})
	{
		REMotbankTest::Put<uint64>(Bank, Reference.Key, Bank.Num());
		for (TCHAR C : Reference.Value)
		{
			const uint16 Value = uint16(C);
			Bank.Append(reinterpret_cast<const uint8*>(&Value), 2);
		}
		Bank.AddZeroed(2);
	}
	TestTrue(TEXT("Save dependency bank"), FFileHelper::SaveArrayToFile(Bank, *(Fixture / TEXT("test.motbank.4"))));
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("test.motbank");
	Entry.Type = TEXT("motbank");
	const auto Missing = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Missing metadata keeps source validated"), Missing.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Missing metadata only warns"), Missing.Result.Check, ERECheckState::Warning);
	TestEqual(TEXT("Missing metadata preserves both clips"), Missing.Motions.Clips.Num(), 2);
	TestFalse(TEXT("Missing UVAR has no fabricated object"), Missing.MotionUserVariables.IsValid());
	TestFalse(TEXT("Missing JMAP has no fabricated object"), Missing.MotionJointMap.IsValid());
	TestTrue(TEXT("Missing metadata is diagnosed"), Missing.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("MissingSource"); }));
	TestTrue(TEXT("Save real UVAR"), FFileHelper::SaveArrayToFile(Variables, *(Fixture / TEXT("variables.uvar.3"))));
	TestTrue(TEXT("Save real JMAP"), FFileHelper::SaveArrayToFile(JointMap, *(Fixture / TEXT("joints.jmap.29"))));
	const auto Valid = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Real metadata keeps source validated"), Valid.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Real metadata preserves both clips"), Valid.Motions.Clips.Num(), 2);
	if (!TestTrue(TEXT("Real UVAR parsed"), Valid.MotionUserVariables.IsValid()) || !TestTrue(TEXT("Real JMAP parsed"), Valid.MotionJointMap.IsValid()))
	{
		return false;
	}
	TestEqual(TEXT("Actual root UVAR variable count"), Valid.MotionUserVariables->GetArrayField(TEXT("variables")).Num(), 8);
	TestTrue(TEXT("Actual JMAP has decoded mask groups"), !Valid.MotionJointMap->GetArrayField(TEXT("mask_groups")).IsEmpty());
	TestFalse(TEXT("Parsed dependencies have no invalid metadata issue"), Valid.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("InvalidMotionMetadata"); }));
	Variables.SetNum(20);
	JointMap.SetNum(20);
	TestTrue(TEXT("Write truncated UVAR fixture"), FFileHelper::SaveArrayToFile(Variables, *(Fixture / TEXT("variables.uvar.3"))));
	TestTrue(TEXT("Write truncated JMAP fixture"), FFileHelper::SaveArrayToFile(JointMap, *(Fixture / TEXT("joints.jmap.29"))));
	const auto Invalid = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Invalid metadata keeps source validated"), Invalid.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Invalid metadata only warns"), Invalid.Result.Check, ERECheckState::Warning);
	TestEqual(TEXT("Invalid metadata preserves both clips"), Invalid.Motions.Clips.Num(), 2);
	TestFalse(TEXT("Invalid UVAR publishes no partial metadata"), Invalid.MotionUserVariables.IsValid());
	TestFalse(TEXT("Invalid JMAP publishes no partial metadata"), Invalid.MotionJointMap.IsValid());
	TestEqual(
	    TEXT("Both invalid metadata dependencies diagnosed"), Invalid.Result.Issues.FilterByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("InvalidMotionMetadata"); }).Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotbankSurveyTest, "RE2UE.Motbank.Survey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotbankSurveyTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	const FString Acceptance = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance");
	FString Json, Error;
	TArray<TSharedPtr<FJsonValue>> Oracle;
	if (!TestTrue(TEXT("Load independently decoded oracle"), FFileHelper::LoadFileToString(Json, *(Acceptance / TEXT("motbank-2026-11-13/oracle.json")))) ||
	    !TestTrue(TEXT("Read oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Oracle)))
	{
		return false;
	}
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("MOTLIST_VERSION"), TEXT("1057")}, {TEXT("UVAR_VERSION"), TEXT("3")}, {TEXT("JMAP_VERSION"), TEXT("29")}};
	FRESourceBinding Binding;
	Binding.Root = Root;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	int32 Readable = 0, Empty = 0, Classified = 0, WithWarnings = 0, Failed = 0, References = 0, WithoutPlayableClips = 0;
	int32 ParsedReferences = 0, UnresolvedReferences = 0, UnresolvedBanks = 0, UnclassifiedBanks = 0;
	int64 Slots = 0, NullSlots = 0, Clips = 0, Trees = 0, EmptyActions = 0, Unbound = 0, Unclassified = 0;
	TArray<TSharedPtr<FJsonValue>> Rows;
	TMap<FString, TSharedPtr<FJsonObject>> ListSurveys;
	for (const auto& Value : Oracle)
	{
		const auto& O = Value->AsObject();
		FString Source = O->GetStringField(TEXT("source"));
		FPaths::NormalizeFilename(Source);
		TArray<uint8> Bytes;
		FREMotionBank Bank;
		if (!FFileHelper::LoadFileToArray(Bytes, *Source) || !RE2UE::ReadMotbank(Bytes, Source, Bank, Error))
		{
			AddError(Source + TEXT(": ") + Error);
			continue;
		}
		++Readable;
		References += Bank.Entries.Num();
		const auto& Expected = O->GetArrayField(TEXT("refs"));
		if (!TestEqual(TEXT("Oracle reference count"), Bank.Entries.Num(), Expected.Num()))
		{
			continue;
		}
		for (int32 I = 0; I < Expected.Num(); ++I)
		{
			const auto& E = Expected[I]->AsObject();
			TestEqual(TEXT("Oracle path"), Bank.Entries[I].Path, E->GetStringField(TEXT("path")).ToLower());
			TestEqual(TEXT("Oracle identity"), Bank.Entries[I].Identity, uint64(E->GetNumberField(TEXT("bank_id"))));
			TestEqual(TEXT("Oracle attributes"), Bank.Entries[I].Attributes, uint64(E->GetNumberField(TEXT("flags"))));
		}
		FREAssetEntry Entry;
		Entry.Path = Source;
		FPaths::MakePathRelativeTo(Entry.Path, *(Root / TEXT("natives/stm/")));
		Entry.Path = Entry.Path.LeftChop(2);
		Entry.Key = Entry.Path;
		Entry.Type = TEXT("motbank");
		const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
		int32 BankParsed = 0, BankUnresolved = 0, BankSlots = 0, BankNull = 0, BankClips = 0, BankTrees = 0, BankEmpty = 0, BankUnbound = 0, BankUnclassified = 0;
		TArray<TSharedPtr<FJsonValue>> ListRows;
		for (int32 Index = 0; Index < Bank.Entries.Num(); ++Index)
		{
			auto Reference = MakeShared<FJsonObject>();
			Reference->SetNumberField(TEXT("bank_entry_index"), Index);
			Reference->SetStringField(TEXT("path"), Bank.Entries[Index].Path);
			const FString* ListSource = Prepared.MotionBankSources.Find(Index);
			if (!ListSource)
			{
				++BankUnresolved;
				Reference->SetStringField(TEXT("state"), TEXT("unavailable_or_invalid_list"));
				ListRows.Add(MakeShared<FJsonValueObject>(Reference));
				continue;
			}
			TSharedPtr<FJsonObject> Data = ListSurveys.FindRef(*ListSource);
			if (!Data)
			{
				FREMotionList List;
				if (!FFileHelper::LoadFileToArray(Bytes, **ListSource) || !RE2UE::ReadMotlist(Bytes, *ListSource, List, Error))
				{
					AddError(TEXT("Prepared list cannot be independently surveyed: ") + *ListSource + TEXT(": ") + Error);
					return false;
				}
				TArray<FString> Classes;
				Classes.Init(TEXT("unclassified"), List.SlotCount);
				// ReadMotlist has already validated the source table and its complete extent.
				uint64 Pointers;
				FMemory::Memcpy(&Pointers, Bytes.GetData() + 0x10, 8);
				for (int32 Slot = 0; Slot < List.SlotCount; ++Slot)
				{
					uint64 Pointer;
					FMemory::Memcpy(&Pointer, Bytes.GetData() + Pointers + uint64(Slot) * 8, 8);
					if (!Pointer)
					{
						Classes[Slot] = TEXT("null_slot");
					}
				}
				auto Classify = [&](int32 Slot, const TCHAR* Kind)
				{
					if (!TestTrue(TEXT("Decoded action slot belongs to source list"), Classes.IsValidIndex(Slot)))
					{
						return;
					}
					TestEqual(TEXT("Each source slot has one decoded category"), Classes[Slot], FString(TEXT("unclassified")));
					Classes[Slot] = Kind;
				};
				for (const auto& Clip : List.Clips)
				{
					Classify(Clip.SlotIndex, TEXT("bound_clip"));
				}
				for (const auto& Tree : List.Trees)
				{
					Classify(int32(Tree->GetNumberField(TEXT("slotIndex"))), TEXT("motion_tree"));
				}
				for (const auto& Action : List.EmptyActions)
				{
					Classify(Action.SlotIndex, TEXT("empty_action"));
				}
				for (const auto& Action : List.UnboundActions)
				{
					Classify(Action.SlotIndex, TEXT("unbound_action"));
				}
				int32 Unknown = 0;
				TArray<TSharedPtr<FJsonValue>> SlotRows;
				for (int32 Slot = 0; Slot < Classes.Num(); ++Slot)
				{
					Unknown += Classes[Slot] == TEXT("unclassified") ? 1 : 0;
					auto SlotRow = MakeShared<FJsonObject>();
					SlotRow->SetNumberField(TEXT("slot_index"), Slot);
					SlotRow->SetStringField(TEXT("category"), Classes[Slot]);
					TArray<TSharedPtr<FJsonValue>> Diagnostics;
					for (const auto& Diagnostic : List.Diagnostics)
					{
						if (Diagnostic.SlotIndex == Slot)
						{
							Diagnostics.Add(MakeShared<FJsonValueString>(Diagnostic.Message));
						}
					}
					SlotRow->SetArrayField(TEXT("diagnostics"), Diagnostics);
					SlotRows.Add(MakeShared<FJsonValueObject>(SlotRow));
				}
				TestEqual(TEXT("All parsed slots have an explicit category including unresolved slots"),
				    List.EmptySlotCount + List.Clips.Num() + List.Trees.Num() + List.EmptyActions.Num() + List.UnboundActions.Num() + Unknown,
				    List.SlotCount);
				Data = MakeShared<FJsonObject>();
				Data->SetStringField(TEXT("source"), *ListSource);
				Data->SetNumberField(TEXT("slot_count"), List.SlotCount);
				Data->SetNumberField(TEXT("null_slots"), List.EmptySlotCount);
				Data->SetNumberField(TEXT("clips"), List.Clips.Num());
				Data->SetNumberField(TEXT("trees"), List.Trees.Num());
				Data->SetNumberField(TEXT("empty_actions"), List.EmptyActions.Num());
				Data->SetNumberField(TEXT("unbound_actions"), List.UnboundActions.Num());
				Data->SetNumberField(TEXT("unclassified"), Unknown);
				Data->SetArrayField(TEXT("slots"), SlotRows);
				ListSurveys.Add(*ListSource, Data);
			}
			++BankParsed;
			BankSlots += int32(Data->GetNumberField(TEXT("slot_count")));
			BankNull += int32(Data->GetNumberField(TEXT("null_slots")));
			BankClips += int32(Data->GetNumberField(TEXT("clips")));
			BankTrees += int32(Data->GetNumberField(TEXT("trees")));
			BankEmpty += int32(Data->GetNumberField(TEXT("empty_actions")));
			BankUnbound += int32(Data->GetNumberField(TEXT("unbound_actions")));
			BankUnclassified += int32(Data->GetNumberField(TEXT("unclassified")));
			Reference->SetStringField(TEXT("state"), TEXT("parsed"));
			Reference->SetObjectField(TEXT("classification"), Data);
			ListRows.Add(MakeShared<FJsonValueObject>(Reference));
		}
		TestEqual(TEXT("Bank playable source clips match the per-list partition"), Prepared.Motions.Clips.Num(), BankClips);
		TestEqual(TEXT("Bank parsed slot denominator matches referenced lists"), Prepared.Motions.SlotCount, BankSlots);
		Clips += Prepared.Motions.Clips.Num();
		Slots += BankSlots;
		NullSlots += BankNull;
		Trees += BankTrees;
		EmptyActions += BankEmpty;
		Unbound += BankUnbound;
		Unclassified += BankUnclassified;
		ParsedReferences += BankParsed;
		UnresolvedReferences += BankUnresolved;
		WithoutPlayableClips += BankClips == 0 ? 1 : 0;
		const bool bOtherIssue = Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code != TEXT("MotbankRuntimeSemantics"); });
		FString State;
		if (Bank.Entries.IsEmpty())
		{
			++Empty;
			State = TEXT("empty_bank");
		}
		else if (Prepared.Result.Outcome != EREItemOutcome::Validated)
		{
			++Failed;
			State = TEXT("no_importable_source_data");
		}
		else if (BankUnresolved)
		{
			++UnresolvedBanks;
			State = TEXT("unresolved_list_references");
		}
		else if (BankUnclassified)
		{
			++UnclassifiedBanks;
			State = TEXT("unclassified_source_slots");
		}
		else if (bOtherIssue)
		{
			++WithWarnings;
			State = TEXT("classified_source_data_with_warnings");
		}
		else
		{
			++Classified;
			State = TEXT("classified_source_data");
		}
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("source"), Entry.Path);
		Row->SetStringField(TEXT("state"), State);
		Row->SetNumberField(TEXT("parsed_references"), BankParsed);
		Row->SetNumberField(TEXT("unresolved_references"), BankUnresolved);
		Row->SetNumberField(TEXT("slot_count"), BankSlots);
		Row->SetNumberField(TEXT("null_slots"), BankNull);
		Row->SetNumberField(TEXT("clips"), Prepared.Motions.Clips.Num());
		Row->SetNumberField(TEXT("trees"), BankTrees);
		Row->SetNumberField(TEXT("empty_actions"), BankEmpty);
		Row->SetNumberField(TEXT("unbound_actions"), BankUnbound);
		Row->SetNumberField(TEXT("unclassified"), BankUnclassified);
		Row->SetArrayField(TEXT("lists"), ListRows);
		TArray<TSharedPtr<FJsonValue>> Issues;
		for (const auto& I : Prepared.Result.Issues)
		{
			Issues.Add(MakeShared<FJsonValueString>(I.Code + TEXT(": ") + I.Path + TEXT(": ") + I.Message));
		}
		Row->SetArrayField(TEXT("issues"), Issues);
		Rows.Add(MakeShared<FJsonValueObject>(Row));
	}
	TestEqual(TEXT("All 301 current bank containers read"), Readable, 301);
	TestEqual(TEXT("1695 references"), References, 1695);
	TestEqual(TEXT("Every bank reference has a recorded resolution state"), ParsedReferences + UnresolvedReferences, References);
	auto Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("counting_basis"),
	    TEXT(
	        "Bank references, including repeated lists. Only successfully decoded lists enter slot totals. Clips have source skeleton binding; trees, empty actions and unbound curves are not playable clips."));
	Report->SetNumberField(TEXT("readable"), Readable);
	Report->SetNumberField(TEXT("empty"), Empty);
	Report->SetNumberField(TEXT("classified_source_data"), Classified);
	Report->SetNumberField(TEXT("classified_with_warnings"), WithWarnings);
	Report->SetNumberField(TEXT("unresolved_reference_banks"), UnresolvedBanks);
	Report->SetNumberField(TEXT("unclassified_banks"), UnclassifiedBanks);
	Report->SetNumberField(TEXT("failed"), Failed);
	Report->SetNumberField(TEXT("without_playable_source_clips"), WithoutPlayableClips);
	Report->SetNumberField(TEXT("parsed_references"), ParsedReferences);
	Report->SetNumberField(TEXT("unresolved_references"), UnresolvedReferences);
	Report->SetNumberField(TEXT("unique_parsed_lists"), ListSurveys.Num());
	Report->SetNumberField(TEXT("slot_count"), double(Slots));
	Report->SetNumberField(TEXT("null_slots"), double(NullSlots));
	Report->SetNumberField(TEXT("clips"), double(Clips));
	Report->SetNumberField(TEXT("trees"), double(Trees));
	Report->SetNumberField(TEXT("empty_actions"), double(EmptyActions));
	Report->SetNumberField(TEXT("unbound_actions"), double(Unbound));
	Report->SetNumberField(TEXT("unclassified"), double(Unclassified));
	Report->SetArrayField(TEXT("banks"), Rows);
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	const FString Directory = Acceptance / TEXT("motion-offline-2026-11-17");
	IFileManager::Get().MakeDirectory(*Directory, true);
	TestTrue(TEXT("Save classified source survey"), FFileHelper::SaveStringToFile(Json, *(Directory / TEXT("motbank-survey.json"))));
	AddInfo(FString::Printf(TEXT("MOTBANK: %d banks, %d parsed references, %lld slots: %lld bound clips, %lld trees, %lld empty actions, %lld unbound curves, %lld null, %lld unclassified"),
	    Readable,
	    ParsedReferences,
	    Slots,
	    Clips,
	    Trees,
	    EmptyActions,
	    Unbound,
	    NullSlots,
	    Unclassified));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotbankRealImportTest, "RE2UE.Motbank.RealImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotbankRealImportTest::RunTest(const FString&)
{
	const FString Acceptance = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance");
	FString Json;
	TSharedPtr<FJsonObject> Existing;
	if (!FFileHelper::LoadFileToString(Json, *(Acceptance / TEXT("motlist-2026-11-12/real-import-manifest.json"))) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Existing))
	{
		AddError(TEXT("Run Animation.RealImport first"));
		return false;
	}
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("MOTLIST_VERSION"), TEXT("1057")}, {TEXT("UVAR_VERSION"), TEXT("3")}, {TEXT("JMAP_VERSION"), TEXT("29")}};
	FRESourceBinding Binding;
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("appsystem/ch/ch220/motionbank/ch220000.motbank");
	Entry.Type = TEXT("motbank");
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Real bank prepares"), Prepared.Result.Outcome, EREItemOutcome::Validated))
	{
		return false;
	}
	TestEqual(TEXT("Actual bank has 18 references"), Prepared.MotionBank.Entries.Num(), 18);
	const int32 SourceClipCount = Prepared.Motions.Clips.Num();
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Motbank_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Request.AnimationSkeleton = Existing->GetStringField(TEXT("skeleton"));
	auto* Skeleton = LoadObject<USkeleton>(nullptr, *Request.AnimationSkeleton);
	if (!TestNotNull(TEXT("Use actual character skeleton"), Skeleton))
	{
		return false;
	}
	const auto ReferencePose = Skeleton->GetReferenceSkeleton().GetRefBonePose();
	for (auto& Clip : Prepared.Motions.Clips)
	{
		Clip.Bones.Empty();
		Clip.Tracks.Empty();
	}
	Prepared.bAnimationMetadataOnly = true;
	FREItemResult Result = Prepared.Result;
	TSet<FString> Completed;
	if (!TestTrue(TEXT("Import full actual bank through metadata reload"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		for (const auto& I : Result.Issues)
		{
			AddInfo(I.Code + TEXT(": ") + I.Message);
		}
		return false;
	}
	TestTrue(TEXT("Multiple referenced clips imported"), Result.Assets.Num() > 2);
	TestEqual(TEXT("Every compatible motion and source asset saved"), Result.Assets.Num(), Prepared.Motions.Clips.Num() + 1);
	TArray<TSharedPtr<FJsonValue>> Animations;
	UREMotionLibrarySource* SourceAsset = nullptr;
	for (const auto& Target : RE2UE::Targets(Prepared, Request))
	{
		if (Target.Class == UREMotionLibrarySource::StaticClass())
		{
			SourceAsset = Cast<UREMotionLibrarySource>(RE2UE::ExistingAsset(Target.Package));
			if (!TestNotNull(TEXT("Saved bank source asset"), SourceAsset))
			{
				return false;
			}
			TestEqual(TEXT("Source asset preserves source path"), SourceAsset->SourcePath, Prepared.Source);
			continue;
		}
		auto* Sequence = Cast<UAnimSequence>(RE2UE::ExistingAsset(Target.Package));
		if (!TestNotNull(TEXT("Saved actual bank animation"), Sequence))
		{
			return false;
		}
		TestEqual(TEXT("Original skeleton binding"), Sequence->GetSkeleton(), Skeleton);
		TestTrue(TEXT("Playback compression valid"), Sequence->IsCompressedDataValid());
		TestEqual(TEXT("Bank source metadata"), FString(Sequence->GetOutermost()->GetMetaData().GetValue(Sequence, TEXT("RE2UE.Motbank.Source"))), Prepared.Source);
		TestTrue(TEXT("Native source records actual MOTLIST"), Sequence->AssetImportData->GetFirstFilename().Contains(TEXT(".motlist.1057")));
		auto A = MakeShared<FJsonObject>();
		A->SetStringField(TEXT("object_path"), Sequence->GetPathName());
		A->SetNumberField(TEXT("keys"), Sequence->GetDataModel()->GetNumberOfKeys());
		A->SetNumberField(TEXT("tracks"), Sequence->GetDataModel()->GetNumBoneTracks());
		Animations.Add(MakeShared<FJsonValueObject>(A));
	}
	if (!TestNotNull(TEXT("Bank emits one source asset"), SourceAsset))
	{
		return false;
	}
	TSharedPtr<FJsonObject> SourceData;
	if (!TestTrue(TEXT("Source asset contains readable JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SourceAsset->LibraryJson), SourceData)))
	{
		return false;
	}
	TestEqual(TEXT("Source asset preserves every bank entry"), SourceData->GetArrayField(TEXT("entries")).Num(), Prepared.MotionBank.Entries.Num());
	TestEqual(TEXT("Source asset preserves all bound source slots before target skeleton filtering"), SourceData->GetArrayField(TEXT("boundClips")).Num(), SourceClipCount);
	TestEqual(TEXT("Source asset is separate from every playable clip"), Animations.Num(), Prepared.Motions.Clips.Num());
	const auto& SourceEntries = SourceData->GetArrayField(TEXT("entries"));
	for (int32 I = 0; I < FMath::Min(SourceEntries.Num(), Prepared.MotionBank.Entries.Num()); ++I)
	{
		const auto& Expected = Prepared.MotionBank.Entries[I];
		const auto Row = SourceEntries[I]->AsObject();
		TestEqual(TEXT("Source bank entry preserves referenced path"), Row->GetStringField(TEXT("path")), Expected.Path);
		TestEqual(TEXT("Source bank entry preserves exact identity bits"), Row->GetStringField(TEXT("identity")), FString::Printf(TEXT("%016llx"), Expected.Identity));
		TestEqual(TEXT("Source bank entry preserves exact mask bits"), Row->GetStringField(TEXT("typeMaskBits")), FString::Printf(TEXT("%016llx"), Expected.Attributes));
	}
	TestFalse(TEXT("Source asset does not execute runtime rules"), SourceData->GetBoolField(TEXT("runtimeEvaluated")));
	TestEqual(TEXT("Source asset records UVAR availability"), SourceData->HasField(TEXT("userVariables")), Prepared.MotionUserVariables.IsValid());
	TestEqual(TEXT("Source asset records JMAP availability"), SourceData->HasField(TEXT("jointMap")), Prepared.MotionJointMap.IsValid());
	TestEqual(TEXT("Source asset retains UVAR reference even when absent"), SourceData->GetStringField(TEXT("userVariablesPath")), Prepared.MotionBank.UserVariables);
	TestEqual(TEXT("Source asset retains JMAP reference even when absent"), SourceData->GetStringField(TEXT("jointMapPath")), Prepared.MotionBank.JointMap);
	if (Prepared.MotionUserVariables.IsValid())
	{
		TestEqual(TEXT("Source asset retains parsed UVAR variables"),
		    SourceData->GetObjectField(TEXT("userVariables"))->GetArrayField(TEXT("variables")).Num(),
		    Prepared.MotionUserVariables->GetArrayField(TEXT("variables")).Num());
	}
	if (Prepared.MotionJointMap.IsValid())
	{
		TestEqual(TEXT("Source asset retains parsed JMAP masks"),
		    SourceData->GetObjectField(TEXT("jointMap"))->GetArrayField(TEXT("mask_groups")).Num(),
		    Prepared.MotionJointMap->GetArrayField(TEXT("mask_groups")).Num());
	}
	for (int32 I = 0; I < ReferencePose.Num(); ++I)
	{
		TestTrue(TEXT("Import preserves original reference pose"), ReferencePose[I].Equals(Skeleton->GetReferenceSkeleton().GetRefBonePose()[I], 0.));
	}
	auto Manifest = MakeShared<FJsonObject>();
	Manifest->SetStringField(TEXT("mesh"), Existing->GetStringField(TEXT("mesh")));
	Manifest->SetStringField(TEXT("skeleton"), Request.AnimationSkeleton);
	Manifest->SetStringField(TEXT("bank_source"), Prepared.Source);
	Manifest->SetArrayField(TEXT("animations"), Animations);
	Manifest->SetStringField(TEXT("source_asset"), SourceAsset->GetPathName());
	Manifest->SetStringField(TEXT("source_json"), SourceAsset->LibraryJson);
	Manifest->SetNumberField(TEXT("bank_entries"), Prepared.MotionBank.Entries.Num());
	Manifest->SetBoolField(TEXT("user_variables_present"), Prepared.MotionUserVariables.IsValid());
	Manifest->SetBoolField(TEXT("joint_map_present"), Prepared.MotionJointMap.IsValid());
	Manifest->SetStringField(TEXT("user_variables_path"), Prepared.MotionBank.UserVariables);
	Manifest->SetStringField(TEXT("joint_map_path"), Prepared.MotionBank.JointMap);
	FJsonSerializer::Serialize(Manifest, TJsonWriterFactory<>::Create(&Json));
	TestTrue(TEXT("Save fresh-process manifest"), FFileHelper::SaveStringToFile(Json, *(Acceptance / TEXT("motbank-2026-11-13/real-import-manifest.json"))));
	AddInfo(FString::Printf(TEXT("Actual bank: %d saved compatible clips plus source asset, %d reported issues"), Animations.Num(), Result.Issues.Num()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotbankReloadTest, "RE2UE.MotbankReload.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotbankReloadTest::RunTest(const FString&)
{
	const FString Path = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motbank-2026-11-13/real-import-manifest.json");
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read saved bank manifest"), FFileHelper::LoadFileToString(Json, *Path)) ||
	    !TestTrue(TEXT("Parse saved bank manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest)))
	{
		return false;
	}
	auto* SourceAsset = LoadObject<UREMotionLibrarySource>(nullptr, *Manifest->GetStringField(TEXT("source_asset")));
	if (!TestNotNull(TEXT("Reload bank source asset in fresh process"), SourceAsset))
	{
		return false;
	}
	TestEqual(TEXT("Reload preserves bank source path"), SourceAsset->SourcePath, Manifest->GetStringField(TEXT("bank_source")));
	TestEqual(TEXT("Reload preserves complete source JSON"), SourceAsset->LibraryJson, Manifest->GetStringField(TEXT("source_json")));
	TSharedPtr<FJsonObject> SourceData;
	if (!TestTrue(TEXT("Reloaded source JSON is readable"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SourceAsset->LibraryJson), SourceData)))
	{
		return false;
	}
	TestEqual(TEXT("Reload retains every bank entry"), SourceData->GetArrayField(TEXT("entries")).Num(), int32(Manifest->GetNumberField(TEXT("bank_entries"))));
	TestEqual(TEXT("Reload retains UVAR availability"), SourceData->HasField(TEXT("userVariables")), Manifest->GetBoolField(TEXT("user_variables_present")));
	TestEqual(TEXT("Reload retains JMAP availability"), SourceData->HasField(TEXT("jointMap")), Manifest->GetBoolField(TEXT("joint_map_present")));
	TestEqual(TEXT("Reload retains UVAR source reference"), SourceData->GetStringField(TEXT("userVariablesPath")), Manifest->GetStringField(TEXT("user_variables_path")));
	TestEqual(TEXT("Reload retains JMAP source reference"), SourceData->GetStringField(TEXT("jointMapPath")), Manifest->GetStringField(TEXT("joint_map_path")));
	TestFalse(TEXT("Reload does not mark source rules evaluated"), SourceData->GetBoolField(TEXT("runtimeEvaluated")));
	for (const auto& Value : Manifest->GetArrayField(TEXT("animations")))
	{
		const auto& A = Value->AsObject();
		auto* Sequence = LoadObject<UAnimSequence>(nullptr, *A->GetStringField(TEXT("object_path")));
		if (!TestNotNull(TEXT("Reload bank animation"), Sequence))
		{
			return false;
		}
		Sequence->WaitOnExistingCompression();
		TestTrue(TEXT("Reload retains valid compressed playback"), Sequence->IsCompressedDataValid());
		TestEqual(TEXT("Reload retains keys"), Sequence->GetDataModel()->GetNumberOfKeys(), int32(A->GetNumberField(TEXT("keys"))));
		TestEqual(TEXT("Reload retains tracks"), Sequence->GetDataModel()->GetNumBoneTracks(), int32(A->GetNumberField(TEXT("tracks"))));
		TestEqual(TEXT("Reload retains target skeleton"), Sequence->GetSkeleton()->GetPathName(), Manifest->GetStringField(TEXT("skeleton")));
		TestEqual(
		    TEXT("Reload retains bank provenance"), FString(Sequence->GetOutermost()->GetMetaData().GetValue(Sequence, TEXT("RE2UE.Motbank.Source"))), Manifest->GetStringField(TEXT("bank_source")));
	}
	return true;
}
