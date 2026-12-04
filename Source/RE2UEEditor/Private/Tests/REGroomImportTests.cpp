#include "Import/REAssetBuilder.h"
#include "Import/RECoordinates.h"
#include "Import/REGroomBuilder.h"
#include "Operations/REScenePreparation.h"
#include "UI/ImportOptions/SREImportOptionsWindow.h"
#include "Engine/SkeletalMesh.h"
#include "AssetCompilingManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Framework/Application/SlateApplication.h"
#include "GroomComponent.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/SecureHash.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/Material.h"
#include "HairDescription.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "PackageTools.h"
#include "RHI.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Text/STextBlock.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FREGroomImportTest, "RE2UE.Groom.RealImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FREGroomImportTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = {TEXT("RE4"), TEXT("PRAGMATA"), TEXT("RE9")};
	Commands = Names;
	const FString List = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_RE9_HAIR_LIST"));
	if (!List.IsEmpty())
	{
		TArray<FString> HairPaths;
		if (FFileHelper::LoadFileToStringArray(HairPaths, *List))
		{
			for (const auto& Path : HairPaths)
			{
				for (const TCHAR* Mode : {TEXT("Build"), TEXT("Reload")})
				{
					Names.Add(FString(TEXT("RE9Profiles.")) + Mode + TEXT(".") + FPaths::GetBaseFilename(Path));
					Commands.Add(FString(Mode) + TEXT("|") + Path);
				}
			}
		}
	}
}

bool FREGroomImportTest::RunTest(const FString& Command)
{
	FString Mode, HairPath;
	const bool bRetail = Command.Split(TEXT("|"), &Mode, &HairPath);
	const bool bReload = Mode == TEXT("Reload");
	const FString Game = bRetail ? TEXT("RE9") : Command;
	const bool bRE9 = Game == TEXT("RE9");
	const bool bRE4 = Game == TEXT("RE4");
	FREAssetLibrary Library;
	Library.Game = Library.Id = Game;
	Library.Versions = {{TEXT("STRANDS_VERSION"), bRE4 ? TEXT("20") : TEXT("31")}, {TEXT("PFB_VERSION"), bRE4 ? TEXT("17") : TEXT("18")},
	    {TEXT("MDF2_VERSION"), bRE4 ? TEXT("32") : TEXT("51")}, {TEXT("TEX_VERSION"), bRE4 ? TEXT("143221013") : TEXT("251111100")}};
	if (bRE9)
	{
		Library.Versions = {{TEXT("STRANDS_VERSION"), TEXT("33")}, {TEXT("MESH_VERSION"), TEXT("250925211")}, {TEXT("SBD_VERSION"), TEXT("250925255")},
		    {TEXT("PFB_VERSION"), TEXT("18")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("250813143")}, {TEXT("GPUS_VERSION"), TEXT("13")}};
	}
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(*(TEXT("RE2UE_GROOM_SOURCE_") + Game));
	FREAssetEntry Entry;
	Entry.Path = bRetail ? HairPath : bRE9 ? TEXT("character/ch/ch13/1300/21/00/ch1300_21_00_strand_hair.strands") : bRE4 ? TEXT("_chainsaw/character/ch/cha3/cha300/22/cha300_22_strand.strands") : TEXT("character/ch/ch09/ch0900/22/ch0900_22_strand.strands");
	Entry.Type = TEXT("strands");
	Entry.Key = Entry.Path;
	auto Hair = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Validate actual curves"), Hair.Result.Outcome, EREItemOutcome::Validated))
	{
		for (const auto& Issue : Hair.Result.Issues) AddError(Issue.Message);
		return false;
	}

	FREOperationRequest Request;
	Request.ImportRoot = bRE9 ? TEXT("/Game/RE9Acceptance/Groom") : TEXT("/Game/RE2UEAcceptance/Groom/") + Game;
	Request.Mode = EREImportMode::OriginalPath;
	TSet<FString> Completed;
	FREItemResult Result = Hair.Result;
	if (!bReload) for (const bool bReplace : (bRetail ? TArray<bool>{true} : TArray<bool>{true, false, true}))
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
	if (bReload) Result.MainAsset = RE2UE::GroomPackage(Request, Entry.Path);
	auto* Groom = Cast<UGroomAsset>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(Entry.Path, Groom)) return false;
	FText Error;
	if (!bRetail && !TestTrue(TEXT("Reload saved groom"), UPackageTools::ReloadPackages({Groom->GetOutermost()}, Error, UPackageTools::EReloadPackagesInteractionMode::AssumeNegative)))
	{
		AddError(Error.ToString());
		return false;
	}
	Groom = CastChecked<UGroomAsset>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestEqual(TEXT("One source shader"), Hair.Materials.Num(), 1) || !TestEqual(TEXT("Reloaded native groom material"), Groom->GetHairGroupsMaterials().Num(), 1)) return false;
	if (bRE9)
	{
		for (const auto& Group : Groom->GetHairGroupsPhysics())
		{
			TestEqual(Entry.Path, bool(Group.SolverSettings.EnableSimulation), Hair.GroomPhysics.bEnabled);
			TestEqual(Entry.Path, int32(Group.SolverSettings.SubSteps), int32(Hair.GroomPhysics.SubSteps));
			TestEqual(Entry.Path, int32(Group.SolverSettings.IterationCount), int32(Hair.GroomPhysics.Iterations));
			TestTrue(Entry.Path, Group.ExternalForces.GravityVector.Equals(Hair.GroomPhysics.Gravity, .001));
		}
	}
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
		if (Texture) TestEqual(TEXT("Source texture sRGB ") + Pair.Key.ToString(), bool(Texture->SRGB), bColor);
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
	Names = {TEXT("RE4"), TEXT("PRAGMATA"), TEXT("RE9")};
	Commands = Names;
}

bool FREGroomMeshBindingTest::RunTest(const FString& Game)
{
	const bool bRE9 = Game == TEXT("RE9");
	const bool bRE4 = Game == TEXT("RE4");
	FREAssetLibrary Library;
	Library.Game = Library.Id = Game;
	Library.Versions = {{TEXT("STRANDS_VERSION"), bRE4 ? TEXT("20") : TEXT("31")},
	    {TEXT("MESH_VERSION"), bRE4 ? TEXT("221108797") : TEXT("251121828")},
	    {TEXT("SBD_VERSION"), bRE4 ? TEXT("7") : TEXT("251121870")}};
	if (bRE9)
	{
		Library.Versions = {{TEXT("STRANDS_VERSION"), TEXT("33")}, {TEXT("MESH_VERSION"), TEXT("250925211")}, {TEXT("SBD_VERSION"), TEXT("250925255")},
		    {TEXT("PFB_VERSION"), TEXT("18")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("250813143")}, {TEXT("GPUS_VERSION"), TEXT("13")}};
	}
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(*(TEXT("RE2UE_GROOM_SOURCE_") + Game));
	FREAssetEntry Entry;
	Entry.Path = bRE9 ? TEXT("character/ch/ch01/0100/10/00/ch0100_10_00.mesh") : bRE4 ? TEXT("_chainsaw/character/ch/cha3/cha300/11/cha300_11.mesh") : TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh");
	Entry.Key = Entry.Path;
	Entry.Type = TEXT("mesh");
	FREOperationRequest Request;
	Request.ImportRoot = bRE9 ? TEXT("/Game/RE9Acceptance/Groom") : TEXT("/Game/RE2UEAcceptance/GroomMesh/") + Game;
	Request.bReplaceExisting = true;
	Request.MeshOptions.bImportMaterials = false;
	Request.MeshOptions.bImportOwnedChainPhysics = false;
	Request.MeshOptions.bApplyDefaultPartVisibility = false;
	FString KeptMeshFile;
	FMD5Hash BeforeBackfill;
	if (bRE9)
	{
		Request.MeshOptions.bImportOwnedGrooms = false;
		Request.ImportRoot /= TEXT("Backfill") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
		auto Bare = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &Request);
		FREItemResult First = Bare.Result;
		TSet<FString> Written;
		if (!TestTrue(TEXT("Build original mesh without a Groom"), RE2UE::ImportPrepared(Bare, Request, Written, First))) return false;
		if (!TestTrue(TEXT("Find saved original mesh"), FPackageName::DoesPackageExist(First.MainAsset, &KeptMeshFile))) return false;
		BeforeBackfill = FMD5Hash::HashFile(*KeptMeshFile);
		Request.MeshOptions.bImportOwnedGrooms = true;
		Request.bReplaceExisting = false;
	}
	auto Owner = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &Request);
	if (!TestEqual(TEXT("Owner mesh validates"), Owner.Result.Outcome, EREItemOutcome::Validated) ||
	    !TestEqual(TEXT("All source-confirmed variants"), Owner.OwnedGrooms.Num(), bRE9 ? 2 : (bRE4 ? 1 : 4)))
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
	if (bRE9) TestTrue(TEXT("Backfill keeps the saved mesh byte-for-byte"), BeforeBackfill == FMD5Hash::HashFile(*KeptMeshFile));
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
	if (Game == TEXT("PRAGMATA"))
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGroomBuildSettingsTest, "RE2UE.Groom.ImportOptions.BuildSettings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGroomBuildSettingsTest::RunTest(const FString&)
{
	FREPreparedAsset Prepared;
	Prepared.Type = TEXT("strands");
	Prepared.LogicalPath = TEXT("character/ch/test/hair.strands");
	Prepared.Source = TEXT("hair.strands.31");
	Prepared.Strands.Version = 31;
	Prepared.Strands.SourceLOD = 0;
	Prepared.Strands.CurvePointCounts = {3, 3};
	Prepared.Strands.CurveGroupIds = {0, 1};
	Prepared.Strands.CurveRootUVs = {FVector2f(0.1f, 0.2f), FVector2f(0.5f, 0.6f)};
	Prepared.Strands.Positions = {
	    FVector3f(0.f, 0.f, 0.f), FVector3f(0.f, 0.01f, 0.01f), FVector3f(0.f, 0.02f, 0.02f),
	    FVector3f(0.05f, 0.f, 0.f), FVector3f(0.05f, 0.01f, 0.01f), FVector3f(0.05f, 0.02f, 0.02f)};
	Prepared.Strands.PointWidths = {0.001f, 0.001f, 0.0005f, 0.002f, 0.002f, 0.001f};

	auto* Groom = NewObject<UGroomAsset>(GetTransientPackage(), NAME_None, RF_Transient);
	FREGroomImportSettings Settings;
	Settings.WidthScale = 2.5f;
	Settings.bMergeGroups = true;
	Settings.CurveDecimation = 0.5f;
	Settings.VertexDecimation = 0.75f;
	if (!TestTrue(TEXT("Build groom with custom settings"), RE2UE::BuildGroom(*Groom, Prepared, nullptr, Settings))) return false;
	TestEqual(TEXT("Merge groups combines into one hair group"), Groom->GetNumHairGroups(), 1);
	const FHairDescription Merged = Groom->GetHairDescription();
	const auto MergedWidths = Merged.VertexAttributes().GetAttributesRef<float>(HairAttribute::Vertex::Width);
	const auto MergedGroups = Merged.StrandAttributes().GetAttributesRef<int32>(HairAttribute::Strand::GroupID);
	TestEqual(TEXT("Width scaled on point 0"), MergedWidths[FVertexID(0)], 0.001f * 100.f * 2.5f);
	TestEqual(TEXT("Width scaled on point 3"), MergedWidths[FVertexID(3)], 0.002f * 100.f * 2.5f);
	TestEqual(TEXT("Merged curve 0 group is zero"), MergedGroups[FStrandID(0)], 0);
	TestEqual(TEXT("Merged curve 1 group is zero"), MergedGroups[FStrandID(1)], 0);
	if (TestEqual(TEXT("One interpolation group"), Groom->GetHairGroupsInterpolation().Num(), 1))
	{
		TestEqual(TEXT("Curve decimation persisted"), Groom->GetHairGroupsInterpolation()[0].DecimationSettings.CurveDecimation, 0.5f);
		TestEqual(TEXT("Vertex decimation persisted"), Groom->GetHairGroupsInterpolation()[0].DecimationSettings.VertexDecimation, 0.75f);
	}

	FREGroomImportSettings Defaults;
	if (!TestTrue(TEXT("Rebuild groom with default settings"), RE2UE::BuildGroom(*Groom, Prepared, nullptr, Defaults))) return false;
	TestEqual(TEXT("Default settings restore both source groups"), Groom->GetNumHairGroups(), 2);
	if (TestEqual(TEXT("Two interpolation groups"), Groom->GetHairGroupsInterpolation().Num(), 2))
	{
		TestEqual(TEXT("Curve decimation reset"), Groom->GetHairGroupsInterpolation()[0].DecimationSettings.CurveDecimation, 1.0f);
		TestEqual(TEXT("Vertex decimation reset"), Groom->GetHairGroupsInterpolation()[1].DecimationSettings.VertexDecimation, 1.0f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGroomImportDialogTest, "RE2UE.Groom.ImportOptions.Dialog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGroomImportDialogTest::RunTest(const FString&)
{
	auto FindByTag = [](TSharedRef<SWidget> Root, FName Tag) -> TSharedPtr<SWidget>
	{
		TArray<TSharedRef<SWidget>> Queue = {Root};
		for (int32 I = 0; I < Queue.Num(); ++I)
		{
			if (Queue[I]->GetTag() == Tag) return Queue[I];
			FChildren* Children = Queue[I]->GetChildren();
			for (int32 J = 0; J < Children->Num(); ++J) Queue.Add(Children->GetChildAt(J));
		}
		return nullptr;
	};
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Game = Library->Id = TEXT("PRAGMATA");
	auto Hair = MakeShared<FREAssetEntry>();
	Hair->Key = Hair->Path = TEXT("character/ch/ch01/ch0100/22/ch0100_22.strands");
	Hair->Type = TEXT("strands");
	Library->ByKey.Add(Hair->Key, Hair);
	auto Mesh = MakeShared<FREAssetEntry>();
	Mesh->Key = Mesh->Path = TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh");
	Mesh->Type = TEXT("mesh");
	Library->ByKey.Add(Mesh->Key, Mesh);
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Library->Id;

	const FString Section = TEXT("RE2UE.ImportOptions.") + FREGroomImportSettings::StaticStruct()->GetName();
	TMap<FString, FString> SavedPrefs;
	for (const TCHAR* Key : {TEXT("WidthScale"), TEXT("bMergeGroups"), TEXT("CurveDecimation"), TEXT("VertexDecimation")})
	{
		FString Old;
		if (GConfig->GetString(*Section, Key, Old, GEditorPerProjectIni)) SavedPrefs.Add(Key, Old);
	}
	ON_SCOPE_EXIT
	{
		for (const TCHAR* Key : {TEXT("WidthScale"), TEXT("bMergeGroups"), TEXT("CurveDecimation"), TEXT("VertexDecimation")})
		{
			if (const FString* Old = SavedPrefs.Find(Key)) GConfig->SetString(*Section, Key, **Old, GEditorPerProjectIni);
			else GConfig->RemoveKey(*Section, Key, GEditorPerProjectIni);
		}
	};
	GConfig->SetString(*Section, TEXT("WidthScale"), TEXT("1.5"), GEditorPerProjectIni);
	GConfig->SetString(*Section, TEXT("bMergeGroups"), TEXT("True"), GEditorPerProjectIni);
	GConfig->SetString(*Section, TEXT("CurveDecimation"), TEXT("0.6"), GEditorPerProjectIni);
	GConfig->SetString(*Section, TEXT("VertexDecimation"), TEXT("0.8"), GEditorPerProjectIni);

	auto& Slate = FSlateApplication::Get();
	FREOperationRequest Request;
	Request.ImportRoot = TEXT("/Game/GroomDialogTest");
	Request.AssetKeys = {Hair->Key};
	bool bSawHeading = false, bSawPicker = false;
	int32 ConfirmTicks = 0;
	const auto ConfirmHandle = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
	{
		const auto Dialog = Slate.GetActiveModalWindow();
		if (!Dialog || ++ConfirmTicks < 3) return;
		if (const auto Heading = FindByTag(Dialog.ToSharedRef(), TEXT("RE2UE.ImportTypeHeading")))
		{
			bSawHeading = StaticCastSharedPtr<STextBlock>(Heading)->GetText().EqualTo(NSLOCTEXT("RE2UE", "ImportHeadingGroom", "Import Groom"));
		}
		bSawPicker = FindByTag(Dialog.ToSharedRef(), TEXT("RE2UE.GroomTargetMeshPicker")).IsValid();
		if (!GUsingNullRHI)
		{
			TArray<FColor> Pixels;
			FIntVector Size;
			if (Slate.TakeScreenshot(Dialog.ToSharedRef(), Pixels, Size))
			{
				TArray64<uint8> Png;
				FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
				FFileHelper::SaveArrayToFile(Png, *(FPaths::ProjectSavedDir() / TEXT("GroomImportOptions.png")));
			}
		}
		if (const auto Button = FindByTag(Dialog.ToSharedRef(), TEXT("RE2UE.ConfirmImport")))
		{
			StaticCastSharedPtr<SButton>(Button)->SimulateClick();
		}
	});
	const bool bConfirmed = RE2UE::ShowImportOptionsWindow(Request, Library, Binding, nullptr);
	Slate.GetOnModalLoopTickEvent().Remove(ConfirmHandle);
	TestTrue(TEXT("Standalone strands dialog confirms cleanly"), bConfirmed);
	TestTrue(TEXT("Standalone strands shows Import Groom heading"), bSawHeading);
	if (!GUsingNullRHI) TestTrue(TEXT("Standalone strands exposes optional target mesh picker"), bSawPicker);
	TestEqual(TEXT("Loaded WidthScale preference"), Request.GroomOptions.WidthScale, 1.5f);
	TestTrue(TEXT("Loaded bMergeGroups preference"), Request.GroomOptions.bMergeGroups);
	TestEqual(TEXT("Loaded CurveDecimation preference"), Request.GroomOptions.CurveDecimation, 0.6f);
	TestEqual(TEXT("Loaded VertexDecimation preference"), Request.GroomOptions.VertexDecimation, 0.8f);

	// Invalid target skeletal mesh must block confirmation on the Groom page.
	FREOperationRequest BadTarget = Request;
	BadTarget.GroomTargetMesh = TEXT("/Game/DoesNotExist/SK_Missing.SK_Missing");
	bool bBlockedConfirm = false, bSawValidation = false;
	int32 BadTicks = 0;
	const auto BadHandle = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
	{
		const auto Dialog = Slate.GetActiveModalWindow();
		if (!Dialog || ++BadTicks < 3) return;
		if (const auto Button = FindByTag(Dialog.ToSharedRef(), TEXT("RE2UE.ConfirmImport")))
		{
			Button->UpdateAllAttributes();
			bBlockedConfirm = !Button->IsEnabled();
			StaticCastSharedPtr<SButton>(Button)->SimulateClick();
		}
		if (const auto Validation = FindByTag(Dialog.ToSharedRef(), TEXT("RE2UE.Validation")))
		{
			Validation->UpdateAllAttributes();
			bSawValidation = StaticCastSharedPtr<STextBlock>(Validation)->GetText().EqualTo(
			    NSLOCTEXT("RE2UE", "GroomTargetMeshMissing", "Could not load the selected Skeletal Mesh."));
		}
		Dialog->RequestDestroyWindow();
	});
	TestFalse(TEXT("Invalid groom target mesh cannot confirm"), RE2UE::ShowImportOptionsWindow(BadTarget, Library, Binding, nullptr));
	Slate.GetOnModalLoopTickEvent().Remove(BadHandle);
	TestTrue(TEXT("Confirm button disabled for unloadable GroomTargetMesh"), bBlockedConfirm);
	TestTrue(TEXT("Validation message explains missing GroomTargetMesh"), bSawValidation);

	// Mixed selection with strands must display the dedicated Groom page tab (RE2UE.ImportPage.8).
	FREOperationRequest Mixed;
	Mixed.ImportRoot = TEXT("/Game/GroomDialogTest");
	Mixed.AssetKeys = {Mesh->Key, Hair->Key};
	bool bHasGroomTab = false;
	const auto MixedHandle = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
	{
		const auto Dialog = Slate.GetActiveModalWindow();
		if (!Dialog) return;
		bHasGroomTab = FindByTag(Dialog.ToSharedRef(), TEXT("RE2UE.ImportPage.8")).IsValid();
		Dialog->RequestDestroyWindow();
	});
	TestFalse(TEXT("Mixed mesh + strands dialog dismissed"), RE2UE::ShowImportOptionsWindow(Mixed, Library, Binding, nullptr));
	Slate.GetOnModalLoopTickEvent().Remove(MixedHandle);
	TestTrue(TEXT("Mixed batch shows dedicated Groom tab"), bHasGroomTab);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGroomPipelineOptionsTest, "RE2UE.Groom.ImportOptions.Pipeline", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGroomPipelineOptionsTest::RunTest(const FString&)
{
	FREOperationRequest Request;
	Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/GroomPipelineOptions");
	Request.SceneOptions.bImportGrooms = false;
	Request.GroomTargetMesh = TEXT("/Game/SomeMesh/SK_Head.SK_Head");
	const FREOperationRequest SceneChild = RE2UE::SceneDependencyRequest(Request);
	TestFalse(TEXT("Scene dependency request propagates bImportGrooms=false"), SceneChild.MeshOptions.bImportOwnedGrooms);
	TestTrue(TEXT("Scene dependency request clears standalone GroomTargetMesh"), SceneChild.GroomTargetMesh.IsEmpty());

	FREPreparedAsset Prepared;
	Prepared.Type = TEXT("strands");
	Prepared.LogicalPath = TEXT("character/ch/test/hair.strands");
	Prepared.Source = TEXT("hair.strands.31");
	Prepared.Strands.CurvePointCounts = {2};
	Prepared.Strands.CurveGroupIds = {0};
	Prepared.Strands.CurveRootUVs = {FVector2f::ZeroVector};
	Prepared.Strands.Positions = {FVector3f::ZeroVector, FVector3f(0.f, 0.f, 0.05f)};
	Prepared.Strands.PointWidths = {0.001f, 0.001f};
	const auto TargetsWithMesh = RE2UE::Targets(Prepared, Request);
	TestEqual(TEXT("Standalone strands with target mesh plans Groom + GroomBinding"), TargetsWithMesh.Num(), 2);
	if (TargetsWithMesh.Num() == 2)
	{
		TestEqual(TEXT("Binding package matches StandaloneGroomBindingPackage"),
		    TargetsWithMesh[0].Package, RE2UE::StandaloneGroomBindingPackage(Request, Prepared.LogicalPath, Request.GroomTargetMesh));
		TestEqual(TEXT("Main package stays GR_ groom"), TargetsWithMesh[1].Package, RE2UE::GroomPackage(Request, Prepared.LogicalPath));
	}

	FREItemResult InvalidResult;
	TSet<FString> Completed;
	TestFalse(TEXT("Unloadable GroomTargetMesh fails preflight cleanly"), RE2UE::ImportPrepared(Prepared, Request, Completed, InvalidResult));
	TestTrue(TEXT("Reports InvalidGroomTargetMesh"), InvalidResult.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("InvalidGroomTargetMesh"); }));

	const FString PragSource = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_GROOM_SOURCE_PRAGMATA"));
	if (!PragSource.IsEmpty())
	{
		FREAssetLibrary Library;
		Library.Game = Library.Id = TEXT("PRAGMATA");
		Library.Versions = {{TEXT("PFB_VERSION"), TEXT("18")}, {TEXT("MESH_VERSION"), TEXT("251121828")},
		    {TEXT("STRANDS_VERSION"), TEXT("31")}, {TEXT("SBD_VERSION"), TEXT("251121870")}};
		FRESourceBinding Binding;
		Binding.Game = Binding.LibraryId = Library.Id;
		Binding.Platform = TEXT("stm");
		Binding.Root = PragSource;

		FREAssetEntry MeshEntry;
		MeshEntry.Path = MeshEntry.Key = TEXT("character/ch/ch01/ch0100/10/ch0100_10.mesh");
		MeshEntry.Type = TEXT("mesh");
		FREOperationRequest NoGroomMeshReq;
		NoGroomMeshReq.ImportRoot = TEXT("/Game/RE2UEAcceptance/GroomOptionsReal/") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		NoGroomMeshReq.bReplaceExisting = true;
		NoGroomMeshReq.MeshOptions.bImportMaterials = false;
		NoGroomMeshReq.MeshOptions.bImportOwnedChainPhysics = false;
		NoGroomMeshReq.MeshOptions.bApplyDefaultPartVisibility = false;
		NoGroomMeshReq.MeshOptions.bImportOwnedGrooms = false;
		auto MeshOnly = RE2UE::Prepare(Library, MeshEntry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &NoGroomMeshReq);
		if (!TestEqual(TEXT("Mesh without owned grooms validates"), MeshOnly.Result.Outcome, EREItemOutcome::Validated)) return false;
		TestEqual(TEXT("Disabling bImportOwnedGrooms skips preparing owned grooms"), MeshOnly.OwnedGrooms.Num(), 0);
		FREItemResult MeshResult = MeshOnly.Result;
		Completed.Reset();
		if (!TestTrue(TEXT("Mesh imports without owned grooms"), RE2UE::ImportPrepared(MeshOnly, NoGroomMeshReq, Completed, MeshResult))) return false;
		auto* ImportedMesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(MeshResult.MainAsset));
		if (!TestNotNull(TEXT("Imported target skeletal mesh exists"), ImportedMesh)) return false;

		// Standalone strands import targeting the imported skeletal mesh must build both GR_ and GB_.
		FREAssetEntry StrandsEntry;
		StrandsEntry.Path = StrandsEntry.Key = TEXT("character/ch/ch01/ch0100/22/ch0100_22.strands");
		StrandsEntry.Type = TEXT("strands");
		auto HairOnly = RE2UE::Prepare(Library, StrandsEntry, Binding, true);
		if (!TestEqual(TEXT("Standalone strands validates"), HairOnly.Result.Outcome, EREItemOutcome::Validated)) return false;
		FREOperationRequest BoundStrandsReq;
		BoundStrandsReq.ImportRoot = NoGroomMeshReq.ImportRoot;
		BoundStrandsReq.bReplaceExisting = true;
		BoundStrandsReq.GroomTargetMesh = ImportedMesh->GetPathName();
		BoundStrandsReq.GroomOptions.bMergeGroups = true;
		BoundStrandsReq.GroomOptions.WidthScale = 1.25f;
		BoundStrandsReq.GroomOptions.CurveDecimation = 0.5f;
		FREItemResult HairResult = HairOnly.Result;
		Completed.Reset();
		if (!TestTrue(TEXT("Standalone strands with GroomTargetMesh builds groom and binding"), RE2UE::ImportPrepared(HairOnly, BoundStrandsReq, Completed, HairResult))) return false;
		auto* Groom = Cast<UGroomAsset>(RE2UE::ExistingAsset(HairResult.MainAsset));
		const FString BindingPkg = RE2UE::StandaloneGroomBindingPackage(BoundStrandsReq, StrandsEntry.Path, ImportedMesh->GetPathName());
		auto* GroomBinding = Cast<UGroomBindingAsset>(RE2UE::ExistingAsset(BindingPkg));
		if (TestNotNull(TEXT("Built standalone groom"), Groom) && TestNotNull(TEXT("Built standalone groom binding"), GroomBinding))
		{
			TestEqual(TEXT("Merged groups applied on real strands"), Groom->GetNumHairGroups(), 1);
			TestEqual(TEXT("Standalone binding targets chosen skeletal mesh"), GroomBinding->GetTargetSkeletalMesh(), ImportedMesh);
			TestEqual(TEXT("Standalone binding references imported groom"), GroomBinding->GetGroom(), Groom);
			TestTrue(TEXT("Standalone binding is valid"), GroomBinding->IsValid());
		}

		// Scene import with bImportGrooms = false imports mesh without groom component or unresolved warning.
		FREAssetEntry PfbEntry;
		PfbEntry.Type = TEXT("pfb");
		PfbEntry.Path = PfbEntry.Key = TEXT("character/prefab/ch05000/cospa0010/ch05000_parts_hair_strand2hair_strand_cospa0010.pfb");
		FREOperationRequest NoGroomSceneReq;
		NoGroomSceneReq.ImportRoot = NoGroomMeshReq.ImportRoot / TEXT("SceneNoGroom");
		NoGroomSceneReq.bReplaceExisting = true;
		NoGroomSceneReq.SceneOptions.bImportMeshMaterials = false;
		NoGroomSceneReq.SceneOptions.bImportMeshLODs = false;
		NoGroomSceneReq.SceneOptions.bImportGrooms = false;
		auto ScenePrepared = RE2UE::Prepare(Library, PfbEntry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &NoGroomSceneReq);
		FREItemResult SceneResult = ScenePrepared.Result;
		Completed.Reset();
		if (TestEqual(TEXT("Scene without grooms validates"), SceneResult.Outcome, EREItemOutcome::Validated) &&
		    TestTrue(TEXT("Scene without grooms imports"), RE2UE::ImportPrepared(ScenePrepared, NoGroomSceneReq, Completed, SceneResult)))
		{
			auto* World = CastChecked<UWorld>(RE2UE::ExistingAsset(SceneResult.MainAsset));
			int32 Hairs = 0, Meshes = 0;
			for (AActor* Actor : World->PersistentLevel->Actors)
			{
				if (!Actor) continue;
				TInlineComponentArray<UGroomComponent*> Grooms(Actor);
				TInlineComponentArray<USkeletalMeshComponent*> MeshComponents(Actor);
				Hairs += Grooms.Num();
				Meshes += MeshComponents.Num();
			}
			TestEqual(TEXT("No groom components attached when bImportGrooms is false"), Hairs, 0);
			TestEqual(TEXT("Character skeletal mesh still imported"), Meshes, 1);
			TestFalse(TEXT("No UnresolvedSceneGroom warning when bImportGrooms is false"),
			    SceneResult.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("UnresolvedSceneGroom"); }));
		}
	}
	return true;
}
