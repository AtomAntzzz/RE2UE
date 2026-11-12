#include "REAssetBuilder.h"
#include "REMeshBuilder.h"
#include "REMaterialRoute.h"
#include "REAnimationBuilder.h"
#include "Animation/AnimSequence.h"
#include "Engine/Texture2D.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Materials/MaterialInstanceConstant.h"
#include "EditorFramework/AssetImportData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetCompilingManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "UObject/SavePackage.h"
#include "ObjectTools.h"

UObject* RE2UE::ExistingAsset(const FString& Package)
{
	const FString ObjectPath = Package + TEXT(".") + FPackageName::GetShortName(Package);
	if (UObject* Loaded = FindObject<UObject>(nullptr, *ObjectPath))
	{
		return Loaded;
	}
	return FPackageName::DoesPackageExist(Package) ? LoadObject<UObject>(nullptr, *ObjectPath) : nullptr;
}

static FString MotionLogicalPath(const FREPreparedAsset& Prepared, const FREMotionClip& Clip)
{
	return FPaths::GetPath(Prepared.LogicalPath) /
		(FPaths::GetBaseFilename(Prepared.LogicalPath) + FString::Printf(TEXT("_%d_%u_"), Clip.SlotIndex, Clip.MotionId) +
			ObjectTools::SanitizeObjectName(Clip.Name) + TEXT(".anim"));
}

TArray<FREAssetTarget> RE2UE::Targets(const FREPreparedAsset& Prepared, const FREOperationRequest& Request)
{
	TArray<FREAssetTarget> Out;
	if (Prepared.Type == TEXT("motlist"))
	{
		for (const auto& Clip : Prepared.Motions.Clips)
		{
			const FString Logical = MotionLogicalPath(Prepared, Clip);
			Out.Add({TargetPackage(Request, Logical, TEXT("A_")), Prepared.Source + FString::Printf(TEXT("|motion:%d"), Clip.SlotIndex), UAnimSequence::StaticClass()});
		}
		return Out;
	}
	for (const auto& T : Prepared.Textures)
	{
		Out.Add({TextureTargetPackage(Request, T.LogicalPath, T.bSRGB), T.Identity, UTexture2D::StaticClass()});
	}
	for (const auto& M : Prepared.Materials)
	{
		if (!M.bReuseExisting)
		{
			const auto Route = DescribeMaterialRoute(M);
			const FString Package = MaterialRoutePackage(Request, Route);
			if (!Out.ContainsByPredicate([&](const FREAssetTarget& Target) { return Target.Package == Package; }))
			{
				Out.Add({Package, Route.Name(), UMaterialInstanceConstant::StaticClass()});
			}
		}
		FString Logical = FPaths::GetPath(Prepared.LogicalPath) / (M.Data.Name + TEXT(".material"));
		Out.Add({TargetPackage(Request, Logical, TEXT("MI_")), Prepared.LogicalPath + TEXT("|") + M.Data.Name, UMaterialInstanceConstant::StaticClass()});
	}
	if (Prepared.Type == TEXT("mesh"))
	{
		const bool bSkinned = !Prepared.Mesh.Bones.IsEmpty();
		if (bSkinned)
		{
			Out.Add({TargetPackage(Request, Prepared.LogicalPath, TEXT("SKEL_")), Prepared.Source + TEXT("|skeleton"), USkeleton::StaticClass()});
		}
		Out.Add({TargetPackage(Request, Prepared.LogicalPath, bSkinned ? TEXT("SK_") : TEXT("SM_")), Prepared.Source, bSkinned ? USkeletalMesh::StaticClass() : UStaticMesh::StaticClass()});
	}
	return Out;
}

bool RE2UE::ImportPrepared(FREPreparedAsset& Prepared, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result)
{
	USkeleton* AnimationSkeleton = nullptr;
	if (Prepared.Type == TEXT("motlist"))
	{
		AnimationSkeleton = Request.AnimationSkeleton.IsEmpty() ? nullptr : LoadObject<USkeleton>(nullptr, *Request.AnimationSkeleton);
		if (!AnimationSkeleton)
		{
			Issue(Result, TEXT("MissingAnimationSkeleton"), TEXT("Preflight"), Request.AnimationSkeleton,
				NSLOCTEXT("RE2UE", "SelectAnimationSkeleton", "A target Skeleton is required to import animations.").ToString(),
				NSLOCTEXT("RE2UE", "ChooseCharacterSkeleton", "Select the imported character's Skeleton in Animation Import Options.").ToString());
			return false;
		}
		if (Prepared.bAnimationMetadataOnly)
		{
			const FREFileStamp& Stamp = Prepared.Files[0];
			if (IFileManager::Get().FileSize(*Stamp.Path) != Stamp.Size || IFileManager::Get().GetTimeStamp(*Stamp.Path) != Stamp.Modified)
			{
				Issue(Result, TEXT("AnimationSourceChanged"), TEXT("Preflight"), Prepared.Source,
					NSLOCTEXT("RE2UE", "AnimationSourceChanged", "The animation source changed after preparation.").ToString(),
					NSLOCTEXT("RE2UE", "StartTheImportAgain", "Start the import again").ToString());
				return false;
			}
			TArray<uint8> Bytes;
			FString Error;
			if (!FFileHelper::LoadFileToArray(Bytes, *Prepared.Source))
			{
				Error = NSLOCTEXT("RE2UE", "CouldNotReadTheSourceFile", "Could not read the source file").ToString();
			}
			else if (ReadMotlist(Bytes, Prepared.Source, Prepared.Motions, Error))
			{
				Prepared.bAnimationMetadataOnly = false;
			}
			if (Prepared.bAnimationMetadataOnly)
			{
				Issue(Result, TEXT("AnimationReloadFailed"), TEXT("Preflight"), Prepared.Source, Error,
					NSLOCTEXT("RE2UE", "StartTheImportAgain", "Start the import again").ToString());
				return false;
			}
		}
		Prepared.Motions.Clips.RemoveAll([&](const FREMotionClip& Clip)
		{
			FString Error;
			TArray<FString> Warnings;
			const bool bCompatible = CheckAnimationSkeleton(Clip, AnimationSkeleton, Error, Warnings);
			if (!bCompatible) Warnings.Add(Error);
			for (const FString& Warning : Warnings)
			{
				Issue(Result, bCompatible ? TEXT("AnimationBindingWarning") : TEXT("IncompatibleMotion"), TEXT("Animation"), Clip.Name, Warning,
					NSLOCTEXT("RE2UE", "ReviewAnimationSkeletonBinding", "Review the source and target skeletons. Automatic retargeting is not applied.").ToString(), false);
			}
			return !bCompatible;
		});
		if (Prepared.Motions.Clips.IsEmpty())
		{
			Issue(Result, TEXT("NoCompatibleMotions"), TEXT("Preflight"), Prepared.Source,
				NSLOCTEXT("RE2UE", "NoMotionsMatchSkeleton", "No supported motions can be bound to the selected Skeleton.").ToString(),
				NSLOCTEXT("RE2UE", "ChooseMatchingSkeleton", "Choose a Skeleton with matching source bone names and hierarchy.").ToString());
			return false;
		}
	}
	if (Prepared.Type == TEXT("mdf2"))
	{
		Issue(Result,
		    TEXT("ImportFromMesh"),
		    TEXT("Import"),
		    Prepared.Source,
		    NSLOCTEXT("RE2UE", "ImportStandaloneMDFThroughItsAssociatedMESH", "Import standalone MDF through its associated MESH").ToString(),
		    NSLOCTEXT("RE2UE", "SelectTheAssociatedMESH", "Select the associated MESH").ToString());
		return false;
	}
	const TArray<FREAssetTarget> Plan = Targets(Prepared, Request);
	for (const auto& T : Prepared.Textures)
	{
		if (T.bReuseExisting && !ExistingAsset(TextureTargetPackage(Request, T.LogicalPath, T.bSRGB)))
		{
			Issue(Result,
			    TEXT("DependencyChanged"),
			    TEXT("Preflight"),
			    T.LogicalPath,
			    NSLOCTEXT("RE2UE", "ATextureReusedDuringPreparationWasRemoved", "A texture reused during preparation was removed").ToString(),
			    NSLOCTEXT("RE2UE", "StartTheImportAgain", "Start the import again").ToString());
			return false;
		}
	}
	for (const auto& M : Prepared.Materials)
	{
		if (M.bReuseExisting && !ExistingAsset(TargetPackage(Request, FPaths::GetPath(Prepared.LogicalPath) / (M.Data.Name + TEXT(".material")), TEXT("MI_"))))
		{
			Issue(Result,
			    TEXT("DependencyChanged"),
			    TEXT("Preflight"),
			    M.Data.Name,
			    NSLOCTEXT("RE2UE", "AMaterialReusedDuringPreparationWasRemoved", "A material reused during preparation was removed").ToString(),
			    NSLOCTEXT("RE2UE", "StartTheImportAgain", "Start the import again").ToString());
			return false;
		}
	}
	TMap<FString, FString> Identities;
	for (const auto& Target : Plan)
	{
		FText Reason;
		if (!(Target.Package.StartsWith(TEXT("/Game/"))) || !FPackageName::IsValidLongPackageName(Target.Package, false, &Reason))
		{
			Issue(Result,
			    TEXT("InvalidTarget"),
			    TEXT("Preflight"),
			    Target.Package,
			    Reason.ToString(),
			    NSLOCTEXT("RE2UE", "SelectAWritableFolderUnderGame", "Select a writable folder under /Game").ToString());
			return false;
		}
		const FString* Identity = Identities.Find(Target.Package);
		if (Identity && *Identity != Target.Identity)
		{
			Issue(Result,
			    TEXT("TargetCollision"),
			    TEXT("Preflight"),
			    Target.Package,
			    NSLOCTEXT("RE2UE", "DifferentSourcesMapToTheSameTarget", "Different sources map to the same target").ToString(),
			    NSLOCTEXT("RE2UE", "UseOriginalPathImportOrSelectADifferentTarget", "Use original-path import or select a different target").ToString());
			return false;
		}
		Identities.Add(Target.Package, Target.Identity);
		UObject* Existing = ExistingAsset(Target.Package);
		if (Existing && Existing->GetClass() != Target.Class)
		{
			Issue(Result,
			    TEXT("TypeConflict"),
			    TEXT("Preflight"),
			    Target.Package,
			    NSLOCTEXT("RE2UE", "ADifferentAssetTypeAlreadyExistsAtTheTarget", "A different asset type already exists at the target").ToString(),
			    NSLOCTEXT("RE2UE", "SelectAnotherFolderExistingAssetsWillNotBeRenamed", "Select another folder; existing assets will not be renamed or deleted automatically").ToString());
			return false;
		}
		if (AnimationSkeleton && Existing && !Request.bReplaceExisting && CastChecked<UAnimSequence>(Existing)->GetSkeleton() != AnimationSkeleton)
		{
			Issue(Result, TEXT("AnimationSkeletonConflict"), TEXT("Preflight"), Target.Package,
				NSLOCTEXT("RE2UE", "ExistingAnimationSkeletonDiffers", "An existing animation uses a different Skeleton.").ToString(),
				NSLOCTEXT("RE2UE", "OverrideAnimationSkeleton", "Enable Override to update the animation, or choose another import folder.").ToString());
			return false;
		}
		const FString Filename = FPackageName::LongPackageNameToFilename(Target.Package, FPackageName::GetAssetPackageExtension());
		const bool bSharedRoute = Target.Identity.StartsWith(TEXT("MR_"));
		if (IFileManager::Get().IsReadOnly(*Filename) && (!Existing || (Request.bReplaceExisting && !bSharedRoute)))
		{
			Issue(Result,
			    TEXT("ReadOnlyTarget"),
			    TEXT("Preflight"),
			    Target.Package,
			    NSLOCTEXT("RE2UE", "TheTargetFileIsReadOnly", "The target file is read-only").ToString(),
			    NSLOCTEXT("RE2UE", "CheckOutTheFileOrSelectAWritableFolder", "Check out the file or select a writable folder").ToString());
			return false;
		}
	}
	const FString MainPackage = Plan.Last().Package;
	const bool bAllMotionsExist = Prepared.Type != TEXT("motlist") || !Plan.ContainsByPredicate([](const FREAssetTarget& Target)
	{
		return !ExistingAsset(Target.Package) || !FPackageName::DoesPackageExist(Target.Package);
	});
	if (!Request.bReplaceExisting && ExistingAsset(MainPackage) && bAllMotionsExist)
	{
		if (Prepared.Type == TEXT("motlist"))
		{
			for (const auto& Target : Plan) Result.Assets.AddUnique(Target.Package);
		}
		Result.MainAsset = MainPackage;
		Result.Outcome = EREItemOutcome::Skipped;
		Issue(Result,
		    TEXT("KeptExisting"),
		    TEXT("Import"),
		    MainPackage,
		    NSLOCTEXT("RE2UE", "KeptTheExistingMainAssetWithoutComparingItsContent", "Kept the existing main asset without comparing its content to the source").ToString(),
		    NSLOCTEXT("RE2UE", "EnableOverrideToUpdateExistingAssets", "Enable Override to update existing assets").ToString(),
		    false);
		return true;
	}
	TMap<FString, UMaterialInterface*> Parents;
	for (const auto& Material : Prepared.Materials)
	{
		if (Parents.Contains(Material.Parent))
		{
			continue;
		}
		const FString Path = TEXT("/RE2UE/Materials/") + Material.Parent + TEXT(".") + Material.Parent;
		auto* Parent = LoadObject<UMaterialInterface>(nullptr, *Path);
		if (!Parent)
		{
			Issue(Result,
			    TEXT("MissingMotherMaterial"),
			    TEXT("Preflight"),
			    Path,
			    NSLOCTEXT("RE2UE", "APluginParentMaterialIsMissing", "A plugin parent material is missing").ToString(),
			    NSLOCTEXT("RE2UE", "RepairThePluginContentInstallation", "Repair the plugin content installation").ToString());
			return false;
		}
		Parents.Add(Material.Parent, Parent);
	}
	TArray<UObject*> Created, Modified, ToSave;
	auto Acquire = [&](const FString& Package, UClass* Class, bool& bWrite, bool bShared = false) -> UObject*
	{
		UObject* Object = ExistingAsset(Package);
		bWrite = !Object || (!bShared && Request.bReplaceExisting && !Completed.Contains(Package));
		if (!Object)
		{
			Object = NewObject<UObject>(CreatePackage(*Package), Class, FName(FPackageName::GetShortName(Package)), RF_Public | RF_Standalone | RF_Transactional);
			Created.Add(Object);
			FAssetRegistryModule::AssetCreated(Object);
		}
		else if (bWrite)
		{
			Object->Modify();
			Modified.Add(Object);
		}
		// A failed earlier import can retain a new route through a modified MI.
		// Reuse its configuration, but still save it if no package exists on disk.
		if (bWrite || ((bShared || Prepared.Type == TEXT("motlist")) && !FPackageName::DoesPackageExist(Package)))
		{
			ToSave.AddUnique(Object);
		}
		Result.Assets.AddUnique(Package);
		return Object;
	};
	auto Fail = [&](const FString& Path, const FString& Message) -> bool
	{
		Issue(Result,
		    TEXT("ImportFailed"),
		    TEXT("BuildOrSave"),
		    Path,
		    Message,
		    NSLOCTEXT("RE2UE", "FixTheIssuesAndReimportSeeTheAffectedObject", "Fix the issues and reimport; see the affected object list").ToString());
		// Walk only the graph touched by this import. Existing objects are never
		// rolled back; keep the new dependencies they actually reference.
		TArray<UObject*> Referencers = Modified;
		TSet<UObject*> Retained;
		for (int32 Index = 0; Index < Referencers.Num(); ++Index)
		{
			TArray<UObject*> References;
			FReferenceFinder Finder(References, nullptr, false, true, false, true);
			Finder.FindReferences(Referencers[Index]);
			for (UObject* Reference : References)
			{
				if (Created.Contains(Reference) && !Retained.Contains(Reference))
				{
					Retained.Add(Reference);
					Referencers.Add(Reference);
				}
			}
		}
		TArray<UObject*> Discard;
		TArray<FString> DiscardPackages;
		for (UObject* Object : Created)
		{
			if (Retained.Contains(Object))
			{
				Issue(Result,
				    TEXT("RetainedDependency"),
				    TEXT("Cleanup"),
				    Object->GetPathName(),
				    NSLOCTEXT("RE2UE", "KeepNewDependenciesReferencedByModifiedObjects", "Keep new dependencies referenced by modified objects").ToString(),
				    NSLOCTEXT("RE2UE", "ReviewTogetherWithTheAffectedAssets", "Review together with the affected assets").ToString(),
				    false);
			}
			else
			{
				Discard.Add(Object);
				DiscardPackages.Add(Object->GetOutermost()->GetName());
			}
		}
		for (UObject* Object : Modified)
		{
			Issue(Result,
			    TEXT("ModifiedNotRolledBack"),
			    TEXT("Cleanup"),
			    Object->GetPathName(),
			    NSLOCTEXT("RE2UE", "ExistingObjectsWereModifiedAndMayBeUnsavedOr", "Existing objects were modified and may be unsaved or partially saved; changes were not rolled back").ToString(),
			    NSLOCTEXT("RE2UE", "ReviewTheChangesAndRetryTheImport", "Review the changes and retry the import").ToString(),
			    false);
		}
		if (!Discard.IsEmpty())
		{
			ObjectTools::ForceDeleteObjects(Discard, false);
		}
		for (const auto& Package : DiscardPackages)
		{
			if (FPackageName::DoesPackageExist(Package) || ExistingAsset(Package))
			{
				Issue(Result,
				    TEXT("CleanupResidual"),
				    TEXT("Cleanup"),
				    Package,
				    NSLOCTEXT("RE2UE", "NewAssetsCouldNotBeCleanedUp", "New assets could not be cleaned up").ToString(),
				    NSLOCTEXT("RE2UE", "CheckForLeftoverAssets", "Check for leftover assets").ToString(),
				    false);
			}
		}
		return false;
	};
	TMap<FString, UTexture2D*> Textures;
	for (const auto& T : Prepared.Textures)
	{
		const FString Package = TextureTargetPackage(Request, T.LogicalPath, T.bSRGB);
		bool bWrite;
		auto* Texture = CastChecked<UTexture2D>(Acquire(Package, UTexture2D::StaticClass(), bWrite));
		Textures.Add(Package, Texture);
		if (!bWrite)
		{
			continue;
		}
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(T.Image);
		Texture->SRGB = T.bSRGB;
		Texture->CompressionSettings = TC_BC7;
		Texture->MipGenSettings = TMGS_FromTextureGroup;
		Texture->CompressionNoAlpha = false;
		if (!Texture->AssetImportData)
		{
			Texture->AssetImportData = NewObject<UAssetImportData>(Texture);
		}
		Texture->AssetImportData->Update(T.UsedSource);
		if (T.BaseSource != T.UsedSource)
		{
			Texture->AssetImportData->AddFileName(T.BaseSource, 1, TEXT("Base TEX"));
		}
		Texture->PostEditChange();
		Texture->MarkPackageDirty();
	}
	TArray<UMaterialInterface*> Materials;
	for (const auto& M : Prepared.Materials)
	{
		const FString Logical = FPaths::GetPath(Prepared.LogicalPath) / (M.Data.Name + TEXT(".material"));
		bool bWrite;
		auto* Material = CastChecked<UMaterialInstanceConstant>(Acquire(TargetPackage(Request, Logical, TEXT("MI_")), UMaterialInstanceConstant::StaticClass(), bWrite));
		Materials.Add(Material);
		if (!bWrite)
		{
			continue;
		}
		const auto Route = DescribeMaterialRoute(M);
		bool bWriteRoute;
		auto* RouteInstance = CastChecked<UMaterialInstanceConstant>(Acquire(MaterialRoutePackage(Request, Route), UMaterialInstanceConstant::StaticClass(), bWriteRoute, true));
		if (bWriteRoute)
		{
			ApplyMaterialRoute(RouteInstance, Parents.FindChecked(M.Parent), Route);
		}
		Material->PreEditChange(nullptr);
		Material->ClearParameterValuesEditorOnly();
		Material->SetParentEditorOnly(RouteInstance);
		if (!M.BaseTexture.IsEmpty())
		{
			Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseMap")), Textures.FindChecked(TextureTargetPackage(Request, M.BaseTexture, true)));
		}
		if (!M.NormalTexture.IsEmpty())
		{
			Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("PackedMap")), Textures.FindChecked(TextureTargetPackage(Request, M.NormalTexture, false)));
		}
		if (!M.MaskTexture.IsEmpty())
		{
			Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MaskMap")), Textures.FindChecked(TextureTargetPackage(Request, M.MaskTexture, false)));
		}
		if (!M.EmissiveTexture.IsEmpty())
		{
			Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EmissiveMap")), Textures.FindChecked(TextureTargetPackage(Request, M.EmissiveTexture, true)));
		}
		for (const auto& Texture : M.ExtraTextures)
		{
			Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(Texture.Key), Textures.FindChecked(TextureTargetPackage(Request, Texture.Value, M.ExtraSRGBTextures.Contains(Texture.Key))));
		}
		for (const auto& Parameter : M.Scalars)
		{
			if (!IsMaterialRouteScalar(Parameter.Key))
			{
				Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Parameter.Key), Parameter.Value);
			}
		}
		for (const auto& Parameter : M.Vectors)
		{
			if (!IsMaterialRouteVector(Parameter.Key))
			{
				Material->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Parameter.Key), Parameter.Value);
			}
		}
		// Reimport must remove old MI overrides as well as assign the new parent.
		FMaterialInstanceBasePropertyOverrides InheritedProperties;
		Material->UpdateStaticPermutation(FStaticParameterSet(), InheritedProperties);
		Material->PostEditChange();
		Material->MarkPackageDirty();
	}
	if (Prepared.Type == TEXT("motlist"))
	{
		for (const auto& Clip : Prepared.Motions.Clips)
		{
			const FString Package = TargetPackage(Request, MotionLogicalPath(Prepared, Clip), TEXT("A_"));
			bool bWrite;
			auto* Sequence = CastChecked<UAnimSequence>(Acquire(Package, UAnimSequence::StaticClass(), bWrite));
			if (bWrite)
			{
				FString Error;
				if (!BuildAnimation(Sequence, AnimationSkeleton, Clip, Prepared.Source, Error)) return Fail(Package, Error);
			}
		}
	}
	if (Prepared.Type == TEXT("mesh"))
	{
		FString Error;
		bool bWrite;
		if (Prepared.Mesh.Bones.IsEmpty())
		{
			auto* Mesh = CastChecked<UStaticMesh>(Acquire(MainPackage, UStaticMesh::StaticClass(), bWrite));
			if (!BuildStatic(Mesh, Prepared.Mesh, Materials, Prepared.Source, Error))
			{
				return Fail(MainPackage, Error);
			}
		}
		else
		{
			bool bWriteSkeleton;
			auto* Skeleton = CastChecked<USkeleton>(Acquire(TargetPackage(Request, Prepared.LogicalPath, TEXT("SKEL_")), USkeleton::StaticClass(), bWriteSkeleton));
			auto* Mesh = CastChecked<USkeletalMesh>(Acquire(MainPackage, USkeletalMesh::StaticClass(), bWrite));
			if (!BuildSkeletal(Mesh, Skeleton, Prepared.Mesh, Materials, Prepared.Source, Error, bWriteSkeleton))
			{
				return Fail(MainPackage, Error);
			}
		}
	}
	FAssetCompilingManager::Get().FinishCompilationForObjects(ToSave);
	for (UObject* Object : ToSave)
	{
		if (auto* Sequence = Cast<UAnimSequence>(Object))
		{
			Sequence->WaitOnExistingCompression();
			if (!Sequence->IsCompressedDataValid())
			{
				return Fail(Sequence->GetPathName(), NSLOCTEXT("RE2UE", "AnimationCompressionFailed", "Animation compression did not produce valid playback data.").ToString());
			}
		}
		UPackage* Package = Object->GetOutermost();
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Package, Object, *Filename, Args))
		{
			return Fail(Package->GetName(), NSLOCTEXT("RE2UE", "UEFailedToSaveTheAsset", "UE failed to save the asset").ToString());
		}
	}
	for (const auto& Target : Plan)
	{
		Completed.Add(Target.Package);
	}
	Result.MainAsset = MainPackage;
	Result.Outcome = EREItemOutcome::Imported;
	return true;
}
