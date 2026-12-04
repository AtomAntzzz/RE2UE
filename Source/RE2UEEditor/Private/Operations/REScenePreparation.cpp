#include "REScenePreparation.h"
#include "REGroomOwnerPreparation.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
#include "Misc/SecureHash.h"

bool FRESceneImportSettings::IsValidAssetsSubfolder() const
{
	return !SceneAssetsSubfolder.IsEmpty() && !SceneAssetsSubfolder.StartsWith(TEXT("/")) &&
	    !SceneAssetsSubfolder.EndsWith(TEXT("/")) && !SceneAssetsSubfolder.Contains(TEXT("//")) &&
	    FPackageName::IsValidLongPackageName(TEXT("/Game/") + SceneAssetsSubfolder);
}

FREOperationRequest RE2UE::SceneDependencyRequest(const FREOperationRequest& Request)
{
	auto Child = Request;
	Child.ImportRoot = (Request.Mode == EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot) / Request.SceneOptions.SceneAssetsSubfolder;
	Child.bReplaceExisting = Request.ShouldReplaceDependencies();
	Child.MeshOptions = {};
	Child.MaterialOptions = {};
	Child.TextureOptions = {};
	Child.GroomOptions = {};
	Child.MeshOptions.bImportMaterials = Request.SceneOptions.bImportMeshMaterials;
	Child.MeshOptions.bImportMeshLODs = Request.SceneOptions.bImportMeshLODs;
	Child.MeshOptions.bUseStreamingTextures = Request.SceneOptions.bUseStreamingTextures;
	Child.MeshOptions.bImportOwnedGrooms = Request.SceneOptions.bImportGrooms;
	Child.Mode = EREImportMode::OriginalPath;
	Child.MeshSkeleton.Reset();
	Child.GroomTargetMesh.Reset();
	Child.bPlace = false;
	return Child;
}

void RE2UE::FilterSceneNodes(FREScene& Scene, const TSet<int32>& Excluded)
{
	// Ancestors of selected nodes carry transforms and visibility even when their own content is excluded.
	TBitArray<> Keep(false, Scene.Nodes.Num());
	for (int32 I = 0; I < Scene.Nodes.Num(); ++I)
	{
		if (!Excluded.Contains(I))
		{
			for (int32 P = I; P != INDEX_NONE && !Keep[P]; P = Scene.Nodes[P].Parent)
			{
				Keep[P] = true;
			}
		}
	}
	TArray<int32> NewIndices;
	NewIndices.Init(INDEX_NONE, Scene.Nodes.Num());
	TArray<FRESceneNode> Retained;
	for (int32 I = 0; I < Scene.Nodes.Num(); ++I)
	{
		if (Keep[I])
		{
			auto& Node = Scene.Nodes[I];
			if (Excluded.Contains(I))
			{
				Node.Meshes.Reset();
				Node.Lights.Reset();
				Node.EnabledChains.Reset();
				Node.NestedScene.Reset();
			}
			NewIndices[I] = Retained.Add(MoveTemp(Node));
		}
	}
	for (auto& Node : Retained)
	{
		if (Node.Parent != INDEX_NONE)
		{
			Node.Parent = NewIndices[Node.Parent];
		}
	}
	Scene.Nodes = MoveTemp(Retained);
}

void RE2UE::ExpandNestedScenes(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding)
{
	auto Warn = [&](const FString& Code, const FString& Path, const FString& Message)
	{ Issue(Out.Result, Code, TEXT("Scene"), Path, Message, NSLOCTEXT("RE2UE", "ReviewSceneImport", "Review the imported level and the reported source dependencies.").ToString(), false); };
	// Each path keeps its own ancestry: the same scene may legitimately occur in different folders.
	TMap<FString, TSharedPtr<FREScene>> ParsedScenes;
	TMap<int32, TArray<FString>> Ancestry;
	const int32 RootNodes = Out.Scene.Nodes.Num();
	for (int32 I = 0; I < RootNodes; ++I)
	{
		if (!Out.Scene.Nodes[I].NestedScene.IsEmpty())
		{
			Ancestry.Add(I, {Out.LogicalPath});
		}
	}
	for (int32 I = 0; I < Out.Scene.Nodes.Num(); ++I)
	{
		const FString Logical = Out.Scene.Nodes[I].NestedScene;
		if (Logical.IsEmpty())
		{
			continue;
		}
		auto Parents = Ancestry.FindChecked(I);
		if (Parents.Contains(Logical))
		{
			Warn(TEXT("SceneReferenceCycle"), Logical, NSLOCTEXT("RE2UE", "SceneReferenceCycle", "A recursive scene reference was skipped. The containing folder is retained.").ToString());
			continue;
		}
		Parents.Add(Logical);
		TSharedPtr<FREScene> Child = ParsedScenes.FindRef(Logical);
		if (!Child)
		{
			FREAssetEntry Entry;
			Entry.Path = Logical;
			Entry.Type = TEXT("scn");
			FString Path, Error;
			if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, Path, Error))
			{
				Warn(TEXT("SceneSourcePath"), Logical, Error);
				continue;
			}
			FREFileStamp Stamp;
			Stamp.Path = Path;
			Stamp.Size = IFileManager::Get().FileSize(*Path);
			Stamp.Modified = IFileManager::Get().GetTimeStamp(*Path);
			Out.Files.Add(Stamp);
			FREDependencyInfo Dependency;
			Dependency.Path = Path;
			Dependency.bRequired = false;
			Dependency.bChecked = true;
			Dependency.bAvailable = Stamp.Size >= 0;
			Out.Result.Dependencies.Add(Dependency);
			TArray<uint8> Bytes;
			Child = MakeShared<FREScene>();
			if (!FFileHelper::LoadFileToArray(Bytes, *Path))
			{
				Warn(TEXT("MissingNestedScene"), Path, NSLOCTEXT("RE2UE", "MissingNestedScene", "Could not read a referenced scene. The containing folder is retained.").ToString());
				continue;
			}
			if (!ReadScene(Bytes, Path, *Child, Error, nullptr, Library.Game == TEXT("RE9")))
			{
				Warn(TEXT("InvalidNestedScene"), Path, Error);
				continue;
			}
			Out.Scene.PreservedRecords.Append(Child->PreservedRecords);
			ParsedScenes.Add(Logical, Child);
		}
		const int32 Offset = Out.Scene.Nodes.Num();
		for (auto Node : Child->Nodes)
		{
			Node.Parent = Node.Parent == INDEX_NONE ? I : Offset + Node.Parent;
			if (!Node.NestedScene.IsEmpty())
			{
				Ancestry.Add(Out.Scene.Nodes.Num(), Parents);
			}
			Out.Scene.Nodes.Add(MoveTemp(Node));
		}
		for (const auto& Pair : Child->UnsupportedComponents)
		{
			Out.Scene.UnsupportedComponents.FindOrAdd(Pair.Key) += Pair.Value;
		}
		for (const auto& Message : Child->Diagnostics)
		{
			Out.Scene.Diagnostics.AddUnique(Message);
		}
	}
}

void RE2UE::PrepareSceneDependencies(FREPreparedAsset& Out, const FREAssetLibrary& Library, const FRESourceBinding& Binding, FREMaterialResolver* Resolver, const FREOperationRequest& Request)
{
	auto Warn = [&](const FString& Code, const FString& Path, const FString& Message)
	{ Issue(Out.Result, Code, TEXT("Scene"), Path, Message, NSLOCTEXT("RE2UE", "ReviewSceneImport", "Review the imported level and the reported source dependencies.").ToString(), false); };
	if (Request.SceneOptions.bExpandNestedScenes)
	{
		ExpandNestedScenes(Out, Library, Binding);
	}
	const auto ChildRequest = SceneDependencyRequest(Request);
	for (auto& Node : Out.Scene.Nodes)
	{
		if (!Request.SceneOptions.bImportMeshes)
		{
			break;
		}
		for (auto& Ref : Node.Meshes)
		{
			if (Ref.Mesh.IsEmpty())
			{
				continue;
			}
			PrepareGroomPhysicsPreset(Out, Library, Binding, Ref.GroomPhysics);
			const FString Identity = SceneMeshIdentity(Ref);
			if (Out.SceneMeshes.Contains(Identity))
			{
				continue;
			}
			FREAssetEntry Entry;
			Entry.Path = Ref.Mesh;
			Entry.Key = Ref.Mesh;
			Entry.Type = FPaths::GetExtension(Ref.Mesh);
			// Reuse is resolved at import time. Scene MI paths include the explicit binding,
			// so a standalone mesh's material cache cannot validate a different scene variant.
			// Validate each dependency, but retain only the metadata needed for target planning.
			// The scene builder reloads one mesh at a time; shared textures decode only once.
			auto Mesh = MakeShared<FREPreparedAsset>(Prepare(Library, Entry, Binding, false, nullptr, Resolver, Ref.Material, true, EREMeshReadMode::Full, false, &ChildRequest));
			Mesh->Mesh.LODs.Empty();
			Mesh->LogicalPath = FPaths::GetPath(Ref.Mesh) / TEXT("Bindings") / FMD5::HashAnsiString(*Identity) / FPaths::GetCleanFilename(Ref.Mesh);
			Out.Files.Append(Mesh->Files);
			for (auto Dependency : Mesh->Result.Dependencies)
			{
				Dependency.bRequired = false;
				Out.Result.Dependencies.Add(MoveTemp(Dependency));
			}
			for (const auto& Pair : Mesh->Result.UsedVersions)
			{
				Out.Result.UsedVersions.Add(Pair.Key, Pair.Value);
			}
			for (const auto& Problem : Mesh->Result.Issues)
			{
				Warn(Problem.Code, Problem.Path, Problem.Message);
			}
			if (Mesh->Result.Outcome != EREItemOutcome::Validated)
			{
				Warn(TEXT("SceneMeshUnavailable"),
				    Ref.Mesh,
				    NSLOCTEXT("RE2UE", "SceneMeshUnavailable", "The mesh could not be prepared. Its scene node will be retained without this mesh component.").ToString());
			}
			Out.SceneMeshes.Add(Identity, MoveTemp(Mesh));
		}
	}
	for (const auto& Message : Out.Scene.Diagnostics)
	{
		Warn(TEXT("SceneApproximation"), Out.Source, Message);
	}
	TArray<FString> Classes;
	Out.Scene.UnsupportedComponents.GetKeys(Classes);
	Classes.Sort();
	for (const auto& Class : Classes)
	{
		Warn(TEXT("UnsupportedSceneComponent"),
		    Class,
		    FText::Format(NSLOCTEXT("RE2UE", "UnsupportedSceneComponentCount", "{0}: {1} source components are not recreated. Their scene nodes are retained."),
		        FText::FromString(Class),
		        FText::AsNumber(Out.Scene.UnsupportedComponents[Class]))
		        .ToString());
	}
}
