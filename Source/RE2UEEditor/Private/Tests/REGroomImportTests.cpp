#include "Import/REAssetBuilder.h"
#include "Import/RECoordinates.h"
#include "Import/REGroomBuilder.h"
#include "Engine/SkeletalMesh.h"
#include "AssetCompilingManager.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "HairDescription.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "PackageTools.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FREGroomImportTest, "RE2UE.Groom.RealImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FREGroomImportTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = {TEXT("RE4"), TEXT("PRAGMATA")};
	Commands = Names;
}

bool FREGroomImportTest::RunTest(const FString& Game)
{
	const bool bRE4 = Game == TEXT("RE4");
	FREAssetLibrary Library;
	Library.Game = Library.Id = Game;
	Library.Versions.Add(TEXT("STRANDS_VERSION"), bRE4 ? TEXT("20") : TEXT("31"));
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(*(TEXT("RE2UE_GROOM_SOURCE_") + Game));
	FREAssetEntry Entry;
	Entry.Path = bRE4 ? TEXT("_chainsaw/character/ch/cha3/cha300/22/cha300_22_strand.strands") : TEXT("character/ch/ch09/ch0900/22/ch0900_22_strand.strands");
	Entry.Type = TEXT("strands");
	Entry.Key = Entry.Path;
	auto Hair = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Validate actual curves"), Hair.Result.Outcome, EREItemOutcome::Validated))
	{
		for (const auto& Issue : Hair.Result.Issues) AddError(Issue.Message);
		return false;
	}

	FREOperationRequest Request;
	Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/Groom/") + Game;
	Request.Mode = EREImportMode::OriginalPath;
	TSet<FString> Completed;
	FREItemResult Result = Hair.Result;
	for (const bool bReplace : {true, false, true})
	{
		Request.bReplaceExisting = bReplace;
		Completed.Reset();
		Result = Hair.Result;
		if (!TestTrue(TEXT("Native import"), RE2UE::ImportPrepared(Hair, Request, Completed, Result)))
		{
			for (const auto& Issue : Result.Issues) AddError(Issue.Message);
			return false;
		}
		TestEqual(TEXT("Respect overwrite"), Result.Outcome, bReplace ? EREItemOutcome::Imported : EREItemOutcome::Skipped);
	}
	auto* Groom = CastChecked<UGroomAsset>(RE2UE::ExistingAsset(Result.MainAsset));
	FText Error;
	if (!TestTrue(TEXT("Reload saved groom"), UPackageTools::ReloadPackages({Groom->GetOutermost()}, Error, UPackageTools::EReloadPackagesInteractionMode::AssumeNegative)))
	{
		AddError(Error.ToString());
		return false;
	}
	Groom = CastChecked<UGroomAsset>(RE2UE::ExistingAsset(Result.MainAsset));
	const FHairDescription Description = Groom->GetHairDescription();
	if (!TestEqual(TEXT("Saved point count"), Description.GetNumVertices(), Hair.Strands.Positions.Num()) ||
	    !TestEqual(TEXT("Saved strand count"), Description.GetNumStrands(), Hair.Strands.CurvePointCounts.Num())) return false;
	const auto Position = Description.VertexAttributes().GetAttributesRef<FVector3f>(HairAttribute::Vertex::Position);
	const auto Width = Description.VertexAttributes().GetAttributesRef<float>(HairAttribute::Vertex::Width);
	const auto UV = Description.StrandAttributes().GetAttributesRef<FVector2f>(HairAttribute::Strand::RootUV);
	const auto Counts = Description.StrandAttributes().GetAttributesRef<int32>(HairAttribute::Strand::VertexCount);
	const auto Groups = Description.StrandAttributes().GetAttributesRef<int32>(HairAttribute::Strand::GroupID);
	for (const int32 I : {0, Hair.Strands.Positions.Num() / 2, Hair.Strands.Positions.Num() - 1})
	{
		TestEqual(TEXT("Reloaded position in mesh space"), Position[FVertexID(I)], RE2UE::ConvertPositionToUE(Hair.Strands.Positions[I]));
		TestEqual(TEXT("Reloaded diameter in cm"), Width[FVertexID(I)], Hair.Strands.PointWidths[I] * 100.f);
	}
	for (const int32 I : {0, Hair.Strands.CurvePointCounts.Num() / 2, Hair.Strands.CurvePointCounts.Num() - 1})
	{
		TestEqual(TEXT("Reloaded root UV"), UV[FStrandID(I)], Hair.Strands.CurveRootUVs[I]);
		TestEqual(TEXT("Reloaded control point count"), Counts[FStrandID(I)], Hair.Strands.CurvePointCounts[I]);
		TestEqual(TEXT("Reloaded group ID"), Groups[FStrandID(I)], Hair.Strands.CurveGroupIds[I]);
	}
	AddInfo(FString::Printf(TEXT("%s: %d curves, %d points, %d groups"), *Result.MainAsset, Description.GetNumStrands(), Description.GetNumVertices(), Groom->GetNumHairGroups()));
	return true;
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FREGroomMeshBindingTest, "RE2UE.Groom.MeshBindings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FREGroomMeshBindingTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = {TEXT("RE4"), TEXT("PRAGMATA")};
	Commands = Names;
}

bool FREGroomMeshBindingTest::RunTest(const FString& Game)
{
	const bool bRE4 = Game == TEXT("RE4");
	FREAssetLibrary Library;
	Library.Game = Library.Id = Game;
	Library.Versions = {{TEXT("STRANDS_VERSION"), bRE4 ? TEXT("20") : TEXT("31")},
	    {TEXT("MESH_VERSION"), bRE4 ? TEXT("221108797") : TEXT("251121828")},
	    {TEXT("SBD_VERSION"), bRE4 ? TEXT("7") : TEXT("251121870")}};
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(*(TEXT("RE2UE_GROOM_SOURCE_") + Game));
	FREAssetEntry Entry;
	Entry.Path = bRE4 ? TEXT("_chainsaw/character/ch/cha3/cha300/11/cha300_11.mesh") : TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh");
	Entry.Key = Entry.Path;
	Entry.Type = TEXT("mesh");
	FREOperationRequest Request;
	Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/GroomMesh/") + Game;
	Request.bReplaceExisting = true;
	Request.MeshOptions.bImportMaterials = false;
	Request.MeshOptions.bImportOwnedChainPhysics = false;
	Request.MeshOptions.bApplyDefaultPartVisibility = false;
	auto Owner = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &Request);
	if (!TestEqual(TEXT("Owner mesh validates"), Owner.Result.Outcome, EREItemOutcome::Validated) ||
	    !TestEqual(TEXT("All source-confirmed variants"), Owner.OwnedGrooms.Num(), bRE4 ? 1 : 4))
	{
		for (const auto& Issue : Owner.Result.Issues) AddError(Issue.Message);
		return false;
	}
	FREItemResult Result = Owner.Result;
	TSet<FString> Completed;
	if (!TestTrue(TEXT("Mesh builds native groom assets and bindings"), RE2UE::ImportPrepared(Owner, Request, Completed, Result)))
	{
		for (const auto& Issue : Result.Issues) AddError(Issue.Message);
		return false;
	}
	TArray<UPackage*> Reload;
	auto* Mesh = CastChecked<USkeletalMesh>(RE2UE::ExistingAsset(Result.MainAsset));
	Reload.Add(Mesh->GetOutermost());
	for (const auto& Hair : Owner.OwnedGrooms)
	{
		Reload.Add(RE2UE::ExistingAsset(RE2UE::GroomPackage(Request, Hair->LogicalPath))->GetOutermost());
		Reload.Add(RE2UE::ExistingAsset(RE2UE::GroomBindingPackage(Request, Owner.LogicalPath, Hair->LogicalPath))->GetOutermost());
	}
	FText Error;
	if (!TestTrue(TEXT("Reload mesh and all groom outputs"), UPackageTools::ReloadPackages(Reload, Error, UPackageTools::EReloadPackagesInteractionMode::AssumeNegative)))
	{
		AddError(Error.ToString());
		return false;
	}
	Mesh = CastChecked<USkeletalMesh>(RE2UE::ExistingAsset(Result.MainAsset));
	for (const auto& Hair : Owner.OwnedGrooms)
	{
		auto* Groom = CastChecked<UGroomAsset>(RE2UE::ExistingAsset(RE2UE::GroomPackage(Request, Hair->LogicalPath)));
		auto* Roots = CastChecked<UGroomBindingAsset>(RE2UE::ExistingAsset(RE2UE::GroomBindingPackage(Request, Owner.LogicalPath, Hair->LogicalPath)));
		UObject* Loaded[] = {Mesh, Groom, Roots};
		FAssetCompilingManager::Get().FinishCompilationForObjects(Loaded);
		TestEqual(TEXT("Binding targets the reloaded mesh"), Roots->GetTargetSkeletalMesh(), Mesh);
		TestEqual(TEXT("Binding references the correct groom"), Roots->GetGroom(), Groom);
		TestTrue(TEXT("Reloaded binding is valid"), Roots->IsValid());
		int32 RenderRoots = 0;
		for (const auto& Group : Roots->GetGroupInfos()) RenderRoots += Group.RenRootCount;
		TestEqual(TEXT("Every render strand has a projected root"), RenderRoots, Hair->Strands.CurvePointCounts.Num());
		AddInfo(FString::Printf(TEXT("%s: %d render roots bound to %s"), *Groom->GetName(), RenderRoots, *Mesh->GetName()));
	}
	return true;
}
