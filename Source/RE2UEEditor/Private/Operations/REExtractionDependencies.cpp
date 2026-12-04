#include "REExtractionDependencies.h"
#include "REGroomOwnerPreparation.h"
#include "Formats/REDependencyReader.h"
#include "Formats/REModelPartsReader.h"
#include "Formats/RESceneReader.h"
#include "Formats/REMotbankReader.h"
#include "Formats/REMotlistReader.h"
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
	class FExtractionDependencyPlanner
	{
	public:
		FExtractionDependencyPlanner(const FREPakSet& InArchives,
		    const FREAssetLibrary& InLibrary,
		    const FRESourceBinding& Binding,
		    FREPakExtractPlan& InPlan,
		    FREPakWorkState& InState,
		    FREExtractionDependencyReport& InReport,
		    FString& InError)
		    : Archives(InArchives), Library(InLibrary), Plan(InPlan), State(InState), Report(InReport), Error(InError), Prefix(TEXT("natives/") + Binding.Platform.ToLower() + TEXT("/"))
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
			TMap<FString, const FREAssetEntry*> QualifiedMaterials;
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
				if (Entry->Type == TEXT("mdf2") && (!Entry->Platform.IsEmpty() || !Entry->Language.IsEmpty()))
				{
					FString Qualifiers;
					Path.Mid(Prefix.Len() + Entry->Path.Len() + 1).Split(TEXT("."), nullptr, &Qualifiers);
					QualifiedMaterials.Add(Entry->Path.ToLower() + TEXT("|") + Qualifiers, Entry.Get());
				}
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
			auto HasClipDependencies = [](const FString& Path)
			{
				return Path.EndsWith(TEXT(".mot.65")) || Path.EndsWith(TEXT(".mot.983"));
			};
			TArray<FString> Containers;
			for (const FREPakExtractItem& Item : Plan.Items)
			{
				if (HasClipDependencies(Item.ResourcePath) || Item.ResourcePath.Contains(TEXT(".motbank.")) || Item.ResourcePath.Contains(TEXT(".motfsm2.")) || Item.ResourcePath.Contains(TEXT(".fsmv2.")) || Item.ResourcePath.Contains(TEXT(".motlist.")) || IsSceneContainer(Item.ResourcePath) || (Library.Game == TEXT("ONIMUSHA") && Item.ResourcePath.EndsWith(TEXT(".user.3"))))
				{
					Containers.AddUnique(Item.ResourcePath);
				}
				Seen.Add(Item.ResourcePath.ToLower());
				IndexPath(Item.ResourcePath.ToLower());
				if (IsMdf(Item.ResourcePath))
				{
					MaterialsToExpand.Add(Item.ResourcePath.ToLower());
				}
				if (Item.ResourcePath.StartsWith(Prefix) && !Item.ResourcePath.StartsWith(Prefix + TEXT("streaming/")) && (Item.ResourcePath.Contains(TEXT(".mesh.")) || Item.ResourcePath.Contains(TEXT(".stmesh."))))
				{
					Meshes.Add({Item.ResourcePath.ToLower(), {}, {}});
				}
			}
			for (const FString& Path : Plan.MissingPaths)
			{
				Missing.Add(Path.ToLower());
			}
			for (int32 ContainerIndex = 0; ContainerIndex < Containers.Num(); ++ContainerIndex)
			{
				if (Cancelled())
				{
					return false;
				}
				TArray<uint8> Bytes;
				const FString Source = Containers[ContainerIndex];
				FString ContainerError;
				if (!Archives.Read(Source, Bytes, ContainerError))
				{
					Plan.Issues.Add({Source, FString(), ContainerError});
					continue;
				}
				TArray<FString> References;
				const bool bBank = Source.Contains(TEXT(".motbank."));
				const bool bList = Source.Contains(TEXT(".motlist."));
				const bool bScene = IsSceneContainer(Source);
				if (bScene)
				{
					if (!RE2UE::ReadResourceReferences(Bytes, Source, References, ContainerError))
					{
						Plan.Issues.Add({Source, FString(), ContainerError});
						continue;
					}
				}
				else if (Library.Game == TEXT("RE9") && Source.EndsWith(TEXT(".user.3")))
				{
					TSharedPtr<FJsonObject> User;
					if (!RE2UE::ReadRe9FsmUser(Bytes, Source, User, References, ContainerError))
					{
						Plan.Issues.Add({Source, FString(), ContainerError});
						continue;
					}
				}
				else if (Library.Game == TEXT("ONIMUSHA") && Source.EndsWith(TEXT(".user.3")))
				{
					if (!RE2UE::ReadModelPartsDependencies(Bytes, Source, References, ContainerError))
					{
						Plan.Issues.Add({Source, FString(), ContainerError});
						continue;
					}
				}
				else if (bBank)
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
					// This player profile uses a weapon bank alongside the general source bank.
					if (Library.Game == TEXT("PRAGMATA") && Source == Prefix + TEXT("character/animation/ch/ch00/ch0000/motbank/ch0000_emp.motbank.4"))
					{
						References.AddUnique(TEXT("character/animation/ch/ch00/ch0000/motlist/ch0000_wp0000h.motlist"));
					}
					if (Source == Prefix + TEXT("motion/player/common/common.motbank.4"))
					{
						if (Library.Game == TEXT("ONIMUSHA"))
						{
							References.AddUnique(TEXT("motion/player/weapon/plw_katatemove/plw_katatemove.motlist"));
							References.AddUnique(TEXT("motion/player/weapon/plw_ryotemove/plw_ryotemove.motlist"));
						}
						else if (Library.Game == TEXT("MHWILDS"))
						{
							References.AddUnique(TEXT("motion/player/weapon/wp00/wp00_00/wp00_00.motlist"));
							References.AddUnique(TEXT("motion/player/weapon/wp03/wp03_00/wp03_00.motlist"));
						}
					}
				}
				else if (bList)
				{
					FREMotionList List;
					if (!RE2UE::ReadMotlist(Bytes, Source, List, ContainerError))
					{
						Plan.Issues.Add({Source, FString(), ContainerError});
						continue;
					}
					for (const auto& Action : List.ExternalActions) References.AddUnique(Action.ResourcePath);
					References.Append(RE2UE::MotionJointMapPaths(List));
				}
				else if (HasClipDependencies(Source))
				{
					FREMotionClip Clip;
					if (!RE2UE::ReadMot(Bytes, Source, Clip, ContainerError))
					{
						Plan.Issues.Add({Source, FString(), ContainerError});
						continue;
					}
					if (!Clip.JointMapPath.IsEmpty()) References.Add(Clip.JointMapPath.ToLower());
				}
				else
				{
					FREMotionFsm Fsm;
					const FString FsmExtension = TEXT(".fsmv2.");
					const int32 VersionStart = Source.Find(FsmExtension, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
					if (!(VersionStart != INDEX_NONE ? RE2UE::ReadFsmv2(Bytes, Source, FCString::Atoi(*Source + VersionStart + FsmExtension.Len()), Library.Game, Fsm, ContainerError)
					                                 : RE2UE::ReadMotfsm(Bytes, Source, Fsm, ContainerError, Library.Game)))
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
				if (Library.Game == TEXT("ONIMUSHA") && Source.EndsWith(TEXT(".pfb.18")))
				{
					TArray<FString> PartsReferences;
					if (RE2UE::ReadModelPartsDependencies(Bytes, Source, PartsReferences, ContainerError))
						for (const auto& Reference : PartsReferences) References.AddUnique(Reference);
					else Plan.Issues.Add({Source, FString(), ContainerError});
				}

				const FString Costume = FPaths::GetBaseFilename(Source.Mid(Prefix.Len()), false);
				if (bScene && ((Library.Game == TEXT("PRAGMATA") && RE2UE::IsPragmataGroomPrefab(Costume)) || (Library.Game == TEXT("RE9") && RE2UE::IsRE9GroomPrefab(Costume))))
				{
					TArray<FString> BoundMeshes;
					for (const FString& Ref : References)
					{
						if (!Ref.EndsWith(TEXT(".strands"), ESearchCase::IgnoreCase)) continue;
						const FString Mesh = RE2UE::GroomOwnerMesh(Library.Game, Ref);
						if (!Mesh.IsEmpty()) BoundMeshes.AddUnique(Mesh);
					}
					References.Append(BoundMeshes);
				}
				for (FString Path : References)
				{
					Path.ReplaceInline(TEXT("\\"), TEXT("/"));
					Path.ReplaceInline(TEXT("@"), TEXT(""));
					Path.ToLowerInline();
					const FString Type = FPaths::GetExtension(Path);
					FREAssetEntry Dependency;
					Dependency.Path = Path;
					Dependency.Type = Type;
					FString Version, VersionError;
					if (!Library.ResolveVersion(Dependency, Version, VersionError))
					{
						Plan.Issues.Add({Path, FString(), VersionError});
						continue;
					}
					const FString Resource = Prefix + Path + TEXT(".") + Version;
					if (Source.Contains(TEXT(".fsmv2.")) && Type == TEXT("tex") && !Archives.Find(Resource))
					{
						if (const auto* Languages = Library.FindTextureAlternatives(Dependency, Version))
						{
							for (const FString& Language : *Languages)
							{
								const FString Variant = Path + TEXT(".") + Version + TEXT(".") + Language;
								Add(Prefix + Variant, Source, NSLOCTEXT("RE2UE", "FsmTextureVariant", "Localized texture").ToString(), false);
								Add(Prefix + TEXT("streaming/") + Variant, Source, NSLOCTEXT("RE2UE", "ExtractKindStreaming", "Streaming").ToString(), true);
							}
							continue;
						}
					}
					const bool bAlreadySeen = Seen.Contains(Resource);
					Add(Resource, Source, bScene ? TEXT("SCN/PFB") : bBank ? TEXT("MOTBANK") : bList ? TEXT("MOTLIST") : TEXT("MOTFSM2"), false);
					if (!Archives.Find(Resource)) continue;
					IndexPath(Resource);
					if (IsMdf(Resource)) MaterialsToExpand.Add(Resource);
					if ((Type == TEXT("mesh") || Type == TEXT("stmesh")) && !bAlreadySeen) Meshes.Add({Resource, {}, {}});
					const bool bFsmUser = Library.Game == TEXT("RE9") && (Source.Contains(TEXT(".motfsm2.")) || Source.Contains(TEXT(".fsmv2.")));
					if (HasClipDependencies(Resource) || Type == TEXT("motbank") || Type == TEXT("motfsm2") || Type == TEXT("fsmv2") || Type == TEXT("motlist") || Type == TEXT("scn") ||
					    Type == TEXT("pfb") || ((Library.Game == TEXT("ONIMUSHA") || bFsmUser) && Type == TEXT("user")))
					{
						Containers.AddUnique(Resource);
					}
				}
			}
			if (Library.Game == TEXT("RE4") || Library.Game == TEXT("PRAGMATA") || Library.Game == TEXT("RE9"))
			{
				TArray<FString> GroomSources;
				for (const FREPakExtractItem& Item : Plan.Items)
				{
					if (Item.ResourcePath.Contains(TEXT(".strands."))) GroomSources.Add(Item.ResourcePath);
				}
				for (const FMeshDependencies& Mesh : Meshes) GroomSources.Add(Mesh.Path);
				auto AddGroomResource = [&](const FString& Path, const FString& Source) -> FString
				{
					FREAssetEntry Entry;
					Entry.Path = Path;
					Entry.Type = FPaths::GetExtension(Path);
					FString Version, VersionError;
					if (!Library.ResolveVersion(Entry, Version, VersionError))
					{
						Plan.Issues.Add({Path, Source, VersionError});
						return {};
					}
					const FString Resource = Prefix + Path + TEXT(".") + Version;
					Add(Resource, Source, TEXT("Groom"), false);
					if (!Archives.Find(Resource)) return {};
					if (IsMdf(Resource)) MaterialsToExpand.Add(Resource);
					return Resource;
				};
				for (const FString& Source : GroomSources)
				{
					if (Cancelled()) return false;
					const FString Logical = FPaths::GetBaseFilename(Source.Mid(Prefix.Len()), false);
					for (const FString& Path : RE2UE::GroomDependencies(Library.Game, Logical))
					{
						const FString Resource = AddGroomResource(Path, Source);
						if (Resource.IsEmpty() || !Path.EndsWith(TEXT(".pfb"))) continue;
						TArray<uint8> Bytes;
						FString ParseError;
						FREScene Scene;
						if (!Archives.Read(Resource, Bytes, ParseError) ||
						    !RE2UE::ReadScene(Bytes, Resource.Mid(Prefix.Len()), Scene, ParseError, nullptr, Library.Game == TEXT("RE9")))
						{
							Plan.Issues.Add({Resource, Source, ParseError});
							continue;
						}
						for (const auto& Node : Scene.Nodes)
							for (const auto& Renderer : Node.Meshes)
							{
								if (Renderer.Strands.IsEmpty() || !(Renderer.Strands == Logical ||
								    RE2UE::GroomOwnerMesh(Library.Game, Renderer.Strands) == Logical)) continue;
								if (!Renderer.GroomMaterial.IsEmpty()) AddGroomResource(Renderer.GroomMaterial, Resource);
								if (!Renderer.GroomPhysics.Preset.IsEmpty()) AddGroomResource(Renderer.GroomPhysics.Preset, Resource);
							}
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
				const FString MeshMarker = Mesh.Path.Contains(TEXT(".stmesh.")) ? TEXT(".stmesh.") : TEXT(".mesh.");
				FString Stem, MeshSuffix;
				Mesh.Path.Split(MeshMarker, &Stem, &MeshSuffix, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
				FString Qualifiers;
				MeshSuffix.Split(TEXT("."), nullptr, &Qualifiers);
				auto MaterialPath = [&](const FString& Logical, FString& Physical, FString& PathError)
				{
					FREAssetEntry Ref;
					Ref.Type = TEXT("mdf2");
					Ref.Path = Logical;
					if (!Qualifiers.IsEmpty())
					{
						if (const auto* Known = QualifiedMaterials.Find(Logical + TEXT("|") + Qualifiers))
						{
							Ref.Platform = (*Known)->Platform;
							Ref.Language = (*Known)->Language;
						}
						else
						{
							// This qualified sibling has no catalog entry. Only the library declaration applies.
							const FString* Declared = Library.Versions.Find(TEXT("MDF2_VERSION"));
							if (!Declared)
							{
								PathError = TEXT("No declared version for mdf2");
								return false;
							}
							Ref.Version = *Declared;
						}
					}
					FString Version;
					if (!Library.ResolveVersion(Ref, Version, PathError)) return false;
					Physical = Prefix + Logical + TEXT(".") + Version;
					if (!Qualifiers.IsEmpty()) Physical += TEXT(".") + Qualifiers;
					return true;
				};
				TArray<FString> Candidates;
				TArray<FString> CandidatePaths;
				for (const TCHAR* Suffix : {TEXT(""), TEXT("_mat"), TEXT("_v00"), TEXT("_00"), TEXT("_01"), TEXT("_02"), TEXT("_03"), TEXT("_a")})
				{
					CandidatePaths.Add(Stem.Mid(Prefix.Len()) + Suffix + TEXT(".mdf2"));
				}
				// DD2 equipment variants share a male MDF even when the selected mesh is female.
				if (Library.Game == TEXT("DD2") && Stem.EndsWith(TEXT("_f")))
				{
					CandidatePaths.Add(Stem.Mid(Prefix.Len()).LeftChop(2) + TEXT("_m.mdf2"));
				}
				for (const FString& Path : CandidatePaths)
				{
					FString Physical, VersionError;
					if (MaterialPath(Path, Physical, VersionError)) Candidates.Add(Physical);
					else Plan.Issues.Add({Path, FString(), VersionError});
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
							FString Expected, PathError;
							if (!MaterialPath(CandidateStem.Mid(Prefix.Len()) + TEXT(".mdf2"), Expected, PathError))
								Plan.Issues.Add({Candidate, FString(), PathError});
							else if (Candidate == Expected)
								Candidates.AddUnique(Candidate);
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
				const auto& Mesh = Meshes[I];
				// A standalone DMC5 model with competing sibling MDFs needs its renderer owners on disk.
				const int32 MeshExtension = FMath::Max(Mesh.Path.Find(TEXT(".mesh."), ESearchCase::IgnoreCase, ESearchDir::FromEnd), Mesh.Path.Find(TEXT(".stmesh."), ESearchCase::IgnoreCase, ESearchDir::FromEnd));
				const FString Exact = Mesh.Path.Left(MeshExtension) + TEXT(".mdf2.");
				const bool bCompeting = (Library.Game == TEXT("DMC5") || Library.Game == TEXT("RE4")) && Mesh.Candidates.Num() > 1 &&
				    !Mesh.Candidates.ContainsByPredicate([&](const FString& Path) { return Path.StartsWith(Exact); });
				if ((Mesh.Candidates.IsEmpty() || bCompeting) && !Mesh.Names.IsEmpty())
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
					FREAssetEntry TextureEntry;
					TextureEntry.Path = Texture.ToLower();
					TextureEntry.Type = FPaths::GetExtension(Texture).ToLower();
					FString Version, VersionError;
					if (!Library.ResolveVersion(TextureEntry, Version, VersionError))
					{
						Plan.Issues.Add({Texture, FString(), VersionError + TEXT(": ") + Path});
						continue;
					}
					const FString Base = Prefix + Texture.ToLower() + TEXT(".") + Version;
					Add(Base, Path, NSLOCTEXT("RE2UE", "ExtractKindTexture", "Texture").ToString(), false);
					if (TextureEntry.Type == TEXT("tex"))
					{
						Add(Prefix + TEXT("streaming/") + Texture.ToLower() + TEXT(".") + Version, Path, NSLOCTEXT("RE2UE", "ExtractKindStreaming", "Streaming").ToString(), true);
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
		FString Prefix;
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
		bool IsSceneContainer(const FString& Path) const
		{
			return Path.EndsWith(TEXT(".pfb.18")) || Path.EndsWith(TEXT(".scn.21")) || (Library.Game == TEXT("RE9") && Path.EndsWith(TEXT(".pfb.18.x64"))) ||
			    (Library.Game == TEXT("RE4") && (Path.EndsWith(TEXT(".pfb.17")) || Path.EndsWith(TEXT(".pfb.17.x64")) || Path.EndsWith(TEXT(".pfb.17.stm")) || Path.EndsWith(TEXT(".scn.20")) || Path.EndsWith(TEXT(".scn.20.x64")))) ||
			    (Library.Game == TEXT("DMC5") && (Path.EndsWith(TEXT(".pfb.16")) || Path.EndsWith(TEXT(".pfb.16.x64")) || Path.EndsWith(TEXT(".scn.19"))));
		}
		static bool IsMdf(const FString& Path)
		{
			// The MDF reader validates the version and reports unsupported input.
			return FPaths::GetCleanFilename(Path).Contains(TEXT(".mdf2."));
		}
		void IndexPath(const FString& Path)
		{
			if (IsMdf(Path))
			{
				MaterialsByFolder.FindOrAdd(FPaths::GetPath(Path)).AddUnique(Path);
			}
			if (IsSceneContainer(Path))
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
			TMap<int32, TArray<FString>> RendererCandidates;
			TSet<int32> IncompleteRenderers;
			TArray<FString> Sources = ResourceFiles.Array();
			Sources.Sort();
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
					const FString Type = FPaths::GetExtension(Reference);
					if (Type != TEXT("mesh") && Type != TEXT("stmesh") && Type != TEXT("mdf2")) continue;
					FREAssetEntry Entry;
					Entry.Path = Reference;
					Entry.Type = Type;
					FString Version, VersionError;
					if (!Library.ResolveVersion(Entry, Version, VersionError))
					{
						Plan.Issues.Add({Reference, FString(), VersionError});
						continue;
					}
					if (Type == TEXT("mesh") || Type == TEXT("stmesh"))
					{
						if (const int32* Index = Unresolved.Find(Prefix + Reference + TEXT(".") + Version))
						{
							MatchingMeshes.AddUnique(*Index);
						}
					}
					else if (Reference.EndsWith(TEXT(".mdf2")))
					{
						Candidates.AddUnique(Prefix + Reference + TEXT(".") + Version);
					}
				}
				if (Library.Game == TEXT("DMC5") || Library.Game == TEXT("RE4"))
				{
					if (MatchingMeshes.IsEmpty()) continue;
					FREScene Container;
					if (!RE2UE::ReadScene(Bytes, Source, Container, ReadError))
					{
						Plan.Issues.Add({Source, FString(), ReadError});
						for (int32 Index : MatchingMeshes) IncompleteRenderers.Add(Index);
						continue;
					}
					for (const FRESceneNode& Node : Container.Nodes)
					{
						for (const FRESceneMesh& Renderer : Node.Meshes)
						{
							if (Renderer.Mesh.IsEmpty()) continue;
							for (int32 Index : MatchingMeshes)
							{
								const auto& Mesh = Meshes[Index];
								if (!Mesh.Path.StartsWith(Prefix + Renderer.Mesh + TEXT("."))) continue;
								const FString* Assigned = Candidates.FindByPredicate([&](const FString& Path)
								{
									return !Renderer.Material.IsEmpty() && Path.StartsWith(Prefix + Renderer.Material + TEXT("."));
								});
								if (Assigned && Archives.Find(*Assigned) && Matches(*Assigned, Mesh.Names))
									RendererCandidates.FindOrAdd(Index).AddUnique(*Assigned);
								else
									IncompleteRenderers.Add(Index);
							}
						}
					}
					Add(Source, FString::JoinBy(MatchingMeshes, TEXT(", "), [&](int32 I) { return Meshes[I].Path; }),
					    NSLOCTEXT("RE2UE", "ExtractKindReferences", "Resource references").ToString(), false);
					continue;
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
			for (auto& Pair : RendererCandidates)
			{
				if (!IncompleteRenderers.Contains(Pair.Key)) Meshes[Pair.Key].Candidates = MoveTemp(Pair.Value);
				else for (const FString& Path : Pair.Value) Meshes[Pair.Key].Candidates.AddUnique(Path);
			}
			return true;
		}
	};
} // namespace

bool RE2UE::AddExtractionDependencies(const FREPakSet& Archives,
    const FREAssetLibrary& Library,
    const FRESourceBinding& Binding,
    const TArray<FString>& SupplementPaths,
    FREPakExtractPlan& Plan,
    FREPakWorkState& State,
    FREExtractionDependencyReport& Report,
    FString& Error)
{
	return FExtractionDependencyPlanner(Archives, Library, Binding, Plan, State, Report, Error).Run(Binding, SupplementPaths);
}

bool RE2UE::AddMaterialTextureDependencies(const FREPakSet& Archives, const FString& TextureVersion, const FString& Platform, FREPakExtractPlan& Plan, FREPakWorkState& State, FString& Error)
{
	FREAssetLibrary Library;
	Library.Versions.Add(TEXT("TEX_VERSION"), TextureVersion);
	FRESourceBinding Binding;
	Binding.Platform = Platform;
	FREExtractionDependencyReport Report;
	return AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error);
}
