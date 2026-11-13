#include "REExtractionDependencies.h"
#include "Formats/REDependencyReader.h"
#include "Formats/REMotbankReader.h"
#include "Formats/REMotfsmReader.h"
#include "Formats/REFormats.h"
#include "Library/REAssetLibrary.h"
#include "Operations/REMaterialResolver.h"
#include "RE2UETypes.h"
#include "Misc/Paths.h"

namespace
{
	struct FMaterialDependencies
	{
		TMap<FString, FString> Signatures;
		TSet<FString> Textures;
		bool bReadable = false;
	};
	struct FMeshDependencies
	{
		FString Path;
		TArray<FString> Names, Candidates;
	};

	// One preview owns this index. Persist only discovered paths, never stale bindings.
	class FDD2DependencyPlanner
	{
	public:
		FDD2DependencyPlanner(const FREPakSet& InArchives,
		    const FREAssetLibrary& InLibrary,
		    const FRESourceBinding& Binding,
		    FREPakExtractPlan& InPlan,
		    FREPakWorkState& InState,
		    FREExtractionDependencyReport& InReport,
		    FString& InError)
		    : Archives(InArchives), Library(InLibrary), Plan(InPlan), State(InState), Report(InReport), Error(InError), Prefix(TEXT("natives/") + Binding.Platform.ToLower() + TEXT("/")),
		      MdfVersion(Library.Versions.FindRef(TEXT("MDF2_VERSION")))
		{
		}

		bool Run(const FRESourceBinding& Binding, const TArray<FString>& SupplementPaths)
		{
			Report = {};
			Error.Reset();
			if (Cancelled())
			{
				return false;
			}
			for (const auto& Entry : Library.Entries)
			{
				if (Cancelled())
				{
					return false;
				}
				FString Path, PathError;
				if (!Library.SourcePath(*Entry, Binding.Root, Binding.Platform, Path, PathError))
				{
					continue;
				}
				FPaths::MakePathRelativeTo(Path, *(Binding.Root / TEXT("")));
				Path.ToLowerInline();
				Catalog.Add(Path);
				IndexPath(Path);
			}
			for (const FString& Path : SupplementPaths)
			{
				FString Normalized, PathError;
				if (!FREPakArchive::ValidateResourcePath(Path, Normalized, PathError) || !Normalized.ToLower().StartsWith(Prefix))
				{
					Plan.Issues.Add({Path, FString(), PathError.IsEmpty() ? TEXT("Supplemental path belongs to another platform") : PathError});
					continue;
				}
				IndexPath(Normalized.ToLower());
			}
			TArray<FString> MotionContainers;
			for (const FREPakExtractItem& Item : Plan.Items)
			{
				if (Item.ResourcePath.EndsWith(TEXT(".motbank.4")) || Item.ResourcePath.EndsWith(TEXT(".motfsm2.45")))
				{
					MotionContainers.AddUnique(Item.ResourcePath);
				}
				Seen.Add(Item.ResourcePath.ToLower());
				IndexPath(Item.ResourcePath.ToLower());
				if (IsMdf(Item.ResourcePath))
				{
					MaterialsToExpand.Add(Item.ResourcePath.ToLower());
				}
				if (Item.ResourcePath.StartsWith(Prefix) && !Item.ResourcePath.StartsWith(Prefix + TEXT("streaming/")) && Item.ResourcePath.Contains(TEXT(".mesh.")))
				{
					Meshes.Add({Item.ResourcePath.ToLower(), {}, {}});
				}
			}
			for (const FString& Path : Plan.MissingPaths)
			{
				Missing.Add(Path.ToLower());
			}
			for (int32 ContainerIndex = 0; ContainerIndex < MotionContainers.Num(); ++ContainerIndex)
			{
				if (Cancelled())
				{
					return false;
				}
				TArray<uint8> Bytes;
				const FString Source = MotionContainers[ContainerIndex];
				FString ContainerError;
				if (!Archives.Read(Source, Bytes, ContainerError))
				{
					Plan.Issues.Add({Source, FString(), ContainerError});
					continue;
				}
				TArray<FString> References;
				const bool bBank = Source.EndsWith(TEXT(".motbank.4"));
				if (bBank)
				{
					FREMotionBank Bank;
					if (!RE2UE::ReadMotbank(Bytes, Source, Bank, ContainerError))
					{
						Plan.Issues.Add({Source, FString(), ContainerError});
						continue;
					}
					for (const auto& Entry : Bank.Entries)
					{
						References.AddUnique(Entry.Path);
					}
					if (!Bank.UserVariables.IsEmpty())
					{
						References.AddUnique(Bank.UserVariables);
					}
					if (!Bank.JointMap.IsEmpty())
					{
						References.AddUnique(Bank.JointMap);
					}
				}
				else
				{
					FREMotionFsm Fsm;
					if (!RE2UE::ReadMotfsm(Bytes, Source, Fsm, ContainerError))
					{
						Plan.Issues.Add({Source, FString(), ContainerError});
						continue;
					}
					References = MoveTemp(Fsm.ResourcePaths);
					for (const auto& Node : Fsm.Nodes)
					{
						if (!Node.ReferenceTree.IsEmpty())
						{
							References.AddUnique(Node.ReferenceTree);
						}
					}
					// DD2 ch00 locomotion profile dependencies are supplied by the game setup,
					// not by the generic MOTFSM2 resource table.
					if (Library.Game == TEXT("DD2") && Source == Prefix + TEXT("appsystem/ch/ch000/motionfsm/ch000000.motfsm2.45"))
					{
						References.AddUnique(TEXT("appsystem/ch/common/human/motionbank/humancommon.motbank"));
						References.AddUnique(TEXT("appsystem/ch/ch000/motionfsm/ch000000_upperbody.motfsm2"));
					}
				}
				for (const FString& Path : References)
				{
					const FString Type = FPaths::GetExtension(Path);
					const FString* Version = Library.Versions.Find(Type.ToUpper() + TEXT("_VERSION"));
					if (!Version)
					{
						Plan.Issues.Add({Path, FString(), TEXT("No declared version for ") + Type});
						continue;
					}
					const FString Resource = Prefix + Path + TEXT(".") + *Version;
					Add(Resource, Source, bBank ? TEXT("MOTBANK") : TEXT("MOTFSM2"), false);
					if ((Type == TEXT("motbank") || Type == TEXT("motfsm2")) && Archives.Find(Resource))
					{
						MotionContainers.AddUnique(Resource);
					}
				}
			}
			for (FMeshDependencies& Mesh : Meshes)
			{
				if (Cancelled())
				{
					return false;
				}
				Add(Prefix + TEXT("streaming/") + Mesh.Path.Mid(Prefix.Len()), Mesh.Path, NSLOCTEXT("RE2UE", "ExtractKindStreaming", "Streaming").ToString(), true);
				TArray<uint8> Bytes;
				FString MeshError;
				if (!Archives.Read(Mesh.Path, Bytes, MeshError) || !RE2UE::ReadMeshMaterialNames(Bytes, Mesh.Path, Mesh.Names, MeshError))
				{
					Plan.Issues.Add({Mesh.Path, FString(), MeshError});
					continue;
				}
				if (MdfVersion.IsEmpty())
				{
					continue;
				}
				const FString Stem = Mesh.Path.Left(Mesh.Path.Find(TEXT(".mesh.")));
				TArray<FString> Candidates;
				for (const TCHAR* Suffix : {TEXT(""), TEXT("_mat"), TEXT("_v00"), TEXT("_00"), TEXT("_01"), TEXT("_02"), TEXT("_03"), TEXT("_a")})
				{
					Candidates.Add(Stem + Suffix + TEXT(".mdf2.") + MdfVersion);
				}
				// DD2 equipment variants share a male MDF even when the selected mesh is female.
				if (Stem.EndsWith(TEXT("_f")))
				{
					Candidates.Add(Stem.LeftChop(2) + TEXT("_m.mdf2.") + MdfVersion);
				}
				if (const TArray<FString>* Nearby = MaterialsByFolder.Find(FPaths::GetPath(Mesh.Path)))
				{
					const bool bSpecificName = Mesh.Names.ContainsByPredicate([](const FString& Name)
					{ return !Name.StartsWith(TEXT("lambert")) && !Name.StartsWith(TEXT("blinn")) && !Name.StartsWith(TEXT("Material")) && Name != TEXT("sg_aggregate_mat"); });
					for (const FString& Candidate : *Nearby)
					{
						const FString CandidateStem = Candidate.Left(Candidate.Find(TEXT(".mdf2.")));
						// Match import's sibling eligibility: generic names alone do not identify a material.
						if (bSpecificName || CandidateStem == Stem || CandidateStem.StartsWith(Stem + TEXT("_")))
						{
							Candidates.Add(Candidate);
						}
					}
				}
				for (const FString& Candidate : Candidates)
				{
					if (Cancelled())
					{
						return false;
					}
					if (Archives.Find(Candidate) && Matches(Candidate, Mesh.Names))
					{
						Mesh.Candidates.AddUnique(Candidate);
					}
				}
			}
			TMap<FString, int32> Unresolved;
			for (int32 I = 0; I < Meshes.Num(); ++I)
			{
				if (Meshes[I].Candidates.IsEmpty() && !Meshes[I].Names.IsEmpty())
				{
					Unresolved.Add(Meshes[I].Path, I);
				}
			}
			if (!Unresolved.IsEmpty() && !ScanAssociations(Unresolved))
			{
				return false;
			}
			for (const FMeshDependencies& Mesh : Meshes)
			{
				if (Cancelled())
				{
					return false;
				}
				if (Mesh.Candidates.IsEmpty())
				{
					++Report.UnresolvedMeshes;
					const FString Message = NSLOCTEXT("RE2UE", "ExtractMaterialUnresolved", "No material definition with matching names was found.").ToString();
					Report.Records.Add({Mesh.Path, Mesh.Path, NSLOCTEXT("RE2UE", "ExtractKindMesh", "Mesh").ToString(), Message, Catalog.Contains(Mesh.Path)});
					Plan.Issues.Add({Mesh.Path, FString(), Message});
					continue;
				}
				TMap<FString, FString> Signatures;
				bool bAmbiguous = false;
				for (const FString& Candidate : Mesh.Candidates)
				{
					const FMaterialDependencies& Material = ReadMaterial(Candidate);
					for (const FString& Name : Mesh.Names)
					{
						const FString& Signature = Material.Signatures.FindChecked(Name);
						if (const FString* Previous = Signatures.Find(Name))
						{
							bAmbiguous |= *Previous != Signature;
						}
						else
						{
							Signatures.Add(Name, Signature);
						}
					}
					Add(Candidate, Mesh.Path, NSLOCTEXT("RE2UE", "ExtractKindMaterial", "Material").ToString(), false);
					MaterialsToExpand.Add(Candidate);
				}
				if (bAmbiguous)
				{
					++Report.AmbiguousMeshes;
					const FString Message =
					    NSLOCTEXT("RE2UE", "ExtractMaterialAmbiguous", "Multiple material definitions match. All candidates are included; the binding remains unresolved.").ToString();
					Report.Records.Add({Mesh.Path, Mesh.Path, NSLOCTEXT("RE2UE", "ExtractKindMesh", "Mesh").ToString(), Message, Catalog.Contains(Mesh.Path)});
					Plan.Issues.Add({Mesh.Path, FString(), Message});
				}
			}
			for (const FString& Path : MaterialsToExpand)
			{
				if (Cancelled())
				{
					return false;
				}
				const FMaterialDependencies& Material = ReadMaterial(Path);
				for (const FString& Texture : Material.Textures)
				{
					if (Cancelled())
					{
						return false;
					}
					const FString Type = FPaths::GetExtension(Texture).ToUpper();
					const FString* Version = Library.Versions.Find(Type + TEXT("_VERSION"));
					if (!Version)
					{
						Plan.Issues.Add({Texture, FString(), TEXT("No declared version for material resource type ") + Type + TEXT(": ") + Path});
						continue;
					}
					const FString Base = Prefix + Texture.ToLower() + TEXT(".") + *Version;
					Add(Base, Path, NSLOCTEXT("RE2UE", "ExtractKindTexture", "Texture").ToString(), false);
					if (Type == TEXT("TEX"))
					{
						Add(Prefix + TEXT("streaming/") + Texture.ToLower() + TEXT(".") + *Version, Path, NSLOCTEXT("RE2UE", "ExtractKindStreaming", "Streaming").ToString(), true);
					}
				}
			}
			Report.DiscoveredPaths = Discovered.Array();
			Report.DiscoveredPaths.Sort();
			return !Cancelled();
		}

	private:
		const FREPakSet& Archives;
		const FREAssetLibrary& Library;
		FREPakExtractPlan& Plan;
		FREPakWorkState& State;
		FREExtractionDependencyReport& Report;
		FString& Error;
		FString Prefix, MdfVersion;
		TSet<FString> Catalog, Seen, Missing, Discovered, ResourceFiles, MaterialsToExpand;
		TMap<FString, TArray<FString>> MaterialsByFolder;
		TMap<FString, FMaterialDependencies> MaterialCache;
		TArray<FMeshDependencies> Meshes;

		bool Cancelled()
		{
			if (!State.bCancel.load())
			{
				return false;
			}
			Error = NSLOCTEXT("RE2UE", "ExtractDependencyCancelled", "Dependency scan cancelled.").ToString();
			return true;
		}
		static bool IsMdf(const FString& Path)
		{
			return Path.EndsWith(TEXT(".mdf2.40")) || Path.EndsWith(TEXT(".mdf2.51"));
		}
		void IndexPath(const FString& Path)
		{
			if (IsMdf(Path))
			{
				MaterialsByFolder.FindOrAdd(FPaths::GetPath(Path)).AddUnique(Path);
			}
			if (Path.EndsWith(TEXT(".pfb.18")) || Path.EndsWith(TEXT(".scn.21")))
			{
				ResourceFiles.Add(Path);
			}
		}
		const FMaterialDependencies& ReadMaterial(const FString& Path)
		{
			if (const FMaterialDependencies* Existing = MaterialCache.Find(Path))
			{
				return *Existing;
			}
			FMaterialDependencies& Result = MaterialCache.Add(Path);
			TArray<uint8> Bytes;
			TArray<FREMaterial> Materials;
			FString ReadError;
			if (!Archives.Read(Path, Bytes, ReadError) || !RE2UE::ReadMdf(Bytes, Path, Materials, ReadError))
			{
				Plan.Issues.Add({Path, FString(), ReadError});
				Report.Records.Add({Path, FString(), NSLOCTEXT("RE2UE", "ExtractKindMaterial", "Material").ToString(), ReadError, Catalog.Contains(Path)});
				return Result;
			}
			for (const FREMaterial& Material : Materials)
			{
				Result.Signatures.Add(Material.Name, RE2UE::MaterialSignature(Material));
				for (const auto& Texture : Material.Textures)
				{
					Result.Textures.Add(Texture.Value);
				}
			}
			Result.bReadable = true;
			return Result;
		}
		bool Matches(const FString& Path, const TArray<FString>& Names)
		{
			const FMaterialDependencies& Material = ReadMaterial(Path);
			if (!Material.bReadable || Names.IsEmpty())
			{
				return false;
			}
			for (const FString& Name : Names)
			{
				if (!Material.Signatures.Contains(Name))
				{
					return false;
				}
			}
			return true;
		}
		void Add(const FString& Path, const FString& ReferencedBy, const FString& Kind, bool bOptional)
		{
			FString Normalized, PathError;
			if (!FREPakArchive::ValidateResourcePath(Path, Normalized, PathError))
			{
				Plan.Issues.Add({Path, FString(), PathError});
				return;
			}
			Normalized.ToLowerInline();
			FString PakPath;
			const FREPakEntry* Entry = Archives.Find(Normalized, &PakPath);
			if (!Entry && bOptional)
			{
				return;
			}
			FString Status;
			if (!Entry)
			{
				Status = NSLOCTEXT("RE2UE", "ExtractDependencyMissing", "Missing from selected archives").ToString();
				if (!Missing.Contains(Normalized))
				{
					Missing.Add(Normalized);
					Plan.MissingPaths.Add(Normalized);
					++Report.MissingFiles;
					Plan.Issues.Add({Normalized, FString(), Status + TEXT(": ") + ReferencedBy});
				}
			}
			else
			{
				if (!Catalog.Contains(Normalized))
				{
					Discovered.Add(Normalized);
				}
				if (Seen.Contains(Normalized))
				{
					Status = NSLOCTEXT("RE2UE", "ExtractDependencyIncluded", "Included").ToString();
				}
				else
				{
					Seen.Add(Normalized);
					Plan.Items.Add({Normalized, PakPath, *Entry});
					Plan.TotalBytes += Entry->UncompressedSize;
					++Report.AddedFiles;
					Status = NSLOCTEXT("RE2UE", "ExtractDependencyAdded", "Added").ToString();
				}
			}
			Report.Records.Add({Normalized, ReferencedBy, Kind, Status, Catalog.Contains(Normalized)});
		}
		bool ScanAssociations(const TMap<FString, int32>& Unresolved)
		{
			TArray<FString> Sources = ResourceFiles.Array();
			Sources.Sort();
			const FString MeshVersion = Library.Versions.FindRef(TEXT("MESH_VERSION"));
			for (const FString& Source : Sources)
			{
				if (Cancelled())
				{
					return false;
				}
				if (!Archives.Find(Source))
				{
					continue;
				}
				TArray<uint8> Bytes;
				TArray<FString> References;
				FString ReadError;
				if (!Archives.Read(Source, Bytes, ReadError) || !RE2UE::ReadResourceReferences(Bytes, Source, References, ReadError))
				{
					Plan.Issues.Add({Source, FString(), ReadError});
					continue;
				}
				TArray<int32> MatchingMeshes;
				TArray<FString> Candidates;
				for (FString Reference : References)
				{
					Reference.ReplaceInline(TEXT("\\"), TEXT("/"));
					Reference.ReplaceInline(TEXT("@"), TEXT(""));
					Reference.ToLowerInline();
					if (Reference.EndsWith(TEXT(".mesh")))
					{
						if (const int32* Index = Unresolved.Find(Prefix + Reference + TEXT(".") + MeshVersion))
						{
							MatchingMeshes.AddUnique(*Index);
						}
					}
					else if (Reference.EndsWith(TEXT(".mdf2")))
					{
						Candidates.AddUnique(Prefix + Reference + TEXT(".") + MdfVersion);
					}
				}
				bool bUsed = false;
				for (int32 Index : MatchingMeshes)
				{
					for (const FString& Candidate : Candidates)
					{
						if (Cancelled())
						{
							return false;
						}
						if (Archives.Find(Candidate) && Matches(Candidate, Meshes[Index].Names))
						{
							Meshes[Index].Candidates.AddUnique(Candidate);
							bUsed = true;
						}
					}
				}
				// The import resolver needs the co-reference evidence on disk as well as the MDF.
				if (bUsed)
				{
					Add(Source,
					    FString::JoinBy(MatchingMeshes, TEXT(", "), [&](int32 I) { return Meshes[I].Path; }),
					    NSLOCTEXT("RE2UE", "ExtractKindReferences", "Resource references").ToString(),
					    false);
				}
			}
			return true;
		}
	};
} // namespace

bool RE2UE::AddDD2ExtractionDependencies(const FREPakSet& Archives,
    const FREAssetLibrary& Library,
    const FRESourceBinding& Binding,
    const TArray<FString>& SupplementPaths,
    FREPakExtractPlan& Plan,
    FREPakWorkState& State,
    FREExtractionDependencyReport& Report,
    FString& Error)
{
	return FDD2DependencyPlanner(Archives, Library, Binding, Plan, State, Report, Error).Run(Binding, SupplementPaths);
}

bool RE2UE::AddDD2MaterialTextureDependencies(const FREPakSet& Archives, const FString& TextureVersion, const FString& Platform, FREPakExtractPlan& Plan, FREPakWorkState& State, FString& Error)
{
	FREAssetLibrary Library;
	Library.Versions.Add(TEXT("TEX_VERSION"), TextureVersion);
	FRESourceBinding Binding;
	Binding.Platform = Platform;
	FREExtractionDependencyReport Report;
	return AddDD2ExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error);
}
