#include "REModelPartsPreparation.h"
#include "REMaterialResolver.h"
#include "Formats/REModelPartsReader.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

void RE2UE::PrepareModelParts(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding, FREMaterialResolver* Resolver, bool bSceneContext)
{
	if (Library.Game != TEXT("ONIMUSHA") || Out.Mesh.Bones.IsEmpty())
	{
		return;
	}
	TSet<int32> Parts;
	for (const auto& LOD : Out.Mesh.LODs)
	{
		for (const auto& Sub : LOD.SubMeshes)
		{
			if (Sub.PartId != INDEX_NONE)
			{
				Parts.Add(Sub.PartId);
			}
		}
	}
	if (Parts.Num() < 2)
	{
		return; // This delivery covers the observed multi-part skinned model context.
	}
	auto Problem = [&](const TCHAR* Code, const FString& Path, const FString& Message)
	{
		Issue(Out.Result,
		    Code,
		    TEXT("ModelParts"),
		    Path,
		    Message,
		    NSLOCTEXT("RE2UE", "ReviewModelPartsSource", "Review the source prefab and default model-parts rules. Original geometry is retained.").ToString(),
		    false);
	};
	// Also marks a no-owner result: a new prefab must invalidate that negative lookup.
	Problem(TEXT("ModelPartsContextChecked"),
	    Out.Source,
	    NSLOCTEXT("RE2UE", "ModelPartsContextChecked", "Source default visibility was checked for this multi-part model. Owner associations are checked again on validation.").ToString());
	if (bSceneContext)
	{
		Problem(TEXT("ModelPartsSceneContext"),
		    Out.Source,
		    NSLOCTEXT("RE2UE",
		        "ModelPartsSceneContext",
		        "This multi-part model is imported in a scene. Prefab default-part rules are not applied because the scene-instance context has not been interpreted. All source geometry is retained.")
		        .ToString());
		return;
	}

	FREMaterialResolver Local(Binding.Root / TEXT("natives") / Binding.Platform, Library);
	auto& Owners = Resolver ? *Resolver : Local;
	const auto Candidates = Owners.MeshOwners(Out.Source);
	const FString PlatformRoot = Binding.Root / TEXT("natives") / Binding.Platform;
	FString Logical = FPaths::GetPath(Out.Source) / FPaths::GetBaseFilename(Out.Source);
	FPaths::MakePathRelativeTo(Logical, *(PlatformRoot + TEXT("/")));
	Logical.ToLowerInline();
	auto Load = [&](const FString& Path, TArray<uint8>& Data)
	{
		const FREFileStamp Stamp{Path, IFileManager::Get().FileSize(*Path), IFileManager::Get().GetTimeStamp(*Path)};
		Out.Files.Add(Stamp);
		FREDependencyInfo Dependency;
		Dependency.Path = Path;
		Dependency.bRequired = false;
		Dependency.bChecked = true;
		Dependency.bAvailable = Stamp.Size >= 0;
		Dependency.Reason = TEXT("Source model-parts default visibility");
		Out.Result.Dependencies.Add(Dependency);
		if (Stamp.Size < 0 || !FFileHelper::LoadFileToArray(Data, *Path))
		{
			Problem(TEXT("ModelPartsDependencyMissing"),
			    Path,
			    NSLOCTEXT("RE2UE", "ModelPartsDependencyMissing", "A source visibility dependency is unavailable. No default part visibility is applied.").ToString());
			return false;
		}
		return true;
	};
	auto SourcePath = [&](FString Resource, FString& Path)
	{
		Resource.RemoveFromStart(TEXT("@"));
		Resource.ReplaceInline(TEXT("\\"), TEXT("/"));
		Resource.ToLowerInline();
		if (Resource.StartsWith(TEXT("/")) || Resource.Contains(TEXT(":")) || Resource.Contains(TEXT("..")))
		{
			Problem(TEXT("ModelPartsSourcePath"),
			    Resource,
			    NSLOCTEXT("RE2UE", "ModelPartsInvalidPath", "The optional model-parts path is outside the source root. It was not read; original geometry is retained.").ToString());
			return false;
		}
		FREAssetEntry Entry;
		Entry.Path = Resource;
		Entry.Type = TEXT("user");
		FString Error;
		if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, Path, Error))
		{
			Problem(TEXT("ModelPartsSourcePath"), Resource, Error);
			return false;
		}
		return true;
	};
	bool bHavePolicy = false;
	TMap<int32, bool> Policy;
	for (const FString& Owner : Candidates)
	{
		if (!Owner.EndsWith(TEXT(".pfb.18")))
		{
			continue; // A scene resource table alone is not an owning prefab context.
		}
		TArray<uint8> Bytes;
		FString Error;
		TArray<FString> Infos;
		if (!Load(Owner, Bytes))
		{
			return;
		}
		if (!ReadModelPartsOwner(Bytes, Owner, Logical, Infos, Error))
		{
			Problem(TEXT("ModelPartsInvalid"), Owner, Error);
			return;
		}
		for (const FString& Reference : Infos)
		{
			FString InfoPath;
			if (!SourcePath(Reference, InfoPath) || !Load(InfoPath, Bytes))
			{
				return;
			}
			FREModelPartsInfo Info;
			if (!ReadModelPartsInfo(Bytes, InfoPath, Info, Error))
			{
				Problem(TEXT("ModelPartsInvalid"), InfoPath, Error);
				return;
			}
			FString DefPath;
			if (!SourcePath(Info.Definitions, DefPath) || !Load(DefPath, Bytes))
			{
				return;
			}
			TArray<FREModelPart> Definitions;
			TMap<int32, bool> Candidate;
			if (!ReadModelPartDefinitions(Bytes, DefPath, Definitions, Error) || !ResolveModelPartDefaults(Info, Definitions, Candidate, Error))
			{
				Problem(TEXT("ModelPartsInvalid"), DefPath, Error);
				return;
			}
			bool bDifferent = Candidate.Num() != Policy.Num();
			for (const auto& P : Candidate)
			{
				const bool* Old = Policy.Find(P.Key);
				if (!Old || *Old != P.Value)
				{
					bDifferent = true;
				}
			}
			if (bHavePolicy && bDifferent)
			{
				Problem(TEXT("ModelPartsAmbiguous"),
				    Owner,
				    NSLOCTEXT("RE2UE", "ModelPartsAmbiguous", "Owning prefabs declare different default part visibility. No default part visibility is applied; original geometry is retained.")
				        .ToString());
				return;
			}
			Policy = MoveTemp(Candidate);
			bHavePolicy = true;
		}
	}
	Out.Mesh.DefaultPartVisibility = MoveTemp(Policy);
}
