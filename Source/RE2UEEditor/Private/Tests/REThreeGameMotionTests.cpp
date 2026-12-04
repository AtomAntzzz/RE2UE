#include "Operations/REValidation.h"
#include "Formats/REMotlistReader.h"
#include "Formats/REMotionMetadataReader.h"
#include "Formats/REMotfsmReader.h"
#include "Formats/REMotionTreeReader.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Operations/RELocomotionPreparation.h"
#include "Import/REAnimationBuilder.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREHeroPlayerProfileTest, "RE2UE.ThreeGameMotion.HeroProfiles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREHeroPlayerProfileTest::RunTest(const FString&)
{
	const FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_HERO_PROFILES"));
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read explicit hero profile manifest"), FFileHelper::LoadFileToString(Json, *ManifestPath)) ||
	    !TestTrue(TEXT("Parse explicit hero profile manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest))) return false;
	for (const auto& Value : Manifest->GetArrayField(TEXT("profiles")))
	{
		const auto Row = Value->AsObject();
		FREAssetLibrary Library;
		Library.Game = Row->GetStringField(TEXT("game"));
		Library.Versions.Add(TEXT("MOTLIST_VERSION"), Row->GetStringField(TEXT("version")));
		FRESourceBinding Binding;
		Binding.Root = Row->GetStringField(TEXT("root"));
		Binding.Platform = TEXT("stm");
		FREPreparedAsset Prepared;
		Prepared.Type = TEXT("motbank");
		Prepared.LogicalPath = TEXT("motion/player/common/common.motbank");
		RE2UE::PreparePlayerLocomotion(Prepared, Library, Binding);
		if (!Prepared.PlayerLocomotionError.IsEmpty()) { AddError(Prepared.PlayerLocomotionError); return false; }
		TestEqual(TEXT("All expected movement roles prepared"), Prepared.LocomotionRoles.Num(), int32(Row->GetNumberField(TEXT("roles"))));
		TestEqual(TEXT("Every explicit source dependency stamped"), Prepared.Files.Num(), int32(Row->GetNumberField(TEXT("files"))));
		TStrongObjectPtr<USkeletalMesh> Mesh(LoadObject<USkeletalMesh>(nullptr, *Row->GetStringField(TEXT("mesh"))));
		if (!TestNotNull(TEXT("Load imported hero target"), Mesh.Get())) return false;
		for (const auto& Clip : Prepared.PlayerLocomotionClips)
		{
			FString Error;
			TArray<FString> Warnings;
			if (!RE2UE::CheckAnimationSkeleton(Clip, Mesh->GetSkeleton(), Error, Warnings)) { AddError(Error); return false; }
			if (!Clip.ImportFrameRange.IsSet()) continue;
			const FVector2f Range = Clip.ImportFrameRange.GetValue();
			FREMotionClip Full = Clip;
			Full.ImportFrameRange.Reset();
			TStrongObjectPtr<UAnimSequence> Whole(NewObject<UAnimSequence>()), Section(NewObject<UAnimSequence>());
			if (!RE2UE::BuildAnimation(Whole.Get(), Mesh->GetSkeleton(), Full, Full.MotlistSource, Error) ||
			    !RE2UE::BuildAnimation(Section.Get(), Mesh->GetSkeleton(), Clip, Clip.MotlistSource, Error)) { AddError(Error); return false; }
			TestEqual(TEXT("Selected interval has exact frame count"), Section->GetDataModel()->GetNumberOfKeys(), int32(Range.Y - Range.X) + 1);
			TArray<FName> Names;
			Section->GetDataModel()->GetBoneTrackNames(Names);
			bool bAllMatch = true;
			for (FName Name : Names)
			{
				for (int32 Frame = 0; Frame <= int32(Range.Y - Range.X); ++Frame)
				{
					const FTransform Expected = Whole->GetDataModel()->GetBoneTrackTransform(Name, FFrameNumber(int32(Range.X) + Frame));
					const FTransform Actual = Section->GetDataModel()->GetBoneTrackTransform(Name, FFrameNumber(Frame));
					bAllMatch &= Actual.Equals(Expected, 0.00001);
				}
			}
			TestTrue(TEXT("Every sampled target key equals the same frame of the complete source import"), bAllMatch);
			TestEqual(TEXT("Source duration remains unchanged"), Clip.EndFrame, Full.EndFrame);
			FREMotionClip Invalid = Clip;
			Invalid.ImportFrameRange = FVector2f(0, Clip.EndFrame + 1);
			TestFalse(TEXT("Out-of-source sampling interval is rejected"), RE2UE::BuildAnimation(Section.Get(), Mesh->GetSkeleton(), Invalid, Invalid.MotlistSource, Error));
		}
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREThreeGamePlayerProfileTest, "RE2UE.ThreeGameMotion.PlayerProfile", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREThreeGamePlayerProfileTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Game = TEXT("PRAGMATA");
	Library.Versions.Add(TEXT("MOTLIST_VERSION"), TEXT("1057"));
	FRESourceBinding Binding;
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PLAYER_ROOT"));
	Binding.Platform = TEXT("stm");
	if (!TestFalse(TEXT("Explicit PRAGMATA source root supplied"), Binding.Root.IsEmpty()))
	{
		return false;
	}
	FREPreparedAsset Prepared;
	Prepared.Type = TEXT("motbank");
	Prepared.LogicalPath = TEXT("character/animation/ch/ch00/ch0000/motbank/ch0000_emp.motbank");
	RE2UE::PreparePlayerLocomotion(Prepared, Library, Binding);
	TestTrue(*Prepared.PlayerLocomotionError, Prepared.PlayerLocomotionError.IsEmpty());
	TestEqual(TEXT("Complete source role table"), Prepared.LocomotionRoles.Num(), 25);
	TestEqual(TEXT("Explicit role and carrier files stamped"), Prepared.Files.Num(), 3);
	for (const auto& Clip : Prepared.PlayerLocomotionClips)
	{
		TestTrue(TEXT("Every profile motion has a source rig"), !Clip.Bones.IsEmpty());
		for (const auto& Track : Clip.Tracks)
		{
			TestTrue(TEXT("Every curve has a real source bone"), Clip.Bones.IsValidIndex(Track.BoneIndex) && Clip.Bones[Track.BoneIndex].Hash == Track.BoneHash);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREThreeGameMotionCarrierTest, "RE2UE.ThreeGameMotion.Carriers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREThreeGameMotionCarrierTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MOTION_CARRIERS"));
	FString Text;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Read explicit source carrier oracle"), FFileHelper::LoadFileToString(Text, *Manifest)) ||
	    !TestTrue(TEXT("Parse source carrier oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input)))
	{
		return false;
	}
	for (const auto& File : Input->GetArrayField(TEXT("files")))
	{
		const auto Row = File->AsObject();
		FREMotionList Source, Carrier;
		TArray<uint8> Bytes;
		FString Error;
		const FString SourcePath = Row->GetStringField(TEXT("source"));
		const FString CarrierPath = Row->GetStringField(TEXT("carrier"));
		if (!TestTrue(*SourcePath, FFileHelper::LoadFileToArray(Bytes, *SourcePath) && RE2UE::ReadMotlist(Bytes, SourcePath, Source, Error)))
		{
			continue;
		}
		if (!TestTrue(*CarrierPath, FFileHelper::LoadFileToArray(Bytes, *CarrierPath) && RE2UE::ReadMotlist(Bytes, CarrierPath, Carrier, Error)))
		{
			continue;
		}
		const auto* DefaultPose = Source.Clips.FindByPredicate([](const FREMotionClip& C) { return C.SlotIndex == 0; });
		const auto* CarrierPose = Carrier.Clips.FindByPredicate([](const FREMotionClip& C) { return C.SlotIndex == 0; });
		if (!TestNotNull(TEXT("Source slot zero is its real bone carrier"), DefaultPose) || !TestNotNull(TEXT("Selected external source carrier"), CarrierPose))
		{
			continue;
		}
		TArray<FREMotionClip> Carriers{*CarrierPose};
		for (const auto& Action : Row->GetArrayField(TEXT("actions")))
		{
			const auto Expected = Action->AsObject();
			const uint32 ID = uint32(Expected->GetNumberField(TEXT("motion_id")));
			const auto* Unbound = Source.UnboundActions.FindByPredicate([ID](const FREMotionClip& C) { return C.MotionId == ID; });
			if (!TestNotNull(TEXT("Real action initially lacks source identities"), Unbound))
			{
				continue;
			}
			FREMotionClip Bound = *Unbound;
			if (!TestTrue(*(SourcePath + FString::Printf(TEXT(" motion %u source binding"), ID)), RE2UE::BindMotionSourceRig(Bound, *DefaultPose, Carriers, Error)))
			{
				AddInfo(Error);
				continue;
			}
			TestEqual(TEXT("Every curve retained"), Bound.Tracks.Num(), Unbound->Tracks.Num());
			TestEqual(TEXT("Both actual source identities retained"), Bound.SourceRigCarriers.Num(), 2);
			for (int32 I = 0; I < Bound.Tracks.Num(); ++I)
			{
				const auto& A = Bound.Tracks[I];
				const auto& B = Unbound->Tracks[I];
				TestEqual(TEXT("Source hash unchanged"), A.BoneHash, B.BoneHash);
				TestEqual(TEXT("Source index unchanged"), A.SourceBoneIndex, B.SourceBoneIndex);
				TestEqual(TEXT("Translation keys retained"), A.Translations.Num(), B.Translations.Num());
				TestEqual(TEXT("Rotation keys retained"), A.Rotations.Num(), B.Rotations.Num());
				TestEqual(TEXT("Scale keys retained"), A.Scales.Num(), B.Scales.Num());
				for (int32 K = 0; K < A.Translations.Num(); ++K)
				{
					TestTrue(TEXT("Translation unchanged"), A.Translations[K].Frame == B.Translations[K].Frame && A.Translations[K].Value == B.Translations[K].Value);
				}
				for (int32 K = 0; K < A.Rotations.Num(); ++K)
				{
					TestTrue(TEXT("Rotation unchanged"), A.Rotations[K].Frame == B.Rotations[K].Frame && A.Rotations[K].Value == B.Rotations[K].Value);
				}
				for (int32 K = 0; K < A.Scales.Num(); ++K)
				{
					TestTrue(TEXT("Scale unchanged"), A.Scales[K].Frame == B.Scales[K].Frame && A.Scales[K].Value == B.Scales[K].Value);
				}
			}
			for (const auto& BoneValue : Expected->GetArrayField(TEXT("extra")))
			{
				const auto Bone = BoneValue->AsObject();
				const uint32 Hash = uint32(Bone->GetNumberField(TEXT("hash")));
				const auto* Actual = Bound.Bones.FindByPredicate([Hash](const FREMotionBone& B) { return B.Hash == Hash; });
				if (!TestNotNull(TEXT("Independent missing hash resolved"), Actual))
				{
					continue;
				}
				TestTrue(TEXT("Independent source name"), Actual->Name.Equals(Bone->GetStringField(TEXT("name")), ESearchCase::CaseSensitive));
				TestEqual(TEXT("Independent source parent hash"), Bound.Bones[Actual->ParentIndex].Hash, uint32(Bone->GetNumberField(TEXT("parent_hash"))));
			}
			FREMotionClip Missing = *Unbound;
			TestFalse(TEXT("Missing source carrier remains unbound"), RE2UE::BindMotionSourceRig(Missing, *DefaultPose, {}, Error));
			TestEqual(TEXT("Failure does not partially fabricate a rig"), Missing.Bones.Num(), 0);
			const uint32 ConflictHash = uint32(Expected->GetArrayField(TEXT("extra"))[0]->AsObject()->GetNumberField(TEXT("hash")));
			TArray<FREMotionClip> Conflict{*CarrierPose, *CarrierPose};
			Conflict[1].Bones.FindByPredicate([ConflictHash](const FREMotionBone& B) { return B.Hash == ConflictHash; })->Translation.X += 1.f;
			TestFalse(TEXT("Conflicting source default poses reject"), RE2UE::BindMotionSourceRig(Missing, *DefaultPose, Conflict, Error));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREThreeGameMotionNumericTest, "RE2UE.ThreeGameMotion.Numeric", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREThreeGameMotionNumericTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MOTION_ORACLE"));
	FString Text;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Read independent numeric oracle"), FFileHelper::LoadFileToString(Text, *Manifest)) ||
	    !TestTrue(TEXT("Parse oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input)))
	{
		return false;
	}
	int32 Checked = 0;
	for (const auto& File : Input->GetArrayField(TEXT("files")))
	{
		const auto E = File->AsObject();
		const FString Path = E->GetStringField(TEXT("path"));
		TArray<uint8> Bytes;
		FREMotionList List;
		FString Error;
		if (!TestTrue(*Path, FFileHelper::LoadFileToArray(Bytes, *Path) && RE2UE::ReadMotlist(Bytes, Path, List, Error)))
		{
			continue;
		}
		for (const auto& Action : E->GetArrayField(TEXT("actions")))
		{
			const auto A = Action->AsObject();
			const int32 Slot = int32(A->GetNumberField(TEXT("slot")));
			bool bUnbound = false;
			A->TryGetBoolField(TEXT("unbound"), bUnbound);
			const auto& Clips = bUnbound ? List.UnboundActions : List.Clips;
			const FREMotionClip* Clip = Clips.FindByPredicate([Slot](const FREMotionClip& C) { return C.SlotIndex == Slot; });
			if (!TestNotNull(*(Path + FString::Printf(TEXT(" slot %d"), Slot)), Clip))
			{
				for (const auto& D : List.Diagnostics)
				{
					AddInfo(D.Message);
				}
				continue;
			}
			TestEqual(TEXT("Independent source action name"), Clip->Name, A->GetStringField(TEXT("name")));
			TestEqual(TEXT("Independent source end frame"), double(Clip->EndFrame), A->GetNumberField(TEXT("endFrame")));
			if (A->HasField(TEXT("sourceNames")))
			{
				for (const auto& SourceName : A->GetArrayField(TEXT("sourceNames")))
				{
					const auto Expected = SourceName->AsObject();
					const uint32 Hash = uint32(Expected->GetNumberField(TEXT("hash")));
					const auto* Bone = Clip->Bones.FindByPredicate([Hash](const FREMotionBone& B) { return B.Hash == Hash; });
					if (TestNotNull(TEXT("Distinct source name/hash retained"), Bone))
					{
						TestTrue(TEXT("Source name case preserved"), Bone->Name.Equals(Expected->GetStringField(TEXT("name")), ESearchCase::CaseSensitive));
					}
				}
			}
			for (const auto& Key : A->GetArrayField(TEXT("keys")))
			{
				const auto K = Key->AsObject();
				const uint32 Hash = uint32(K->GetNumberField(TEXT("hash")));
				const int32 Index = int32(K->GetNumberField(TEXT("key")));
				const FREMotionTrack* Track = Clip->Tracks.FindByPredicate([Hash](const FREMotionTrack& T) { return T.BoneHash == Hash; });
				if (!TestNotNull(TEXT("Independent source bone hash"), Track))
				{
					continue;
				}
				const auto& V = K->GetArrayField(TEXT("value"));
				const FString Kind = K->GetStringField(TEXT("kind"));
				const FString Context = FString::Printf(TEXT("%s slot %d hash %u %s flags %x key %d"), *Path, Slot, Hash, *Kind, uint32(K->GetNumberField(TEXT("flags"))), Index);
				if (Kind == TEXT("rotation"))
				{
					if (!TestTrue(*Context, Track->Rotations.IsValidIndex(Index)))
					{
						continue;
					}
					FQuat4f Q(V[0]->AsNumber(), V[1]->AsNumber(), V[2]->AsNumber(), V[3]->AsNumber());
					Q.Normalize();
					TestTrue(*Context, Track->Rotations[Index].Value.Equals(Q, 3.e-5f));
					TestEqual(TEXT("Source rotation frame"), double(Track->Rotations[Index].Frame), K->GetNumberField(TEXT("frame")));
				}
				else
				{
					const auto& Keys = Kind == TEXT("translation") ? Track->Translations : Track->Scales;
					if (!TestTrue(*Context, Keys.IsValidIndex(Index)))
					{
						continue;
					}
					const FVector3f Expected(V[0]->AsNumber(), V[1]->AsNumber(), V[2]->AsNumber());
					TestTrue(*Context, Keys[Index].Value.Equals(Expected, 3.e-5f * FMath::Max(1.f, Expected.GetAbsMax())));
					TestEqual(TEXT("Source vector frame"), double(Keys[Index].Frame), K->GetNumberField(TEXT("frame")));
				}
				++Checked;
			}
		}
	}
	TestTrue(TEXT("Real independent key coverage"), Checked > 100);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREThreeGameMotionSurveyTest, "RE2UE.ThreeGameMotion.Survey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREThreeGameMotionSurveyTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MOTION_MANIFEST"));
	FString Text;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Read explicit motion manifest"), FFileHelper::LoadFileToString(Text, *Manifest)) ||
	    !TestTrue(TEXT("Parse motion manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input)))
	{
		return false;
	}
	TArray<TSharedPtr<FJsonValue>> Rows;
	for (const auto& File : Input->GetArrayField(TEXT("files")))
	{
		const auto E = File->AsObject();
		const FString Path = E->GetStringField(TEXT("path"));
		const FString Type = E->GetStringField(TEXT("type"));
		TArray<uint8> Bytes;
		FString Error;
		bool OK = FFileHelper::LoadFileToArray(Bytes, *Path);
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("path"), Path);
		Row->SetStringField(TEXT("game"), E->GetStringField(TEXT("game")));
		Row->SetStringField(TEXT("type"), Type);
		if (OK && (Type == TEXT("motlist") || Type == TEXT("mot")))
		{
			FREMotionList L;
			OK = Type == TEXT("mot") ? RE2UE::ReadStandaloneMotion(Bytes, Path, L, Error) : RE2UE::ReadMotlist(Bytes, Path, L, Error);
			Row->SetNumberField(TEXT("slots"), L.SlotCount);
			Row->SetNumberField(TEXT("emptySlots"), L.EmptySlotCount);
			Row->SetNumberField(TEXT("clips"), L.Clips.Num());
			Row->SetNumberField(TEXT("unbound"), L.UnboundActions.Num());
			Row->SetNumberField(TEXT("emptyActions"), L.EmptyActions.Num());
			Row->SetNumberField(TEXT("trees"), L.Trees.Num());
			Row->SetNumberField(TEXT("externalActions"), L.ExternalActions.Num());
			const int32 Classified = L.EmptySlotCount + L.Clips.Num() + L.UnboundActions.Num() + L.EmptyActions.Num() + L.Trees.Num() + L.ExternalActions.Num();
			Row->SetNumberField(TEXT("unclassified"), L.SlotCount - Classified);
			FString Expected;
			if (E->TryGetStringField(TEXT("slotKinds"), Expected))
			{
				const auto& Ids = E->GetArrayField(TEXT("motionIds"));
				if (!TestTrue(Path + TEXT(" complete source slot table"), OK && Expected.Len() == L.SlotCount && Ids.Num() == L.SlotCount))
					return false;
				FString Ledger = FString::ChrN(L.SlotCount, '?');
				bool bMatches = true;
				auto Record = [&](int32 Slot, uint32 Id, TCHAR Kind)
				{
					if (!Ids.IsValidIndex(Slot) || Ledger[Slot] != '?') { bMatches = false; return; }
					Ledger[Slot] = Kind;
					bMatches &= Expected[Slot] == (Kind == 'U' ? 'C' : Kind) && uint32(Ids[Slot]->AsNumber()) == Id;
				};
				for (const auto& Slot : L.NullSlots) Record(Slot.SlotIndex, Slot.MotionId, 'N');
				for (const auto& Clip : L.Clips) Record(Clip.SlotIndex, Clip.MotionId, 'C');
				for (const auto& Clip : L.UnboundActions) Record(Clip.SlotIndex, Clip.MotionId, 'U');
				for (const auto& Clip : L.EmptyActions) Record(Clip.SlotIndex, Clip.MotionId, 'E');
				for (const auto& Tree : L.Trees) Record(int32(Tree->GetNumberField(TEXT("slotIndex"))), uint32(Tree->GetNumberField(TEXT("motionId"))), 'T');
				TestTrue(Path + TEXT(" unique slot, motion ID and payload class"), bMatches && !Ledger.Contains(TEXT("?")));
				Row->SetStringField(TEXT("slotClasses"), Ledger);
			}
			TArray<TSharedPtr<FJsonValue>> Issues;
			for (const auto& D : L.Diagnostics)
			{
				Issues.Add(MakeShared<FJsonValueString>(D.Message));
			}
			Row->SetArrayField(TEXT("diagnostics"), Issues);
		}
		else if (OK && Type == TEXT("fsmv2"))
		{
			FREMotionFsm F;
			OK = RE2UE::ReadFsmv2(Bytes, Path, uint32(E->GetNumberField(TEXT("version"))), E->GetStringField(TEXT("game")), F, Error);
			Row->SetNumberField(TEXT("nodes"), F.Nodes.Num());
		}
		else if (OK && Type == TEXT("motfsm2"))
		{
			FREMotionFsm F;
			OK = RE2UE::ReadMotfsm(Bytes, Path, F, Error, E->GetStringField(TEXT("game")));
			Row->SetNumberField(TEXT("nodes"), F.Nodes.Num());
		}
		else if (OK)
		{
			TSharedPtr<FJsonObject> Metadata;
			OK = Type == TEXT("jmap") ? RE2UE::ReadMotionJointMap(Bytes, Path, Metadata, Error) : RE2UE::ReadMotionUserVariables(Bytes, Path, Metadata, Error);
			if (OK)
			{
				Row->SetObjectField(TEXT("metadata"), Metadata);
			}
		}
		Row->SetBoolField(TEXT("readable"), OK);
		Row->SetStringField(TEXT("error"), Error);
		Rows.Add(MakeShared<FJsonValueObject>(Row));
	}
	auto Result = MakeShared<FJsonObject>();
	Result->SetArrayField(TEXT("files"), Rows);
	FString Output;
	FJsonSerializer::Serialize(Result, TJsonWriterFactory<>::Create(&Output));
	TestTrue(TEXT("Write all outcomes without hiding unsupported slots"), FFileHelper::SaveStringToFile(Output, *(Manifest + TEXT(".results.json"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREThreeGameMotionTreeTest, "RE2UE.ThreeGameMotion.Trees", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREThreeGameMotionTreeTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MOTION_TREE_ORACLE"));
	FString Text;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Read independent tree oracle"), FFileHelper::LoadFileToString(Text, *Manifest)) ||
	    !TestTrue(TEXT("Parse tree oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input)))
	{
		return false;
	}
	for (const auto& Row : Input->GetArrayField(TEXT("samples")))
	{
		const auto E = Row->AsObject();
		const FString Path = E->GetStringField(TEXT("source"));
		TArray<uint8> Bytes;
		FString Error;
		TSharedPtr<FJsonObject> Actual;
		if (!TestTrue(*Path, FFileHelper::LoadFileToArray(Bytes, *Path)))
		{
			continue;
		}
		const int32 Offset = int32(E->GetNumberField(TEXT("offset")));
		if (!TestTrue(*(Path + TEXT(" read tree")), RE2UE::ReadMotionTree(TConstArrayView<uint8>(Bytes).Slice(Offset, Bytes.Num() - Offset), Path, Actual, Error)))
		{
			AddInfo(Error);
			continue;
		}
		TestTrue(*(Path + TEXT(" every source field")), FJsonValue::CompareEqual(FJsonValueObject(Actual), FJsonValueObject(E->GetObjectField(TEXT("tree")))));
	}
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREThreeGameExternalMotionTest, "RE2UE.ThreeGameMotion.External", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREThreeGameExternalMotionTest::RunTest(const FString&)
{
	const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_EXTERNAL_MOTION"));
	TArray<uint8> Original;
	if (!TestTrue(TEXT("Read real external MOT932"), FFileHelper::LoadFileToArray(Original, *Path)))
	{
		return false;
	}
	FREMotionList List;
	List.SlotCount = 3;
	for (int32 I = 0; I < 3; ++I)
	{
		FREMotionExternalAction A;
		A.BankEntryIndex = 7;
		A.MotlistSource = TEXT("source/list.motlist");
		A.SlotIndex = I;
		A.MotionId = 50 + I;
		A.ReferenceType = 1;
		A.SlotFlags = 0x801;
		A.ResourcePath = I == 0 ? TEXT("motion/bound.mot") : I == 1 ? TEXT("motion/unbound.mot") : TEXT("motion/missing.mot");
		List.ExternalActions.Add(A);
	}
	RE2UE::ResolveExternalMotionActions(List,
	    [&](const FString& Reference, TArray<uint8>& Bytes, FString& Error)
	{
		if (Reference == TEXT("motion/missing.mot"))
		{
			Error = TEXT("fixture: dependency not extracted");
			return false;
		}
		Bytes = Original;
		if (Reference == TEXT("motion/unbound.mot"))
		{
			FMemory::Memzero(Bytes.GetData() + 16, 8); // Remove only the source bone descriptor in a copy.
		}
		return true;
	});
	TestEqual(TEXT("One real action retains source skeleton"), List.Clips.Num(), 1);
	TestEqual(TEXT("Absent source skeleton retains curves"), List.UnboundActions.Num(), 1);
	TestEqual(TEXT("Every external source identity remains queryable"), List.ExternalActions.Num(), 3);
	TestEqual(TEXT("Unbound and missing dependency are explicit"), List.Diagnostics.Num(), 2);
	if (List.Clips.Num() == 1 && List.UnboundActions.Num() == 1)
	{
		TestEqual(TEXT("Bank identity retained"), List.Clips[0].BankEntryIndex, 7);
		TestEqual(TEXT("Slot identity retained"), List.Clips[0].SlotIndex, 0);
		TestEqual(TEXT("Motion identity retained"), List.Clips[0].MotionId, uint32(50));
		TestEqual(TEXT("No target/source skeleton invented"), List.UnboundActions[0].Bones.Num(), 0);
		TestEqual(TEXT("Unbound curves are not discarded"), List.UnboundActions[0].Tracks.Num(), List.Clips[0].Tracks.Num());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREThreeGameMotionMetadataTest, "RE2UE.ThreeGameMotion.Metadata", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREThreeGameMotionMetadataTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MOTION_METADATA_ORACLE"));
	FString Text;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Read independent metadata oracle"), FFileHelper::LoadFileToString(Text, *Manifest)) ||
	    !TestTrue(TEXT("Parse metadata oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input)))
	{
		return false;
	}
	for (const auto& File : Input->GetArrayField(TEXT("files")))
	{
		const auto E = File->AsObject();
		const FString Path = E->GetStringField(TEXT("path"));
		TArray<uint8> Bytes;
		FString Error;
		TSharedPtr<FJsonObject> Actual;
		if (!TestTrue(*Path, FFileHelper::LoadFileToArray(Bytes, *Path)))
		{
			continue;
		}
		const int32 SliceOffset = E->HasField(TEXT("slice_offset")) ? int32(E->GetNumberField(TEXT("slice_offset"))) : 0;
		const int32 HeaderOffset = E->HasField(TEXT("header_offset")) ? int32(E->GetNumberField(TEXT("header_offset"))) : 0;
		const auto View = TConstArrayView<uint8>(Bytes).Slice(SliceOffset, Bytes.Num() - SliceOffset);
		const bool OK = Path.Contains(TEXT(".jmap.")) ? RE2UE::ReadMotionJointMap(View, Path, Actual, Error) : RE2UE::ReadMotionUserVariables(View, Path, Actual, Error, HeaderOffset);
		if (!TestTrue(*(Path + TEXT(" metadata")), OK))
		{
			AddInfo(Error);
			continue;
		}
		TestTrue(*(Path + TEXT(" every metadata field")), FJsonValue::CompareEqual(FJsonValueObject(Actual), FJsonValueObject(E->GetObjectField(TEXT("data")))));
	}
	return true;
}
