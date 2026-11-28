#include "REOwnedChain.h"
#include "REAssetBuilder.h"
#include "REChainBuilder.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "PhysicsEngine/PhysicsAsset.h"

void RE2UE::AttachOwnedChain(FREPreparedAsset& Chain, USkeletalMesh* Mesh, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result)
{
	auto Report = [&](const TCHAR* Code, const FString& Message)
	{
		Issue(Result, Code, TEXT("Physics"), Chain.Source, Message,
		    NSLOCTEXT("RE2UE", "ReviewChainSimulation", "Preview the generated Physics Asset and Animation Blueprint, and adjust the simulation for your character.").ToString(), false);
	};
	if (Mesh->GetPhysicsAsset() || Mesh->GetPostProcessAnimBlueprint())
	{
		Report(TEXT("KeptMeshPhysics"), NSLOCTEXT("RE2UE", "KeptMeshPhysics", "Kept the mesh's existing physics and post-process assignments.").ToString());
		return;
	}
	FString Error;
	TArray<FString> Warnings;
	if (!CheckChainMesh(Chain.Chain, Mesh, Error, Warnings, true))
	{
		for (const FString& Detail : Warnings)
		{
			Report(TEXT("ChainBindingWarning"), Detail);
		}
		Report(TEXT("IncompatibleChainMesh"), Error);
		return;
	}
	FREOperationRequest ChildRequest = Request;
	ChildRequest.ChainOptions = {};
	ChildRequest.ChainTargetMesh = Mesh->GetPathName();
	ChildRequest.bReplaceExisting = false;
	const auto Plan = Targets(Chain, ChildRequest);
	for (const auto& Asset : Plan)
	{
		if (ExistingAsset(Asset.Package))
		{
			Report(TEXT("ChainTargetOccupied"), FText::Format(NSLOCTEXT("RE2UE", "ChainTargetOccupied", "Physics assignment skipped because {0} already exists."), FText::FromString(Asset.Package)).ToString());
			return;
		}
	}
	FREItemResult Built;
	const bool bBuilt = ImportPrepared(Chain, ChildRequest, Completed, Built);
	for (const FREIssue& Detail : Built.Issues)
	{
		if (Detail.Code != TEXT("ChainSetup"))
		{
			Issue(Result, Detail.Code, Detail.Stage, Detail.Path, Detail.Message, Detail.Action, false);
		}
	}
	Result.Assets.Append(Built.Assets);
	if (bBuilt)
	{
		auto* Physics = CastChecked<UPhysicsAsset>(ExistingAsset(Plan[0].Package));
		auto* Blueprint = CastChecked<UAnimBlueprint>(ExistingAsset(Plan[1].Package));
		Mesh->SetPhysicsAsset(Physics);
		Mesh->SetPostProcessAnimBlueprint(Blueprint->GeneratedClass.Get());
		Mesh->MarkPackageDirty();
	}
}
