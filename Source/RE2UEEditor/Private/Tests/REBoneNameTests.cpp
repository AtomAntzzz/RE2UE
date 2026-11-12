#include "Formats/REFormats.h"
#include "Import/REMeshBuilder.h"
#include "Import/REAssetBuilder.h"
#include "Import/REBoneNames.h"
#include "Import/REAnimationBuilder.h"
#include "Import/REChainBuilder.h"
#include "Formats/REMotlistReader.h"
#include "Formats/REChainReader.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "HAL/FileManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"

static const TCHAR* BoneNamePackage = TEXT("/Game/RE2UEAcceptance/BoneNames/SK_sm51_161_00");

static bool CheckSourceBones(FAutomationTestBase& Test, const USkeletalMesh* Asset)
{
    const auto& MeshRef = Asset->GetRefSkeleton();
    const auto& SkeletonRef = Asset->GetSkeleton()->GetReferenceSkeleton();
    if (!Test.TestEqual(TEXT("All source bones retained"), MeshRef.GetRawBoneNum(), 14) ||
        !Test.TestEqual(TEXT("Skeleton contains every bone"), SkeletonRef.GetRawBoneNum(), 14)) return false;
    const int32 Parents[] = {-1,0,1,2,3,1,5,6,1,8,9,1,11,12};
    for (int32 I = 0; I < 14; ++I)
    {
        const FString Name = I == 0 ? TEXT("root") : FString::Printf(TEXT("_%02d"), I - 1);
        Test.TestEqual(TEXT("Exact source bone name"), RE2UE::SourceBoneName(MeshRef.GetRawRefBoneInfo()[I]), Name);
        Test.TestEqual(TEXT("Serialized original bone name"), RE2UE::SourceBoneName(SkeletonRef.GetRawRefBoneInfo()[I]), Name);
        Test.TestEqual(TEXT("UE bone name"), MeshRef.GetBoneName(I).ToString(), I >= 11 ? TEXT("RE2UE") + Name : Name);
        Test.TestEqual(TEXT("Mesh parent"), MeshRef.GetRawParentIndex(I), Parents[I]);
        Test.TestEqual(TEXT("Skeleton parent"), SkeletonRef.GetRawParentIndex(I), Parents[I]);
        Test.TestEqual(TEXT("Skeleton name lookup"), SkeletonRef.FindRawBoneIndex(MeshRef.GetBoneName(I)), I);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBoneNameImportTest, "RE2UE.BoneNames.Import",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBoneNameImportTest::RunTest(const FString&)
{
    const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
    const FString Path = Root / TEXT("natives/stm/environment/props/sm5x/sm51/sm51_161/sm51_161_00.mesh.260421070");
    TArray<uint8> Bytes; FREMesh Mesh; FString Error;
    if (!TestTrue(TEXT("Read crash source"), FFileHelper::LoadFileToArray(Bytes, *Path))) return false;
    if (!TestTrue(TEXT("Read source MPLY mesh"), RE2UE::ReadMply(Bytes, Path, Mesh, Error))) { AddError(Error); return false; }
    TStrongObjectPtr<USkeletalMesh> Asset(Cast<USkeletalMesh>(RE2UE::ExistingAsset(BoneNamePackage)));
    if (!Asset) Asset.Reset(NewObject<USkeletalMesh>(CreatePackage(BoneNamePackage), TEXT("SK_sm51_161_00"), RF_Public | RF_Standalone));
    const TCHAR* SkeletonPackage = TEXT("/Game/RE2UEAcceptance/BoneNames/SKEL_sm51_161_00");
    TStrongObjectPtr<USkeleton> Skeleton(Cast<USkeleton>(RE2UE::ExistingAsset(SkeletonPackage)));
    if (!Skeleton) Skeleton.Reset(NewObject<USkeleton>(CreatePackage(SkeletonPackage), TEXT("SKEL_sm51_161_00"), RF_Public | RF_Standalone));
    TArray<UMaterialInterface*> Materials;
    Materials.Init(UMaterial::GetDefaultMaterial(MD_Surface), Mesh.Materials.Num());
    if (!TestTrue(TEXT("Build the previously crashing mesh"), RE2UE::BuildSkeletal(Asset.Get(), Skeleton.Get(), Mesh, Materials, Path, Error))) { AddError(Error); return false; }
    if (!CheckSourceBones(*this, Asset.Get())) return false;
    TestTrue(TEXT("Reimport using the existing Skeleton"), RE2UE::BuildSkeletal(Asset.Get(), Skeleton.Get(), Mesh, Materials, Path, Error, false));
    FREMotionClip Clip;
    Clip.FrameRate = 30;
    Clip.EndFrame = 1;
    for (const auto& Bone : Mesh.Bones)
    {
        auto& MotionBone = Clip.Bones.AddDefaulted_GetRef();
        MotionBone.Name = Bone.Name;
        MotionBone.ParentIndex = Bone.Parent;
    }
    TStrongObjectPtr<UAnimSequence> Animation(NewObject<UAnimSequence>());
    if (!TestTrue(TEXT("Animation accepts every original bone name"), RE2UE::BuildAnimation(Animation.Get(), Skeleton.Get(), Clip, Path, Error))) { AddError(Error); return false; }
    TestEqual(TEXT("All source animation bones mapped"), Animation->GetDataModel()->GetNumBoneTracks(), 14);
    Animation->WaitOnExistingCompression();
    FREChainFile Chain;
    Chain.Settings.AddDefaulted();
    auto& Group = Chain.Groups.AddDefaulted_GetRef();
    Group.SettingId = Chain.Settings[0].Id;
    Group.TerminateBoneName = TEXT("_12");
    Group.TerminateBoneHash = RE2UE::HashChainBoneName(Group.TerminateBoneName);
    Group.Nodes.SetNum(3);
    TArray<FString> Warnings;
    TestTrue(TEXT("Chain terminal name preserves numeric-only names"), RE2UE::CheckChainMesh(Chain, Asset.Get(), Error, Warnings));
    Group.TerminateBoneName.Reset();
    TestTrue(TEXT("Original chain hashes remain valid"), RE2UE::CheckChainMesh(Chain, Asset.Get(), Error, Warnings));
    TestEqual(TEXT("Ordinary numbered names keep existing FName identity"), RE2UE::BoneNameToUE(TEXT("Bone_10")), FName(TEXT("Bone_10")));
    auto Conflicting = Mesh;
    Conflicting.Bones[10].Name = TEXT("RE2UE_10");
    TestFalse(TEXT("Alias collision fails before modifying assets"), RE2UE::BuildSkeletal(Asset.Get(), Skeleton.Get(), Conflicting, Materials, Path, Error));
    if (!CheckSourceBones(*this, Asset.Get())) return false;
    for (UObject* Object : {static_cast<UObject*>(Skeleton.Get()), static_cast<UObject*>(Asset.Get())})
    {
        const FString Filename = FPackageName::LongPackageNameToFilename(Object->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
        FSavePackageArgs Args; Args.TopLevelFlags = RF_Public | RF_Standalone;
        if (!TestTrue(TEXT("Save asset"), UPackage::SavePackage(Object->GetOutermost(), Object, *Filename, Args))) return false;
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBoneNameReloadTest, "RE2UE.BoneNamesReload.Real",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBoneNameReloadTest::RunTest(const FString&)
{
    TStrongObjectPtr<USkeletalMesh> Asset(LoadObject<USkeletalMesh>(nullptr, BoneNamePackage));
    return TestNotNull(TEXT("Reload saved mesh"), Asset.Get()) && TestNotNull(TEXT("Reload saved skeleton"), Asset->GetSkeleton()) && CheckSourceBones(*this, Asset.Get());
}
