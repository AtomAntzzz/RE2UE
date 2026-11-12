#include "RESceneBuilder.h"
#include "REAssetBuilder.h"
#include "Operations/REScenePreparation.h"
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
#include "Factories/WorldFactory.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "UObject/MetaData.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"

bool RE2UE::ImportScene(FREPreparedAsset& Prepared, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result)
{
	auto Problem = [&](const FString& Code, const FString& Path, const FString& Message, bool bBlocking = true)
	{ Issue(Result, Code, TEXT("SceneImport"), Path, Message, NSLOCTEXT("RE2UE", "ReviewSceneImport", "Review the imported level and the reported source dependencies.").ToString(), bBlocking); };
	const auto Plan = Targets(Prepared, Request);
	TMap<FString, FString> Identities;
	for (const auto& Target : Plan)
	{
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
	TMap<FString, UObject*> Meshes;
	for (const auto& Pair : Prepared.SceneMeshes)
	{
		auto& Child = *Pair.Value;
		if (Child.Result.Outcome != EREItemOutcome::Validated)
		{
			continue;
		}
		const FString Package = Targets(Child, ChildRequest).Last().Package;
		if (Completed.Contains(Package))
		{
			Meshes.Add(Pair.Key, ExistingAsset(Package));
			continue;
		}
		auto ChildResult = Child.Result;
		if (ImportPrepared(Child, ChildRequest, Completed, ChildResult))
		{
			Meshes.Add(Pair.Key, ExistingAsset(ChildResult.MainAsset));
		}
		else
		{
			Problem(TEXT("SceneMeshImportFailed"),
			    Child.Source,
			    NSLOCTEXT("RE2UE", "SceneMeshImportFailed", "A mesh could not be imported. Its scene node is retained without this mesh component.").ToString(),
			    false);
		}
		for (const auto& Message : ChildResult.Issues)
		{
			if (Message.Stage != TEXT("Validate") && Message.Stage != TEXT("Material"))
			{
				Problem(Message.Code, Message.Path, Message.Message, false);
			}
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
	}
	else
	{
		World->Modify();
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
		Root->RegisterComponent();
		Root->SetAbsolute(false, false, Node.bAbsoluteScale);
		Root->SetRelativeTransform(Node.LocalTransform);
		Actors.Add(Actor);
		for (int32 M = 0; M < Node.Meshes.Num(); ++M)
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
			Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Component->SetVisibility(Ref.bVisible);
			Actor->AddInstanceComponent(Component);
			Component->RegisterComponent();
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
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	if (!UPackage::SavePackage(Package, World.Get(), *Filename, Args))
	{
		Problem(TEXT("SceneSaveFailed"), Filename, NSLOCTEXT("RE2UE", "SceneSaveFailed", "Unreal Engine could not save the level. The generated level remains in memory for inspection.").ToString());
		return false;
	}
	Completed.Add(MainPackage);
	Result.MainAsset = MainPackage;
	Result.Assets.AddUnique(MainPackage);
	Result.Outcome = EREItemOutcome::Imported;
	return true;
}
