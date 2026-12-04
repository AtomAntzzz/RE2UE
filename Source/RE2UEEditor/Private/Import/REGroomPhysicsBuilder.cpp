#include "REGroomPhysicsBuilder.h"
#include "Engine/SkeletalMesh.h"
#include "GroomAsset.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "REChainBuilder.h"

void RE2UE::ApplyGroomPhysics(UGroomAsset& Groom, const FREGroomPhysics& Source)
{
	for (auto& Group : Groom.GetHairGroupsPhysics())
	{
		// Reimports may switch from a simulated costume to an unconfigured source.
		Group = FHairGroupsPhysics();
		if (!Source.bPresent)
		{
			continue;
		}
		auto& Solver = Group.SolverSettings;
		Solver.EnableSimulation = Source.bEnabled;
		if (!Source.bEnabled && !Source.bModern)
		{
			continue;
		}
		Solver.NiagaraSolver = Source.bModern ? EGroomNiagaraSolvers::CosseratRods : EGroomNiagaraSolvers::AngularSprings;
		Solver.SubSteps = Source.SubSteps;
		Solver.IterationCount = Source.Iterations;
		Group.ExternalForces.GravityVector = Source.Gravity;
		Group.ExternalForces.AirVelocity = Source.AirVelocity;
		Group.ExternalForces.AirDrag = FMath::Clamp(Source.AirDrag, 0.f, 1.f);
		auto& Bend = Group.MaterialConstraints.BendConstraint;
		auto& Stretch = Group.MaterialConstraints.StretchConstraint;
		Bend.SolveBend = Source.bSolveBend;
		Stretch.SolveStretch = Source.bSolveStretch;
		Bend.BendDamping = FMath::Clamp(Source.AngularDamping, 0.f, 1.f);
		Stretch.StretchDamping = FMath::Clamp(Source.LinearDamping, 0.f, 1.f);
		if (!Source.bModern)
		{
			// RE4 specifies Young's moduli (Pa). UE exposes GPa. Modern GPUS stiffness
			// coefficients drive the RE chain solver and do not specify a Young's modulus.
			Bend.BendStiffness = Source.Bend * 1.e-9f;
			Stretch.StretchStiffness = Source.Stretch * 1.e-9f;
		}
		auto& Collision = Group.MaterialConstraints.CollisionConstraint;
		Collision.SolveCollision = Source.bSolveCollision;
		Collision.ProjectCollision = Source.bSolveCollision;
		Collision.StaticFriction = Source.StaticFriction;
		Collision.KineticFriction = Source.KineticFriction;
		if (Source.bModern)
		{
			Collision.CollisionRadius = 100.f * Source.CollisionMargin;
		}
		Group.StrandsParameters.StrandsSize = static_cast<EGroomStrandsSize>(8u << Source.Size);
		Group.StrandsParameters.StrandsThickness = 200.f * Source.Radius;
		// Modern source data is in kg/m³. RE4 uses a fixed solver node mass.
		if (Source.bModern)
		{
			Group.StrandsParameters.StrandsDensity = .001f * Source.Density;
		}
	}
}

bool RE2UE::BuildGroomCollision(UPhysicsAsset& Asset, USkeletalMesh* Mesh, const TArray<FREGroomCapsule>& Capsules, FString& Error)
{
	if (Mesh)
	{
		for (const auto& Shape : Capsules)
		{
			if (Mesh->GetRefSkeleton().FindBoneIndex(Shape.Bone) == INDEX_NONE)
			{
				Error = FString::Printf(TEXT("Groom capsule joint %s is missing from %s"), *Shape.Bone.ToString(), *Mesh->GetName());
				return false;
			}
		}
	}
	Asset.SkeletalBodySetups.Reset();
	Asset.PreviewSkeletalMesh = Mesh;
	TMap<FName, USkeletalBodySetup*> Bodies;
	for (const auto& Shape : Capsules)
	{
		auto*& Body = Bodies.FindOrAdd(Shape.Bone);
		if (!Body)
		{
			Body = NewObject<USkeletalBodySetup>(&Asset, NAME_None, RF_Transactional);
			Body->BoneName = Shape.Bone;
			Body->PhysicsType = PhysType_Kinematic;
			Asset.SkeletalBodySetups.Add(Body);
		}
		AddPhysicsCapsule(*Body, Shape.Start, Shape.End, Shape.Radius);
	}
	Asset.UpdateBodySetupIndexMap();
	Asset.UpdateBoundsBodiesArray();
	Asset.RefreshPhysicsAssetChange();
	return true;
}
