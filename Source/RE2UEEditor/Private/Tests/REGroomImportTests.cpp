#include "Import/REAssetBuilder.h"
#include "Import/RECoordinates.h"
#include "Import/REGroomBuilder.h"
#include "Operations/REScenePreparation.h"
#include "Engine/SkeletalMesh.h"
#include "AssetCompilingManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GroomComponent.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/Material.h"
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
	Library.Versions = {{TEXT("STRANDS_VERSION"), bRE4 ? TEXT("20") : TEXT("31")}, {TEXT("PFB_VERSION"), bRE4 ? TEXT("17") : TEXT("18")},
	    {TEXT("MDF2_VERSION"), bRE4 ? TEXT("32") : TEXT("51")}, {TEXT("TEX_VERSION"), bRE4 ? TEXT("143221013") : TEXT("251111100")}};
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
	if (!TestEqual(TEXT("One source shader"), Hair.Materials.Num(), 1) || !TestEqual(TEXT("Reloaded native groom material"), Groom->GetHairGroupsMaterials().Num(), 1)) return false;
	const auto& Assignment = Groom->GetHairGroupsMaterials()[0];
	auto* Instance = Cast<UMaterialInstanceConstant>(Assignment.Material);
	if (!TestNotNull(TEXT("Groom uses an editable material instance"), Instance)) return false;
	TestEqual(TEXT("Material source master"), Instance->GetMaterial()->GetName(), bRE4 ? FString(TEXT("M_REGroomRandomColor")) : FString(TEXT("M_REGroomGradientTexture")));
	TestTrue(TEXT("Route instance is the immediate parent"), Instance->Parent && Instance->Parent->GetName().StartsWith(TEXT("MR_")));
	for (const auto& Group : Groom->GetHairGroupsRendering())
	{
		TestEqual(TEXT("Every strand group selects its material"), Group.MaterialSlotName, Assignment.SlotName);
		TestEqual(TEXT("Source width scale"), Group.GeometrySettings.HairRootScale, Hair.GroomShading.FindChecked(TEXT("HairWidthScale")));
	}
	for (const auto& Pair : Hair.Materials[0].Vectors)
	{
		FLinearColor Value;
		TestTrue(TEXT("Source vector ") + Pair.Key.ToString(), Instance->GetVectorParameterValue(FMaterialParameterInfo(Pair.Key), Value) && Value.Equals(Pair.Value));
	}
	for (const auto& Pair : Hair.Materials[0].Scalars)
	{
		float Value;
		TestTrue(TEXT("Source scalar ") + Pair.Key.ToString(), Instance->GetScalarParameterValue(FMaterialParameterInfo(Pair.Key), Value) && FMath::IsNearlyEqual(Value, Pair.Value));
	}
	for (const auto& Pair : Hair.Materials[0].ExtraTextures)
	{
		UTexture* Texture = nullptr;
		const bool bColor = Hair.Materials[0].ExtraSRGBTextures.Contains(Pair.Key);
		auto* Expected = RE2UE::ExistingAsset(RE2UE::TextureTargetPackage(Request, Pair.Value, bColor));
		TestTrue(TEXT("Source texture ") + Pair.Key.ToString(), Expected && Instance->GetTextureParameterValue(FMaterialParameterInfo(Pair.Key), Texture) && Texture == Expected);
	}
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
	if (!bRE4)
	{
		// A name conflict on one optional binding must leave the model and the other three styles usable.
		Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/GroomConflict/") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const auto& First = *Owner.OwnedGrooms[0];
		const FString Conflict = RE2UE::GroomBindingPackage(Request, Owner.LogicalPath, First.LogicalPath);
		NewObject<UTexture2D>(CreatePackage(*Conflict), *FPackageName::GetShortName(Conflict), RF_Public | RF_Standalone);
		Result = Owner.Result;
		Completed.Reset();
		if (!TestTrue(TEXT("Conflict leaves the mesh import successful"), RE2UE::ImportPrepared(Owner, Request, Completed, Result))) return false;
		TestTrue(TEXT("Saved main mesh"), FPackageName::DoesPackageExist(Result.MainAsset));
		TestTrue(TEXT("Reports conflicting binding"), Result.Issues.ContainsByPredicate([&](const FREIssue& I) { return I.Code == TEXT("TypeConflict") && I.Path == Conflict; }));
		TestFalse(TEXT("Conflicting hairstyle was not partly saved"), FPackageName::DoesPackageExist(RE2UE::GroomPackage(Request, First.LogicalPath)));
		for (int32 I = 1; I < Owner.OwnedGrooms.Num(); ++I)
		{
			const auto& Sibling = *Owner.OwnedGrooms[I];
			TestTrue(TEXT("Saved sibling groom"), FPackageName::DoesPackageExist(RE2UE::GroomPackage(Request, Sibling.LogicalPath)));
			TestTrue(TEXT("Saved sibling binding"), FPackageName::DoesPackageExist(RE2UE::GroomBindingPackage(Request, Owner.LogicalPath, Sibling.LogicalPath)));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGroomMissingBindingTest, "RE2UE.Groom.Optional.MissingBindingOnReimport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGroomMissingBindingTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Game = Library.Id = TEXT("PRAGMATA");
	Library.Versions = {{TEXT("PFB_VERSION"), TEXT("18")}, {TEXT("MESH_VERSION"), TEXT("251121828")},
	    {TEXT("STRANDS_VERSION"), TEXT("31")}, {TEXT("SBD_VERSION"), TEXT("251121870")}};
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Library.Id;
	Binding.Platform = TEXT("stm");
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("GroomFixtures") / Token);
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_GROOM_SOURCE_PRAGMATA"));
	const FString Model = TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh");
	const FString Hair = TEXT("character/ch/ch01/ch0106/22/ch0106_22.strands");
	const FString Sbd = TEXT("character/ch/ch01/ch0106/22/ch0106_22_strandsbindingdata.sbd.251121870");
	FREAssetEntry Entry;
	Entry.Type = TEXT("pfb");
	Entry.Path = Entry.Key = TEXT("character/prefab/ch05000/cospa0010/ch05000_parts_hair_strand2hair_strand_cospa0010.pfb");
	for (auto Relative : {Model + TEXT(".251121828"), Hair + TEXT(".31"), Sbd, Entry.Path + TEXT(".18")})
	{
		Relative = TEXT("natives/stm") / Relative;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Binding.Root / Relative), true);
		if (!TestEqual(TEXT("Copy costume fixture ") + Relative, IFileManager::Get().Copy(*(Binding.Root / Relative), *(Source / Relative)), COPY_OK)) return false;
	}
	FREOperationRequest Request;
	const FString Destination = TEXT("/Game/RE2UEAcceptance/GroomMissingBinding/") + Token;
	Request.bReplaceExisting = true;
	Request.SceneOptions.bImportMeshMaterials = false;
	Request.SceneOptions.bImportMeshLODs = false;
	for (int32 Phase = 0; Phase < 3; ++Phase)
	{
		const bool bConflict = Phase == 0;
		const bool bRemoveBinding = Phase == 2;
		Request.ImportRoot = Destination / (bConflict ? TEXT("TypeConflict") : TEXT("Reimport"));
		if (bRemoveBinding && !TestTrue(TEXT("Remove only the fixture SBD"), IFileManager::Get().Delete(*(Binding.Root / TEXT("natives/stm") / Sbd)))) return false;
		auto Scene = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &Request);
		if (bConflict)
		{
			if (!TestEqual(TEXT("One costume mesh"), Scene.SceneMeshes.Num(), 1)) return false;
			const auto& Child = *Scene.SceneMeshes.CreateConstIterator().Value();
			const FString ConflictingPath = RE2UE::GroomBindingPackage(RE2UE::SceneDependencyRequest(Request), Child.LogicalPath, Hair);
			NewObject<UTexture2D>(CreatePackage(*ConflictingPath), *FPackageName::GetShortName(ConflictingPath), RF_Public | RF_Standalone);
		}
		FREItemResult Result = Scene.Result;
		TSet<FString> Completed;
		if (!TestEqual(TEXT("Costume validates"), Result.Outcome, EREItemOutcome::Validated) ||
		    !TestTrue(TEXT("Costume imports"), RE2UE::ImportPrepared(Scene, Request, Completed, Result))) return false;
		auto* World = CastChecked<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
		int32 Hairs = 0, Meshes = 0;
		for (AActor* Actor : World->PersistentLevel->Actors)
		{
			if (!Actor) continue;
			TInlineComponentArray<UGroomComponent*> Grooms(Actor);
			TInlineComponentArray<USkeletalMeshComponent*> MeshComponents(Actor);
			Hairs += Grooms.Num();
			Meshes += MeshComponents.Num();
		}
		TestEqual(TEXT("Missing source never attaches old binding"), Hairs, bRemoveBinding || bConflict ? 0 : 1);
		TestEqual(TEXT("Character mesh is retained"), Meshes, 1);
		if (bRemoveBinding) TestTrue(TEXT("Reports missing selected groom"), Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("UnresolvedSceneGroom"); }));
	}
	return true;
}
