#include "Formats/REDependencyReader.h"
#include "Import/REAssetBuilder.h"
#include "Operations/REScenePreparation.h"
#include "Operations/REExtractionDependencies.h"
#include "Components/LightComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "UObject/MetaData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5SceneTest, "RE2UE.DMC5.Scenes.Import", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5SceneTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DMC5");
	Library.Versions = {{TEXT("SCN_VERSION"), TEXT("19")}, {TEXT("PFB_VERSION"), TEXT("16")}, {TEXT("MESH_VERSION"), TEXT("1808282334")}, {TEXT("MDF2_VERSION"), TEXT("10")}, {TEXT("TEX_VERSION"), TEXT("11")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("x64");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_ROOT"));
	// PFB16 stores its UTF-16 resource strings inline rather than as offsets.
	const FString Goggles = Binding.Root / TEXT("natives/x64/prefab/character/player/accessory/ac01_009_emperor_goggles.pfb.16");
	TArray<uint8> Metadata;
	TArray<FString> References;
	FString ResourceError;
	if (!FFileHelper::LoadFileToArray(Metadata, *Goggles) || !RE2UE::ReadResourceReferences(Metadata, Goggles, References, ResourceError))
	{
		AddError(Goggles + TEXT(" ") + ResourceError);
		return false;
	}
	TestEqual(TEXT("Complete inline resource table"), References.Num(), 3);
	TestTrue(TEXT("Chain path after the mesh and material"), References.Contains(TEXT("Character/Weapon/wp01_009/wp01_009_03.chain")));
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/DMC5/Scenes");
	Request.bReplaceExisting = true;
	struct FSample { const TCHAR* Path; int32 Nodes, Lights; };
	for (const FSample& Sample : {FSample{TEXT("prefab/light/event/eventlightsetelement/directional_event.pfb"), 1, 1},
	         FSample{TEXT("scene/location/location57/location57_light.scn"), 27, 8},
	         FSample{TEXT("scene/dlc/videocontinueity/event/m04_300_vc.scn"), 5, 0},
	         FSample{TEXT("scene/location/location01/light/l01_01_start.scn"), 331, 257}})
	{
		FREAssetEntry Entry;
		Entry.Path = Entry.Key = Sample.Path;
		Entry.Type = FPaths::GetExtension(Entry.Path);
		FString Path, Error;
		TArray<uint8> Bytes;
		FREScene Scene;
		if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, Path, Error) || !FFileHelper::LoadFileToArray(Bytes, *Path) || !RE2UE::ReadScene(Bytes, Path, Scene, Error))
		{
			AddError(Entry.Path + TEXT(" ") + Error);
			return false;
		}
		TestEqual(TEXT("Source object and folder rows"), Scene.Nodes.Num(), Sample.Nodes);
		const bool bLegacyEvent = Entry.Path.EndsWith(TEXT("m04_300_vc.scn"));
		if (bLegacyEvent)
		{
			TestEqual(TEXT("One exact legacy sound record"), Scene.PreservedRecords.Num(), 1);
			TArray<uint8> Modified = Bytes;
			Modified[4004] ^= 1;
			TestFalse(TEXT("Reject a changed opaque record even at the same length"), RE2UE::ReadScene(Modified, Path, Scene, Error));
		}
		Bytes.Pop();
		TestFalse(TEXT("Reject truncated final instance"), RE2UE::ReadScene(Bytes, Path, Scene, Error));
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(*Entry.Path, Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;
		int32 SourceLights = 0;
		for (const auto& Node : Prepared.Scene.Nodes) SourceLights += Node.Lights.Num();
		TestTrue(TEXT("All declared source lights survive preparation"), SourceLights >= Sample.Lights);
		auto Result = Prepared.Result;
		TSet<FString> Completed;
		if (!TestTrue(*Entry.Path, RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
		UWorld* World = Cast<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
		if (!TestNotNull(TEXT("Imported map"), World)) return false;
		if (bLegacyEvent)
		{
			const FString Value = World->GetOutermost()->GetMetaData().GetValue(World, TEXT("RE2UE.Scene.PreservedRecords"));
			TestTrue(TEXT("Native map metadata retains the original eight bytes"), Value.EndsWith(TEXT("0100000000000000")));
		}
		int32 Nodes = 0, Lights = 0, Meshes = 0;
		for (AActor* Actor : World->PersistentLevel->Actors)
		{
			if (!Actor || !Actor->ActorHasTag(TEXT("RE2UE.SceneNode"))) continue;
			++Nodes;
			TArray<ULightComponent*> Components;
			Actor->GetComponents(Components);
			Lights += Components.Num();
			TArray<UMeshComponent*> Geometry;
			Actor->GetComponents(Geometry);
			Meshes += Geometry.Num();
		}
		TestEqual(TEXT("Level retains all expanded nodes"), Nodes, Prepared.Scene.Nodes.Num());
		TestEqual(TEXT("Level retains every prepared light"), Lights, SourceLights);
		AddInfo(FString::Printf(TEXT("%s: %d actors, %d lights, %d meshes"), *Result.MainAsset, Nodes, Lights, Meshes));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5SceneExtractTest, "RE2UE.DMC5.Scenes.Extract", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5SceneExtractTest::RunTest(const FString&)
{
	const FString GameRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_GAME"));
	const FString Catalog = FPlatformMisc::GetEnvironmentVariable(TEXT("LOCALAPPDATA")) / TEXT("RE2UE/Libraries/DMC5.reassetlib");
	FREAssetLibrary Library;
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	FREPakWorkState State;
	FREExtractionDependencyReport Report;
	FRESourceBinding Binding;
	Binding.Platform = TEXT("x64");
	Binding.Game = Binding.LibraryId = TEXT("DMC5");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UEAcceptance/DMC5Extract") / FGuid::NewGuid().ToString();
	const FString Selected = TEXT("natives/x64/prefab/character/player/accessory/ac01_009_emperor_goggles.pfb.16");
	TArray<FString> Paks;
	FString Error;
	if (!Library.Load(Catalog, TEXT("DMC5"), Error) || !FREPakSet::ScanDirectory(GameRoot, Paks, Error) || !Archives.Open(Paks, Error, &State) ||
	    !Archives.MakePlan({Selected}, Plan, Error) || !RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error))
	{
		AddError(Error);
		return false;
	}
	int32 Textures = 0;
	for (const auto& Item : Plan.Items) Textures += Item.ResourcePath.Contains(TEXT(".tex.11"));
	TestTrue(TEXT("MDF10 expands texture dependencies"), Textures > 0);
	TestEqual(TEXT("The DMC5 mesh matches its MDF"), Report.UnresolvedMeshes, 0);
	const FString Stem = TEXT("natives/x64/character/weapon/wp01_009/wp01_009_03");
	for (const FString& Ext : {FString(TEXT(".mesh.1808282334")), FString(TEXT(".mdf2.10")), FString(TEXT(".chain.21"))})
	{
		TestTrue(*Ext, Plan.Items.ContainsByPredicate([&](const auto& Item) { return Item.ResourcePath == Stem + Ext; }));
	}
	if (!FREPakSet::Extract(Plan, Binding.Root, State, Error))
	{
		AddError(Error);
		return false;
	}
	for (const auto& Item : Plan.Items)
	{
		TArray<uint8> Source, Extracted;
		if (!Archives.Read(Item.ResourcePath, Source, Error) || !FFileHelper::LoadFileToArray(Extracted, *(Binding.Root / Item.ResourcePath)) || Source != Extracted)
		{
			AddError(Item.ResourcePath + TEXT(" ") + Error);
			return false;
		}
	}
	AddInfo(FString::Printf(TEXT("%d PAKs, %d fresh files including %d textures; all match archive bytes: %s"), Paks.Num(), Plan.Items.Num(), Textures, *Binding.Root));
	return true;
}
