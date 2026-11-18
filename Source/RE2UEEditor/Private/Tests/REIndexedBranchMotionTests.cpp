#include "Formats/REMotlistReader.h"
#include "Import/REAnimationBuilder.h"
#include "Import/REBoneNames.h"
#include "Import/RECoordinates.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "ReferenceSkeleton.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREIndexedBranchMotionTest, "RE2UE.Animation.IndexedBranches.RealTail",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FREIndexedBranchMotionTest::RunTest(const FString&)
{
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_TAIL_LIST"));
	TArray<uint8> Bytes;
	FREMotionList List;
	FString Error;
	if (!TestTrue(TEXT("Load em501 tail 4footmove"), FFileHelper::LoadFileToArray(Bytes, *Source)) ||
	    !TestTrue(TEXT("Read indexed tail"), RE2UE::ReadMotlist(Bytes, Source, List, Error)) ||
	    !TestEqual(TEXT("Single tail clip"), List.Clips.Num(), 1))
	{
		return false;
	}
	const auto& Clip = List.Clips[0];
	if (!TestEqual(TEXT("All source rows retained"), Clip.Bones.Num(), 133) || !TestEqual(TEXT("All track groups retained"), Clip.Tracks.Num(), 55))
	{
		return false;
	}
	TestTrue(TEXT("Original embedded MOT is archived"), !Clip.IndexedBranchSource.IsEmpty());
	for (const FREMotionTrack& Track : Clip.Tracks)
	{
		TestEqual(TEXT("Source index retained"), Track.BoneIndex, Track.SourceBoneIndex);
		TestEqual(TEXT("Track hash agrees with indexed table"), Track.BoneHash, Clip.Bones[Track.SourceBoneIndex].Hash);
	}
	auto Offset = [&Bytes](int64 At)
	{
		uint64 Result;
		FMemory::Memcpy(&Result, Bytes.GetData() + At, sizeof(Result));
		return Result;
	};
	const uint64 Start = Offset(Offset(16));
	const uint64 Groups = Start + Offset(Start + 24);
	const uint16 WrongIndex = (Clip.Tracks[0].BoneIndex + 1) % Clip.Bones.Num();
	FMemory::Memcpy(Bytes.GetData() + Groups, &WrongIndex, sizeof(WrongIndex));
	TestTrue(TEXT("Index mismatch isolated"), RE2UE::ReadMotlist(Bytes, Source, List, Error));
	TestTrue(TEXT("Cannot silently bind by hash"), List.Clips.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREWildsFaceSourceSkeletonTest, "RE2UE.Animation.SourceRig.RealWildsFace",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FREWildsFaceSourceSkeletonTest::RunTest(const FString&)
{
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_FACE_LIST"));
	TArray<uint8> Bytes;
	FREMotionList List;
	FString Error;
	if (!TestTrue(TEXT("Load NPC face motion"), FFileHelper::LoadFileToArray(Bytes, *Source)) ||
	    !TestTrue(TEXT("Decode face default pose"), RE2UE::ReadMotlist(Bytes, Source, List, Error)) ||
	    !TestEqual(TEXT("One source clip"), List.Clips.Num(), 1) ||
	    !TestEqual(TEXT("Source face rig has 372 bones"), List.Clips[0].Bones.Num(), 372))
	{
		return false;
	}
	const FString PackageName = TEXT("/Game/RE2UE/ThreeGameAcceptance/OwnerRigs20261118Source/WildsFace/SKEL_evc2012_90_npc102_13_014_00_face");
	auto* Package = CreatePackage(*PackageName);
	auto* Skeleton = NewObject<USkeleton>(Package, *FPackageName::GetShortName(PackageName), RF_Public | RF_Standalone);
	auto* ReferenceMesh = NewObject<USkeletalMesh>();
	{
		FReferenceSkeletonModifier Modifier(ReferenceMesh->GetRefSkeleton(), Skeleton);
		for (const FREMotionBone& Bone : List.Clips[0].Bones)
		{
			const FTransform3f SourceLocal(Bone.Rotation, Bone.Translation, Bone.Scale);
			Modifier.Add(FMeshBoneInfo(RE2UE::BoneNameToUE(Bone.Name), Bone.Name, Bone.ParentIndex), RE2UE::ConvertBoneTransformToUE(SourceLocal.ToMatrixWithScale()));
		}
	}
	ReferenceMesh->SetSkeleton(Skeleton);
	TArray<FString> Warnings;
	if (!TestTrue(TEXT("Build native source skeleton"), Skeleton->MergeAllBonesToBoneTree(ReferenceMesh, false)) ||
	    !TestTrue(TEXT("Source animation maps to its full hierarchy"), RE2UE::CheckAnimationSkeleton(List.Clips[0], Skeleton, Error, Warnings)) ||
	    !TestTrue(TEXT("No branches or tracks omitted"), Warnings.IsEmpty()))
	{
		return false;
	}
	const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
	FSavePackageArgs Save;
	Save.TopLevelFlags = RF_Public | RF_Standalone;
	return TestTrue(TEXT("Save independent face Skeleton"), UPackage::SavePackage(Package, Skeleton, *Filename, Save));
}
