#include "REValidation.h"
#include "Import/RETextureDecoder.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "ObjectTools.h"

void RE2UE::Issue(FREItemResult& Result,
    const FString& Code,
    const FString& Stage,
    const FString& Path,
    const FString& Message,
    const FString& Action,
    bool bBlocking)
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
	FString Directory =
	    Request.Mode == EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot / FPaths::GetPath(LogicalPath);
	TArray<FString> Parts;
	Directory.ParseIntoArray(Parts, TEXT("/"), true);
	Directory.Reset();
	for (auto& Part : Parts)
	{
		Directory += TEXT("/") + ObjectTools::SanitizeObjectName(Part);
	}
	return Directory / (Prefix + ObjectTools::SanitizeObjectName(FPaths::GetBaseFilename(LogicalPath)));
}

FREPreparedAsset RE2UE::Prepare(const FREAssetLibrary& Library,
    const FREAssetEntry& Entry,
    const FRESourceBinding& Binding,
    bool bDecode,
    const FREPrepareReuse* Reuse)
{
	FREPreparedAsset Out;
	Out.Result.Key = Entry.Key;
	Out.Type = Entry.Type;
	Out.LogicalPath = Entry.Path;
	auto Block = [&](const FString& Code, const FString& Path, const FString& Message)
	{
		Issue(Out.Result,
		    Code,
		    TEXT("Validate"),
		    Path,
		    Message,
		    NSLOCTEXT(
		        "RE2UE", "FixTheSourceOrBindingThenValidateAgain", "Fix the source or binding, then validate again")
		        .ToString());
	};
	if (Entry.Type != TEXT("mesh") && Entry.Type != TEXT("mdf2") && Entry.Type != TEXT("tex"))
	{
		Block(TEXT("UnsupportedType"),
		    Entry.Path,
		    NSLOCTEXT("RE2UE",
		        "ThisResourceTypeIsNotSupportedInTheFirst",
		        "This resource type is not supported in the first pass")
		        .ToString());
		Out.Result.Check = ERECheckState::Unsupported;
		return Out;
	}
	if (Binding.Root.IsEmpty())
	{
		Out.Result.Source = ERESourceState::Unconfigured;
		Block(TEXT("Unconfigured"),
		    Entry.Path,
		    NSLOCTEXT("RE2UE", "BindAnExistingExtractedFolder", "Bind an existing extracted folder").ToString());
		return Out;
	}
	if (Binding.LibraryId != Library.Id || Binding.Game != Library.Game || Binding.Platform != TEXT("stm"))
	{
		Block(TEXT("BindingMismatch"),
		    Binding.Root,
		    NSLOCTEXT("RE2UE",
		        "LibraryGameOrPlatformBindingMismatchTheFirstPass",
		        "Library, game or platform binding mismatch; the first pass supports DD2 / stm")
		        .ToString());
		return Out;
	}
	if (Library.Game != TEXT("DD2") || Library.Versions.FindRef(TEXT("MESH_VERSION")) != TEXT("240423143") ||
	    Library.Versions.FindRef(TEXT("MDF2_VERSION")) != TEXT("40") ||
	    Library.Versions.FindRef(TEXT("TEX_VERSION")) != TEXT("760230703"))
	{
		Block(TEXT("UnsupportedProfile"),
		    Entry.Path,
		    NSLOCTEXT("RE2UE",
		        "TheFirstPassOnlySupportsValidatedDD2MESH240423143MDF40",
		        "The first pass only supports validated DD2 MESH240423143 / MDF40 / TEX760230703")
		        .ToString());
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
		Dependency.bChecked = true;
		Dependency.bAvailable = Stamp.Size >= 0;
		Dependency.Reason = Dependency.bAvailable
		                        ? NSLOCTEXT("RE2UE", "RequiredSourceFileFound", "Required source file found").ToString()
		                        : NSLOCTEXT("RE2UE",
		                              "ARequiredFileWithTheSpecifiedVersionIsMissing",
		                              "A required file with the specified version is missing")
		                              .ToString();
		Out.Result.Dependencies.Add(MoveTemp(Dependency));
		if (Stamp.Size < 0)
		{
			Block(TEXT("MissingSource"),
			    Path,
			    NSLOCTEXT("RE2UE",
			        "TheSpecifiedFileVersionIsMissingOtherVersionsWill",
			        "The specified file version is missing; other versions will not be used automatically")
			        .ToString());
			return false;
		}
		if (!FFileHelper::LoadFileToArray(Bytes, *Path))
		{
			Block(TEXT("ReadFailed"),
			    Path,
			    NSLOCTEXT("RE2UE", "CouldNotReadTheSourceFile", "Could not read the source file").ToString());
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
	if (Entry.Type == TEXT("mesh") && !ReadMesh(Bytes, Out.Source, Out.Mesh, Error))
	{
		Block(TEXT("InvalidMesh"), Out.Source, Error);
		return Out;
	}
	auto Texture = [&](const FString& Logical,
	                   bool bColor,
	                   bool bRequireStreaming,
	                   const FString& Platform,
	                   const FString& Language) -> bool
	{
		const FString Identity = Logical.ToLower() + TEXT("|") + Platform + TEXT("|") + Language;
		for (const auto& Existing : Out.Textures)
		{
			if (Existing.Identity == Identity)
			{
				if (Existing.bSRGB != bColor)
				{
					Block(TEXT("TextureUsageConflict"),
					    Logical,
					    NSLOCTEXT("RE2UE",
					        "TheSameTextureIsUsedForBothColorAnd",
					        "The same texture is used for both color and linear data")
					        .ToString());
					return false;
				}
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
		if (Reuse && Reuse->Textures.Contains(TargetPackage(Reuse->Request, Logical, TEXT("T_"))))
		{
			FREDependencyInfo Dependency;
			Dependency.Path = Logical;
			Dependency.Reason = NSLOCTEXT("RE2UE",
			    "ReusedAnExistingTextureWithoutValidatingItsSource",
			    "Reused an existing texture without validating its source")
			                        .ToString();
			Out.Result.Dependencies.Add(MoveTemp(Dependency));
			Prepared.bReuseExisting = true;
			Out.Textures.Add(MoveTemp(Prepared));
			Issue(Out.Result,
			    TEXT("KeptDependency"),
			    TEXT("Import"),
			    Logical,
			    NSLOCTEXT("RE2UE",
			        "ReusedAnExistingTextureWithoutCheckingItsSourceContent",
			        "Reused an existing texture without checking its source content")
			        .ToString(),
			    NSLOCTEXT("RE2UE", "EnableOverrideToUpdateExistingAssets", "Enable Override to update existing assets")
			        .ToString(),
			    false);
			return true;
		}
		if (!Library.SourcePath(TexEntry, Binding.Root, Binding.Platform, Prepared.BaseSource, Error))
		{
			Block(TEXT("SourcePath"), Logical, Error);
			return false;
		}
		FRETexture Base;
		if (!Read(Prepared.BaseSource, Bytes))
		{
			return false;
		}
		if (!ReadTex(Bytes, Prepared.BaseSource, Base, Error))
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
		FRETexture Selected = MoveTemp(Base);
		if (bRequireStreaming || IFileManager::Get().FileExists(*Streaming))
		{
			FRETexture High;
			if (!Read(Streaming, Bytes))
			{
				return false;
			}
			if (!ReadTex(Bytes, Streaming, High, Error))
			{
				Block(TEXT("InvalidTexture"), Streaming, Error);
				return false;
			}
			if (High.Width < Selected.Width || High.Height < Selected.Height || High.Format != Selected.Format ||
			    High.bSRGB != Selected.bSRGB)
			{
				Block(TEXT("StreamingMismatch"),
				    Streaming,
				    NSLOCTEXT("RE2UE",
				        "StreamingAndBaseTextureDimensionsOrFormatsDoNot",
				        "Streaming and base texture dimensions or formats do not match")
				        .ToString());
				return false;
			}
			Selected = MoveTemp(High);
			Prepared.UsedSource = Streaming;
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
			Dependency.Reason = NSLOCTEXT("RE2UE",
			    "OptionalStreamingFileIsMissingUsingTheBaseTexture",
			    "Optional streaming file is missing; using the base texture")
			                        .ToString();
			Out.Result.Dependencies.Add(MoveTemp(Dependency));
		}
		if (bDecode &&
		    !DecodeBC(Selected.Blocks, Selected.Width, Selected.Height, Selected.Format, bColor, Prepared.Image, Error))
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
		if (!Texture(Entry.Path, Header.bSRGB, false, Entry.Platform, Entry.Language))
		{
			return Out;
		}
	}
	else
	{
		FString MdfSource = Out.Source;
		if (Entry.Type == TEXT("mesh"))
		{
			FREAssetEntry MdfEntry = Entry;
			MdfEntry.Path = FPaths::ChangeExtension(Entry.Path, TEXT("mdf2"));
			MdfEntry.Type = TEXT("mdf2");
			if (!Library.SourcePath(MdfEntry, Binding.Root, Binding.Platform, MdfSource, Error))
			{
				Block(TEXT("SourcePath"), MdfEntry.Path, Error);
				return Out;
			}
			if (!Read(MdfSource, Bytes))
			{
				return Out;
			}
		}
		TArray<FREMaterial> Materials;
		if (!ReadMdf(Bytes, MdfSource, Materials, Error))
		{
			Block(TEXT("InvalidMdf"), MdfSource, Error);
			return Out;
		}
		const TSet<FString> Masters = {TEXT("env_default.mmtr"),
		    TEXT("env_layer_common_dirt.mmtr"),
		    TEXT("env_default_interactive.mmtr"),
		    TEXT("character_weapon.mmtr"),
		    TEXT("character_weapon_detail.mmtr")};
		TArray<FString> Names = Out.Mesh.Materials;
		if (Entry.Type == TEXT("mdf2"))
		{
			for (const auto& M : Materials)
			{
				Names.Add(M.Name);
			}
		}
		for (const auto& Name : Names)
		{
			const FREMaterial* Found = Materials.FindByPredicate([&](const auto& M) { return M.Name == Name; });
			if (!Found)
			{
				Block(TEXT("MissingMaterial"),
				    MdfSource,
				    FText::Format(NSLOCTEXT("RE2UE",
				                      "MDFIsMissingAMaterialUsedByTheMesh",
				                      "MDF is missing a material used by the mesh: {0}"),
				        FText::FromString(Name))
				        .ToString());
				return Out;
			}
			FREPreparedMaterial Material;
			Material.Data = *Found;
			if (Reuse && Reuse->Materials.Contains(TargetPackage(
			                 Reuse->Request, FPaths::GetPath(Entry.Path) / (Name + TEXT(".material")), TEXT("MI_"))))
			{
				FREDependencyInfo Dependency;
				Dependency.Path = Name;
				Dependency.Reason = NSLOCTEXT("RE2UE",
				    "ReusedAnExistingMaterialAndItsReferencesWithoutAnalyzing",
				    "Reused an existing material and its references without analyzing dependencies")
				                        .ToString();
				Out.Result.Dependencies.Add(MoveTemp(Dependency));
				Material.bReuseExisting = true;
				Out.Materials.Add(MoveTemp(Material));
				Issue(Out.Result,
				    TEXT("KeptDependency"),
				    TEXT("Import"),
				    Name,
				    NSLOCTEXT("RE2UE",
				        "ReusedAnExistingMaterialInstanceAndItsReferencesWithout",
				        "Reused an existing material instance and its references without checking source content")
				        .ToString(),
				    NSLOCTEXT(
				        "RE2UE", "EnableOverrideToUpdateExistingAssets", "Enable Override to update existing assets")
				        .ToString(),
				    false);
				continue;
			}
			if (!Masters.Contains(FPaths::GetCleanFilename(Found->Master).ToLower()))
			{
				Block(TEXT("UnsupportedMaterial"),
				    MdfSource,
				    FText::Format(
				        NSLOCTEXT(
				            "RE2UE", "UnsupportedBaseShadingSemantics", "Unsupported base shading semantics: {0}"),
				        FText::FromString(Found->Master))
				        .ToString());
				return Out;
			}
			const FString* Color = Found->Textures.Find(TEXT("BaseDielectricMap"));
			const FString* Normal = Found->Textures.Find(TEXT("NormalRoughnessMap"));
			if (!Normal)
			{
				Normal = Found->Textures.Find(TEXT("NormalRoughnessAlphaMap"));
				Material.bNRRA = true;
			}
			if (!Color || !Normal)
			{
				Block(TEXT("MissingCoreSlot"),
				    MdfSource,
				    FText::Format(NSLOCTEXT("RE2UE",
				                      "IsMissingBaseDielectricMapOrASupportedNormalSlot",
				                      "{0} is missing BaseDielectricMap or a supported normal slot"),
				        FText::FromString(Name))
				        .ToString());
				return Out;
			}
			Material.BaseTexture = Color->ToLower();
			Material.NormalTexture = Normal->ToLower();
			// Bit names follow NSACloud MDFFlags_bits; preserve the existing forced/base selection.
			constexpr uint32 BaseTwoSideEnable = 1u << 0;
			constexpr uint32 BaseAlphaTestEnable = 1u << 1;
			constexpr uint32 ForcedTwoSideEnable = 1u << 8;
			constexpr uint32 TwoSideEnable = 1u << 9;
			constexpr uint32 ForcedAlphaTestEnable = 1u << 25;
			constexpr uint32 AlphaTestEnable = 1u << 26;
			Material.bMasked = (Found->Flags & ForcedAlphaTestEnable) ? (Found->Flags & AlphaTestEnable) != 0
			                                                          : (Found->Flags & BaseAlphaTestEnable) != 0;
			Material.bTwoSided = (Found->Flags & ForcedTwoSideEnable) ? (Found->Flags & TwoSideEnable) != 0
			                                                          : (Found->Flags & BaseTwoSideEnable) != 0;
			if (Material.bMasked && !Material.bNRRA)
			{
				Block(TEXT("UnsupportedAlpha"),
				    MdfSource,
				    NSLOCTEXT("RE2UE",
				        "TheMaskedMaterialHasNoRecognizedAlphaChannel",
				        "The masked material has no recognized alpha channel")
				        .ToString());
				return Out;
			}
			if (!Texture(*Color, true, true, FString(), FString()) ||
			    !Texture(*Normal, false, true, FString(), FString()))
			{
				return Out;
			}
			for (const auto& Slot : Found->Textures)
			{
				if (Slot.Key != TEXT("BaseDielectricMap") && Slot.Key != TEXT("NormalRoughnessMap") &&
				    Slot.Key != TEXT("NormalRoughnessAlphaMap"))
				{
					FREDependencyInfo Dependency;
					Dependency.Path = Slot.Value;
					Dependency.bRequired = false;
					Dependency.Reason = FText::Format(NSLOCTEXT("RE2UE",
					                                      "MaterialEffectNotReproducedInTheFirstPass",
					                                      "Material effect not reproduced in the first pass: {0}"),
					    FText::FromString(Slot.Key))
					                        .ToString();
					Out.Result.Dependencies.Add(MoveTemp(Dependency));
					Issue(Out.Result,
					    TEXT("OptionalEffect"),
					    TEXT("Material"),
					    Slot.Value,
					    FText::Format(
					        NSLOCTEXT(
					            "RE2UE", "NotReproducedInTheFirstPass", "{0}: not reproduced in the first pass: {1}"),
					        FText::FromString(Name),
					        FText::FromString(Slot.Key))
					        .ToString(),
					    NSLOCTEXT("RE2UE",
					        "KeepTheBaseLayerTheseEffectsAreDeferred",
					        "Keep the base layer; these effects are deferred")
					        .ToString(),
					    false);
				}
			}
			Out.Materials.Add(MoveTemp(Material));
		}
		Issue(Out.Result,
		    TEXT("ApproximateMaterial"),
		    TEXT("Material"),
		    MdfSource,
		    NSLOCTEXT("RE2UE",
		        "DD2BasicV1ReproducesBasicPBRDirtDetailDynamicEffectsAnd",
		        "DD2BasicV1 reproduces basic PBR; Dirt, Detail, dynamic effects and special shading are incomplete")
		        .ToString(),
		    NSLOCTEXT("RE2UE",
		        "ReviewTheBaseAppearanceInTheUEMaterialEditor",
		        "Review the base appearance in the UE material editor")
		        .ToString(),
		    false);
	}
	Issue(Out.Result,
	    TEXT("GeneratedMips"),
	    TEXT("Texture"),
	    Out.Source,
	    NSLOCTEXT("RE2UE",
	        "UsingTheHighestCompleteMipUEGeneratesTheRemaining",
	        "Using the highest complete mip; UE generates the remaining mips")
	        .ToString(),
	    NSLOCTEXT("RE2UE", "TheFirstPassDoesNotPreserveEveryGameMip", "The first pass does not preserve every game mip")
	        .ToString(),
	    false);
	Out.Result.Outcome = EREItemOutcome::Validated;
	return Out;
}
