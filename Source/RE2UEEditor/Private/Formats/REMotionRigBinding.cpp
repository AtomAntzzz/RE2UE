#include "REMotlistReader.h"

bool RE2UE::BindMotionSourceRig(FREMotionClip& Clip, const FREMotionClip& DefaultPose, TConstArrayView<FREMotionClip> Carriers, FString& Error)
{
	if (!Clip.Bones.IsEmpty() || DefaultPose.Bones.IsEmpty() || Clip.MotlistSource != DefaultPose.MotlistSource)
	{
		Error = TEXT("Source rig binding requires unbound curves and a default pose from the same MOTLIST");
		return false;
	}
	if (!DefaultPose.IndexedBranchSource.IsEmpty() || Carriers.ContainsByPredicate([](const FREMotionClip& Carrier) { return !Carrier.IndexedBranchSource.IsEmpty(); }))
	{
		Error = TEXT("An indexed branch table cannot supply source identities by hash alone");
		return false;
	}
	FREMotionClip Bound = Clip;
	Bound.Bones = DefaultPose.Bones;
	Bound.SourceRigCarriers.Add(DefaultPose.MotlistSource + FString::Printf(TEXT("|slot:%d"), DefaultPose.SlotIndex));
	TMap<uint32, int32> Known;
	for (int32 I = 0; I < Bound.Bones.Num(); ++I)
	{
		Known.Add(Bound.Bones[I].Hash, I);
	}
	TSet<uint32> Visiting;
	TFunction<int32(uint32)> Resolve = [&](uint32 Hash) -> int32
	{
		if (const int32* Existing = Known.Find(Hash))
		{
			const auto& Bone = Bound.Bones[*Existing];
			for (const auto& Carrier : Carriers)
			{
				for (const auto& Candidate : Carrier.Bones)
				{
					if (Candidate.Hash != Hash)
					{
						continue;
					}
					const bool bParent = Bone.ParentIndex != INDEX_NONE;
					const bool bCandidateParent = Candidate.ParentIndex != INDEX_NONE;
					if (!Bone.Name.Equals(Candidate.Name, ESearchCase::CaseSensitive) || bParent != bCandidateParent ||
					    (bParent && Bound.Bones[Bone.ParentIndex].Hash != Carrier.Bones[Candidate.ParentIndex].Hash))
					{
						Error = FString::Printf(TEXT("Source carrier changes the established parent identity of bone hash %u"), Hash);
						return INDEX_NONE;
					}
				}
			}
			// The original container remains authoritative for its existing default pose.
			return *Existing;
		}
		if (Visiting.Contains(Hash))
		{
			Error = FString::Printf(TEXT("Source carrier parent cycle for bone hash %u"), Hash);
			return INDEX_NONE;
		}
		Visiting.Add(Hash);
		const FREMotionBone* Selected = nullptr;
		const FREMotionClip* SelectedCarrier = nullptr;
		uint32 ParentHash = 0;
		bool bHasParent = false;
		for (const FREMotionClip& Carrier : Carriers)
		{
			for (const FREMotionBone& Bone : Carrier.Bones)
			{
				if (Bone.Hash != Hash)
				{
					continue;
				}
				const bool bParent = Bone.ParentIndex != INDEX_NONE;
				const uint32 CandidateParent = bParent ? Carrier.Bones[Bone.ParentIndex].Hash : 0;
				if (Selected && (!Selected->Name.Equals(Bone.Name, ESearchCase::CaseSensitive) || bParent != bHasParent || ParentHash != CandidateParent ||
				                    !Selected->Translation.Equals(Bone.Translation, 1.e-5f) || !Selected->Rotation.Equals(Bone.Rotation, 1.e-5f) || !Selected->Scale.Equals(Bone.Scale, 1.e-5f)))
				{
					Error = FString::Printf(TEXT("Explicit source carriers disagree on name, parent or default pose for bone hash %u"), Hash);
					return INDEX_NONE;
				}
				Bound.SourceRigCarriers.AddUnique(Carrier.MotlistSource + FString::Printf(TEXT("|slot:%d"), Carrier.SlotIndex));
				Selected = &Bone;
				SelectedCarrier = &Carrier;
				bHasParent = bParent;
				ParentHash = CandidateParent;
			}
		}
		if (!Selected)
		{
			Error = FString::Printf(TEXT("No explicit source carrier supplies bone hash %u"), Hash);
			return INDEX_NONE;
		}
		const int32 Parent = bHasParent ? Resolve(ParentHash) : INDEX_NONE;
		if (bHasParent && Parent == INDEX_NONE)
		{
			return INDEX_NONE;
		}
		const FREMotionBone* SameName = Bound.Bones.FindByPredicate([&](const FREMotionBone& Bone) { return Bone.Name.Equals(Selected->Name, ESearchCase::CaseSensitive); });
		if (SameName)
		{
			Error = FString::Printf(TEXT("Source carrier bone '%s' conflicts with a different source hash"), *Selected->Name);
			return INDEX_NONE;
		}
		FREMotionBone Bone = *Selected;
		Bone.ParentIndex = Parent;
		const int32 Index = Bound.Bones.Add(MoveTemp(Bone));
		Known.Add(Hash, Index);
		Bound.SourceRigCarriers.AddUnique(SelectedCarrier->MotlistSource + FString::Printf(TEXT("|slot:%d"), SelectedCarrier->SlotIndex));
		Visiting.Remove(Hash);
		return Index;
	};
	for (FREMotionTrack& Track : Bound.Tracks)
	{
		Track.BoneIndex = Resolve(Track.BoneHash);
		if (Track.BoneIndex == INDEX_NONE)
		{
			return false;
		}
	}
	Clip = MoveTemp(Bound);
	return true;
}
