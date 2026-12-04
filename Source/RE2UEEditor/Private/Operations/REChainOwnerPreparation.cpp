#include "REChainOwnerPreparation.h"
#include "Algo/Count.h"
#include "REMaterialResolver.h"
#include "Formats/REModelPartsReader.h"
#include "Formats/RESceneReader.h"
#include "Misc/FileHelper.h"

void RE2UE::PrepareOwnedChain(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding, FREMaterialResolver* Resolver)
{
	FREMaterialResolver Local(Binding.Root / TEXT("natives") / Binding.Platform, Library);
	const TArray<FString> Owners = (Resolver ? *Resolver : Local).MeshOwners(Out.Source);
	TArray<FString> References;
	FString Error;
	auto Report = [&](const FString& Path, const FString& Message)
	{
		Issue(Out.Result, TEXT("ChainOwnerUnresolved"), TEXT("Physics"), Path, Message,
		    NSLOCTEXT("RE2UE", "ReviewSourceChainOwner", "Check the source prefab's mesh and chain components.").ToString(), false);
	};
	const bool bDmc5 = Library.Game == TEXT("DMC5");
	const TCHAR* PrefabSuffix = Library.Game == TEXT("RE4") ? TEXT(".pfb.17") : TEXT(".pfb.18");
	for (const FString& Path : Owners)
	{
		const bool bPrefab = bDmc5 ? Path.EndsWith(TEXT(".pfb.16")) || Path.EndsWith(TEXT(".pfb.16.x64")) : Path.EndsWith(PrefabSuffix);
		if (!bPrefab)
		{
			continue;
		}
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			Report(Path, NSLOCTEXT("RE2UE", "ChainOwnerUnreadable", "Could not read the mesh owner prefab.").ToString());
			return;
		}
		Out.Files.Add({Path, Bytes.Num(), IFileManager::Get().GetTimeStamp(*Path)});
		if (bDmc5 || Library.Game == TEXT("RE9"))
		{
			FREScene Prefab;
			if (!ReadScene(Bytes, Path, Prefab, Error, nullptr, Library.Game == TEXT("RE9")))
			{
				Report(Path, Error);
				return;
			}
			for (const FRESceneNode& Node : Prefab.Nodes)
			{
				if (!Node.Meshes.ContainsByPredicate([&](const FRESceneMesh& Mesh) { return Mesh.bVisible && Mesh.Mesh.Equals(Out.LogicalPath, ESearchCase::IgnoreCase); }))
				{
					continue;
				}
				if (Node.bExternalChainTarget)
				{
					Report(Path, NSLOCTEXT("RE2UE", "ChainOwnerExternalTarget", "The chain component targets an external object.").ToString());
					return;
				}
				if (Node.Meshes.ContainsByPredicate([](const FRESceneMesh& Mesh) { return Mesh.bVisible && Mesh.bSharedSkeleton; }))
				{
					Report(Path, NSLOCTEXT("RE2UE", "ChainOwnerSharedSkeleton", "An enabled mesh on the chain owner uses a shared skeleton.").ToString());
					return;
				}
				if (Algo::CountIf(Node.Meshes, [](const FRESceneMesh& Mesh) { return Mesh.bVisible; }) > 1 || Node.EnabledChains.Num() > 1)
				{
					Report(Path, NSLOCTEXT("RE2UE", "ChainOwnerMultipleEnabledComponents", "Multiple enabled mesh or chain components on the mesh owner.").ToString());
					return;
				}
				References.AddUnique(Node.EnabledChains.IsEmpty() ? FString() : Node.EnabledChains[0]);
			}
		}
		else if (!ReadChainOwner(Bytes, Path, Out.LogicalPath, References, Error, Library.Game == TEXT("ONIMUSHA")))
		{
			Report(Path, Error);
			return;
		}
	}
	if (References.Num() > 1)
	{
		Report(Out.Source, NSLOCTEXT("RE2UE", "ChainOwnersDisagree", "Mesh owners specify different chain settings. Automatic physics assignment was skipped.").ToString());
		return;
	}
	if (References.IsEmpty() || References[0].IsEmpty())
	{
		return;
	}
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = References[0];
	Entry.Type = FPaths::GetExtension(Entry.Path);
	if ((Library.Game == TEXT("RE9") ? Entry.Type != TEXT("chain") && Entry.Type != TEXT("chain2") : Entry.Type != (Library.Game == TEXT("ONIMUSHA") ? TEXT("chain2") : TEXT("chain"))) || Entry.Path.Contains(TEXT("..")) || Entry.Path.Contains(TEXT(":")) || Entry.Path.StartsWith(TEXT("/")))
	{
		Report(Entry.Path, NSLOCTEXT("RE2UE", "ChainOwnerInvalidResource", "The chain component has an unsupported resource path.").ToString());
		return;
	}
	auto Chain = MakeShared<FREPreparedAsset>(Prepare(Library, Entry, Binding, true));
	for (auto& Dependency : Chain->Result.Dependencies)
	{
		Dependency.bRequired = false;
		Out.Result.Dependencies.Add(MoveTemp(Dependency));
	}
	Out.Files.Append(Chain->Files);
	for (const auto& Detail : Chain->Result.Issues)
	{
		Issue(Out.Result, Detail.Code, Detail.Stage, Detail.Path, Detail.Message, Detail.Action, false);
	}
	if (Chain->Result.Outcome == EREItemOutcome::Validated)
	{
		Out.OwnedChain = MoveTemp(Chain);
	}
}
