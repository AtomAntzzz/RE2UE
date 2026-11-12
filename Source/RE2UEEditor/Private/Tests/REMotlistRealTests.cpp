#include "Formats/REMotlistReader.h"
#include "Import/REAssetBuilder.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AttributesRuntime.h"
#include "Animation/Skeleton.h"
#include "AssetCompilingManager.h"
#include "BoneContainer.h"
#include "BonePose.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/MemStack.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"

namespace
{
FString MotlistAcceptanceDirectory()
{
	return IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motlist-2026-11-12");
}

bool SaveMotlistReport(const FString& Name, const TSharedRef<FJsonObject>& Object)
{
	const FString Directory = MotlistAcceptanceDirectory();
	IFileManager::Get().MakeDirectory(*Directory, true);
	FString Json;
	return FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Json)) &&
		FFileHelper::SaveStringToFile(Json, *(Directory / Name));
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistNativeSurveyTest, "RE2UE.Survey.Motlist",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistNativeSurveyTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Real source root configured"), Root.IsEmpty())) return false;
	TArray<FString> Sources;
	IFileManager::Get().FindFilesRecursive(Sources, *Root, TEXT("*.motlist.1057"), true, false);
	Sources.Sort();
	TestEqual(TEXT("Complete extracted DD2 MOTLIST population"), Sources.Num(), 2740);
	TMap<FString, TSharedPtr<FJsonObject>> Headers;
	FString HeaderJson;
	TArray<TSharedPtr<FJsonValue>> HeaderValues;
	const bool bHaveHeaders = FFileHelper::LoadFileToString(HeaderJson, *(MotlistAcceptanceDirectory() / TEXT("format/all-headers.json")));
	if (bHaveHeaders)
	{
		if (!TestTrue(TEXT("Independent header inventory is valid JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(HeaderJson), HeaderValues))) return false;
		for (const auto& Value : HeaderValues)
		{
			FString Path = Value->AsObject()->GetStringField(TEXT("path"));
			FPaths::NormalizeFilename(Path);
			Headers.Add(Path, Value->AsObject());
		}
		TestEqual(TEXT("Independent inventory covers source population"), Headers.Num(), Sources.Num());
	}
	int32 Containers = 0, Complete = 0, Partial = 0, Unsupported = 0, Empty = 0, Slots = 0, EmptySlots = 0, Clips = 0, Diagnostics = 0;
	TArray<TSharedPtr<FJsonValue>> Files;
	for (const FString& Source : Sources)
	{
		// Only metadata survives this iteration; decoded keys and input bytes are released.
		TArray<uint8> Bytes;
		FREMotionList List;
		FString Error;
		FString Relative = Source;
		FPaths::MakePathRelativeTo(Relative, *(Root + TEXT("/")));
		FPaths::NormalizeFilename(Relative);
		const bool bLoaded = FFileHelper::LoadFileToArray(Bytes, *Source);
		const bool bValid = bLoaded && RE2UE::ReadMotlist(Bytes, Source, List, Error);
		auto File = MakeShared<FJsonObject>();
		File->SetStringField(TEXT("path"), Relative);
		File->SetNumberField(TEXT("size"), Bytes.Num());
		File->SetBoolField(TEXT("container_valid"), bValid);
		File->SetStringField(TEXT("container_error"), bLoaded ? Error : TEXT("File read failed"));
		File->SetStringField(TEXT("name"), List.Name);
		File->SetNumberField(TEXT("slot_count"), List.SlotCount);
		File->SetNumberField(TEXT("null_slots"), List.EmptySlotCount);
		File->SetNumberField(TEXT("decoded_clips"), List.Clips.Num());
		const bool bEmpty = bValid && List.EmptySlotCount == List.SlotCount;
		const bool bComplete = bValid && !bEmpty && List.Diagnostics.IsEmpty() && List.Clips.Num() + List.EmptySlotCount == List.SlotCount;
		File->SetStringField(TEXT("support"), !bValid ? TEXT("invalid_container") : bEmpty ? TEXT("empty") : bComplete ? TEXT("complete") : List.Clips.IsEmpty() ? TEXT("unsupported") : TEXT("partial"));
		if (bValid)
		{
			++Containers;
			if (bEmpty) ++Empty; else if (bComplete) ++Complete; else if (List.Clips.IsEmpty()) ++Unsupported; else ++Partial;
			TestEqual(TEXT("Every nonempty slot is decoded or diagnosed: ") + Relative,
				List.Clips.Num() + List.EmptySlotCount + List.Diagnostics.Num(), List.SlotCount);
		}
		else AddError(TEXT("Container failure: ") + Relative + TEXT(": ") + Error);
		if (bHaveHeaders)
		{
			const auto* Header = Headers.Find(Relative);
			if (TestTrue(TEXT("Source exists in independent inventory: ") + Relative, Header != nullptr) && bValid)
			{
				TestEqual(TEXT("Slot count matches independent inventory: ") + Relative, List.SlotCount, int32((*Header)->GetNumberField(TEXT("slot_count"))));
				TestEqual(TEXT("Null slots match independent inventory: ") + Relative, List.EmptySlotCount, int32((*Header)->GetNumberField(TEXT("null_slots"))));
			}
		}
		TArray<TSharedPtr<FJsonValue>> ClipValues, DiagnosticValues;
		for (const auto& Clip : List.Clips)
		{
			auto Value = MakeShared<FJsonObject>();
			Value->SetNumberField(TEXT("slot"), Clip.SlotIndex);
			Value->SetNumberField(TEXT("motion_id"), Clip.MotionId);
			Value->SetStringField(TEXT("name"), Clip.Name);
			Value->SetNumberField(TEXT("bones"), Clip.Bones.Num());
			Value->SetNumberField(TEXT("tracks"), Clip.Tracks.Num());
			Value->SetNumberField(TEXT("end_frame"), Clip.EndFrame);
			Value->SetNumberField(TEXT("fps"), Clip.FrameRate);
			ClipValues.Add(MakeShared<FJsonValueObject>(Value));
		}
		for (const auto& Diagnostic : List.Diagnostics)
		{
			auto Value = MakeShared<FJsonObject>();
			Value->SetNumberField(TEXT("slot"), Diagnostic.SlotIndex);
			Value->SetStringField(TEXT("message"), Diagnostic.Message);
			DiagnosticValues.Add(MakeShared<FJsonValueObject>(Value));
		}
		File->SetArrayField(TEXT("clips"), ClipValues);
		File->SetArrayField(TEXT("diagnostics"), DiagnosticValues);
		Files.Add(MakeShared<FJsonValueObject>(File));
		Slots += List.SlotCount;
		EmptySlots += List.EmptySlotCount;
		Clips += List.Clips.Num();
		Diagnostics += List.Diagnostics.Num();
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("source_root"), Root);
	Report->SetBoolField(TEXT("independent_header_inventory_compared"), bHaveHeaders);
	Report->SetNumberField(TEXT("files"), Sources.Num());
	Report->SetNumberField(TEXT("valid_containers"), Containers);
	Report->SetNumberField(TEXT("complete_files"), Complete);
	Report->SetNumberField(TEXT("partial_files"), Partial);
	Report->SetNumberField(TEXT("unsupported_files"), Unsupported);
	Report->SetNumberField(TEXT("empty_files"), Empty);
	Report->SetNumberField(TEXT("slots"), Slots);
	Report->SetNumberField(TEXT("null_slots"), EmptySlots);
	Report->SetNumberField(TEXT("decoded_clips"), Clips);
	Report->SetNumberField(TEXT("diagnostics"), Diagnostics);
	Report->SetArrayField(TEXT("results"), Files);
	TestTrue(TEXT("Write full native survey report"), SaveMotlistReport(TEXT("native-survey.json"), Report));
	AddInfo(FString::Printf(TEXT("MOTLIST survey: %d files, %d valid containers, %d complete, %d partial, %d unsupported, %d clips, %d diagnostics"), Sources.Num(), Containers, Complete, Partial, Unsupported, Clips, Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistRealImportTest, "RE2UE.Animation.RealImport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistRealImportTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Real source root configured"), Root.IsEmpty())) return false;
	FREOperationRequest Request;
	Request.LibraryId = TEXT("DD2");
	Request.BindingId = TEXT("DD2RealAnimation");
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Motlist_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	AddInfo(TEXT("Real animation artifacts: ") + Request.FlatTarget);
	// Read the complete, unmodified character geometry. Material dependencies are
	// irrelevant to binding/playback; ImportPrepared supplies its normal default material.
	FREPreparedAsset MeshPrepared;
	MeshPrepared.Type = TEXT("mesh");
	MeshPrepared.LogicalPath = TEXT("character/ch/ch20_000/ch20_000.mesh");
	MeshPrepared.Source = Root / TEXT("natives/stm") / (MeshPrepared.LogicalPath + TEXT(".260421070"));
	TArray<uint8> MeshBytes;
	FString Error;
	if (!TestTrue(TEXT("Load actual ch20_000 mesh"), FFileHelper::LoadFileToArray(MeshBytes, *MeshPrepared.Source)) ||
		!TestTrue(TEXT("Read actual ch20_000 mesh"), RE2UE::ReadMesh(MeshBytes, MeshPrepared.Source, MeshPrepared.Mesh, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Character source has 105 bones"), MeshPrepared.Mesh.Bones.Num(), 105);
	TestTrue(TEXT("Character source has renderable geometry"), !MeshPrepared.Mesh.LODs[0].Vertices.IsEmpty() && !MeshPrepared.Mesh.LODs[0].SubMeshes.IsEmpty());
	for (const FString& Name : MeshPrepared.Mesh.Materials)
	{
		// Same default-material descriptor used by Prepare for a missing MDF slot.
		FREPreparedMaterial Material;
		Material.Data.Name = Name;
		MeshPrepared.Materials.Add(MoveTemp(Material));
	}
	TSet<FString> Completed;
	FREItemResult MeshResult;
	if (!TestTrue(TEXT("Import real mesh and its original Skeleton"), RE2UE::ImportPrepared(MeshPrepared, Request, Completed, MeshResult)))
	{
		for (const auto& Issue : MeshResult.Issues) AddError(Issue.Message);
		return false;
	}
	auto* Mesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(MeshResult.MainAsset));
	if (!TestNotNull(TEXT("Persisted real skeletal mesh"), Mesh) || !TestNotNull(TEXT("Mesh-created Skeleton"), Mesh->GetSkeleton())) return false;
	USkeleton* Skeleton = Mesh->GetSkeleton();
	Request.AnimationSkeleton = Skeleton->GetPathName();
	TestTrue(TEXT("Skeletal mesh saved"), FPackageName::DoesPackageExist(Mesh->GetOutermost()->GetName()));
	TestTrue(TEXT("Skeleton saved"), FPackageName::DoesPackageExist(Skeleton->GetOutermost()->GetName()));
	const TArray<FTransform> OriginalReferencePose = Skeleton->GetReferenceSkeleton().GetRefBonePose();
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions.Add(TEXT("MOTLIST_VERSION"), TEXT("1057"));
	FRESourceBinding Binding;
	Binding.Id = Request.BindingId;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Root;
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("animation/ch/ch20/motlist/ch20_000_comlu.motlist");
	Entry.Type = TEXT("motlist");
	FREPreparedAsset Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Real MOTLIST prepares"), Prepared.Result.Outcome, EREItemOutcome::Validated))
	{
		for (const auto& Issue : Prepared.Result.Issues) AddError(Issue.Message);
		return false;
	}
	if (!TestEqual(TEXT("Both real motions decode"), Prepared.Motions.Clips.Num(), 2)) return false;
	TestEqual(TEXT("No source motions omitted"), Prepared.Motions.Diagnostics.Num(), 0);
	const auto Targets = RE2UE::Targets(Prepared, Request);
	if (!TestEqual(TEXT("Two actual clips produce two targets"), Targets.Num(), 2)) return false;
	for (const auto& Target : Targets) TestTrue(TEXT("Animation target prefix"), FPackageName::GetShortName(Target.Package).StartsWith(TEXT("A_")));
	// Save only the last motion first. This reproduces the historical partial-import
	// failure where an existing main target hid a missing earlier motion.
	FREPreparedAsset PartialPrepared = Prepared;
	PartialPrepared.Motions.Clips.RemoveAt(0);
	FREItemResult PartialResult = PartialPrepared.Result;
	Completed.Reset();
	if (!TestTrue(TEXT("Create an actually partial existing import"), RE2UE::ImportPrepared(PartialPrepared, Request, Completed, PartialResult)))
	{
		for (const auto& Issue : PartialResult.Issues) AddError(Issue.Message);
		return false;
	}
	TestFalse(TEXT("Earlier motion genuinely absent"), FPackageName::DoesPackageExist(Targets[0].Package));
	auto* ExistingLast = Cast<UAnimSequence>(RE2UE::ExistingAsset(Targets[1].Package));
	if (!TestNotNull(TEXT("Last motion exists before completing import"), ExistingLast)) return false;
	FREItemResult Result = Prepared.Result;
	Completed.Reset();
	if (!TestTrue(TEXT("Complete missing motion when last target already exists"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		for (const auto& Issue : Result.Issues) AddError(Issue.Message);
		return false;
	}
	TestEqual(TEXT("Partial import is completed, not skipped"), Result.Outcome, EREItemOutcome::Imported);
	TestEqual(TEXT("Existing animation object is preserved"), RE2UE::ExistingAsset(Targets[1].Package), static_cast<UObject*>(ExistingLast));
	ExistingLast->GetController().SetFrameRate(FFrameRate(15, 1), false);
	Result = Prepared.Result;
	Completed.Reset();
	TestTrue(TEXT("Repeat import without Override"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestEqual(TEXT("Complete import is skipped without Override"), Result.Outcome, EREItemOutcome::Skipped);
	TestEqual(TEXT("Skip preserves edited existing frame rate"), ExistingLast->GetDataModel()->GetFrameRate(), FFrameRate(15, 1));
	Request.bReplaceExisting = true;
	Result = Prepared.Result;
	Completed.Reset();
	if (!TestTrue(TEXT("Override rewrites actual animations"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	TestEqual(TEXT("Override restores source frame rate"), ExistingLast->GetDataModel()->GetFrameRate(), FFrameRate(FMath::RoundToInt(Prepared.Motions.Clips[1].FrameRate), 1));
	auto Manifest = MakeShared<FJsonObject>();
	Manifest->SetStringField(TEXT("source_root"), Root);
	Manifest->SetStringField(TEXT("mesh_source"), MeshPrepared.Source);
	Manifest->SetStringField(TEXT("motlist_source"), Prepared.Source);
	Manifest->SetStringField(TEXT("target_folder"), Request.FlatTarget);
	Manifest->SetStringField(TEXT("mesh"), Mesh->GetPathName());
	Manifest->SetStringField(TEXT("skeleton"), Skeleton->GetPathName());
	TArray<TSharedPtr<FJsonValue>> BoneValues;
	for (const auto& Bone : MeshPrepared.Mesh.Bones)
	{
		auto Value = MakeShared<FJsonObject>();
		Value->SetStringField(TEXT("name"), Bone.Name);
		Value->SetNumberField(TEXT("parent"), Bone.Parent);
		BoneValues.Add(MakeShared<FJsonValueObject>(Value));
	}
	Manifest->SetArrayField(TEXT("source_mesh_bones"), BoneValues);
	TArray<TSharedPtr<FJsonValue>> AnimationValues;
	bool bAnyPoseChanges = false;
	for (int32 Index = 0; Index < Targets.Num(); ++Index)
	{
		auto* Sequence = Cast<UAnimSequence>(RE2UE::ExistingAsset(Targets[Index].Package));
		if (!TestNotNull(TEXT("Native AnimSequence exists"), Sequence)) return false;
		TestTrue(TEXT("AnimSequence persisted to disk"), FPackageName::DoesPackageExist(Targets[Index].Package));
		TestEqual(TEXT("Animation shares the imported character Skeleton"), Sequence->GetSkeleton(), Skeleton);
		TestTrue(TEXT("Animation compressed data valid"), Sequence->IsCompressedDataValid());
		const FREMotionClip& Clip = Prepared.Motions.Clips[Index];
		const IAnimationDataModel* Model = Sequence->GetDataModel();
		TestEqual(TEXT("Every source frame has a native key including endpoint"), Model->GetNumberOfKeys(), FMath::Max(1, FMath::CeilToInt(Clip.EndFrame)) + 1);
		FMemMark Mark(FMemStack::Get());
		TArray<FBoneIndexType> BoneIndices;
		for (int32 Bone = 0; Bone < Mesh->GetRefSkeleton().GetNum(); ++Bone) BoneIndices.Add(Bone);
		FBoneContainer RequiredBones;
		RequiredBones.InitializeTo(BoneIndices, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll), *Mesh);
		TArray<FTransform> FirstPose;
		TArray<TSharedPtr<FJsonValue>> Samples;
		for (int32 Sample = 0; Sample < 4; ++Sample)
		{
			const double Time = Sample == 3 ? 0.5 / Clip.FrameRate : Sequence->GetPlayLength() * Sample / 2.;
			FCompactPose Pose;
			FBlendedCurve Curve;
			UE::Anim::FStackAttributeContainer Attributes;
			Pose.SetBoneContainer(&RequiredBones);
			Curve.InitFrom(RequiredBones);
			FAnimationPoseData PoseData(Pose, Curve, Attributes);
			FAnimExtractContext Context(Time, false);
			Context.bEnforceCompressedDataSampling = true;
			Sequence->GetAnimationPose(PoseData, Context);
			int32 Changed = 0;
			double MaxPositionError = 0, MaxRotationError = 0;
			TArray<TSharedPtr<FJsonValue>> PoseValues;
			for (int32 Bone = 0; Bone < BoneIndices.Num(); ++Bone)
			{
				const FTransform& Transform = Pose[FCompactPoseBoneIndex(Bone)];
				TestFalse(TEXT("Compressed transform is finite"), Transform.ContainsNaN());
				const FVector Translation = Transform.GetTranslation(), Scale = Transform.GetScale3D();
				const FQuat Rotation = Transform.GetRotation();
				TArray<TSharedPtr<FJsonValue>> Components;
				for (const double Component : {Translation.X, Translation.Y, Translation.Z, Rotation.X, Rotation.Y, Rotation.Z, Rotation.W, Scale.X, Scale.Y, Scale.Z})
					Components.Add(MakeShared<FJsonValueNumber>(Component));
				PoseValues.Add(MakeShared<FJsonValueArray>(Components));
				if (Sample == 0) FirstPose.Add(Transform);
				else if (!Transform.Equals(FirstPose[Bone], 0.0001)) ++Changed;
				const FName BoneName = Mesh->GetRefSkeleton().GetBoneName(Bone);
				if (Model->IsValidBoneTrackName(BoneName))
				{
					const FTransform Raw = Model->EvaluateBoneTrackTransform(BoneName, Model->GetFrameRate().AsFrameTime(Time), EAnimInterpolationType::Linear);
					MaxPositionError = FMath::Max(MaxPositionError, FVector::Distance(Raw.GetTranslation(), Transform.GetTranslation()));
					MaxRotationError = FMath::Max(MaxRotationError, Raw.GetRotation().AngularDistance(Transform.GetRotation()));
				}
			}
			TestTrue(TEXT("Compressed translation agrees with authored keys within 0.2cm"), MaxPositionError < 0.2);
			TestTrue(TEXT("Compressed rotation agrees with authored keys within 0.01rad"), MaxRotationError < 0.01);
			bAnyPoseChanges |= Changed > 0;
			auto SampleValue = MakeShared<FJsonObject>();
			SampleValue->SetNumberField(TEXT("seconds"), Time);
			SampleValue->SetNumberField(TEXT("bones_changed_from_first"), Changed);
			SampleValue->SetNumberField(TEXT("max_position_error_cm"), MaxPositionError);
			SampleValue->SetNumberField(TEXT("max_rotation_error_radians"), MaxRotationError);
			SampleValue->SetArrayField(TEXT("local_pose"), PoseValues);
			Samples.Add(MakeShared<FJsonValueObject>(SampleValue));
		}
		auto Animation = MakeShared<FJsonObject>();
		Animation->SetStringField(TEXT("object_path"), Sequence->GetPathName());
		Animation->SetStringField(TEXT("source_clip"), Clip.Name);
		Animation->SetNumberField(TEXT("source_slot"), Clip.SlotIndex);
		Animation->SetNumberField(TEXT("keys"), Model->GetNumberOfKeys());
		Animation->SetNumberField(TEXT("tracks"), Model->GetNumBoneTracks());
		Animation->SetNumberField(TEXT("duration"), Sequence->GetPlayLength());
		Animation->SetArrayField(TEXT("compressed_samples"), Samples);
		AnimationValues.Add(MakeShared<FJsonValueObject>(Animation));
	}
	TestTrue(TEXT("Real compressed playback changes pose across first, middle and final sample"), bAnyPoseChanges);
	TestEqual(TEXT("Animation import does not change original Skeleton bone count"), Skeleton->GetReferenceSkeleton().GetRefBonePose().Num(), OriginalReferencePose.Num());
	for (int32 Bone = 0; Bone < OriginalReferencePose.Num(); ++Bone)
		TestTrue(TEXT("Animation import preserves original character reference pose"), Skeleton->GetReferenceSkeleton().GetRefBonePose()[Bone].Equals(OriginalReferencePose[Bone], 0.));
	Manifest->SetArrayField(TEXT("animations"), AnimationValues);
	TestTrue(TEXT("Save real artifact paths for fresh-process reload and visual inspection"), SaveMotlistReport(TEXT("real-import-manifest.json"), Manifest));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistRealReloadTest, "RE2UE.AnimationReload.Real",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistRealReloadTest::RunTest(const FString&)
{
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read real import manifest"), FFileHelper::LoadFileToString(Json, *(MotlistAcceptanceDirectory() / TEXT("real-import-manifest.json")))) ||
		!TestTrue(TEXT("Parse real import manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest))) return false;
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *Manifest->GetStringField(TEXT("mesh")));
	auto* Skeleton = LoadObject<USkeleton>(nullptr, *Manifest->GetStringField(TEXT("skeleton")));
	if (!TestNotNull(TEXT("Reload saved real character mesh"), Mesh) || !TestNotNull(TEXT("Reload saved real character Skeleton"), Skeleton)) return false;
	TestEqual(TEXT("Reloaded mesh shares saved Skeleton"), Mesh->GetSkeleton(), Skeleton);
	const auto& SourceBones = Manifest->GetArrayField(TEXT("source_mesh_bones"));
	if (!TestEqual(TEXT("Reloaded mesh retains source bone count"), Mesh->GetRefSkeleton().GetNum(), SourceBones.Num()) ||
		!TestEqual(TEXT("Reloaded Skeleton retains source bone count"), Skeleton->GetReferenceSkeleton().GetNum(), SourceBones.Num())) return false;
	for (int32 Bone = 0; Bone < SourceBones.Num(); ++Bone)
	{
		const auto& Source = SourceBones[Bone]->AsObject();
		const FString Name = Source->GetStringField(TEXT("name"));
		const int32 Parent = int32(Source->GetNumberField(TEXT("parent")));
		TestEqual(TEXT("Reloaded mesh bone name"), Mesh->GetRefSkeleton().GetBoneName(Bone).ToString(), Name);
		TestEqual(TEXT("Reloaded mesh parent chain"), Mesh->GetRefSkeleton().GetParentIndex(Bone), Parent);
		TestEqual(TEXT("Reloaded Skeleton bone name"), Skeleton->GetReferenceSkeleton().GetBoneName(Bone).ToString(), Name);
		TestEqual(TEXT("Reloaded Skeleton parent chain"), Skeleton->GetReferenceSkeleton().GetParentIndex(Bone), Parent);
	}
	int32 SamplesChecked = 0;
	for (const auto& AnimationValue : Manifest->GetArrayField(TEXT("animations")))
	{
		const auto& Animation = AnimationValue->AsObject();
		auto* Sequence = LoadObject<UAnimSequence>(nullptr, *Animation->GetStringField(TEXT("object_path")));
		if (!TestNotNull(TEXT("Reload saved native AnimSequence"), Sequence)) return false;
		TestEqual(TEXT("Reloaded animation uses original Skeleton"), Sequence->GetSkeleton(), Skeleton);
		Sequence->WaitOnExistingCompression();
		TestTrue(TEXT("Reloaded compressed animation data valid"), Sequence->IsCompressedDataValid());
		TestEqual(TEXT("Reloaded animation retains keys"), Sequence->GetDataModel()->GetNumberOfKeys(), int32(Animation->GetNumberField(TEXT("keys"))));
		TestEqual(TEXT("Reloaded animation retains tracks"), Sequence->GetDataModel()->GetNumBoneTracks(), int32(Animation->GetNumberField(TEXT("tracks"))));
		FMemMark Mark(FMemStack::Get());
		TArray<FBoneIndexType> BoneIndices;
		for (int32 Bone = 0; Bone < SourceBones.Num(); ++Bone) BoneIndices.Add(Bone);
		FBoneContainer RequiredBones;
		RequiredBones.InitializeTo(BoneIndices, UE::Anim::FCurveFilterSettings(UE::Anim::ECurveFilterMode::DisallowAll), *Mesh);
		const auto& Samples = Animation->GetArrayField(TEXT("compressed_samples"));
		TestEqual(TEXT("First, middle, last and half-frame samples saved"), Samples.Num(), 4);
		for (const auto& SampleValue : Samples)
		{
			const auto& Sample = SampleValue->AsObject();
			FCompactPose Pose;
			FBlendedCurve Curve;
			UE::Anim::FStackAttributeContainer Attributes;
			Pose.SetBoneContainer(&RequiredBones);
			Curve.InitFrom(RequiredBones);
			FAnimationPoseData PoseData(Pose, Curve, Attributes);
			FAnimExtractContext Context(Sample->GetNumberField(TEXT("seconds")), false);
			Context.bEnforceCompressedDataSampling = true;
			Sequence->GetAnimationPose(PoseData, Context);
			const auto& ExpectedPose = Sample->GetArrayField(TEXT("local_pose"));
			if (!TestEqual(TEXT("Manifest contains every character bone pose"), ExpectedPose.Num(), BoneIndices.Num())) return false;
			for (int32 Bone = 0; Bone < BoneIndices.Num(); ++Bone)
			{
				const auto& C = ExpectedPose[Bone]->AsArray();
				if (!TestEqual(TEXT("Manifest contains complete TRS"), C.Num(), 10)) return false;
				const FTransform Expected(FQuat(C[3]->AsNumber(), C[4]->AsNumber(), C[5]->AsNumber(), C[6]->AsNumber()),
					FVector(C[0]->AsNumber(), C[1]->AsNumber(), C[2]->AsNumber()), FVector(C[7]->AsNumber(), C[8]->AsNumber(), C[9]->AsNumber()));
				TestTrue(TEXT("Fresh compressed playback matches saved real pose"), Pose[FCompactPoseBoneIndex(Bone)].Equals(Expected, 0.0001));
			}
			++SamplesChecked;
		}
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("mesh"), Mesh->GetPathName());
	Report->SetStringField(TEXT("skeleton"), Skeleton->GetPathName());
	Report->SetNumberField(TEXT("compressed_samples_checked"), SamplesChecked);
	TestTrue(TEXT("Save reload verification report"), SaveMotlistReport(TEXT("real-reload.json"), Report));
	return true;
}
