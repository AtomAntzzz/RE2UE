#include "Formats/REMotbankReader.h"
#include "Import/REAssetBuilder.h"
#include "RE2UESubsystem.h"
#include "REMotionLibrarySource.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/Skeleton.h"
#include "Editor.h"
#include "AssetCompilingManager.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonSerializer.h"

namespace
{
bool LoadMotionEvidence(const FString& Path, TArray<TSharedPtr<FJsonValue>>& Rows)
{
	FString Text;
	return FFileHelper::LoadFileToString(Text, *Path) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rows);
}

TSharedRef<FJsonObject> MotionSnapshot(FAutomationTestBase& Test, UObject* Asset)
{
	auto Row = MakeShared<FJsonObject>();
	Row->SetStringField(TEXT("path"), Asset->GetPathName());
	Row->SetStringField(TEXT("class"), Asset->GetClass()->GetName());
	if (auto* Sequence = Cast<UAnimSequence>(Asset))
	{
		FAssetCompilingManager::Get().FinishCompilationForObjects({Sequence});
		const auto* Model = Sequence->GetDataModel();
		const int32 Frames = Model->GetNumberOfKeys();
		Row->SetNumberField(TEXT("keys"), Frames);
		Row->SetNumberField(TEXT("seconds"), Sequence->GetPlayLength());
		Row->SetStringField(TEXT("skeleton"), Sequence->GetSkeleton()->GetPathName());
		TArray<FName> Names;
		Model->GetBoneTrackNames(Names);
		auto Tracks = MakeShared<FJsonObject>();
		for (FName Name : Names)
		{
			FSHA1 Sha;
			bool bFinite = true;
			for (int32 I = 0; I < Frames; ++I)
			{
				const auto Key = Model->GetBoneTrackTransform(Name, FFrameNumber(I));
				bFinite &= !Key.ContainsNaN();
				const auto P = Key.GetTranslation(), S = Key.GetScale3D();
				const auto Q = Key.GetRotation();
				const double Values[] = {P.X, P.Y, P.Z, Q.X, Q.Y, Q.Z, Q.W, S.X, S.Y, S.Z};
				Sha.Update(reinterpret_cast<const uint8*>(Values), sizeof(Values));
			}
			const int32 Bone = Sequence->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(Name);
			if (Test.TestTrue(Name.ToString(), Bone != INDEX_NONE))
			{
				for (double Fraction : {0.0, 0.5, 1.0})
				{
					FTransform Pose;
					FAnimExtractContext Context(Fraction * Sequence->GetPlayLength(), false);
					Sequence->GetBoneTransform(Pose, FSkeletonPoseBoneIndex(Bone), Context, false);
					bFinite &= !Pose.ContainsNaN() && Pose.GetRotation().IsNormalized();
				}
			}
			Test.TestTrue(Name.ToString() + TEXT(" finite raw and playback transforms"), bFinite);
			Sha.Final();
			FSHAHash Hash;
			Sha.GetHash(Hash.Hash);
			Tracks->SetStringField(Name.ToString(), Hash.ToString());
		}
		Row->SetObjectField(TEXT("tracks"), Tracks);
	}
	if (auto* Source = Cast<UREMotionLibrarySource>(Asset))
	{
		FTCHARToUTF8 Bytes(*Source->LibraryJson);
		Row->SetStringField(TEXT("jsonSha1"), FSHA1::HashBuffer(Bytes.Get(), Bytes.Length()).ToString());
	}
	return Row;
}

class FRE9MotionImportCommand : public IAutomationLatentCommand
{
public:
	FAutomationTestBase& Test;
	TArray<TSharedPtr<FJsonValue>> Jobs, Results;
	int32 Index = 0;
	FString Task, Manifest, Skeleton;

	FRE9MotionImportCommand(FAutomationTestBase& InTest, const FString& InManifest, TArray<TSharedPtr<FJsonValue>> InJobs)
		: Test(InTest), Jobs(MoveTemp(InJobs)), Manifest(InManifest) {}

	bool Update() override
	{
		auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
		const auto Job = Jobs[Index]->AsObject();
		const FString Path = Job->GetStringField(TEXT("path"));
		if (Task.IsEmpty())
		{
			FREOperationRequest Request;
			Request.BindingId = Request.LibraryId = TEXT("RE9MotionAcceptance");
			Request.Mode = EREImportMode::Flat;
			Request.FlatTarget = TEXT("/Game/RE9Acceptance/Motion") / Job->GetStringField(TEXT("role"));
			Request.AssetKeys.Add(Path);
			for (const auto& Key : Job->GetArrayField(TEXT("exclude"))) Request.AnimationOptions.ExcludedClips.Add(Key->AsString());
			Request.bReplaceExisting = Request.bRecheck = true;
			if (Job->TryGetBoolField(TEXT("replace"), Request.bReplaceExisting))
				Request.FlatTarget += FString::Printf(TEXT("_%u"), FPlatformProcess::GetCurrentProcessId());
			Request.MeshOptions.bImportMaterials = false;
			if (Job->GetBoolField(TEXT("bind"))) Request.AnimationSkeleton = Skeleton;
			Task = Service->StartImport(Request);
			return false;
		}
		const auto Result = Service->GetTask(Task);
		if (Result.State == ERETaskState::Preparing || Result.State == ERETaskState::Running) return false;
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("source"), Path);
		Row->SetNumberField(TEXT("pid"), FPlatformProcess::GetCurrentProcessId());
		TArray<TSharedPtr<FJsonValue>> Assets;
		if (Test.TestEqual(Path + Result.Message, Result.Items.Num(), 1))
		{
			const auto& Item = Result.Items[0];
			FString Issues;
			for (const auto& Issue : Item.Issues) Issues += Issue.Code + TEXT(" ") + Issue.Message + TEXT("\n");
			Row->SetStringField(TEXT("issues"), Issues);
			Test.TestTrue(Path + Issues, Item.Outcome == EREItemOutcome::Imported && !Item.Assets.IsEmpty());
			int32 Clips = 0, Sources = 0;
			for (const auto& AssetPath : Item.Assets)
			{
				auto* Asset = RE2UE::ExistingAsset(AssetPath);
				if (!Test.TestNotNull(AssetPath, Asset)) continue;
				if (auto* Mesh = Cast<USkeletalMesh>(Asset)) Skeleton = Mesh->GetSkeleton()->GetPathName();
				Clips += Asset->IsA<UAnimSequence>();
				Sources += Asset->IsA<UREMotionLibrarySource>();
				Assets.Add(MakeShared<FJsonValueObject>(MotionSnapshot(Test, Asset)));
			}
			Test.TestTrue(Path + TEXT(" expected animations and source assets"),
			    Clips >= Job->GetNumberField(TEXT("minClips")) && Sources >= Job->GetNumberField(TEXT("minSources")));
		}
		Row->SetArrayField(TEXT("assets"), Assets);
		Results.Add(MakeShared<FJsonValueObject>(Row));
		FString Json;
		FJsonSerializer::Serialize(Results, TJsonWriterFactory<>::Create(&Json));
		Test.TestTrue(TEXT("Write import report"), FFileHelper::SaveStringToFile(Json, *(Manifest + TEXT(".import.json"))));
		Task.Reset();
		if (++Index < Jobs.Num()) return false;
		GConfig->FindConfigFile(FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Bindings.ini"))->Remove(TEXT("RE9MotionAcceptance"));
		return true;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9MotionServiceTest, "RE2UE.RE9.Motion.Import", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9MotionServiceTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_MOTION_JOBS"));
	TArray<TSharedPtr<FJsonValue>> Jobs;
	if (!TestTrue(TEXT("Real RE9 import jobs"), LoadMotionEvidence(Manifest, Jobs) && !Jobs.IsEmpty())) return false;
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("RE9MotionAcceptance");
	Library->Game = TEXT("RE9");
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("250925211")}, {TEXT("MOTLIST_VERSION"), TEXT("1047")}, {TEXT("MOT_VERSION"), TEXT("983")},
	    {TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("JMAP_VERSION"), TEXT("28")}, {TEXT("UVAR_VERSION"), TEXT("3")}};
	for (const auto& Job : Jobs)
	{
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Key = Entry->Path = Job->AsObject()->GetStringField(TEXT("path"));
		Entry->Type = FPaths::GetExtension(Entry->Path);
		Library->Entries.Add(Entry);
		Library->ByKey.Add(Entry->Key, Entry);
	}
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	Service->RegisterLibrary(Library);
	auto Binding = MakeShared<FJsonObject>();
	Binding->SetStringField(TEXT("libraryId"), Library->Id);
	Binding->SetStringField(TEXT("game"), Library->Game);
	Binding->SetStringField(TEXT("platform"), TEXT("stm"));
	Binding->SetStringField(TEXT("root"), FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SOURCE")));
	FString Json;
	FJsonSerializer::Serialize(Binding, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
	// This process-local binding exercises the service without changing the user's installed library.
	auto* Config = GConfig->FindConfigFile(FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Bindings.ini"));
	if (!TestNotNull(TEXT("Machine binding configuration"), Config)) return false;
	Config->SetString(*Library->Id, TEXT("Binding"), *Json);
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FRE9MotionImportCommand>(*this, Manifest, MoveTemp(Jobs)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9MotionReloadTest, "RE2UE.RE9.Motion.Reload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9MotionReloadTest::RunTest(const FString&)
{
	TArray<TSharedPtr<FJsonValue>> Rows;
	const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_MOTION_JOBS")) + TEXT(".import.json");
	if (!TestTrue(TEXT("Saved motion snapshots"), LoadMotionEvidence(Path, Rows) && !Rows.IsEmpty())) return false;
	for (const auto& Row : Rows)
	{
		TestTrue(TEXT("Separate editor process"), Row->AsObject()->GetNumberField(TEXT("pid")) != FPlatformProcess::GetCurrentProcessId());
		for (const auto& Value : Row->AsObject()->GetArrayField(TEXT("assets")))
		{
			const FString AssetPath = Value->AsObject()->GetStringField(TEXT("path"));
			auto* Asset = LoadObject<UObject>(nullptr, *AssetPath);
			if (TestNotNull(AssetPath, Asset))
				TestTrue(AssetPath, FJsonValue::CompareEqual(*Value, FJsonValueObject(MotionSnapshot(*this, Asset))));
		}
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9BankFieldsTest, "RE2UE.RE9.Motion.BankFields", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9BankFieldsTest::RunTest(const FString&)
{
	TArray<TSharedPtr<FJsonValue>> Rows;
	if (!TestTrue(TEXT("Independent bank fields"), LoadMotionEvidence(FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_BANKS")), Rows))) return false;
	TestEqual(TEXT("Build 23634047 known banks"), Rows.Num(), 1191);
	for (const auto& Row : Rows)
	{
		const auto E = Row->AsObject();
		const FString Source = E->GetStringField(TEXT("source"));
		TArray<uint8> Bytes;
		FString Error;
		FREMotionBank Bank;
		if (!TestTrue(Source, FFileHelper::LoadFileToArray(Bytes, *Source) && RE2UE::ReadMotbank(Bytes, Source, Bank, Error)))
		{
			AddInfo(Error);
			continue;
		}
		const auto& Refs = E->GetArrayField(TEXT("refs"));
		TestEqual(Source, Bank.Version, 4u);
		TestEqual(Source, Bank.RawUserVariables, E->GetStringField(TEXT("uvar")));
		TestEqual(Source, Bank.RawJointMap, E->GetStringField(TEXT("jmap")));
		if (!TestEqual(Source, Bank.Entries.Num(), Refs.Num())) continue;
		for (int32 I = 0; I < Refs.Num(); ++I)
		{
			const auto Ref = Refs[I]->AsObject();
			const auto& Entry = Bank.Entries[I];
			const FString Raw = Ref->GetStringField(TEXT("path"));
			FString Lookup = Raw.ToLower();
			Lookup.RemoveFromStart(TEXT("@"));
			TestEqual(Source, Entry.RawPath, Raw);
			TestEqual(Source, Entry.Path, Lookup);
			TestEqual(Source, LexToString(Entry.Identity), Ref->GetStringField(TEXT("bank_id")));
			TestEqual(Source, LexToString(Entry.Attributes), Ref->GetStringField(TEXT("flags")));
		}
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9BankMissingListsTest, "RE2UE.RE9.Motion.MissingLists", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9BankMissingListsTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Game = Library.Id = TEXT("RE9");
	Library.Versions = {{TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("MOTLIST_VERSION"), TEXT("1047")}, {TEXT("UVAR_VERSION"), TEXT("3")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_MISSING_ROOT"));
	Binding.Platform = TEXT("stm");
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("animation/ch/ch51/ch5120/ch5120_10_00/motionbank/ch5120_10.motbank");
	Entry.Type = TEXT("motbank");
	const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Original bank remains readable"), Prepared.MotionBank.Entries.Num(), 2);
	TestTrue(TEXT("Neither reference is available"), Prepared.MotionBankSources.IsEmpty());
	TestEqual(TEXT("Reject bank with all lists missing"), Prepared.Result.Outcome, EREItemOutcome::Failed);
	return TestTrue(TEXT("Report unavailable clips"), Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("NoAnimationClips"); }));
}
