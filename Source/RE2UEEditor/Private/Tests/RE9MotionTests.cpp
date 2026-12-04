#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetCompilingManager.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Editor.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Formats/REMotbankReader.h"
#include "Formats/REMotfsmReader.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "ImageUtils.h"
#include "Import/REAssetBuilder.h"
#include "InputKeyEventArgs.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "RE2UESubsystem.h"
#include "Operations/REValidation.h"
#include "REMotionFsmSource.h"
#include "REMotionLibrarySource.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"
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
	if (auto* Source = Cast<UREMotionFsmSource>(Asset))
	{
		FTCHARToUTF8 Bytes(*Source->GraphJson);
		Row->SetStringField(TEXT("graphSha1"), FSHA1::HashBuffer(Bytes.Get(), Bytes.Length()).ToString());
		Row->SetStringField(TEXT("sourcePath"), Source->SourcePath);
	}
	return Row;
}

class FRE9MotionImportCommand : public IAutomationLatentCommand
{
public:
	FAutomationTestBase& Test;
	TArray<TSharedPtr<FJsonValue>> Jobs, Results;
	int32 Index = 0;
	FString Task, Manifest, Skeleton, MeshPath;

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
			Job->TryGetBoolField(TEXT("materials"), Request.MeshOptions.bImportMaterials);
			Job->TryGetStringField(TEXT("mdf"), Request.MeshOptions.ExplicitMdfPath);
			bool bPlayer = false;
			if (Job->TryGetBoolField(TEXT("player"), bPlayer) && bPlayer)
			{
				Request.LocomotionTargetMesh = MeshPath;
				Request.AnimationOptions.MotbankImportMode = EREMotbankImportMode::LocomotionSetup;
			}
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
				if (auto* Mesh = Cast<USkeletalMesh>(Asset))
				{
					Skeleton = Mesh->GetSkeleton()->GetPathName();
					MeshPath = Mesh->GetPathName();
				}
				Clips += Asset->IsA<UAnimSequence>();
				Sources += Asset->IsA<UREMotionLibrarySource>() || Asset->IsA<UREMotionFsmSource>();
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
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("250925211")},
	    {TEXT("MOTLIST_VERSION"), TEXT("1047")},
	    {TEXT("MOT_VERSION"), TEXT("983")},
	    {TEXT("MOTBANK_VERSION"), TEXT("4")},
	    {TEXT("JMAP_VERSION"), TEXT("28")},
	    {TEXT("UVAR_VERSION"), TEXT("3")},
	    {TEXT("MDF2_VERSION"), TEXT("51")},
	    {TEXT("TEX_VERSION"), TEXT("250813143")},
	    {TEXT("USER_VERSION"), TEXT("3")},
	    {TEXT("MOTFSM2_VERSION"), TEXT("45")},
	    {TEXT("FSMV2_VERSION"), TEXT("42")},
	    {TEXT("MABA_VERSION"), TEXT("4")}};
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
	const bool bRequireSeparateProcess = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_REQUIRE_SEPARATE_PID")) == TEXT("1");
	for (const auto& Row : Rows)
	{
		if (bRequireSeparateProcess) TestTrue(TEXT("Separate editor process"), Row->AsObject()->GetNumberField(TEXT("pid")) != FPlatformProcess::GetCurrentProcessId());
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9InvalidOptionalUserTest, "RE2UE.RE9.FSM.InvalidOptionalUser", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9InvalidOptionalUserTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("RE9");
	Library.Versions = {{TEXT("FSMV2_VERSION"), TEXT("42")}, {TEXT("USER_VERSION"), TEXT("3")}};
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Library.Id;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/InvalidOptionalUser"));
	FREAssetEntry Entry;
	Entry.Type = TEXT("fsmv2");
	Entry.Key = Entry.Path = TEXT("animation/ch/ch70/ch7000/grapple/ch7000g1000/ch7000g1000.fsmv2");
	const FString Camera = TEXT("gameassets/camera/userdata/playerfpscamera/consttarget");
	const FString Good = Camera / TEXT("fpsgrappleconsttargetcamerarequestuserdata.user");
	const FString Bad = Camera / TEXT("ch7000g1000end_consttargetcamerarequestuserdata_fps.user");
	const FString Native = Binding.Root / TEXT("natives/stm");
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SOURCE")) / TEXT("natives/stm");
	for (const FString& Path : {Entry.Path + TEXT(".42"), Good + TEXT(".3")})
	{
		if (!TestEqual(Path, IFileManager::Get().Copy(*(Native / Path), *(Source / Path)), uint32(COPY_OK))) return false;
	}
	const FString Damaged = Native / (Bad + TEXT(".3"));
	TArray<uint8> InvalidHeader;
	InvalidHeader.SetNumZeroed(48);
	if (!TestTrue(Damaged, FFileHelper::SaveArrayToFile(InvalidHeader, *Damaged))) return false;
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Optional USER permits validation"), Prepared.Result.Outcome, EREItemOutcome::Validated) ||
	    !TestTrue(TEXT("Main graph retained"), Prepared.MotionFsm.Metadata.IsValid() && !Prepared.MotionFsm.Nodes.IsEmpty())) return false;
	const auto Users = Prepared.MotionFsm.Metadata->GetObjectField(TEXT("externalUserdata"));
	TestTrue(TEXT("Other USER snapshot retained"), Users->HasField(Good));
	TestFalse(TEXT("Damaged USER snapshot skipped"), Users->HasField(Bad));
	TestTrue(TEXT("Optional dependency records parser failure"), Prepared.Result.Dependencies.ContainsByPredicate([&](const auto& Dep)
	{
		return Dep.Path == Damaged && !Dep.bRequired && !Dep.bAvailable && Dep.Reason.Contains(TEXT("invalid USER3 header"));
	}));
	return TestTrue(TEXT("Issue identifies damaged USER and parser error"), Prepared.Result.Issues.ContainsByPredicate([&](const FREIssue& Issue)
	{
		return Issue.Code == TEXT("InvalidFsmUser") && Issue.Path == Damaged && Issue.Message.Contains(TEXT("invalid USER3 header"));
	}));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9FsmCorpusTest, "RE2UE.RE9.FSM.Corpus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9FsmCorpusTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_FSM_MANIFEST"));
	FString Json;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Read RE9 graph manifest"), FFileHelper::LoadFileToString(Json, *Manifest) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Input)))
	{
		return false;
	}

	int32 Motion = 0, Behavior = 0, Rejected = 0;
	for (const auto& Value : Input->GetArrayField(TEXT("files")))
	{
		const auto Row = Value->AsObject();
		const FString Path = Row->GetStringField(TEXT("path"));
		TArray<uint8> Bytes;
		if (!TestTrue(Path, FFileHelper::LoadFileToArray(Bytes, *Path)))
		{
			continue;
		}
		FREMotionFsm Graph;
		FString Error, Output;
		const bool bMotion = Row->GetStringField(TEXT("type")) == TEXT("motfsm2");
		const bool bRead = bMotion ? RE2UE::ReadMotfsm(Bytes, Path, Graph, Error, TEXT("RE9")) : RE2UE::ReadFsmv2(Bytes, Path, 42, TEXT("RE9"), Graph, Error);
		if (Row->TryGetStringField(TEXT("reject"), Output))
		{
			TestTrue(Path, !bRead && Error.Contains(Output) && !Graph.Metadata.IsValid());
			++Rejected;
			continue;
		}
		if (!TestTrue(Path + Error, bRead))
		{
			continue;
		}
		TestEqual(Path, Graph.Nodes.Num(), int32(Row->GetNumberField(TEXT("nodes"))));
		if (bMotion)
		{
			++Motion;
		}
		else
		{
			++Behavior;
		}
		FString Snapshot;
		FJsonSerializer::Serialize(Graph.Metadata.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Snapshot));
		TestTrue(Path, FFileHelper::SaveStringToFile(Snapshot, *Row->GetStringField(TEXT("snapshot")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	}
	TestEqual(TEXT("MOTFSM2.45"), Motion, 178);
	TestEqual(TEXT("FSMV2.42"), Behavior, 1279);
	TestEqual(TEXT("Unknown CRC fixture"), Rejected, 1);
	const auto& Users = Input->GetArrayField(TEXT("externalUsers"));
	TestEqual(TEXT("Unique referenced USER3 files"), Users.Num(), 152);
	for (const auto& Value : Users)
	{
		const auto Row = Value->AsObject();
		const FString Source = Row->GetStringField(TEXT("path"));
		TArray<uint8> Bytes;
		TArray<FString> Paths;
		TSharedPtr<FJsonObject> User;
		FString Error, Snapshot;
		if (!TestTrue(Source, FFileHelper::LoadFileToArray(Bytes, *Source)))
		{
			continue;
		}
		const bool bRead = RE2UE::ReadRe9FsmUser(Bytes, Source, User, Paths, Error);
		if (!TestTrue(Source + Error, bRead))
		{
			continue;
		}
		FJsonSerializer::Serialize(User.ToSharedRef(), TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Snapshot));
		TestTrue(Source, FFileHelper::SaveStringToFile(Snapshot, *Row->GetStringField(TEXT("snapshot")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	}
	return !HasAnyErrors();
}

class FRE9PlayerInputCommand : public IAutomationLatentCommand
{
public:
	explicit FRE9PlayerInputCommand(FAutomationTestBase& InTest) : Test(InTest) {}

	bool Update() override
	{
		UWorld* World = GEditor->PlayWorld;
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		ACharacter* Pawn = Controller ? Controller->GetCharacter() : nullptr;
		if (FPlatformTime::Seconds() - Started > 180)
		{
			Test.AddError(TEXT("Timed out driving the saved RE9 level"));
			return true;
		}
		if (!Pawn || !World->HasBegunPlay())
		{
			return false;
		}
		auto* Movement = Pawn->GetCharacterMovement();
		if (Phase == 0 && !Movement->IsMovingOnGround())
		{
			return false;
		}
		if (!Test.TestTrue(TEXT("Placed RE9 player"), Pawn->GetClass()->GetPathName().StartsWith(TEXT("/Game/RE9Acceptance/"))))
		{
			return true;
		}
		auto* Anim = Pawn->GetMesh()->GetAnimInstance();
		const int32 Machine = Anim->GetStateMachineIndex(TEXT("Locomotion"));
		auto* Weapon = FindFProperty<FBoolProperty>(Anim->GetClass(), TEXT("WeaponMode"));
		if (!Weapon || Machine == INDEX_NONE)
		{
			Test.AddError(TEXT("Missing locomotion state machine or weapon flag"));
			return true;
		}
		if (Phase == 11 || Phase == 13)
		{
			Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX, IE_Axis, Phase == 11 ? -4.f : 4.f, 1));
		}
		const auto Position = Pawn->GetActorLocation();
		const auto State = Anim->GetCurrentStateName(Machine);
		States.Add(State);
		auto Key = [&](FKey Name, bool Down) { Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Name, Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f)); };
		const FString Dir = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_PLAYER_EVIDENCE"));
		if (Phase == 0)
		{
			Origin = Position;
			NextTime = World->GetTimeSeconds() + 1.f;
			Phase = 1;
		}
		if (Phase == 8)
		{
			Peak = FMath::Max(Peak, Position.Z - Origin.Z);
		}
		if ((Phase == 11 && !States.Contains(TEXT("TurnLeft"))) || (Phase == 12 && State != TEXT("Idle")) || (Phase == 13 && !States.Contains(TEXT("TurnRight"))) || World->GetTimeSeconds() < NextTime)
		{
			return false;
		}
		auto Row = MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("phase"), Phase);
		Row->SetStringField(TEXT("state"), State.ToString());
		Row->SetStringField(TEXT("position"), Position.ToString());
		Row->SetNumberField(TEXT("speed"), Movement->Velocity.Size2D());
		Row->SetBoolField(TEXT("grounded"), Movement->IsMovingOnGround());
		Row->SetBoolField(TEXT("weapon"), Weapon->GetPropertyValue_InContainer(Anim));
		Rows.Add(MakeShared<FJsonValueObject>(Row));
		switch (Phase)
		{
		case 1:
			Key(EKeys::LeftControl, true);
			Key(EKeys::W, true);
			break;
		case 2:
			Test.TestTrue(TEXT("Ctrl-W walk"), FMath::IsNearlyEqual(Movement->Velocity.Size2D(), 150., 5.));
			Key(EKeys::LeftControl, false);
			break;
		case 3:
			Test.TestTrue(TEXT("W run"), FMath::IsNearlyEqual(Movement->Velocity.Size2D(), 350., 5.));
			Key(EKeys::LeftShift, true);
			break;
		case 4:
			Capture(World, Position, Dir / TEXT("run.png"));
			Test.TestTrue(TEXT("Shift-W sprint"), Movement->Velocity.Size2D() > 500.);
			Key(EKeys::LeftShift, false);
			Key(EKeys::W, false);
			Key(EKeys::D, true);
			break;
		case 5:
			Test.TestTrue(TEXT("Strafe"), Movement->Velocity.Y > 100.);
			Key(EKeys::D, false);
			break;
		case 6:
			Test.TestTrue(TEXT("Stop"), Movement->Velocity.IsNearlyZero());
			Key(EKeys::Q, true);
			break;
		case 7:
			Test.TestTrue(TEXT("Weapon stance"), Weapon->GetPropertyValue_InContainer(Anim));
			Capture(World, Position, Dir / TEXT("stance.png"));
			Key(EKeys::Q, false);
			Key(EKeys::SpaceBar, true);
			break;
		case 8:
			Test.TestTrue(TEXT("Jump arc"), Peak > 30.);
			Key(EKeys::SpaceBar, false);
			break;
		case 9:
			Test.TestTrue(TEXT("Gravity and ground collision"), Movement->IsMovingOnGround() && FMath::Abs(Position.Z - Origin.Z) < 5.);
			Key(EKeys::Q, true);
			break;
		case 10:
			Test.TestFalse(TEXT("Released stance"), Weapon->GetPropertyValue_InContainer(Anim));
			break;
		case 11:
			break;
		case 12:
			break;
		case 13:
			for (const TCHAR* Required : {TEXT("TurnLeft"), TEXT("TurnRight"), TEXT("Idle"), TEXT("Start"), TEXT("Move"), TEXT("Stop"), TEXT("Jump"), TEXT("Fall"), TEXT("Land")})
			{
				Test.TestTrue(Required, States.Contains(FName(Required)));
			}
			auto Report = MakeShared<FJsonObject>();
			Report->SetArrayField(TEXT("phases"), Rows);
            TArray<TSharedPtr<FJsonValue>> Observed;
            for (const FName Name : States) Observed.Add(MakeShared<FJsonValueString>(Name.ToString()));
            Report->SetArrayField(TEXT("observedStates"), Observed);
			Report->SetNumberField(TEXT("jumpHeightCm"), Peak);
			Report->SetNumberField(TEXT("pid"), FPlatformProcess::GetCurrentProcessId());
			FString Json;
			FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
			Test.TestTrue(TEXT("Write PIE evidence"), FFileHelper::SaveStringToFile(Json, *(Dir / TEXT("pie.json"))));
			return true;
		}
		++Phase;
		NextTime = World->GetTimeSeconds() + 1.2f;
		return false;
	}

private:
	FAutomationTestBase& Test;
	void Capture(UWorld* World, FVector Position, const FString& Path)
	{
		const FVector Eye = Position + FVector(270., 130., 35.);
		ASceneCapture2D* Camera = World->SpawnActor<ASceneCapture2D>(Eye, (Position - Eye).Rotation());
		auto* Target = NewObject<UTextureRenderTarget2D>(Camera);
		Target->InitCustomFormat(880, 880, PF_B8G8R8A8, false);
		auto* CaptureComponent = Camera->GetCaptureComponent2D();
		CaptureComponent->FOVAngle = 43.f;
		CaptureComponent->TextureTarget = Target;
		CaptureComponent->CaptureSource = SCS_FinalColorLDR;
		CaptureComponent->CaptureScene();
		FImage Image;
		Test.TestTrue(Path, FImageUtils::GetRenderTargetImage(Target, Image) && FImageUtils::SaveImageByExtension(*Path, Image));
		Camera->Destroy();
	}
	const double Started = FPlatformTime::Seconds();
	int32 Phase = 0;
	double NextTime = 0, Peak = 0;
	FVector Origin;
	TSet<FName> States;
	TArray<TSharedPtr<FJsonValue>> Rows;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9PlayerLevelTest, "RE2UE.RE9.FSM.SavedPlayer", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9PlayerLevelTest::RunTest(const FString&)
{
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/RE9Acceptance/Player/L_RE9PlayerMovement")));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FRE9PlayerInputCommand(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
