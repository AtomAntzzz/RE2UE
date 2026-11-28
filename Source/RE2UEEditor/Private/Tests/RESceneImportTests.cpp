#include "Import/REAssetBuilder.h"
#include "Operations/REScenePreparation.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceConstant.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneImportTest, "RE2UE.Scene.Import", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneImportTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Type = TEXT("scn");
	Entry.Path = TEXT("appdata/field/hlod/fieldhlod_52.scn");
	Entry.Key = Entry.Path;
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	for (const auto& Pair : Prepared.SceneMeshes)
	{
		TestTrue(TEXT("Scene preparation releases decoded geometry"), Pair.Value->Mesh.LODs.IsEmpty());
		for (const auto& Texture : Pair.Value->Textures)
		{
			TestTrue(TEXT("Scene preparation does not retain decoded textures"), Texture.Image.RawData.IsEmpty());
		}
	}
	if (!TestEqual(TEXT("Scene preparation"), Prepared.Result.Outcome, EREItemOutcome::Validated))
	{
		return false;
	}
	UWorld* Current = GEditor->GetEditorWorldContext().World();
	const int32 CurrentActors = Current->PersistentLevel->Actors.Num();
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SCN");
	Request.bReplaceExisting = true;
	TSet<FString> Completed;
	auto Result = Prepared.Result;
	if (!TestTrue(TEXT("Import independent map"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		for (const auto& Issue : Result.Issues)
		{
			AddInfo(Issue.Message);
		}
		return false;
	}
	TestEqual(TEXT("Current world unchanged"), GEditor->GetEditorWorldContext().World(), Current);
	TestEqual(TEXT("Current actor list unchanged"), Current->PersistentLevel->Actors.Num(), CurrentActors);
	TestTrue(TEXT("Saved map extension"), IFileManager::Get().FileExists(*FPackageName::LongPackageNameToFilename(Result.MainAsset, FPackageName::GetMapPackageExtension())));
	auto* World = Cast<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("World asset"), World))
	{
		return false;
	}
	int32 Nodes = 0, Meshes = 0;
	for (AActor* Actor : World->PersistentLevel->Actors)
	{
		if (!Actor || !Actor->Tags.Contains(TEXT("RE2UE.SceneNode")))
		{
			continue;
		}
		++Nodes;
		TestEqual(TEXT("Source actor label"), Actor->GetActorLabel(), FString(TEXT("FieldHLOD_52")));
		TArray<UStaticMeshComponent*> Static;
		Actor->GetComponents(Static);
		for (auto* Component : Static)
		{
			Meshes += Component->GetStaticMesh() != nullptr;
		}
		TArray<USkeletalMeshComponent*> Skinned;
		Actor->GetComponents(Skinned);
		for (auto* Component : Skinned)
		{
			Meshes += Component->GetSkeletalMeshAsset() != nullptr;
		}
	}
	TestEqual(TEXT("One scene node"), Nodes, 1);
	TestEqual(TEXT("One actual mesh component"), Meshes, 1);
	FREOperationRequest HierarchyOnly = Request;
	HierarchyOnly.SceneOptions.bImportMeshes = false;
	auto NoMesh = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &HierarchyOnly);
	TestEqual(TEXT("Prepare hierarchy without mesh dependencies"), NoMesh.Result.Outcome, EREItemOutcome::Validated);
	TestTrue(TEXT("Disabled scene meshes schedule no imports"), NoMesh.SceneMeshes.IsEmpty());
	TestEqual(TEXT("Hierarchy survives without geometry"), NoMesh.Scene.Nodes.Num(), Prepared.Scene.Nodes.Num());
	Request.bReplaceExisting = false;
	auto Kept = Prepared.Result;
	Completed.Reset();
	TestTrue(TEXT("Keep existing scene"), RE2UE::ImportPrepared(Prepared, Request, Completed, Kept));
	TestEqual(TEXT("Kept scene outcome"), Kept.Outcome, EREItemOutcome::Skipped);
	// Keep/Override must not rewrite an actively edited destination world.
	World->WorldType = EWorldType::Editor;
	Request.bReplaceExisting = true;
	auto Open = Prepared.Result;
	TestFalse(TEXT("Refuse replacing an open destination"), RE2UE::ImportPrepared(Prepared, Request, Completed, Open));
	World->WorldType = EWorldType::Inactive;
	TestTrue(TEXT("Open destination diagnostic"), Open.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("SceneIsOpen"); }));
	// Exercise hierarchy composition with actual imported geometry and shared references.
	const auto MeshNode = Prepared.Scene.Nodes[0];
	Prepared.Scene.Nodes.Reset();
	FRESceneNode Parent;
	Parent.Name = TEXT("Parent");
	Parent.LocalTransform = FTransform(FRotator(0, 90, 0), FVector(100, 200, 300));
	Prepared.Scene.Nodes.Add(Parent);
	auto First = MeshNode;
	First.Name = TEXT("First");
	First.Parent = 0;
	First.LocalTransform = FTransform(FVector(10, 0, 0));
	Prepared.Scene.Nodes.Add(First);
	auto Second = MeshNode;
	Second.Name = TEXT("Second");
	Second.Parent = 1;
	Second.LocalTransform = FTransform(FVector(0, 20, 0));
	Prepared.Scene.Nodes.Add(Second);
	Request.SceneOptions.MeshCollisionMode = ERESceneMeshCollisionMode::QueryAndPhysics;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SCNHierarchy");
	Completed.Reset();
	Result = Prepared.Result;
	TestTrue(TEXT("Import hierarchy"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	auto* Hierarchy = CastChecked<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
	AActor* Child = nullptr;
	AActor* Grandchild = nullptr;
	for (AActor* Actor : Hierarchy->PersistentLevel->Actors)
	{
		if (Actor && Actor->GetActorLabel() == TEXT("First"))
		{
			Child = Actor;
		}
		if (Actor && Actor->GetActorLabel() == TEXT("Second"))
		{
			Grandchild = Actor;
		}
	}
	if (TestNotNull(TEXT("Child actor"), Child) && TestNotNull(TEXT("Grandchild actor"), Grandchild))
	{
		TestEqual(TEXT("Preserve attachment"), Grandchild->GetAttachParentActor(), Child);
		TestEqual(TEXT("Mesh component collision is configurable"), Child->FindComponentByClass<UStaticMeshComponent>()->GetCollisionEnabled(), ECollisionEnabled::QueryAndPhysics);
		TestTrue(TEXT("Child local transform composed"), Child->GetActorLocation().Equals(FVector(100, 210, 300), .01));
		TestTrue(TEXT("Grandchild local transform composed"), Grandchild->GetActorLocation().Equals(FVector(80, 210, 300), .01));
		TestEqual(
		    TEXT("Repeated instances share geometry"), Child->FindComponentByClass<UStaticMeshComponent>()->GetStaticMesh(), Grandchild->FindComponentByClass<UStaticMeshComponent>()->GetStaticMesh());
	}
	// A real scene copied without its dependencies must retain its node as a placeholder.
	const FString Fixture = FPaths::ProjectSavedDir() / TEXT("RE2UE/SCNMissingFixture");
	const FString Destination = Fixture / TEXT("natives/stm") / (Entry.Path + TEXT(".21"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
	TestEqual(TEXT("Copy isolated scene"), IFileManager::Get().Copy(*Destination, *Prepared.Source), COPY_OK);
	Binding.Root = Fixture;
	auto Missing = RE2UE::Prepare(Library, Entry, Binding, true);
	TestEqual(TEXT("Missing mesh does not block scene"), Missing.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Missing mesh is reported"), Missing.Result.Check, ERECheckState::Warning);
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SCNMissing");
	Request.bReplaceExisting = true;
	Completed.Reset();
	Result = Missing.Result;
	TestTrue(TEXT("Import placeholder scene"), RE2UE::ImportPrepared(Missing, Request, Completed, Result));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneRealSamplesTest, "RE2UE.Scene.RealSamples", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneRealSamplesTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	const TArray<FString> Samples = {TEXT("appdata/contents/twn01_06/env_5959/environment.scn"), TEXT("appdata/contents/dng_014/extend.scn"), TEXT("appdata/contents/spot_06/env_5824/env_5824.scn")};
	FREOperationRequest Request;
	Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/SCNReal");
	Request.bReplaceExisting = true;
	TSet<FString> Completed;
	for (const FString& Sample : Samples)
	{
		FREAssetEntry Entry;
		Entry.Path = Sample;
		Entry.Key = Sample;
		Entry.Type = TEXT("scn");
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(*Sample, Prepared.Result.Outcome, EREItemOutcome::Validated))
		{
			continue;
		}
		if (Sample.Contains(TEXT("env_5959")))
		{
			TestEqual(TEXT("Two source instances prepare one mesh"), Prepared.SceneMeshes.Num(), 1);
		}
		if (Sample.Contains(TEXT("env_5824")))
		{
			TestTrue(TEXT("Referenced scene expanded"), Prepared.Scene.Nodes.Num() > 8);
		}
		if (Sample.Contains(TEXT("dng_014")))
		{
			TestTrue(TEXT("Explicit variant MDF used"), Prepared.Files.ContainsByPredicate([](const FREFileStamp& F) { return F.Path.EndsWith(TEXT("sm52_176_01.mdf2.51")); }));
			TestFalse(TEXT("Default sibling MDF was not substituted"), Prepared.Files.ContainsByPredicate([](const FREFileStamp& F) { return F.Path.EndsWith(TEXT("sm52_176_00.mdf2.51")); }));
		}
		auto Result = Prepared.Result;
		if (!TestTrue(TEXT("Import actual scene ") + Sample, RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
		{
			for (const auto& I : Result.Issues)
			{
				AddInfo(I.Message);
			}
			continue;
		}
		auto* World = CastChecked<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
		int32 Nodes = 0, Components = 0, ExpectedMeshes = 0;
		for (const auto& N : Prepared.Scene.Nodes)
		{
			for (const auto& M : N.Meshes)
			{
				ExpectedMeshes += !M.Mesh.IsEmpty();
			}
		}
		for (AActor* Actor : World->PersistentLevel->Actors)
		{
			if (!Actor || !Actor->Tags.Contains(TEXT("RE2UE.SceneNode")))
			{
				continue;
			}
			++Nodes;
			TArray<UMeshComponent*> MeshComponents;
			Actor->GetComponents(MeshComponents);
			Components += MeshComponents.Num();
		}
		TestEqual(TEXT("All scene nodes retained"), Nodes, Prepared.Scene.Nodes.Num());
		TestEqual(TEXT("All sample mesh components imported"), Components, ExpectedMeshes);
		AddInfo(FString::Printf(TEXT("%s: %d nodes, %d meshes, %d issues"), *Sample, Nodes, Components, Result.Issues.Num()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneDependenciesTest, "RE2UE.Scene.Dependencies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneDependenciesTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Type = TEXT("scn");
	Entry.Path = TEXT("appdata/contents/dng_014/extend.scn");
	Entry.Key = Entry.Path;
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Prepare real variant scene"), Prepared.Result.Outcome, EREItemOutcome::Validated))
	{
		return false;
	}
	// Authored-scene fixture: assign an existing alternate MDF to one repeated instance.
	int32 MeshNodeCount = 0;
	for (auto& Node : Prepared.Scene.Nodes)
	{
		for (auto& Mesh : Node.Meshes)
		{
			if (++MeshNodeCount == 2)
			{
				Mesh.Material = TEXT("environment/props/sm5x/sm52/sm52_176/sm52_176_00.mdf2");
			}
		}
	}
	Prepared.SceneMeshes.Empty();
	RE2UE::PrepareSceneDependencies(Prepared, Library, Binding, nullptr);
	TestEqual(TEXT("Different MDFs prepare separate mesh bindings"), Prepared.SceneMeshes.Num(), 2);
	FREOperationRequest Request;
	Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/SCNVariants");
	Request.bReplaceExisting = true;
	const auto DependencyRequest = RE2UE::SceneDependencyRequest(Request);
	TSet<FString> MeshPackages, MaterialPackages;
	for (const auto& Pair : Prepared.SceneMeshes)
	{
		const auto Plan = RE2UE::Targets(*Pair.Value, DependencyRequest);
		MeshPackages.Add(Plan.Last().Package);
		for (const auto& Target : Plan)
		{
			if (FPackageName::GetShortName(Target.Package).StartsWith(TEXT("MI_")))
			{
				MaterialPackages.Add(Target.Package);
			}
		}
	}
	TestEqual(TEXT("Mesh packages isolated by binding"), MeshPackages.Num(), 2);
	TestEqual(TEXT("Same material slot names cannot overwrite variants"), MaterialPackages.Num(), 2);
	TSet<FString> Completed;
	auto Result = Prepared.Result;
	TestTrue(TEXT("Import distinct MDF variants"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	const FString Source = Binding.Root / TEXT("natives/stm/event/cutscene/cs/cs1500/cs1500.scn.21");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/SCNNestedFixtures") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Entry.Path = TEXT("root.scn");
	Entry.Key = Entry.Path;
	const FString RootFile = Binding.Root / TEXT("natives/stm/root.scn.21");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(RootFile), true);
	TestEqual(TEXT("Copy real nested-scene root"), IFileManager::Get().Copy(*RootFile, *Source), COPY_OK);
	auto Missing = RE2UE::Prepare(Library, Entry, Binding, false);
	TestEqual(TEXT("Missing child retains root folder"), Missing.Scene.Nodes.Num(), 1);
	TestEqual(TEXT("Missing child remains importable"), Missing.Result.Outcome, EREItemOutcome::Validated);
	TestTrue(TEXT("Missing child diagnostic"), Missing.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("MissingNestedScene"); }));
	const FString ChildFile = Binding.Root / TEXT("natives/stm/event/cutscene/cs/cs1500/flow/fl00/fl00.scn.21");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(ChildFile), true);
	TestEqual(TEXT("Create self-referencing child fixture"), IFileManager::Get().Copy(*ChildFile, *Source), COPY_OK);
	auto Cycle = RE2UE::Prepare(Library, Entry, Binding, false);
	TestEqual(TEXT("Nested cycle stops with both folders retained"), Cycle.Scene.Nodes.Num(), 2);
	TestTrue(TEXT("Cycle diagnostic"), Cycle.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("SceneReferenceCycle"); }));
	TestEqual(TEXT("Expanded child attaches to original folder"), Cycle.Scene.Nodes[1].Parent, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneReloadTest, "RE2UE.SceneReload.SavedMaps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneReloadTest::RunTest(const FString&)
{
	// Run in a fresh editor process after RE2UE.Scene to prove serialized references.
	const TCHAR* Paths[] = {TEXT("/Game/RE2UEAcceptance/SCN/L_fieldhlod_52"), TEXT("/Game/RE2UEAcceptance/SCNHierarchy/L_fieldhlod_52"), TEXT("/Game/RE2UEAcceptance/SCNMissing/L_fieldhlod_52")};
	const int32 Counts[] = {1, 3, 1}, MeshCounts[] = {1, 2, 0};
	for (int32 I = 0; I < 3; ++I)
	{
		auto* World = Cast<UWorld>(RE2UE::ExistingAsset(Paths[I]));
		if (!TestNotNull(TEXT("Reload saved map"), World))
		{
			continue;
		}
		int32 Count = 0, Meshes = 0;
		for (AActor* Actor : World->PersistentLevel->Actors)
		{
			if (!Actor || !Actor->Tags.Contains(TEXT("RE2UE.SceneNode")))
			{
				continue;
			}
			++Count;
			TArray<UStaticMeshComponent*> Components;
			Actor->GetComponents(Components);
			for (auto* C : Components)
			{
				if (!TestNotNull(TEXT("Serialized mesh"), C->GetStaticMesh().Get()))
				{
					continue;
				}
				++Meshes;
				const auto* MI = Cast<UMaterialInstanceConstant>(C->GetMaterial(0));
				if (TestNotNull(TEXT("Serialized material instance"), MI))
				{
					TestTrue(TEXT("MI inherits route"), MI->Parent && MI->Parent->GetName().StartsWith(TEXT("MR_")));
				}
			}
			if (I == 1 && Actor->GetActorLabel() == TEXT("Second"))
			{
				TestNotNull(TEXT("Serialized parent"), Actor->GetAttachParentActor());
				TestTrue(TEXT("Serialized hierarchy position"), Actor->GetActorLocation().Equals(FVector(80, 210, 300), .01));
			}
		}
		TestEqual(TEXT("Serialized node count"), Count, Counts[I]);
		TestEqual(TEXT("Serialized mesh count"), Meshes, MeshCounts[I]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneTextureFailureTest, "RE2UE.Scene.TextureFailure", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneTextureFailureTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2"); Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id; Binding.Game = Library.Game; Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Type = TEXT("scn"); Entry.Path = TEXT("appdata/field/hlod/fieldhlod_52.scn"); Entry.Key = Entry.Path;
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("One prepared mesh"), Prepared.SceneMeshes.Num(), 1)) return false;
	auto& Child = *Prepared.SceneMeshes.CreateIterator().Value();
	auto* Base = Child.Textures.FindByPredicate([](const FREPreparedTexture& T) { return T.bSRGB; });
	if (!TestNotNull(TEXT("Base color texture"), Base)) return false;
	// Simulate a deferred texture read failure without touching the user's source files.
	Base->UsedSource = FPaths::ProjectSavedDir() / FGuid::NewGuid().ToString() / TEXT("unreadable.tex");
	auto& Material = Child.Materials[0];
	Material.ExtraTextureSlots.Add(TEXT("DetailMap"), TEXT("fixture_detail"));
	Material.ExtraTextures.Add(TEXT("DetailMap"), Base->LogicalPath);
	Material.ExtraSRGBTextures.Add(TEXT("DetailMap"));
	Material.Scalars.Add(TEXT("UseDetail"), 1);
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SCNTextureFailure");
	Request.bReplaceExisting = true;
	TSet<FString> Completed;
	auto Result = Prepared.Result;
	if (!TestTrue(TEXT("Texture failure does not reject scene"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	TestTrue(TEXT("Texture failure reported"), Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("SceneTextureUnavailable"); }));
	TestTrue(TEXT("Unavailable base binding cleared"), Material.BaseTexture.IsEmpty());
	TestEqual(TEXT("Base effect disabled"), Material.Scalars.FindChecked(TEXT("UseBaseMap")), 0.f);
	TestEqual(TEXT("Extra effect disabled"), Material.Scalars.FindChecked(TEXT("UseDetail")), 0.f);
	TestFalse(TEXT("Unavailable extra binding cleared"), Material.ExtraTextures.Contains(TEXT("DetailMap")));
	auto* World = CastChecked<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
	int32 Components = 0;
	for (AActor* Actor : World->PersistentLevel->Actors)
	{
		if (!Actor || !Actor->Tags.Contains(TEXT("RE2UE.SceneNode"))) continue;
		TArray<UMeshComponent*> Meshes; Actor->GetComponents(Meshes); Components += Meshes.Num();
	}
	TestEqual(TEXT("Geometry retained despite texture failure"), Components, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneSaveFailureTest, "RE2UE.Scene.FailedSaveCleansNewWorld", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneSaveFailureTest::RunTest(const FString&)
{
	FREPreparedAsset Prepared;
	Prepared.Type = TEXT("scn");
	Prepared.LogicalPath = TEXT("save_failure.scn");
	Prepared.Scene.Nodes.AddDefaulted();

	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = FString(TEXT("/Game/RE2UEAcceptance/SceneFailure")) / FGuid::NewGuid().ToString();
	const FString Blocker = FPackageName::LongPackageNameToFilename(Request.FlatTarget);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Blocker), true);
	if (!TestTrue(TEXT("Create a file at the requested output directory"), FFileHelper::SaveStringToFile(TEXT("test"), *Blocker)))
	{
		return false;
	}

	AddExpectedError(TEXT("Error (moving|deleting) file"), EAutomationExpectedErrorFlags::Contains, 0);
	TSet<FString> Completed;
	FREItemResult Result;
	const bool bImported = RE2UE::ImportPrepared(Prepared, Request, Completed, Result);
	IFileManager::Get().Delete(*Blocker);
	TestFalse(TEXT("Saving the new map fails"), bImported);
	TestTrue(TEXT("Failed save is reported"), Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("SceneSaveFailed"); }));
	const FString Target = RE2UE::Targets(Prepared, Request).Last().Package;
	TestNull(TEXT("Failed world cannot be mistaken for a kept map on retry"), RE2UE::ExistingAsset(Target));
	TestFalse(TEXT("Failed map was not completed"), Completed.Contains(Target));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneImportOptionsTest, "RE2UE.Scene.ImportOptions", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneImportOptionsTest::RunTest(const FString&)
{
	FREOperationRequest Request;
	Request.FlatTarget = TEXT("/Game/Preview");
	Request.Mode = EREImportMode::Flat;
	Request.SceneOptions.SceneAssetsSubfolder = TEXT("Common/Geometry");
	Request.SceneOptions.bImportMeshMaterials = false;
	Request.SceneOptions.bImportMeshLODs = false;
	Request.SceneOptions.bUseStreamingTextures = false;
	Request.MeshOptions.bImportAsStaticMesh = true;
	const auto Child = RE2UE::SceneDependencyRequest(Request);
	TestTrue(TEXT("Allow relative content folders"), Request.SceneOptions.IsValidAssetsSubfolder());
	TestEqual(TEXT("Original paths under custom scene folder"), Child.ImportRoot, FString(TEXT("/Game/Preview/Common/Geometry")));
	TestFalse(TEXT("Scene mesh settings override model tab"), Child.MeshOptions.bImportMaterials);
	TestFalse(TEXT("Scene LOD switch reaches child"), Child.MeshOptions.bImportMeshLODs);
	TestFalse(TEXT("Scene streaming switch reaches child"), Child.MeshOptions.bUseStreamingTextures);
	TestFalse(TEXT("Mixed import model mode is isolated"), Child.MeshOptions.bImportAsStaticMesh);
	for (const TCHAR* Invalid : {TEXT(""), TEXT("/Game/Absolute"), TEXT("../Outside"), TEXT("Empty//Segment")})
	{
		Request.SceneOptions.SceneAssetsSubfolder = Invalid;
		TestFalse(Invalid, Request.SceneOptions.IsValidAssetsSubfolder());
	}

	FREScene Scene;
	Scene.Nodes.SetNum(4);
	Scene.Nodes[0].Parent = 2;
	Scene.Nodes[1].Parent = 2;
	Scene.Nodes[2].NestedScene = TEXT("ignored.scn");
	Scene.Nodes[2].Meshes.AddDefaulted();
	Scene.Nodes[3].NestedScene = TEXT("retained.scn");
	RE2UE::FilterSceneNodes(Scene, {1, 2});
	if (!TestEqual(TEXT("Omitted sibling and retained transform ancestor"), Scene.Nodes.Num(), 3)) return false;
	TestEqual(TEXT("Forward parent index remapped"), Scene.Nodes[0].Parent, 1);
	TestTrue(TEXT("Excluded ancestor omits mesh and nested scene"), Scene.Nodes[1].Meshes.IsEmpty() && Scene.Nodes[1].NestedScene.IsEmpty());
	TestEqual(TEXT("Retained nested scene reference"), Scene.Nodes[2].NestedScene, FString(TEXT("retained.scn")));

	FREPreparedAsset Chain;
	Chain.Type = TEXT("chain2");
	Chain.LogicalPath = TEXT("physics/sample.chain2");
	Request.ChainOptions.bGeneratePostProcessAnimBP = false;
	const auto Plan = RE2UE::Targets(Chain, Request);
	if (!TestEqual(TEXT("Physics-only chain target count"), Plan.Num(), 1)) return false;
	TestTrue(TEXT("Physics asset is the main target"), Plan.Last().Package.EndsWith(TEXT("/PA_sample")));
	return true;
}
