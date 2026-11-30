#include "Formats/RESceneReader.h"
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
	Library.Id = Library.Game = TEXT("PRAGMATA");
	Library.Versions = {{TEXT("PFB_VERSION"), TEXT("18")}, {TEXT("MESH_VERSION"), TEXT("251121828")},
	    {TEXT("STRANDS_VERSION"), TEXT("31")}, {TEXT("SBD_VERSION"), TEXT("251121870")}, {TEXT("GPUS_VERSION"), TEXT("13")},
	    {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251111100")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library.Id;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_GROOM_SOURCE_PRAGMATA"));
	for (const FString Costume : {TEXT("cospa0010"), TEXT("cospa2010")})
	{
		const bool bAlternateGravity = Costume == TEXT("cospa2010");
		FREAssetEntry Entry;
		Entry.Key = Entry.Path = FString::Printf(TEXT("character/prefab/ch05000/%s/ch05000_parts_hair_strand2hair_strand_%s.pfb"), *Costume, *Costume);
		Entry.Type = TEXT("pfb");
		FREOperationRequest Request;
		Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/GroomCostume");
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
				TestTrue(TEXT("Correct costume hair"), Component->GroomAsset && Component->GroomAsset->GetName().Contains(bAlternateGravity ? TEXT("ch0110_22") : TEXT("ch0106_22")));
			}
		}
		for (const auto& Detail : Result.Issues) AddInfo(Detail.Message);
		TestEqual(TEXT("One visible groom"), NumHair, 1);
	}
	return true;
}
