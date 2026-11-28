#include "REMaterialResolver.h"
#include "Library/REAssetLibrary.h"
#include "Algo/AllOf.h"
#include "Formats/REBinaryReader.h"
#include "Formats/REDependencyReader.h"
#include "Formats/RESceneReader.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Serialization/BufferArchive.h"

namespace RE2UE
{
	FString MaterialSignature(const FREMaterial& Material)
	{
		// Serialize sorted keys and array lengths so map insertion order does not
		// create false variants. Include every parsed value, not just supported slots.
		FBufferArchive Bytes;
		FString Master = Material.Master;
		uint32 Flags = Material.Flags;
		Bytes << Master << Flags;
		TArray<FString> Keys;
		Material.Textures.GetKeys(Keys);
		Keys.Sort();
		int32 Count = Keys.Num();
		Bytes << Count;
		for (FString& Key : Keys)
		{
			FString Path = Material.Textures.FindChecked(Key);
			Bytes << Key << Path;
		}
		Material.Parameters.GetKeys(Keys);
		Keys.Sort();
		Count = Keys.Num();
		Bytes << Count;
		for (FString& Key : Keys)
		{
			TArray<float> Values = Material.Parameters.FindChecked(Key);
			Bytes << Key << Values;
		}
		FSHAHash Hash;
		FSHA1::HashBuffer(Bytes.GetData(), Bytes.Num(), Hash.Hash);
		return Hash.ToString();
	}

} // namespace RE2UE

namespace
{
	bool RelativeResource(FString& Path)
	{
		Path.ReplaceInline(TEXT("\\"), TEXT("/"));
		Path.ReplaceInline(TEXT("@"), TEXT(""));
		Path.ToLowerInline();
		return !Path.IsEmpty() && !Path.StartsWith(TEXT("/")) && !Path.Contains(TEXT(":")) && !Path.Contains(TEXT(".."));
	}
} // namespace

FREMaterialResolver::FREMaterialResolver(const FString& PlatformRoot, const FREAssetLibrary& InLibrary) : Root(FPaths::ConvertRelativePathToFull(PlatformRoot)), Library(InLibrary)
{
	FPaths::NormalizeDirectoryName(Root);
}

void FREMaterialResolver::BuildIndex()
{
	if (bIndexed)
	{
		return;
	}
	bIndexed = true;
	// DD2 sample profiles: PFB18 and SCN21 share resource count at +8 and
	// resource table at +32. Their RSZ offsets are +48 and +56 respectively.
	TArray<FString> Files;
	const TCHAR* PrefabPattern = Library.Game == TEXT("RE4") ? TEXT("*.pfb.17") : TEXT("*.pfb.18");
	IFileManager::Get().FindFilesRecursive(Files, *Root, Library.Game == TEXT("DMC5") ? TEXT("*.pfb.16") : PrefabPattern, true, false);
	if (Library.Game == TEXT("DMC5"))
	{
		IFileManager::Get().FindFilesRecursive(Files, *Root, TEXT("*.pfb.16.x64"), true, false, false);
	}
	const TCHAR* ScenePattern = Library.Game == TEXT("RE4") ? TEXT("*.scn.20") : TEXT("*.scn.21");
	IFileManager::Get().FindFilesRecursive(Files, *Root, Library.Game == TEXT("DMC5") ? TEXT("*.scn.19") : ScenePattern, true, false, false);
	if (Library.Game == TEXT("RE4"))
	{
		IFileManager::Get().FindFilesRecursive(Files, *Root, TEXT("*.scn.20.x64"), true, false, false);
		IFileManager::Get().FindFilesRecursive(Files, *Root, TEXT("*.pfb.17.x64"), true, false, false);
		IFileManager::Get().FindFilesRecursive(Files, *Root, TEXT("*.pfb.17.stm"), true, false, false);
	}
	Files.Sort();
	for (const FString& Path : Files)
	{
		IndexResources(Path, FPaths::GetCleanFilename(Path).Contains(TEXT(".scn.")));
	}
}

void FREMaterialResolver::IndexResources(const FString& Path, bool bScene)
{
	TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path));
	const bool bPfb16 = Path.EndsWith(TEXT(".pfb.16")) || Path.EndsWith(TEXT(".pfb.16.x64"));
	const int32 HeaderSize = bScene ? 64 : (bPfb16 ? 40 : 56);
	if (!File || File->TotalSize() < HeaderSize)
	{
		Diagnostics.Add(Path + TEXT(": cannot read resource header"));
		return;
	}
	TArray<uint8> Bytes;
	Bytes.SetNumUninitialized(HeaderSize);
	File->Serialize(Bytes.GetData(), HeaderSize);
	FString Error;
	FREBinaryReader Header(Bytes, Path, Error);
	const uint32 Magic = Header.Read<uint32>(0, TEXT("magic"));
	const uint64 MetadataEnd = Header.Read<uint64>(HeaderSize - 8, TEXT("RSZ offset"));
	if (File->IsError() || Magic != (bScene ? 0x004e4353u : 0x00424650u) || MetadataEnd < uint64(HeaderSize) || MetadataEnd > uint64(File->TotalSize()) || MetadataEnd > MAX_int32)
	{
		Diagnostics.Add(Path + TEXT(": invalid resource header or metadata extent"));
		return;
	}
	// Only the metadata preceding RSZ is needed. Do not load scene object data.
	Bytes.SetNumUninitialized(int32(MetadataEnd));
	File->Serialize(Bytes.GetData() + HeaderSize, int64(MetadataEnd) - HeaderSize);
	if (File->IsError())
	{
		Diagnostics.Add(Path + TEXT(": cannot read resource metadata"));
		return;
	}
	TArray<FString> References;
	if (!RE2UE::ReadResourceReferences(Bytes, Path, References, Error))
	{
		Diagnostics.Add(Error);
		return;
	}
	// Owner discovery must not depend on the unrelated MDF version being declared.
	for (FString Resource : References)
	{
		if ((Resource.EndsWith(TEXT(".mesh")) || Resource.EndsWith(TEXT(".stmesh"))) && RelativeResource(Resource))
			Owners.FindOrAdd(Resource).AddUnique(Path);
	}

	if (Library.Game == TEXT("DMC5") || Library.Game == TEXT("RE4"))
	{
		// These scene and prefab tables list resources across all objects. Resolve their renderer pairs on demand.
		return;
	}

	TArray<FString> Meshes, Materials;
	for (FString& Resource : References)
	{
		if (!Resource.EndsWith(TEXT(".mesh")) && !Resource.EndsWith(TEXT(".stmesh")) && !Resource.EndsWith(TEXT(".mdf2")))
		{
			continue;
		}
		if (!RelativeResource(Resource))
		{
			Diagnostics.Add(Path + TEXT(": resource path outside platform root: ") + Resource);
			return;
		}
		if (Resource.EndsWith(TEXT(".mesh")) || Resource.EndsWith(TEXT(".stmesh")))
		{
			Meshes.AddUnique(MoveTemp(Resource));
		}
		else
		{
			FREAssetEntry Reference;
			Reference.Path = Resource;
			Reference.Type = TEXT("mdf2");
			FString Version;
			if (!Library.ResolveVersion(Reference, Version, Error))
			{
				Diagnostics.Add(Path + TEXT(": ") + Error);
				return;
			}
			Materials.AddUnique(Root / (Resource + TEXT(".") + Version));
		}
	}
	if (Meshes.IsEmpty() || Materials.IsEmpty())
	{
		return;
	}
	const int32 Group = ResourceGroups.Num();
	ResourceGroups.Add({MoveTemp(Materials)});
	for (FString& Mesh : Meshes)
	{
		MeshGroups.FindOrAdd(MoveTemp(Mesh)).Add(Group);
	}
}

const FREMaterialResolver::FMaterialIndex& FREMaterialResolver::IndexMaterial(const FString& Path)
{
	if (const FMaterialIndex* Existing = MaterialIndices.Find(Path))
	{
		return *Existing;
	}
	FMaterialIndex& Index = MaterialIndices.Add(Path);
	TArray<uint8> Bytes;
	TArray<FREMaterial> Materials;
	FString Error;
	if (!FFileHelper::LoadFileToArray(Bytes, *Path))
	{
		Diagnostics.Add(Path + TEXT(": referenced material file is unavailable"));
		return Index;
	}
	if (!RE2UE::ReadMdf(Bytes, Path, Materials, Error))
	{
		Diagnostics.Add(Error);
		return Index;
	}
	for (const FREMaterial& Material : Materials)
	{
		Index.Signatures.Add(Material.Name, RE2UE::MaterialSignature(Material));
	}
	return Index;
}

bool FREMaterialResolver::FindRendererMaterials(const FString& Mesh, TSet<FString>& Candidates)
{
	const TArray<FString>* Paths = Owners.Find(Mesh);
	if (!Paths) return false;
	FREAssetEntry Entry;
	Entry.Type = TEXT("mdf2");
	for (const FString& Path : *Paths)
	{
		if (!RendererMaterials.Contains(Path))
		{
			TArray<uint8> Bytes;
			FREScene Scene;
			FString Error;
			if (!FFileHelper::LoadFileToArray(Bytes, *Path) || !RE2UE::ReadScene(Bytes, Path, Scene, Error))
			{
				Diagnostics.Add(Path + TEXT(": could not read renderer material assignments. ") + Error);
				return false;
			}
			auto& Components = RendererMaterials.Add(Path);
			for (const FRESceneNode& Node : Scene.Nodes)
			{
				for (const FRESceneMesh& Renderer : Node.Meshes)
				{
					if (!Renderer.Mesh.IsEmpty()) Components.AddUnique(Renderer.Mesh, Renderer.Material);
				}
			}
		}
		TArray<FString> Materials;
		RendererMaterials.FindChecked(Path).MultiFind(Mesh, Materials);
		for (const FString& Material : Materials)
		{
			FString Version, Error;
			Entry.Path = Material;
			if (Entry.Path.IsEmpty()) return false;
			if (!Library.ResolveVersion(Entry, Version, Error))
			{
				Diagnostics.Add(Path + TEXT(": ") + Error);
				return false;
			}
			Candidates.Add(Root / (Entry.Path + TEXT(".") + Version));
		}
	}
	return !Candidates.IsEmpty();
}

bool FREMaterialResolver::Resolve(
    const FString& MeshSource, const TArray<FString>& MaterialNames, TMap<FString, FREMaterial>& Resolved, TArray<FString>& ChosenSources, TArray<FString>& AmbiguousNames)
{
	Resolved.Reset();
	ChosenSources.Reset();
	AmbiguousNames.Reset();
	BuildIndex();
	FString Mesh = FPaths::ConvertRelativePathToFull(FPaths::GetPath(MeshSource) / FPaths::GetBaseFilename(MeshSource));
	FPaths::MakePathRelativeTo(Mesh, *(Root + TEXT("/")));
	if (!RelativeResource(Mesh))
	{
		Diagnostics.Add(MeshSource + TEXT(": mesh is outside platform root"));
		return false;
	}
	TSet<FString> CandidateSet;
	const bool bRendererPairs = Library.Game == TEXT("DMC5") || Library.Game == TEXT("RE4");
	if (bRendererPairs)
	{
		if (!FindRendererMaterials(Mesh, CandidateSet)) return false;
	}
	else if (const TArray<int32>* Groups = MeshGroups.Find(Mesh))
	{
		for (int32 Group : *Groups)
		{
			for (const FString& Path : ResourceGroups[Group].MaterialPaths) CandidateSet.Add(Path);
		}
	}
	TArray<FString> Candidates = CandidateSet.Array();
	Candidates.Sort();
	TMap<FString, FString> Signatures, Sources;
	for (const FString& Candidate : Candidates)
	{
		const FMaterialIndex& Index = IndexMaterial(Candidate);
		if (!Algo::AllOf(MaterialNames, [&](const FString& Name) { return Index.Signatures.Contains(Name); }))
		{
			// An explicitly assigned variant with missing definitions cannot establish standalone slot consensus.
			if (bRendererPairs) return false;
			continue;
		}
		for (const FString& Name : MaterialNames)
		{
			const FString& Signature = Index.Signatures.FindChecked(Name);
			if (const FString* Previous = Signatures.Find(Name))
			{
				if (*Previous != Signature)
				{
					AmbiguousNames.AddUnique(Name);
				}
			}
			else
			{
				Signatures.Add(Name, Signature);
				Sources.Add(Name, Candidate);
			}
		}
	}
	// Re-read only selected files. Full texture/property maps never remain in
	// the task-wide index, and one MDF can provide several recovered slots.
	TMap<FString, TArray<FString>> Selected;
	for (const auto& Pair : Sources)
	{
		if (!AmbiguousNames.Contains(Pair.Key))
		{
			Selected.FindOrAdd(Pair.Value).Add(Pair.Key);
		}
	}
	for (const auto& Selection : Selected)
	{
		TArray<uint8> Bytes;
		TArray<FREMaterial> Materials;
		FString Error;
		if (!FFileHelper::LoadFileToArray(Bytes, *Selection.Key))
		{
			Diagnostics.Add(Selection.Key + TEXT(": selected material file is unavailable"));
			continue;
		}
		if (!RE2UE::ReadMdf(Bytes, Selection.Key, Materials, Error))
		{
			Diagnostics.Add(Error);
			continue;
		}
		for (FREMaterial& Material : Materials)
		{
			if (Selection.Value.Contains(Material.Name))
			{
				const FString Name = Material.Name;
				Resolved.Add(Name, MoveTemp(Material));
			}
		}
		ChosenSources.Add(Selection.Key);
	}
	ChosenSources.Sort();
	AmbiguousNames.Sort();
	return !Resolved.IsEmpty();
}

TArray<FString> FREMaterialResolver::MeshOwners(const FString& MeshSource)
{
	BuildIndex();
	FString Mesh = FPaths::ConvertRelativePathToFull(FPaths::GetPath(MeshSource) / FPaths::GetBaseFilename(MeshSource));
	FPaths::MakePathRelativeTo(Mesh, *(Root + TEXT("/")));
	if (!RelativeResource(Mesh))
	{
		return {};
	}
	return Owners.FindRef(Mesh);
}
