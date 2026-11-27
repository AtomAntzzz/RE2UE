#include "Editor.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Tests/AutomationEditorCommon.h"

#include "Formats/REMotlistReader.h"
#include "Dom/JsonObject.h"
#include "Formats/REMotbankReader.h"
#include "Formats/REMotionMetadataReader.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5MotionCodecTest, "RE2UE.DMC5.Motion.Codecs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5MotionCodecTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DMC5_ROOT"));
	// Values decoded independently from original MOT65 bytes (one interior key per observed channel/codec).
	struct FCase { const TCHAR* File; int32 Slot, Track, Kind, Key, Frame; FVector3f Expected; };
	const FCase Cases[] = {
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 0, 0, 0, 0, 0, FVector3f(0.000000000e+00f, 0.000000000e+00f, 0.000000000e+00f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 0, 0, 1, 0, 0, FVector3f(0.000000000e+00f, 0.000000000e+00f, 0.000000000e+00f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 0, 2, 1, 9, 9, FVector3f(-6.586302410e-02f, -3.337932582e-02f, -1.171872251e-01f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 0, 11, 1, 9, 10, FVector3f(9.577889012e-01f, 0.000000000e+00f, 0.000000000e+00f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 0, 14, 1, 8, 10, FVector3f(-1.261092871e-01f, 0.000000000e+00f, 0.000000000e+00f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 0, 25, 1, 9, 9, FVector3f(-6.352680317e-01f, 3.458731855e-01f, 3.616402489e-01f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 0, 29, 1, 9, 9, FVector3f(0.000000000e+00f, 7.469608029e-01f, 0.000000000e+00f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 0, 39, 1, 0, 0, FVector3f(0.000000000e+00f, -3.260879517e-01f, 0.000000000e+00f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 0, 40, 1, 0, 0, FVector3f(0.000000000e+00f, 0.000000000e+00f, 5.747482777e-01f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 3, 9, 1, 9, 80, FVector3f(0.000000000e+00f, 0.000000000e+00f, 6.263821572e-02f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 5, 27, 0, 3, 12, FVector3f(5.635136546e-03f, -2.131628160e-16f, 1.311543165e-03f)},
		{TEXT("natives/x64/alphatest/battletest/em6000/motlist/pl0300_test.motlist.85"), 5, 27, 2, 3, 7, FVector3f(1.000000000e+00f, 1.002949953e+00f, 1.112631679e+00f)},
		{TEXT("natives/x64/alphatest/character/enemy/em5700_testcerberus/animation/motlist/test_em5700.motlist.85"), 0, 55, 0, 5, 5, FVector3f(-8.526512639e-16f, -3.979039337e-15f, 1.955866237e+00f)},
		{TEXT("natives/x64/alphatest/character/enemy/em5700_testcerberus/animation/motlist/test_em5700.motlist.85"), 0, 56, 0, 2, 6, FVector3f(-8.526512639e-16f, -1.136868352e-15f, 6.244620085e-01f)},
		{TEXT("natives/x64/alphatest/character/enemy/em5700_testcerberus/animation/motlist/test_em5700.motlist.85"), 0, 191, 0, 5, 15, FVector3f(-8.526512639e-16f, -8.900635126e-01f, -4.547473407e-15f)},
		{TEXT("natives/x64/animation/enemy/em0000/motlist/em0000_attack.motlist.85"), 1, 41, 0, 1, 27, FVector3f(1.964566559e-01f, -4.786821082e-02f, 6.143171340e-04f)},
		{TEXT("natives/x64/animation/enemy/em0000/motlist/em0000_buster.motlist.85"), 9, 28, 0, 2, 10, FVector3f(-7.000956684e-02f, -1.798886806e-02f, -3.138196902e-08f)},
		{TEXT("natives/x64/animation/enemy/em0000/motlist/em0000_buster.motlist.85"), 17, 1, 2, 9, 44, FVector3f(1.905691615e+00f, 1.905691615e+00f, 1.905691615e+00f)},
		{TEXT("natives/x64/animation/enemy/em0100/motlist/em0100_atack.motlist.85"), 8, 4, 2, 1, 183, FVector3f(9.857490063e-01f, 9.857490063e-01f, 9.857490063e-01f)},
	};
	for (const FCase& C : Cases)
	{
		TArray<uint8> Bytes;
		FREMotionList List;
		FString Error;
		if (!TestTrue(C.File, FFileHelper::LoadFileToArray(Bytes, *(Root / C.File))) ||
			!TestTrue(C.File, RE2UE::ReadMotlist(Bytes, C.File, List, Error))) return false;
		const FREMotionClip* Clip = List.Clips.FindByPredicate([&](const auto& Row) { return Row.SlotIndex == C.Slot; });
		if (!TestNotNull(*FString::JoinBy(List.Diagnostics, TEXT(" "), [](const auto& D){return D.Message;}), Clip)) return false;
		const auto& Track = Clip->Tracks[C.Track];
		float Frame;
		FVector3f Value;
		if (C.Kind == 1)
		{
			const auto& Key = Track.Rotations[C.Key];
			Frame = Key.Frame;
			Value = FVector3f(Key.Value.X, Key.Value.Y, Key.Value.Z);
		}
		else
		{
			const auto& Key = (C.Kind == 0 ? Track.Translations : Track.Scales)[C.Key];
			Frame = Key.Frame;
			Value = Key.Value;
		}
		TestEqual(TEXT("Source key frame"), Frame, float(C.Frame));
		TestTrue(C.File, Value.Equals(C.Expected, 0.00001f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5MotionSurveyTest, "RE2UE.DMC5.Motion.Survey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5MotionSurveyTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DMC5_ROOT"));
	if (!TestFalse(TEXT("Set RE2UE_DMC5_ROOT to the extracted build"), Root.IsEmpty())) return false;
	int32 Deformations = 0, StandaloneCurves = 0, JmapBones = 0, JmapGroups = 0, InvalidDefaults = 0, Slots = 0, Bound = 0, Unbound = 0, Empty = 0, Trees = 0, Nulls = 0, Entries = 0;
	for (const TCHAR* Pattern : {TEXT("*.motlist.85"), TEXT("*.mot.65"), TEXT("*.motbank.1"), TEXT("*.uvar.2"), TEXT("*.jmap.10")})
	{
		TArray<FString> Sources;
		IFileManager::Get().FindFilesRecursive(Sources, *Root, Pattern, true, false);
		for (const FString& Path : Sources)
		{
			TArray<uint8> Bytes;
			FString Error;
			if (!TestTrue(*Path, FFileHelper::LoadFileToArray(Bytes, *Path))) return false;
			if (Path.EndsWith(TEXT(".85")))
			{
				FREMotionList List;
				if (!RE2UE::ReadMotlist(Bytes, Path, List, Error)) AddError(Error);
				for (const auto& D : List.Diagnostics)
				{
					if (Path.EndsWith(TEXT("/m12_102_pl0130_ev01.motlist.85")) && (D.SlotIndex == 6 || D.SlotIndex == 7) && D.Message.Contains(TEXT("invalid transform")))
						++InvalidDefaults;
					else if (!D.Message.Contains(TEXT("BindingRequired"))) AddError(D.Message);
				}
				Slots += List.SlotCount;
				Bound += List.Clips.Num();
				Unbound += List.UnboundActions.Num();
				Empty += List.EmptyActions.Num();
				Nulls += List.EmptySlotCount;
				Trees += List.Trees.Num();
			}
			else if (Path.EndsWith(TEXT(".65")))
			{
				FREMotionClip Clip;
				if (!RE2UE::ReadMot(Bytes, Path, Clip, Error)) AddError(Error);
				else if (Clip.Deformation) ++Deformations;
				else if (!Clip.Tracks.IsEmpty()) ++StandaloneCurves;
			}
			else if (Path.EndsWith(TEXT(".1")))
			{
				FREMotionBank Bank;
				if (!RE2UE::ReadMotbank(Bytes, Path, Bank, Error)) AddError(Error);
				Entries += Bank.Entries.Num();
			}
			else
			{
				TSharedPtr<FJsonObject> Parsed;
				const bool bRead = Path.EndsWith(TEXT(".10")) ? RE2UE::ReadMotionJointMap(Bytes, Path, Parsed, Error) : RE2UE::ReadMotionUserVariables(Bytes, Path, Parsed, Error);
				if (!bRead) AddError(Error);
				else if (Path.EndsWith(TEXT(".10")))
				{
					JmapBones += Parsed->GetArrayField(TEXT("source_bones")).Num();
					JmapGroups += Parsed->GetArrayField(TEXT("mask_groups")).Num();
				}
			}
		}
		AddInfo(FString::Printf(TEXT("%s %d files"), Pattern, Sources.Num()));
	}
	TestEqual(TEXT("Stand-alone paired deformation streams"), Deformations, 401);
	TestEqual(TEXT("Stand-alone skeletal motions"), StandaloneCurves, 347);
	TestEqual(TEXT("JMAP10 source skeleton rows"), JmapBones, 4493);
	TestEqual(TEXT("JMAP10 mask groups"), JmapGroups, 72);
	TestEqual(TEXT("Original build slot count"), Slots, 22938);
	TestEqual(TEXT("Source NaN translations without replacement curves rejected"), InvalidDefaults, 2);
	TestEqual(TEXT("All slots accounted for"), Bound+Unbound+Empty+Nulls+Trees+InvalidDefaults, Slots);
	TestEqual(TEXT("Original trees"), Trees, 322);
	TestEqual(TEXT("Original bank references"), Entries, 657);
	AddInfo(FString::Printf(TEXT("Slots=%d Bound=%d Unbound=%d Empty=%d Trees=%d Nulls=%d Entries=%d"),Slots,Bound,Unbound,Empty,Trees,Nulls,Entries));
	return true;
}

class FREDmc5DemoPlayback : public IAutomationLatentCommand
{
	FAutomationTestBase& Test;
	double StartTime = FPlatformTime::Seconds();
	TOptional<FVector> StartPosition;
	bool bJumped = false;
public:
	explicit FREDmc5DemoPlayback(FAutomationTestBase& InTest) : Test(InTest) {}
	virtual bool Update() override
	{
		UWorld* World = GEditor->PlayWorld;
		APlayerController* Controller = World ? World->GetFirstPlayerController() : nullptr;
		ACharacter* Nero = Controller ? Cast<ACharacter>(Controller->GetPawn()) : nullptr;
		if (FPlatformTime::Seconds() - StartTime > 40)
		{
			Test.AddError(TEXT("The saved Nero demo did not complete possession, forward motion and jump"));
			return true;
		}
		if (!Nero || !World->HasBegunPlay()) return false;
		if (!Test.TestTrue(TEXT("Player0 possesses the placed Nero character"), Nero->GetClass()->GetPathName().Contains(TEXT("LOC_pl0000/BP_LocomotionCharacter")))) return true;
		if (!StartPosition.IsSet())
		{
			if (!Nero->GetCharacterMovement()->IsMovingOnGround()) return false;
			StartPosition = Nero->GetActorLocation();
		}
		Nero->AddMovementInput(Nero->GetActorForwardVector());
		if (!bJumped && FVector::Dist2D(StartPosition.GetValue(), Nero->GetActorLocation()) > 35.)
		{
			Nero->Jump();
			bJumped = true;
		}
		if (!bJumped || Nero->GetActorLocation().Z - StartPosition.GetValue().Z < 40.) return false;
		Test.TestNotNull(TEXT("The playable character is evaluating its generated animation graph"), Nero->GetMesh()->GetAnimInstance());
		Test.AddInfo(FString::Printf(TEXT("Nero in saved PIE level %s moved %.2f cm and rose %.2f cm"), *World->GetName(), FVector::Dist2D(StartPosition.GetValue(), Nero->GetActorLocation()), Nero->GetActorLocation().Z - StartPosition.GetValue().Z));
		return true;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5PlayableDemoTest, "RE2UE.DMC5.Nero.SavedLevel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5PlayableDemoTest::RunTest(const FString&)
{
	const FString Map = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DMC5_DEMO_MAP"));
	if (!TestFalse(TEXT("Provide the saved Nero demo package"), Map.IsEmpty())) return false;
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(Map));
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FREDmc5DemoPlayback(*this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
