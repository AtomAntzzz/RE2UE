#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Operations/REValidation.h"
#include "Formats/REGroomPhysics.h"
#include "Formats/RESceneReader.h"
#include "Import/REGroomPhysicsBuilder.h"
#include "GroomAsset.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGroomPhysicsTest, "RE2UE.Groom.Physics.SourceParameters", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGroomPhysicsTest::RunTest(const FString&)
{
	struct FCase
	{
		const TCHAR* Game;
		const TCHAR* Path;
		float Gravity;
		int32 Steps, Iterations, Capsules;
	};
	const FCase Cases[] = {
	    {TEXT("RE4"), TEXT("_chainsaw/appsystem/character/ch2a3z0/costume/cha300_21.pfb.17"), -100, 5, 5, 2},
	    {TEXT("RE4"), TEXT("_chainsaw/appsystem/character/ch2a3z0/costume/cha300_11.pfb.17"), -100, 5, 5, 0},
	    {TEXT("PRAGMATA"), TEXT("character/prefab/ch05000/cospa0040/ch05000_parts_hair_strand2hair_strand_cospa0040.pfb.18"), -980, 10, 6, 0},
	    {TEXT("PRAGMATA"), TEXT("character/prefab/ch05000/cospa2010/ch05000_parts_hair_strand2hair_strand_cospa2010.pfb.18"), -3000, 10, 6, 0},
	};
	for (const FCase& C : Cases)
	{
		const FString Root = FPlatformMisc::GetEnvironmentVariable(*(FString(TEXT("RE2UE_GROOM_SOURCE_")) + C.Game));
		const FString File = Root / TEXT("natives/stm") / C.Path;
		FString Error;
		TArray<uint8> Bytes;
		FREScene Scene;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !RE2UE::ReadScene(Bytes, File, Scene, Error))
		{
			AddError(File + TEXT(" ") + Error);
			continue;
		}
		const FRESceneMesh* Renderer = nullptr;
		for (const auto& Node : Scene.Nodes)
		{
			for (const auto& Mesh : Node.Meshes)
			{
				if (!Mesh.Strands.IsEmpty())
				{
					Renderer = &Mesh;
				}
			}
		}
		if (!TestNotNull(File, Renderer))
		{
			continue;
		}
		FREGroomPhysics P = Renderer->GroomPhysics;
		TestTrue(TEXT("Source dynamics enabled"), P.bEnabled);
		TestEqual(TEXT("PFB collision capsules"), P.Capsules.Num(), C.Capsules);
		TestTrue(TEXT("Gravity acceleration in cm/s²"), FMath::IsNearlyEqual(P.Gravity.Z, double(C.Gravity), .001));
		if (!P.Preset.IsEmpty())
		{
			const FString Preset = Root / TEXT("natives/stm") / (P.Preset + TEXT(".13"));
			if (!FFileHelper::LoadFileToArray(Bytes, *Preset) || !RE2UE::ReadGroomPhysicsPreset(Bytes, Preset, P, Error))
			{
				AddError(Preset + TEXT(" ") + Error);
				continue;
			}
			TestEqual(TEXT("GPUS mass density"), P.Density, 1320.f);
			TestEqual(TEXT("GPUS linear damping"), P.LinearDamping, .001f);
			TestEqual(TEXT("GPUS kinetic friction"), P.KineticFriction, .4f);
			Bytes.SetNum(264);
			TestFalse(TEXT("Truncated preset curve arrays"), RE2UE::ReadGroomPhysicsPreset(Bytes, Preset, P, Error));
		}
		UGroomAsset* Groom = NewObject<UGroomAsset>();
		Groom->SetNumGroup(2);
		RE2UE::ApplyGroomPhysics(*Groom, P);
		for (const auto& Group : Groom->GetHairGroupsPhysics())
		{
			TestTrue(TEXT("Niagara simulation enabled"), Group.SolverSettings.EnableSimulation);
			TestEqual(TEXT("Substeps"), Group.SolverSettings.SubSteps, C.Steps);
			TestEqual(TEXT("Iterations"), Group.SolverSettings.IterationCount, C.Iterations);
			TestEqual(TEXT("Solver acceleration"), Group.ExternalForces.GravityVector, P.Gravity);
			TestEqual(TEXT("Solve collision as configured"), Group.MaterialConstraints.CollisionConstraint.SolveCollision, P.bSolveCollision);
		}
		if (P.Capsules.Num())
		{
			UPhysicsAsset* Collision = NewObject<UPhysicsAsset>();
			TestTrue(TEXT("Create native capsule bodies"), RE2UE::BuildGroomCollision(*Collision, nullptr, P.Capsules, Error));
			int32 Count = 0;
			for (const auto& Body : Collision->SkeletalBodySetups)
			{
				Count += Body->AggGeom.GetElementCount();
				TestFalse(TEXT("Capsule retains a named source joint"), Body->BoneName.IsNone());
			}
			TestEqual(TEXT("Every enabled source capsule"), Count, C.Capsules);
		}
		P.bEnabled = false;
		RE2UE::ApplyGroomPhysics(*Groom, P);
		TestFalse(TEXT("Disabled profile clears previous simulation"), Groom->GetHairGroupsPhysics()[0].SolverSettings.EnableSimulation);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGroomMissingProfileSources, "RE2UE.Groom.Physics.MissingProfileSources", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGroomMissingProfileSources::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/GroomMissingProfile") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	const FString Original = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_GROOM_SOURCE_PRAGMATA")) / TEXT("natives/stm");
	const FString Hair = TEXT("character/ch/ch01/ch0100/22/ch0100_22.strands");
	const FString Costume = TEXT("character/prefab/ch05000/cospa0000/ch05000_parts_hair_strand2.pfb.18");
	for (const FString& Path : {Hair + TEXT(".31"), Costume})
	{
		const FString Target = Root / TEXT("natives/stm") / Path;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Target), true);
		if (!TestEqual(*Path, IFileManager::Get().Copy(*Target, *(Original / Path)), uint32(COPY_OK))) return false;
	}
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("PRAGMATA");
	Library.Versions = {{TEXT("STRANDS_VERSION"), TEXT("31")}, {TEXT("PFB_VERSION"), TEXT("18")},
	    {TEXT("GPUS_VERSION"), TEXT("13")}, {TEXT("MDF2_VERSION"), TEXT("51")}};
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Library.Game;
	Binding.Root = Root;
	Binding.Platform = TEXT("stm");
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = Hair;
	Entry.Type = TEXT("strands");
	const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
	TestTrue(TEXT("Geometry can still be imported"), Prepared.Result.Outcome == EREItemOutcome::Validated && !Prepared.Strands.Positions.IsEmpty());
	TestFalse(TEXT("No simulation with missing preset"), Prepared.GroomPhysics.bEnabled);
	TestTrue(TEXT("No material with missing MDF"), Prepared.Materials.IsEmpty());
	for (const FString Extension : {TEXT(".mdf2"), TEXT(".gpus")})
		TestTrue(*Extension, Prepared.Result.Dependencies.ContainsByPredicate([&](const auto& Dep)
			{ return Dep.Path.Contains(Extension) && Dep.bChecked && !Dep.bAvailable && !Dep.bRequired; }));
	return true;
}
