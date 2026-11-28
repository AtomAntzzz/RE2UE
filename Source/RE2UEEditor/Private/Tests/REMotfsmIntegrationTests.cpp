#include "Import/REAssetBuilder.h"
#include "REMotionFsmSource.h"
#include "REMotionLibrarySource.h"
#include "Misc/SecureHash.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNode_StateMachine.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/BlendSpace.h"
#include "Animation/Skeleton.h"
#include "UObject/StrongObjectPtr.h"
#include "AnimationStateMachineGraph.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_StateMachine.h"
#include "AnimStateNode.h"
#include "AssetCompilingManager.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Interfaces/IPluginManager.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationCommon.h"
#include "UObject/Package.h"
#include "UObject/MetaData.h"
#include "UObject/UnrealType.h"

namespace
{
	FString FsmManifestPath()
	{
		const FString Custom = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_LOCOMOTION_MANIFEST"));
		return Custom.IsEmpty() ? IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motfsm-2026-11-13/real-import-manifest.json") : Custom;
	}

	bool LoadFsmManifest(FAutomationTestBase& Test, TSharedPtr<FJsonObject>& Manifest)
	{
		const FString Path = FsmManifestPath();
		FString Json;
		return Test.TestTrue(TEXT("Read real locomotion import manifest"), FFileHelper::LoadFileToString(Json, *Path)) &&
		       Test.TestTrue(TEXT("Parse real locomotion import manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest));
	}

	FString SourceJsonHash(const FString& Json)
	{
		FTCHARToUTF8 Utf8(*Json);
		FSHAHash Hash;
		FSHA1::HashBuffer(Utf8.Get(), Utf8.Length(), Hash.Hash);
		return Hash.ToString();
	}

	bool CheckSavedLocomotion(FAutomationTestBase& Test, const TSharedPtr<FJsonObject>& Manifest)
	{
		auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *Manifest->GetStringField(TEXT("mesh")));
		auto* Animation = LoadObject<UAnimBlueprint>(nullptr, *Manifest->GetStringField(TEXT("animation_blueprint")));
		auto* Character = LoadObject<UBlueprint>(nullptr, *Manifest->GetStringField(TEXT("character_blueprint")));
		auto* Source = LoadObject<UDataAsset>(nullptr, *Manifest->GetStringField(TEXT("source_asset")));
		if (!Test.TestNotNull(TEXT("Load saved player mesh"), Mesh) || !Test.TestNotNull(TEXT("Load generated ABP"), Animation) || !Test.TestNotNull(TEXT("Load generated character BP"), Character) ||
		    !Test.TestNotNull(TEXT("Load source graph data"), Source))
		{
			return false;
		}
		if (!Test.TestNotNull(TEXT("ABP has generated class"), Animation->GeneratedClass.Get()) || !Test.TestNotNull(TEXT("Character BP has generated class"), Character->GeneratedClass.Get()))
		{
			return false;
		}
		Test.TestTrue(TEXT("ABP compiled without errors"), Animation->Status != BS_Error);
		Test.TestTrue(TEXT("Character compiled without errors"), Character->Status != BS_Error);
		Test.TestTrue(TEXT("Generated character inherits native ACharacter"), Character->GeneratedClass->IsChildOf(ACharacter::StaticClass()));
		Test.TestEqual(TEXT("Animation uses the mesh Skeleton"), Animation->TargetSkeleton.Get(), Mesh->GetSkeleton());
		auto* Defaults = Cast<ACharacter>(Character->GeneratedClass->GetDefaultObject());
		if (!Test.TestNotNull(TEXT("Character default object"), Defaults))
		{
			return false;
		}
		Test.TestEqual(TEXT("Character defaults retain body mesh"), Defaults->GetMesh()->GetSkeletalMeshAsset(), Mesh);
		Test.TestEqual(TEXT("Character defaults retain animation class"), Defaults->GetMesh()->GetAnimClass(), Animation->GeneratedClass.Get());
		for (const TCHAR* Name : {TEXT("Speed"), TEXT("Direction"), TEXT("VerticalSpeed"), TEXT("YawDelta")})
		{
			Test.TestNotNull(FString(TEXT("Generated double parameter ")) + Name, FindFProperty<FDoubleProperty>(Animation->GeneratedClass, Name));
		}
		for (const TCHAR* Name : {TEXT("IsFalling"), TEXT("WeaponMode")})
		{
			Test.TestNotNull(FString(TEXT("Generated bool parameter ")) + Name, FindFProperty<FBoolProperty>(Animation->GeneratedClass, Name));
		}
		TArray<UAnimGraphNode_StateMachine*> Machines;
		FBlueprintEditorUtils::GetAllNodesOfClass(Animation, Machines);
		Test.TestEqual(TEXT("Two editable state machines survive save"), Machines.Num(), 2);
		for (const TCHAR* Name : {TEXT("Locomotion"), TEXT("WeaponUpperBody")})
		{
			Test.TestTrue(FString(TEXT("State machine ")) + Name,
			    Machines.ContainsByPredicate([Name](const UAnimGraphNode_StateMachine* Machine) { return Machine->EditorStateMachineGraph->GetFName() == Name; }));
		}
		TArray<UAnimStateNode*> States;
		FBlueprintEditorUtils::GetAllNodesOfClass(Animation, States);
		for (const TCHAR* Name : {TEXT("Idle"), TEXT("Start"), TEXT("Move"), TEXT("Stop"), TEXT("TurnLeft"), TEXT("TurnRight"), TEXT("Jump"), TEXT("Fall"), TEXT("Land")})
		{
			Test.TestEqual(FString(TEXT("Both state machines retain ")) + Name, States.FilterByPredicate([Name](const UAnimStateNode* State) { return State->GetStateName() == Name; }).Num(), 2);
		}
		TArray<UAnimGraphNode_LayeredBoneBlend*> Layers;
		FBlueprintEditorUtils::GetAllNodesOfClass(Animation, Layers);
		if (Test.TestEqual(TEXT("One editable upper-body layer"), Layers.Num(), 1))
		{
			Test.TestEqual(TEXT("Upper-body layer starts at actual spine"), Layers[0]->Node.LayerSetup[0].BranchFilters[0].BoneName, FName(TEXT("Spine_0")));
		}
		for (const TCHAR* Key : {TEXT("normal_blend"), TEXT("weapon_blend")})
		{
			auto* Blend = LoadObject<UBlendSpace>(nullptr, *Manifest->GetStringField(Key));
			if (!Test.TestNotNull(TEXT("Reload saved speed blend"), Blend))
			{
				return false;
			}
			const bool bNormal = FString(Key) == TEXT("normal_blend");
			Test.TestEqual(TEXT("Blend retains actual motion samples"), Blend->GetNumberOfBlendSamples(), bNormal ? 16 : 4);
			Test.TestEqual(TEXT("Blend retains speed axis range"), Blend->GetBlendParameter(bNormal ? 1 : 0).Max, 600.f);
			if (bNormal)
			{
				Test.TestEqual(TEXT("Normal movement preserves direction minimum"), Blend->GetBlendParameter(0).Min, -180.f);
				Test.TestEqual(TEXT("Normal movement preserves direction maximum"), Blend->GetBlendParameter(0).Max, 180.f);
			}
		}
		TSharedPtr<FJsonObject> GraphJson;
		if (auto* Bank = Cast<UREMotionLibrarySource>(Source))
		{
			Test.TestEqual(TEXT("Complete saved source bank JSON survives reload"), SourceJsonHash(Bank->LibraryJson), Manifest->GetStringField(TEXT("source_json_sha1")));
			if (!Test.TestTrue(TEXT("Source bank metadata is valid JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Bank->LibraryJson), GraphJson)))
			{
				return false;
			}
			Test.TestEqual(
			    TEXT("Source profile roles survive reload"), GraphJson->GetObjectField(TEXT("playerProfileRoles"))->Values.Num(), int32(Manifest->GetNumberField(TEXT("expected_profile_roles"))));
			Test.TestEqual(
			    TEXT("Source profile clip identities survive reload"), GraphJson->GetArrayField(TEXT("playerProfileClips")).Num(), int32(Manifest->GetNumberField(TEXT("expected_animations"))));
		}
		else
		{
			auto* Fsm = Cast<UREMotionFsmSource>(Source);
			if (!Test.TestNotNull(TEXT("Expected source graph data class"), Fsm))
			{
				return false;
			}
			Test.TestTrue(TEXT("Source metadata survives as valid JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Fsm->GraphJson), GraphJson));
			if (GraphJson)
			{
				Test.TestTrue(TEXT("Upper-body source graph is retained"), GraphJson->HasTypedField<EJson::Object>(TEXT("upperBody")));
			}
		}
		for (const auto& Value : Manifest->GetArrayField(TEXT("animations")))
		{
			const auto& Row = Value->AsObject();
			auto* Sequence = LoadObject<UAnimSequence>(nullptr, *Row->GetStringField(TEXT("path")));
			if (!Test.TestNotNull(TEXT("Reload saved real motion"), Sequence))
			{
				return false;
			}
			Sequence->WaitOnExistingCompression();
			Test.TestTrue(TEXT("Saved real motion has compressed playback"), Sequence->IsCompressedDataValid());
			Test.TestEqual(TEXT("Saved real motion keeps keys"), Sequence->GetDataModel()->GetNumberOfKeys(), int32(Row->GetNumberField(TEXT("keys"))));
			Test.TestEqual(TEXT("Saved real motion keeps tracks"), Sequence->GetDataModel()->GetNumBoneTracks(), int32(Row->GetNumberField(TEXT("tracks"))));
			Test.TestEqual(TEXT("Saved real motion keeps Skeleton"), Sequence->GetSkeleton(), Mesh->GetSkeleton());
			Test.TestTrue(TEXT("CharacterMovement owns translation"), Sequence->bForceRootLock);
		}
		return true;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmRealImportTest, "RE2UE.MotionFSM.RealImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmRealImportTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Real source root configured"), Root.IsEmpty()))
	{
		return false;
	}
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Ch00Locomotion_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	FREPreparedAsset Body;
	Body.Type = TEXT("mesh");
	Body.LogicalPath = TEXT("character/_kit/body/body_000_m/body_000_m.mesh");
	Body.Source = Root / TEXT("natives/stm") / (Body.LogicalPath + TEXT(".260421070"));
	TArray<uint8> Bytes;
	FString Error;
	if (!TestTrue(TEXT("Read actual ch00 body bytes"), FFileHelper::LoadFileToArray(Bytes, *Body.Source)) ||
	    !TestTrue(TEXT("Parse actual ch00 body mesh"), RE2UE::ReadMesh(Bytes, Body.Source, Body.Mesh, Error)))
	{
		AddError(Error);
		return false;
	}
	for (const FString& Name : Body.Mesh.Materials)
	{
		FREPreparedMaterial Material;
		Material.Data.Name = Name;
		Body.Materials.Add(MoveTemp(Material));
	}
	TSet<FString> Completed;
	FREItemResult BodyResult;
	if (!TestTrue(TEXT("Import original body and Skeleton"), RE2UE::ImportPrepared(Body, Request, Completed, BodyResult)))
	{
		for (const auto& Issue : BodyResult.Issues)
		{
			AddError(Issue.Message);
		}
		return false;
	}
	auto* Mesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(BodyResult.MainAsset));
	if (!TestNotNull(TEXT("Imported ch00 body"), Mesh) || !TestNotNull(TEXT("Original ch00 Skeleton"), Mesh->GetSkeleton()))
	{
		return false;
	}
	const TArray<FTransform> OriginalPose = Mesh->GetSkeleton()->GetReferenceSkeleton().GetRefBonePose();
	// A mixed batch may target an unrelated skeleton for regular motion files.
	TStrongObjectPtr<USkeleton> AnimationTarget(NewObject<USkeleton>());
	Request.AnimationSkeleton = AnimationTarget->GetPathName();
	Request.LocomotionTargetMesh = Mesh->GetPathName();
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MOTFSM2_VERSION"), TEXT("45")}, {TEXT("MOTBANK_VERSION"), TEXT("4")}, {TEXT("MOTLIST_VERSION"), TEXT("1057")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Root;
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("appsystem/ch/ch000/motionfsm/ch000000.motfsm2");
	Entry.Type = TEXT("motfsm2");
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Prepare actual ch00 locomotion"), Prepared.Result.Outcome, EREItemOutcome::Validated))
	{
		for (const auto& Issue : Prepared.Result.Issues)
		{
			AddError(Issue.Message);
		}
		return false;
	}
	TestEqual(TEXT("Profile selects 24 actual source clips"), Prepared.Motions.Clips.Num(), 24);
	TestEqual(TEXT("Profile resolves 27 roles including explicit shared clips"), Prepared.LocomotionRoles.Num(), 27);
	FREItemResult Result = Prepared.Result;
	Completed.Reset();
	if (!TestTrue(TEXT("Build and save actual locomotion profile"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		for (const auto& Issue : Result.Issues)
		{
			AddError(Issue.Code + TEXT(": ") + Issue.Message);
		}
		return false;
	}
	const auto SavedTargets = RE2UE::Targets(Prepared, Request);
	TArray<FDateTime> SavedTimes;
	for (const auto& Target : SavedTargets)
	{
		SavedTimes.Add(IFileManager::Get().GetTimeStamp(*FPackageName::LongPackageNameToFilename(Target.Package, FPackageName::GetAssetPackageExtension())));
	}
	FREItemResult Repeated = Prepared.Result;
	TestTrue(TEXT("Existing full profile is accepted without Override"), RE2UE::ImportPrepared(Prepared, Request, Completed, Repeated));
	TestEqual(TEXT("Existing full profile is skipped"), Repeated.Outcome, EREItemOutcome::Skipped);
	FREOperationRequest OverrideRequest = Request;
	OverrideRequest.bReplaceExisting = true;
	FREItemResult OverrideResult = Prepared.Result;
	TestFalse(TEXT("Editable graph Override is rejected"), RE2UE::ImportPrepared(Prepared, OverrideRequest, Completed, OverrideResult));
	TestTrue(TEXT("Graph Override has an explicit diagnostic"), OverrideResult.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("LocomotionGraphExists"); }));
	// An additional required source clip makes the existing saved set incomplete,
	// without deleting any already generated artifact needed by the reload test.
	auto Partial = Prepared;
	Partial.Motions.Clips.Add(Prepared.Motions.Clips[0]);
	const auto PartialTargets = RE2UE::Targets(Partial, Request);
	FREItemResult PartialResult = Partial.Result;
	TestFalse(TEXT("Partial graph set is rejected before publication"), RE2UE::ImportPrepared(Partial, Request, Completed, PartialResult));
	TestTrue(TEXT("Partial graph set has an explicit diagnostic"), PartialResult.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("LocomotionPartialSet"); }));
	const FString AdditionalClip = PartialTargets[1 + Prepared.Motions.Clips.Num()].Package;
	TestNull(TEXT("Rejected partial import does not create missing clip"), RE2UE::ExistingAsset(AdditionalClip));
	for (int32 Index = 0; Index < SavedTargets.Num(); ++Index)
	{
		const auto& Target = SavedTargets[Index];
		TestEqual(TEXT("Rejected reimports leave saved outputs unchanged"),
		    IFileManager::Get().GetTimeStamp(*FPackageName::LongPackageNameToFilename(Target.Package, FPackageName::GetAssetPackageExtension())),
		    SavedTimes[Index]);
		TestFalse(TEXT("Rejected reimports leave outputs unmodified in memory"), RE2UE::ExistingAsset(Target.Package)->GetOutermost()->IsDirty());
	}
	for (bool bSourceOnly : {true, false})
	{
		FREOperationRequest PartialRequest = Request;
		PartialRequest.FlatTarget += bSourceOnly ? TEXT("_SourceOnly") : TEXT("_ClipOnly");
		const auto IsolatedTargets = RE2UE::Targets(Prepared, PartialRequest);
		const auto& ExistingTarget = IsolatedTargets[bSourceOnly ? 0 : 1];
		auto* Existing =
		    NewObject<UObject>(CreatePackage(*ExistingTarget.Package), ExistingTarget.Class, FName(FPackageName::GetShortName(ExistingTarget.Package)), RF_Public | RF_Standalone | RF_Transactional);
		Existing->GetOutermost()->GetMetaData().SetValue(Existing, TEXT("RE2UE.Locomotion.Mesh"), *Mesh->GetPathName());
		if (bSourceOnly)
		{
			CastChecked<UREMotionFsmSource>(Existing)->GraphJson = TEXT("Keep existing source edits");
		}
		else
		{
			CastChecked<UAnimSequence>(Existing)->bForceRootLock = false;
		}
		Existing->GetOutermost()->SetDirtyFlag(false);
		FREItemResult IsolatedResult = Prepared.Result;
		TestFalse(TEXT("A lone source or clip is preserved without Override"), RE2UE::ImportPrepared(Prepared, PartialRequest, Completed, IsolatedResult));
		TestTrue(TEXT("Lone output has explicit partial-set diagnostic"), IsolatedResult.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("LocomotionPartialSet"); }));
		TestFalse(TEXT("Existing lone output stays unmodified"), Existing->GetOutermost()->IsDirty());
		if (bSourceOnly)
		{
			TestEqual(TEXT("Existing source edits survive rejection"), CastChecked<UREMotionFsmSource>(Existing)->GraphJson, FString(TEXT("Keep existing source edits")));
		}
		else
		{
			TestFalse(TEXT("Existing clip properties survive rejection"), CastChecked<UAnimSequence>(Existing)->bForceRootLock);
		}
		TestNull(TEXT("Rejected lone-output import creates no character graph"), RE2UE::ExistingAsset(IsolatedTargets.Last().Package));
		TestTrue(TEXT("Rejected lone-output import publishes no assets"), IsolatedResult.Assets.IsEmpty());
	}
	auto Manifest = MakeShared<FJsonObject>();
	Manifest->SetStringField(TEXT("source_root"), Root);
	Manifest->SetStringField(TEXT("target_folder"), Request.FlatTarget);
	Manifest->SetStringField(TEXT("mesh"), Mesh->GetPathName());
	Manifest->SetStringField(TEXT("skeleton"), Mesh->GetSkeleton()->GetPathName());
	TArray<TSharedPtr<FJsonValue>> Animations;
	int32 GraphAssets = 0;
	for (const auto& Target : RE2UE::Targets(Prepared, Request))
	{
		TestTrue(TEXT("Every planned target is saved"), FPackageName::DoesPackageExist(Target.Package));
		UObject* Asset = RE2UE::ExistingAsset(Target.Package);
		if (!TestNotNull(TEXT("Every planned target reloads"), Asset))
		{
			return false;
		}
		if (auto* Sequence = Cast<UAnimSequence>(Asset))
		{
			TestTrue(TEXT("Imported source motion compression is ready"), Sequence->IsCompressedDataValid());
			auto Row = MakeShared<FJsonObject>();
			Row->SetStringField(TEXT("path"), Sequence->GetPathName());
			Row->SetNumberField(TEXT("keys"), Sequence->GetDataModel()->GetNumberOfKeys());
			Row->SetNumberField(TEXT("tracks"), Sequence->GetDataModel()->GetNumBoneTracks());
			Animations.Add(MakeShared<FJsonValueObject>(Row));
		}
		else if (Asset->IsA<UREMotionFsmSource>())
		{
			Manifest->SetStringField(TEXT("source_asset"), Asset->GetPathName());
		}
		else
		{
			++GraphAssets;
			const TCHAR* Key = Asset->IsA<UAnimBlueprint>()          ? TEXT("animation_blueprint")
			                   : Asset->IsA<UBlueprint>()            ? TEXT("character_blueprint")
			                   : Asset->GetName() == TEXT("BS_Move") ? TEXT("normal_blend")
			                                                         : TEXT("weapon_blend");
			Manifest->SetStringField(Key, Asset->GetPathName());
		}
	}
	TestEqual(TEXT("Four native graph assets saved"), GraphAssets, 4);
	TestEqual(TEXT("All selected actual source clips saved"), Animations.Num(), Prepared.Motions.Clips.Num());
	Manifest->SetArrayField(TEXT("animations"), Animations);
	for (int32 I = 0; I < OriginalPose.Num(); ++I)
	{
		TestTrue(TEXT("Profile preserves original character reference pose"), OriginalPose[I].Equals(Mesh->GetSkeleton()->GetReferenceSkeleton().GetRefBonePose()[I], 0.));
	}
	const FString ManifestPath = FsmManifestPath();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(ManifestPath), true);
	FString Json;
	FJsonSerializer::Serialize(Manifest, TJsonWriterFactory<>::Create(&Json));
	TestTrue(TEXT("Save fresh-process artifact manifest"), FFileHelper::SaveStringToFile(Json, *ManifestPath));
	AddInfo(TEXT("Actual ch00 profile assets: ") + Request.FlatTarget);
	return CheckSavedLocomotion(*this, Manifest);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPlayerLocomotionSnapshotTest, "RE2UE.PlayerLocomotionSnapshot.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPlayerLocomotionSnapshotTest::RunTest(const FString&)
{
	const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_LOCOMOTION_MANIFEST"));
	if (!TestFalse(TEXT("Explicit player artifact manifest configured"), Path.IsEmpty()))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Manifest;
	if (!LoadFsmManifest(*this, Manifest))
	{
		return false;
	}
	TArray<TSharedPtr<FJsonValue>> Animations;
	for (const auto& Value : Manifest->GetArrayField(TEXT("assets")))
	{
		const FString Package = Value->AsString();
		if (!TestTrue(TEXT("Imported player package exists on disk"), FPackageName::DoesPackageExist(Package)))
		{
			return false;
		}
		UObject* Asset = RE2UE::ExistingAsset(Package);
		if (!TestNotNull(TEXT("Imported player package loads"), Asset))
		{
			return false;
		}
		if (auto* Sequence = Cast<UAnimSequence>(Asset))
		{
			Sequence->WaitOnExistingCompression();
			auto Row = MakeShared<FJsonObject>();
			Row->SetStringField(TEXT("path"), Sequence->GetPathName());
			Row->SetNumberField(TEXT("keys"), Sequence->GetDataModel()->GetNumberOfKeys());
			Row->SetNumberField(TEXT("tracks"), Sequence->GetDataModel()->GetNumBoneTracks());
			Animations.Add(MakeShared<FJsonValueObject>(Row));
		}
		else if (auto* Bank = Cast<UREMotionLibrarySource>(Asset))
		{
			Manifest->SetStringField(TEXT("source_asset"), Bank->GetPathName());
			Manifest->SetStringField(TEXT("source_json_sha1"), SourceJsonHash(Bank->LibraryJson));
		}
		else
		{
			const TCHAR* Key = Asset->IsA<UAnimBlueprint>()          ? TEXT("animation_blueprint")
			                   : Asset->IsA<UBlueprint>()            ? TEXT("character_blueprint")
			                   : Asset->GetName() == TEXT("BS_Move") ? TEXT("normal_blend")
			                                                         : TEXT("weapon_blend");
			Manifest->SetStringField(Key, Asset->GetPathName());
		}
	}
	TestEqual(TEXT("All expected player source animations were imported"), Animations.Num(), int32(Manifest->GetNumberField(TEXT("expected_animations"))));
	Manifest->SetArrayField(TEXT("animations"), Animations);
	if (!CheckSavedLocomotion(*this, Manifest) || HasAnyErrors())
	{
		return false;
	}
	FString Json;
	FJsonSerializer::Serialize(Manifest, TJsonWriterFactory<>::Create(&Json));
	return TestTrue(TEXT("Save artifact baseline for independent fresh-process reload"), FFileHelper::SaveStringToFile(Json, *Path));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmReloadTest, "RE2UE.MotionFSMReload.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmReloadTest::RunTest(const FString&)
{
	TSharedPtr<FJsonObject> Manifest;
	return LoadFsmManifest(*this, Manifest) && CheckSavedLocomotion(*this, Manifest);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmRuntimeTest, "RE2UE.MotionFSMRuntime.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmRuntimeTest::RunTest(const FString&)
{
	TSharedPtr<FJsonObject> Manifest;
	if (!LoadFsmManifest(*this, Manifest))
	{
		return false;
	}
	auto* Blueprint = LoadObject<UBlueprint>(nullptr, *Manifest->GetStringField(TEXT("character_blueprint")));
	if (!TestNotNull(TEXT("Load saved playable character blueprint"), Blueprint))
	{
		return false;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	FTestWorldWrapper World;
	if (!TestTrue(TEXT("Create isolated runtime world"), World.CreateTestWorld(EWorldType::Game)))
	{
		return false;
	}
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Character = World.GetTestWorld()->SpawnActor<ACharacter>(Blueprint->GeneratedClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	auto* ControlCharacter = World.GetTestWorld()->SpawnActor<ACharacter>(Blueprint->GeneratedClass, FVector(1000, 0, 0), FRotator::ZeroRotator, Spawn);
	auto* Controller = World.GetTestWorld()->SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("Spawn generated character"), Character) || !TestNotNull(TEXT("Spawn synchronized normal-pose control"), ControlCharacter) ||
	    !TestNotNull(TEXT("Spawn real controller"), Controller))
	{
		return false;
	}
	ControlCharacter->AutoPossessPlayer = EAutoReceiveInput::Disabled;
	// Match GameMode's local-controller initialization; this test has no LocalPlayer viewport.
	Controller->SetAsLocalPlayerController();
	Controller->Possess(Character);
	if (!TestTrue(TEXT("Begin isolated runtime play"), World.BeginPlayInTestWorld()))
	{
		return false;
	}
	// A headless world has no viewport/player login to deliver the client restart.
	// Use the native pawn lifecycle so its generated input delegates are installed.
	Character->PawnClientRestart();
	Character->EnableInput(Controller);
	auto* Movement = Character->GetCharacterMovement();
	auto* Component = Character->GetMesh();
	auto* ControlMovement = ControlCharacter->GetCharacterMovement();
	auto* ControlComponent = ControlCharacter->GetMesh();
	// Controlled movement inputs isolate animation behavior from floor collision.
	// The generated BP and AnimInstance still execute their native runtime graphs.
	Movement->SetComponentTickEnabled(false);
	Component->SetComponentTickEnabled(false);
	Component->bEnableUpdateRateOptimizations = false;
	ControlMovement->SetComponentTickEnabled(false);
	ControlComponent->SetComponentTickEnabled(false);
	ControlComponent->bEnableUpdateRateOptimizations = false;
	auto* Instance = Component->GetAnimInstance();
	if (!TestNotNull(TEXT("Generated animation instance is live"), Instance))
	{
		return false;
	}
	const int32 NormalMachine = Instance->GetStateMachineIndex(TEXT("Locomotion"));
	if (!TestTrue(TEXT("Runtime state machine found by name"), NormalMachine != INDEX_NONE))
	{
		return false;
	}
	auto* Speed = FindFProperty<FDoubleProperty>(Instance->GetClass(), TEXT("Speed"));
	auto* Direction = FindFProperty<FDoubleProperty>(Instance->GetClass(), TEXT("Direction"));
	auto* Falling = FindFProperty<FBoolProperty>(Instance->GetClass(), TEXT("IsFalling"));
	auto* Weapon = FindFProperty<FBoolProperty>(Instance->GetClass(), TEXT("WeaponMode"));
	if (!TestNotNull(TEXT("Speed runtime parameter"), Speed) || !TestNotNull(TEXT("Direction runtime parameter"), Direction) || !TestNotNull(TEXT("Falling runtime parameter"), Falling) ||
	    !TestNotNull(TEXT("Weapon runtime parameter"), Weapon))
	{
		return false;
	}
	auto Step = [&](FVector Velocity, EMovementMode Mode, int32 Frames)
	{
		Movement->SetMovementMode(Mode);
		ControlMovement->SetMovementMode(Mode);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Movement->Velocity = Velocity;
			ControlMovement->Velocity = Velocity;
			World.TickTestWorld(1.f / 60.f);
			Component->TickAnimation(1.f / 60.f, false);
			Component->RefreshBoneTransforms();
			ControlComponent->TickAnimation(1.f / 60.f, false);
			ControlComponent->RefreshBoneTransforms();
		}
	};
	Step(FVector::ZeroVector, MOVE_Walking, 30);
	TestEqual(TEXT("Grounded stationary character plays Idle"), Instance->GetCurrentStateName(NormalMachine), FName(TEXT("Idle")));
	Step(FVector(150, 0, 0), MOVE_Walking, 12);
	if (!TestEqual(TEXT("Moving input enters the source Start state"), Instance->GetCurrentStateName(NormalMachine), FName(TEXT("Start")))) return false;
	const auto* Machine = Instance->GetStateMachineInstance(NormalMachine);
	const int32 StartIndex = Machine->GetStateIndex(TEXT("Start"));
	const float StartLength = Instance->GetRelevantAnimLength(NormalMachine, StartIndex);
	const float StartRemaining = Instance->GetRelevantAnimTimeRemaining(NormalMachine, StartIndex);
	if (!TestTrue(TEXT("Start exposes its actual finite source duration"), FMath::IsFinite(StartLength) && StartLength > 0 &&
	    FMath::IsFinite(StartRemaining) && StartRemaining > .12f && StartRemaining <= StartLength)) return false;
	AddInfo(FString::Printf(TEXT("Actual Start duration %.6f seconds; transition threshold 0.12 seconds remaining"), StartLength));
	// The three games have different real start lengths (MHW is 229/60 seconds).
	// Check both sides of the generated rule instead of inheriting DD2's 3-second wait.
	Step(FVector(150, 0, 0), MOVE_Walking, FMath::Max(0, FMath::FloorToInt((StartRemaining - .12f) * 60.f) - 1));
	TestEqual(TEXT("Start remains active before its source ending threshold"), Instance->GetCurrentStateName(NormalMachine), FName(TEXT("Start")));
	TestTrue(TEXT("Source Start has not yet reached the transition threshold"), Instance->GetRelevantAnimTimeRemaining(NormalMachine, StartIndex) > .12f);
	Step(FVector(150, 0, 0), MOVE_Walking, 4);
	TestEqual(TEXT("Walking reaches Move after Start"), Instance->GetCurrentStateName(NormalMachine), FName(TEXT("Move")));
	TestEqual(TEXT("ABP derives speed from CharacterMovement"), Speed->GetPropertyValue_InContainer(Instance), 150.);
	TestFalse(TEXT("Grounded movement clears falling input"), Falling->GetPropertyValue_InContainer(Instance));
	Step(FVector(0, 150, 0), MOVE_Walking, 30);
	TestTrue(TEXT("Rightward velocity drives 2D blend direction"), FMath::IsNearlyEqual(Direction->GetPropertyValue_InContainer(Instance), 90., .01));
	Step(FVector(-150, 0, 0), MOVE_Walking, 30);
	TestTrue(TEXT("Backward velocity drives 2D blend seam"), FMath::IsNearlyEqual(FMath::Abs(Direction->GetPropertyValue_InContainer(Instance)), 180., .01));
	Step(FVector(350, 0, 0), MOVE_Walking, 30);
	TestEqual(TEXT("Running speed reaches native graph"), Speed->GetPropertyValue_InContainer(Instance), 350.);
	Step(FVector(600, 0, 0), MOVE_Walking, 30);
	TestEqual(TEXT("Dash speed reaches native graph"), Speed->GetPropertyValue_InContainer(Instance), 600.);
	Step(FVector(150, 0, 300), MOVE_Falling, 20);
	TestTrue(TEXT("Airborne character sets falling input"), Falling->GetPropertyValue_InContainer(Instance));
	TestEqual(TEXT("Upward velocity selects Jump"), Instance->GetCurrentStateName(NormalMachine), FName(TEXT("Jump")));
	Step(FVector(150, 0, -300), MOVE_Falling, 20);
	TestEqual(TEXT("Downward velocity selects Fall"), Instance->GetCurrentStateName(NormalMachine), FName(TEXT("Fall")));
	Step(FVector::ZeroVector, MOVE_Walking, 1);
	TestEqual(TEXT("Ground contact selects Land"), Instance->GetCurrentStateName(NormalMachine), FName(TEXT("Land")));
	Step(FVector::ZeroVector, MOVE_Walking, 180);
	TestEqual(TEXT("Landing returns to Idle"), Instance->GetCurrentStateName(NormalMachine), FName(TEXT("Idle")));
	if (!TestNotNull(TEXT("Generated character input bindings are live"), Character->InputComponent.Get()))
	{
		return false;
	}
	FInputKeyBinding* Toggle = Character->InputComponent->KeyBindings.FindByPredicate([](const FInputKeyBinding& Key) { return Key.Chord.Key == EKeys::Q && Key.KeyEvent == IE_Pressed; });
	if (!TestNotNull(TEXT("Q key is bound to generated weapon toggle"), Toggle))
	{
		return false;
	}
	Toggle->KeyDelegate.Execute(EKeys::Q);
	Step(FVector::ZeroVector, MOVE_Walking, 30);
	TestTrue(TEXT("Character Q event activates weapon layer"), Weapon->GetPropertyValue_InContainer(Instance));
	const auto& WeaponPose = Component->GetComponentSpaceTransforms();
	const auto& NormalPose = ControlComponent->GetComponentSpaceTransforms();
	if (!TestEqual(TEXT("Synchronized pose control has matching bone count"), WeaponPose.Num(), NormalPose.Num()))
	{
		return false;
	}
	bool bWeaponChangesPose = false;
	for (int32 Bone = 0; Bone < WeaponPose.Num(); ++Bone)
	{
		bWeaponChangesPose |= !WeaponPose[Bone].Equals(NormalPose[Bone], .001);
	}
	TestTrue(TEXT("Weapon graph changes evaluated pose versus synchronized normal control"), bWeaponChangesPose);
	Toggle->KeyDelegate.Execute(EKeys::Q);
	Step(FVector::ZeroVector, MOVE_Walking, 30);
	TestFalse(TEXT("Character Q event returns to normal layer"), Weapon->GetPropertyValue_InContainer(Instance));
	for (int32 Bone = 0; Bone < Component->GetComponentSpaceTransforms().Num(); ++Bone)
	{
		TestTrue(TEXT("Disabling weapon restores synchronized normal pose"), Component->GetComponentSpaceTransforms()[Bone].Equals(ControlComponent->GetComponentSpaceTransforms()[Bone], .001));
	}
	const auto& Pose = Component->GetComponentSpaceTransforms();
	TestEqual(TEXT("Native graph evaluates every body bone"), Pose.Num(), Component->GetSkeletalMeshAsset()->GetRefSkeleton().GetNum());
	TestFalse(TEXT("Native graph pose is finite"), Pose.ContainsByPredicate([](const FTransform& Bone) { return Bone.ContainsNaN(); }));
	World.ForwardErrorMessages(this);
	AddInfo(TEXT("Runtime check exercises saved native graphs with controlled CharacterMovement inputs; it is not visual acceptance or full movement-physics validation."));
	return true;
}
