#include "Import/REAssetBuilder.h"
#include "RE2UESubsystem.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Animation/SkeletalMeshActor.h"
#include "AnimGraphNode_RigidBody.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetCompilingManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformFile.h"
#include "HAL/PlatformFileManager.h"
#include "Interfaces/IPluginManager.h"
#include "JsonObjectConverter.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "ObjectTools.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "UObject/MetaData.h"

namespace
{
FString ChainAcceptanceDirectory()
{
    const FString Directory = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_CHAIN_ACCEPTANCE_DIRECTORY"));
    return Directory.IsEmpty() ? IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/chain-2026-11-12") : Directory;
}

bool SaveChainReport(const FString& Name, const TSharedRef<FJsonObject>& Object)
{
    IFileManager::Get().MakeDirectory(*ChainAcceptanceDirectory(), true);
    FString Json;
    return FJsonSerializer::Serialize(Object, TJsonWriterFactory<>::Create(&Json)) &&
        FFileHelper::SaveStringToFile(Json, *(ChainAcceptanceDirectory() / Name));
}

bool CheckNativeChain(FAutomationTestBase& Test, USkeletalMesh* Mesh, UPhysicsAsset* Physics, UAnimBlueprint* Blueprint)
{
    if (!Test.TestNotNull(TEXT("Native physics asset exists"), Physics) ||
        !Test.TestNotNull(TEXT("Native animation blueprint exists"), Blueprint)) return false;
    Test.TestTrue(TEXT("Physics asset contains bodies"), !Physics->SkeletalBodySetups.IsEmpty());
    Test.TestTrue(TEXT("Physics asset contains constrained bones"), !Physics->ConstraintSetup.IsEmpty());
    Test.TestTrue(TEXT("At least one chain body simulates"), Physics->SkeletalBodySetups.ContainsByPredicate([](const USkeletalBodySetup* Body)
    {
        return Body->PhysicsType == PhysType_Simulated;
    }));
    for (const USkeletalBodySetup* Body : Physics->SkeletalBodySetups)
        Test.TestTrue(TEXT("Every physics body binds a real mesh bone"), Mesh->GetRefSkeleton().FindBoneIndex(Body->BoneName) != INDEX_NONE);
    Test.TestEqual(TEXT("Blueprint uses target mesh skeleton"), Blueprint->TargetSkeleton.Get(), Mesh->GetSkeleton());
    Test.TestTrue(TEXT("Blueprint compiles without errors"), Blueprint->Status == BS_UpToDate || Blueprint->Status == BS_UpToDateWithWarnings);
    if (!Test.TestNotNull(TEXT("Native animation class was generated"), Blueprint->GeneratedClass.Get())) return false;
    Test.TestTrue(TEXT("Generated class derives from AnimInstance"), Blueprint->GeneratedClass->IsChildOf(UAnimInstance::StaticClass()));
    TArray<UAnimGraphNode_RigidBody*> Nodes;
    FBlueprintEditorUtils::GetAllNodesOfClass(Blueprint, Nodes);
    if (!Test.TestEqual(TEXT("Exactly one native rigid-body simulation node"), Nodes.Num(), 1)) return false;
    Test.TestTrue(TEXT("Simulation explicitly uses the imported physics asset"), Nodes[0]->Node.OverridePhysicsAsset == Physics);
    for (UObject* Asset : TArray<UObject*>{Physics, Blueprint})
    {
        Test.TestEqual(TEXT("Both outputs record the selected mesh"), Asset->GetOutermost()->GetMetaData().GetValue(Asset, TEXT("RE2UE.Chain.TargetMesh")), Mesh->GetPathName());
        Test.TestTrue(TEXT("Native asset is saved"), FPackageName::DoesPackageExist(Asset->GetOutermost()->GetName()));
    }
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainRealImportTest, "RE2UE.Chain.RealImport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainRealImportTest::RunTest(const FString&)
{
    const bool bRE9 = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_CHAIN_IMPORT_GAME")) == TEXT("RE9");
    const FString Root = FPlatformMisc::GetEnvironmentVariable(bRE9 ? TEXT("RE2UE_TEST_RE9_SOURCE") : TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
    if (!TestFalse(TEXT("Real source root configured"), Root.IsEmpty())) return false;
    FREAssetLibrary Library;
    Library.Id = Library.Game = bRE9 ? TEXT("RE9") : TEXT("DD2");
    Library.Versions.Add(TEXT("CHAIN_VERSION"), TEXT("55"));
    Library.Versions.Add(TEXT("CHAIN2_VERSION"), bRE9 ? TEXT("15") : TEXT("17"));
    FRESourceBinding Binding;
    Binding.Id = TEXT("ChainReal");
    Binding.LibraryId = Library.Id;
    Binding.Game = Library.Game;
    Binding.Platform = TEXT("stm");
    Binding.Root = Root;
    const FString Folder = FString(bRE9 ? TEXT("/Game/RE9Acceptance/Physics/Chain_") : TEXT("/Game/RE2UEAcceptance/Chain_")) + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const TArray<FString> Stems = bRE9 ? TArray<FString>{TEXT("character/ch/ch01/0100/20/00/ch0100_20_00"),
        TEXT("environment/sm/sm8x/sm86/sm86_164/sm86_164_01")} : TArray<FString>{
        TEXT("character/ch/ch54_000/ch54_000"),
        TEXT("character/ch/ch20_000/wp20_000_04/wp20_000_04")};
    TArray<TSharedPtr<FJsonValue>> Fixtures;
    for (int32 Index = 0; Index < Stems.Num(); ++Index)
    {
        FREOperationRequest Request;
        Request.LibraryId = Library.Id;
        Request.BindingId = Binding.Id;
        Request.Mode = EREImportMode::Flat;
        Request.FlatTarget = Folder / FString::FromInt(Index);
        FREPreparedAsset MeshPrepared;
        MeshPrepared.Type = TEXT("mesh");
        MeshPrepared.LogicalPath = Stems[Index] + TEXT(".mesh");
        MeshPrepared.Source = Root / TEXT("natives/stm") / (MeshPrepared.LogicalPath + (bRE9 ? TEXT(".250925211") : TEXT(".260421070")));
        TArray<uint8> MeshBytes;
        FString Error;
        if (!TestTrue(TEXT("Load unmodified real skeletal geometry"), FFileHelper::LoadFileToArray(MeshBytes, *MeshPrepared.Source)) ||
            !TestTrue(TEXT("Decode real skeletal mesh"), RE2UE::ReadMesh(MeshBytes, MeshPrepared.Source, MeshPrepared.Mesh, Error)))
        {
            AddError(Error);
            return false;
        }
        if (!TestTrue(TEXT("Fixture has a real skeleton and renderable geometry"), !MeshPrepared.Mesh.Bones.IsEmpty() && !MeshPrepared.Mesh.LODs[0].Vertices.IsEmpty())) return false;
        // Physics tests need geometry and bone hierarchy; ordinary default materials avoid texture dependencies.
        for (const FString& Name : MeshPrepared.Mesh.Materials)
        {
            FREPreparedMaterial Material;
            Material.Data.Name = Name;
            MeshPrepared.Materials.Add(MoveTemp(Material));
        }
        TSet<FString> Completed;
        FREItemResult MeshResult;
        if (!TestTrue(TEXT("Import complete real skeletal mesh"), RE2UE::ImportPrepared(MeshPrepared, Request, Completed, MeshResult))) return false;
        USkeletalMesh* Mesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(MeshResult.MainAsset));
        if (!TestNotNull(TEXT("Real skeletal mesh available"), Mesh)) return false;
        UPhysicsAsset* OriginalPhysics = Mesh->GetPhysicsAsset();
        const auto OriginalPostProcess = Mesh->GetPostProcessAnimBlueprint();
        FREAssetEntry Entry;
        Entry.Type = Index == 0 ? TEXT("chain2") : TEXT("chain");
        Entry.Key = Entry.Path = Stems[Index] + TEXT(".") + Entry.Type;
        FREPreparedAsset Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
        if (!TestEqual(TEXT("Real chain validates"), Prepared.Result.Outcome, EREItemOutcome::Validated))
        {
            for (const auto& Issue : Prepared.Result.Issues) AddError(Issue.Message);
            return false;
        }
        TestEqual(TEXT("Original chain source version"), Prepared.Chain.Version, uint32(Index == 0 ? (bRE9 ? 15 : 17) : 55));
        TestEqual(TEXT("Original format identity"), Prepared.Chain.bChain2, Index == 0);
        if (!TestTrue(TEXT("Real chain contains usable groups"), !Prepared.Chain.Groups.IsEmpty())) return false;
        if (Prepared.Chain.Groups.Num() > 1)
        {
            FREOperationRequest Subset;
            const int32 OmittedGroup = Prepared.Chain.Groups[0].Index;
            Subset.ChainOptions.GroupSelections.FindOrAdd(Entry.Key).ExcludedIndices.Add(OmittedGroup);
            const auto Partial = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, {}, false, EREMeshReadMode::Full, false, &Subset);
            TestEqual(TEXT("Selected source chain groups prepare"), Partial.Result.Outcome, EREItemOutcome::Validated);
            TestEqual(TEXT("One unchecked group omitted"), Partial.Chain.Groups.Num(), Prepared.Chain.Groups.Num() - 1);
            TestFalse(TEXT("Excluded source group is absent"), Partial.Chain.Groups.ContainsByPredicate([OmittedGroup](const auto& Group) { return Group.Index == OmittedGroup; }));
        }
        const auto Targets = RE2UE::Targets(Prepared, Request);
        if (!TestEqual(TEXT("Each source produces two native assets"), Targets.Num(), 2)) return false;
        TestEqual(TEXT("First output is native PhysicsAsset"), Targets[0].Class, UPhysicsAsset::StaticClass());
        TestEqual(TEXT("Main output is native AnimBlueprint"), Targets[1].Class, UAnimBlueprint::StaticClass());
        FREItemResult Result = Prepared.Result;
        Completed.Reset();
        TestFalse(TEXT("Missing explicit mesh is rejected"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
        TestTrue(TEXT("Missing target has actionable diagnostic"), Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("MissingChainMesh"); }));
        for (const auto& Target : Targets) TestNull(TEXT("Rejected import publishes no chain output"), RE2UE::ExistingAsset(Target.Package));
        Request.ChainTargetMesh = Mesh->GetPathName();
        Result = Prepared.Result;
        if (!TestTrue(TEXT("Import real chain into native UE assets"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
        {
            for (const auto& Issue : Result.Issues) AddError(Issue.Message);
            return false;
        }
        auto* Physics = Cast<UPhysicsAsset>(RE2UE::ExistingAsset(Targets[0].Package));
        auto* Blueprint = Cast<UAnimBlueprint>(RE2UE::ExistingAsset(Targets[1].Package));
        if (!CheckNativeChain(*this, Mesh, Physics, Blueprint)) return false;
        TestEqual(TEXT("ABP remains the main target"), Result.MainAsset, Targets[1].Package);
        TestEqual(TEXT("Original source metadata is retained losslessly"), Physics->GetOutermost()->GetMetaData().GetValue(Physics, TEXT("RE2UE.Chain.SourceData")), Prepared.Chain.SourceMetadataJson);
        const int32 BodyCount = Physics->SkeletalBodySetups.Num(), ConstraintCount = Physics->ConstraintSetup.Num();
        Physics->GetOutermost()->GetMetaData().SetValue(Physics, TEXT("Acceptance.Kept"), TEXT("unchanged"));
        Completed.Reset();
        Result = Prepared.Result;
        TestTrue(TEXT("Repeat import succeeds"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
        TestEqual(TEXT("Complete import is skipped without override"), Result.Outcome, EREItemOutcome::Skipped);
        TestEqual(TEXT("Skip preserves user metadata"), Physics->GetOutermost()->GetMetaData().GetValue(Physics, TEXT("Acceptance.Kept")), FString(TEXT("unchanged")));
        // Existing output provenance must not silently bind to a different mesh.
        Physics->GetOutermost()->GetMetaData().SetValue(Physics, TEXT("RE2UE.Chain.TargetMesh"), TEXT("/Game/OtherMesh.OtherMesh"));
        Result = Prepared.Result;
        Completed.Reset();
        TestFalse(TEXT("Different recorded mesh requires override"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
        TestTrue(TEXT("Mesh provenance conflict is diagnosed"), Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("ChainMeshConflict"); }));
        Request.bReplaceExisting = true;
        Result = Prepared.Result;
        Completed.Reset();
        if (!TestTrue(TEXT("Override rebuilds both native chain assets"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
        Physics = Cast<UPhysicsAsset>(RE2UE::ExistingAsset(Targets[0].Package));
        Blueprint = Cast<UAnimBlueprint>(RE2UE::ExistingAsset(Targets[1].Package));
        if (!CheckNativeChain(*this, Mesh, Physics, Blueprint)) return false;
        TestEqual(TEXT("Override replaces rather than appends bodies"), Physics->SkeletalBodySetups.Num(), BodyCount);
        TestEqual(TEXT("Override replaces rather than appends constraints"), Physics->ConstraintSetup.Num(), ConstraintCount);
        TestTrue(TEXT("Mesh physics assignment is unchanged"), Mesh->GetPhysicsAsset() == OriginalPhysics);
        TestTrue(TEXT("Mesh post-process assignment is unchanged"), Mesh->GetPostProcessAnimBlueprint() == OriginalPostProcess);
        if (Index == 0)
        {
            FREOperationRequest Mount = Request;
            Mount.FlatTarget /= TEXT("Mount");
            const FString TestMeshPackage = Mount.FlatTarget / TEXT("SK_AssignmentFixture");
            auto* Target = DuplicateObject<USkeletalMesh>(Mesh, CreatePackage(*TestMeshPackage), TEXT("SK_AssignmentFixture"));
            Mount.ChainTargetMesh = Target->GetPathName();
            Mount.ChainOptions.bAssignToTargetMesh = true;
            Mount.ChainOptions.bGeneratePostProcessAnimBP = false;
            Completed.Reset();
            Result = Prepared.Result;
            if (!TestTrue(TEXT("Generate and mount physics without a blueprint"), RE2UE::ImportPrepared(Prepared, Mount, Completed, Result))) return false;
            TestNotNull(TEXT("Generated physics asset assigned"), Target->GetPhysicsAsset());
            TestTrue(TEXT("Physics-only preserves existing blueprint assignment"), Target->GetPostProcessAnimBlueprint() == OriginalPostProcess);
            TestFalse(TEXT("Mount target remains owned by its original import"), Result.Assets.Contains(TestMeshPackage));
            TestFalse(TEXT("Mount does not create unrequested blueprint"), FPackageName::DoesPackageExist(RE2UE::TargetPackage(Mount, Prepared.LogicalPath, TEXT("ABP_"))));
            Mount.bReplaceExisting = false;
            Mount.ChainOptions.bGeneratePostProcessAnimBP = true;
            Completed.Reset();
            Result = Prepared.Result;
            if (!TestTrue(TEXT("Keep existing physics and mount new post-process blueprint"), RE2UE::ImportPrepared(Prepared, Mount, Completed, Result))) return false;
            auto* AssignedBlueprint = CastChecked<UAnimBlueprint>(RE2UE::ExistingAsset(Result.MainAsset));
            TestTrue(TEXT("Generated post-process class assigned"), Target->GetPostProcessAnimBlueprint() == AssignedBlueprint->GeneratedClass.Get());
            TestTrue(TEXT("Mesh assignment package persisted"), FPackageName::DoesPackageExist(TestMeshPackage));
        }
        auto Fixture = MakeShared<FJsonObject>();
        Fixture->SetStringField(TEXT("source"), Prepared.Source);
        Fixture->SetStringField(TEXT("logical_path"), Prepared.LogicalPath);
        Fixture->SetStringField(TEXT("type"), Prepared.Type);
        Fixture->SetStringField(TEXT("mesh"), Mesh->GetPathName());
        Fixture->SetStringField(TEXT("physics"), Physics->GetPathName());
        Fixture->SetStringField(TEXT("blueprint"), Blueprint->GetPathName());
        Fixture->SetNumberField(TEXT("bodies"), BodyCount);
        Fixture->SetNumberField(TEXT("constraints"), ConstraintCount);
        Fixtures.Add(MakeShared<FJsonValueObject>(Fixture));
        AddInfo(FString::Printf(TEXT("Real %s: %d groups -> %d bodies, %d constraints; %s"), *Prepared.Type, Prepared.Chain.Groups.Num(), BodyCount, ConstraintCount, *Request.FlatTarget));
    }
    auto Report = MakeShared<FJsonObject>();
    Report->SetStringField(TEXT("source_root"), Root);
    Report->SetStringField(TEXT("target_folder"), Folder);
    Report->SetArrayField(TEXT("fixtures"), Fixtures);
    TestTrue(TEXT("Save real chain import manifest"), SaveChainReport(TEXT("real-import-manifest.json"), Report));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainCaptureFixtureTest, "RE2UE.Chain.CaptureFixture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainCaptureFixtureTest::RunTest(const FString&)
{
    FString Json;
    TSharedPtr<FJsonObject> Manifest;
    if (!TestTrue(TEXT("Chain fixture paths are configured"), FFileHelper::LoadFileToString(Json, *(ChainAcceptanceDirectory() / TEXT("real-import-manifest.json")))) ||
        !TestTrue(TEXT("Parse chain fixture paths"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest))) return false;
    for (const auto& Value : Manifest->GetArrayField(TEXT("fixtures")))
    {
        const auto Fixture = Value->AsObject();
        auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *Fixture->GetStringField(TEXT("mesh")));
        if (!TestNotNull(TEXT("Actual target mesh exists"), Mesh)) return false;
        auto* Physics = LoadObject<UPhysicsAsset>(nullptr, *Fixture->GetStringField(TEXT("physics")));
        auto* Blueprint = LoadObject<UAnimBlueprint>(nullptr, *Fixture->GetStringField(TEXT("blueprint")));
        if (!CheckNativeChain(*this, Mesh, Physics, Blueprint)) return false;
        // These native arrays are not Python-reflected in UE 5.8. Capture the
        // successfully imported state here, then compare it after a fresh reload.
        TArray<TSharedPtr<FJsonValue>> Shapes;
        for (const USkeletalBodySetup* Body : Physics->SkeletalBodySetups)
        {
            auto Geometry = MakeShared<FJsonObject>();
            Geometry->SetStringField(TEXT("bone"), Body->BoneName.ToString());
            Geometry->SetNumberField(TEXT("spheres"), Body->AggGeom.SphereElems.Num());
            Geometry->SetNumberField(TEXT("capsules"), Body->AggGeom.SphylElems.Num());
            Shapes.Add(MakeShared<FJsonValueObject>(Geometry));
        }
        Fixture->SetArrayField(TEXT("body_shapes"), Shapes);
        Fixture->SetNumberField(TEXT("bodies"), Physics->SkeletalBodySetups.Num());
        Fixture->SetNumberField(TEXT("constraints"), Physics->ConstraintSetup.Num());
        AddInfo(FString::Printf(TEXT("Captured native chain: %s, %d bodies, %d constraints"), *Physics->GetPathName(), Physics->SkeletalBodySetups.Num(), Physics->ConstraintSetup.Num()));
    }
    TestTrue(TEXT("Save native chain counts for reload comparison"), SaveChainReport(TEXT("real-import-manifest.json"), Manifest.ToSharedRef()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainRealReloadTest, "RE2UE.ChainReload.Real",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainRealReloadTest::RunTest(const FString&)
{
    FString Json;
    TSharedPtr<FJsonObject> Manifest;
    if (!TestTrue(TEXT("Real import manifest exists"), FFileHelper::LoadFileToString(Json, *(ChainAcceptanceDirectory() / TEXT("real-import-manifest.json")))) ||
        !TestTrue(TEXT("Parse real import manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest))) return false;
    for (const auto& Value : Manifest->GetArrayField(TEXT("fixtures")))
    {
        const auto Fixture = Value->AsObject();
        auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *Fixture->GetStringField(TEXT("mesh")));
        if (!TestNotNull(TEXT("Saved real mesh reloads"), Mesh)) return false;
        auto* Physics = LoadObject<UPhysicsAsset>(nullptr, *Fixture->GetStringField(TEXT("physics")));
        auto* Blueprint = LoadObject<UAnimBlueprint>(nullptr, *Fixture->GetStringField(TEXT("blueprint")));
        if (!CheckNativeChain(*this, Mesh, Physics, Blueprint)) return false;
        TestEqual(TEXT("Saved body count retained"), Physics->SkeletalBodySetups.Num(), int32(Fixture->GetNumberField(TEXT("bodies"))));
        TestEqual(TEXT("Saved constraint count retained"), Physics->ConstraintSetup.Num(), int32(Fixture->GetNumberField(TEXT("constraints"))));
        TArray<uint8> Bytes;
        FREChainFile Chain;
        FString Error;
        const FString Source = Fixture->GetStringField(TEXT("source"));
        if (!TestTrue(TEXT("Reload original source bytes"), FFileHelper::LoadFileToArray(Bytes, *Source)) ||
            !TestTrue(TEXT("Decode original source for metadata comparison"), RE2UE::ReadChain(Bytes, Source, Chain, Error))) return false;
        TestEqual(TEXT("Saved metadata still preserves the exact original source"), Physics->GetOutermost()->GetMetaData().GetValue(Physics, TEXT("RE2UE.Chain.SourceData")), Chain.SourceMetadataJson);
        TestNull(TEXT("Saved mesh has no automatic physics attachment"), Mesh->GetPhysicsAsset());
        TestTrue(TEXT("Saved mesh has no automatic post-process attachment"), Mesh->GetPostProcessAnimBlueprint() == nullptr);
    }
    auto Report = MakeShared<FJsonObject>();
    Report->SetNumberField(TEXT("reloaded_fixtures"), Manifest->GetArrayField(TEXT("fixtures")).Num());
    TestTrue(TEXT("Save fresh-process reload evidence"), SaveChainReport(TEXT("real-reload.json"), Report));
    return true;
}

namespace
{
class FREChainTaskCommand : public IAutomationLatentCommand
{
    FAutomationTestBase* Test;
    URE2UESubsystem* Service;
    FREOperationRequest Request;
    FString Id, DeletedTarget, SurvivingTarget, KeptSourceJson, ReadOnlyFilename;
    int32 Phase = 0, RepairCycle = 0;
    double Deadline = FPlatformTime::Seconds() + 240;

    bool DeleteOneOutput(const FREItemResult& Item)
    {
        DeletedTarget = Item.Assets[RepairCycle];
        SurvivingTarget = Item.Assets[1 - RepairCycle];
        if (!Test->TestTrue(TEXT("Delete only this test's isolated output"), DeletedTarget.StartsWith(Request.FlatTarget + TEXT("/")))) return false;
        UObject* Removed = RE2UE::ExistingAsset(DeletedTarget);
        if (!Test->TestNotNull(TEXT("Test-created output exists before deletion"), Removed)) return false;
        FAssetRegistryModule::AssetDeleted(Removed);
        TArray<UObject*> Objects = {Removed};
        if (!Test->TestEqual(TEXT("Delete exactly one test-created chain asset"), ObjectTools::ForceDeleteObjects(Objects, false), 1)) return false;
        Objects.Reset();
        Removed = nullptr;
        CollectGarbage(RF_NoFlags);
        Test->TestFalse(TEXT("Deleted output file is absent"), FPackageName::DoesPackageExist(DeletedTarget));
        Test->TestTrue(TEXT("Other output stays saved"), FPackageName::DoesPackageExist(SurvivingTarget));
        Request.bRecheck = true;
        Id = Service->StartValidate(Request);
        Phase = 1;
        return true;
    }

public:
    FREChainTaskCommand(FAutomationTestBase* InTest, URE2UESubsystem* InService, const FREOperationRequest& InRequest)
        : Test(InTest), Service(InService), Request(InRequest), Id(Service->StartImport(Request)) {}

    bool Update() override
    {
        const FRETaskResult Task = Service->GetTask(Id);
        if (FPlatformTime::Seconds() > Deadline)
        {
            if (!ReadOnlyFilename.IsEmpty()) FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*ReadOnlyFilename, false);
            Service->CancelTask(Id);
            Test->AddError(TEXT("Real chain task timed out"));
            return true;
        }
        if (Task.State == ERETaskState::Preparing || Task.State == ERETaskState::Running) return false;
        if (!ReadOnlyFilename.IsEmpty())
        {
            Test->TestTrue(TEXT("Restore this test's blueprint file permissions"), FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*ReadOnlyFilename, false));
            ReadOnlyFilename.Empty();
        }
        if (!Test->TestEqual(TEXT("Queued chain task completes"), Task.State, ERETaskState::Completed) ||
            !Test->TestEqual(TEXT("One chain source has one result"), Task.Items.Num(), 1)) return true;
        const FREItemResult& Item = Task.Items[0];
        if (Phase == 3)
        {
            Test->TestEqual(TEXT("Repair cannot write a read-only surviving blueprint"), Item.Outcome, EREItemOutcome::Failed);
            Test->TestTrue(TEXT("Read-only repair is rejected during preflight"), Item.Issues.ContainsByPredicate([](const FREIssue& Issue)
            {
                return Issue.Code == TEXT("ReadOnlyTarget") && Issue.Stage == TEXT("Preflight");
            }));
            Test->TestFalse(TEXT("Rejected repair publishes no new physics asset"), FPackageName::DoesPackageExist(DeletedTarget));
            Test->TestNull(TEXT("Rejected repair creates no loaded physics object"), RE2UE::ExistingAsset(DeletedTarget));
            auto* Blueprint = Cast<UAnimBlueprint>(RE2UE::ExistingAsset(SurvivingTarget));
            if (!Test->TestNotNull(TEXT("Read-only blueprint survives"), Blueprint)) return true;
            TArray<UAnimGraphNode_RigidBody*> Nodes;
            FBlueprintEditorUtils::GetAllNodesOfClass(Blueprint, Nodes);
            if (!Test->TestEqual(TEXT("Rejected repair preserves graph structure"), Nodes.Num(), 1)) return true;
            Test->TestTrue(TEXT("Rejected repair leaves deleted physics reference unchanged"), Nodes[0]->Node.OverridePhysicsAsset == nullptr);
            Id = Service->StartImport(Request);
            Phase = 2;
            return false;
        }
        if (Phase == 1)
        {
            Test->TestEqual(TEXT("UE deletion does not invalidate source bytes"), Item.Outcome, EREItemOutcome::Validated);
            Test->TestTrue(TEXT("Validation identifies missing individual output"), Item.Issues.ContainsByPredicate([&](const FREIssue& Issue)
            {
                return Issue.Code == TEXT("MappingNeedsAttention") && Issue.Path == DeletedTarget;
            }));
            Test->TestFalse(TEXT("Validation does not report surviving output as missing"), Item.Issues.ContainsByPredicate([&](const FREIssue& Issue)
            {
                return Issue.Code == TEXT("MappingNeedsAttention") && Issue.Path == SurvivingTarget;
            }));
            const auto Details = Service->GetMappingDetails(Request.AssetKeys[0]);
            Test->TestTrue(TEXT("Missing output retains visible mapping"), Details.ContainsByPredicate([&](const FREImportMapping& Mapping)
            {
                return Mapping.Target == DeletedTarget && Mapping.State == EREMappingState::Missing;
            }));
            const auto* Kept = Details.FindByPredicate([&](const FREImportMapping& Mapping) { return Mapping.Target == SurvivingTarget; });
            if (!Test->TestNotNull(TEXT("Surviving output retains individual provenance"), Kept)) return true;
            FREImportSource OldSource = Kept->Source;
            OldSource.LibraryRevision = TEXT("chain-old-marker");
            if (!Test->TestTrue(TEXT("Serialize marker provenance"), FJsonObjectConverter::UStructToJsonObjectString(OldSource, KeptSourceJson))) return true;
            const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Mappings.ini");
            GConfig->SetString(*SurvivingTarget, TEXT("Source"), *KeptSourceJson, Config);
            GConfig->SetBool(*SurvivingTarget, TEXT("NeedsRecheck"), true, Config);
            if (RepairCycle == 0)
            {
                ReadOnlyFilename = FPackageName::LongPackageNameToFilename(SurvivingTarget, FPackageName::GetAssetPackageExtension());
                if (!Test->TestTrue(TEXT("Make only the test-created surviving blueprint read-only"), FPlatformFileManager::Get().GetPlatformFile().SetReadOnly(*ReadOnlyFilename, true)))
                {
                    ReadOnlyFilename.Empty();
                    return true;
                }
            }
            Id = Service->StartImport(Request);
            Phase = RepairCycle == 0 ? 3 : 2;
            return false;
        }
        if (!Test->TestEqual(TEXT("Chain task imports native outputs"), Item.Outcome, EREItemOutcome::Imported))
        {
            for (const auto& Issue : Item.Issues) Test->AddInfo(Issue.Code + TEXT(": ") + Issue.Message);
            return true;
        }
        if (!Test->TestEqual(TEXT("Task returns both chain outputs"), Item.Assets.Num(), 2)) return true;
        const auto Details = Service->GetMappingDetails(Request.AssetKeys[0]);
        if (!Test->TestEqual(TEXT("Both native outputs have individual mappings"), Details.Num(), 2)) return true;
        for (const auto& Mapping : Details)
        {
            Test->TestEqual(TEXT("Chain output mapping is valid"), Mapping.State, EREMappingState::Valid);
            Test->TestTrue(TEXT("Mapped output is returned by the task"), Item.Assets.Contains(Mapping.Target));
            UObject* Asset = RE2UE::ExistingAsset(Mapping.Target);
            if (!Test->TestNotNull(TEXT("Mapped native output loads"), Asset)) return true;
            Test->TestEqual(TEXT("Mapping records actual native class"), Mapping.ExpectedClass, Asset->GetClass()->GetPathName());
            Test->TestEqual(TEXT("Mapping captures source format version"), Mapping.Source.UsedVersions.FindRef(TEXT("CHAIN2_VERSION")), FString(TEXT("17")));
        }
        auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *Request.ChainTargetMesh);
        auto* Physics = Cast<UPhysicsAsset>(RE2UE::ExistingAsset(Item.Assets[0]));
        auto* Blueprint = Cast<UAnimBlueprint>(RE2UE::ExistingAsset(Item.Assets[1]));
        if (!CheckNativeChain(*Test, Mesh, Physics, Blueprint)) return true;
        if (Phase == 2)
        {
            Test->TestTrue(TEXT("Missing asset is repaired with current provenance"), Details.ContainsByPredicate([&](const FREImportMapping& Mapping)
            {
                return Mapping.Target == DeletedTarget && !Mapping.bNeedsRecheck && Mapping.Source.LibraryRevision == TEXT("chain-real-task");
            }));
            Test->TestTrue(TEXT("Surviving asset preserves original provenance and recheck marker"), Details.ContainsByPredicate([&](const FREImportMapping& Mapping)
            {
                return Mapping.Target == SurvivingTarget && Mapping.bNeedsRecheck && Mapping.Source.LibraryRevision == TEXT("chain-old-marker");
            }));
            FString CurrentJson;
            GConfig->GetString(*SurvivingTarget, TEXT("Source"), CurrentJson, FPaths::ProjectSavedDir() / TEXT("RE2UE/Mappings.ini"));
            Test->TestEqual(TEXT("Repair preserves entire surviving source record"), CurrentJson, KeptSourceJson);
            if (++RepairCycle == 2)
            {
                auto Report = MakeShared<FJsonObject>();
                Report->SetStringField(TEXT("target_folder"), Request.FlatTarget);
                Report->SetNumberField(TEXT("independent_mappings"), Details.Num());
                Report->SetNumberField(TEXT("missing_output_repairs"), RepairCycle);
                Report->SetStringField(TEXT("physics"), Physics->GetPathName());
                Report->SetStringField(TEXT("blueprint"), Blueprint->GetPathName());
                Test->TestTrue(TEXT("Save native task repair report"), SaveChainReport(TEXT("task-import.json"), Report));
                return true;
            }
        }
        return !DeleteOneOutput(Item);
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainTaskImportTest, "RE2UE.Chain.TaskImport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainTaskImportTest::RunTest(const FString&)
{
    const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
    if (!TestFalse(TEXT("Real source root configured"), Root.IsEmpty())) return false;
    FString Json;
    TSharedPtr<FJsonObject> Manifest;
    if (!TestTrue(TEXT("RealImport ran and saved its manifest"), FFileHelper::LoadFileToString(Json, *(ChainAcceptanceDirectory() / TEXT("real-import-manifest.json")))) ||
        !TestTrue(TEXT("Parse real chain manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest))) return false;
    const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
    const auto Fixture = Manifest->GetArrayField(TEXT("fixtures"))[0]->AsObject();
    auto Library = MakeShared<FREAssetLibrary>();
    Library->Id = TEXT("ChainTask_") + Token;
    Library->Game = TEXT("DD2");
    Library->Revision = TEXT("chain-real-task");
    Library->Versions.Add(TEXT("CHAIN2_VERSION"), TEXT("17"));
    auto Entry = MakeShared<FREAssetEntry>();
    Entry->Key = Library->Id + TEXT("_ch54");
    Entry->Path = Fixture->GetStringField(TEXT("logical_path"));
    Entry->Type = TEXT("chain2");
    Library->Entries.Add(Entry);
    Library->ByKey.Add(Entry->Key, Entry);
    FRESourceBinding Binding;
    Binding.Id = Binding.LibraryId = Library->Id;
    Binding.Game = Library->Game;
    Binding.Platform = TEXT("stm");
    Binding.Root = Root;
    Binding.ImportRoot = TEXT("/Game/RE2UEAcceptance/ChainTask_") + Token;
    FREOperationRequest Request;
    Request.LibraryId = Library->Id;
    Request.BindingId = Binding.Id;
    Request.AssetKeys = {Entry->Key};
    Request.Mode = EREImportMode::Flat;
    Request.FlatTarget = Binding.ImportRoot;
    Request.ChainTargetMesh = Fixture->GetStringField(TEXT("mesh"));
    if (!TestNotNull(TEXT("Task uses actual imported skeletal mesh"), LoadObject<USkeletalMesh>(nullptr, *Request.ChainTargetMesh))) return false;
    auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
    Service->RegisterLibrary(Library);
    FString Error;
    if (!TestTrue(TEXT("Register real chain source binding"), Service->SetBinding(Binding, Error)))
    {
        AddError(Error);
        return false;
    }
    AddInfo(TEXT("Queued chain artifacts: ") + Request.FlatTarget);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FREChainTaskCommand>(this, Service, Request));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainRuntimeTest, "RE2UE.Chain.Runtime.RealPostProcess",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainRuntimeTest::RunTest(const FString&)
{
    FString Json;
    TSharedPtr<FJsonObject> Manifest;
    if (!TestTrue(TEXT("Read real chain import manifest"), FFileHelper::LoadFileToString(Json, *(ChainAcceptanceDirectory() / TEXT("real-import-manifest.json")))) ||
        !TestTrue(TEXT("Parse real chain import manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest))) return false;
    const auto Fixture = Manifest->GetArrayField(TEXT("fixtures"))[0]->AsObject();
    auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *Fixture->GetStringField(TEXT("mesh")));
    auto* Blueprint = LoadObject<UAnimBlueprint>(nullptr, *Fixture->GetStringField(TEXT("blueprint")));
    auto* Physics = LoadObject<UPhysicsAsset>(nullptr, *Fixture->GetStringField(TEXT("physics")));
    if (!TestNotNull(TEXT("Load actual source skeletal mesh"), Mesh) ||
        !CheckNativeChain(*this, Mesh, Physics, Blueprint)) return false;
    bool bTranslateComponent = false;
    Fixture->TryGetBoolField(TEXT("translate_component"), bTranslateComponent);
    TArray<UAnimGraphNode_RigidBody*> RigidNodes;
    FBlueprintEditorUtils::GetAllNodesOfClass(Blueprint, RigidNodes);
    if (bTranslateComponent && !TestTrue(TEXT("Moving-component fixture uses the imported world-space simulation"),
        RigidNodes[0]->Node.SimulationSpace == ESimulationSpace::WorldSpace)) return false;
    FAssetCompilingManager::Get().FinishAllCompilation();
    UPhysicsAsset* OriginalPhysics = Mesh->GetPhysicsAsset();
    const auto OriginalPostProcess = Mesh->GetPostProcessAnimBlueprint();
    const UWorld::InitializationValues Values = UWorld::InitializationValues()
        .AllowAudioPlayback(false).RequiresHitProxies(false).CreateNavigation(false).CreateAISystem(false).CreateFXSystem(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::EditorPreview, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
    if (!TestNotNull(TEXT("Create isolated preview world for native graph playback"), World)) return false;
    ON_SCOPE_EXIT { World->DestroyWorld(false); };
    FActorSpawnParameters Spawn;
    Spawn.ObjectFlags |= RF_Transient;
    auto* SimulatedActor = World->SpawnActor<ASkeletalMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    auto* ControlActor = World->SpawnActor<ASkeletalMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
    if (!TestNotNull(TEXT("Spawn isolated simulated character"), SimulatedActor) ||
        !TestNotNull(TEXT("Spawn identical reference-pose control"), ControlActor)) return false;
    USkeletalMeshComponent* Simulated = SimulatedActor->GetSkeletalMeshComponent();
    USkeletalMeshComponent* Control = ControlActor->GetSkeletalMeshComponent();
    for (USkeletalMeshComponent* Component : {Simulated, Control})
    {
        Component->SetSkeletalMeshAsset(Mesh);
        Component->SetForcedLOD(1);
        Component->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        Component->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        Component->bEnableUpdateRateOptimizations = false;
    }
    // Mesh imports can already have the source chain assigned. Standalone chain imports need a component override.
    if (Mesh->GetPostProcessAnimBlueprint() != Blueprint->GeneratedClass.Get())
        Simulated->SetOverridePostProcessAnimBP(Blueprint->GeneratedClass.Get());
    Control->SetDisablePostProcessBlueprint(true);
    if (!TestNotNull(TEXT("Generated post-process AnimInstance is running"), Simulated->GetPostProcessInstance())) return false;
    TestEqual(TEXT("Component instantiates the imported generated class"), Simulated->GetPostProcessInstance()->GetClass(), Blueprint->GeneratedClass.Get());
    TestTrue(TEXT("Control component does not evaluate post-process physics"), Control->GetDisablePostProcessBlueprint());
    TArray<FTransform> FirstPose, ControlFirstPose;
    TSet<int32> SimulatedBones, AnchorBones;
    int32 GravityEnabledBodies = 0;
    for (const USkeletalBodySetup* Body : Physics->SkeletalBodySetups)
    {
        const int32 Bone = Mesh->GetRefSkeleton().FindBoneIndex(Body->BoneName);
        if (Body->PhysicsType == PhysType_Simulated)
        {
            SimulatedBones.Add(Bone);
            GravityEnabledBodies += Body->DefaultInstance.bEnableGravity ? 1 : 0;
        }
        else AnchorBones.Add(Bone);
    }
    if (!TestFalse(TEXT("Real fixture has native simulated bones"), SimulatedBones.IsEmpty())) return false;
    TArray<TPair<int32, int32>> ConstraintBones;
    for (const UPhysicsConstraintTemplate* Constraint : Physics->ConstraintSetup)
    {
        const FConstraintInstance& Joint = Constraint->DefaultInstance;
        const int32 Child = Mesh->GetRefSkeleton().FindBoneIndex(Joint.ConstraintBone1);
        const int32 Parent = Mesh->GetRefSkeleton().FindBoneIndex(Joint.ConstraintBone2);
        if (!TestTrue(TEXT("Each runtime constraint connects two real mesh bones"), Child != INDEX_NONE && Parent != INDEX_NONE)) return false;
        ConstraintBones.Emplace(Child, Parent);
    }
    TArray<double> MaxSegmentErrors;
    MaxSegmentErrors.SetNumZeroed(ConstraintBones.Num());
    double MaxSimulatedTranslation = 0, MaxSimulatedRotation = 0, MaxControlTranslation = 0, MaxControlRotation = 0;
    double MaxAnchorDrift = 0, MaxSegmentLengthError = 0;
    TArray<TSharedPtr<FJsonValue>> Samples;
    constexpr int32 FrameCount = 120;
    constexpr float DeltaSeconds = 1.f / 60.f;
    for (int32 Frame = 0; Frame <= FrameCount; ++Frame)
    {
        // A zero-gravity source can remain at rest indefinitely. Apply an explicit
        // fixture motion to both actors, without changing source gravity or the ABP.
        // One 5 cm radius XY circle over the first second, then one second at rest.
        FVector ComponentTranslation = FVector::ZeroVector;
        if (bTranslateComponent && Frame <= 60)
        {
            const double Phase = 2.0 * PI * double(Frame) / 60.0;
            ComponentTranslation = FVector(5.0 * FMath::Sin(Phase), 5.0 * (1.0 - FMath::Cos(Phase)), 0.0);
        }
        SimulatedActor->SetActorLocation(ComponentTranslation, false, nullptr, ETeleportType::None);
        ControlActor->SetActorLocation(ComponentTranslation, false, nullptr, ETeleportType::None);
        for (USkeletalMeshComponent* Component : {Simulated, Control})
        {
            Component->TickAnimation(Frame == 0 ? 0.f : DeltaSeconds, false);
            Component->RefreshBoneTransforms();
        }
        const auto& Pose = Simulated->GetComponentSpaceTransforms();
        const auto& ControlPose = Control->GetComponentSpaceTransforms();
        if (Frame == 0)
        {
            FirstPose = Pose;
            ControlFirstPose = ControlPose;
            if (!TestEqual(TEXT("Runtime graph evaluates every real skeleton bone"), Pose.Num(), Mesh->GetRefSkeleton().GetNum()) ||
                !TestEqual(TEXT("Control evaluates the same complete skeleton"), ControlPose.Num(), Pose.Num())) return false;
        }
        bool bFinite = true;
        for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
        {
            bFinite &= !Pose[Bone].ContainsNaN() && !ControlPose[Bone].ContainsNaN();
            MaxControlTranslation = FMath::Max(MaxControlTranslation, FVector::Distance(ControlFirstPose[Bone].GetTranslation(), ControlPose[Bone].GetTranslation()));
            MaxControlRotation = FMath::Max(MaxControlRotation, ControlFirstPose[Bone].GetRotation().AngularDistance(ControlPose[Bone].GetRotation()));
            if (SimulatedBones.Contains(Bone))
            {
                MaxSimulatedTranslation = FMath::Max(MaxSimulatedTranslation, FVector::Distance(FirstPose[Bone].GetTranslation(), Pose[Bone].GetTranslation()));
                MaxSimulatedRotation = FMath::Max(MaxSimulatedRotation, FirstPose[Bone].GetRotation().AngularDistance(Pose[Bone].GetRotation()));
            }
            if (AnchorBones.Contains(Bone))
                MaxAnchorDrift = FMath::Max(MaxAnchorDrift, FVector::Distance(FirstPose[Bone].GetTranslation(), Pose[Bone].GetTranslation()));
        }
        if (!TestTrue(TEXT("Every evaluated runtime transform is finite"), bFinite)) return false;
        // Measure resulting bone geometry independently of how the builder authored joint frames.
        for (int32 Index = 0; Index < ConstraintBones.Num(); ++Index)
        {
            const auto& Bones = ConstraintBones[Index];
            const double ReferenceLength = FVector::Distance(FirstPose[Bones.Key].GetTranslation(), FirstPose[Bones.Value].GetTranslation());
            const double CurrentLength = FVector::Distance(Pose[Bones.Key].GetTranslation(), Pose[Bones.Value].GetTranslation());
            const double Error = FMath::Abs(CurrentLength - ReferenceLength);
            MaxSegmentErrors[Index] = FMath::Max(MaxSegmentErrors[Index], Error);
            MaxSegmentLengthError = FMath::Max(MaxSegmentLengthError, Error);
        }
        if (Frame == 0 || Frame == 1 || Frame == 15 || Frame == 60 || Frame == FrameCount)
        {
            auto Sample = MakeShared<FJsonObject>();
            Sample->SetNumberField(TEXT("frame"), Frame);
            Sample->SetNumberField(TEXT("seconds"), Frame * DeltaSeconds);
            Sample->SetStringField(TEXT("component_world_translation_cm"), ComponentTranslation.ToString());
            TArray<TSharedPtr<FJsonValue>> Bones;
            for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
            {
                auto BoneValue = MakeShared<FJsonObject>();
                BoneValue->SetStringField(TEXT("name"), Mesh->GetRefSkeleton().GetBoneName(Bone).ToString());
                BoneValue->SetBoolField(TEXT("simulated"), SimulatedBones.Contains(Bone));
                const FVector Position = Pose[Bone].GetTranslation(), Scale = Pose[Bone].GetScale3D();
                const FQuat Rotation = Pose[Bone].GetRotation();
                TArray<TSharedPtr<FJsonValue>> Components;
                for (double Value : {Position.X, Position.Y, Position.Z, Rotation.X, Rotation.Y, Rotation.Z, Rotation.W, Scale.X, Scale.Y, Scale.Z})
                    Components.Add(MakeShared<FJsonValueNumber>(Value));
                BoneValue->SetArrayField(TEXT("component_space_trs"), Components);
                Bones.Add(MakeShared<FJsonValueObject>(BoneValue));
            }
            Sample->SetArrayField(TEXT("bones"), Bones);
            Samples.Add(MakeShared<FJsonValueObject>(Sample));
        }
    }
    TestTrue(TEXT("Native post-process changes real simulated bone poses over time"), MaxSimulatedTranslation > 0.01 || MaxSimulatedRotation > 0.001);
    TestTrue(TEXT("Identical input without post-process stays still"), MaxControlTranslation < 0.0001 && MaxControlRotation < 0.0001);
    TestTrue(TEXT("Kinematic anchor drift stays below the 1 cm acceptance limit across all 120 steps"), MaxAnchorDrift < 1.0);
    TestTrue(TEXT("Every constrained bone segment stays within 1 cm of its reference length across all 120 steps"), MaxSegmentLengthError < 1.0);
    TestTrue(TEXT("Runtime experiment leaves mesh physics assignment untouched"), Mesh->GetPhysicsAsset() == OriginalPhysics);
    TestTrue(TEXT("Runtime experiment leaves mesh post-process assignment untouched"), Mesh->GetPostProcessAnimBlueprint() == OriginalPostProcess);
    auto Report = MakeShared<FJsonObject>();
    Report->SetStringField(TEXT("mesh"), Mesh->GetPathName());
    Report->SetStringField(TEXT("blueprint"), Blueprint->GetPathName());
    Report->SetStringField(TEXT("physics"), Physics->GetPathName());
    Report->SetNumberField(TEXT("simulation_steps"), FrameCount);
    Report->SetNumberField(TEXT("fixed_delta_seconds"), DeltaSeconds);
    Report->SetNumberField(TEXT("simulated_bones"), SimulatedBones.Num());
    Report->SetStringField(TEXT("stimulus"), bTranslateComponent ? TEXT("Both components: 5 cm radius XY circle during frames 0-60, then stationary through frame 120") : TEXT("Stationary reference pose"));
    Report->SetStringField(TEXT("measurement_space"), TEXT("Component space; common actor motion is excluded from movement/control/anchor metrics"));
    Report->SetNumberField(TEXT("gravity_enabled_simulated_bodies"), GravityEnabledBodies);
    Report->SetStringField(TEXT("source_gravity_metadata"), Physics->GetOutermost()->GetMetaData().GetValue(Physics, TEXT("RE2UE.Chain.Gravity")));
    Report->SetBoolField(TEXT("blueprint_overrides_gravity"), RigidNodes[0]->Node.bOverrideWorldGravity);
    Report->SetStringField(TEXT("blueprint_gravity_cm_s2"), RigidNodes[0]->Node.OverrideWorldGravity.ToString());
    Report->SetNumberField(TEXT("max_simulated_translation_cm"), MaxSimulatedTranslation);
    Report->SetNumberField(TEXT("max_simulated_rotation_rad"), MaxSimulatedRotation);
    Report->SetNumberField(TEXT("max_control_translation_cm"), MaxControlTranslation);
    Report->SetNumberField(TEXT("max_control_rotation_rad"), MaxControlRotation);
    Report->SetNumberField(TEXT("stability_acceptance_limit_cm"), 1.0);
    Report->SetNumberField(TEXT("kinematic_anchors"), AnchorBones.Num());
    Report->SetNumberField(TEXT("max_anchor_drift_cm"), MaxAnchorDrift);
    Report->SetNumberField(TEXT("max_segment_length_error_cm"), MaxSegmentLengthError);
    TArray<TSharedPtr<FJsonValue>> Segments;
    for (int32 Index = 0; Index < ConstraintBones.Num(); ++Index)
    {
        const auto& Bones = ConstraintBones[Index];
        auto Segment = MakeShared<FJsonObject>();
        Segment->SetStringField(TEXT("child"), Mesh->GetRefSkeleton().GetBoneName(Bones.Key).ToString());
        Segment->SetStringField(TEXT("parent"), Mesh->GetRefSkeleton().GetBoneName(Bones.Value).ToString());
        Segment->SetNumberField(TEXT("reference_length_cm"), FVector::Distance(FirstPose[Bones.Key].GetTranslation(), FirstPose[Bones.Value].GetTranslation()));
        Segment->SetNumberField(TEXT("maximum_length_error_cm"), MaxSegmentErrors[Index]);
        Segments.Add(MakeShared<FJsonValueObject>(Segment));
    }
    Report->SetArrayField(TEXT("constrained_segments"), Segments);
    Report->SetArrayField(TEXT("pose_samples"), Samples);
    TestTrue(TEXT("Save actual post-process pose evidence"), SaveChainReport(TEXT("runtime-postprocess.json"), Report));
    AddInfo(FString::Printf(TEXT("Real post-process: %d frames, %d simulated bones, movement %.6f cm / %.6f rad; control %.6f cm / %.6f rad"),
        FrameCount, SimulatedBones.Num(), MaxSimulatedTranslation, MaxSimulatedRotation, MaxControlTranslation, MaxControlRotation));
    AddInfo(FString::Printf(TEXT("All-frame stability: %d kinematic anchors drift %.6f cm; %d constrained segments have maximum length error %.6f cm (acceptance limit 1 cm)"),
        AnchorBones.Num(), MaxAnchorDrift, ConstraintBones.Num(), MaxSegmentLengthError));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9PhysicsServiceTest, "RE2UE.RE9.Physics.Validate",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9PhysicsServiceTest::RunTest(const FString&)
{
    const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SOURCE"));
    auto Library = MakeShared<FREAssetLibrary>();
    const FString Package = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_RE9_PHYSICS_LIBRARY"));
    FString Error;
    if (!Library->Load(Package, TEXT("RE9PhysicsAcceptance"), Error)) { AddError(Error); return false; }
    const FString Native = Source / TEXT("natives/stm");
    FREOperationRequest Request;
    Request.BindingId = Request.LibraryId = Library->Id;
    Request.ImportRoot = TEXT("/Game/RE9Acceptance");
    Request.bRecheck = true;
    TMap<FString, FString> Keys;
    for (const auto& Entry : Library->Entries)
    {
        if (Entry->Type != TEXT("chain") && Entry->Type != TEXT("chain2") && Entry->Type != TEXT("strands")) continue;
        FString Version;
        if (!Library->ResolveVersion(*Entry, Version, Error)) { AddError(Error); return false; }
        if (!IFileManager::Get().FileExists(*(Native / (Entry->Path + TEXT(".") + Version)))) continue;
        Request.AssetKeys.Add(Entry->Key);
        Keys.Add(Entry->Path, Entry->Key);
    }
    if (!TestEqual(TEXT("Retail chain and strand paths"), Request.AssetKeys.Num(), 191)) return false;
    auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
    Service->RegisterLibrary(Library);
    auto* Config = GConfig->FindConfigFile(FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Bindings.ini"));
    if (!TestNotNull(TEXT("Machine binding configuration"), Config)) return false;
    auto Binding = MakeShared<FJsonObject>();
    Binding->SetStringField(TEXT("libraryId"), Library->Id);
    Binding->SetStringField(TEXT("game"), Library->Game);
    Binding->SetStringField(TEXT("platform"), TEXT("stm"));
    Binding->SetStringField(TEXT("root"), Source);
    FString Json;
    FJsonSerializer::Serialize(Binding, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
    Config->SetString(*Library->Id, TEXT("Binding"), *Json);
    FString FixtureJson;
    TSharedPtr<FJsonObject> Manifest;
    if (!TestTrue(TEXT("Real import targets"), FFileHelper::LoadFileToString(FixtureJson, *(ChainAcceptanceDirectory() / TEXT("real-import-manifest.json"))) &&
        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FixtureJson), Manifest))) return false;
    TArray<FREOperationRequest> Imports;
    for (const auto& Value : Manifest->GetArrayField(TEXT("fixtures")))
    {
        const auto Fixture = Value->AsObject();
        auto& Job = Imports.Add_GetRef(Request);
        Job.ImportRoot /= TEXT("Physics/Public");
        Job.AssetKeys = {Keys.FindChecked(Fixture->GetStringField(TEXT("logical_path")))};
        Job.ChainTargetMesh = Fixture->GetStringField(TEXT("mesh"));
        Job.bReplaceExisting = true;
    }
    auto& Hair = Imports.Add_GetRef(Request);
    Hair.ImportRoot /= TEXT("Groom/Public");
    Hair.AssetKeys = {Keys.FindChecked(TEXT("character/ch/ch01/0100/21/00/ch0100_21_00_strand_hair.strands"))};
    Hair.bReplaceExisting = true;
    const FString EmptyChain = Keys.FindChecked(TEXT("character/ch/ch86/8620/00/00/ch8620_00_00.chain2"));
    FString Task = Service->StartValidate(Request);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>(
        [this, Service, Task, Config, Id = Library->Id, Imports = MoveTemp(Imports), EmptyChain, Index = int32(INDEX_NONE)]() mutable
    {
        const auto* Result = Service->FindTask(Task);
        if (Result && (Result->State == ERETaskState::Preparing || Result->State == ERETaskState::Running)) return false;
        if (!TestNotNull(TEXT("Public physics task"), Result)) { Config->Remove(*Id); return true; }
        const bool bValidate = Index == INDEX_NONE;
        TestEqual(Result->Message, Result->Items.Num(), bValidate ? 191 : 1);
        for (const auto& Item : Result->Items)
        {
            if (Item.Key == EmptyChain)
            {
                // The retail file has a setting but no groups.
                TestEqual(Item.Key, Item.Outcome, EREItemOutcome::Failed);
                TestTrue(TEXT("Empty chain reports missing groups"), Item.Issues.ContainsByPredicate(
                    [](const FREIssue& Issue) { return Issue.Code == TEXT("NoChainGroups"); }));
                continue;
            }
            if (!TestEqual(Item.Key, Item.Outcome, bValidate ? EREItemOutcome::Validated : EREItemOutcome::Imported))
                for (const auto& Detail : Item.Issues) AddError(Detail.Code + TEXT(" ") + Detail.Message);
            if (!bValidate) TestFalse(Item.Key + TEXT(" produced native assets"), Item.Assets.IsEmpty());
        }
        if (++Index < Imports.Num())
        {
            Task = Service->StartImport(Imports[Index]);
            return false;
        }
        Config->Remove(*Id);
        return true;
    }));
    return true;
}
