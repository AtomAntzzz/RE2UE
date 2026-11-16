#include "Formats/REMotlistReader.h"
#include "Import/REAssetBuilder.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Animation/Skeleton.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/MemStack.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	FString MotionOfflineDirectory()
	{
		return IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motion-offline-2026-11-17");
	}

	bool SaveMotionOfflineReport(const FString& Name, const TSharedRef<FJsonObject>& Report)
	{
		IFileManager::Get().MakeDirectory(*MotionOfflineDirectory(), true);
		FString Json;
		return FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json)) && FFileHelper::SaveStringToFile(Json, *(MotionOfflineDirectory() / Name));
	}

	TArray<FTransform> MotionOfflineCompressedPose(UAnimSequence* Sequence, USkeletalMesh* Mesh, double Seconds)
	{
		FMemMark Mark(FMemStack::Get());
		TArray<FBoneIndexType> BoneIndices;
		for (int32 Bone = 0; Bone < Mesh->GetRefSkeleton().GetNum(); ++Bone)
		{
			BoneIndices.Add(Bone);
		}
		FBoneContainer RequiredBones;
		RequiredBones.InitializeTo(BoneIndices, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll), *Mesh);
		FCompactPose Pose;
		FBlendedCurve Curve;
		UE::Anim::FStackAttributeContainer Attributes;
		Pose.SetBoneContainer(&RequiredBones);
		Curve.InitFrom(RequiredBones);
		FAnimationPoseData PoseData(Pose, Curve, Attributes);
		FAnimExtractContext Context(Seconds, false);
		Context.bEnforceCompressedDataSampling = true;
		Sequence->GetAnimationPose(PoseData, Context);
		TArray<FTransform> Result;
		for (int32 Bone = 0; Bone < BoneIndices.Num(); ++Bone)
		{
			Result.Add(Pose[FCompactPoseBoneIndex(Bone)]);
		}
		return Result;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionOfflineImportTest, "RE2UE.AnimationOffline.RealImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionOfflineImportTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("DD2 source root configured"), Root.IsEmpty()))
	{
		return false;
	}
	FREOperationRequest Request;
	Request.LibraryId = TEXT("DD2");
	Request.BindingId = TEXT("DD2OfflineMotionAcceptance");
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/MotionOffline_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	FREPreparedAsset MeshPrepared;
	MeshPrepared.Type = TEXT("mesh");
	MeshPrepared.LogicalPath = TEXT("character/ch/ch53_001/ch53_001.mesh");
	MeshPrepared.Source = Root / TEXT("natives/stm") / (MeshPrepared.LogicalPath + TEXT(".260421070"));
	TArray<uint8> Bytes;
	FString Error;
	if (!TestTrue(TEXT("Load original ch53_001 geometry"), FFileHelper::LoadFileToArray(Bytes, *MeshPrepared.Source)) ||
	    !TestTrue(TEXT("Read original ch53_001 geometry"), RE2UE::ReadMesh(Bytes, MeshPrepared.Source, MeshPrepared.Mesh, Error)))
	{
		AddError(Error);
		return false;
	}
	TestTrue(TEXT("Source character has a skeleton and geometry"), !MeshPrepared.Mesh.Bones.IsEmpty() && !MeshPrepared.Mesh.LODs.IsEmpty());
	// Use the existing default material path; this acceptance concerns motion and
	// skinning, not the unrelated MDF/texture dependency graph.
	for (const FString& Name : MeshPrepared.Mesh.Materials)
	{
		FREPreparedMaterial Material;
		Material.Data.Name = Name;
		MeshPrepared.Materials.Add(MoveTemp(Material));
	}
	TSet<FString> Completed;
	FREItemResult MeshResult;
	if (!TestTrue(TEXT("Import character with its source Skeleton"), RE2UE::ImportPrepared(MeshPrepared, Request, Completed, MeshResult)))
	{
		for (const auto& Issue : MeshResult.Issues)
		{
			AddError(Issue.Message);
		}
		return false;
	}
	auto* Mesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(MeshResult.MainAsset));
	if (!TestNotNull(TEXT("Imported character mesh"), Mesh) || !TestNotNull(TEXT("Imported character Skeleton"), Mesh->GetSkeleton()))
	{
		return false;
	}
	USkeleton* Skeleton = Mesh->GetSkeleton();
	const TArray<FTransform> ReferencePose = Skeleton->GetReferenceSkeleton().GetRefBonePose();
	Request.AnimationSkeleton = Skeleton->GetPathName();
	FREPreparedAsset Prepared;
	Prepared.Type = TEXT("motlist");
	Prepared.LogicalPath = TEXT("animation/ch/ch53/motlist/ch53_001_dmg.motlist");
	Prepared.Source = Root / TEXT("natives/stm") / (Prepared.LogicalPath + TEXT(".1057"));
	FREMotionList SourceList;
	if (!TestTrue(TEXT("Load original recovered motion source"), FFileHelper::LoadFileToArray(Bytes, *Prepared.Source)) ||
	    !TestTrue(TEXT("Decode original recovered motion source"), RE2UE::ReadMotlist(Bytes, Prepared.Source, SourceList, Error)))
	{
		AddError(Error);
		return false;
	}
	const FREMotionClip* SourceClip = SourceList.Clips.FindByPredicate([](const FREMotionClip& Clip) { return Clip.Name == TEXT("ch53_001_com_fall_loop_vertical"); });
	if (!TestNotNull(TEXT("XY24 recovered action is playable source data"), SourceClip))
	{
		return false;
	}
	Prepared.Motions.Name = SourceList.Name;
	Prepared.Motions.Clips.Add(*SourceClip);
	const FREMotionClip& Clip = Prepared.Motions.Clips[0];
	TestEqual(TEXT("Real source endpoint"), Clip.EndFrame, 50.f);
	TestEqual(TEXT("Real source frame rate"), Clip.FrameRate, 60.f);
	const FREMotionTrack* RootTrack = Clip.Tracks.FindByPredicate([](const FREMotionTrack& Track) { return Track.BoneHash == 0xaba7de3c; });
	if (!TestNotNull(TEXT("Recovered source root track"), RootTrack) || !TestEqual(TEXT("All sparse XY24 source keys"), RootTrack->Translations.Num(), 26))
	{
		return false;
	}
	const auto Targets = RE2UE::Targets(Prepared, Request);
	if (!TestEqual(TEXT("One selected alias produces one animation target"), Targets.Num(), 1))
	{
		return false;
	}
	FREItemResult Result;
	Completed.Reset();
	if (!TestTrue(TEXT("Import recovered XY24 action"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		for (const auto& Issue : Result.Issues)
		{
			AddError(Issue.Message);
		}
		return false;
	}
	auto* Sequence = Cast<UAnimSequence>(RE2UE::ExistingAsset(Targets[0].Package));
	if (!TestNotNull(TEXT("Recovered native AnimSequence"), Sequence))
	{
		return false;
	}
	Sequence->WaitOnExistingCompression();
	TestTrue(TEXT("Recovered animation compression is valid"), Sequence->IsCompressedDataValid());
	TestTrue(TEXT("Recovered animation is saved"), FPackageName::DoesPackageExist(Targets[0].Package));
	TestEqual(TEXT("Original character Skeleton is used"), Sequence->GetSkeleton(), Skeleton);
	const IAnimationDataModel* Model = Sequence->GetDataModel();
	TestEqual(TEXT("All source frames including endpoint are authored"), Model->GetNumberOfKeys(), 51);
	TestEqual(TEXT("Source frame rate retained"), Model->GetFrameRate(), FFrameRate(60, 1));
	const int32 RootBone = Mesh->GetRefSkeleton().FindBoneIndex(TEXT("root"));
	if (!TestTrue(TEXT("Source root exists on the imported character"), RootBone != INDEX_NONE))
	{
		return false;
	}
	// Independently calculated from the source XY24 bytes and their sparse times,
	// including interpolation at frame 25, then RE(x,y,z)->UE(-x,z,y)*100.
	const FVector ExpectedRoot[] = {
	    FVector(-17.0695647513, 727.7522563934, 374.2420673370), FVector(-17.0695647513, 727.7522563934, -141.3505531308), FVector(-17.0695647513, 727.7522563934, -718.3787822723)};
	TArray<TSharedPtr<FJsonValue>> Samples;
	for (int32 Sample = 0; Sample < 3; ++Sample)
	{
		const double Seconds = Sample * 25. / 60.;
		const TArray<FTransform> Pose = MotionOfflineCompressedPose(Sequence, Mesh, Seconds);
		const FTransform AuthoredRoot = Model->EvaluateBoneTrackTransform(TEXT("root"), FFrameTime(Sample * 25), EAnimInterpolationType::Linear);
		TestTrue(TEXT("Authored XY24 root agrees with independent source sample"), AuthoredRoot.GetTranslation().Equals(ExpectedRoot[Sample], 0.001));
		TestTrue(TEXT("Compressed XY24 root agrees with source within 0.2cm"), Pose[RootBone].GetTranslation().Equals(ExpectedRoot[Sample], 0.2));
		double MaxPositionError = 0, MaxRotationError = 0;
		TArray<TSharedPtr<FJsonValue>> Poses;
		for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
		{
			const FTransform& Transform = Pose[Bone];
			TestFalse(TEXT("Compressed source pose remains finite"), Transform.ContainsNaN());
			const FName BoneName = Mesh->GetRefSkeleton().GetBoneName(Bone);
			if (Model->IsValidBoneTrackName(BoneName))
			{
				const FTransform Raw = Model->EvaluateBoneTrackTransform(BoneName, Model->GetFrameRate().AsFrameTime(Seconds), EAnimInterpolationType::Linear);
				MaxPositionError = FMath::Max(MaxPositionError, FVector::Distance(Raw.GetTranslation(), Transform.GetTranslation()));
				MaxRotationError = FMath::Max(MaxRotationError, Raw.GetRotation().AngularDistance(Transform.GetRotation()));
			}
			const FVector T = Transform.GetTranslation(), S = Transform.GetScale3D();
			const FQuat Q = Transform.GetRotation();
			TArray<TSharedPtr<FJsonValue>> Components;
			for (double Value : {T.X, T.Y, T.Z, Q.X, Q.Y, Q.Z, Q.W, S.X, S.Y, S.Z})
			{
				Components.Add(MakeShared<FJsonValueNumber>(Value));
			}
			Poses.Add(MakeShared<FJsonValueArray>(Components));
		}
		TestTrue(TEXT("Compressed positions match authored source keys within 0.2cm"), MaxPositionError < 0.2);
		TestTrue(TEXT("Compressed rotations match authored source keys within 0.01rad"), MaxRotationError < 0.01);
		auto Row = MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("seconds"), Seconds);
		Row->SetNumberField(TEXT("max_position_error_cm"), MaxPositionError);
		Row->SetNumberField(TEXT("max_rotation_error_radians"), MaxRotationError);
		Row->SetArrayField(TEXT("local_pose"), Poses);
		Samples.Add(MakeShared<FJsonValueObject>(Row));
	}
	TestEqual(TEXT("Skeleton reference pose count remains unchanged"), Skeleton->GetReferenceSkeleton().GetRefBonePose().Num(), ReferencePose.Num());
	for (int32 Bone = 0; Bone < ReferencePose.Num(); ++Bone)
	{
		TestTrue(TEXT("Skeleton reference pose remains unchanged"), Skeleton->GetReferenceSkeleton().GetRefBonePose()[Bone].Equals(ReferencePose[Bone], 0));
	}
	auto Animation = MakeShared<FJsonObject>();
	Animation->SetStringField(TEXT("object_path"), Sequence->GetPathName());
	Animation->SetStringField(TEXT("source_clip"), Clip.Name);
	Animation->SetNumberField(TEXT("source_slot"), Clip.SlotIndex);
	Animation->SetNumberField(TEXT("keys"), Model->GetNumberOfKeys());
	Animation->SetNumberField(TEXT("tracks"), Model->GetNumBoneTracks());
	Animation->SetNumberField(TEXT("duration"), Sequence->GetPlayLength());
	Animation->SetArrayField(TEXT("compressed_samples"), Samples);
	auto Manifest = MakeShared<FJsonObject>();
	Manifest->SetStringField(TEXT("mesh"), Mesh->GetPathName());
	Manifest->SetStringField(TEXT("skeleton"), Skeleton->GetPathName());
	Manifest->SetStringField(TEXT("mesh_source"), MeshPrepared.Source);
	Manifest->SetStringField(TEXT("motlist_source"), Prepared.Source);
	Manifest->SetStringField(TEXT("target_folder"), Request.FlatTarget);
	Manifest->SetNumberField(TEXT("import_process_id"), FPlatformProcess::GetCurrentProcessId());
	Manifest->SetArrayField(TEXT("animations"), {MakeShared<FJsonValueObject>(Animation)});
	TArray<TSharedPtr<FJsonValue>> Bones;
	for (const auto& Bone : MeshPrepared.Mesh.Bones)
	{
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("name"), Bone.Name);
		Row->SetNumberField(TEXT("parent"), Bone.Parent);
		Bones.Add(MakeShared<FJsonValueObject>(Row));
	}
	Manifest->SetArrayField(TEXT("source_mesh_bones"), Bones);
	TestTrue(TEXT("Save recovered animation manifest for reload and rendering"), SaveMotionOfflineReport(TEXT("real-import-manifest.json"), Manifest));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionOfflineReloadTest, "RE2UE.AnimationOfflineReload.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionOfflineReloadTest::RunTest(const FString&)
{
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read recovered animation manifest"), FFileHelper::LoadFileToString(Json, *(MotionOfflineDirectory() / TEXT("real-import-manifest.json")))) ||
	    !TestTrue(TEXT("Parse recovered animation manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest)))
	{
		return false;
	}
	if (!TestNotEqual(TEXT("Reload runs in a new Editor process"), FPlatformProcess::GetCurrentProcessId(), uint32(Manifest->GetNumberField(TEXT("import_process_id")))))
	{
		return false;
	}
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *Manifest->GetStringField(TEXT("mesh")));
	auto* Skeleton = LoadObject<USkeleton>(nullptr, *Manifest->GetStringField(TEXT("skeleton")));
	if (!TestNotNull(TEXT("Reload recovered character mesh"), Mesh) || !TestNotNull(TEXT("Reload original character Skeleton"), Skeleton))
	{
		return false;
	}
	TestEqual(TEXT("Reloaded mesh uses saved Skeleton"), Mesh->GetSkeleton(), Skeleton);
	const auto& Bones = Manifest->GetArrayField(TEXT("source_mesh_bones"));
	if (!TestEqual(TEXT("Reloaded mesh keeps source bone count"), Mesh->GetRefSkeleton().GetNum(), Bones.Num()) ||
	    !TestEqual(TEXT("Reloaded Skeleton keeps source bone count"), Skeleton->GetReferenceSkeleton().GetNum(), Bones.Num()))
	{
		return false;
	}
	for (int32 I = 0; I < Bones.Num(); ++I)
	{
		const auto& Bone = Bones[I]->AsObject();
		TestEqual(TEXT("Reloaded source bone name"), Mesh->GetRefSkeleton().GetBoneName(I).ToString(), Bone->GetStringField(TEXT("name")));
		TestEqual(TEXT("Reloaded source parent chain"), Mesh->GetRefSkeleton().GetParentIndex(I), int32(Bone->GetNumberField(TEXT("parent"))));
	}
	int32 SampleCount = 0;
	for (const auto& AnimationValue : Manifest->GetArrayField(TEXT("animations")))
	{
		const auto& Animation = AnimationValue->AsObject();
		auto* Sequence = LoadObject<UAnimSequence>(nullptr, *Animation->GetStringField(TEXT("object_path")));
		if (!TestNotNull(TEXT("Reload recovered AnimSequence"), Sequence))
		{
			return false;
		}
		Sequence->WaitOnExistingCompression();
		TestTrue(TEXT("Reloaded compression is valid"), Sequence->IsCompressedDataValid());
		TestEqual(TEXT("Reloaded animation uses original Skeleton"), Sequence->GetSkeleton(), Skeleton);
		TestEqual(TEXT("Reloaded animation retains key count"), Sequence->GetDataModel()->GetNumberOfKeys(), int32(Animation->GetNumberField(TEXT("keys"))));
		TestEqual(TEXT("Reloaded animation retains track count"), Sequence->GetDataModel()->GetNumBoneTracks(), int32(Animation->GetNumberField(TEXT("tracks"))));
		for (const auto& SampleValue : Animation->GetArrayField(TEXT("compressed_samples")))
		{
			const auto& Sample = SampleValue->AsObject();
			const TArray<FTransform> Pose = MotionOfflineCompressedPose(Sequence, Mesh, Sample->GetNumberField(TEXT("seconds")));
			const auto& Expected = Sample->GetArrayField(TEXT("local_pose"));
			if (!TestEqual(TEXT("Every saved bone has a compressed pose"), Pose.Num(), Expected.Num()))
			{
				return false;
			}
			for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
			{
				const auto& C = Expected[Bone]->AsArray();
				const FTransform Transform(FQuat(C[3]->AsNumber(), C[4]->AsNumber(), C[5]->AsNumber(), C[6]->AsNumber()),
				    FVector(C[0]->AsNumber(), C[1]->AsNumber(), C[2]->AsNumber()),
				    FVector(C[7]->AsNumber(), C[8]->AsNumber(), C[9]->AsNumber()));
				TestTrue(TEXT("Reloaded compressed pose equals saved pose"), Pose[Bone].Equals(Transform, 0.0001));
			}
			++SampleCount;
		}
	}
	TestEqual(TEXT("First, middle and last poses reloaded"), SampleCount, 3);
	auto Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("mesh"), Mesh->GetPathName());
	Report->SetNumberField(TEXT("compressed_samples_checked"), SampleCount);
	Report->SetNumberField(TEXT("reload_process_id"), FPlatformProcess::GetCurrentProcessId());
	TestTrue(TEXT("Save fresh-process reload evidence"), SaveMotionOfflineReport(TEXT("real-reload.json"), Report));
	return true;
}
