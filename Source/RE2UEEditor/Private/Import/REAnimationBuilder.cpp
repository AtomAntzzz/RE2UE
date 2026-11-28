#include "Import/REAnimationBuilder.h"
#include "Import/REBoneNames.h"
#include "Import/RECoordinates.h"
#include "Formats/REMotlistReader.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/Skeleton.h"
#include "EditorFramework/AssetImportData.h"

namespace
{
FTransform ConvertLocal(const FVector3f& Translation, const FQuat4f& Rotation, const FVector3f& Scale)
{
	// Keeping TRS separate preserves zero scales in animation keys.
	return FTransform(FQuat(RE2UE::ConvertRotationToUE(Rotation)),
	    FVector(RE2UE::ConvertPositionToUE(Translation)), FVector(Scale.X, Scale.Z, Scale.Y));
}

bool IsUnanimatedIdentityRoot(const FREMotionClip& Clip, int32 BoneIndex)
{
	const FREMotionBone& Bone = Clip.Bones[BoneIndex];
	return Bone.ParentIndex == INDEX_NONE && Bone.Translation == FVector3f::ZeroVector
	    && Bone.Rotation == FQuat4f::Identity && Bone.Scale == FVector3f::OneVector
	    && !Clip.Tracks.ContainsByPredicate([BoneIndex](const FREMotionTrack& Track) { return Track.BoneIndex == BoneIndex; });
}

bool SelectIndexedBranches(const FREMotionClip& Clip, const FReferenceSkeleton& Ref, TArray<int32>& TargetBones, int32& OmittedBones, FString& Error)
{
	TMap<int32, TArray<int32>> Candidates;
	for (int32 I = 0; I < TargetBones.Num(); ++I)
	{
		if (TargetBones[I] != INDEX_NONE)
		{
			Candidates.FindOrAdd(TargetBones[I]).Add(I);
		}
	}
	for (const auto& Pair : Candidates)
	{
		if (Pair.Value.Num() == 1)
		{
			continue;
		}
		auto MatchesHierarchy = [&](int32 Source)
		{
			int32 Target = Pair.Key;
			while (Target != INDEX_NONE)
			{
				if (Source == INDEX_NONE || TargetBones[Source] != Target)
				{
					return false;
				}
				Source = Clip.Bones[Source].ParentIndex;
				Target = Ref.GetRawParentIndex(Target);
			}
			return Source == INDEX_NONE || (TargetBones[Source] == INDEX_NONE && IsUnanimatedIdentityRoot(Clip, Source));
		};
		const TArray<int32> Matches = Pair.Value.FilterByPredicate(MatchesHierarchy);
		if (Matches.Num() != 1)
		{
			Error = FString::Printf(TEXT("Indexed source branches have %d matching hierarchies for target bone '%s'"), Matches.Num(), *Ref.GetBoneName(Pair.Key).ToString());
			return false;
		}
		for (const int32 Source : Pair.Value)
		{
			if (Source != Matches[0])
			{
				TargetBones[Source] = INDEX_NONE;
				++OmittedBones;
			}
		}
	}
	return true;
}

bool MapSkeleton(const FREMotionClip& Clip, const USkeleton* Skeleton,
    TArray<int32>& TargetBones, FString& Error, TArray<FString>& Warnings)
{
	if (!Skeleton)
	{
		Error = NSLOCTEXT("RE2UE", "AnimationSelectSkeleton", "Select a target Skeleton before importing animations").ToString();
		return false;
	}
	const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
	TargetBones.Init(INDEX_NONE, Clip.Bones.Num());
	int32 OmittedBones = 0;
	for (int32 I = 0; I < Clip.Bones.Num(); ++I)
	{
		const FREMotionBone& Bone = Clip.Bones[I];
		const int32 Target = Ref.FindRawBoneIndex(RE2UE::BoneNameToUE(Bone.Name));
		if (Target != INDEX_NONE)
		{
			// Track hashes have already been resolved against the original source bone table.
			// FName lookup alone is insufficient: it is case-insensitive.
			if (!Bone.Name.Equals(RE2UE::SourceBoneName(Ref.GetRawRefBoneInfo()[Target]), ESearchCase::CaseSensitive))
			{
				Error = FText::Format(NSLOCTEXT("RE2UE", "AnimationBoneCaseMismatch",
				    "Bone '{0}' differs in case from target bone '{1}'; exact source names are required"),
				    FText::FromString(Bone.Name), FText::FromName(Ref.GetBoneName(Target))).ToString();
				return false;
			}
			TargetBones[I] = Target;
		}
		else
		{
			++OmittedBones;
		}
	}
	if (!Clip.IndexedBranchSource.IsEmpty() && !SelectIndexedBranches(Clip, Ref, TargetBones, OmittedBones, Error))
	{
		return false;
	}

	for (int32 I = 0; I < Clip.Bones.Num(); ++I)
	{
		const int32 Target = TargetBones[I];
		if (Target == INDEX_NONE)
		{
			continue;
		}
		const FREMotionBone& Bone = Clip.Bones[I];
		const int32 Parent = Bone.ParentIndex == INDEX_NONE ? INDEX_NONE : TargetBones[Bone.ParentIndex];
		const int32 TargetParent = Ref.GetRawParentIndex(Target);
		const bool bMissingParent = Bone.ParentIndex != INDEX_NONE && Parent == INDEX_NONE;
		if (bMissingParent && TargetParent == INDEX_NONE && IsUnanimatedIdentityRoot(Clip, Bone.ParentIndex))
		{
			// The missing top-level transform is identity at every frame; the target root keeps its exact source-local keys.
			--OmittedBones;
		}
		else if (bMissingParent || TargetParent != Parent)
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "AnimationBoneParentMismatch",
			    "Bone '{0}' has a different or missing parent in the target Skeleton"), FText::FromString(Bone.Name)).ToString();
			return false;
		}
		// MOT bone-table transforms describe the action's default pose, not the mesh
		// neutral pose. Every matched source bone is written, including constant ones.
		if (Skeleton->GetBoneTranslationRetargetingMode(Target) != EBoneTranslationRetargetingMode::Animation)
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "AnimationRetargetModeMismatch",
			    "Bone '{0}' uses a translation retargeting mode other than Animation; importing without changing the Skeleton cannot guarantee source motion"),
			    FText::FromString(Bone.Name)).ToString();
			return false;
		}
	}
	if (OmittedBones == Clip.Bones.Num())
	{
		Error = NSLOCTEXT("RE2UE", "AnimationNoMappedBones", "No source animation bones map to the selected Skeleton").ToString();
		return false;
	}
	if (OmittedBones > 0)
	{
		int32 OmittedTracks = 0;
		for (const FREMotionTrack& Track : Clip.Tracks)
		{
			OmittedTracks += TargetBones[Track.BoneIndex] == INDEX_NONE ? 1 : 0;
		}
		Warnings.Add(FText::Format(NSLOCTEXT("RE2UE", "AnimationOmittedBranches",
		    "Target Skeleton omits {0} source bones in complete branches; skipped {1} animation tracks"),
		    FText::AsNumber(OmittedBones), FText::AsNumber(OmittedTracks)).ToString());
	}
	if (Clip.EndFrame == 0)
	{
		Warnings.Add(NSLOCTEXT("RE2UE", "AnimationConstantPoseDuration",
		    "Zero-duration source pose is represented by one constant UE frame interval").ToString());
	}
	else if (Clip.EndFrame != FMath::FloorToFloat(Clip.EndFrame))
	{
		Warnings.Add(FText::Format(NSLOCTEXT("RE2UE", "AnimationFractionalDuration",
		    "Fractional end frame {0} is rounded up to {1}; the last source pose is stored at the final UE key, extending duration by less than one source frame"),
		    FText::FromString(FString::Printf(TEXT("%.6f"), Clip.EndFrame)),
		    FText::AsNumber(FMath::CeilToInt(Clip.EndFrame))).ToString());
	}
	return true;
}

FVector3f Sample(const TArray<FREMotionVectorKey>& Keys, float Frame, int32& Cursor, const FVector3f& DefaultValue)
{
	if (Keys.IsEmpty())
	{
		return DefaultValue;
	}
	while (Cursor + 1 < Keys.Num() && Keys[Cursor + 1].Frame <= Frame)
	{
		++Cursor;
	}
	if (Frame <= Keys[Cursor].Frame || Cursor + 1 == Keys.Num())
	{
		return Keys[Cursor].Value;
	}
	const auto& A = Keys[Cursor];
	const auto& B = Keys[Cursor + 1];
	return FMath::Lerp(A.Value, B.Value, (Frame - A.Frame) / (B.Frame - A.Frame));
}

FQuat4f Sample(const TArray<FREMotionRotationKey>& Keys, float Frame, int32& Cursor, const FQuat4f& DefaultValue)
{
	if (Keys.IsEmpty())
	{
		return DefaultValue;
	}
	while (Cursor + 1 < Keys.Num() && Keys[Cursor + 1].Frame <= Frame)
	{
		++Cursor;
	}
	if (Frame <= Keys[Cursor].Frame || Cursor + 1 == Keys.Num())
	{
		return Keys[Cursor].Value;
	}
	const auto& A = Keys[Cursor];
	const auto& B = Keys[Cursor + 1];
	return FQuat4f::Slerp(A.Value, B.Value, (Frame - A.Frame) / (B.Frame - A.Frame)).GetNormalized();
}
}

void RE2UE::SampleMotionPose(const FREMotionClip& Clip, float Frame, TArray<FTransform>& Pose)
{
	Pose.Reset(Clip.Bones.Num());
	for (const FREMotionBone& Bone : Clip.Bones)
	{
		Pose.Add(ConvertLocal(Bone.Translation, Bone.Rotation, Bone.Scale));
	}
	for (const FREMotionTrack& Track : Clip.Tracks)
	{
		const auto& Bone = Clip.Bones[Track.BoneIndex];
		int32 PositionCursor = 0, RotationCursor = 0, ScaleCursor = 0;
		Pose[Track.BoneIndex] = ConvertLocal(Sample(Track.Translations, Frame, PositionCursor, Bone.Translation),
		    Sample(Track.Rotations, Frame, RotationCursor, Bone.Rotation), Sample(Track.Scales, Frame, ScaleCursor, Bone.Scale));
	}
	for (int32 I = 0; I < Pose.Num(); ++I)
	{
		const int32 Parent = Clip.Bones[I].ParentIndex;
		if (Parent != INDEX_NONE) Pose[I] *= Pose[Parent];
	}
}

bool RE2UE::CheckAnimationSkeleton(const FREMotionClip& Clip, const USkeleton* Skeleton,
    FString& Error, TArray<FString>& Warnings)
{
	TArray<int32> TargetBones;
	return MapSkeleton(Clip, Skeleton, TargetBones, Error, Warnings);
}

bool RE2UE::BuildAnimation(UAnimSequence* Asset, USkeleton* Skeleton, const FREMotionClip& Clip,
    const FString& Source, FString& Error, const FREAnimationImportSettings& Settings)
{
	const FVector2f Range = Clip.ImportFrameRange.IsSet() ? Clip.ImportFrameRange.GetValue() : FVector2f(0, Clip.EndFrame);
	if (!FMath::IsFinite(Range.X) || !FMath::IsFinite(Range.Y) || Range.X < 0 || Range.Y < Range.X || Range.Y > Clip.EndFrame)
	{
		Error = TEXT("Animation import sampling interval lies outside the source motion");
		return false;
	}
	TArray<int32> TargetBones;
	TArray<FString> Warnings;
	if (!MapSkeleton(Clip, Skeleton, TargetBones, Error, Warnings))
	{
		return false;
	}
	const int32 Rate = Settings.CustomSampleRate ? Settings.CustomSampleRate : FMath::RoundToInt(Clip.FrameRate);
	const double Intervals = (double(Range.Y) - Range.X) * Rate / Clip.FrameRate;
	if (Rate <= 0 || !FMath::IsFinite(Intervals) || Intervals > MAX_int32 - 1)
	{
		Error = TEXT("Animation sampling rate or frame count is out of range");
		return false;
	}
	Asset->bForceRootLock = Settings.bForceRootLock;
	Asset->RootMotionRootLock = Settings.RootMotionRootLock;
	Asset->bEnableRootMotion = Settings.bEnableRootMotion;
	Asset->SetSkeleton(Skeleton);
	IAnimationDataController& Controller = Asset->GetController();
	Controller.InitializeModel();
	// Use at least the one interval used by UE's own AnimSequence factory.
	// Zero-duration source poses are duplicated; fractional endings reach the last pose
	// at the next integer frame, with the duration difference reported during preflight.
	const int32 NumFrames = FMath::Max(1, FMath::CeilToInt32(Intervals));
	TArray<const FREMotionTrack*> TracksByBone;
	TracksByBone.Init(nullptr, Clip.Bones.Num());
	for (const FREMotionTrack& Track : Clip.Tracks)
	{
		TracksByBone[Track.BoneIndex] = &Track;
	}
	const FREMotionTrack ConstantTrack;
	{
		IAnimationDataController::FScopedBracket Bracket(Controller,
		    NSLOCTEXT("RE2UE", "ImportMotion", "Import RE animation"), false);
		Controller.RemoveAllBoneTracks(false);
		Controller.SetFrameRate(FFrameRate(Rate, 1), false);
		Controller.SetNumberOfFrames(FFrameNumber(NumFrames), false);
		for (int32 BoneIndex = 0; BoneIndex < Clip.Bones.Num(); ++BoneIndex)
		{
			if (TargetBones[BoneIndex] == INDEX_NONE)
			{
				continue;
			}
			const FREMotionBone& Bone = Clip.Bones[BoneIndex];
			const FREMotionTrack& Track = TracksByBone[BoneIndex] ? *TracksByBone[BoneIndex] : ConstantTrack;
			TArray<FVector3f> Positions, Scales;
			TArray<FQuat4f> Rotations;
			Positions.Reserve(NumFrames + 1);
			Rotations.Reserve(NumFrames + 1);
			Scales.Reserve(NumFrames + 1);
			int32 PositionCursor = 0, RotationCursor = 0, ScaleCursor = 0;
			for (int32 Key = 0; Key <= NumFrames; ++Key)
			{
				const float Frame = FMath::Min(Range.X + float(double(Key) * Clip.FrameRate / Rate), Range.Y);
				const FTransform Local = ConvertLocal(
				    Sample(Track.Translations, Frame, PositionCursor, Bone.Translation),
				    Sample(Track.Rotations, Frame, RotationCursor, Bone.Rotation),
				    Sample(Track.Scales, Frame, ScaleCursor, Bone.Scale));
				Positions.Add(FVector3f(Local.GetTranslation()));
				Rotations.Add(FQuat4f(Local.GetRotation()));
				Scales.Add(FVector3f(Local.GetScale3D()));
			}
			const FName Name = BoneNameToUE(Bone.Name);
			if (!Controller.AddBoneCurve(Name, false) || !Controller.SetBoneTrackKeys(Name, Positions, Rotations, Scales, false))
			{
				Error = FText::Format(NSLOCTEXT("RE2UE", "AnimationKeysRejected",
				    "UE rejected animation keys for bone '{0}'"), FText::FromString(Bone.Name)).ToString();
				return false;
			}
		}
		Controller.NotifyPopulated();
	}
	if (!Asset->AssetImportData)
	{
		Asset->AssetImportData = NewObject<UAssetImportData>(Asset);
	}
	Asset->AssetImportData->Update(Source);
	Asset->MarkPackageDirty();
	return true;
}
