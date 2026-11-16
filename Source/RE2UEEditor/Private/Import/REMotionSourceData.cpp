#include "REMotionSourceData.h"
#include "Operations/REValidation.h"
#include "Dom/JsonObject.h"

bool RE2UE::HasMotionSourceData(const FREPreparedAsset& P)
{
	return P.Type == TEXT("motbank") || !P.Motions.Trees.IsEmpty() || !P.Motions.EmptyActions.IsEmpty() || !P.Motions.UnboundActions.IsEmpty();
}

TSharedRef<FJsonObject> RE2UE::MotionSourceData(const FREPreparedAsset& P)
{
	auto Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("source"), P.Source);
	Root->SetStringField(TEXT("type"), P.Type);
	Root->SetBoolField(TEXT("runtimeEvaluated"), false);
	Root->SetNumberField(TEXT("slotCount"), P.Motions.SlotCount);
	Root->SetNumberField(TEXT("nullSlotCount"), P.Motions.EmptySlotCount);
	if (P.Type == TEXT("motbank"))
	{
		Root->SetStringField(TEXT("userVariablesPath"), P.MotionBank.UserVariables);
		Root->SetStringField(TEXT("jointMapPath"), P.MotionBank.JointMap);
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
	TArray<TSharedPtr<FJsonValue>> Trees, Empty, Clips, Unbound, Diagnostics;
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
		return Row;
	};
	for (const auto& Clip : P.Motions.Clips)
	{
		Clips.Add(MakeShared<FJsonValueObject>(Identity(Clip)));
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
	return Root;
}
