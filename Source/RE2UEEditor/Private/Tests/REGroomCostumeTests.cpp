#include "Formats/RESceneReader.h"
#include "Dom/JsonObject.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Serialization/JsonSerializer.h"
#include "Operations/REGroomOwnerPreparation.h"
#include "Import/REAssetBuilder.h"
#include "Import/REGroomBuilder.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GroomAsset.h"
#include "GroomComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGroomCostumeTest, "RE2UE.Groom.Costume.Selection", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGroomCostumeTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_GROOM_SOURCE_PRAGMATA"));
	TArray<FString> Paths;
	IFileManager::Get().FindFilesRecursive(Paths, *(Root / TEXT("natives/stm/character/prefab")), TEXT("*.pfb.18"), true, false);
	TMap<FString, FString> HairMeshes;
	int32 Profiles = 0;
	for (const FString& Path : Paths)
	{
		FString Logical = Path;
		FPaths::MakePathRelativeTo(Logical, *(Root / TEXT("natives/stm/")));
		Logical.RemoveFromEnd(TEXT(".18"));
		if (!RE2UE::IsPragmataGroomPrefab(Logical)) continue;
		++Profiles;
		TArray<uint8> Bytes;
		FString Error;
		FREScene Scene;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path) || !RE2UE::ReadScene(Bytes, Path, Scene, Error))
		{
			AddError(Path + TEXT(" ") + Error);
			continue;
		}
		int32 Selected = 0;
		for (const auto& Node : Scene.Nodes)
		{
			for (const auto& Mesh : Node.Meshes)
			{
				if (Mesh.Strands.IsEmpty()) continue;
				++Selected;
				HairMeshes.Add(Mesh.Strands, Mesh.Mesh);
			}
		}
		TestEqual(*Path, Selected, 1);
	}
	TestEqual(TEXT("All authored costume files"), Profiles, 8);
	TestEqual(TEXT("Unique grooms"), HairMeshes.Num(), 6);
	int32 Shared = 0;
	for (const auto& Pair : HairMeshes)
	{
		if (Pair.Value == TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh")) ++Shared;
	}
	TestEqual(TEXT("Four hairstyles share the same head"), Shared, 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGroomCostumeWorldTest, "RE2UE.Groom.Costume.NativeLevel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGroomCostumeWorldTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	const bool bRE9 = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_COSTUME_GAME")) == TEXT("RE9");
	Library.Id = Library.Game = bRE9 ? TEXT("RE9") : TEXT("PRAGMATA");
	Library.Versions = {{TEXT("PFB_VERSION"), TEXT("18")}, {TEXT("MESH_VERSION"), TEXT("251121828")},
	    {TEXT("STRANDS_VERSION"), TEXT("31")}, {TEXT("SBD_VERSION"), TEXT("251121870")}, {TEXT("GPUS_VERSION"), TEXT("13")},
	    {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251111100")}};
	if (bRE9)
	{
		Library.Versions.Add(TEXT("MESH_VERSION"), TEXT("250925211"));
		Library.Versions.Add(TEXT("STRANDS_VERSION"), TEXT("33"));
		Library.Versions.Add(TEXT("SBD_VERSION"), TEXT("250925255"));
		Library.Versions.Add(TEXT("TEX_VERSION"), TEXT("250813143"));
	}
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library.Id;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(bRE9 ? TEXT("RE2UE_GROOM_SOURCE_RE9") : TEXT("RE2UE_GROOM_SOURCE_PRAGMATA"));
	for (const FString& Costume : (bRE9 ? TArray<FString>{TEXT("character/ch/ch01/0100/21/ch0100_21_000.pfb"), TEXT("character/ch/ch12/1210/21/ch1210_21_003.pfb")} : TArray<FString>{TEXT("cospa0010"), TEXT("cospa2010")}))
	{
		const bool bColliders = Costume.EndsWith(TEXT("ch1210_21_003.pfb"));
		const bool bAlternateGravity = Costume == TEXT("cospa2010");
		FREAssetEntry Entry;
		Entry.Key = Entry.Path = bRE9 ? Costume : FString::Printf(TEXT("character/prefab/ch05000/%s/ch05000_parts_hair_strand2hair_strand_%s.pfb"), *Costume, *Costume);
		Entry.Type = TEXT("pfb");
		FREOperationRequest Request;
		Request.ImportRoot = bRE9 ? TEXT("/Game/RE9Acceptance/Groom/Costume") : TEXT("/Game/RE2UEAcceptance/GroomCostume");
		Request.bReplaceExisting = true;
		Request.SceneOptions.bImportMeshMaterials = false;
		Request.SceneOptions.bImportMeshLODs = false;
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &Request);
		FREItemResult Result = Prepared.Result;
		TSet<FString> Completed;
		if (Result.Outcome != EREItemOutcome::Validated || !RE2UE::ImportPrepared(Prepared, Request, Completed, Result))
		{
			for (const auto& Detail : Result.Issues) AddError(Detail.Message);
			return false;
		}
		auto* World = Cast<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
		if (!TestNotNull(TEXT("Saved costume level"), World)) return false;
		int32 NumHair = 0;
		for (AActor* Actor : World->PersistentLevel->Actors)
		{
			if (!Actor) continue;
			TInlineComponentArray<UGroomComponent*> Components(Actor);
			for (auto* Component : Components)
			{
				++NumHair;
				TestNotNull(TEXT("Bound to skeletal mesh component"), Cast<USkeletalMeshComponent>(Component->GetAttachParent()));
				TestNotNull(TEXT("Valid groom binding"), Component->BindingAsset.Get());
				TestTrue(TEXT("Selected hair is visible"), Component->IsVisible());
				TestEqual(TEXT("Costume-specific simulation override"), Component->SimulationSettings.bOverrideSettings, bAlternateGravity);
				if (bAlternateGravity)
				{
					TestTrue(TEXT("Costume gravity in cm/s2"), Component->SimulationSettings.ExternalForces.GravityVector.Equals(FVector(0, 0, -3000), 0.01));
					TestTrue(TEXT("Simulation stays enabled"), Component->SimulationSettings.SolverSettings.bEnableSimulation);
				}
				if (bColliders)
				{
					auto* Mesh = CastChecked<USkeletalMeshComponent>(Component->GetAttachParent());
					auto* Asset = Component->PhysicsAsset.Get();
					if (!TestNotNull(TEXT("Groom uses source bone collision asset"), Asset)) return false;
					FTransform SimulationTransform;
					TArray<TWeakObjectPtr<USkeletalMeshComponent>> Sources;
					TArray<TWeakObjectPtr<UPhysicsAsset>> Assets;
					TestTrue(TEXT("Niagara collision collector selects the bone shapes"), Component->BuildAndCollect(SimulationTransform, Sources, Assets) == Asset);
					for (const FName Bone : {FName("Head_0"), FName("Neck_1"), FName("L_Trap_A"), FName("R_Trap_A")})
					{
						const int32 Index = Asset->FindBodyIndex(Bone);
						const auto* Body = Asset->SkeletalBodySetups.IsValidIndex(Index) ? Asset->SkeletalBodySetups[Index].Get() : nullptr;
						if (!TestNotNull(Bone.ToString(), Body)) return false;
						TestTrue(Bone.ToString(), Mesh->GetBoneIndex(Bone) != INDEX_NONE);
						TestEqual(Bone.ToString(), Body->AggGeom.SphereElems.Num(), Bone == TEXT("Head_0") ? 2 : 0);
						TestEqual(Bone.ToString(), Body->AggGeom.SphylElems.Num(), Bone == TEXT("Head_0") ? 0 : 1);
					}
				}
				TestTrue(TEXT("Correct costume hair"), Component->GroomAsset && Component->GroomAsset->GetName().Contains(bColliders ? TEXT("ch1210_21_00") : bRE9 ? TEXT("ch0100_21_00") : bAlternateGravity ? TEXT("ch0110_22") : TEXT("ch0106_22")));
			}
		}
		for (const auto& Detail : Result.Issues) AddInfo(Detail.Message);
		TestEqual(TEXT("One visible groom"), NumHair, 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9CostumeOracle, "RE2UE.Groom.RE9.CostumeOracle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9CostumeOracle::RunTest(const FString&)
{
	const FString Oracle = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_RE9_COSTUMES"));
	if (Oracle.IsEmpty()) { AddInfo(TEXT("Set RE2UE_RE9_COSTUMES to compare retail costumes.")); return true; }
	FString Json;
	TSharedPtr<FJsonObject> Root;
	if (!TestTrue(TEXT("Load costume evidence"), FFileHelper::LoadFileToString(Json, *Oracle) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root))) return false;
	const FString SourceRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SOURCE"));
	for (const auto& Pair : Root->Values)
	{
		const auto& Expected = Pair.Value->AsObject();
		const FString Path = SourceRoot / FString(Pair.Key);
		FREScene Scene;
		TArray<uint8> Bytes;
		FString Error;
		if (!TestTrue(Path, FFileHelper::LoadFileToArray(Bytes, *Path))) return false;
		if (!RE2UE::ReadScene(Bytes, Path, Scene, Error, nullptr, true)) { AddError(Error); continue; }
		const auto* Ref = RE2UE::FindGroomRenderer(Scene, Expected->GetStringField(TEXT("hair")));
		if (!TestNotNull(Path, Ref)) continue;
		TestEqual(Path, Ref->Mesh, Expected->GetStringField(TEXT("mesh")));
		TestEqual(Path, Ref->GroomMaterial, Expected->GetStringField(TEXT("mdf")));
		const auto& P = Ref->GroomPhysics;
		TestEqual(Path, P.Preset, Expected->GetStringField(TEXT("preset")));
		TestEqual(Path, P.bEnabled, Expected->GetBoolField(TEXT("enabled")));
		TestEqual(Path, P.SubSteps, uint32(Expected->GetIntegerField(TEXT("steps"))));
		TestEqual(Path, P.Iterations, uint32(Expected->GetIntegerField(TEXT("iterations"))));
		const auto& Gravity = Expected->GetArrayField(TEXT("gravity"));
		TestTrue(Path, P.Gravity.Equals(100 * FVector(Gravity[0]->AsNumber(), Gravity[2]->AsNumber(), Gravity[1]->AsNumber()), .001));
	}
	return TestEqual(TEXT("Costumes with a retail binding"), Root->Values.Num(), 185);
}
