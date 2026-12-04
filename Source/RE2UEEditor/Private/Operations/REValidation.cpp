#include "REValidation.h"
#include "REMaterialSurface.h"
#include "REMaterialResolver.h"
#include "REChainOwnerPreparation.h"
#include "REGroomOwnerPreparation.h"
#include "REModelPartsPreparation.h"
#include "REScenePreparation.h"
#include "RELocomotionPreparation.h"
#include "Formats/REMotionMetadataReader.h"
#include "Dom/JsonObject.h"
#include "Import/RETextureDecoder.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "ObjectTools.h"

static void AppendSourceMotion(FREMotionList& List, FREMotionClip Clip, const FString& Source)
{
	if (Clip.Tracks.IsEmpty())
	{
		FREMotionEmptyAction Empty;
		Empty.BankEntryIndex = Clip.BankEntryIndex;
		Empty.MotlistSource = Clip.MotlistSource;
		Empty.SlotIndex = Clip.SlotIndex;
		Empty.MotionId = Clip.MotionId;
		Empty.Name = MoveTemp(Clip.Name);
		Empty.BoneCount = Clip.SourceBoneCount;
		Empty.FrameRate = Clip.FrameRate;
		Empty.EndFrame = Clip.EndFrame;
		Empty.JointMapPath = MoveTemp(Clip.JointMapPath);
		Empty.Deformation = MoveTemp(Clip.Deformation);
		List.EmptyActions.Add(MoveTemp(Empty));
	}
	else if (!Clip.WeightedMotSource.IsEmpty())
	{
		List.Diagnostics.Add({Clip.SlotIndex, FText::Format(NSLOCTEXT("RE2UE", "RetainedWeightedMotion", "{0}: source bone weights are preserved for inspection. Weighted playback is unavailable."), FText::FromString(Source)).ToString()});
		List.UnboundActions.Add(MoveTemp(Clip));
	}
	else if (Clip.Bones.IsEmpty() || Clip.bAmbiguousSourcePaths)
	{
		List.Diagnostics.Add({Clip.SlotIndex, Source + (Clip.bAmbiguousSourcePaths ? TEXT(": several source curves share one bone path") : TEXT(": decoded curves have no source hierarchy/default pose"))});
		List.UnboundActions.Add(MoveTemp(Clip));
	}
	else List.Clips.Add(MoveTemp(Clip));
}

bool RE2UE::ReadStandaloneMotion(TConstArrayView<uint8> Bytes, const FString& Source, FREMotionList& List, FString& Error)
{
	FREMotionClip Clip;
	if (!ReadMot(Bytes, Source, Clip, Error)) return false;
	List = {};
	List.Name = Clip.Name;
	List.SlotCount = 1;
	Clip.SlotIndex = 0;
	Clip.MotlistSource = Source;
	AppendSourceMotion(List, MoveTemp(Clip), Source);
	return true;
}

void RE2UE::ResolveExternalMotionActions(FREMotionList& List, TFunctionRef<bool(const FString&, TArray<uint8>&, FString&)> Load)
{
	for (const FREMotionExternalAction& Action : List.ExternalActions)
	{
		TArray<uint8> Bytes;
		FString Error;
		FREMotionClip Clip;
		if (!Load(Action.ResourcePath, Bytes, Error) || !ReadMot(Bytes, Action.ResourcePath, Clip, Error))
		{
			List.Diagnostics.Add({Action.SlotIndex, Action.ResourcePath + TEXT(": ") + Error});
			continue;
		}
		Clip.BankEntryIndex = Action.BankEntryIndex;
		Clip.MotlistSource = Action.MotlistSource;
		Clip.SlotIndex = Action.SlotIndex;
		Clip.MotionId = Action.MotionId;
		AppendSourceMotion(List, MoveTemp(Clip), Action.ResourcePath);
	}
}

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

FString RE2UE::MaterialTargetPackage(const FREOperationRequest& Request, const FString& LogicalPath, const FString& MaterialName)
{
	return TargetPackage(Request, FPaths::GetPath(LogicalPath) / (MaterialName + TEXT(".material")), TEXT("MI_"));
}

bool RE2UE::HasImportProfile(const FString& Game)
{
	return Game == TEXT("RE9") || Game == TEXT("RE4") || Game == TEXT("DMC5") || Game == TEXT("DD2") || Game == TEXT("ONIMUSHA") || Game == TEXT("MHWILDS") || Game == TEXT("PRAGMATA");
}

FREPreparedAsset RE2UE::Prepare(const FREAssetLibrary& Library,
    const FREAssetEntry& Entry,
    const FRESourceBinding& Binding,
    bool bDecode,
    const FREPrepareReuse* Reuse,
    FREMaterialResolver* MaterialResolver,
    const FString& ExplicitMdf,
    bool bSceneContext,
    EREMeshReadMode Mode,
    bool bRequirePlayerProfile,
    const FREOperationRequest* ImportRequest)
{
	const FREMeshImportSettings MeshOptions = ImportRequest ? ImportRequest->MeshOptions : FREMeshImportSettings();
	const FREMaterialImportSettings MaterialOptions = ImportRequest ? ImportRequest->MaterialOptions : FREMaterialImportSettings();
	const FRETextureImportSettings TextureOptions = ImportRequest ? ImportRequest->TextureOptions : FRETextureImportSettings();
	const bool bStandaloneTexture = Entry.Type == TEXT("tex");
	const bool bStandaloneMaterial = Entry.Type == TEXT("mdf2");
	const bool bImportTextures = bStandaloneTexture || (bStandaloneMaterial ? MaterialOptions.bImportTextures : MeshOptions.bImportTextures);
	const bool bUseStreaming = bStandaloneTexture ? TextureOptions.bUseStreamingTextures : (bStandaloneMaterial ? MaterialOptions.bUseStreamingTextures : MeshOptions.bUseStreamingTextures);
	FREPreparedAsset Out;
	Out.Result.Key = Entry.Key;
	// Supported prefabs store a standalone object hierarchy. Build it as a level.
	const bool bPrefabScene = Entry.Type == TEXT("pfb") && (Library.Game == TEXT("DMC5") || Library.Game == TEXT("RE4") ||
	    (Library.Game == TEXT("PRAGMATA") && IsPragmataGroomPrefab(Entry.Path)) || Library.Game == TEXT("RE9"));
	Out.Type = bPrefabScene ? TEXT("scn") : Entry.Type;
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
	if (Entry.Type != TEXT("mesh") && Entry.Type != TEXT("stmesh") && Entry.Type != TEXT("mdf2") && Entry.Type != TEXT("tex") && (Entry.Type != TEXT("mot") || (Library.Game != TEXT("DMC5") && Library.Game != TEXT("RE4") && Library.Game != TEXT("RE9"))) && Entry.Type != TEXT("motlist") && Entry.Type != TEXT("motbank") && Entry.Type != TEXT("chain") &&
	    Entry.Type != TEXT("chain2") && Entry.Type != TEXT("strands") && Out.Type != TEXT("scn") && Entry.Type != TEXT("motfsm2") && Entry.Type != TEXT("fsmv2"))
	{
		Block(TEXT("UnsupportedType"), Entry.Path, FText::Format(NSLOCTEXT("RE2UE", "UnsupportedResourceType", "Importing .{0} files is not supported."), FText::FromString(Entry.Type)).ToString());
		Out.Result.Check = ERECheckState::Unsupported;
		return Out;
	}
	if (Binding.Root.IsEmpty())
	{
		Out.Result.Source = ERESourceState::Unconfigured;
		Block(TEXT("Unconfigured"), Entry.Path, NSLOCTEXT("RE2UE", "BindAnExistingExtractedFolder", "Bind an existing extracted folder").ToString());
		return Out;
	}
	if (Binding.LibraryId != Library.Id || Binding.Game != Library.Game || Binding.Platform != Library.NativePlatform())
	{
		Block(TEXT("BindingMismatch"),
		    Binding.Root,
		    FText::Format(NSLOCTEXT("RE2UE", "LibraryNativePlatformMismatch", "Library, game or platform binding mismatch. Expected platform: {0}."), FText::FromString(Library.NativePlatform())).ToString());
		return Out;
	}
	const bool bDmc5Input = Entry.Type == TEXT("mesh") || Entry.Type == TEXT("mdf2") || Entry.Type == TEXT("tex") || Entry.Type == TEXT("chain") ||
	    Entry.Type == TEXT("mot") || Entry.Type == TEXT("motbank") || Entry.Type == TEXT("motlist") || Out.Type == TEXT("scn") || Entry.Type == TEXT("motfsm2") || Entry.Type == TEXT("fsmv2");
	const bool bRE9Input = Out.Type == TEXT("scn") || Entry.Type == TEXT("mesh") || bStandaloneMaterial || bStandaloneTexture || Entry.Type == TEXT("mot") || Entry.Type == TEXT("motlist") || Entry.Type == TEXT("motbank") ||
	                       Entry.Type == TEXT("motfsm2") || Entry.Type == TEXT("fsmv2") || Entry.Type == TEXT("chain") || Entry.Type == TEXT("chain2") || Entry.Type == TEXT("strands");
	if (!HasImportProfile(Library.Game) || (Library.Game == TEXT("RE9") && !bRE9Input) || (Library.Game == TEXT("DMC5") && !bDmc5Input))
	{
		Block(TEXT("UnsupportedProfile"), Entry.Path, NSLOCTEXT("RE2UE", "UnsupportedGameProfile", "This game's asset import profile has not been enabled.").ToString());
		Out.Result.Check = ERECheckState::Unsupported;
		return Out;
	}
	FString Error;
	if (!Library.SourcePath(Entry, Binding.Root, Binding.Platform, Out.Source, Error))
	{
		Block(TEXT("SourcePath"), Entry.Path, Error);
		return Out;
	}
	auto RecordSource = [&](const FString& Path, const FString& Type, TArray<uint8>* Data = nullptr) -> bool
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
		if (Data && !FFileHelper::LoadFileToArray(*Data, *Path))
		{
			Block(TEXT("ReadFailed"), Path, NSLOCTEXT("RE2UE", "CouldNotReadTheSourceFile", "Could not read the source file").ToString());
			return false;
		}
		// Paths are produced by SourcePath or matched to it during sibling selection.
		// The version follows the resource extension, before any platform and language suffixes.
		FString Version;
		FPaths::GetCleanFilename(Path).Split(TEXT(".") + Type + TEXT("."), nullptr, &Version, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
		int32 End;
		if (Version.FindChar(TEXT('.'), End)) Version.LeftInline(End);
		Out.Result.UsedVersions.Add(Type.ToUpper() + TEXT("_VERSION"), Version);
		return true;
	};
	TArray<uint8> Bytes;
	if (!RecordSource(Out.Source, Entry.Type, &Bytes))
	{
		Out.Result.Source = ERESourceState::Missing;
		return Out;
	}
	Out.Result.Source = ERESourceState::Available;
	Out.Result.Check = ERECheckState::Passed;
	if (Entry.Type == TEXT("motfsm2") || Entry.Type == TEXT("fsmv2"))
	{
		const bool bReadFsm = Entry.Type == TEXT("fsmv2")
		                          ? ReadFsmv2(Bytes, Out.Source, uint32(FCString::Atoi(*Library.Versions.FindChecked(TEXT("FSMV2_VERSION")))), Library.Game, Out.MotionFsm, Error)
		                          : ReadMotfsm(Bytes, Out.Source, Out.MotionFsm, Error, Library.Game);
		if (!bReadFsm)
		{
			Block(TEXT("InvalidMotfsm"), Out.Source, Error);
			return Out;
		}
		for (uint32 Id : Out.MotionFsm.UnresolvedTransitionMaps)
		{
			Issue(Out.Result, TEXT("MissingSourceTransitionMap"), TEXT("Validate"), Out.Source,
			    FText::Format(NSLOCTEXT("RE2UE", "MotionSourceTransitionMapAbsent", "Source transition map {0} is absent from the motion container."),
			        FText::FromString(FString::Printf(TEXT("0x%08x"), Id))).ToString(),
			    NSLOCTEXT("RE2UE", "InspectRetainedSourceGraph", "Inspect the retained source graph before assigning blend parameters.").ToString(), false);
		}
		TSet<FString> References(Out.MotionFsm.ResourcePaths);
		for (const auto& Node : Out.MotionFsm.Nodes)
		{
			if (!Node.ReferenceTree.IsEmpty())
			{
				References.Add(Node.ReferenceTree);
			}
		}
		auto ExternalUsers = MakeShared<FJsonObject>();
		auto Pending = References.Array();
		for (int32 I = 0; I < Pending.Num(); ++I)
		{
			const FString Reference = Pending[I];
			FREAssetEntry DependencyEntry;
			DependencyEntry.Path = Reference;
			DependencyEntry.Type = FPaths::GetExtension(Reference);
			FString DependencySource;
			FREDependencyInfo Dependency;
			Dependency.Path = Reference;
			Dependency.bRequired = false; // The source graph remains inspectable.
			Dependency.bChecked = true;
			if (Library.SourcePath(DependencyEntry, Binding.Root, Binding.Platform, DependencySource, Error))
			{
				Dependency.Path = DependencySource;
				const FREFileStamp Stamp{DependencySource, IFileManager::Get().FileSize(*DependencySource), IFileManager::Get().GetTimeStamp(*DependencySource)};
				Out.Files.Add(Stamp);
				Dependency.bAvailable = Stamp.Size >= 0;
				if (Library.Game == TEXT("RE9") && Dependency.bAvailable && DependencyEntry.Type == TEXT("user"))
				{
					TArray<uint8> UserBytes;
					TSharedPtr<FJsonObject> User;
					TArray<FString> Paths;
					const bool bLoaded = FFileHelper::LoadFileToArray(UserBytes, *DependencySource);
					if (!bLoaded || !ReadRe9FsmUser(UserBytes, DependencySource, User, Paths, Error))
					{
						Dependency.bAvailable = false;
						Dependency.Reason = bLoaded ? Error : NSLOCTEXT("RE2UE", "FsmUserUnreadable", "Could not read FSM userdata.").ToString();
						Issue(Out.Result, TEXT("InvalidFsmUser"), TEXT("Validate"), DependencySource, Dependency.Reason,
						    NSLOCTEXT("RE2UE", "ExtractFsmReferences", "Extract referenced resources before reproducing the corresponding source behavior.").ToString(), false);
						Out.Result.Dependencies.Add(MoveTemp(Dependency));
						continue;
					}
					ExternalUsers->SetObjectField(Reference, User);
					for (const FString& Path : Paths)
					{
						Pending.AddUnique(Path);
					}
				}
				if (!Dependency.bAvailable && Entry.Type == TEXT("fsmv2") && DependencyEntry.Type == TEXT("tex"))
				{
					if (const auto* Languages = Library.FindTextureAlternatives(DependencyEntry, FPaths::GetExtension(DependencySource)))
					{
						int32 Available = 0;
						for (const FString& Language : *Languages)
						{
							const FString File = DependencySource + TEXT(".") + Language;
							const FREFileStamp Variant{File, IFileManager::Get().FileSize(*File), IFileManager::Get().GetTimeStamp(*File)};
							Out.Files.Add(Variant);
							FREDependencyInfo Localized = Dependency;
							Localized.Path = File;
							Localized.bAvailable = Variant.Size >= 0;
							Localized.Reason = Localized.bAvailable ? NSLOCTEXT("RE2UE", "SourceFileFound", "Source file found.").ToString() : NSLOCTEXT("RE2UE", "SourceFileNotFound", "Source file not found.").ToString();
							Available += Localized.bAvailable;
							Out.Result.Dependencies.Add(MoveTemp(Localized));
						}
						if (Available > 0)
						{
							Issue(Out.Result, TEXT("MotionFsmLocalizedTexture"), TEXT("Validate"), Reference,
							    FText::Format(NSLOCTEXT("RE2UE", "FsmLanguagesAvailable", "Found {0} of {1} cataloged language textures. The source graph does not select a display language."), Available, Languages->Num()).ToString(),
							    NSLOCTEXT("RE2UE", "FsmChooseLanguage", "Use the texture for the intended display language.").ToString(), false);
							continue;
						}
					}
				}
			}
			Dependency.Reason = Dependency.bAvailable ? TEXT("Source reference found") : TEXT("Source reference missing or its version is undeclared");
			Out.Result.Dependencies.Add(Dependency);
			if (!Dependency.bAvailable)
			{
				Issue(Out.Result,
				    TEXT("MotionFsmReferenceMissing"),
				    TEXT("Validate"),
				    Dependency.Path,
				    Dependency.Reason,
				    NSLOCTEXT("RE2UE", "ExtractFsmReferences", "Extract referenced resources before reproducing the corresponding source behavior.").ToString(),
				    false);
			}
		}
		if (Library.Game == TEXT("RE9"))
		{
			Out.MotionFsm.Metadata->SetObjectField(TEXT("externalUserdata"), ExternalUsers);
		}
		if (IsCh00Locomotion(Out.LogicalPath) && (!ImportRequest || ImportRequest->LocomotionOptions.bGenerateLocomotionSetup))
		{
			PrepareLocomotion(Out, Library, Binding);
		}
		if (Out.Result.Outcome == EREItemOutcome::Failed)
		{
			return Out;
		}
		Issue(Out.Result,
		    TEXT("MotionFsmGameLogic"),
		    TEXT("Animation"),
		    Out.Source,
		    (Library.Game == TEXT("DMC5")
		            ? NSLOCTEXT("RE2UE", "Dmc5GraphSourceBehavior", "The source graph preserves nodes, conditions, actions and variables. In-game action code is not executed. Import Nero's player motion bank to generate the movement example.")
		            : NSLOCTEXT("RE2UE",
		        "MotionFsmGameLogic",
		        "Source nodes and conditions are preserved. Game action code and MTRE behavior are not executed. The ch00 profile generates an editable UE approximation, including ground movement, weapon stance and jumping."))
		        .ToString(),
		    NSLOCTEXT("RE2UE", "ReviewMotionFsm", "Review the source data and tune the generated animation blueprint for your character.").ToString(),
		    false);
		Out.Result.Outcome = EREItemOutcome::Validated;
		return Out;
	}
	if (Out.Type == TEXT("scn"))
	{
		if (!ReadScene(Bytes, Out.Source, Out.Scene, Error, nullptr, Library.Game == TEXT("RE9")))
		{
			Block(TEXT("InvalidScene"), Out.Source, Error);
			return Out;
		}
		const FREOperationRequest DefaultRequest;
		const auto& SceneRequest = ImportRequest ? *ImportRequest : DefaultRequest;
		if (SceneRequest.SceneOptions.bImportMeshes && !SceneRequest.SceneOptions.IsValidAssetsSubfolder())
		{
			Block(TEXT("InvalidSceneAssetsSubfolder"), Out.Source,
			    NSLOCTEXT("RE2UE", "InvalidSceneAssetsSubfolder", "Enter a relative content folder name for scene assets.").ToString());
			return Out;
		}
		if (const auto* Selection = SceneRequest.SceneOptions.NodeSelections.Find(Entry.Key))
		{
			FilterSceneNodes(Out.Scene, Selection->ExcludedIndices);
			if (Out.Scene.Nodes.IsEmpty())
			{
				Block(TEXT("EmptySceneSelection"), Out.Source, NSLOCTEXT("RE2UE", "EmptySceneSelection", "Select at least one scene node for each scene.").ToString());
				return Out;
			}
		}
		PrepareSceneDependencies(Out, Library, Binding, MaterialResolver, SceneRequest);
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
			Issue(Out.Result,
			    TEXT("ChainDiagnostic"),
			    TEXT("Physics"),
			    Out.Source,
			    Diagnostic.Message,
			    NSLOCTEXT("RE2UE", "ReviewChainDiagnostic", "Review the reported chain data. Other supported chains can still be imported.").ToString(),
			    false);
		}
		if (ImportRequest)
		{
			if (const auto* Selection = ImportRequest->ChainOptions.GroupSelections.Find(Entry.Key))
			{
				Out.Chain.Groups.RemoveAll([&](const FREChainGroup& Group) { return Selection->ExcludedIndices.Contains(Group.Index); });
				if (Out.Chain.Groups.IsEmpty())
				{
					Block(TEXT("EmptyChainSelection"), Out.Source, NSLOCTEXT("RE2UE", "EmptyChainSelection", "Select at least one chain group for each chain file.").ToString());
					return Out;
				}
			}
		}
		if (Out.Chain.Groups.IsEmpty())
		{
			Block(TEXT("NoChainGroups"), Out.Source, NSLOCTEXT("RE2UE", "NoSupportedChainGroups", "This file contains no supported bone chains to import.").ToString());
			return Out;
		}
		Issue(Out.Result,
		    TEXT("ChainNativeApproximation"),
		    TEXT("Physics"),
		    Out.Source,
		    NSLOCTEXT("RE2UE",
		        "ChainNativeApproximation",
		        "Chain import uses Unreal Engine physics. Source solver behavior and some parameters require approximation; mesh compatibility is checked during import.")
		        .ToString(),
		    NSLOCTEXT("RE2UE", "ReviewChainSimulation", "Preview the generated Physics Asset and Animation Blueprint, and adjust the simulation for your character.").ToString(),
		    false);
		Out.Result.Outcome = EREItemOutcome::Validated;
		return Out;
	}
	auto ReadExternalMotion = [&](const FString& Resource, TArray<uint8>& Data, FString& ReadError)
	{
		FREAssetEntry Motion;
		Motion.Path = Resource;
		Motion.Type = TEXT("mot");
		FString Source;
		if (!Library.SourcePath(Motion, Binding.Root, Binding.Platform, Source, ReadError)) return false;
		Out.ExternalMotionSources.Add(Resource, Source);
		const bool bPreviousOptional = bOptionalDependency;
		bOptionalDependency = true;
		const bool bLoaded = RecordSource(Source, Motion.Type, &Data);
		bOptionalDependency = bPreviousOptional;
		if (!bLoaded) ReadError = TEXT("external MOT source unavailable: ") + Source;
		return bLoaded;
	};
	if (Entry.Type == TEXT("motbank"))
	{
		if (!ReadMotbank(Bytes, Out.Source, Out.MotionBank, Error))
		{
			Block(TEXT("InvalidMotbank"), Out.Source, Error);
			return Out;
		}
		bOptionalDependency = true;
		for (int32 I = 0; I < Out.MotionBank.Entries.Num(); ++I)
		{
			FREAssetEntry Child;
			Child.Path = Child.Key = Out.MotionBank.Entries[I].Path;
			Child.Type = TEXT("motlist");
			FString Source;
			if (!Library.SourcePath(Child, Binding.Root, Binding.Platform, Source, Error))
			{
				Block(TEXT("SourcePath"), Child.Path, Error);
				continue;
			}
			FREMotionList List;
			if (!RecordSource(Source, Child.Type, &Bytes))
			{
				continue;
			}
			if (!ReadMotlist(Bytes, Source, List, Error))
			{
				Block(TEXT("InvalidMotlist"), Source, Error);
				continue;
			}
			Out.MotionBankSources.Add(I, Source);
			ResolveExternalMotionActions(List, ReadExternalMotion);
			for (auto& Action : List.ExternalActions)
			{
				Action.BankEntryIndex = I;
				Out.Motions.ExternalActions.Add(MoveTemp(Action));
			}
			for (auto& Null : List.NullSlots)
			{
				Null.BankEntryIndex = I;
				Out.Motions.NullSlots.Add(MoveTemp(Null));
			}
			Out.Motions.SlotCount += List.SlotCount;
			Out.Motions.EmptySlotCount += List.EmptySlotCount;
			for (auto& Diagnostic : List.Diagnostics)
			{
				Diagnostic.Message = Source + TEXT(": ") + Diagnostic.Message;
				Out.Motions.Diagnostics.Add(MoveTemp(Diagnostic));
			}
			for (auto& Clip : List.Clips)
			{
				Clip.BankEntryIndex = I;
				Clip.MotlistSource = Source;
				Out.Motions.Clips.Add(MoveTemp(Clip));
			}
			for (auto& Clip : List.UnboundActions)
			{
				Clip.BankEntryIndex = I;
				Clip.MotlistSource = Source;
				Out.Motions.UnboundActions.Add(MoveTemp(Clip));
			}
			for (auto& Tree : List.Trees)
			{
				Tree->SetNumberField(TEXT("bankEntryIndex"), I);
				Out.Motions.Trees.Add(MoveTemp(Tree));
			}
			for (auto& Empty : List.EmptyActions)
			{
				Empty.BankEntryIndex = I;
				Out.Motions.EmptyActions.Add(MoveTemp(Empty));
			}
		}
		for (const FString& Path : {Out.MotionBank.UserVariables, Out.MotionBank.JointMap})
		{
			if (Path.IsEmpty())
			{
				continue;
			}
			FREAssetEntry Dependency;
			Dependency.Path = Path;
			Dependency.Type = FPaths::GetExtension(Path);
			FString Source;
			if (Library.SourcePath(Dependency, Binding.Root, Binding.Platform, Source, Error))
			{
				if (RecordSource(Source, Dependency.Type, &Bytes))
				{
					const bool bParsed =
					    Dependency.Type == TEXT("uvar") ? ReadMotionUserVariables(Bytes, Source, Out.MotionUserVariables, Error) : ReadMotionJointMap(Bytes, Source, Out.MotionJointMap, Error);
					if (!bParsed)
					{
						Block(TEXT("InvalidMotionMetadata"), Source, Error);
					}
				}
			}
			else
			{
				Block(TEXT("SourcePath"), Path, Error);
			}
		}
		if (IsPlayerLocomotionBank(Out.LogicalPath) && (!ImportRequest || bRequirePlayerProfile))
		{
			PreparePlayerLocomotion(Out, Library, Binding, bRequirePlayerProfile);
			if (!Out.PlayerLocomotionError.IsEmpty())
			{
				Issue(Out.Result, TEXT("PlayerLocomotionSource"), TEXT("Animation"), Out.Source, Out.PlayerLocomotionError,
				    NSLOCTEXT("RE2UE", "RestorePlayerLocomotionProfile", "Provide the source motions for this player locomotion profile.").ToString(), bRequirePlayerProfile);
				if (bRequirePlayerProfile) return Out;
			}
		}
		bOptionalDependency = false;
		Issue(Out.Result,
		    TEXT("MotbankRuntimeSemantics"),
		    TEXT("Animation"),
		    Out.Source,
		    NSLOCTEXT("RE2UE", "MotbankRuntimeSemantics", "Motion bank clips are imported independently. Bank selection, blending, user variables and joint maps are not applied.").ToString(),
		    NSLOCTEXT("RE2UE", "ReviewAnimationSkeletonBinding", "Review the source and target skeletons. Automatic retargeting is not applied.").ToString(),
		    false);
	}
	if (Entry.Type == TEXT("mot") && !ReadStandaloneMotion(Bytes, Out.Source, Out.Motions, Error))
	{
		Block(TEXT("InvalidMot"), Out.Source, Error);
		return Out;
	}
	if (Entry.Type == TEXT("mot") || Entry.Type == TEXT("motlist") || Entry.Type == TEXT("motbank"))
	{
		if (Entry.Type == TEXT("motlist") && !ReadMotlist(Bytes, Out.Source, Out.Motions, Error))
		{
			Block(TEXT("InvalidMotlist"), Out.Source, Error);
			return Out;
		}
		if (Entry.Type == TEXT("motlist")) ResolveExternalMotionActions(Out.Motions, ReadExternalMotion);
		bOptionalDependency = true;
		for (const FString& Path : MotionJointMapPaths(Out.Motions))
		{
			FREAssetEntry Dependency;
			Dependency.Path = Path;
			Dependency.Type = TEXT("jmap");
			FString Physical;
			if (!Library.SourcePath(Dependency, Binding.Root, Binding.Platform, Physical, Error))
			{
				Block(TEXT("SourcePath"), Path, Error);
				continue;
			}
			if (!RecordSource(Physical, Dependency.Type, &Bytes)) continue;
			TSharedPtr<FJsonObject> Parsed;
			if (ReadMotionJointMap(Bytes, Physical, Parsed, Error)) Out.ClipJointMaps.Add(Path, MoveTemp(Parsed));
			else Block(TEXT("InvalidMotionMetadata"), Physical, Error);
		}
		bOptionalDependency = false;
		for (const auto& Diagnostic : Out.Motions.Diagnostics)
		{
			Issue(Out.Result,
			    TEXT("SkippedMotion"),
			    TEXT("Animation"),
			    Out.Source,
			    FText::Format(NSLOCTEXT("RE2UE", "MotionDiagnostic", "Motion slot {0}: {1}"), FText::AsNumber(Diagnostic.SlotIndex), FText::FromString(Diagnostic.Message)).ToString(),
			    NSLOCTEXT("RE2UE", "ReviewUnsupportedMotion", "Review the unsupported motion. Other supported motions can still be imported.").ToString(),
			    false);
		}
		// Empty but structurally valid containers retain source identities, not placeholder clips.
		// A bank whose every dependency failed is not an empty readable container.
		const bool bEmptyContainer = Out.Motions.SlotCount == Out.Motions.EmptySlotCount && Out.Motions.Diagnostics.IsEmpty() &&
		    (Entry.Type == TEXT("motlist") || Out.MotionBank.Entries.IsEmpty() || !Out.MotionBankSources.IsEmpty());
		if (!bEmptyContainer && Out.Motions.Clips.IsEmpty() && Out.Motions.Trees.IsEmpty() && Out.Motions.UnboundActions.IsEmpty() && Out.Motions.EmptyActions.IsEmpty() && Out.Motions.ExternalActions.IsEmpty())
		{
			Block(TEXT("NoAnimationClips"), Out.Source, NSLOCTEXT("RE2UE", "NoSupportedAnimationClips", "This motion list contains no supported skeletal animation clips to import.").ToString());
			return Out;
		}
		if (Out.Motions.Clips.IsEmpty())
		{
			Issue(Out.Result,
			    TEXT("MotionSourceDataOnly"),
			    TEXT("Animation"),
			    Out.Source,
			    NSLOCTEXT("RE2UE", "MotionSourceDataOnly", "This source imports reference data only; it contains no playable skeletal animation clips.").ToString(),
			    NSLOCTEXT("RE2UE", "InspectMotionSource", "Inspect the generated motion source data. Runtime tree evaluation and unresolved skeleton binding are not applied.").ToString(),
			    false);
		}
		Out.Result.Outcome = EREItemOutcome::Validated;
		return Out;
	}
	if (Entry.Type == TEXT("mesh") || Entry.Type == TEXT("stmesh"))
	{
		// External MESH LOD data is read by the geometry reader. Track its presence
		// as well as its contents so adding or replacing a companion invalidates the cache.
		FString StreamingMesh = Out.Source;
		const FString PlatformPrefix = TEXT("/natives/") + Binding.Platform + TEXT("/");
		StreamingMesh.ReplaceInline(*PlatformPrefix, *(PlatformPrefix + TEXT("streaming/")));
		FREFileStamp Stamp;
		Stamp.Path = StreamingMesh;
		Stamp.Size = IFileManager::Get().FileSize(*StreamingMesh);
		Stamp.Modified = IFileManager::Get().GetTimeStamp(*StreamingMesh);
		Out.Files.Add(MoveTemp(Stamp));
		const bool bMply = Bytes.Num() >= 4 && FMemory::Memcmp(Bytes.GetData(), "MPLY", 4) == 0;
		if (!(Entry.Type == TEXT("stmesh") ? ReadStmesh(Bytes, Out.Source, Out.Mesh, Error, Mode, MeshOptions.LODLimit()) :
		      bMply ? ReadMply(Bytes, Out.Source, Out.Mesh, Error, Mode, MeshOptions.LODLimit()) : ReadMesh(Bytes, Out.Source, Out.Mesh, Error, Mode, MeshOptions.LODLimit())))
		{
			Block(TEXT("InvalidMesh"), Out.Source, Error);
			return Out;
		}
		// Scene actors use the visible mesh. A direct model import also publishes its reusable shadow geometry.
		if (Mode == EREMeshReadMode::Full && !bSceneContext && MeshOptions.bImportShadowMesh && Out.Mesh.bHasDedicatedShadow)
		{
			Out.ShadowMesh = MakeShared<FREMesh>();
			if (!ReadMesh(Bytes, Out.Source, *Out.ShadowMesh, Error, EREMeshReadMode::DedicatedShadow, MeshOptions.LODLimit()))
			{
				Block(TEXT("InvalidShadowMesh"), Out.Source, Error);
				return Out;
			}
			if (Out.ShadowMesh->Materials != Out.Mesh.Materials || Out.ShadowMesh->Bones.Num() != Out.Mesh.Bones.Num())
			{
				Block(TEXT("InvalidShadowMesh"), Out.Source, TEXT("Shadow mesh does not share the main material table and skeleton"));
				return Out;
			}
		}
		if (MeshOptions.bImportAsStaticMesh)
		{
			Out.Mesh.Bones.Reset();
			if (Out.ShadowMesh) Out.ShadowMesh->Bones.Reset();
		}
	}
	auto Warn = [&](const FString& Code, const FString& Path, const FText& Message)
	{
		Issue(Out.Result, Code, TEXT("Material"), Path, Message.ToString(), NSLOCTEXT("RE2UE", "ReviewImportedAppearance", "Review the imported appearance in the Material Editor.").ToString(), false);
	};
	if (Out.Mesh.ImplicitRootVertices)
	{
		Warn(TEXT("ImplicitRootSkinning"), Out.Source,
		    FText::Format(NSLOCTEXT("RE2UE", "ImplicitRootSkinning", "{0} vertices use the implicit root bone. Their animated deformation has not been verified against the game."), FText::AsNumber(Out.Mesh.ImplicitRootVertices)));
	}
	auto Texture = [&](const FString& Logical, bool bColor, const FString& Platform, const FString& Language, FRETexture* ParsedBase = nullptr) -> bool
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
		if (!bImportTextures && Logical.EndsWith(TEXT(".rtex"))) return false;
		if (Library.Game == TEXT("DMC5") && Logical.EndsWith(TEXT(".rtex")))
		{
			TexEntry.Type = TEXT("rtex");
			FString Target;
			if (!Library.SourcePath(TexEntry, Binding.Root, Binding.Platform, Target, Error))
			{
				Block(TEXT("SourcePath"), Logical, Error);
				return false;
			}
			if (!RecordSource(Target, TexEntry.Type, &Bytes)) return false;
			// All 103 RTEX.4 files in build 24901913 are 64-byte render-target descriptors.
			static constexpr uint8 TargetHeader[] = {'R', 'T', 'E', 'X', 4, 0, 0, 0};
			if (Bytes.Num() != 64 || FMemory::Memcmp(Bytes.GetData(), TargetHeader, sizeof(TargetHeader)) != 0)
			{
				Block(TEXT("InvalidRenderTarget"), Target, NSLOCTEXT("RE2UE", "InvalidDmc5RenderTarget", "Expected a 64-byte RTEX version 4 render-target descriptor.").ToString());
				return false;
			}
			Warn(TEXT("RuntimeRenderTarget"), Target, NSLOCTEXT("RE2UE", "Dmc5RuntimeRenderTarget", "The game renders this material input at runtime. The descriptor contains no image pixels."));
			return false;
		}
		if (Entry.Type == TEXT("tex") && Logical == Entry.Path) TexEntry.Version = Entry.Version;
		FREPreparedTexture Prepared;
		Prepared.LogicalPath = Logical.ToLower();
		Prepared.Identity = Identity;
		Prepared.bSRGB = bColor;
		if (Reuse && (!bImportTextures || (bStandaloneTexture ? !Reuse->Request.bReplaceExisting : !Reuse->Request.ShouldReplaceDependencies())) && Reuse->Textures.Contains(TextureTargetPackage(Reuse->Request, Logical, bColor)))
		{
			Prepared.Shape = Reuse->Textures.FindChecked(TextureTargetPackage(Reuse->Request, Logical, bColor));
			FREDependencyInfo Dependency;
			Dependency.Path = Logical;
			Dependency.Reason = NSLOCTEXT("RE2UE", "ReusedAnExistingTextureWithoutValidatingItsSource", "Reused an existing texture without validating its source").ToString();
			Out.Result.Dependencies.Add(MoveTemp(Dependency));
			Prepared.bReuseExisting = true;
			Out.Textures.Add(MoveTemp(Prepared));
			Warn(TEXT("KeptDependency"), Logical, NSLOCTEXT("RE2UE", "ReusedTextureSourceUnchecked", "An existing texture will be reused. Its source was not checked."));
			return true;
		}
		if (!bImportTextures) return false;
		if (!Library.ResolveVersion(TexEntry, TexEntry.Version, Error))
		{
			Block(TEXT("SourcePath"), Logical, Error);
			return false;
		}
		if (ParsedBase) Prepared.BaseSource = Out.Source;
		else if (!Library.SourcePath(TexEntry, Binding.Root, Binding.Platform, Prepared.BaseSource, Error))
		{
			Block(TEXT("SourcePath"), Logical, Error);
			return false;
		}
		FRETexture Selected;
		const int32 PreviewSize = Mode == EREMeshReadMode::StaticThumbnail ? 512 : 0;
		if (ParsedBase)
		{
			Selected = MoveTemp(*ParsedBase);
		}
		else if (!RecordSource(Prepared.BaseSource, TexEntry.Type, &Bytes))
		{
			return false;
		}
		else if (!ReadTex(Bytes, Prepared.BaseSource, Selected, Error, PreviewSize))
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
		const bool bNeedStreaming = bUseStreaming && (!PreviewSize || FMath::Max(Selected.Width, Selected.Height) < PreviewSize);
		if (bNeedStreaming && IFileManager::Get().FileExists(*Streaming))
		{
			if (RecordSource(Streaming, TexEntry.Type, &Bytes))
			{
				if (!ReadTex(Bytes, Streaming, High, Error, PreviewSize))
				{
					Block(TEXT("InvalidStreamingTexture"), Streaming, Error);
				}
				else if (High.Width < Selected.Width || High.Height < Selected.Height || High.Depth < Selected.Depth || High.Shape != Selected.Shape || High.Images != Selected.Images ||
				         High.Format != Selected.Format || High.bSRGB != Selected.bSRGB || High.bSignedBC6 != Selected.bSignedBC6)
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
		else if (bNeedStreaming)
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
		Prepared.Shape = Selected.Shape;
		// Raw vector fields and noise arrays lose data when re-encoded as BC7.
		Prepared.bUncompressed = Selected.Shape != ERETextureShape::Texture2D && (Selected.Format == PF_R8G8 || Selected.Format == PF_G8 || Selected.Format == PF_R8G8B8A8);
		if (bDecode && !DecodeTexture(Selected, bColor, Prepared.Image, Error))
		{
			Block(TEXT("DecodeFailed"), Prepared.UsedSource, Error);
			return false;
		}
		Out.Textures.Add(MoveTemp(Prepared));
		return true;
	};
	if (Entry.Type == TEXT("strands"))
	{
		if (!ReadREStrands(Bytes, Out.Source, Out.Strands, Error))
		{
			Block(TEXT("InvalidStrands"), Out.Source, Error);
			return Out;
		}
		if (Out.Strands.NumSinglePointCurves)
		{
			Issue(Out.Result, TEXT("SinglePointStrands"), TEXT("Validate"), Out.Source,
			    FString::Printf(TEXT("%d single-point curves have no drawable segments."), Out.Strands.NumSinglePointCurves),
			    TEXT("The remaining groom curves can be imported."), false);
		}
		PrepareGroomProfile(Out, Library, Binding);
		Out.Result.Outcome = EREItemOutcome::Validated;
		if (Out.GroomMaterialPath.IsEmpty()) return Out;

		bOptionalDependency = true;
		FREAssetEntry Definition;
		Definition.Type = TEXT("mdf2");
		Definition.Path = Out.GroomMaterialPath;
		FString Source;
		if (!Library.SourcePath(Definition, Binding.Root, Binding.Platform, Source, Error))
		{
			Block(TEXT("GroomMaterialSource"), Definition.Path, Error);
			return Out;
		}
		if (!RecordSource(Source, Definition.Type, &Bytes)) return Out;
		TArray<FREMaterial> Records;
		if (!ReadMdf(Bytes, Source, Records, Error) || Records.Num() != 1)
		{
			Block(TEXT("InvalidGroomMaterial"), Source, Error.IsEmpty() ? TEXT("Expected one strand shading record.") : Error);
			return Out;
		}
		FREPreparedMaterial M;
		M.Data = MoveTemp(Records[0]);
		const FString Master = FPaths::GetBaseFilename(M.Data.Master);
		static const TMap<FString, FString> Parents = {
		    {TEXT("StrandHairShader_Test_Regolith"), TEXT("M_REGroomRegolith")},
		    {TEXT("StrandHairShader_Test_RandomColor"), TEXT("M_REGroomRandomColor")},
		    {TEXT("StrandHairShader_Test_ColorMap"), TEXT("M_REGroomColorMap")},
		    {TEXT("StrandHairShader_GradientTexture"), TEXT("M_REGroomGradientTexture")},
		    {TEXT("StrandHairShader_Emissive"), TEXT("M_REGroomEmissive")}};
		const FString* Parent = Parents.Find(Master);
		if (Library.Game == TEXT("RE9") && (Master == TEXT("StrandHairShader_GradientTexture_stamp") || Master == TEXT("StrandHairShader_GradientTexture_Double") || Master == TEXT("StrandHairShader_GradientTexture_stamp_Double")))
		{
			Parent = Parents.Find(TEXT("StrandHairShader_GradientTexture"));
			Block(TEXT("GroomGradientApproximation"), Source, NSLOCTEXT("RE2UE", "GroomGradientApproximation", "The Hair parent renders the primary color gradient. Dynamic stamps and secondary gradient blending are not reproduced.").ToString());
		}
		if (!Parent)
		{
			Block(TEXT("UnknownGroomShader"), Source, M.Data.Master);
			return Out;
		}
		M.Parent = *Parent;
		M.Scalars = Out.GroomShading;
		M.Scalars.Remove(TEXT("HairWidthScale"));
		for (const auto& Pair : M.Data.Parameters)
		{
			const auto& V = Pair.Value;
			if (V.Num() == 1) M.Scalars.Add(FName(*Pair.Key), V[0]);
			else if (V.Num() == 4) M.Vectors.Add(FName(*Pair.Key), FLinearColor(V[0], V[1], V[2], V[3]));
			else Block(TEXT("UnsupportedGroomParameter"), Source, Pair.Key);
		}
		for (const auto& Pair : M.Data.Textures)
		{
			const FString Logical = Pair.Value.ToLower();
			const bool bColor = Pair.Key != TEXT("TransColorMaskMap") && Pair.Key != TEXT("MaskMap");
			if (Texture(Logical, bColor, {}, {}))
			{
				const FName Slot(*Pair.Key);
				M.ExtraTextures.Add(Slot, Logical);
				if (bColor) M.ExtraSRGBTextures.Add(Slot);
			}
		}
		Out.Materials.Add(MoveTemp(M));
		return Out;
	}
	if (Entry.Type == TEXT("tex"))
	{
		FRETexture Header;
		if (!ReadTex(Bytes, Out.Source, Header, Error, Mode == EREMeshReadMode::StaticThumbnail ? 512 : 0))
		{
			Block(TEXT("InvalidTexture"), Out.Source, Error);
			return Out;
		}
		const bool bSRGB = TextureOptions.SRGBMode == ERESRGBMode::Auto ? Header.bSRGB : TextureOptions.SRGBMode == ERESRGBMode::ForceSRGB;
		if (!Texture(Entry.Path, bSRGB, Entry.Platform, Entry.Language, &Header))
		{
			return Out;
		}
	}
	else
	{
		if (Entry.Type == TEXT("mesh"))
		{
			if (MeshOptions.bImportOwnedGrooms && !MeshOptions.bImportAsStaticMesh && Mode == EREMeshReadMode::Full && HasOwnedGrooms(Library.Game, Entry.Path))
			{
				PrepareOwnedGrooms(Out, Library, Binding);
			}
			if (MeshOptions.bImportOwnedChainPhysics && bDecode && !bSceneContext && Mode == EREMeshReadMode::Full && (Library.Game == TEXT("RE9") || Library.Game == TEXT("DMC5") || Library.Game == TEXT("RE4") || Library.Game == TEXT("ONIMUSHA") || Library.Game == TEXT("PRAGMATA")) && !Out.Mesh.Bones.IsEmpty())
			{
				PrepareOwnedChain(Out, Library, Binding, MaterialResolver);
			}
			if (MeshOptions.bApplyDefaultPartVisibility && !MeshOptions.bImportAsStaticMesh) PrepareModelParts(Out, Library, Binding, MaterialResolver, bSceneContext);
		}

		if (!bStandaloneMaterial && !MeshOptions.bImportMaterials)
		{
			for (const FString& Name : Out.Mesh.Materials)
			{
				auto& Material = Out.Materials.AddDefaulted_GetRef();
				Material.Data.Name = Name;
				Material.bReuseExisting = MeshOptions.bReuseExistingMaterialsOnly && Reuse && Reuse->Materials.Contains(MaterialTargetPackage(Reuse->Request, Entry.Path, Name));
				Material.bDefaultSlot = !Material.bReuseExisting;
			}
			Out.Result.Outcome = EREItemOutcome::Validated;
			return Out;
		}
		FString MdfSource = Out.Source;
		TArray<FREMaterial> Materials;
		if (Entry.Type == TEXT("mesh") || Entry.Type == TEXT("stmesh"))
		{
			bOptionalDependency = bSceneContext || ExplicitMdf.IsEmpty();
			FREAssetEntry MdfEntry = Entry;
			if (!bSceneContext && !ExplicitMdf.IsEmpty() && (!ExplicitMdf.EndsWith(TEXT(".mdf2")) ||
			    !FPaths::GetPath(ExplicitMdf).Equals(FPaths::GetPath(Entry.Path), ESearchCase::IgnoreCase)))
			{
				bOptionalDependency = false;
				Block(TEXT("InvalidVariantMdf"), ExplicitMdf, NSLOCTEXT("RE2UE", "SiblingMdfRequired", "Choose a material definition from the source mesh folder.").ToString());
				return Out;
			}
			MdfEntry.Path = ExplicitMdf.IsEmpty() ? FPaths::ChangeExtension(Entry.Path, TEXT("mdf2")) : ExplicitMdf;
			MdfEntry.Type = TEXT("mdf2");
			MdfEntry.Version.Reset();
			if (!Library.SourcePath(MdfEntry, Binding.Root, Binding.Platform, MdfSource, Error))
			{
				bOptionalDependency = false;
				Block(TEXT("SourcePath"), MdfEntry.Path, Error);
				return Out;
			}
			const bool bRe4Tree = Library.Game == TEXT("RE4") && Entry.Type == TEXT("stmesh");
			if ((Mode == EREMeshReadMode::StaticThumbnail || bRe4Tree) && ExplicitMdf.IsEmpty() && !IFileManager::Get().FileExists(*MdfSource))
			{
				// Steam RE4 trees use the same-stem _mat. Full previews may also use the authored default palette.
				const FString Stem = FPaths::GetBaseFilename(Entry.Path, false);
				static constexpr const TCHAR* Suffixes[] = {TEXT("_mat.mdf2"), TEXT("_v00.mdf2"), TEXT("_a.mdf2")};
				for (const TCHAR* Suffix : MakeArrayView(Suffixes, bRe4Tree ? 1 : UE_ARRAY_COUNT(Suffixes)))
				{
					MdfEntry.Path = Stem + Suffix;
					FString Candidate, CandidateError;
					if (Library.SourcePath(MdfEntry, Binding.Root, Binding.Platform, Candidate, CandidateError) && IFileManager::Get().FileExists(*Candidate))
					{
						MdfSource = MoveTemp(Candidate);
						break;
					}
				}
			}
		}
		const bool bUnassignedDmc5Mesh = Library.Game == TEXT("DMC5") && Entry.Type == TEXT("mesh") && ExplicitMdf.IsEmpty();
		const FString MissingCandidate = bUnassignedDmc5Mesh && !IFileManager::Get().FileExists(*MdfSource) ? MdfSource : FString();
		if (MissingCandidate.IsEmpty() && (Entry.Type == TEXT("mdf2") || RecordSource(MdfSource, TEXT("mdf2"), &Bytes)))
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
		if ((Entry.Type == TEXT("mesh") || Entry.Type == TEXT("stmesh")) && ExplicitMdf.IsEmpty())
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
				const FString MeshName = FPaths::GetCleanFilename(Out.LogicalPath);
				const FString MeshStem = FPaths::GetBaseFilename(MeshName);
				for (const FString& Candidate : Candidates)
				{
					const FString Path = Directory / Candidate;
					if (Path == MdfSource)
					{
						continue;
					}
					FString CandidateStem;
					if (!Candidate.Split(TEXT(".mdf2."), &CandidateStem, nullptr, ESearchCase::IgnoreCase, ESearchDir::FromEnd)) continue;
					FREAssetEntry Sibling;
					Sibling.Type = TEXT("mdf2");
					Sibling.Path = FPaths::GetPath(Entry.Path) / (CandidateStem + TEXT(".mdf2"));
					Sibling.Platform = Entry.Platform;
					Sibling.Language = Entry.Language;
					FString Expected, CandidateError;
					if (!Library.SourcePath(Sibling, Binding.Root, Binding.Platform, Expected, CandidateError))
					{
						Warn(TEXT("MaterialAssociationRead"), Path, FText::FromString(CandidateError));
						continue;
					}
					if (!Expected.Equals(Path, ESearchCase::IgnoreCase)) continue;
					TArray<uint8> CandidateBytes;
					TArray<FREMaterial> CandidateMaterials;
					if (!FFileHelper::LoadFileToArray(CandidateBytes, *Path))
					{
						Warn(TEXT("MaterialAssociationRead"), Path, NSLOCTEXT("RE2UE", "CouldNotReadTheSourceFile", "Could not read the source file"));
						continue;
					}
					if (!ReadMdf(CandidateBytes, Path, CandidateMaterials, CandidateError))
					{
						Warn(TEXT("MaterialAssociationRead"), Path, FText::FromString(CandidateError));
						continue;
					}
					const int32 Count = Matches(CandidateMaterials);
					const bool bSpecificMatch = Out.Mesh.Materials.ContainsByPredicate([&](const FString& Name)
					{
						const bool bGeneric = Name.StartsWith(TEXT("lambert")) || Name.StartsWith(TEXT("blinn")) || Name.StartsWith(TEXT("Material")) || Name == TEXT("sg_aggregate_mat");
						return !bGeneric && CandidateMaterials.ContainsByPredicate([&](const FREMaterial& M) { return M.Name == Name; });
					});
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
					RecordSource(MdfSource, TEXT("mdf2"));
					Warn(TEXT("SharedMaterialFile"), MdfSource, NSLOCTEXT("RE2UE", "SharedMaterialFileMatched", "A material file in the same folder was matched by material name."));
				}
			}
			if (Matches(Materials) < Out.Mesh.Materials.Num())
			{
				FREMaterialResolver LocalResolver(Binding.Root / TEXT("natives") / Binding.Platform, Library);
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
					RecordSource(Source, TEXT("mdf2"));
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
			if (!MissingCandidate.IsEmpty())
			{
				if (Matches(Materials) < Out.Mesh.Materials.Num())
				{
					RecordSource(MissingCandidate, TEXT("mdf2"), &Bytes);
				}
				else
				{
					// A future same-name MDF should invalidate this result, even when the recovered slots are complete.
					FREFileStamp Absent;
					Absent.Path = MissingCandidate;
					Out.Files.Add(MoveTemp(Absent));
				}
			}
		}
		bOptionalDependency = true;
		// Independent materials retain source UV0/UV1 references. Only a real mesh
		// supplies a layout against which those references can be checked.
		const int32 UVChannels = Entry.Type == TEXT("mdf2") ? 2 : (Out.Mesh.LODs.IsEmpty() ? 1 : Out.Mesh.LODs[0].UVChannels);
		TArray<FString> Names = Out.Mesh.Materials;
		if (Entry.Type == TEXT("mdf2"))
		{
			for (const FREMaterial& M : Materials)
			{
				if (!ImportRequest || ImportRequest->AssetKeys.Num() != 1 || !MaterialOptions.ExcludedSlots.Contains(M.Name)) Names.Add(M.Name);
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
			if (Reuse && (bStandaloneMaterial ? !Reuse->Request.bReplaceExisting : !Reuse->Request.ShouldReplaceDependencies()) && Reuse->Materials.Contains(MaterialTargetPackage(Reuse->Request, Entry.Path, Name)))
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
			const bool bMissingSecondaryUV = DescribeSurface(Material, UVChannels);
			for (const FString& Message : Material.SurfaceWarnings)
			{
				Warn(TEXT("SurfaceApproximation"), Name, FText::FromString(Message));
			}
			if (bMissingSecondaryUV)
			{
				Warn(TEXT("MissingSecondaryUV"), Name,
				    NSLOCTEXT("RE2UE", "MissingSurfaceSecondaryUV", "This material requests a second UV channel, but the mesh has only one. The first UV channel will be used."));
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
					const FString Logical = Path.ToLower();
					const auto& Input = *Out.Textures.FindByPredicate([&](const FREPreparedTexture& T) { return T.LogicalPath == Logical && T.bSRGB == bColor; });
					if (Input.Shape == ERETextureShape::Texture2D)
					{
						Destination = Logical;
					}
					else
					{
						Warn(TEXT("IncompatibleTextureShape"),
						    Path,
						    NSLOCTEXT(
						        "RE2UE", "Non2DMaterialInputDisabled", "This material input requires a 2D texture. The array, cube or volume texture is imported separately; this input is disabled."));
					}
				}
			};
			BindTexture(Material.BaseSlot, Material.BaseTexture, true);
			BindTexture(Material.NormalSlot, Material.NormalTexture, false);
			BindTexture(Material.MaskSlot, Material.MaskTexture, false);
			if (Material.Scalars.FindChecked(TEXT("UseEmissiveMap")) > 0)
			{
				BindTexture(Material.EmissiveSlot, Material.EmissiveTexture, true);
			}
			for (const auto& Extra : Material.ExtraTextureSlots)
			{
				FString Path;
				BindTexture(Extra.Value, Path, Material.ExtraSRGBTextures.Contains(Extra.Key));
				if (!Path.IsEmpty())
				{
					Material.ExtraTextures.Add(Extra.Key, MoveTemp(Path));
				}
			}
			FinalizeMaterialInputs(Material, Out.Result);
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
