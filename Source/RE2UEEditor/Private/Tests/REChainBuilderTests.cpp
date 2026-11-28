#include "Import/REChainBuilder.h"
#include "Formats/REChainReader.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimInstance.h"
#include "Animation/Skeleton.h"
#include "AnimGraphNode_RigidBody.h"
#include "AnimGraphNode_LinkedInputPose.h"
#include "Engine/SkeletalMesh.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/AutomationTest.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "Physics/ImmediatePhysics/ImmediatePhysicsActorHandle.h"
#include "Physics/ImmediatePhysics/ImmediatePhysicsAdapters.h"
#include "Physics/ImmediatePhysics/ImmediatePhysicsJointHandle.h"
#include "Physics/ImmediatePhysics/ImmediatePhysicsSimulation.h"
#include "ReferenceSkeleton.h"
#include "UObject/Package.h"
#include "UObject/MetaData.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
USkeletalMesh* ChainMeshFixture()
{
    USkeleton* Skeleton = NewObject<USkeleton>();
    USkeletalMesh* Mesh = NewObject<USkeletalMesh>();
    {
        FReferenceSkeletonModifier Modifier(Mesh->GetRefSkeleton(), Skeleton);
        Modifier.Add(FMeshBoneInfo(TEXT("root"), TEXT("root"), INDEX_NONE), FTransform::Identity);
        Modifier.Add(FMeshBoneInfo(TEXT("chain_a"), TEXT("chain_a"), 0), FTransform(FVector(0, 0, 50)));
        Modifier.Add(FMeshBoneInfo(TEXT("chain_b"), TEXT("chain_b"), 1), FTransform(FVector(0, 20, 0)));
    }
    Mesh->SetSkeleton(Skeleton);
    check(Skeleton->MergeAllBonesToBoneTree(Mesh, false));
    return Mesh;
}

FREChainFile ChainFixture()
{
    FREChainFile Chain;
    Chain.Version = 54;
    Chain.SourceMetadataJson = TEXT("{\"fixture\":true}");
    FREChainGroup& Group = Chain.Groups.AddDefaulted_GetRef();
    Group.Index = 0;
    Group.TerminateBoneHash = RE2UE::HashChainBoneName(TEXT("chain_b"));
    Group.ExtraNodeLocalPosition = FVector3f(0, 0, 0.2f);
    Group.Nodes.SetNum(2);
    for (FREChainNode& Node : Group.Nodes)
    {
        Node.CollisionRadius = 0.025f;
        Node.AngleLimitRad = UE_PI / 4;
        Node.AngleMode = 1;
        Node.CollisionShape = 1;
        // The reflected source +Y rotation turns the cone axis from UE +X to -Y.
        Node.AngleLimitDirection = FQuat4f(FVector3f(0, 1, 0), UE_PI / 2);
    }
    FREChainCollision& Collision = Chain.Collisions.AddDefaulted_GetRef();
    Collision.Shape = 1;
    Collision.JointHash = RE2UE::HashChainBoneName(TEXT("root"));
    Collision.Position = FVector3f(1, 2, 3);
    Collision.Radius = 0.1f;
    return Chain;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainBindingTest, "RE2UE.Chain.Builder.PartialBinding",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainBindingTest::RunTest(const FString&)
{
    USkeletalMesh* Mesh = ChainMeshFixture();
    FREChainFile Chain = ChainFixture();
    FREChainGroup Missing = Chain.Groups[0];
    Missing.Index = 1;
    Missing.TerminateBoneHash = RE2UE::HashChainBoneName(TEXT("not_in_mesh"));
    Chain.Groups.Add(Missing);
    FString Error;
    TArray<FString> Warnings;
    TestTrue(TEXT("An independent missing group retains usable groups"), RE2UE::CheckChainMesh(Chain, Mesh, Error, Warnings));
    TestTrue(TEXT("Missing group is reported"), Warnings.ContainsByPredicate([](const FString& W) { return W.Contains(TEXT("Group 1")); }));
    FREChainFile PreviewSource = Chain;
    FREChainGroup Overlap = PreviewSource.Groups[0];
    Overlap.Index = 2;
    PreviewSource.Groups.Add(Overlap);
    PreviewSource.Groups[1].TerminateBoneName = TEXT("MissingTail");
    TMap<int32, FText> Problems;
    RE2UE::PreviewChainGroups(PreviewSource, Mesh, {}, Problems);
    TestFalse(TEXT("Valid group previews as compatible"), Problems.Contains(0));
    TestTrue(TEXT("Missing bone preview identifies the source bone"), Problems.FindRef(1).ToString().Contains(TEXT("MissingTail")));
    TestTrue(TEXT("Shared simulated bones reject the later group"), Problems.Contains(2));
    RE2UE::PreviewChainGroups(PreviewSource, Mesh, {0}, Problems);
    TestFalse(TEXT("Excluding an earlier group releases its bones"), Problems.Contains(2));
    Chain.Groups.RemoveAt(0);
    TestFalse(TEXT("No matching group rejects the target"), RE2UE::CheckChainMesh(Chain, Mesh, Error, Warnings));
    Chain = ChainFixture();
    for (FREChainNode& Node : Chain.Groups[0].Nodes) Node.JointHash = 2180083513u;
    TestTrue(TEXT("Real DD2 chain2 None-like joint hash is not the node identity"), RE2UE::CheckChainMesh(Chain, Mesh, Error, Warnings));
    Chain.Groups[0].Nodes[0].JointHash = RE2UE::HashChainBoneName(TEXT("some_auxiliary_joint"));
    Warnings.Reset();
    TestTrue(TEXT("Auxiliary joint reference does not override terminal ancestry binding"), RE2UE::CheckChainMesh(Chain, Mesh, Error, Warnings));
    TestTrue(TEXT("Unsupported auxiliary joint behavior is explicit"), Warnings.ContainsByPredicate([](const FString& W) { return W.Contains(TEXT("non-default chain2 joint")); }));
    Chain.Groups[0].Nodes.SetNum(5);
    TestFalse(TEXT("Terminal match cannot hide a too-short ancestor path"), RE2UE::CheckChainMesh(Chain, Mesh, Error, Warnings));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainPhysicsTest, "RE2UE.Chain.Builder.PhysicsGeometry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainPhysicsTest::RunTest(const FString&)
{
    USkeletalMesh* Mesh = ChainMeshFixture();
    FREChainFile Chain = ChainFixture();
    UPhysicsAsset* Asset = NewObject<UPhysicsAsset>();
    FString Error;
    TArray<FString> Warnings;
    if (!TestTrue(TEXT("Build native physics asset"), RE2UE::BuildChainPhysics(Asset, Mesh, Chain, TEXT("Fixture.chain.54"), Error, Warnings)))
    {
        AddError(Error);
        return false;
    }
    TestEqual(TEXT("One parent anchor and two simulated nodes"), Asset->SkeletalBodySetups.Num(), 3);
    TestEqual(TEXT("Both group nodes get a constraint"), Asset->ConstraintSetup.Num(), 2);
    const USkeletalBodySetup* Root = Asset->SkeletalBodySetups[Asset->FindBodyIndex(TEXT("root"))];
    TestTrue(TEXT("Parent remains animated"), Root->PhysicsType == PhysType_Kinematic);
    TestTrue(TEXT("Source collision offset converts all axes and metres"), Root->AggGeom.SphereElems.Last().Center.Equals(FVector(100, 300, 200)));
    TestEqual(TEXT("Source collision radius converts to centimetres"), Root->AggGeom.SphereElems.Last().Radius, 10.f);
    const USkeletalBodySetup* First = Asset->SkeletalBodySetups[Asset->FindBodyIndex(TEXT("chain_a"))];
    TestTrue(TEXT("Root chain bone itself simulates"), First->PhysicsType == PhysType_Simulated);
    TestTrue(TEXT("Segment uses target ref-pose geometry"), First->AggGeom.SphylElems[0].Center.Equals(FVector(0, 10, 0)));
    TestTrue(TEXT("Angular limit radians become degrees"), FMath::IsNearlyEqual(Asset->ConstraintSetup[0]->DefaultInstance.GetAngularSwing1Limit(), 45.f));
    const FTransform Frame = Asset->ConstraintSetup[0]->DefaultInstance.GetRefFrame(EConstraintFrame::Frame1);
    TestTrue(TEXT("Swing frame follows the converted source angle direction"), Frame.GetUnitAxis(EAxis::X).Equals(-FVector::YAxisVector, .0001));
    TestTrue(TEXT("Original mesh physics assignment stays unchanged"), Mesh->GetPhysicsAsset() == nullptr);
    TestEqual(TEXT("Lossless source metadata retained"), Asset->GetOutermost()->GetMetaData().GetValue(Asset, TEXT("RE2UE.Chain.SourceData")), Chain.SourceMetadataJson);
    TestTrue(TEXT("Rebuild succeeds"), RE2UE::BuildChainPhysics(Asset, Mesh, Chain, TEXT("Fixture.chain.54"), Error, Warnings));
    TestEqual(TEXT("Rebuild replaces bodies"), Asset->SkeletalBodySetups.Num(), 3);
    TestEqual(TEXT("Rebuild replaces constraints"), Asset->ConstraintSetup.Num(), 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainAnimationTest, "RE2UE.Chain.Builder.AnimationGraph",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainAnimationTest::RunTest(const FString&)
{
    USkeletalMesh* Mesh = ChainMeshFixture();
    UPhysicsAsset* Physics = NewObject<UPhysicsAsset>();
    // Blueprint compilation collects garbage; these transient fixtures have no asset-package roots.
    TStrongObjectPtr<USkeletalMesh> KeepMesh(Mesh);
    TStrongObjectPtr<UPhysicsAsset> KeepPhysics(Physics);
    FString Error;
    TArray<FString> Warnings;
    FREChainFile Chain = ChainFixture();
    FREChainSettings& Settings = Chain.Settings.AddDefaulted_GetRef();
    Settings.Gravity = FVector3f(1, -2, 3);
    Chain.Groups[0].Nodes[0].GravityCoefficient = 0;
    Chain.Groups[0].Nodes[1].GravityCoefficient = 1;
    if (!TestTrue(TEXT("Build graph physics input"), RE2UE::BuildChainPhysics(Physics, Mesh, Chain, TEXT("Fixture.chain.54"), Error, Warnings))) return false;
    TestFalse(TEXT("Source zero-gravity node disables native gravity"), Physics->SkeletalBodySetups[Physics->FindBodyIndex(TEXT("chain_a"))]->DefaultInstance.bEnableGravity);
    UAnimBlueprint* Blueprint = CastChecked<UAnimBlueprint>(FKismetEditorUtilities::CreateBlueprint(
        UAnimInstance::StaticClass(), GetTransientPackage(), MakeUniqueObjectName(GetTransientPackage(), UAnimBlueprint::StaticClass(), TEXT("ABP_ChainFixture")),
        BPTYPE_Normal, UAnimBlueprint::StaticClass(), UAnimBlueprintGeneratedClass::StaticClass()));
    if (!TestTrue(TEXT("Native post-process graph compiles"), RE2UE::BuildChainAnimation(Blueprint, Mesh, Physics, Error)))
    {
        AddError(Error);
        return false;
    }
    TArray<UAnimGraphNode_RigidBody*> RigidBodies;
    FBlueprintEditorUtils::GetAllNodesOfClass(Blueprint, RigidBodies);
    TestEqual(TEXT("One native simulation node"), RigidBodies.Num(), 1);
    if (RigidBodies.Num() == 1)
    {
        TestTrue(TEXT("Physics asset is explicit"), RigidBodies[0]->Node.OverridePhysicsAsset == Physics);
        TestTrue(TEXT("Common source gravity overrides world gravity"), RigidBodies[0]->Node.bOverrideWorldGravity);
        TestTrue(TEXT("Gravity axes and m/s2 convert to cm/s2"), RigidBodies[0]->Node.OverrideWorldGravity.Equals(FVector(100, 300, -200)));
    }
    TArray<UAnimGraphNode_LinkedInputPose*> Inputs;
    FBlueprintEditorUtils::GetAllNodesOfClass(Blueprint, Inputs);
    TestEqual(TEXT("Post-process consumes incoming animation"), Inputs.Num(), 1);
    TestTrue(TEXT("Has compiled animation class"), Blueprint->GeneratedClass->IsChildOf(UAnimInstance::StaticClass()));
    TestTrue(TEXT("Mesh post-process assignment is unchanged"), Mesh->GetPostProcessAnimBlueprint() == nullptr);
    FREChainImportSettings Options;
    Options.SimulationSpace = EREChainSimulationSpace::BaseBoneSpace;
    Options.BaseBone = TEXT("chain_a");
    Options.bOverrideWorldGravity = false;
    Options.bEnableWorldGeometry = true;
    TestTrue(TEXT("Reimport compiles"), RE2UE::BuildChainAnimation(Blueprint, Mesh, Physics, Error, Options));
    RigidBodies.Reset();
    FBlueprintEditorUtils::GetAllNodesOfClass(Blueprint, RigidBodies);
    TestEqual(TEXT("Reimport does not append graph nodes"), RigidBodies.Num(), 1);
    if (RigidBodies.Num() == 1)
    {
        TestEqual(TEXT("Base bone simulation space"), RigidBodies[0]->Node.SimulationSpace, ESimulationSpace::BaseBoneSpace);
        TestEqual(TEXT("Selected simulation bone"), RigidBodies[0]->Node.BaseBoneRef.BoneName, Options.BaseBone);
        TestFalse(TEXT("Use UE world gravity when override is disabled"), bool(RigidBodies[0]->Node.bOverrideWorldGravity));
        TestTrue(TEXT("World geometry enabled"), bool(RigidBodies[0]->Node.bEnableWorldGeometry));
        RigidBodies[0]->Node.OverridePhysicsAsset = nullptr;
        RigidBodies[0]->Node.ExternalForce = FVector(12, 34, 56);
        TestTrue(TEXT("Repair deleted companion physics reference"), RE2UE::RepairChainAnimationPhysics(Blueprint, Physics, Error));
        TestTrue(TEXT("Repair preserves user node settings"), RigidBodies[0]->Node.ExternalForce.Equals(FVector(12, 34, 56)));
        TestTrue(TEXT("Repair reconnects companion physics"), RigidBodies[0]->Node.OverridePhysicsAsset == Physics);
    }
    Chain.Settings[0].Gravity = FVector3f::ZeroVector;
    TestTrue(TEXT("Rebuild all-zero source gravity"), RE2UE::BuildChainPhysics(Physics, Mesh, Chain, TEXT("Fixture.chain.54"), Error, Warnings));
    TestTrue(TEXT("Rebuild zero-gravity graph"), RE2UE::BuildChainAnimation(Blueprint, Mesh, Physics, Error));
    RigidBodies.Reset();
    FBlueprintEditorUtils::GetAllNodesOfClass(Blueprint, RigidBodies);
    if (RigidBodies.Num() == 1)
        TestTrue(TEXT("Zero-gravity source cannot fall back to world gravity"), RigidBodies[0]->Node.bOverrideWorldGravity && RigidBodies[0]->Node.OverrideWorldGravity.IsZero());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainSimulationTest, "RE2UE.Chain.Builder.NativeSimulation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainSimulationTest::RunTest(const FString&)
{
    USkeletalMesh* Mesh = ChainMeshFixture();
    UPhysicsAsset* Physics = NewObject<UPhysicsAsset>();
    FString Error;
    TArray<FString> Warnings;
    if (!TestTrue(TEXT("Build native simulation input"), RE2UE::BuildChainPhysics(Physics, Mesh, ChainFixture(), TEXT("Fixture.chain.54"), Error, Warnings))) return false;
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    TArray<FTransform> RefPose = Ref.GetRawRefBonePose();
    for (int32 Bone = 1; Bone < RefPose.Num(); ++Bone) RefPose[Bone] *= RefPose[Ref.GetRawParentIndex(Bone)];
    TArray<TUniquePtr<FBodyInstance>> Instances;
    TArray<ImmediatePhysics::FActorHandle*> Actors;
    TArray<int32> SimulatedBodyIndices;
    ImmediatePhysics::FSimulation Simulation;
    Simulation.InitSimulationSpace(FTransform::Identity);
    // Match FAnimNode_RigidBody::InitPhysics: FSimulation expects the asset's solver configuration.
    const FPhysicsAssetSolverSettings& Solver = Physics->SolverSettings;
    Simulation.SetSolverSettings(Solver.FixedTimeStep, Solver.CullDistance, Solver.MaxDepenetrationVelocity,
        Solver.bUseLinearJointSolver, Solver.PositionIterations, Solver.VelocityIterations,
        Solver.ProjectionIterations, Solver.bUseManifolds);
    for (USkeletalBodySetup* Body : Physics->SkeletalBodySetups)
    {
        FBodyInstance* Instance = Instances.Add_GetRef(MakeUnique<FBodyInstance>()).Get();
        Instance->CopyBodyInstancePropertiesFrom(&Body->DefaultInstance);
        Instance->BodySetup = Body;
        const ImmediatePhysics::EActorType Type = Body->PhysicsType == PhysType_Simulated
            ? ImmediatePhysics::EActorType::DynamicActor : ImmediatePhysics::EActorType::KinematicActor;
        ImmediatePhysics::FActorSetup Setup = ImmediatePhysics::MakeActorSetup(Type, Instance, RefPose[Ref.FindRawBoneIndex(Body->BoneName)]);
        if (!TestTrue(TEXT("Generated body has runtime geometry"), Setup.Geometry != nullptr)) return false;
        if (Type == ImmediatePhysics::EActorType::DynamicActor)
        {
            AddInfo(FString::Printf(TEXT("Native body %s: mass=%g inertia=%s center=%s"), *Body->BoneName.ToString(), double(Setup.Mass), *Setup.Inertia.ToString(), *Setup.CoMTransform.ToString()));
            if (!TestTrue(TEXT("Generated simulated body has positive mass"), Setup.Mass > 0)
                || !TestTrue(TEXT("Generated body inertia is finite and positive"), !Setup.Inertia.ContainsNaN() && Setup.Inertia.GetMin() > 0)
                || !TestFalse(TEXT("Generated center of mass is finite"), Setup.CoMTransform.ContainsNaN())) return false;
            SimulatedBodyIndices.Add(Actors.Num());
        }
        Actors.Add(Simulation.CreateActor(MoveTemp(Setup)));
    }
    // Native immediate-physics actors start disabled; the RigidBody animation node activates its LOD's bodies here too.
    Simulation.SetNumActiveBodies(SimulatedBodyIndices.Num(), SimulatedBodyIndices);
    for (int32 Index : SimulatedBodyIndices)
    {
        TestTrue(TEXT("Simulated actor is active"), Actors[Index]->GetEnabled());
        TestTrue(TEXT("Simulation fixture enables gravity"), Actors[Index]->IsGravityEnabled());
    }
    // This test isolates gravity and attachment constraints; collision conversion has separate assertions.
    Simulation.SetIgnoreCollisionActors(Actors);
    for (UPhysicsConstraintTemplate* Constraint : Physics->ConstraintSetup)
    {
        FConstraintInstance& Joint = Constraint->DefaultInstance;
        Simulation.CreateJoint(ImmediatePhysics::MakeJointSetup(&Joint,
            Actors[Physics->FindBodyIndex(Joint.ConstraintBone1)], Actors[Physics->FindBodyIndex(Joint.ConstraintBone2)]));
    }
    const int32 Tip = Physics->FindBodyIndex(TEXT("chain_b"));
    const int32 Anchor = Physics->FindBodyIndex(TEXT("root"));
    const FVector Before = Actors[Tip]->GetWorldTransform().GetTranslation();
    const FTransform AnchorBefore = Actors[Anchor]->GetWorldTransform();
    for (int32 Step = 0; Step < 60; ++Step)
    {
        Simulation.Simulate(1.f / 120.f, 1.f / 120.f, 1, FVector(0, 0, -980));
        if (Step < 3 || Actors[Tip]->GetWorldTransform().ContainsNaN())
            AddInfo(FString::Printf(TEXT("Native simulation step %d tip=%s"), Step, *Actors[Tip]->GetWorldTransform().ToString()));
        if (Actors[Tip]->GetWorldTransform().ContainsNaN()) break;
    }
    const FTransform After = Actors[Tip]->GetWorldTransform();
    AddInfo(FString::Printf(TEXT("Native simulated tip: %s -> %s cm"), *Before.ToString(), *After.GetTranslation().ToString()));
    TestFalse(TEXT("Native Chaos output stays finite"), After.ContainsNaN());
    TestTrue(TEXT("Generated chain bends under gravity"), After.GetTranslation().Z < Before.Z - 1.0);
    TestTrue(TEXT("Animated parent anchor does not drift"), Actors[Anchor]->GetWorldTransform().Equals(AnchorBefore, 0.001));
    TestTrue(TEXT("Constraint keeps first chain bone attached"), Actors[Physics->FindBodyIndex(TEXT("chain_a"))]->GetWorldTransform().GetTranslation().Equals(FVector(0, 0, 50), 0.5));
    return true;
}
