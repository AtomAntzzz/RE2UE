#include "Import/RELocomotionSkeleton.h"
#include "Formats/REMotlistReader.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "ReferenceSkeleton.h"
#include "Rendering/SkeletalMeshModel.h"

namespace
{
	USkeletalMesh* LocomotionPropMesh()
	{
		auto* Skeleton = NewObject<USkeleton>();
		auto* Mesh = NewObject<USkeletalMesh>();
		{
			FReferenceSkeletonModifier Ref(Mesh->GetRefSkeleton(), Skeleton);
			const TCHAR* Names[] = {TEXT("root"), TEXT("Hip"), TEXT("L_BeltHook_1"), TEXT("L_Prop_HipA"), TEXT("R_BeltHook_1"), TEXT("R_Prop_HipA"), TEXT("Spine_0"), TEXT("Head")};
			const int32 Parents[] = {INDEX_NONE, 0, 1, 2, 1, 4, 1, 6};
			for (int32 I = 0; I < 8; ++I)
			{
				Ref.Add(FMeshBoneInfo(FName(Names[I]), Names[I], Parents[I]), FTransform::Identity);
			}
		}
		Mesh->SetSkeleton(Skeleton);
		Skeleton->MergeAllBonesToBoneTree(Mesh, false);
		for (int32 I = 0; I < 2; ++I)
		{
			auto* LOD = new FSkeletalMeshLODModel();
			Mesh->GetImportedModel()->LODModels.Add(LOD);
			LOD->NumVertices = 1;
			FSkelMeshSection& Section = LOD->Sections.AddDefaulted_GetRef();
			Section.NumVertices = 1;
			Section.BoneMap = {0, 3, 5};
			Section.SoftVertices.AddZeroed();
			Section.SoftVertices[0].InfluenceWeights[0] = 65535;
			Section.SoftVertices[0].InfluenceBones[0] = 0;
			Mesh->AddLODInfo();
		}
		return Mesh;
	}

	FREMotionClip LocomotionPropClip()
	{
		FREMotionClip Clip;
		Clip.Name = TEXT("ch00_combat_fixture");
		Clip.FrameRate = 30;
		Clip.EndFrame = 30;
		const TCHAR* Names[] = {TEXT("root"), TEXT("Hip"), TEXT("L_Prop_HipA"), TEXT("Spine_0"), TEXT("R_Prop_HipA"), TEXT("Head")};
		const int32 Parents[] = {INDEX_NONE, 0, 1, 1, 1, 3};
		for (int32 I = 0; I < 6; ++I)
		{
			FREMotionBone& Bone = Clip.Bones.AddDefaulted_GetRef();
			Bone.Name = Names[I];
			Bone.Hash = I + 100;
			Bone.ParentIndex = Parents[I];
		}
		for (int32 BoneIndex : {0, 2, 5, 3, 4})
		{
			FREMotionTrack& Track = Clip.Tracks.AddDefaulted_GetRef();
			Track.BoneIndex = BoneIndex;
			Track.Translations = {{0, FVector3f(float(BoneIndex), 2, 3)}};
		}
		return Clip;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELocomotionPropPreparationTest, "RE2UE.MotionFSM.LocomotionSkeleton.UnweightedProps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELocomotionPropPreparationTest::RunTest(const FString&)
{
	USkeletalMesh* Mesh = LocomotionPropMesh();
	FREMotionClip Clip = LocomotionPropClip();
	FString Error;
	TArray<FString> Warnings;
	if (!TestTrue(TEXT("Only proven unweighted known leaf mismatches may be omitted"), RE2UE::PrepareCh00LocomotionClip(Clip, Mesh, Error, Warnings)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Two props removed"), Clip.Bones.Num(), 4);
	TestEqual(TEXT("Prop tracks removed"), Clip.Tracks.Num(), 3);
	TestEqual(TEXT("Remaining child keeps its source name"), Clip.Bones[3].Name, FString(TEXT("Head")));
	TestEqual(TEXT("Child parent index remapped"), Clip.Bones[3].ParentIndex, 2);
	TestEqual(TEXT("Nonsequential track order remapped"), Clip.Tracks[1].BoneIndex, 3);
	TestEqual(TEXT("Track key value preserved"), Clip.Tracks[1].Translations[0].Value.X, 5.f);
	TestEqual(TEXT("Target props remain in reference skeleton"), Mesh->GetRefSkeleton().GetRawBoneNum(), 8);
	TestEqual(TEXT("Each omitted prop is reported"), Warnings.Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELocomotionWeightedPropTest, "RE2UE.MotionFSM.LocomotionSkeleton.WeightedPropRejected", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELocomotionWeightedPropTest::RunTest(const FString&)
{
	USkeletalMesh* Mesh = LocomotionPropMesh();
	// Only LOD1 uses the prop, ensuring the preflight checks every imported LOD.
	Mesh->GetImportedModel()->LODModels[1].Sections[0].SoftVertices[0].InfluenceBones[0] = 1;
	FREMotionClip Clip = LocomotionPropClip();
	FString Error;
	TArray<FString> Warnings;
	TestFalse(TEXT("A weighted prop cannot be omitted"), RE2UE::PrepareCh00LocomotionClip(Clip, Mesh, Error, Warnings));
	TestTrue(TEXT("Error identifies weighted prop and LOD"), Error.Contains(TEXT("L_Prop_HipA")) && Error.Contains(TEXT("LOD 1")));
	TestEqual(TEXT("Failure retains all source bones"), Clip.Bones.Num(), 6);
	TestEqual(TEXT("Failure retains all source tracks"), Clip.Tracks.Num(), 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FRELocomotionSkeletonStrictnessTest, "RE2UE.MotionFSM.LocomotionSkeleton.OtherMismatchRejected", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELocomotionSkeletonStrictnessTest::RunTest(const FString&)
{
	USkeletalMesh* Mesh = LocomotionPropMesh();
	FREMotionClip Clip = LocomotionPropClip();
	Clip.Bones[5].ParentIndex = 1;
	FString Error;
	TArray<FString> Warnings;
	TestFalse(TEXT("Ordinary bone hierarchy remains strict"), RE2UE::PrepareCh00LocomotionClip(Clip, Mesh, Error, Warnings));
	TestTrue(TEXT("Strict checker reports the ordinary bone"), Error.Contains(TEXT("Head")));
	TestEqual(TEXT("Failure does not partially remove props"), Clip.Bones.Num(), 6);
	Clip = LocomotionPropClip();
	Clip.Bones[5].ParentIndex = 2;
	TestFalse(TEXT("Known props must be source leaves"), RE2UE::PrepareCh00LocomotionClip(Clip, Mesh, Error, Warnings));
	TestTrue(TEXT("Non-leaf error names prop"), Error.Contains(TEXT("L_Prop_HipA")));
	return true;
}
