#include "REValidation.h"
#include "REMaterialSurface.h"
#include "REMaterialResolver.h"
#include "REScenePreparation.h"
#include "Import/RETextureDecoder.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "ObjectTools.h"

void RE2UE::Issue(FREItemResult& Result, const FString& Code, const FString& Stage, const FString& Path, const FString& Message, const FString& Action, bool bBlocking)
{
	FREIssue I;
	I.Code = Code;
	I.Stage = Stage;
	I.Path = Path;
	I.Message = Message;
	I.Action = Action;
	Result.Issues.Add(MoveTemp(I));
	if (bBlocking)
	{
		Result.Check = ERECheckState::Blocked;
		Result.Outcome = EREItemOutcome::Failed;
	}
	else if (Result.Check != ERECheckState::Blocked)
	{
		Result.Check = ERECheckState::Warning;
	}
}

FString RE2UE::TargetPackage(const FREOperationRequest& Request, const FString& LogicalPath, const FString& Prefix)
{
	FString Directory = Request.Mode == EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot / FPaths::GetPath(LogicalPath);
	TArray<FString> Parts;
	Directory.ParseIntoArray(Parts, TEXT("/"), true);
	Directory.Reset();
	for (auto& Part : Parts)
	{
		Directory += TEXT("/") + ObjectTools::SanitizeObjectName(Part);
	}
	return Directory / (Prefix + ObjectTools::SanitizeObjectName(FPaths::GetBaseFilename(LogicalPath)));
}

FREPreparedAsset RE2UE::Prepare(
    const FREAssetLibrary& Library, const FREAssetEntry& Entry, const FRESourceBinding& Binding, bool bDecode, const FREPrepareReuse* Reuse, FREMaterialResolver* MaterialResolver, const FString& ExplicitMdf)
{
	FREPreparedAsset Out;
	Out.Result.Key = Entry.Key;
	Out.Type = Entry.Type;
	Out.LogicalPath = Entry.Path;
	bool bOptionalDependency = false;
	auto Block = [&](const FString& Code, const FString& Path, const FString& Message)
	{
		Issue(Out.Result,
		    Code,
		    TEXT("Validate"),
		    Path,
		    Message,
		    NSLOCTEXT("RE2UE", "FixTheSourceOrBindingThenValidateAgain", "Fix the source or binding, then validate again").ToString(),
		    !bOptionalDependency);
	};
	if (Entry.Type != TEXT("mesh") && Entry.Type != TEXT("mdf2") && Entry.Type != TEXT("tex") && Entry.Type != TEXT("motlist") &&
		Entry.Type != TEXT("chain") && Entry.Type != TEXT("chain2") && Entry.Type != TEXT("scn"))
	{
		Block(TEXT("UnsupportedType"), Entry.Path, NSLOCTEXT("RE2UE", "ThisResourceTypeIsNotSupportedInTheFirst", "This resource type is not supported in the first pass").ToString());
		Out.Result.Check = ERECheckState::Unsupported;
		return Out;
	}
	if (Binding.Root.IsEmpty())
	{
		Out.Result.Source = ERESourceState::Unconfigured;
		Block(TEXT("Unconfigured"), Entry.Path, NSLOCTEXT("RE2UE", "BindAnExistingExtractedFolder", "Bind an existing extracted folder").ToString());
		return Out;
	}
	if (Binding.LibraryId != Library.Id || Binding.Game != Library.Game || Binding.Platform != TEXT("stm"))
	{
		Block(TEXT("BindingMismatch"),
		    Binding.Root,
		    NSLOCTEXT("RE2UE", "LibraryGameOrPlatformBindingMismatchTheFirstPass", "Library, game or platform binding mismatch; the first pass supports DD2 / stm").ToString());
		return Out;
	}
	if (Library.Game != TEXT("DD2"))
	{
		Block(TEXT("UnsupportedProfile"), Entry.Path, NSLOCTEXT("RE2UE", "SupportedGameValidation", "Validation is currently supported for Dragon's Dogma 2 assets.").ToString());
		Out.Result.Check = ERECheckState::Unsupported;
		return Out;
	}
	FString Error;
	if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, Out.Source, Error))
	{
		Block(TEXT("SourcePath"), Entry.Path, Error);
		return Out;
	}
	auto Read = [&](const FString& Path, TArray<uint8>& Bytes) -> bool
	{
		FREFileStamp Stamp;
		Stamp.Path = Path;
		Stamp.Size = IFileManager::Get().FileSize(*Path);
		Stamp.Modified = IFileManager::Get().GetTimeStamp(*Path);
		Out.Files.Add(Stamp);
		FREDependencyInfo Dependency;
		Dependency.Path = Path;
		Dependency.bRequired = !bOptionalDependency;
		Dependency.bChecked = true;
		Dependency.bAvailable = Stamp.Size >= 0;
		Dependency.Reason =
		    Dependency.bAvailable ? NSLOCTEXT("RE2UE", "SourceFileFound", "Source file found.").ToString() : NSLOCTEXT("RE2UE", "SourceFileNotFound", "Source file not found.").ToString();
		Out.Result.Dependencies.Add(MoveTemp(Dependency));
		if (Stamp.Size < 0)
		{
			Block(TEXT("MissingSource"),
			    Path,
			    NSLOCTEXT("RE2UE", "TheSpecifiedFileVersionIsMissingOtherVersionsWill", "The specified file version is missing; other versions will not be used automatically").ToString());
			return false;
		}
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			Block(TEXT("ReadFailed"), Path, NSLOCTEXT("RE2UE", "CouldNotReadTheSourceFile", "Could not read the source file").ToString());
			return false;
		}
		for (const auto& Version : Library.Versions)
		{
			const FString Extension = Version.Key.LeftChop(8).ToLower();
			if (Path.Contains(TEXT(".") + Extension + TEXT(".") + Version.Value))
			{
				Out.Result.UsedVersions.Add(Version.Key, Version.Value);
			}
		}
		return true;
	};
	TArray<uint8> Bytes;
	if (!Read(Out.Source, Bytes))
	{
		Out.Result.Source = ERESourceState::Missing;
		return Out;
	}
	Out.Result.Source = ERESourceState::Available;
	Out.Result.Check = ERECheckState::Passed;
	if (Entry.Type == TEXT("scn"))
	{
		if (!ReadScene(Bytes, Out.Source, Out.Scene, Error))
		{
			Block(TEXT("InvalidScene"), Out.Source, Error); return Out;
		}
		PrepareSceneDependencies(Out, Library, Binding, bDecode, MaterialResolver);
		Out.Result.Outcome = EREItemOutcome::Validated;
		return Out;
	}
	if (Entry.Type == TEXT("chain") || Entry.Type == TEXT("chain2"))
	{
		if (!ReadChain(Bytes, Out.Source, Out.Chain, Error))
		{
			Block(TEXT("InvalidChain"), Out.Source, Error);
			return Out;
		}
		for (const auto& Diagnostic : Out.Chain.Diagnostics)
		{
			Issue(Out.Result, TEXT("ChainDiagnostic"), TEXT("Physics"), Out.Source, Diagnostic.Message,
				NSLOCTEXT("RE2UE", "ReviewChainDiagnostic", "Review the reported chain data. Other supported chains can still be imported.").ToString(), false);
		}
		if (Out.Chain.Groups.IsEmpty())
		{
			Block(TEXT("NoChainGroups"), Out.Source,
				NSLOCTEXT("RE2UE", "NoSupportedChainGroups", "This file contains no supported bone chains to import.").ToString());
			return Out;
		}
		Issue(Out.Result, TEXT("ChainNativeApproximation"), TEXT("Physics"), Out.Source,
			NSLOCTEXT("RE2UE", "ChainNativeApproximation", "Chain import uses Unreal Engine physics. Source solver behavior and some parameters require approximation; mesh compatibility is checked during import.").ToString(),
			NSLOCTEXT("RE2UE", "ReviewChainSimulation", "Preview the generated Physics Asset and Animation Blueprint, and adjust the simulation for your character.").ToString(), false);
		Out.Result.Outcome = EREItemOutcome::Validated;
		return Out;
	}
	if (Entry.Type == TEXT("motlist"))
	{
		if (!ReadMotlist(Bytes, Out.Source, Out.Motions, Error))
		{
			Block(TEXT("InvalidMotlist"), Out.Source, Error);
			return Out;
		}
		for (const auto& Diagnostic : Out.Motions.Diagnostics)
		{
			Issue(Out.Result, TEXT("SkippedMotion"), TEXT("Animation"), Out.Source,
				FText::Format(NSLOCTEXT("RE2UE", "MotionDiagnostic", "Motion slot {0}: {1}"),
					FText::AsNumber(Diagnostic.SlotIndex), FText::FromString(Diagnostic.Message)).ToString(),
				NSLOCTEXT("RE2UE", "ReviewUnsupportedMotion", "Review the unsupported motion. Other supported motions can still be imported.").ToString(), false);
		}
		if (Out.Motions.Clips.IsEmpty())
		{
			Block(TEXT("NoAnimationClips"), Out.Source,
				NSLOCTEXT("RE2UE", "NoSupportedAnimationClips", "This motion list contains no supported skeletal animation clips to import.").ToString());
			return Out;
		}
		Out.Result.Outcome = EREItemOutcome::Validated;
		return Out;
	}
	if (Entry.Type == TEXT("mesh"))
	{
		// External MESH LOD data is read by the geometry reader. Track its presence
		// as well as its contents so adding or replacing a companion invalidates the cache.
		FString StreamingMesh = Out.Source;
		StreamingMesh.ReplaceInline(TEXT("/natives/stm/"), TEXT("/natives/stm/streaming/"));
		FREFileStamp Stamp;
		Stamp.Path = StreamingMesh;
		Stamp.Size = IFileManager::Get().FileSize(*StreamingMesh);
		Stamp.Modified = IFileManager::Get().GetTimeStamp(*StreamingMesh);
		Out.Files.Add(MoveTemp(Stamp));
		const bool bMply = Bytes.Num() >= 4 && FMemory::Memcmp(Bytes.GetData(), "MPLY", 4) == 0;
		if (!(bMply ? ReadMply(Bytes, Out.Source, Out.Mesh, Error) : ReadMesh(Bytes, Out.Source, Out.Mesh, Error)))
		{
			Block(TEXT("InvalidMesh"), Out.Source, Error);
			return Out;
		}
	}
	auto Warn = [&](const FString& Code, const FString& Path, const FText& Message)
	{
		Issue(Out.Result, Code, TEXT("Material"), Path, Message.ToString(), NSLOCTEXT("RE2UE", "ReviewImportedAppearance", "Review the imported appearance in the Material Editor.").ToString(), false);
	};
	auto Texture = [&](const FString& Logical, bool bColor, const FString& Platform, const FString& Language) -> bool
	{
		const FString Identity = Logical.ToLower() + TEXT("|") + Platform + TEXT("|") + Language + (bColor ? TEXT("|color") : TEXT("|linear"));
		for (const auto& Existing : Out.Textures)
		{
			if (Existing.Identity == Identity)
			{
				return true;
			}
		}
		FREAssetEntry TexEntry;
		TexEntry.Path = Logical;
		TexEntry.Type = TEXT("tex");
		TexEntry.Platform = Platform;
		TexEntry.Language = Language;
		FREPreparedTexture Prepared;
		Prepared.LogicalPath = Logical.ToLower();
		Prepared.Identity = Identity;
		Prepared.bSRGB = bColor;
		if (Reuse && Reuse->Textures.Contains(TextureTargetPackage(Reuse->Request, Logical, bColor)))
		{
			FREDependencyInfo Dependency;
			Dependency.Path = Logical;
			Dependency.Reason = NSLOCTEXT("RE2UE", "ReusedAnExistingTextureWithoutValidatingItsSource", "Reused an existing texture without validating its source").ToString();
			Out.Result.Dependencies.Add(MoveTemp(Dependency));
			Prepared.bReuseExisting = true;
			Out.Textures.Add(MoveTemp(Prepared));
			Warn(TEXT("KeptDependency"), Logical, NSLOCTEXT("RE2UE", "ReusedTextureSourceUnchecked", "An existing texture will be reused. Its source was not checked."));
			return true;
		}
		if (!Library.SourcePath(TexEntry, Binding.Root, Binding.Platform, Prepared.BaseSource, Error))
		{
			Block(TEXT("SourcePath"), Logical, Error);
			return false;
		}
		FRETexture Selected;
		if (!Read(Prepared.BaseSource, Bytes))
		{
			return false;
		}
		if (!ReadTex(Bytes, Prepared.BaseSource, Selected, Error))
		{
			Block(TEXT("InvalidTexture"), Prepared.BaseSource, Error);
			return false;
		}
		Prepared.UsedSource = Prepared.BaseSource;
		TexEntry.Path = TEXT("streaming") / Logical;
		FString Streaming;
		if (!Library.SourcePath(TexEntry, Binding.Root, Binding.Platform, Streaming, Error))
		{
			Block(TEXT("SourcePath"), Logical, Error);
			return false;
		}
		// A complete base texture is usable without the optional high-resolution companion.
		const bool bWasOptional = bOptionalDependency;
		bOptionalDependency = true;
		FRETexture High;
		if (IFileManager::Get().FileExists(*Streaming))
		{
			if (Read(Streaming, Bytes))
			{
				if (!ReadTex(Bytes, Streaming, High, Error))
				{
					Block(TEXT("InvalidStreamingTexture"), Streaming, Error);
				}
				else if (High.Width < Selected.Width || High.Height < Selected.Height || High.Format != Selected.Format || High.bSRGB != Selected.bSRGB)
				{
					Warn(TEXT("StreamingMismatch"), Streaming, NSLOCTEXT("RE2UE", "StreamingMismatchUseBase", "The streaming texture does not match the base texture. The base texture will be used."));
				}
				else
				{
					Selected = MoveTemp(High);
					Prepared.UsedSource = Streaming;
				}
			}
		}
		else
		{
			FREFileStamp Absent;
			Absent.Path = Streaming;
			Out.Files.Add(Absent);
			FREDependencyInfo Dependency;
			Dependency.Path = Streaming;
			Dependency.bRequired = false;
			Dependency.bChecked = true;
			Dependency.Reason = NSLOCTEXT("RE2UE", "OptionalStreamingFileIsMissingUsingTheBaseTexture", "Optional streaming file is missing; using the base texture").ToString();
			Out.Result.Dependencies.Add(MoveTemp(Dependency));
		}
		bOptionalDependency = bWasOptional;
		if (bDecode && !DecodeBC(Selected.Blocks, Selected.Width, Selected.Height, Selected.Format, bColor, Prepared.Image, Error))
		{
			Block(TEXT("DecodeFailed"), Prepared.UsedSource, Error);
			return false;
		}
		Out.Textures.Add(MoveTemp(Prepared));
		return true;
	};
	if (Entry.Type == TEXT("tex"))
	{
		FRETexture Header;
		if (!ReadTex(Bytes, Out.Source, Header, Error))
		{
			Block(TEXT("InvalidTexture"), Out.Source, Error);
			return Out;
		}
		if (!Texture(Entry.Path, Header.bSRGB, Entry.Platform, Entry.Language))
		{
			return Out;
		}
	}
	else
	{
		FString MdfSource = Out.Source;
		TArray<FREMaterial> Materials;
		if (Entry.Type == TEXT("mesh"))
		{
			bOptionalDependency = true;
			FREAssetEntry MdfEntry = Entry;
			MdfEntry.Path = ExplicitMdf.IsEmpty() ? FPaths::ChangeExtension(Entry.Path, TEXT("mdf2")) : ExplicitMdf;
			MdfEntry.Type = TEXT("mdf2");
			if (!Library.SourcePath(MdfEntry, Binding.Root, Binding.Platform, MdfSource, Error))
			{
				Block(TEXT("SourcePath"), MdfEntry.Path, Error);
				return Out;
			}
		}
		if (Read(MdfSource, Bytes))
		{
			if (!ReadMdf(Bytes, MdfSource, Materials, Error))
			{
				Block(TEXT("InvalidMdf"), MdfSource, Error);
			}
		}
		if (!bOptionalDependency && Out.Result.Check == ERECheckState::Blocked)
		{
			return Out;
		}
		// Equipment variants and generated meshes can share a sibling MDF. Select
		// by actual material names, then filename proximity; never by list order.
		if (Entry.Type == TEXT("mesh") && ExplicitMdf.IsEmpty())
		{
			TArray<FString> SiblingAmbiguous;
			auto Matches = [&](const TArray<FREMaterial>& Candidate)
			{
				int32 Count = 0;
				for (const FString& Name : Out.Mesh.Materials)
				{
					Count += Candidate.ContainsByPredicate([&](const FREMaterial& M) { return M.Name == Name; });
				}
				return Count;
			};
			int32 BestCount = Matches(Materials);
			if (BestCount < Out.Mesh.Materials.Num())
			{
				TArray<FString> Candidates;
				const FString Directory = FPaths::GetPath(MdfSource);
				IFileManager::Get().FindFiles(Candidates, *(Directory / TEXT("*.mdf2.*")), true, false);
				Candidates.Sort();
				FString BestSource = MdfSource;
				int32 BestPrefix = 0;
				const FString MeshName = FPaths::GetCleanFilename(Out.Source);
				for (const FString& Candidate : Candidates)
				{
					const FString Path = Directory / Candidate;
					if (Path == MdfSource)
					{
						continue;
					}
					TArray<uint8> CandidateBytes;
					TArray<FREMaterial> CandidateMaterials;
					if (!FFileHelper::LoadFileToArray(CandidateBytes, *Path) || !ReadMdf(CandidateBytes, Path, CandidateMaterials, Error))
					{
						continue;
					}
					const int32 Count = Matches(CandidateMaterials);
					const bool bSpecificMatch = Out.Mesh.Materials.ContainsByPredicate([&](const FString& Name)
					{
						const bool bGeneric = Name.StartsWith(TEXT("lambert")) || Name.StartsWith(TEXT("blinn")) || Name.StartsWith(TEXT("Material")) || Name == TEXT("sg_aggregate_mat");
						return !bGeneric && CandidateMaterials.ContainsByPredicate([&](const FREMaterial& M) { return M.Name == Name; });
					});
					const FString MeshStem = FPaths::GetBaseFilename(FPaths::GetBaseFilename(Out.Source));
					const FString CandidateStem = FPaths::GetBaseFilename(FPaths::GetBaseFilename(Candidate));
					if (!bSpecificMatch && CandidateStem != MeshStem && !CandidateStem.StartsWith(MeshStem + TEXT("_")))
					{
						continue;
					}
					int32 Prefix = 0;
					while (Prefix < FMath::Min(Candidate.Len(), MeshName.Len()) && Candidate[Prefix] == MeshName[Prefix])
					{
						++Prefix;
					}
					if (Count > BestCount || (Count > 0 && Count == BestCount && BestSource != MdfSource && Prefix > BestPrefix))
					{
						BestCount = Count;
						BestPrefix = Prefix;
						BestSource = Path;
						Materials = MoveTemp(CandidateMaterials);
						SiblingAmbiguous.Reset();
					}
					else if (Count > 0 && Count == BestCount && BestSource != MdfSource && Prefix == BestPrefix)
					{
						// Equal filename/name scores do not identify a variant. Keep
						// only slots whose complete contents agree across every tie.
						for (const FString& Name : Out.Mesh.Materials)
						{
							const FREMaterial* Existing = Materials.FindByPredicate([&](const FREMaterial& M) { return M.Name == Name; });
							const FREMaterial* Alternative = CandidateMaterials.FindByPredicate([&](const FREMaterial& M) { return M.Name == Name; });
							if ((Existing != nullptr) != (Alternative != nullptr) || (Existing && Alternative && MaterialSignature(*Existing) != MaterialSignature(*Alternative)))
							{
								SiblingAmbiguous.AddUnique(Name);
							}
						}
					}
				}
				Materials.RemoveAll([&](const FREMaterial& M) { return SiblingAmbiguous.Contains(M.Name); });
				if (BestSource != MdfSource && Matches(Materials) > 0)
				{
					MdfSource = BestSource;
					Read(MdfSource, Bytes);
					Warn(TEXT("SharedMaterialFile"), MdfSource, NSLOCTEXT("RE2UE", "SharedMaterialFileMatched", "A material file in the same folder was matched by material name."));
				}
			}
			if (Matches(Materials) < Out.Mesh.Materials.Num())
			{
				FREMaterialResolver LocalResolver(Binding.Root / TEXT("natives") / Binding.Platform, Library.Versions.FindRef(TEXT("MDF2_VERSION")));
				FREMaterialResolver& Resolver = MaterialResolver ? *MaterialResolver : LocalResolver;
				const int32 BeforeDiagnostics = Resolver.GetDiagnostics().Num();
				TMap<FString, FREMaterial> Resolved;
				TArray<FString> Sources, Ambiguous;
				Resolver.Resolve(Out.Source, Out.Mesh.Materials, Resolved, Sources, Ambiguous);
				for (const FString& Name : SiblingAmbiguous)
				{
					Ambiguous.AddUnique(Name);
				}
				for (auto& Pair : Resolved)
				{
					if (!Materials.ContainsByPredicate([&](const FREMaterial& M) { return M.Name == Pair.Key; }))
					{
						Materials.Add(MoveTemp(Pair.Value));
					}
				}
				for (const FString& Source : Sources)
				{
					Read(Source, Bytes);
					Warn(TEXT("RelatedMaterialFile"),
					    Source,
					    NSLOCTEXT("RE2UE", "RelatedMaterialFileMatched", "A material definition was matched through a scene or prefab resource reference and the mesh's material names."));
				}
				for (const FString& Name : Ambiguous)
				{
					if (!Materials.ContainsByPredicate([&](const FREMaterial& M) { return M.Name == Name; }))
					{
						Warn(TEXT("AmbiguousMaterial"),
						    Name,
						    NSLOCTEXT("RE2UE", "AmbiguousMaterialVariants", "Associated resources contain different versions of this material. A default material will be used."));
					}
				}
				for (int32 I = BeforeDiagnostics; I < Resolver.GetDiagnostics().Num(); ++I)
				{
					Warn(TEXT("MaterialAssociationRead"), Out.Source, FText::FromString(Resolver.GetDiagnostics()[I]));
				}
			}
		}
		bOptionalDependency = true;
		// Standalone MDF imports have no mesh UV layout.
		const int32 UVChannels = Out.Mesh.LODs.IsEmpty() ? 1 : Out.Mesh.LODs[0].UVChannels;
		TArray<FString> Names = Out.Mesh.Materials;
		if (Entry.Type == TEXT("mdf2"))
		{
			for (const FREMaterial& M : Materials)
			{
				Names.Add(M.Name);
			}
		}
		for (const FString& Name : Names)
		{
			FREPreparedMaterial Material;
			Material.Data.Name = Name;
			const FREMaterial* Found = Materials.FindByPredicate([&](const FREMaterial& M) { return M.Name == Name; });
			if (!Found)
			{
				Warn(TEXT("MissingMaterial"),
				    MdfSource,
				    FText::Format(NSLOCTEXT("RE2UE", "MissingMaterialUseDefault", "No material definition was found for {0}. A default material will be used."), FText::FromString(Name)));
				Out.Materials.Add(MoveTemp(Material));
				continue;
			}
			Material.Data = *Found;
			if (Reuse && Reuse->Materials.Contains(TargetPackage(Reuse->Request, FPaths::GetPath(Entry.Path) / (Name + TEXT(".material")), TEXT("MI_"))))
			{
				FREDependencyInfo Dependency;
				Dependency.Path = Name;
				Dependency.Reason = NSLOCTEXT("RE2UE", "ReusedMaterialSourceUnchecked", "An existing material will be reused. Its dependencies were not checked.").ToString();
				Out.Result.Dependencies.Add(MoveTemp(Dependency));
				Material.bReuseExisting = true;
				Out.Materials.Add(MoveTemp(Material));
				Warn(TEXT("KeptDependency"), Name, NSLOCTEXT("RE2UE", "ReusedMaterialSourceUnchecked", "An existing material will be reused. Its dependencies were not checked."));
				continue;
			}
			DescribeSurface(Material, UVChannels);
			for (const FString& Message : Material.SurfaceWarnings)
			{
				Warn(TEXT("SurfaceApproximation"), Name, FText::FromString(Message));
			}
			if (UVChannels < 2)
			{
				for (const TCHAR* UVParameter : {TEXT("BaseLayer_UseSecondaryUV"),
				         TEXT("BaseDielectricMap_UseSecondaryUV"),
				         TEXT("OcclusionMap_UseSecondaryUV"),
				         TEXT("Occlusion_UseSecondaryUV"),
				         TEXT("LayerMaterial_UseSecndaryUV"),
				         TEXT("DetailMap_UseSecondaryUV"),
				         TEXT("MaskMap_UseSecondaryUV"),
				         TEXT("Layer1_UseSecondaryUV"),
				         TEXT("LDOAMap_UseSecondaryUV"),
				         TEXT("TipGradation_Use_SecondaryUV")})
				{
					const auto* Value = Found->Parameters.Find(UVParameter);
					if (Value && Value->Num() == 1 && (*Value)[0] > .5f)
					{
						Warn(TEXT("MissingSecondaryUV"),
						    Name,
						    NSLOCTEXT("RE2UE", "MissingSurfaceSecondaryUV", "This material requests a second UV channel, but the mesh has only one. The first UV channel will be used."));
						break;
					}
				}
			}
			auto BindTexture = [&](const FString& Slot, FString& Destination, bool bColor)
			{
				if (Slot.IsEmpty())
				{
					return;
				}
				const FString& Path = Found->Textures.FindChecked(Slot);
				if (Texture(Path, bColor, FString(), FString()))
				{
					Destination = Path.ToLower();
				}
			};
			BindTexture(Material.BaseSlot, Material.BaseTexture, true);
			BindTexture(Material.NormalSlot, Material.NormalTexture, false);
			BindTexture(Material.MaskSlot, Material.MaskTexture, false);
			if (Material.Scalars.FindChecked(TEXT("UseEmissiveMap")) > 0)
			{
				BindTexture(Material.EmissiveSlot, Material.EmissiveTexture, true);
			}
			const TMap<FName, FName> ExtraEffects = {
			    {TEXT("DetailMap"), TEXT("UseDetail")}, {TEXT("DetailMaskMap"), TEXT("UseDetail")},
			    {TEXT("RecolorMaskMap"), TEXT("UseRecolor")}, {TEXT("RecolorMaskMap2"), TEXT("UseRecolor")},
			    {TEXT("LayerBaseMap"), TEXT("UseLayer")}, {TEXT("LayerPackedMap"), TEXT("UseLayer")}, {TEXT("LayerMaskMap"), TEXT("UseLayer")},
			    {TEXT("VariationBaseMap"), TEXT("UseColorVariation")}, {TEXT("VariationMaskMap"), TEXT("UseColorVariation")},
			    {TEXT("IrisMaskMap"), TEXT("UseIrisColor")}};
			for (const auto& Extra : Material.ExtraTextureSlots)
			{
				FString Path;
				BindTexture(Extra.Value, Path, Material.ExtraSRGBTextures.Contains(Extra.Key));
				if (!Path.IsEmpty())
				{
					Material.ExtraTextures.Add(Extra.Key, MoveTemp(Path));
					continue;
				}
				// A missing source disables its complete effect, rather than sampling
				// a default texture that would silently change the source mask.
				Material.Scalars.Add(ExtraEffects.FindChecked(Extra.Key), 0);
				Warn(TEXT("MissingSurfaceEffect"), Name,
				    FText::Format(NSLOCTEXT("RE2UE", "MissingExtraSurfaceInput", "The {0} input could not be read or decoded. Its surface effect is disabled; the material can still be imported."), FText::FromString(Extra.Value)));
			}
			if (Material.BaseTexture.IsEmpty())
			{
				Material.Scalars.Add(TEXT("UseBaseMap"), 0);
				Material.Scalars.Add(TEXT("UseBaseOpacity"), 0);
				Material.Scalars.Add(TEXT("MetallicFromBase"), 0);
				Material.Scalars.Add(TEXT("Metallic"), 0);
			}
			if (Material.NormalTexture.IsEmpty())
			{
				Material.Scalars.Add(TEXT("UseNormalMap"), 0);
				Material.Scalars.Add(TEXT("UsePackedRoughness"), 0);
				Material.Scalars.Add(TEXT("UsePackedOpacity"), 0);
				Material.Scalars.Add(TEXT("UsePackedAO"), 0);
				Material.Scalars.Add(TEXT("UsePackedTranslucency"), 0);
			}
			if (Material.MaskTexture.IsEmpty())
			{
				Material.Scalars.Add(TEXT("UseMaskOpacity"), 0);
				Material.Scalars.Add(TEXT("UseMaskAO"), 0);
				Material.Scalars.Add(TEXT("UseMaskTranslucency"), 0);
			}
			if (Material.EmissiveTexture.IsEmpty() && !Material.EmissiveSlot.IsEmpty())
			{
				Material.Scalars.Add(TEXT("UseEmissiveMap"), 0);
				Material.Scalars.Add(TEXT("EmissiveStrength"), 0);
			}
			if ((Material.BaseTexture.IsEmpty() && !Material.bConstantColor) || (!Material.NormalSlot.IsEmpty() && Material.NormalTexture.IsEmpty()))
			{
				Warn(TEXT("DefaultMaterialSlot"),
				    Name,
				    NSLOCTEXT("RE2UE", "UnavailableSurfaceInput", "A surface input is unavailable. The material will use a constant color or a flat normal for that input."));
			}
			if (Material.bMasked && Material.Scalars.FindChecked(TEXT("UseBaseOpacity")) == 0 && Material.Scalars.FindChecked(TEXT("UsePackedOpacity")) == 0 &&
			    Material.Scalars.FindChecked(TEXT("UseMaskOpacity")) == 0)
			{
				Material.bMasked = false;
				Warn(TEXT("DefaultOpacity"), Name, NSLOCTEXT("RE2UE", "MissingAlphaUseOpaque", "No supported opacity mask is available. The material will be imported as opaque."));
			}
			for (const auto& Slot : Found->Textures)
			{
				if (Slot.Key == Material.BaseSlot || Slot.Key == Material.NormalSlot || Slot.Key == Material.MaskSlot || Slot.Key == Material.EmissiveSlot ||
				    Material.ExtraTextureSlots.FindKey(Slot.Key))
				{
					continue;
				}
				FREDependencyInfo Dependency;
				Dependency.Path = Slot.Value;
				Dependency.bRequired = false;
				Dependency.Reason = FText::Format(NSLOCTEXT("RE2UE", "AdditionalMaterialEffect", "This material effect is not reproduced: {0}"), FText::FromString(Slot.Key)).ToString();
				Out.Result.Dependencies.Add(MoveTemp(Dependency));
			}
			Out.Materials.Add(MoveTemp(Material));
		}
		Warn(TEXT("ApproximateMaterial"),
		    MdfSource,
		    NSLOCTEXT("RE2UE", "BasicMaterialApproximation", "Materials use a basic surface approximation. Layered effects and game-specific shading may look different."));
	}
	Out.Result.Outcome = EREItemOutcome::Validated;
	return Out;
}
