#include "RESceneBuilder.h"
#include "REAssetBuilder.h"
#include "RETextureDecoder.h"
#include "Operations/REScenePreparation.h"
#include "Operations/REMaterialSurface.h"
#include "Editor.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/Actor.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "REGroomBuilder.h"
#include "GroomAsset.h"
#include "GroomBindingAsset.h"
#include "GroomComponent.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Factories/WorldFactory.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/FileHelper.h"
#include "UObject/MetaData.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"

// A costume can select a different gravity for the same Groom (PRAGMATA cospa2010).
// UE enables all component overrides together, so carry over the asset's other forces and constraints.
static void ApplyCostumeGroomPhysics(UGroomComponent& Component, const FREGroomPhysics& Source)
{
	const auto& Groups = Component.GroomAsset->GetHairGroupsPhysics();
	if (!Source.bPresent || Groups.IsEmpty()) return;
	if (!Source.bEnabled)
	{
		Component.SimulationSettings.bOverrideSettings = true;
		Component.SimulationSettings.SolverSettings.bEnableSimulation = false;
		return;
	}
	if (Groups[0].ExternalForces.GravityVector.Equals(Source.Gravity)) return;
	const auto& Group = Groups[0]; // Source profiles apply one solver configuration to every group.
	auto& Settings = Component.SimulationSettings;
	Settings.bOverrideSettings = true;
	Settings.SolverSettings.bEnableSimulation = Group.SolverSettings.EnableSimulation;
	Settings.ExternalForces.GravityVector = Source.Gravity;
	Settings.ExternalForces.AirDrag = Group.ExternalForces.AirDrag;
	Settings.ExternalForces.AirVelocity = Group.ExternalForces.AirVelocity;
	auto& Constraints = Settings.MaterialConstraints;
	Constraints.BendDamping = Group.MaterialConstraints.BendConstraint.BendDamping;
	Constraints.BendStiffness = Group.MaterialConstraints.BendConstraint.BendStiffness;
	Constraints.StretchDamping = Group.MaterialConstraints.StretchConstraint.StretchDamping;
	Constraints.StretchStiffness = Group.MaterialConstraints.StretchConstraint.StretchStiffness;
	const auto& Collision = Group.MaterialConstraints.CollisionConstraint;
	Constraints.StaticFriction = Collision.StaticFriction;
	Constraints.KineticFriction = Collision.KineticFriction;
	Constraints.StrandsViscosity = Collision.StrandsViscosity;
	Constraints.CollisionRadius = Collision.CollisionRadius;
}

static bool LoadSceneMeshPayload(FREPreparedAsset& Child, const FREOperationRequest& Request, const TSet<FString>& Completed, FREItemResult& Result, FString& Error)
{
	// Deferred source reads must still use the exact files that were validated.
	for (const auto& File : Child.Files)
	{
		if (IFileManager::Get().FileSize(*File.Path) != File.Size || IFileManager::Get().GetTimeStamp(*File.Path) != File.Modified)
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "SceneDependencyChanged", "Source '{0}' changed after validation. Start the import again."), FText::FromString(File.Path)).ToString();
			return false;
		}
	}
	TArray<uint8> Bytes;
	auto Read = [&](const FString& Path)
	{
		if (FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			return true;
		}
		Error = FText::Format(NSLOCTEXT("RE2UE", "SceneDependencyReadFailed", "Could not read scene dependency '{0}'."), FText::FromString(Path)).ToString();
		return false;
	};
	if (!Read(Child.Source))
	{
		return false;
	}
	const bool bMply = Bytes.Num() >= 4 && FMemory::Memcmp(Bytes.GetData(), "MPLY", 4) == 0;
	const int32 MaxLODs = Request.MeshOptions.LODLimit();
	if (!(Child.Type == TEXT("stmesh") ? RE2UE::ReadStmesh(Bytes, Child.Source, Child.Mesh, Error, EREMeshReadMode::Full, MaxLODs) :
	      bMply ? RE2UE::ReadMply(Bytes, Child.Source, Child.Mesh, Error, EREMeshReadMode::Full, MaxLODs) : RE2UE::ReadMesh(Bytes, Child.Source, Child.Mesh, Error, EREMeshReadMode::Full, MaxLODs)))
	{
		return false;
	}
	TSet<FString> FailedTextures;
	for (auto& Texture : Child.Textures)
	{
		const FString Package = RE2UE::TextureTargetPackage(Request, Texture.LogicalPath, Texture.bSRGB);
		if (Completed.Contains(Package) || (!Request.bReplaceExisting && RE2UE::ExistingAsset(Package)))
		{
			continue;
		}
		FRETexture Source;
		if (!Read(Texture.UsedSource) || !RE2UE::ReadTex(Bytes, Texture.UsedSource, Source, Error) ||
		    !RE2UE::DecodeTexture(Source, Texture.bSRGB, Texture.Image, Error))
		{
			FailedTextures.Add(Package);
			RE2UE::Issue(Result,
			    TEXT("SceneTextureUnavailable"),
			    TEXT("SceneImport"),
			    Texture.UsedSource,
			    Error,
			    NSLOCTEXT("RE2UE", "SceneTextureFallback", "The affected material input is disabled. Review the imported appearance and the reported texture.").ToString(),
			    false);
			Error.Reset();
		}
	}
	Child.Textures.RemoveAll([&](const FREPreparedTexture& T) { return FailedTextures.Contains(RE2UE::TextureTargetPackage(Request, T.LogicalPath, T.bSRGB)); });
	for (auto& Material : Child.Materials)
	{
		bool bChanged = false;
		auto RemoveFailed = [&](FString& Path, bool bColor)
		{
			if (!Path.IsEmpty() && FailedTextures.Contains(RE2UE::TextureTargetPackage(Request, Path, bColor)))
			{
				Path.Reset();
				bChanged = true;
			}
		};
		RemoveFailed(Material.BaseTexture, true);
		RemoveFailed(Material.NormalTexture, false);
		RemoveFailed(Material.MaskTexture, false);
		RemoveFailed(Material.EmissiveTexture, true);
		for (auto It = Material.ExtraTextures.CreateIterator(); It; ++It)
		{
			RemoveFailed(It.Value(), Material.ExtraSRGBTextures.Contains(It.Key()));
			if (It.Value().IsEmpty())
			{
				It.RemoveCurrent();
			}
		}
		if (bChanged)
		{
			RE2UE::FinalizeMaterialInputs(Material, Result);
		}
	}
	return true;
}

bool RE2UE::ImportScene(FREPreparedAsset& Prepared, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result)
{
	auto Problem = [&](const FString& Code, const FString& Path, const FString& Message, bool bBlocking = true)
	{ Issue(Result, Code, TEXT("SceneImport"), Path, Message, NSLOCTEXT("RE2UE", "ReviewSceneImport", "Review the imported level and the reported source dependencies.").ToString(), bBlocking); };
	const auto Plan = Targets(Prepared, Request);
	TMap<FString, FString> Identities;
	for (const auto& Target : Plan)
	{
		// Each optional hairstyle preflights its own targets without blocking the containing world.
		if (Target.bOptionalGroom) continue;
		FText Reason;
		if (!Target.Package.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(Target.Package, false, &Reason))
		{
			Problem(TEXT("InvalidTarget"), Target.Package, NSLOCTEXT("RE2UE", "SelectAWritableFolderUnderGame", "Select a writable folder under /Game").ToString());
			return false;
		}
		if (const FString* Old = Identities.Find(Target.Package); Old && *Old != Target.Identity)
		{
			Problem(TEXT("TargetCollision"), Target.Package, NSLOCTEXT("RE2UE", "DifferentSourcesMapToTheSameTarget", "Different sources map to the same target").ToString());
			return false;
		}
		Identities.Add(Target.Package, Target.Identity);
		if (UObject* Existing = ExistingAsset(Target.Package); Existing && Existing->GetClass() != Target.Class)
		{
			Problem(TEXT("TypeConflict"), Target.Package, NSLOCTEXT("RE2UE", "ADifferentAssetTypeAlreadyExistsAtTheTarget", "A different asset type already exists at the target").ToString());
			return false;
		}
	}
	const FString MainPackage = Plan.Last().Package;
	UWorld* Existing = Cast<UWorld>(ExistingAsset(MainPackage));
	if (Existing && !Request.bReplaceExisting)
	{
		Result.MainAsset = MainPackage;
		Result.Assets.AddUnique(MainPackage);
		Result.Outcome = EREItemOutcome::Skipped;
		Problem(TEXT("KeptExisting"),
		    MainPackage,
		    NSLOCTEXT("RE2UE", "KeptTheExistingMainAssetWithoutComparingItsContent", "Kept the existing main asset without comparing its content to the source").ToString(),
		    false);
		return true;
	}
	if (Existing && (Existing == GEditor->GetEditorWorldContext().World() || Existing->WorldType != EWorldType::Inactive))
	{
		Problem(TEXT("SceneIsOpen"), MainPackage, NSLOCTEXT("RE2UE", "CloseSceneBeforeOverride", "Open a different level before replacing this scene, or choose another import folder.").ToString());
		return false;
	}
	const FString Filename = FPackageName::LongPackageNameToFilename(MainPackage, FPackageName::GetMapPackageExtension());
	if (IFileManager::Get().IsReadOnly(*Filename))
	{
		Problem(TEXT("ReadOnlyTarget"), Filename, NSLOCTEXT("RE2UE", "TheTargetFileIsReadOnly", "The target file is read-only").ToString());
		return false;
	}
	const auto ChildRequest = SceneDependencyRequest(Request);
	FREImportChanges Changes;
	TMap<FString, UObject*> Meshes;
	TSet<FString> ImportedGroomOutputs;
	for (const auto& Pair : Prepared.SceneMeshes)
	{
		auto& Child = *Pair.Value;
		if (Child.Result.Outcome != EREItemOutcome::Validated)
		{
			continue;
		}
		const FString Package = Targets(Child, ChildRequest).Last().Package;
		if (Child.OwnedGrooms.IsEmpty() && Completed.Contains(Package))
		{
			Meshes.Add(Pair.Key, ExistingAsset(Package));
			continue;
		}
		auto ChildResult = Child.Result;
		const int32 PreparedIssueCount = ChildResult.Issues.Num();
		FString Error;
		const bool bReady = (!ChildRequest.bReplaceExisting && Child.OwnedGrooms.IsEmpty() && ExistingAsset(Package)) || LoadSceneMeshPayload(Child, ChildRequest, Completed, Result, Error);
		if (bReady && ImportPrepared(Child, ChildRequest, Completed, ChildResult, &Changes))
		{
			Meshes.Add(Pair.Key, ExistingAsset(ChildResult.MainAsset));
			if (!Child.OwnedGrooms.IsEmpty()) ImportedGroomOutputs.Append(ChildResult.Assets);
		}
		else
		{
			Problem(TEXT("SceneMeshImportFailed"),
			    Child.Source,
			    Error.IsEmpty() ? NSLOCTEXT("RE2UE", "SceneMeshImportFailed", "A mesh could not be imported. Its scene node is retained without this mesh component.").ToString() : Error,
			    false);
		}
		Child.Mesh.LODs.Empty();
		for (auto& Texture : Child.Textures)
		{
			Texture.Image = FImage();
		}
		for (int32 I = PreparedIssueCount; I < ChildResult.Issues.Num(); ++I)
		{
			const auto& Message = ChildResult.Issues[I];
			Problem(Message.Code, Message.Path, Message.Message, false);
		}
		for (const FString& Asset : ChildResult.Assets)
		{
			if (FPackageName::DoesPackageExist(Asset))
			{
				Result.Assets.AddUnique(Asset);
			}
		}
	}
	TStrongObjectPtr<UWorld> World(Existing);
	if (!World)
	{
		TStrongObjectPtr<UWorldFactory> Factory(NewObject<UWorldFactory>());
		Factory->bCreateWorldPartition = false;
		Factory->bEnableWorldPartitionStreaming = false;
		World.Reset(CastChecked<UWorld>(Factory->FactoryCreateNew(
		    UWorld::StaticClass(), CreatePackage(*MainPackage), FName(FPackageName::GetShortName(MainPackage)), RF_Public | RF_Standalone | RF_Transactional, nullptr, GWarn)));
		FAssetRegistryModule::AssetCreated(World.Get());
		Changes.Created.Add(World.Get());
	}
	else
	{
		World->Modify();
		Changes.Modified.Add(World.Get());
		if (!World->IsInitialized())
		{
			World->InitWorld(UWorld::InitializationValues().ShouldSimulatePhysics(false).CreateNavigation(false).CreateAISystem(false));
		}
		const auto Actors = World->PersistentLevel->Actors;
		for (AActor* Actor : Actors)
		{
			if (Actor && Actor != World->GetWorldSettings() && Actor != World->GetDefaultBrush())
			{
				World->DestroyActor(Actor);
			}
		}
	}
	TSet<int32> StaticRoots;
	if (Request.SceneOptions.bImportLights && Request.SceneOptions.LightMobility != EComponentMobility::Movable)
	{
		// A static or stationary light cannot attach under a movable parent.
		for (int32 I = 0; I < Prepared.Scene.Nodes.Num(); ++I)
		{
			if (!Prepared.Scene.Nodes[I].Lights.IsEmpty())
			{
				for (int32 P = I; P != INDEX_NONE && !StaticRoots.Contains(P); P = Prepared.Scene.Nodes[P].Parent)
				{
					StaticRoots.Add(P);
				}
			}
		}
	}
	TArray<AActor*> Actors;
	for (int32 I = 0; I < Prepared.Scene.Nodes.Num(); ++I)
	{
		const auto& Node = Prepared.Scene.Nodes[I];
		FActorSpawnParameters Spawn;
		Spawn.OverrideLevel = World->PersistentLevel;
		Spawn.ObjectFlags = RF_Transactional;
		Spawn.Name = FName(FString::Printf(TEXT("RE_Node_%d"), I));
		Spawn.NameMode = FActorSpawnParameters::ESpawnActorNameMode::Requested;
		AActor* Actor = World->SpawnActor<AActor>(Spawn);
		Actor->SetActorLabel(Node.Name.IsEmpty() ? FText::Format(NSLOCTEXT("RE2UE", "UnnamedSceneNode", "Scene Node {0}"), FText::AsNumber(I)).ToString() : Node.Name);
		Actor->Tags.Add(TEXT("RE2UE.SceneNode"));
		if (!Node.Guid.IsEmpty())
		{
			Actor->Tags.Add(FName(TEXT("RE2UE.Guid=") + Node.Guid));
		}
		if (!Node.NestedScene.IsEmpty())
		{
			Actor->Tags.Add(FName(TEXT("RE2UE.Scene=") + Node.NestedScene));
		}
		auto* Root = NewObject<USceneComponent>(Actor, TEXT("SceneRoot"), RF_Transactional);
		Actor->SetRootComponent(Root);
		Actor->AddInstanceComponent(Root);
		if (StaticRoots.Contains(I))
		{
			Root->SetMobility(EComponentMobility::Static);
		}
		Root->RegisterComponent();
		Root->SetAbsolute(false, false, Node.bAbsoluteScale);
		Root->SetRelativeTransform(Node.LocalTransform);
		Actors.Add(Actor);
		for (int32 L = 0; Request.SceneOptions.bImportLights && L < Node.Lights.Num(); ++L)
		{
			const auto& Ref = Node.Lights[L];
			const FName Name(*FString::Printf(TEXT("Light_%d"), L));
			ULightComponent* Light;
			if (Ref.Type == ERESceneLightType::Directional)
			{
				auto* C = NewObject<UDirectionalLightComponent>(Actor, Name, RF_Transactional);
				C->SetLightSourceAngle(Ref.SourceAngle);
				C->SetAbsolute(false, true, true);
				C->SetRelativeRotation(Ref.Direction.Rotation());
				Light = C;
			}
			else if (Ref.Type == ERESceneLightType::Area)
			{
				auto* C = NewObject<URectLightComponent>(Actor, Name, RF_Transactional);
				C->SetIntensityUnits(Ref.Unit == 0 ? ELightUnits::Lumens : Ref.Unit == 1 ? ELightUnits::Candelas : ELightUnits::Unitless);
				C->SetAbsolute(false, false, true);
				C->SetRelativeRotation(FRotator(0, 90, 0));
				Light = C;
			}
			else
			{
				UPointLightComponent* C;
				if (Ref.Type == ERESceneLightType::Point)
				{
					C = NewObject<UPointLightComponent>(Actor, Name, RF_Transactional);
				}
				else
				{
					auto* Spot = NewObject<USpotLightComponent>(Actor, Name, RF_Transactional);
					// DD2 cone/spread has a different edge profile. This is an explicitly reported approximation.
					const float Outer = FMath::Clamp(Ref.Cone * .5f, .001f, 89.f);
					Spot->SetOuterConeAngle(Outer);
					Spot->SetInnerConeAngle(Outer * (1.f - FMath::Clamp(Ref.Spread / 100.f, 0.f, 1.f)));
					C = Spot;
				}
				C->SetIntensityUnits(Ref.Unit == 0 ? ELightUnits::Lumens : Ref.Unit == 1 ? ELightUnits::Candelas : ELightUnits::Unitless);
				C->SetAttenuationRadius(Ref.Range);
				C->SetSourceRadius(Ref.SourceRadius);
				C->SetSourceLength(Ref.SourceLength);
				C->SetAbsolute(false, false, true);
				// RE +Z becomes UE +Y; UE light components emit along local +X.
				C->SetRelativeRotation(FRotator(0, 90, 0));
				Light = C;
			}
			Light->SetupAttachment(Root);
			Light->SetMobility(Request.SceneOptions.LightMobility);
			// UE stores light color as FColor. Normalize HDR colors and preserve energy in intensity.
			const float ColorScale = FMath::Max(1.f, Ref.Color.GetMax());
			Light->SetLightColor(FLinearColor(Ref.Color.R / ColorScale, Ref.Color.G / ColorScale, Ref.Color.B / ColorScale));
			Light->SetIntensity(Ref.Intensity * ColorScale);
			Light->SetUseTemperature(Ref.bTemperature);
			Light->SetTemperature(Ref.Temperature);
			Light->SetIndirectLightingIntensity(Ref.BounceIntensity);
			Light->SetSpecularScale(Ref.SpecularScale);
			Light->SetCastShadows(Ref.bShadow);
			Light->SetVisibility(Ref.bEnabled);
			Actor->AddInstanceComponent(Light);
			Light->RegisterComponent();
		}
		for (int32 M = 0; Request.SceneOptions.bImportMeshes && M < Node.Meshes.Num(); ++M)
		{
			const auto& Ref = Node.Meshes[M];
			UObject* Mesh = Meshes.FindRef(SceneMeshIdentity(Ref));
			if (!Mesh)
			{
				continue;
			}
			UMeshComponent* Component;
			const FName Name(*FString::Printf(TEXT("Mesh_%d"), M));
			if (auto* Static = Cast<UStaticMesh>(Mesh))
			{
				auto* C = NewObject<UStaticMeshComponent>(Actor, Name, RF_Transactional);
				C->SetStaticMesh(Static);
				Component = C;
			}
			else
			{
				auto* C = NewObject<USkeletalMeshComponent>(Actor, Name, RF_Transactional);
				C->SetSkeletalMeshAsset(CastChecked<USkeletalMesh>(Mesh));
				Component = C;
			}
			Component->SetupAttachment(Root);
			Component->SetCollisionEnabled(Request.SceneOptions.MeshCollisionMode == ERESceneMeshCollisionMode::QueryAndPhysics ?
			    ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
			Component->SetVisibility(Ref.bVisible);
			Actor->AddInstanceComponent(Component);
			Component->RegisterComponent();
			if (Request.SceneOptions.bImportGrooms && !Ref.Strands.IsEmpty())
			{
				const auto& Child = *Prepared.SceneMeshes.FindChecked(SceneMeshIdentity(Ref));
				const FString BindingPath = GroomBindingPackage(ChildRequest, Child.LogicalPath, Ref.Strands);
				const bool bPreparedHair = Child.OwnedGrooms.ContainsByPredicate([&](const auto& Hair) { return Hair->LogicalPath == Ref.Strands; });
				auto* Binding = bPreparedHair && ImportedGroomOutputs.Contains(BindingPath) ? Cast<UGroomBindingAsset>(ExistingAsset(BindingPath)) : nullptr;
				if (!Binding || !Binding->IsValid() || Binding->GetTargetSkeletalMesh() != Mesh ||
				    Binding->GetGroom() != ExistingAsset(GroomPackage(ChildRequest, Ref.Strands)))
				{
					Problem(TEXT("UnresolvedSceneGroom"), Ref.Strands,
					    FString::Printf(TEXT("No valid groom binding for %s on %s (%s)."), *Ref.Strands, *Node.Name, *Ref.Mesh), false);
					continue;
				}
				auto* Hair = NewObject<UGroomComponent>(Actor, *FString::Printf(TEXT("Groom_%d"), M), RF_Transactional);
				Hair->SetupAttachment(Component);
				Hair->SetGroomAsset(Binding->GetGroom(), Binding);
				if (!Ref.GroomPhysics.Capsules.IsEmpty())
				{
					const FString CollisionPackage = GroomPackage(ChildRequest, Ref.Strands) + TEXT("_Collision");
					if (auto* Physics = Cast<UPhysicsAsset>(ExistingAsset(CollisionPackage))) Hair->SetPhysicsAsset(Physics);
					else Problem(TEXT("MissingGroomCollision"), Ref.Strands, TEXT("No groom collision asset at ") + CollisionPackage, false);
				}
				ApplyCostumeGroomPhysics(*Hair, Ref.GroomPhysics);
				Hair->SetVisibility(Ref.bVisible);
				Actor->AddInstanceComponent(Hair);
				Hair->RegisterComponent();
			}
		}
	}
	for (int32 I = 0; I < Actors.Num(); ++I)
	{
		const auto& Node = Prepared.Scene.Nodes[I];
		if (Node.Parent != INDEX_NONE)
		{
			Actors[I]->AttachToActor(Actors[Node.Parent], FAttachmentTransformRules::KeepRelativeTransform);
		}
		bool bVisible = Node.bVisible;
		for (int32 P = Node.Parent; P != INDEX_NONE; P = Prepared.Scene.Nodes[P].Parent)
		{
			bVisible &= Prepared.Scene.Nodes[P].bVisible;
		}
		Actors[I]->SetActorHiddenInGame(!bVisible);
		if (!bVisible)
		{
			Actors[I]->GetRootComponent()->SetVisibility(false, true);
		}
	}
	UPackage* Package = World->GetOutermost();
	Package->GetMetaData().SetValue(World.Get(), TEXT("RE2UE.Scene.Source"), *Prepared.Source);
	if (!Prepared.Scene.PreservedRecords.IsEmpty())
	{
		Package->GetMetaData().SetValue(World.Get(), TEXT("RE2UE.Scene.PreservedRecords"), *FString::Join(Prepared.Scene.PreservedRecords, TEXT("\n")));
	}
	else
	{
		Package->GetMetaData().RemoveValue(World.Get(), TEXT("RE2UE.Scene.PreservedRecords"));
	}
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	if (!UPackage::SavePackage(Package, World.Get(), *Filename, Args))
	{
		Problem(TEXT("SceneSaveFailed"), Filename, NSLOCTEXT("RE2UE", "UEFailedToSaveTheAsset", "UE failed to save the asset").ToString());
		for (const UObject* Asset : Changes.Created)
		{
			Completed.Remove(Asset->GetOutermost()->GetName());
		}
		World.Reset();
		Changes.Cleanup(Result);
		return false;
	}
	Completed.Add(MainPackage);
	Result.MainAsset = MainPackage;
	Result.Assets.AddUnique(MainPackage);
	Result.Outcome = EREItemOutcome::Imported;
	return true;
}
