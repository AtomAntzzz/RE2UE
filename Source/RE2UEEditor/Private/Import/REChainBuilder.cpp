#include "Import/REChainBuilder.h"
#include "Import/REBoneNames.h"
#include "Import/RECoordinates.h"
#include "Formats/REChainReader.h"
#include "Algo/Reverse.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "AnimationGraph.h"
#include "AnimationGraphSchema.h"
#include "AnimGraphNode_ComponentToLocalSpace.h"
#include "AnimGraphNode_LinkedInputPose.h"
#include "AnimGraphNode_LocalToComponentSpace.h"
#include "AnimGraphNode_RigidBody.h"
#include "AnimGraphNode_Root.h"
#include "EdGraph/EdGraphPin.h"
#include "Engine/SkeletalMesh.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetCompiler.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/PhysicsConstraintTemplate.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

namespace
{
struct FBoundChain
{
    const FREChainGroup* Source = nullptr;
    TArray<int32> Bones;
    int32 Anchor = INDEX_NONE;
};

// Hash collisions are ambiguous, never silently resolved by the order of bones.
TMap<uint32, int32> BoneHashMap(const FReferenceSkeleton& Ref)
{
    TMap<uint32, int32> Result;
    for (int32 Bone = 0; Bone < Ref.GetRawBoneNum(); ++Bone)
    {
        const uint32 Hash = RE2UE::HashChainBoneName(RE2UE::SourceBoneName(Ref.GetRawRefBoneInfo()[Bone]));
        if (Result.Contains(Hash)) Result[Hash] = INDEX_NONE;
        else Result.Add(Hash, Bone);
    }
    return Result;
}

bool BindGroups(const FREChainFile& Chain, const USkeletalMesh* Mesh, TArray<FBoundChain>& Bound,
    FString& Error, TArray<FString>& Warnings, const TSet<int32>* Excluded = nullptr, TMap<int32, FText>* Problems = nullptr)
{
    if (!Mesh || !Mesh->GetSkeleton())
    {
        Error = TEXT("Select a SkeletalMesh with a Skeleton for chain physics");
        return false;
    }
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    const TMap<uint32, int32> Hashes = BoneHashMap(Ref);
    TSet<int32> Simulated, Anchors;
    for (const FREChainGroup& Group : Chain.Groups)
    {
        FText Reason;
        FBoundChain Candidate;
        Candidate.Source = &Group;
        const FREChainSettings* Settings = Chain.Settings.FindByPredicate([&](const FREChainSettings& Value) { return Value.Id == uint32(Group.SettingId); });
        const int32* Terminal = Hashes.Find(Group.TerminateBoneHash);
        int32 Bone = Terminal ? *Terminal : INDEX_NONE;
        if (!Group.TerminateBoneName.IsEmpty())
        {
            Bone = Ref.FindRawBoneIndex(RE2UE::BoneNameToUE(Group.TerminateBoneName));
            if (Bone != INDEX_NONE && !RE2UE::SourceBoneName(Ref.GetRawRefBoneInfo()[Bone]).Equals(Group.TerminateBoneName, ESearchCase::CaseSensitive)) Bone = INDEX_NONE;
        }
        if (Settings && Settings->ChainType != 0) Reason = NSLOCTEXT("RE2UE", "UnsupportedChainGroupType", "Source settings specify a shooter chain.");
        else if (Bone == INDEX_NONE)
        {
            if (!Group.TerminateBoneName.IsEmpty())
            {
                Reason = FText::Format(NSLOCTEXT("RE2UE", "ChainMissingNamedBone", "Missing terminal bone: {0}."), FText::FromString(Group.TerminateBoneName));
            }
            else
            {
                const auto Hash = FText::FromString(FString::Printf(TEXT("0x%08X"), Group.TerminateBoneHash));
                Reason = FText::Format(Terminal ? NSLOCTEXT("RE2UE", "ChainAmbiguousHash", "Multiple target bones match terminal hash {0}.") :
                    NSLOCTEXT("RE2UE", "ChainMissingHash", "No target bone matches terminal hash {0}."), Hash);
            }
        }
        else if (Group.Nodes.IsEmpty()) Reason = NSLOCTEXT("RE2UE", "ChainGroupHasNoNodes", "The group has no nodes.");
        else
        {
            for (int32 Node = Group.Nodes.Num() - 1; Node >= 0; --Node)
            {
                if (Bone == INDEX_NONE)
                {
                    Reason = FText::Format(NSLOCTEXT("RE2UE", "ChainShortAncestorPath", "The chain needs {0} bones. The target path has {1}."),
                        FText::AsNumber(Group.Nodes.Num()), FText::AsNumber(Candidate.Bones.Num()));
                    break;
                }
                Candidate.Bones.Add(Bone);
                Bone = Ref.GetRawParentIndex(Bone);
            }
            Algo::Reverse(Candidate.Bones);
            Candidate.Anchor = Bone;
        }
        if (Reason.IsEmpty())
        {
            const int32 FirstDynamic = Candidate.Anchor == INDEX_NONE ? 1 : 0;
            const int32 Anchor = Candidate.Anchor == INDEX_NONE ? Candidate.Bones[0] : Candidate.Anchor;
            if (FirstDynamic == Candidate.Bones.Num()) Reason = NSLOCTEXT("RE2UE", "ChainNoMovableNode", "The skeleton root is the only node and cannot move.");
            else if (Simulated.Contains(Anchor)) Reason = NSLOCTEXT("RE2UE", "ChainAnchorOverlap", "An earlier selected group already simulates the anchor bone.");
            for (int32 I = FirstDynamic; I < Candidate.Bones.Num() && Reason.IsEmpty(); ++I)
            {
                if (Simulated.Contains(Candidate.Bones[I]) || Anchors.Contains(Candidate.Bones[I]))
                    Reason = NSLOCTEXT("RE2UE", "ChainBoneOverlap", "An earlier selected group already uses a bone in this chain.");
            }
            if (Reason.IsEmpty() && (!Excluded || !Excluded->Contains(Group.Index)))
            {
                Anchors.Add(Anchor);
                for (int32 I = FirstDynamic; I < Candidate.Bones.Num(); ++I) Simulated.Add(Candidate.Bones[I]);
                if (Candidate.Anchor == INDEX_NONE)
                    Warnings.Add(FString::Printf(TEXT("Group %d: no parent anchor exists; the first node remains animated"), Group.Index));
            }
        }
        if (!Reason.IsEmpty())
        {
            if (Problems) Problems->Add(Group.Index, Reason);
            Warnings.Add(FString::Printf(TEXT("Group %d skipped: %s"), Group.Index, *Reason.ToString()));
        }
        else if (!Excluded || !Excluded->Contains(Group.Index))
        {
            // DD2 chain2's 2180083513 default is a None-like joint reference, not a node identity.
            // The actual identity is the terminal hash plus the declared ancestor count.
            if (Group.Nodes.ContainsByPredicate([](const FREChainNode& Node) { return Node.JointHash != 0 && Node.JointHash != 2180083513u; }))
                Warnings.Add(FString::Printf(TEXT("Group %d: non-default chain2 joint references remain source metadata; their extra behavior is unsupported"), Group.Index));
            Bound.Add(MoveTemp(Candidate));
        }
    }
    if (Bound.IsEmpty())
    {
        Error = TEXT("No chain group can be simulated on the selected SkeletalMesh");
        return false;
    }
    return true;
}

template<typename T> T* AddAnimNode(UEdGraph* Graph, int32 X)
{
    FGraphNodeCreator<T> Creator(*Graph);
    T* Node = Creator.CreateNode();
    Node->NodePosX = X;
    Creator.Finalize();
    return Node;
}

bool CompileChainAnimation(UAnimBlueprint* Asset, FString& Error)
{
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Asset);
    FCompilerResultsLog Results;
    FKismetEditorUtilities::CompileBlueprint(Asset, EBlueprintCompileOptions::None, &Results);
    if (Results.NumErrors > 0 || Asset->Status == BS_Error || !Asset->GeneratedClass)
    {
        Error = FString::Printf(TEXT("Native chain animation blueprint compilation failed (%d errors)"), Results.NumErrors);
        return false;
    }
    return true;
}
}

void RE2UE::PreviewChainGroups(const FREChainFile& Chain, const USkeletalMesh* Mesh, const TSet<int32>& Excluded, TMap<int32, FText>& Problems)
{
    Problems.Reset();
    if (!Mesh->GetSkeleton())
    {
        for (const auto& Group : Chain.Groups)
        {
            Problems.Add(Group.Index, NSLOCTEXT("RE2UE", "ChainMeshHasNoSkeleton", "The target mesh has no Skeleton."));
        }
        return;
    }
    TArray<FBoundChain> Bound;
    TArray<FString> Warnings;
    FString Error;
    BindGroups(Chain, Mesh, Bound, Error, Warnings, &Excluded, &Problems);
}

bool RE2UE::CheckChainMesh(const FREChainFile& Chain, const USkeletalMesh* Mesh,
    FString& Error, TArray<FString>& Warnings, bool bRequireAllGroups)
{
    TArray<FBoundChain> Bound;
    if (!BindGroups(Chain, Mesh, Bound, Error, Warnings)) return false;
    if (bRequireAllGroups && Bound.Num() != Chain.GroupCount)
    {
        Error = TEXT("Automatic assignment requires every source chain group to match the mesh");
        return false;
    }
    return true;
}

void RE2UE::AddPhysicsCapsule(USkeletalBodySetup& Body, const FVector& Start, const FVector& End, float Radius)
{
    const FVector Delta = End - Start;
    if (Delta.IsNearlyZero())
    {
        FKSphereElem& Sphere = Body.AggGeom.SphereElems.AddDefaulted_GetRef();
        Sphere.Center = Start;
        Sphere.Radius = Radius;
    }
    else
    {
        FKSphylElem& Capsule = Body.AggGeom.SphylElems.AddDefaulted_GetRef();
        Capsule.Center = (Start + End) * 0.5;
        Capsule.Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Delta.GetSafeNormal()).Rotator();
        Capsule.Length = Delta.Size();
        Capsule.Radius = Radius;
    }
}

bool RE2UE::BuildChainPhysics(UPhysicsAsset* Asset, USkeletalMesh* Mesh, const FREChainFile& Chain,
    const FString& Source, FString& Error, TArray<FString>& Warnings)
{
    TArray<FBoundChain> Bound;
    if (!BindGroups(Chain, Mesh, Bound, Error, Warnings)) return false;
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    TArray<FTransform> ComponentPose;
    ComponentPose.SetNum(Ref.GetRawBoneNum());
    for (int32 Bone = 0; Bone < Ref.GetRawBoneNum(); ++Bone)
    {
        const int32 Parent = Ref.GetRawParentIndex(Bone);
        ComponentPose[Bone] = Ref.GetRawRefBonePose()[Bone];
        if (Parent != INDEX_NONE) ComponentPose[Bone] *= ComponentPose[Parent];
    }
    Asset->Modify();
    Asset->SkeletalBodySetups.Reset();
    Asset->ConstraintSetup.Reset();
    Asset->CollisionDisableTable.Reset();
    Asset->PreviewSkeletalMesh = Mesh;
    TMap<int32, int32> Bodies;
    TSet<int32> NonCollidingBodies;
    auto AddBody = [&](int32 Bone, bool bSimulated)
    {
        if (const int32* Existing = Bodies.Find(Bone)) return *Existing;
        USkeletalBodySetup* Body = NewObject<USkeletalBodySetup>(Asset, NAME_None, RF_Transactional);
        Body->BoneName = Ref.GetBoneName(Bone);
        Body->PhysicsType = bSimulated ? PhysType_Simulated : PhysType_Kinematic;
        Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
        Body->DefaultInstance.SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
        const int32 Index = Asset->SkeletalBodySetups.Add(Body);
        Bodies.Add(Bone, Index);
        return Index;
    };
    bool bUsedProxyRadius = false;
    TOptional<FVector> UniformGravity;
    bool bDifferentGravity = false, bMissingGravity = false;
    for (const FBoundChain& Group : Bound)
    {
        const FREChainSettings* Settings = Chain.Settings.FindByPredicate([&](const FREChainSettings& Value) { return Value.Id == uint32(Group.Source->SettingId); });
        bMissingGravity |= Settings == nullptr;
        if (Group.Source->AngleLimitDirectionMode == 1)
            Warnings.Add(FString::Printf(TEXT("Group %d: motion-relative angle limits use fixed reference-pose frames in native physics"), Group.Source->Index));
        const int32 FirstDynamic = Group.Anchor == INDEX_NONE ? 1 : 0;
        const int32 AnchorBone = Group.Anchor == INDEX_NONE ? Group.Bones[0] : Group.Anchor;
        int32 ParentBody = AddBody(AnchorBone, false);
        int32 ParentBone = AnchorBone;
        for (int32 I = FirstDynamic; I < Group.Bones.Num(); ++I)
        {
            const int32 Bone = Group.Bones[I];
            const FREChainNode& Node = Group.Source->Nodes[I];
            const int32 BodyIndex = AddBody(Bone, true);
            USkeletalBodySetup* Body = Asset->SkeletalBodySetups[BodyIndex];
            if (Settings)
            {
                const FVector Gravity = FVector(ConvertPositionToUE(Settings->Gravity)) * Node.GravityCoefficient;
                Body->DefaultInstance.bEnableGravity = !Gravity.IsNearlyZero();
                if (Body->DefaultInstance.bEnableGravity)
                {
                    if (UniformGravity.IsSet()) bDifferentGravity |= !UniformGravity.GetValue().Equals(Gravity, 0.001);
                    else UniformGravity = Gravity;
                }
            }
            FVector End = FVector(ConvertPositionToUE(Group.Source->ExtraNodeLocalPosition));
            if (I + 1 < Group.Bones.Num())
                End = ComponentPose[Bone].InverseTransformPosition(ComponentPose[Group.Bones[I + 1]].GetTranslation());
            // Zero-radius nodes still need non-degenerate inertia for the native rigid-body solver.
            const float Radius = Node.CollisionRadius > 0 ? Node.CollisionRadius * 100.f : 0.1f;
            bUsedProxyRadius |= Node.CollisionRadius <= 0;
            AddPhysicsCapsule(*Body, FVector::ZeroVector, End, Radius);
            if (Node.CollisionShape == 0 || Node.CollisionRadius <= 0) NonCollidingBodies.Add(BodyIndex);

            UPhysicsConstraintTemplate* Constraint = NewObject<UPhysicsConstraintTemplate>(Asset, NAME_None, RF_Transactional);
            FConstraintInstance& Joint = Constraint->DefaultInstance;
            Joint.JointName = Ref.GetBoneName(Bone);
            Joint.ConstraintBone1 = Ref.GetBoneName(Bone);
            Joint.ConstraintBone2 = Ref.GetBoneName(ParentBone);
            Joint.ConstraintIndex = Asset->ConstraintSetup.Num();
            Joint.SetLinearXMotion(LCM_Locked);
            Joint.SetLinearYMotion(LCM_Locked);
            Joint.SetLinearZMotion(LCM_Locked);
            // A native symmetric swing cone approximates RE's directional limit modes.
            const float Degrees = FMath::Clamp(FMath::RadiansToDegrees(Node.AngleLimitRad), 0.f, 180.f);
            const EAngularConstraintMotion Swing = Node.AngleMode == 0 || Degrees >= 180.f ? ACM_Free : (Degrees > 0 ? ACM_Limited : ACM_Locked);
            Joint.SetAngularSwing1Limit(Swing, Degrees);
            Joint.SetAngularSwing2Limit(Swing, Degrees);
            Joint.SetAngularTwistMotion(Node.AngleMode == 0 ? ACM_Free : ACM_Locked);
            FQuat Orientation = FQuat::Identity;
            if (Node.AngleMode != 0)
            {
                Orientation = FQuat(ConvertRotationToUE(Node.AngleLimitDirection));
                // The reader validates active source orientations before the conversion boundary.
                Orientation.Normalize();
            }
            const FTransform Frame(Orientation);
            Joint.SetRefFrame(EConstraintFrame::Frame1, Frame);
            Joint.SetRefFrame(EConstraintFrame::Frame2, (Frame * ComponentPose[Bone]).GetRelativeTransform(ComponentPose[ParentBone]));
            Joint.SetDisableCollision(true);
            Asset->ConstraintSetup.Add(Constraint);
            Asset->DisableCollision(BodyIndex, ParentBody);
            ParentBody = BodyIndex;
            ParentBone = Bone;
        }
    }

    const TMap<uint32, int32> Hashes = BoneHashMap(Ref);
    for (const FREChainCollision& Collision : Chain.Collisions)
    {
        const int32* Bone = Hashes.Find(Collision.JointHash);
        if (!Bone || *Bone == INDEX_NONE || Collision.Radius <= 0 || (Collision.Shape != 1 && Collision.Shape != 2))
        {
            Warnings.Add(FString::Printf(TEXT("Collision %d skipped: missing/ambiguous bone, zero radius, or unsupported shape %d"), Collision.Index, Collision.Shape));
            continue;
        }
        if (const int32* Existing = Bodies.Find(*Bone); Existing && Asset->SkeletalBodySetups[*Existing]->PhysicsType == PhysType_Simulated)
        {
            Warnings.Add(FString::Printf(TEXT("Collision %d skipped: its bone is already simulated by a chain"), Collision.Index));
            continue;
        }
        FVector Start(ConvertPositionToUE(Collision.Position));
        FVector End = Start;
        if (Collision.Shape == 2)
        {
            End = FVector(ConvertPositionToUE(Collision.PairPosition));
            if (Collision.PairJointHash != 0 && Collision.PairJointHash != Collision.JointHash)
            {
                const int32* Pair = Hashes.Find(Collision.PairJointHash);
                if (!Pair || *Pair == INDEX_NONE)
                {
                    Warnings.Add(FString::Printf(TEXT("Collision %d skipped: capsule endpoint bone is missing/ambiguous"), Collision.Index));
                    continue;
                }
                End = ComponentPose[*Bone].InverseTransformPosition(ComponentPose[*Pair].TransformPosition(End));
                Warnings.Add(FString::Printf(TEXT("Collision %d: capsule endpoint follows the first bone using the target reference pose"), Collision.Index));
            }
        }
        USkeletalBodySetup* Body = Asset->SkeletalBodySetups[AddBody(*Bone, false)];
        AddPhysicsCapsule(*Body, Start, End, Collision.Radius * 100.f);
    }
    for (int32 A = 0; A < Asset->SkeletalBodySetups.Num(); ++A)
    {
        USkeletalBodySetup* Body = Asset->SkeletalBodySetups[A];
        if (Body->AggGeom.GetElementCount() == 0)
        {
            AddPhysicsCapsule(*Body, FVector::ZeroVector, FVector::ZeroVector, 0.1f);
            // An anchor without a source collider is only an attachment, not an invented obstacle.
            NonCollidingBodies.Add(A);
        }
        if (NonCollidingBodies.Contains(A))
            for (int32 B = 0; B < Asset->SkeletalBodySetups.Num(); ++B) if (A != B) Asset->DisableCollision(A, B);
        // RE collision filters and link contacts have different semantics; do not invent self-contact.
        if (Body->PhysicsType == PhysType_Simulated)
        {
            for (int32 B = A + 1; B < Asset->SkeletalBodySetups.Num(); ++B)
                if (Asset->SkeletalBodySetups[B]->PhysicsType == PhysType_Simulated) Asset->DisableCollision(A, B);
        }
        Body->InvalidatePhysicsData();
        Body->CreatePhysicsMeshes();
    }
    Asset->UpdateBodySetupIndexMap();
    Asset->UpdateBoundsBodiesArray();
    FMetaData& Metadata = Asset->GetOutermost()->GetMetaData();
    Metadata.SetValue(Asset, TEXT("RE2UE.Chain.TargetMesh"), *Mesh->GetPathName());
    Metadata.SetValue(Asset, TEXT("RE2UE.Chain.SourceData"), *Chain.SourceMetadataJson);
    Metadata.SetValue(Asset, TEXT("RE2UE.SourcePath"), *Source);
    Metadata.SetValue(Asset, TEXT("RE2UE.Chain.MappedGroups"), *LexToString(Bound.Num()));
    if (!bDifferentGravity && !bMissingGravity)
        Metadata.SetValue(Asset, TEXT("RE2UE.Chain.Gravity"), *UniformGravity.Get(FVector::ZeroVector).ToString());
    else
        Metadata.RemoveValue(Asset, TEXT("RE2UE.Chain.Gravity"));
    Asset->MarkPackageDirty();
    Warnings.Add(FString::Printf(TEXT("Mapped %d/%d chain groups. Native Chaos approximation: segment capsules, symmetric swing cones with locked twist (free-angle mode stays free), UE default mass/damping. RE spring/friction, wind, filters, jiggle, subgroups and links remain source metadata; chain self-collision is disabled."), Bound.Num(), Chain.GroupCount > 0 ? Chain.GroupCount : Chain.Groups.Num()));
    if (bDifferentGravity || bMissingGravity)
        Warnings.Add(TEXT("Native RigidBody has one gravity vector: differing nonzero source gravities or missing settings use UE world gravity; source zero-gravity nodes still disable gravity"));
    if (bUsedProxyRadius) Warnings.Add(TEXT("Zero-radius nodes use a 0.1 cm simulation proxy to provide non-degenerate native inertia"));
    return true;
}

bool RE2UE::BuildChainAnimation(UAnimBlueprint* Asset, USkeletalMesh* Mesh, UPhysicsAsset* Physics, FString& Error, const FREChainImportSettings& Settings)
{
    Asset->Modify();
    Asset->TargetSkeleton = Mesh->GetSkeleton();
    Asset->SetPreviewMesh(Mesh);
    UEdGraph* Graph = nullptr;
    for (UEdGraph* Function : Asset->FunctionGraphs)
        if (Function->GetFName() == TEXT("AnimGraph")) Graph = Function;
    if (!Graph)
    {
        Graph = FBlueprintEditorUtils::CreateNewGraph(Asset, TEXT("AnimGraph"), UAnimationGraph::StaticClass(), UAnimationGraphSchema::StaticClass());
        Asset->FunctionGraphs.Add(Graph);
    }
    const TArray<TObjectPtr<UEdGraphNode>> OldNodes = Graph->Nodes;
    for (UEdGraphNode* Node : OldNodes) Graph->RemoveNode(Node);
    UAnimGraphNode_LinkedInputPose* Input = AddAnimNode<UAnimGraphNode_LinkedInputPose>(Graph, -900);
    Input->Node.Name = FAnimNode_LinkedInputPose::DefaultInputPoseName;
    UAnimGraphNode_LocalToComponentSpace* ToComponent = AddAnimNode<UAnimGraphNode_LocalToComponentSpace>(Graph, -650);
    UAnimGraphNode_RigidBody* Rigid = AddAnimNode<UAnimGraphNode_RigidBody>(Graph, -400);
    Rigid->Node.OverridePhysicsAsset = Physics;
    Rigid->Node.bDefaultToSkeletalMeshPhysicsAsset = false;
    switch (Settings.SimulationSpace)
    {
    case EREChainSimulationSpace::WorldSpace:
        Rigid->Node.SimulationSpace = ESimulationSpace::WorldSpace;
        break;
    case EREChainSimulationSpace::ComponentSpace:
        Rigid->Node.SimulationSpace = ESimulationSpace::ComponentSpace;
        break;
    case EREChainSimulationSpace::BaseBoneSpace:
        Rigid->Node.SimulationSpace = ESimulationSpace::BaseBoneSpace;
        Rigid->Node.BaseBoneRef.BoneName = Settings.BaseBone;
        break;
    }
    Rigid->Node.bEnableWorldGeometry = Settings.bEnableWorldGeometry;
    const FString GravityText = Physics->GetOutermost()->GetMetaData().GetValue(Physics, TEXT("RE2UE.Chain.Gravity"));
    if (Settings.bOverrideWorldGravity && !GravityText.IsEmpty())
    {
        if (!Rigid->Node.OverrideWorldGravity.InitFromString(GravityText))
        {
            Error = TEXT("Generated physics asset has invalid chain gravity metadata; rebuild its chain import");
            return false;
        }
        Rigid->Node.bOverrideWorldGravity = true;
    }
    UAnimGraphNode_ComponentToLocalSpace* ToLocal = AddAnimNode<UAnimGraphNode_ComponentToLocalSpace>(Graph, -50);
    UAnimGraphNode_Root* Result = AddAnimNode<UAnimGraphNode_Root>(Graph, 200);
    const UEdGraphSchema* Schema = Graph->GetSchema();
    const bool bLinked = Schema->TryCreateConnection(Input->FindPinChecked(TEXT("Pose"), EGPD_Output), ToComponent->FindPinChecked(TEXT("LocalPose"), EGPD_Input))
        && Schema->TryCreateConnection(ToComponent->FindPinChecked(TEXT("ComponentPose"), EGPD_Output), Rigid->FindPinChecked(TEXT("ComponentPose"), EGPD_Input))
        && Schema->TryCreateConnection(Rigid->FindPinChecked(TEXT("Pose"), EGPD_Output), ToLocal->FindPinChecked(TEXT("ComponentPose"), EGPD_Input))
        && Schema->TryCreateConnection(ToLocal->FindPinChecked(TEXT("Pose"), EGPD_Output), Result->FindPinChecked(TEXT("Result"), EGPD_Input));
    if (!bLinked)
    {
        Error = TEXT("Could not connect the native chain simulation animation graph");
        return false;
    }
    if (!CompileChainAnimation(Asset, Error)) return false;
    Asset->GetOutermost()->GetMetaData().SetValue(Asset, TEXT("RE2UE.Chain.TargetMesh"), *Mesh->GetPathName());
    Asset->MarkPackageDirty();
    return true;
}

bool RE2UE::RepairChainAnimationPhysics(UAnimBlueprint* Asset, UPhysicsAsset* Physics, FString& Error)
{
    TArray<UAnimGraphNode_RigidBody*> RigidBodies;
    for (UEdGraph* Graph : Asset->FunctionGraphs)
        if (Graph->GetFName() == TEXT("AnimGraph")) Graph->GetNodesOfClass(RigidBodies);
    if (RigidBodies.Num() != 1)
    {
        Error = TEXT("Existing chain AnimGraph must contain exactly one RigidBody node to repair its physics reference; enable Override to rebuild the generated graph");
        return false;
    }
    UAnimGraphNode_RigidBody* Rigid = RigidBodies[0];
    if (Rigid->Node.OverridePhysicsAsset == Physics) return true;
    Asset->Modify();
    Rigid->Modify();
    Rigid->Node.OverridePhysicsAsset = Physics;
    if (!CompileChainAnimation(Asset, Error)) return false;
    Asset->MarkPackageDirty();
    return true;
}
