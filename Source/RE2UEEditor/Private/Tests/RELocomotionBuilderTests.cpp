#include "Import/RELocomotionBuilder.h"
#include "Import/REAnimationBuilder.h"
#include "Formats/REMotlistReader.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimStateNode.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/AutomationTest.h"
#include "ReferenceSkeleton.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELocomotionInputTest, "RE2UE.MotionFSM.Locomotion.Input", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELocomotionInputTest::RunTest(const FString&)
{
	RE2UE::FLocomotionBuildInput Input;
	RE2UE::FLocomotionBuildResult Result;
	FString Error;
	TestFalse(TEXT("Missing target mesh rejected"), RE2UE::BuildLocomotion(Input, Result, Error));
	TestFalse(TEXT("Failure explained"), Error.IsEmpty());
	TestTrue(TEXT("Input failure creates no assets"), Result.Assets.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELocomotionGraphTest, "RE2UE.MotionFSM.Locomotion.NativeGraph", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELocomotionGraphTest::RunTest(const FString&)
{
	auto* Skeleton = NewObject<USkeleton>();
	auto* Mesh = NewObject<USkeletalMesh>();
	{
		FReferenceSkeletonModifier Modifier(Mesh->GetRefSkeleton(), Skeleton);
		Modifier.Add(FMeshBoneInfo(TEXT("root"), TEXT("root"), INDEX_NONE), FTransform::Identity);
		Modifier.Add(FMeshBoneInfo(TEXT("spine"), TEXT("spine"), 0), FTransform(FVector(0, 0, 80)));
	}
	Mesh->SetSkeleton(Skeleton);
	Skeleton->MergeAllBonesToBoneTree(Mesh, false);
	FREMotionClip Clip;
	Clip.Name = TEXT("LocomotionFixture");
	Clip.FrameRate = 30;
	Clip.EndFrame = 30;
	FREMotionBone Bone;
	Bone.Name = TEXT("root");
	Bone.Hash = 1;
	Clip.Bones.Add(Bone);
	FREMotionTrack Track;
	Track.BoneIndex = 0;
	Track.Rotations = {{0, FQuat4f::Identity}, {30, FQuat4f::Identity}};
	Clip.Tracks.Add(Track);
	auto* Sequence = NewObject<UAnimSequence>();
	FString Error;
	if (!TestTrue(TEXT("Build source frames"), RE2UE::BuildAnimation(Sequence, Skeleton, Clip, TEXT("fixture"), Error)))
	{
		return false;
	}
	RE2UE::FLocomotionBuildInput Input;
	Input.Mesh = Mesh;
	Input.WeaponLayerBone = TEXT("spine");
	Input.PackagePath = TEXT("/Game/RE2UEAcceptance/LocomotionFixture_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	for (const TCHAR* Role : {TEXT("Idle"),
	         TEXT("Walk"),
	         TEXT("Run"),
	         TEXT("Dash"),
	         TEXT("Start"),
	         TEXT("Stop"),
	         TEXT("TurnLeft"),
	         TEXT("TurnRight"),
	         TEXT("Jump"),
	         TEXT("Fall"),
	         TEXT("Land"),
	         TEXT("WalkForward"),
	         TEXT("WalkBackward"),
	         TEXT("WalkLeft"),
	         TEXT("WalkRight"),
	         TEXT("RunForward"),
	         TEXT("RunBackward"),
	         TEXT("RunLeft"),
	         TEXT("RunRight"),
	         TEXT("WeaponIdle"),
	         TEXT("WeaponWalk"),
	         TEXT("WeaponRun"),
	         TEXT("WeaponDash")})
	{
		Input.Sequences.Add(Role, Sequence);
	}
	RE2UE::FLocomotionBuildResult Result;
	RE2UE::FLocomotionBuildInput NoDirections = Input;
	for (FName Role : {FName("WalkForward"), FName("WalkBackward"), FName("WalkLeft"), FName("WalkRight"), FName("RunForward"), FName("RunBackward"), FName("RunLeft"), FName("RunRight")})
	{
		NoDirections.Sequences.Remove(Role);
	}
	TestFalse(TEXT("No direction clips rejected instead of building a 1D fallback"), RE2UE::BuildLocomotion(NoDirections, Result, Error));
	TestTrue(TEXT("Missing directions create no assets"), Result.Assets.IsEmpty());
	for (FName Required : {FName("WalkForward"),
	         FName("WalkBackward"),
	         FName("WalkLeft"),
	         FName("WalkRight"),
	         FName("RunForward"),
	         FName("RunBackward"),
	         FName("RunLeft"),
	         FName("RunRight"),
	         FName("Start"),
	         FName("Stop"),
	         FName("TurnLeft"),
	         FName("TurnRight")})
	{
		Input.Sequences.Remove(Required);
		TestFalse(*FString::Printf(TEXT("Missing %s rejected"), *Required.ToString()), RE2UE::BuildLocomotion(Input, Result, Error));
		TestTrue(TEXT("Missing role identified"), Error.Contains(Required.ToString()));
		TestTrue(TEXT("Missing role creates no assets"), Result.Assets.IsEmpty());
		Input.Sequences.Add(Required, Sequence);
	}
	if (!TestTrue(TEXT("Build native locomotion graphs"), RE2UE::BuildLocomotion(Input, Result, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Four generated assets"), Result.Assets.Num(), 4);
	TestTrue(TEXT("ABP compiled"), Result.AnimationBlueprint->Status != BS_Error && Result.AnimationBlueprint->GeneratedClass != nullptr);
	TestTrue(TEXT("Character compiled"), Result.CharacterBlueprint->GeneratedClass->IsChildOf(ACharacter::StaticClass()));
	TestTrue(TEXT("Normal movement is two-dimensional"), Result.NormalMove->GetClass() == UBlendSpace::StaticClass());
	TestEqual(TEXT("Sixteen direction/speed samples"), Result.NormalMove->GetNumberOfBlendSamples(), 16);
	TestTrue(TEXT("Weapon movement remains one-dimensional"), Result.WeaponMove->IsA<UBlendSpace1D>());
	TestEqual(TEXT("Four weapon speed samples"), Result.WeaponMove->GetNumberOfBlendSamples(), 4);
	TArray<UAnimGraphNode_LayeredBoneBlend*> Layers;
	FBlueprintEditorUtils::GetAllNodesOfClass(Result.AnimationBlueprint, Layers);
	TestEqual(TEXT("One native weapon upper-body layer"), Layers.Num(), 1);
	if (Layers.Num() == 1)
	{
		TestEqual(TEXT("Layer binds requested bone"), Layers[0]->Node.LayerSetup[0].BranchFilters[0].BoneName, Input.WeaponLayerBone);
	}
	TArray<UAnimStateNode*> States;
	FBlueprintEditorUtils::GetAllNodesOfClass(Result.AnimationBlueprint, States);
	for (FName Name : {FName("Idle"), FName("Start"), FName("Move"), FName("Stop"), FName("TurnLeft"), FName("TurnRight"), FName("Jump"), FName("Fall"), FName("Land")})
	{
		TestTrue(*FString::Printf(TEXT("State %s exists"), *Name.ToString()), States.ContainsByPredicate([Name](const UAnimStateNode* State) { return State->GetStateName() == Name.ToString(); }));
	}
	return true;
}
