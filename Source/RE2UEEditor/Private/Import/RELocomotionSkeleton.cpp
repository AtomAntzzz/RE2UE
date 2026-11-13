#include "Import/RELocomotionSkeleton.h"
#include "Import/REAnimationBuilder.h"
#include "Import/REBoneNames.h"
#include "Formats/REMotlistReader.h"
#include "Engine/SkeletalMesh.h"
#include "Rendering/SkeletalMeshModel.h"

bool RE2UE::PrepareCh00LocomotionClip(FREMotionClip& Clip, const USkeletalMesh* Mesh, FString& Error, TArray<FString>& Warnings)
{
	Error.Reset();
	if (!Mesh || !Mesh->GetSkeleton())
	{
		Error = TEXT("The ch00 locomotion profile requires a mesh with a Skeleton");
		return false;
	}
	const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
	TArray<int32> OmittedSourceBones;
	TArray<int32> OmittedTargetBones;
	for (int32 SourceIndex = 0; SourceIndex < Clip.Bones.Num(); ++SourceIndex)
	{
		const FREMotionBone& Bone = Clip.Bones[SourceIndex];
		const bool Left = Bone.Name.Equals(TEXT("L_Prop_HipA"), ESearchCase::CaseSensitive);
		const bool Right = Bone.Name.Equals(TEXT("R_Prop_HipA"), ESearchCase::CaseSensitive);
		if (!Left && !Right)
		{
			continue;
		}
		const int32 TargetIndex = Ref.FindRawBoneIndex(BoneNameToUE(Bone.Name));
		if (TargetIndex == INDEX_NONE || Bone.ParentIndex == INDEX_NONE)
		{
			continue;
		}
		const int32 TargetParent = Ref.GetRawParentIndex(TargetIndex);
		const FString ExpectedParent = Left ? TEXT("L_BeltHook_1") : TEXT("R_BeltHook_1");
		if (TargetParent == INDEX_NONE || !Clip.Bones[Bone.ParentIndex].Name.Equals(TEXT("Hip"), ESearchCase::CaseSensitive) ||
		    !SourceBoneName(Ref.GetRawRefBoneInfo()[TargetIndex]).Equals(Bone.Name, ESearchCase::CaseSensitive) ||
		    !SourceBoneName(Ref.GetRawRefBoneInfo()[TargetParent]).Equals(ExpectedParent, ESearchCase::CaseSensitive))
		{
			continue;
		}
		if (Clip.Bones.ContainsByPredicate([SourceIndex](const FREMotionBone& Candidate) { return Candidate.ParentIndex == SourceIndex; }))
		{
			Error = FString::Printf(TEXT("Known ch00 attachment bone '%s' is not a source leaf; its hierarchy cannot be omitted"), *Bone.Name);
			return false;
		}
		OmittedSourceBones.Add(SourceIndex);
		OmittedTargetBones.Add(TargetIndex);
	}
	if (OmittedSourceBones.IsEmpty())
	{
		return CheckAnimationSkeleton(Clip, Mesh->GetSkeleton(), Error, Warnings);
	}

	const FSkeletalMeshModel* Model = Mesh->GetImportedModel();
	if (!Model || Model->LODModels.IsEmpty() || Model->LODModels.Num() != Mesh->GetLODNum())
	{
		Error = TEXT("Cannot prove ch00 attachment bones are unweighted: imported mesh LOD skin data is unavailable");
		return false;
	}
	for (int32 LODIndex = 0; LODIndex < Model->LODModels.Num(); ++LODIndex)
	{
		const FSkeletalMeshLODModel& LOD = Model->LODModels[LODIndex];
		int32 InspectedVertices = 0;
		for (const FSkelMeshSection& Section : LOD.Sections)
		{
			if (Section.SoftVertices.Num() != Section.NumVertices)
			{
				Error = FString::Printf(TEXT("Cannot prove ch00 attachment bones are unweighted: LOD %d has missing imported vertex skin data"), LODIndex);
				return false;
			}
			InspectedVertices += Section.SoftVertices.Num();
			for (const FSoftSkinVertex& Vertex : Section.SoftVertices)
			{
				for (int32 Influence = 0; Influence < MAX_TOTAL_INFLUENCES; ++Influence)
				{
					if (Vertex.InfluenceWeights[Influence] == 0)
					{
						continue;
					}
					const int32 LocalBone = Vertex.InfluenceBones[Influence];
					if (!Section.BoneMap.IsValidIndex(LocalBone))
					{
						Error = FString::Printf(TEXT("LOD %d has a nonzero skin influence outside its section bone map"), LODIndex);
						return false;
					}
					const int32 TargetBone = Section.BoneMap[LocalBone];
					if (OmittedTargetBones.Contains(TargetBone))
					{
						Error = FString::Printf(TEXT("Cannot omit ch00 attachment bone '%s': LOD %d has a nonzero skin weight for it"), *SourceBoneName(Ref.GetRawRefBoneInfo()[TargetBone]), LODIndex);
						return false;
					}
				}
			}
		}
		if (InspectedVertices != LOD.NumVertices || InspectedVertices == 0)
		{
			Error = FString::Printf(TEXT("Cannot prove ch00 attachment bones are unweighted: LOD %d has incomplete imported skin data"), LODIndex);
			return false;
		}
	}

	FREMotionClip Prepared = Clip;
	TArray<int32> Remap;
	Remap.Init(INDEX_NONE, Clip.Bones.Num());
	int32 NextIndex = 0;
	for (int32 Index = 0; Index < Clip.Bones.Num(); ++Index)
	{
		if (!OmittedSourceBones.Contains(Index))
		{
			Remap[Index] = NextIndex++;
		}
	}
	for (int32 Index = OmittedSourceBones.Num() - 1; Index >= 0; --Index)
	{
		Prepared.Bones.RemoveAt(OmittedSourceBones[Index]);
	}
	for (FREMotionBone& Bone : Prepared.Bones)
	{
		if (Bone.ParentIndex != INDEX_NONE)
		{
			Bone.ParentIndex = Remap[Bone.ParentIndex];
		}
	}
	Prepared.Tracks.RemoveAll([&Remap](const FREMotionTrack& Track) { return Remap[Track.BoneIndex] == INDEX_NONE; });
	for (FREMotionTrack& Track : Prepared.Tracks)
	{
		Track.BoneIndex = Remap[Track.BoneIndex];
	}
	TArray<FString> PreparedWarnings;
	if (!CheckAnimationSkeleton(Prepared, Mesh->GetSkeleton(), Error, PreparedWarnings))
	{
		return false;
	}
	for (int32 SourceIndex : OmittedSourceBones)
	{
		Warnings.Add(FString::Printf(
		    TEXT("ch00 locomotion omits unweighted leaf '%s' from clip '%s': source parent Hip differs from the target BeltHook parent; the target attachment remains in reference pose"),
		    *Clip.Bones[SourceIndex].Name,
		    *Clip.Name));
	}
	Warnings.Append(MoveTemp(PreparedWarnings));
	Clip = MoveTemp(Prepared);
	return true;
}
