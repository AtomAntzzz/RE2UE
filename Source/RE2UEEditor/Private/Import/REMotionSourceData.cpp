#include "REMotionSourceData.h"
#include "Operations/REValidation.h"
#include "Dom/JsonObject.h"
#include "Misc/Base64.h"

bool RE2UE::HasMotionSourceData(const FREPreparedAsset& P)
{
	return P.Type == TEXT("motbank") || P.Motions.bHasIndexedBranchSources || !P.Motions.NullSlots.IsEmpty() ||
	    (P.Type == TEXT("motlist") && P.Motions.SlotCount == P.Motions.EmptySlotCount && P.Motions.Diagnostics.IsEmpty()) || !P.Motions.Trees.IsEmpty() || !P.Motions.EmptyActions.IsEmpty() || !P.Motions.UnboundActions.IsEmpty() || !P.Motions.ExternalActions.IsEmpty();
}

TSharedRef<FJsonObject> RE2UE::MotionSourceData(const FREPreparedAsset& P)
{
	auto Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("source"), P.Source);
	Root->SetStringField(TEXT("type"), P.Type);
	Root->SetBoolField(TEXT("runtimeEvaluated"), false);
	Root->SetNumberField(TEXT("slotCount"), P.Motions.SlotCount);
	Root->SetNumberField(TEXT("nullSlotCount"), P.Motions.EmptySlotCount);
	Root->SetStringField(TEXT("listName"), P.Motions.Name);
	TArray<TSharedPtr<FJsonValue>> NullSlots;
	for (const auto& Slot : P.Motions.NullSlots)
	{
		auto Row = MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("bankEntryIndex"), Slot.BankEntryIndex);
		Row->SetStringField(TEXT("motlistSource"), Slot.MotlistSource);
		Row->SetNumberField(TEXT("slotIndex"), Slot.SlotIndex);
		Row->SetNumberField(TEXT("motionId"), Slot.MotionId);
		Row->SetNumberField(TEXT("slotFlags"), Slot.SlotFlags);
		Row->SetStringField(TEXT("idRecordHex"), BytesToHex(Slot.IdRecord.GetData(), Slot.IdRecord.Num()));
		NullSlots.Add(MakeShared<FJsonValueObject>(Row));
	}
	Root->SetArrayField(TEXT("nullSlots"), NullSlots);
	if (P.Type == TEXT("motbank"))
	{
		Root->SetStringField(TEXT("userVariablesPath"), P.MotionBank.UserVariables);
		Root->SetStringField(TEXT("jointMapPath"), P.MotionBank.JointMap);
		Root->SetStringField(TEXT("rawUserVariablesPath"), P.MotionBank.RawUserVariables);
		Root->SetStringField(TEXT("rawJointMapPath"), P.MotionBank.RawJointMap);
		if (P.MotionUserVariables)
		{
			Root->SetObjectField(TEXT("userVariables"), P.MotionUserVariables);
		}
		if (P.MotionJointMap)
		{
			Root->SetObjectField(TEXT("jointMap"), P.MotionJointMap);
		}
		TArray<TSharedPtr<FJsonValue>> Entries;
		for (int32 I = 0; I < P.MotionBank.Entries.Num(); ++I)
		{
			const auto& Entry = P.MotionBank.Entries[I];
			auto Row = MakeShared<FJsonObject>();
			Row->SetNumberField(TEXT("entryIndex"), I);
			Row->SetStringField(TEXT("path"), Entry.Path);
			Row->SetStringField(TEXT("rawPath"), Entry.RawPath);
			// MOTBANK4 stores signed BankID and unsigned BankType in the first word.
			// Keep exact words as hex; JSON numbers cannot preserve all uint64 values.
			Row->SetNumberField(TEXT("bankId"), int32(uint32(Entry.Identity)));
			Row->SetNumberField(TEXT("bankType"), uint32(Entry.Identity >> 32));
			Row->SetStringField(TEXT("identity"), FString::Printf(TEXT("%016llx"), Entry.Identity));
			Row->SetStringField(TEXT("typeMaskBits"), FString::Printf(TEXT("%016llx"), Entry.Attributes));
			Entries.Add(MakeShared<FJsonValueObject>(Row));
		}
		Root->SetArrayField(TEXT("entries"), Entries);
	}
	TArray<TSharedPtr<FJsonValue>> Trees, Empty, Clips, Unbound, Diagnostics, External;
	for (const auto& Action : P.Motions.ExternalActions)
	{
		auto Row = MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("bankEntryIndex"), Action.BankEntryIndex);
		Row->SetStringField(TEXT("motlistSource"), Action.MotlistSource);
		Row->SetNumberField(TEXT("slotIndex"), Action.SlotIndex);
		Row->SetNumberField(TEXT("motionId"), Action.MotionId);
		Row->SetStringField(TEXT("resourcePath"), Action.ResourcePath);
		Row->SetNumberField(TEXT("referenceType"), Action.ReferenceType);
		Row->SetNumberField(TEXT("slotFlags"), Action.SlotFlags);
		External.Add(MakeShared<FJsonValueObject>(Row));
	}
	for (const auto& Tree : P.Motions.Trees)
	{
		Trees.Add(MakeShared<FJsonValueObject>(Tree));
	}
	for (const auto& Action : P.Motions.EmptyActions)
	{
		auto Row = MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("bankEntryIndex"), Action.BankEntryIndex);
		Row->SetStringField(TEXT("motlistSource"), Action.MotlistSource);
		Row->SetNumberField(TEXT("slotIndex"), Action.SlotIndex);
		Row->SetNumberField(TEXT("motionId"), Action.MotionId);
		Row->SetStringField(TEXT("name"), Action.Name);
		Row->SetNumberField(TEXT("boneCount"), Action.BoneCount);
		Row->SetNumberField(TEXT("frameRate"), Action.FrameRate);
		Row->SetNumberField(TEXT("endFrame"), Action.EndFrame);
		Empty.Add(MakeShared<FJsonValueObject>(Row));
	}
	auto Identity = [](const FREMotionClip& Clip)
	{
		auto Row = MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("bankEntryIndex"), Clip.BankEntryIndex);
		Row->SetStringField(TEXT("motlistSource"), Clip.MotlistSource);
		Row->SetNumberField(TEXT("slotIndex"), Clip.SlotIndex);
		Row->SetNumberField(TEXT("motionId"), Clip.MotionId);
		Row->SetStringField(TEXT("name"), Clip.Name);
		Row->SetNumberField(TEXT("sourceBoneCount"), Clip.SourceBoneCount);
		Row->SetNumberField(TEXT("frameRate"), Clip.FrameRate);
		Row->SetNumberField(TEXT("endFrame"), Clip.EndFrame);
		TArray<TSharedPtr<FJsonValue>> Carriers;
		for (const auto& Carrier : Clip.SourceRigCarriers)
		{
			Carriers.Add(MakeShared<FJsonValueString>(Carrier));
		}
		Row->SetArrayField(TEXT("sourceRigCarriers"), Carriers);
		return Row;
	};
	if (!P.PlayerLocomotionClips.IsEmpty())
	{
		TArray<TSharedPtr<FJsonValue>> ProfileClips;
		for (const auto& Clip : P.PlayerLocomotionClips)
		{
			auto Profile = Identity(Clip);
			if (Clip.ImportFrameRange.IsSet())
			{
				const FVector2f Range = Clip.ImportFrameRange.GetValue();
				Profile->SetArrayField(TEXT("importSourceFrameRange"), {MakeShared<FJsonValueNumber>(Range.X), MakeShared<FJsonValueNumber>(Range.Y)});
				Profile->SetStringField(TEXT("importRootLock"), TEXT("Zero: CharacterMovement owns the sampled airborne root origin"));
			}
			ProfileClips.Add(MakeShared<FJsonValueObject>(Profile));
		}
		Root->SetArrayField(TEXT("playerProfileClips"), ProfileClips);
		auto Roles = MakeShared<FJsonObject>();
		for (const auto& Role : P.LocomotionRoles)
		{
			Roles->SetNumberField(Role.Key.ToString(), Role.Value);
		}
		Root->SetObjectField(TEXT("playerProfileRoles"), Roles);
		Root->SetStringField(TEXT("playerProfileNotes"), P.PlayerLocomotionNotes);
	}
	for (const auto& Clip : P.Motions.Clips)
	{
		auto Row = Identity(Clip);
		if (!Clip.IndexedBranchSource.IsEmpty())
		{
			Row->SetStringField(TEXT("indexedBranchMotBase64"), FBase64::Encode(Clip.IndexedBranchSource));
		}
		Clips.Add(MakeShared<FJsonValueObject>(Row));
	}
	for (const auto& Clip : P.Motions.UnboundActions)
	{
		auto Row = Identity(Clip);
		Row->SetBoolField(TEXT("hasHierarchyAndDefaultPose"), false);
		Row->SetStringField(TEXT("coordinateSpace"), TEXT("source local RE axes and units"));
		TArray<TSharedPtr<FJsonValue>> Tracks;
		for (const auto& Track : Clip.Tracks)
		{
			auto Data = MakeShared<FJsonObject>();
			Data->SetNumberField(TEXT("sourceBoneIndex"), Track.SourceBoneIndex);
			Data->SetNumberField(TEXT("boneHash"), Track.BoneHash);
			auto Vectors = [](const TArray<FREMotionVectorKey>& Keys)
			{
				TArray<TSharedPtr<FJsonValue>> Values;
				for (const auto& Key : Keys)
				{
					TArray<TSharedPtr<FJsonValue>> Value = {
					    MakeShared<FJsonValueNumber>(Key.Frame), MakeShared<FJsonValueNumber>(Key.Value.X), MakeShared<FJsonValueNumber>(Key.Value.Y), MakeShared<FJsonValueNumber>(Key.Value.Z)};
					Values.Add(MakeShared<FJsonValueArray>(Value));
				}
				return Values;
			};
			Data->SetArrayField(TEXT("translations"), Vectors(Track.Translations));
			Data->SetArrayField(TEXT("scales"), Vectors(Track.Scales));
			TArray<TSharedPtr<FJsonValue>> Rotations;
			for (const auto& Key : Track.Rotations)
			{
				TArray<TSharedPtr<FJsonValue>> Value = {MakeShared<FJsonValueNumber>(Key.Frame),
				    MakeShared<FJsonValueNumber>(Key.Value.X),
				    MakeShared<FJsonValueNumber>(Key.Value.Y),
				    MakeShared<FJsonValueNumber>(Key.Value.Z),
				    MakeShared<FJsonValueNumber>(Key.Value.W)};
				Rotations.Add(MakeShared<FJsonValueArray>(Value));
			}
			Data->SetArrayField(TEXT("rotations"), Rotations);
			Tracks.Add(MakeShared<FJsonValueObject>(Data));
		}
		Row->SetArrayField(TEXT("tracks"), Tracks);
		Unbound.Add(MakeShared<FJsonValueObject>(Row));
	}
	for (const auto& Diagnostic : P.Motions.Diagnostics)
	{
		auto Row = MakeShared<FJsonObject>();
		Row->SetNumberField(TEXT("slotIndex"), Diagnostic.SlotIndex);
		Row->SetStringField(TEXT("message"), Diagnostic.Message);
		Diagnostics.Add(MakeShared<FJsonValueObject>(Row));
	}
	Root->SetArrayField(TEXT("trees"), Trees);
	Root->SetArrayField(TEXT("emptyActions"), Empty);
	Root->SetArrayField(TEXT("boundClips"), Clips);
	Root->SetArrayField(TEXT("unboundActions"), Unbound);
	Root->SetArrayField(TEXT("diagnostics"), Diagnostics);
	Root->SetArrayField(TEXT("externalReferences"), External);
	return Root;
}
