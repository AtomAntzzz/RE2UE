#include "Import/REAssetBuilder.h"
#include "Operations/REScenePreparation.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Components/MeshComponent.h"
#include "Components/LightComponent.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMemory.h"
#include "HAL/FileManager.h"
#include "JsonObjectConverter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneContentsTest, "RE2UE.SceneContents.Import", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneContentsTest::RunTest(const FString&)
{
    FREAssetLibrary Library;
    Library.Id = TEXT("DD2"); Library.Game = TEXT("DD2");
    Library.Versions = {{TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
    FRESourceBinding Binding;
    Binding.LibraryId = Library.Id; Binding.Game = Library.Game; Binding.Platform = TEXT("stm");
    Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
    FREAssetEntry Entry;
    Entry.Type = TEXT("scn"); Entry.Path = TEXT("appdata/contents.scn"); Entry.Key = Entry.Path;
    auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
    if (!TestEqual(TEXT("Root scene prepares"), Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;
    int32 Ready = 0, Failed = 0, Textures = 0, ExpectedComponents = 0;
    for (const auto& Pair : Prepared.SceneMeshes)
    {
        const auto& Mesh = *Pair.Value;
        if (Mesh.Result.Outcome == EREItemOutcome::Validated) ++Ready; else ++Failed;
        TestTrue(TEXT("No retained geometry in scene plan"), Mesh.Mesh.LODs.IsEmpty());
        for (const auto& Texture : Mesh.Textures)
        {
            ++Textures;
            TestTrue(TEXT("No retained decoded images in scene plan"), Texture.Image.RawData.IsEmpty());
        }
    }
    for (const auto& Node : Prepared.Scene.Nodes)
        for (const auto& Ref : Node.Meshes)
            if (const auto* Child = Prepared.SceneMeshes.Find(RE2UE::SceneMeshIdentity(Ref)); Child && (*Child)->Result.Outcome == EREItemOutcome::Validated) ++ExpectedComponents;
    UE_LOG(LogTemp, Display, TEXT("RE2UE contents plan: nodes=%d mesh bindings=%d ready=%d failed=%d texture references=%d physical MiB=%.1f"),
        Prepared.Scene.Nodes.Num(), Prepared.SceneMeshes.Num(), Ready, Failed, Textures, FPlatformMemory::GetStats().UsedPhysical / 1048576.);
    FREOperationRequest Request;
    Request.Mode = EREImportMode::Flat;
    Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SCNContents");
    Request.bReplaceExisting = true;
    TSet<FString> Completed;
    auto Result = Prepared.Result;
    const bool Imported = RE2UE::ImportPrepared(Prepared, Request, Completed, Result);
    const FString ReportDirectory = FPaths::ProjectSavedDir() / TEXT("RE2UE/SCNContents");
    IFileManager::Get().MakeDirectory(*ReportDirectory, true);
    FString Json;
    FJsonObjectConverter::UStructToJsonObjectString(Result, Json);
    FFileHelper::SaveStringToFile(Json, *(ReportDirectory / TEXT("result.json")));
    if (!TestTrue(TEXT("Import root contents scene"), Imported)) return false;
    auto* World = CastChecked<UWorld>(RE2UE::ExistingAsset(Result.MainAsset));
    int32 Nodes = 0, Components = 0, Lights = 0;
    for (AActor* Actor : World->PersistentLevel->Actors)
    {
        if (!Actor || !Actor->Tags.Contains(TEXT("RE2UE.SceneNode"))) continue;
        ++Nodes;
        TArray<UMeshComponent*> Meshes; Actor->GetComponents(Meshes); Components += Meshes.Num();
        TArray<ULightComponent*> Found; Actor->GetComponents(Found); Lights += Found.Num();
    }
    TestEqual(TEXT("Every scene node retained"), Nodes, Prepared.Scene.Nodes.Num());
    TestEqual(TEXT("Every validated mesh instance imported"), Components, ExpectedComponents);
    TestEqual(TEXT("Authored root scene lights imported"), Lights, 3676);
    const auto Stats = FPlatformMemory::GetStats();
    const FString Summary = FString::Printf(TEXT("nodes=%d components=%d lights=%d mesh_bindings=%d ready=%d failed=%d texture_references=%d physical_mib=%.1f peak_physical_mib=%.1f"),
        Nodes, Components, Lights, Prepared.SceneMeshes.Num(), Ready, Failed, Textures, Stats.UsedPhysical / 1048576., Stats.PeakUsedPhysical / 1048576.);
    AddInfo(Summary);
    FFileHelper::SaveStringToFile(Summary, *(ReportDirectory / TEXT("summary.txt")));
    FFileHelper::SaveStringToFile(FString::Printf(TEXT("%d %d"), Nodes, Components), *(ReportDirectory / TEXT("reload-counts.txt")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneContentsReloadTest, "RE2UE.SceneContentsReload.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneContentsReloadTest::RunTest(const FString&)
{
    FString Counts;
    if (!TestTrue(TEXT("Read root import evidence"), FFileHelper::LoadFileToString(Counts, *(FPaths::ProjectSavedDir() / TEXT("RE2UE/SCNContents/reload-counts.txt"))))) return false;
    FString NodeCount, ComponentCount; Counts.Split(TEXT(" "), &NodeCount, &ComponentCount);
    auto* World = Cast<UWorld>(RE2UE::ExistingAsset(TEXT("/Game/RE2UEAcceptance/SCNContents/L_contents")));
    if (!TestNotNull(TEXT("Reload saved root scene"), World)) return false;
    int32 Nodes = 0, Components = 0, Lights = 0;
    for (AActor* Actor : World->PersistentLevel->Actors)
    {
        if (!Actor || !Actor->Tags.Contains(TEXT("RE2UE.SceneNode"))) continue;
        ++Nodes;
        TArray<UMeshComponent*> Meshes; Actor->GetComponents(Meshes); Components += Meshes.Num();
        TArray<ULightComponent*> Found; Actor->GetComponents(Found); Lights += Found.Num();
    }
    TestEqual(TEXT("Saved node count"), Nodes, FCString::Atoi(*NodeCount));
    TestEqual(TEXT("Saved component count"), Components, FCString::Atoi(*ComponentCount));
    TestEqual(TEXT("Saved root scene lights"), Lights, 3676);
    return true;
}
