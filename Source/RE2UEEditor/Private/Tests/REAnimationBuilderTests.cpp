#include "Import/REAnimationBuilder.h"
#include "Formats/REMotlistReader.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimCurveTypes.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Animation/Skeleton.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Misc/MemStack.h"
#include "ReferenceSkeleton.h"

namespace
{
FREMotionClip AnimationFixture()
{
	FREMotionClip Clip;
	Clip.Name = TEXT("BuilderFixture");
	Clip.FrameRate = 30;
	Clip.EndFrame = 2;
	FREMotionBone Root;
	Root.Name = TEXT("root");
	Root.Hash = 10;
	Clip.Bones.Add(Root);
	FREMotionBone Child;
	Child.Name = TEXT("child");
	Child.Hash = 20;
	Child.ParentIndex = 0;
	Child.Translation = FVector3f(0, 1, 0);
	Clip.Bones.Add(Child);
	FREMotionTrack RootTrack;
	RootTrack.BoneIndex = 0;
	RootTrack.Translations = {{0, FVector3f(1, 2, 3)}, {2, FVector3f(3, 4, 5)}};
	RootTrack.Rotations = {{0, FQuat4f::Identity}, {2, FQuat4f(FVector3f(0, 1, 0), UE_PI / 2)}};
	RootTrack.Scales = {{0, FVector3f(1, 2, 3)}, {2, FVector3f(3, 4, 5)}};
	Clip.Tracks.Add(RootTrack);
	FREMotionTrack ChildTrack;
	ChildTrack.BoneIndex = 1;
	ChildTrack.Rotations = {{0, FQuat4f::Identity}};
	Clip.Tracks.Add(ChildTrack);
	return Clip;
}

USkeletalMesh* AnimationFixtureMesh(USkeleton* Skeleton, bool bIncludeChild)
{
	auto* Mesh = NewObject<USkeletalMesh>();
	{
		FReferenceSkeletonModifier Modifier(Mesh->GetRefSkeleton(), Skeleton);
		Modifier.Add(FMeshBoneInfo(TEXT("root"), TEXT("root"), INDEX_NONE), FTransform::Identity);
		if (bIncludeChild)
		{
			Modifier.Add(FMeshBoneInfo(TEXT("child"), TEXT("child"), 0), FTransform(FVector(0, 0, 100)));
		}
	}
	Mesh->SetSkeleton(Skeleton);
	return Mesh;
}

USkeleton* AnimationFixtureSkeleton()
{
	auto* Skeleton = NewObject<USkeleton>();
	USkeletalMesh* Mesh = AnimationFixtureMesh(Skeleton, true);
	check(Skeleton->MergeAllBonesToBoneTree(Mesh, false));
	return Skeleton;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREAnimationSamplingTest, "RE2UE.Animation.Builder.Sampling",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREAnimationSamplingTest::RunTest(const FString&)
{
	FREMotionClip Clip = AnimationFixture();
	USkeleton* Skeleton = AnimationFixtureSkeleton();
	auto* Sequence = NewObject<UAnimSequence>();
	FString Error;
	if (!TestTrue(TEXT("Build absolute source-local animation"), RE2UE::BuildAnimation(Sequence, Skeleton, Clip, TEXT("Fixture.motlist"), Error)))
	{
		AddError(Error);
		return false;
	}
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	TestEqual(TEXT("Two frame intervals retain three keys"), Model->GetNumberOfKeys(), 3);
	TestTrue(TEXT("Source duration retained"), FMath::IsNearlyEqual(Sequence->GetPlayLength(), 2. / 30., 1.e-6));
	const FTransform Root = Model->EvaluateBoneTrackTransform(TEXT("root"), FFrameTime(1), EAnimInterpolationType::Linear);
	TestTrue(TEXT("Position interpolates in source axes then converts metres to centimetres"), Root.GetTranslation().Equals(FVector(-200, 400, 300), 1.e-4));
	TestTrue(TEXT("Nonuniform scale follows the same axis permutation"), Root.GetScale3D().Equals(FVector(2, 4, 3), 1.e-4));
	TestTrue(TEXT("Source Y rotation becomes UE Z rotation using shortest quaternion interpolation"),
	    Root.GetRotation().Equals(FQuat(FVector::UpVector, UE_PI / 4), 1.e-4));
	const FTransform Child = Model->EvaluateBoneTrackTransform(TEXT("child"), FFrameTime(1), EAnimInterpolationType::Linear);
	TestTrue(TEXT("Missing channel uses source local default position"), Child.GetTranslation().Equals(FVector(0, 0, 100), 1.e-4));
	TestTrue(TEXT("Missing scale uses source default scale"), Child.GetScale3D().Equals(FVector::OneVector));
	const FTransform HalfFrame = Model->EvaluateBoneTrackTransform(TEXT("root"), FFrameTime(FFrameNumber(0), 0.5f), EAnimInterpolationType::Linear);
	TestTrue(TEXT("Subframe evaluation interpolates stored keys"), HalfFrame.GetTranslation().Equals(FVector(-150, 350, 250), 1.e-4));
	Clip.Tracks.RemoveAt(1);
	Clip.Bones.RemoveAt(1);
	if (!TestTrue(TEXT("Reimport animation"), RE2UE::BuildAnimation(Sequence, Skeleton, Clip, TEXT("Fixture.motlist"), Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Reimport removes stale child track"), Sequence->GetDataModel()->GetNumBoneTracks(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREAnimationDefaultPoseTest, "RE2UE.Animation.Builder.DefaultPose",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREAnimationDefaultPoseTest::RunTest(const FString&)
{
	FREMotionClip Clip = AnimationFixture();
	USkeleton* Skeleton = AnimationFixtureSkeleton();
	const TArray<FTransform> OriginalPose = Skeleton->GetReferenceSkeleton().GetRawRefBonePose();
	auto* Sequence = NewObject<UAnimSequence>();
	FString Error;
	Clip.Bones[1].Translation = FVector3f(1, 2, 3);
	Clip.Bones[1].Scale = FVector3f(2, 3, 4);
	if (!TestTrue(TEXT("Source default pose may differ from mesh neutral pose"), RE2UE::BuildAnimation(Sequence, Skeleton, Clip, TEXT("Fixture.motlist"), Error)))
	{
		AddError(Error);
		return false;
	}
	const FTransform Partial = Sequence->GetDataModel()->EvaluateBoneTrackTransform(TEXT("child"), FFrameTime(1), EAnimInterpolationType::Linear);
	TestTrue(TEXT("Missing translation channel uses source default rather than mesh neutral pose"), Partial.GetTranslation().Equals(FVector(-100, 300, 200), 1.e-4));
	TestTrue(TEXT("Missing scale channel uses source default rather than mesh neutral pose"), Partial.GetScale3D().Equals(FVector(2, 4, 3), 1.e-4));
	Clip.Tracks.RemoveAt(1);
	Clip.Bones[1].Rotation = FQuat4f(FVector3f(0, 1, 0), UE_PI / 2);
	if (!TestTrue(TEXT("A source bone with no track retains its complete default pose"), RE2UE::BuildAnimation(Sequence, Skeleton, Clip, TEXT("Fixture.motlist"), Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Unanimated source bone still has an explicit UE track"), Sequence->GetDataModel()->GetNumBoneTracks(), 2);
	for (int32 Frame : {0, 1, 2})
	{
		const FTransform Child = Sequence->GetDataModel()->EvaluateBoneTrackTransform(TEXT("child"), FFrameTime(Frame), EAnimInterpolationType::Linear);
		TestTrue(TEXT("Unanimated bone keeps source default translation"), Child.GetTranslation().Equals(FVector(-100, 300, 200), 1.e-4));
		TestTrue(TEXT("Unanimated bone keeps source default rotation"), Child.GetRotation().Equals(FQuat(FVector::UpVector, UE_PI / 2), 1.e-4));
		TestTrue(TEXT("Unanimated bone keeps source default scale"), Child.GetScale3D().Equals(FVector(2, 4, 3), 1.e-4));
	}
	for (int32 Bone = 0; Bone < OriginalPose.Num(); ++Bone)
	{
		TestTrue(TEXT("Import does not modify target Skeleton neutral pose"), Skeleton->GetReferenceSkeleton().GetRawRefBonePose()[Bone].Equals(OriginalPose[Bone]));
	}
	TArray<FString> Warnings;
	Skeleton->SetBoneTranslationRetargetingMode(1, EBoneTranslationRetargetingMode::Skeleton);
	TestFalse(TEXT("Translation retargeting is checked for unanimated source bones too"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Skeleton->SetBoneTranslationRetargetingMode(1, EBoneTranslationRetargetingMode::Animation);
	Clip.Tracks.Reset();
	TestTrue(TEXT("An entirely constant source pose has mapped output tracks"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREAnimationTimingTest, "RE2UE.Animation.Builder.Timing",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREAnimationTimingTest::RunTest(const FString&)
{
	FREMotionClip Clip = AnimationFixture();
	USkeleton* Skeleton = AnimationFixtureSkeleton();
	auto* Sequence = NewObject<UAnimSequence>();
	FString Error;
	TArray<FString> Warnings;
	Clip.EndFrame = 1.5f;
	TestTrue(TEXT("Fractional endpoint is accepted"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	TestFalse(TEXT("Fractional duration approximation is reported"), Warnings.IsEmpty());
	if (!TestTrue(TEXT("Build fractional endpoint"), RE2UE::BuildAnimation(Sequence, Skeleton, Clip, TEXT("Fixture.motlist"), Error)))
	{
		AddError(Error);
		return false;
	}
	const FTransform Last = Sequence->GetDataModel()->EvaluateBoneTrackTransform(TEXT("root"), FFrameTime(2), EAnimInterpolationType::Linear);
	TestTrue(TEXT("Final UE key retains the source endpoint pose"), Last.GetTranslation().Equals(FVector(-250, 450, 350), 1.e-4));
	Clip.EndFrame = 0;
	Warnings.Reset();
	TestTrue(TEXT("Constant source pose is accepted"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	TestFalse(TEXT("Constant-pose duration representation is reported"), Warnings.IsEmpty());
	if (!TestTrue(TEXT("Build constant source pose"), RE2UE::BuildAnimation(Sequence, Skeleton, Clip, TEXT("Fixture.motlist"), Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Constant pose uses one legal UE interval"), Sequence->GetDataModel()->GetNumberOfFrames(), 1);
	const FTransform Constant = Sequence->GetDataModel()->EvaluateBoneTrackTransform(TEXT("root"), FFrameTime(1), EAnimInterpolationType::Linear);
	TestTrue(TEXT("Constant endpoint duplicates time-zero source pose"), Constant.GetTranslation().Equals(FVector(-100, 300, 200), 1.e-4));
	Sequence->WaitOnExistingCompression();
	TestTrue(TEXT("Constant pose compiles for playback"), Sequence->IsCompressedDataValid());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREAnimationSkeletonTest, "RE2UE.Animation.Builder.SkeletonBinding",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREAnimationSkeletonTest::RunTest(const FString&)
{
	FREMotionClip Clip = AnimationFixture();
	USkeleton* Skeleton = AnimationFixtureSkeleton();
	FString Error;
	TArray<FString> Warnings;
	TestTrue(TEXT("Exact original names and parent chains match"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Clip.Bones[1].Translation.Y += 0.1f;
	TestTrue(TEXT("Same hierarchy with different source action default pose is accepted"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Clip = AnimationFixture();
	Clip.Bones[1].ParentIndex = INDEX_NONE;
	TestFalse(TEXT("Different hierarchy is rejected"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Clip = AnimationFixture();
	Clip.Bones[0].Name = TEXT("ROOT");
	TestFalse(TEXT("FName case-insensitive lookup is not an exact source binding"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Clip = AnimationFixture();
	Skeleton->SetBoneTranslationRetargetingMode(0, EBoneTranslationRetargetingMode::Skeleton);
	TestFalse(TEXT("Existing retarget mode cannot silently replace source translation"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Skeleton->SetBoneTranslationRetargetingMode(0, EBoneTranslationRetargetingMode::Animation);
	FREMotionBone Unused;
	Unused.Name = TEXT("unused_branch");
	Unused.ParentIndex = 0;
	Unused.Hash = 30;
	Clip.Bones.Add(Unused);
	FREMotionTrack UnusedTrack;
	UnusedTrack.BoneIndex = 2;
	UnusedTrack.Translations = {{0, FVector3f::ZeroVector}};
	Clip.Tracks.Add(UnusedTrack);
	Warnings.Reset();
	TestTrue(TEXT("A complete unrelated missing branch may be omitted"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	TestFalse(TEXT("Omitted branch is reported"), Warnings.IsEmpty());
	Clip.Bones[1].ParentIndex = 2;
	TestFalse(TEXT("Cannot bind descendant across a missing source parent"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Clip = AnimationFixture();
	Clip.Bones[0].Name = TEXT("other_root");
	Clip.Bones[1].Name = TEXT("other_child");
	TestFalse(TEXT("Zero mapped animation tracks is a failure"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREAnimationIdentityParentTest, "RE2UE.Animation.Builder.IdentityParent",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREAnimationIdentityParentTest::RunTest(const FString&)
{
	FREMotionClip Clip = AnimationFixture();
	FREMotionBone ExtraRoot;
	ExtraRoot.Name = TEXT("Scale_Base");
	Clip.Bones.Insert(ExtraRoot, 0);
	Clip.Bones[1].ParentIndex = 0;
	Clip.Bones[2].ParentIndex = 1;
	for (FREMotionTrack& Track : Clip.Tracks)
	{
		++Track.BoneIndex;
	}
	USkeleton* Skeleton = AnimationFixtureSkeleton();
	FString Error;
	TArray<FString> Warnings;
	TestTrue(TEXT("Trackless identity parent above the target root leaves absolute poses unchanged"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Clip.Bones[0].Scale.X = 2;
	TestFalse(TEXT("Static scale cannot be discarded"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Clip.Bones[0].Scale = FVector3f::OneVector;
	Clip.Bones[0].Translation.X = 0.01f;
	TestFalse(TEXT("Static translation cannot be discarded"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Clip.Bones[0].Translation = FVector3f::ZeroVector;
	Clip.Bones[0].Rotation = FQuat4f(FVector3f::UpVector, UE_PI / 2);
	TestFalse(TEXT("Static rotation cannot be discarded"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	Clip.Bones[0].Rotation = FQuat4f::Identity;
	FREMotionTrack& ParentTrack = Clip.Tracks.AddDefaulted_GetRef();
	ParentTrack.BoneIndex = 0;
	ParentTrack.Scales = {{0, FVector3f::OneVector}, {1, FVector3f(1, 2, 1)}, {2, FVector3f::OneVector}};
	TestFalse(TEXT("A parent with a middle-frame scale key cannot be discarded"), RE2UE::CheckAnimationSkeleton(Clip, Skeleton, Error, Warnings));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREAnimationCompressedPoseTest, "RE2UE.Animation.Builder.CompressedPose",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREAnimationCompressedPoseTest::RunTest(const FString&)
{
	USkeleton* Skeleton = AnimationFixtureSkeleton();
	auto* Sequence = NewObject<UAnimSequence>();
	FString Error;
	FREMotionClip Clip = AnimationFixture();
	Clip.Tracks.RemoveAt(1);
	Clip.Bones[1].Translation.Y = 2;
	if (!TestTrue(TEXT("Build animation for compression"), RE2UE::BuildAnimation(Sequence, Skeleton, Clip, TEXT("Fixture.motlist"), Error)))
	{
		AddError(Error);
		return false;
	}
	Sequence->WaitOnExistingCompression();
	if (!TestTrue(TEXT("Animation has valid compiled data"), Sequence->IsCompressedDataValid()))
	{
		return false;
	}
	// Exercise normal runtime pose extraction for both the complete skeleton and a mesh subset.
	USkeletalMesh* SubsetMesh = AnimationFixtureMesh(Skeleton, false);
	for (UObject* Asset : TArray<UObject*>{Skeleton, SubsetMesh})
	{
		FMemMark Mark(FMemStack::Get());
		TArray<FBoneIndexType> BoneIndices = {0};
		if (Asset == Skeleton)
		{
			BoneIndices.Add(1);
		}
		FBoneContainer RequiredBones;
		RequiredBones.InitializeTo(BoneIndices, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll), *Asset);
		FCompactPose Pose;
		FBlendedCurve Curve;
		UE::Anim::FStackAttributeContainer Attributes;
		Pose.SetBoneContainer(&RequiredBones);
		Curve.InitFrom(RequiredBones);
		FAnimationPoseData PoseData(Pose, Curve, Attributes);
		FAnimExtractContext Context(1. / 30., false);
		Context.bEnforceCompressedDataSampling = true;
		Sequence->GetAnimationPose(PoseData, Context);
		const FTransform& Root = Pose[FCompactPoseBoneIndex(0)];
		TestTrue(TEXT("Compiled playback samples translation"), Root.GetTranslation().Equals(FVector(-200, 400, 300), 0.05));
		TestTrue(TEXT("Compiled playback samples rotation"), Root.GetRotation().Equals(FQuat(FVector::UpVector, UE_PI / 4), 0.001));
		TestTrue(TEXT("Compiled playback samples scale"), Root.GetScale3D().Equals(FVector(2, 4, 3), 0.001));
		if (Asset == Skeleton)
		{
			const FTransform ChildComponent = Pose[FCompactPoseBoneIndex(1)] * Root;
			TestTrue(TEXT("Compiled playback preserves unanimated source default pose instead of mesh neutral pose"),
			    ChildComponent.GetTranslation().Equals(FVector(-200, 400, 900), 0.1));
		}
	}
	return true;
}
