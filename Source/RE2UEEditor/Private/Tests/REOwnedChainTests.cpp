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
	const bool bChain2 = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_OWNED_CHAIN_GAME")) != TEXT("PRAGMATA");
	const FString Game = bChain2 ? TEXT("ONIMUSHA") : TEXT("PRAGMATA");
	const FString SourceRoot = FPlatformMisc::GetEnvironmentVariable(bChain2 ? TEXT("RE2UE_TEST_ONIMUSHA_ROOT") : TEXT("RE2UE_TEST_PRAGMATA_ROOT"));
	const FString OwnedMeshPath = bChain2 ? TEXT("art/model/item/it0/it012_0017/it012_0017_00.mesh") : TEXT("character/ch/ch09/ch0900/20/ch0900_20.mesh");
	const FString OwnedChainPath = bChain2 ? TEXT("art/model/item/it0/it012_0017/it012_0017_00.chain2") : TEXT("character/ch/ch09/ch0900/20/ch0900_20_chain.chain");
	const FString OwnedPrefabPath = bChain2 ? TEXT("gamedesign/action/enemy/em510/common/shell/shl_e510_010/shl_e510_010.pfb.18") : TEXT("character/prefab/ch09000/ch09000_hair.pfb.18");
	const FString MeshVersion = bChain2 ? TEXT("260209350") : TEXT("251121828");
	const FString ChainVersion = bChain2 ? TEXT("17") : TEXT("55");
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
	const int32 BeforeChain = bChain2 ? 16 : 2;
	FMemory::Memcpy(Bytes.GetData() + 64, &BeforeChain, sizeof(BeforeChain));
	if (!TestTrue(TEXT("Read shortened owner slice"), RE2UE::ReadChainOwner(Bytes, OwnedPrefabPath, OwnedMeshPath, Refs, Error, bChain2))) return false;
	TestFalse(TEXT("A chain outside the mesh object cannot bind"), Refs.Contains(OwnedChainPath));
	const FString Other = Platform / TEXT("other.pfb.18");
	if (!TestTrue(TEXT("Write conflicting owner"), FFileHelper::SaveArrayToFile(Bytes, *Other))) return false;
	auto Conflict = RE2UE::Prepare(Library, Entry, Binding, true);
	TestFalse(TEXT("Inconsistent owners cannot bind"), Conflict.OwnedChain.IsValid());
	TestTrue(TEXT("Ambiguity is reported"), Conflict.Result.Issues.ContainsByPredicate([](const FREIssue& I){ return I.Code == TEXT("ChainOwnerUnresolved"); }));
	IFileManager::Get().Delete(*Other);
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestTrue(TEXT("Normal mesh preparation reads its explicit source chain"), Prepared.OwnedChain.IsValid())) return false;
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = FString(TEXT("/Game/RE2UEAcceptance/OwnedChain")) / Game / Unique;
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
	const FString Game = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_OWNED_CHAIN_GAME")) == TEXT("PRAGMATA") ? TEXT("PRAGMATA") : TEXT("ONIMUSHA");
	FString Package;
	if (!TestTrue(TEXT("Read prior import manifest"), FFileHelper::LoadFileToString(Package, *(FPaths::ProjectSavedDir() / (TEXT("RE2UEOwnedChain") + Game + TEXT(".txt")))))) return false;
	auto* Mesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(Package));
	if (!TestNotNull(TEXT("Reload skeletal mesh"), Mesh)) return false;
	auto* Physics = Mesh->GetPhysicsAsset();
	const auto BPClass = Mesh->GetPostProcessAnimBlueprint();
	if (!TestNotNull(TEXT("Reload assigned physics asset"), Physics) || !TestNotNull(TEXT("Reload assigned post-process class"), BPClass.Get())) return false;
	auto* Blueprint = Cast<UAnimBlueprint>(BPClass->ClassGeneratedBy);
	return TestTrue(TEXT("Saved blueprint targets this skeleton"), Blueprint && Blueprint->TargetSkeleton == Mesh->GetSkeleton())
	    && TestTrue(TEXT("Saved physics contains simulated bodies and constraints"), Physics->SkeletalBodySetups.Num() > 1 && Physics->ConstraintSetup.Num() > 0);
}
