#include "Import/REAssetBuilder.h"
#include "Import/REOwnedChain.h"
#include "Operations/REChainOwnerPreparation.h"
#include "Import/REChainBuilder.h"
#include "Formats/REModelPartsReader.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/ScopeExit.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5PlatformChainOwnerTest, "RE2UE.OwnedChain.DMC5PlatformSuffix", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5PlatformChainOwnerTest::RunTest(const FString&)
{
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_ROOT")) / TEXT("natives/x64");
	const FString Mesh = TEXT("character/enemy/em0200/em0200.mesh");
	const FString Chain = TEXT("character/enemy/em0200/em0200.chain.21");
	const FString Owner = TEXT("prefab/character/enemy/em0200_riot.pfb.16");
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/OwnedChain") / FGuid::NewGuid().ToString());
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	const FString Native = Root / TEXT("natives/x64");
	const FString OwnerPath = Native / TEXT("owner.pfb.16.x64");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Native / Chain), true);
	if (!TestTrue(TEXT("Copy owner with platform suffix"), IFileManager::Get().Copy(*OwnerPath, *(Source / Owner)) == COPY_OK) ||
	    !TestTrue(TEXT("Copy chain declared by the owner"), IFileManager::Get().Copy(*(Native / Chain), *(Source / Chain)) == COPY_OK)) return false;
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DMC5");
	Library.Versions.Add(TEXT("CHAIN_VERSION"), TEXT("21"));
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library.Game;
	Binding.Platform = TEXT("x64");
	Binding.Root = Root;
	FREPreparedAsset Prepared;
	Prepared.LogicalPath = Mesh;
	Prepared.Source = (Native / Mesh) + TEXT(".1808282334");
	RE2UE::PrepareOwnedChain(Prepared, Library, Binding, nullptr);
	if (!TestTrue(TEXT("Platform-suffixed prefab binds its mesh's chain"), Prepared.OwnedChain.IsValid())) return false;
	TestEqual(TEXT("Resolved the explicit chain"), Prepared.OwnedChain->Source, Native / Chain);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOwnedChainImportTest, "RE2UE.OwnedChain.Import", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOwnedChainImportTest::RunTest(const FString&)
{
	const FString Selected = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_OWNED_CHAIN_GAME"));
	const bool bRE9 = Selected == TEXT("RE9");
	const bool bChain2 = Selected != TEXT("PRAGMATA");
	const FString Game = bRE9 ? TEXT("RE9") : bChain2 ? TEXT("ONIMUSHA") : TEXT("PRAGMATA");
	const FString SourceRoot = FPlatformMisc::GetEnvironmentVariable(bRE9 ? TEXT("RE2UE_TEST_RE9_NATIVE") : bChain2 ? TEXT("RE2UE_TEST_ONIMUSHA_ROOT") : TEXT("RE2UE_TEST_PRAGMATA_ROOT"));
	const FString OwnedMeshPath = bRE9 ? TEXT("character/ch/ch44/4400/00/00/ch4400_00_00.mesh") : bChain2 ? TEXT("art/model/item/it0/it012_0017/it012_0017_00.mesh") : TEXT("character/ch/ch09/ch0900/20/ch0900_20.mesh");
	const FString OwnedChainPath = bRE9 ? TEXT("character/ch/ch44/4400/00/00/ch4400_00_00.chain2") : bChain2 ? TEXT("art/model/item/it0/it012_0017/it012_0017_00.chain2") : TEXT("character/ch/ch09/ch0900/20/ch0900_20_chain.chain");
	const FString OwnedPrefabPath = bRE9 ? TEXT("character/ch/ch44/4400/00/ch4400_00_000.pfb.18") : bChain2 ? TEXT("gamedesign/action/enemy/em510/common/shell/shl_e510_010/shl_e510_010.pfb.18") : TEXT("character/prefab/ch09000/ch09000_hair.pfb.18");
	const FString MeshVersion = bRE9 ? TEXT("250925211") : bChain2 ? TEXT("260209350") : TEXT("251121828");
	const FString ChainVersion = bRE9 ? TEXT("15") : bChain2 ? TEXT("17") : TEXT("55");
	const FString Unique = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Fixture = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/OwnedChain") / Unique);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Fixture, false, true); };
	const FString Platform = Fixture / TEXT("natives/stm");
	auto Copy = [&](const FString& Resource)
	{
		const FString Dest = Platform / Resource;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Dest), true);
		return TestTrue(Resource, IFileManager::Get().Copy(*Dest, *(SourceRoot / Resource)) == COPY_OK);
	};
	if (!Copy(OwnedMeshPath + TEXT(".") + MeshVersion) || !Copy(OwnedChainPath + TEXT(".") + ChainVersion)) return false;
	if (bRE9 && !Copy(TEXT("streaming/") + OwnedMeshPath + TEXT(".") + MeshVersion)) return false;
	FREAssetLibrary Library;
	Library.Game = Library.Id = Game;
	Library.Versions.Add(TEXT("MESH_VERSION"), MeshVersion);
	Library.Versions.Add(TEXT("MDF2_VERSION"), TEXT("51"));
	Library.Versions.Add(bChain2 ? TEXT("CHAIN2_VERSION") : TEXT("CHAIN_VERSION"), ChainVersion);
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Fixture;
	FREAssetEntry Entry;
	Entry.Path = Entry.Key = OwnedMeshPath;
	Entry.Type = TEXT("mesh");
	TestFalse(TEXT("Matching filenames alone never bind"), RE2UE::Prepare(Library, Entry, Binding, true).OwnedChain.IsValid());
	if (!Copy(OwnedPrefabPath)) return false;
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Load real owner"), FFileHelper::LoadFileToArray(Bytes, *(Platform / OwnedPrefabPath)))) return false;
	FString Error;
	TArray<FString> Refs;
	// Leave the same resource table and all instances, but remove the chain from the mesh's component slice.
	const int32 BeforeChain = bRE9 ? 6 : bChain2 ? 16 : 2;
	FMemory::Memcpy(Bytes.GetData() + 64, &BeforeChain, sizeof(BeforeChain));
	if (!bRE9 && !TestTrue(TEXT("Read shortened owner slice"), RE2UE::ReadChainOwner(Bytes, OwnedPrefabPath, OwnedMeshPath, Refs, Error, bChain2))) return false;
	if (!bRE9) TestFalse(TEXT("A chain outside the mesh object cannot bind"), Refs.Contains(OwnedChainPath));
	const FString Other = Platform / TEXT("other.pfb.18");
	if (!TestTrue(TEXT("Write conflicting owner"), FFileHelper::SaveArrayToFile(Bytes, *Other))) return false;
	auto Conflict = RE2UE::Prepare(Library, Entry, Binding, true);
	TestFalse(TEXT("Inconsistent owners cannot bind"), Conflict.OwnedChain.IsValid());
	TestTrue(TEXT("Ambiguity is reported"), Conflict.Result.Issues.ContainsByPredicate([](const FREIssue& I){ return I.Code == TEXT("ChainOwnerUnresolved"); }));
	IFileManager::Get().Delete(*Other);
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestTrue(TEXT("Normal mesh preparation reads its explicit source chain"), Prepared.OwnedChain.IsValid()))
	{
		for (const auto& Issue : Prepared.Result.Issues) AddError(Issue.Message);
		return false;
	}
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = FString(bRE9 ? TEXT("/Game/RE9Acceptance/Physics/OwnedChain") : TEXT("/Game/RE2UEAcceptance/OwnedChain")) / Game / Unique;
	TSet<FString> Completed;
	FREItemResult Imported = Prepared.Result;
	if (!TestTrue(TEXT("Import mesh and chain together"), RE2UE::ImportPrepared(Prepared, Request, Completed, Imported))) return false;
	auto* Mesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(Imported.MainAsset));
	if (!TestNotNull(TEXT("Saved skeletal mesh"), Mesh)) return false;
	auto Incompatible = Prepared.OwnedChain->Chain;
	Incompatible.Groups[0].TerminateBoneName = TEXT("MissingSourceTerminal");
	TArray<FString> BindingWarnings;
	TestFalse(TEXT("A missing terminal prevents automatic binding"), RE2UE::CheckChainMesh(Incompatible, Mesh, Error, BindingWarnings, true));
	auto* Physics = Mesh->GetPhysicsAsset();
	const auto BlueprintClass = Mesh->GetPostProcessAnimBlueprint();
	if (!Physics || !BlueprintClass)
	{
		for (const auto& Detail : Imported.Issues) AddInfo(Detail.Message);
		AddError(TEXT("Expected both automatic chain assignments"));
		return false;
	}
	Completed.Reset();
	Request.bReplaceExisting = true;
	FREItemResult Repeated;
	if (!TestTrue(TEXT("Repeat mesh import"), RE2UE::ImportPrepared(Prepared, Request, Completed, Repeated))) return false;
	TestTrue(TEXT("Both assignments preserved"), Mesh->GetPhysicsAsset() == Physics && Mesh->GetPostProcessAnimBlueprint() == BlueprintClass);
	TestTrue(TEXT("Existing assignment branch executed"), Repeated.Issues.ContainsByPredicate([](const FREIssue& I){ return I.Code == TEXT("KeptMeshPhysics"); }));
	// Verify that a user-supplied class also protects an intentionally empty physics slot.
	Mesh->SetPhysicsAsset(nullptr);
	Mesh->SetPostProcessAnimBlueprint(UAnimInstance::StaticClass());
	FREItemResult Kept;
	RE2UE::AttachOwnedChain(*Prepared.OwnedChain, Mesh, Request, Completed, Kept);
	TestTrue(TEXT("Custom post-process and empty physics slot preserved"), !Mesh->GetPhysicsAsset() && Mesh->GetPostProcessAnimBlueprint() == UAnimInstance::StaticClass());
	Mesh->SetPhysicsAsset(Physics);
	Mesh->SetPostProcessAnimBlueprint(BlueprintClass);
	return TestTrue(TEXT("Record package for independent reload"), FFileHelper::SaveStringToFile(Imported.MainAsset, *(FPaths::ProjectSavedDir() / (TEXT("RE2UEOwnedChain") + Game + TEXT(".txt")))));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOwnedChainReloadTest, "RE2UE.OwnedChain.Reload", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOwnedChainReloadTest::RunTest(const FString&)
{
	const FString Selected = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_OWNED_CHAIN_GAME"));
	const FString Game = Selected.IsEmpty() ? TEXT("ONIMUSHA") : Selected;
	FString Package;
	if (!TestTrue(TEXT("Read prior import manifest"), FFileHelper::LoadFileToString(Package, *(FPaths::ProjectSavedDir() / (TEXT("RE2UEOwnedChain") + Game + TEXT(".txt")))))) return false;
	auto* Mesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(Package));
	if (!TestNotNull(TEXT("Reload skeletal mesh"), Mesh)) return false;
	auto* Physics = Mesh->GetPhysicsAsset();
	const auto BPClass = Mesh->GetPostProcessAnimBlueprint();
	if (!TestNotNull(TEXT("Reload assigned physics asset"), Physics) || !TestNotNull(TEXT("Reload assigned post-process class"), BPClass.Get())) return false;
	if (Game == TEXT("RE9"))
	{
		// ch4400_00_00 has four native capsules and one sphere. Four tapered shapes and
		// two capsules with absent source bones cannot be represented on this mesh.
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		TArray<FTransform> Pose = Ref.GetRefBonePose();
		for (int32 I = 1; I < Pose.Num(); ++I) Pose[I] *= Pose[Ref.GetParentIndex(I)];
		for (const TCHAR* Side : {TEXT("L"), TEXT("R")})
		{
			for (const bool bClavicle : {false, true})
			{
				const FName Start(FString(Side) + (bClavicle ? TEXT("_Arm_Clavicle") : TEXT("_Arm_Lower")));
				const FName End(FString(Side) + (bClavicle ? TEXT("_Arm_Upper") : TEXT("_Arm_Lower_Twist_3")));
				const auto* Body = Physics->SkeletalBodySetups.IsValidIndex(Physics->FindBodyIndex(Start)) ? Physics->SkeletalBodySetups[Physics->FindBodyIndex(Start)].Get() : nullptr;
				if (!TestNotNull(Start.ToString(), Body) || !TestEqual(Start.ToString(), Body->AggGeom.SphylElems.Num(), 1)) return false;
				const auto& Capsule = Body->AggGeom.SphylElems[0];
				const int32 A = Ref.FindBoneIndex(Start), B = Ref.FindBoneIndex(End);
				if (!TestTrue(TEXT("Both capsule bones reload"), A != INDEX_NONE && B != INDEX_NONE)) return false;
				const FVector Delta = Pose[A].InverseTransformPosition(Pose[B].GetTranslation());
				TestTrue(Start.ToString(), Capsule.Center.Equals(Delta * .5, .01) && FMath::IsNearlyEqual(double(Capsule.Length), Delta.Size(), .01)
				    && FMath::IsNearlyEqual(Capsule.Radius, bClavicle ? 30.f : 23.f, .001f));
			}
		}
		const auto* Spine = Physics->SkeletalBodySetups.IsValidIndex(Physics->FindBodyIndex(TEXT("Spine_2"))) ? Physics->SkeletalBodySetups[Physics->FindBodyIndex(TEXT("Spine_2"))].Get() : nullptr;
		if (!TestNotNull(TEXT("Spine sphere"), Spine) || !TestEqual(TEXT("One spine sphere"), Spine->AggGeom.SphereElems.Num(), 1)) return false;
		const auto& Sphere = Spine->AggGeom.SphereElems[0];
		TestTrue(TEXT("Source sphere center and radius"), Sphere.Center.IsNearlyZero(.001) && FMath::IsNearlyEqual(Sphere.Radius, 78.f, .001f));
	}
	auto* Blueprint = Cast<UAnimBlueprint>(BPClass->ClassGeneratedBy);
	return TestTrue(TEXT("Saved blueprint targets this skeleton"), Blueprint && Blueprint->TargetSkeleton == Mesh->GetSkeleton())
	    && TestTrue(TEXT("Saved physics contains simulated bodies and constraints"), Physics->SkeletalBodySetups.Num() > 1 && Physics->ConstraintSetup.Num() > 0);
}
