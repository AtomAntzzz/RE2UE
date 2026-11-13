#include "Operations/REValidation.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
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
	REMotbankTest::Put<uint32>(Bytes, 0, 3);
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
	TestEqual(TEXT("Repeated references have distinct asset names"), Packages.Num(), 4);
	TestEqual(TEXT("Repeated references have distinct source identities"), Identities.Num(), 4);
	FFileHelper::SaveArrayToFile(REMotbankTest::Bank({TEXT("absent.motlist")}), *(Binding.Root / TEXT("natives/stm/test.motbank.4")));
	TestEqual(TEXT("No readable motions fails"), RE2UE::Prepare(Library, Entry, Binding, false).Result.Outcome, EREItemOutcome::Failed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotbankSurveyTest, "RE2UE.Motbank.Survey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotbankSurveyTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	const FString Directory = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motbank-2026-11-13");
	FString Json, Error;
	TArray<TSharedPtr<FJsonValue>> Oracle;
	if (!TestTrue(TEXT("Load independently decoded oracle"), FFileHelper::LoadFileToString(Json, *(Directory / TEXT("oracle.json")))) ||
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
	int32 Readable = 0, Empty = 0, Full = 0, Partial = 0, Failed = 0, Clips = 0, References = 0;
	TArray<TSharedPtr<FJsonValue>> Rows;
	for (const auto& Value : Oracle)
	{
		const auto& O = Value->AsObject();
		FString Source = O->GetStringField(TEXT("source"));
		FPaths::NormalizeFilename(Source);
		TArray<uint8> Bytes;
		FREMotionBank Bank;
		if (!FFileHelper::LoadFileToArray(Bytes, *Source) || !RE2UE::ReadMotbank(Bytes, Source, Bank, Error))
		{
			AddError(Error);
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
		Clips += Prepared.Motions.Clips.Num();
		const bool bOtherIssue = Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code != TEXT("MotbankRuntimeSemantics"); });
		FString State;
		if (Bank.Entries.IsEmpty())
		{
			++Empty;
			State = TEXT("empty");
		}
		else if (Prepared.Result.Outcome != EREItemOutcome::Validated)
		{
			++Failed;
			State = TEXT("no_supported_clips");
		}
		else if (bOtherIssue)
		{
			++Partial;
			State = TEXT("partial");
		}
		else
		{
			++Full;
			State = TEXT("all_clips_readable");
		}
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("source"), Entry.Path);
		Row->SetStringField(TEXT("state"), State);
		Row->SetNumberField(TEXT("clips"), Prepared.Motions.Clips.Num());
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
	auto Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("readable"), Readable);
	Report->SetNumberField(TEXT("empty"), Empty);
	Report->SetNumberField(TEXT("all_clips_readable"), Full);
	Report->SetNumberField(TEXT("partial"), Partial);
	Report->SetNumberField(TEXT("failed"), Failed);
	Report->SetNumberField(TEXT("clips"), Clips);
	Report->SetArrayField(TEXT("banks"), Rows);
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	TestTrue(TEXT("Save survey"), FFileHelper::SaveStringToFile(Json, *(Directory / TEXT("native-survey.json"))));
	AddInfo(FString::Printf(TEXT("MOTBANK: %d readable; %d all clips readable, %d partial, %d no clips, %d empty; %d clips"), Readable, Full, Partial, Failed, Empty, Clips));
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
	TestEqual(TEXT("Every compatible motion saved"), Result.Assets.Num(), Prepared.Motions.Clips.Num());
	TArray<TSharedPtr<FJsonValue>> Animations;
	for (const auto& Target : RE2UE::Targets(Prepared, Request))
	{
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
	for (int32 I = 0; I < ReferencePose.Num(); ++I)
	{
		TestTrue(TEXT("Import preserves original reference pose"), ReferencePose[I].Equals(Skeleton->GetReferenceSkeleton().GetRefBonePose()[I], 0.));
	}
	auto Manifest = MakeShared<FJsonObject>();
	Manifest->SetStringField(TEXT("mesh"), Existing->GetStringField(TEXT("mesh")));
	Manifest->SetStringField(TEXT("skeleton"), Request.AnimationSkeleton);
	Manifest->SetStringField(TEXT("bank_source"), Prepared.Source);
	Manifest->SetArrayField(TEXT("animations"), Animations);
	FJsonSerializer::Serialize(Manifest, TJsonWriterFactory<>::Create(&Json));
	TestTrue(TEXT("Save fresh-process manifest"), FFileHelper::SaveStringToFile(Json, *(Acceptance / TEXT("motbank-2026-11-13/real-import-manifest.json"))));
	AddInfo(FString::Printf(TEXT("Actual bank: %d saved compatible clips, %d reported issues"), Result.Assets.Num(), Result.Issues.Num()));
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
