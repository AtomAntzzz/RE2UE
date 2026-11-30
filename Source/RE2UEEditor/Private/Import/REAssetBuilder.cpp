#include "REAssetBuilder.h"
#include "REMeshBuilder.h"
#include "REMaterialRoute.h"
#include "REAnimationBuilder.h"
#include "REOwnedChain.h"
#include "REGroomBuilder.h"
#include "GroomAsset.h"
#include "REGroomPhysicsBuilder.h"
#include "GroomBindingAsset.h"
#include "REChainBuilder.h"
#include "RESceneBuilder.h"
#include "REMotfsmImporter.h"
#include "Operations/RELocomotionPreparation.h"
#include "REMotionSourceData.h"
#include "REMotionLibrarySource.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Operations/REScenePreparation.h"
#include "Operations/REMaterialSurface.h"
#include "Engine/World.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/MetaData.h"
#include "Animation/AnimSequence.h"
#include "Engine/Texture2D.h"
#include "Engine/Texture2DArray.h"
#include "Engine/TextureCube.h"
#include "Engine/VolumeTexture.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/Material.h"
#include "MaterialShared.h"
#include "EditorFramework/AssetImportData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetCompilingManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"
#include "UObject/SavePackage.h"
#include "ObjectTools.h"

static void ApplyMaterialInputs(UMaterialInstanceConstant* Material, UMaterialInterface* RouteInstance, const FREPreparedMaterial& M,
    TFunctionRef<UTexture*(const FString&, bool)> FindTexture, UTexture* PreviewEmission = nullptr)
{
	Material->PreEditChange(nullptr);
	Material->ClearParameterValuesEditorOnly();
	Material->SetParentEditorOnly(RouteInstance);
	if (!M.BaseTexture.IsEmpty())
	{
		Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseMap")), FindTexture(M.BaseTexture, true));
	}
	if (!M.NormalTexture.IsEmpty())
	{
		Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("PackedMap")), FindTexture(M.NormalTexture, false));
	}
	if (!M.MaskTexture.IsEmpty())
	{
		Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MaskMap")), FindTexture(M.MaskTexture, false));
	}
	if (!M.EmissiveTexture.IsEmpty())
	{
		Material->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EmissiveMap")), PreviewEmission ? PreviewEmission : FindTexture(M.EmissiveTexture, true));
	}
	for (const auto& Texture : M.ExtraTextures)
	{
		Material->SetTextureParameterValueEditorOnly(
		    FMaterialParameterInfo(Texture.Key), FindTexture(Texture.Value, M.ExtraSRGBTextures.Contains(Texture.Key)));
	}
	for (const auto& Parameter : M.Scalars)
	{
		if (!RE2UE::IsMaterialRouteScalar(Parameter.Key))
		{
			Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Parameter.Key), Parameter.Value);
		}
	}
	for (const auto& Parameter : M.Vectors)
	{
		if (!RE2UE::IsMaterialRouteVector(Parameter.Key))
		{
			Material->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(Parameter.Key), Parameter.Value);
		}
	}
	// Reimport must remove old MI overrides as well as assign the new parent.
	FMaterialInstanceBasePropertyOverrides InheritedProperties;
	Material->UpdateStaticPermutation(FStaticParameterSet(), InheritedProperties);
	Material->PostEditChange();
}

bool RE2UE::BuildThumbnailMaterials(TArray<FREPreparedMaterial>& MaterialData, const TArray<FREPreparedTexture>& TextureData,
    TMap<FString, TStrongObjectPtr<UMaterialInstanceConstant>>& Routes, TArray<UMaterialInterface*>& Materials, FString& Error)
{
	TMap<FString, UTexture*> ColorTextures, LinearTextures, PreviewEmissions;
	for (const auto& T : TextureData)
	{
		// Material inputs accepted by Prepare are two-dimensional.
		if (T.Shape != ERETextureShape::Texture2D) continue;
		// The capture is 512 pixels wide before downsampling. Avoid uploading full-size game maps.
		const int32 LongSide = FMath::Max(T.Image.SizeX, T.Image.SizeY);
		FImage Reduced;
		const FImage* Image = &T.Image;
		if (LongSide > 512)
		{
			T.Image.ResizeTo(Reduced, FMath::Max(1, T.Image.SizeX * 512 / LongSide), FMath::Max(1, T.Image.SizeY * 512 / LongSide), T.Image.Format, T.Image.GammaSpace);
			Image = &Reduced;
		}
		if (T.bSRGB && MaterialData.ContainsByPredicate([&](const FREPreparedMaterial& M) { return IsWildsItemSurface(M.Data) && M.EmissiveTexture == T.LogicalPath; }))
		{
			// Blender loads EMI as Non-Color and multiplies emission strength by its grayscale.
			// Bake that factor into this preview-only copy; other slots may share the original.
			FImageView RawEmission = *Image;
			RawEmission.GammaSpace = EGammaSpace::Linear;
			FImage Modulated(Image->SizeX, Image->SizeY, ERawImageFormat::RGBA32F, EGammaSpace::Linear);
			FImageCore::CopyImage(RawEmission, Modulated);
			for (FLinearColor& Pixel : Modulated.AsRGBA32F())
			{
				const float Luminance = .2126f * Pixel.R + .7152f * Pixel.G + .0722f * Pixel.B;
				Pixel.R *= Luminance;
				Pixel.G *= Luminance;
				Pixel.B *= Luminance;
			}
			PreviewEmissions.Add(T.LogicalPath, UTexture2D::CreateTransientFromImage(&Modulated));
		}
		auto* Texture = UTexture2D::CreateTransientFromImage(Image);
		Texture->SRGB = T.bSRGB && T.Image.Format != ERawImageFormat::RGBA32F;
		Texture->UpdateResource();
		(T.bSRGB ? ColorTextures : LinearTextures).Add(T.LogicalPath, Texture);
	}
	for (auto& M : MaterialData)
	{
		if (M.Data.Master.IsEmpty())
		{
			Materials.Add(UMaterial::GetDefaultMaterial(MD_Surface));
			continue;
		}
		UTexture* PreviewEmission = nullptr;
		if (IsWildsItemSurface(M.Data))
		{
			// Reproduce the original library preview's backface culling and reduced EMI.
			M.bTwoSided = false;
			PreviewEmission = PreviewEmissions.FindRef(M.EmissiveTexture);
			if (PreviewEmission)
			{
				if (const auto* Intensity = M.Data.Parameters.Find(TEXT("Emissive_Intensity")); Intensity && Intensity->Num() == 1)
				{
					M.Scalars.Add(TEXT("EmissiveStrength"), .1f * (*Intensity)[0]);
				}
			}
		}
		const auto Route = DescribeMaterialRoute(M);
		auto& RouteInstance = Routes.FindOrAdd(Route.Name());
		if (!RouteInstance)
		{
			const FString Path = TEXT("/RE2UE/Materials/") + M.Parent + TEXT(".") + M.Parent;
			auto* Parent = LoadObject<UMaterialInterface>(nullptr, *Path);
			if (!Parent)
			{
				Error = NSLOCTEXT("RE2UE", "APluginParentMaterialIsMissing", "A plugin parent material is missing").ToString() + TEXT(" ") + Path;
				return false;
			}
			RouteInstance.Reset(NewObject<UMaterialInstanceConstant>(GetTransientPackage(), NAME_None, RF_Transient));
			ApplyMaterialRoute(RouteInstance.Get(), Parent, Route);
			// A newly created transient route needs its static switches compiled before the single-frame capture.
			FMaterialUpdateContext Update;
			Update.AddMaterialInstance(RouteInstance.Get());
			RouteInstance->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Synchronous);
		}
		auto* Material = NewObject<UMaterialInstanceConstant>(GetTransientPackage(), NAME_None, RF_Transient);
		ApplyMaterialInputs(Material, RouteInstance.Get(), M, [&](const FString& Path, bool bColor)
		{
			return (bColor ? ColorTextures : LinearTextures).FindChecked(Path);
		}, PreviewEmission);
		Materials.Add(Material);
	}
	return true;
}

UClass* RE2UE::TextureClass(ERETextureShape Shape)
{
	switch (Shape)
	{
	case ERETextureShape::Texture2D:
		return UTexture2D::StaticClass();
	case ERETextureShape::Texture2DArray:
		return UTexture2DArray::StaticClass();
	case ERETextureShape::Cube:
		return UTextureCube::StaticClass();
	case ERETextureShape::Volume:
		return UVolumeTexture::StaticClass();
	}
	checkNoEntry();
	return nullptr;
}

UObject* RE2UE::ExistingAsset(const FString& Package)
{
	const FString ObjectPath = Package + TEXT(".") + FPackageName::GetShortName(Package);
	if (UObject* Loaded = FindObject<UObject>(nullptr, *ObjectPath))
	{
		return Loaded;
	}
	return FPackageName::DoesPackageExist(Package) ? LoadObject<UObject>(nullptr, *ObjectPath) : nullptr;
}

static bool IsSelectedClip(const FREPreparedAsset& Prepared, const FREMotionClip& Clip, const FREOperationRequest& Request)
{
	const auto& Excluded = Request.AnimationOptions.ExcludedClips;
	return Excluded.IsEmpty() || !Excluded.Contains(FREAnimationImportSettings::ClipKey(Prepared.Result.Key, Clip.BankEntryIndex, Clip.SlotIndex, Clip.MotionId));
}

static FString MotionLogicalPath(const FREPreparedAsset& Prepared, const FREMotionClip& Clip)
{
	const FString BankPart = Clip.BankEntryIndex == INDEX_NONE ? FString() : FString::Printf(TEXT("_bank%d"), Clip.BankEntryIndex);
	return FPaths::GetPath(Prepared.LogicalPath) /
	       (FPaths::GetBaseFilename(Prepared.LogicalPath) + BankPart + FString::Printf(TEXT("_%d_%u_"), Clip.SlotIndex, Clip.MotionId) + ObjectTools::SanitizeObjectName(Clip.Name) + TEXT(".anim"));
}

static FString PreparedMaterialPackage(const FREOperationRequest& Request, const FREPreparedAsset& Prepared, const FString& Slot)
{
	if (Prepared.Type == TEXT("strands"))
	{
		const FString Package = RE2UE::GroomPackage(Request, Prepared.LogicalPath);
		return FPaths::GetPath(Package) / (TEXT("MI_Groom_") + FPaths::GetCleanFilename(Package).RightChop(3));
	}
	return RE2UE::MaterialTargetPackage(Request, Prepared.LogicalPath, Slot);
}

TArray<FREAssetTarget> RE2UE::Targets(const FREPreparedAsset& Prepared, const FREOperationRequest& Request)
{
	TArray<FREAssetTarget> Out;
	if (Prepared.Type == TEXT("motfsm2") || Prepared.Type == TEXT("fsmv2") || (IsPlayerLocomotionBank(Prepared.LogicalPath) && Request.AnimationOptions.UsesPlayerLocomotion(Request.LocomotionTargetMesh)))
	{
		return MotfsmTargets(Prepared, Request);
	}
	if (Prepared.Type == TEXT("scn"))
	{
		const auto ChildRequest = SceneDependencyRequest(Request);
		for (const auto& Pair : Prepared.SceneMeshes)
		{
			if (Pair.Value->Result.Outcome == EREItemOutcome::Validated)
			{
				for (auto Target : Targets(*Pair.Value, ChildRequest))
				{
					Target.bDependency = true;
					Out.Add(MoveTemp(Target));
				}
			}
		}
		Out.Add({TargetPackage(Request, Prepared.LogicalPath, TEXT("L_")), Prepared.Source, UWorld::StaticClass()});
		return Out;
	}
	if (Prepared.Type == TEXT("chain") || Prepared.Type == TEXT("chain2"))
	{
		Out.Add({TargetPackage(Request, Prepared.LogicalPath, TEXT("PA_")), Prepared.Source + TEXT("|physics"), UPhysicsAsset::StaticClass()});
		if (Request.ChainOptions.bGeneratePostProcessAnimBP)
		{
			Out.Add({TargetPackage(Request, Prepared.LogicalPath, TEXT("ABP_")), Prepared.Source + TEXT("|postprocess"), UAnimBlueprint::StaticClass()});
		}
		return Out;
	}
	if (Prepared.Type == TEXT("mot") || Prepared.Type == TEXT("motlist") || Prepared.Type == TEXT("motbank"))
	{
		if (Request.AnimationOptions.bImportMotionSourceData && HasMotionSourceData(Prepared))
		{
			Out.Add({TargetPackage(Request, Prepared.LogicalPath, TEXT("ML_")), Prepared.Source + TEXT("|sourceData"), UREMotionLibrarySource::StaticClass()});
		}
		for (const auto& Clip : Prepared.Motions.Clips)
		{
			if (!IsSelectedClip(Prepared, Clip, Request)) continue;
			const FString Logical = MotionLogicalPath(Prepared, Clip);
			const FString BankPart = Clip.BankEntryIndex == INDEX_NONE ? FString() : FString::Printf(TEXT("|bank:%d"), Clip.BankEntryIndex);
			Out.Add({TargetPackage(Request, Logical, TEXT("A_")), Prepared.Source + BankPart + FString::Printf(TEXT("|motion:%d"), Clip.SlotIndex), UAnimSequence::StaticClass()});
		}
		return Out;
	}
	for (const auto& T : Prepared.Textures)
	{
		Out.Add({TextureTargetPackage(Request, T.LogicalPath, T.bSRGB), T.Identity, TextureClass(T.Shape), Prepared.Type != TEXT("tex")});
	}
	for (const auto& M : Prepared.Materials)
	{
		if (M.bDefaultSlot) continue;
		if (!M.bReuseExisting)
		{
			const auto Route = DescribeMaterialRoute(M);
			const FString Package = MaterialRoutePackage(Request, Route);
			if (!Out.ContainsByPredicate([&](const FREAssetTarget& Target) { return Target.Package == Package; }))
			{
				Out.Add({Package, Route.Name(), UMaterialInstanceConstant::StaticClass(), true});
			}
		}
		// A directly selected MDF and a mesh referencing its record produce the same MI.
		const FString& Definition = M.Data.DefinitionSource.IsEmpty() ? Prepared.LogicalPath : M.Data.DefinitionSource;
		Out.Add({PreparedMaterialPackage(Request, Prepared, M.Data.Name), Definition + TEXT("|") + M.Data.Name, UMaterialInstanceConstant::StaticClass(), Prepared.Type != TEXT("mdf2")});
	}
	if (Prepared.Type == TEXT("strands"))
	{
		if (!Prepared.GroomPhysics.Capsules.IsEmpty())
		{
			Out.Add({GroomPackage(Request, Prepared.LogicalPath) + TEXT("_Collision"), Prepared.Source + TEXT("|groom collision"), UPhysicsAsset::StaticClass(), true});
		}
		if (!Request.GroomTargetMesh.IsEmpty())
		{
			Out.Add({StandaloneGroomBindingPackage(Request, Prepared.LogicalPath, Request.GroomTargetMesh),
			    FPackageName::ObjectPathToPackageName(Request.GroomTargetMesh) + TEXT("|") + Prepared.Source, UGroomBindingAsset::StaticClass()});
		}
		Out.Add({GroomPackage(Request, Prepared.LogicalPath), Prepared.Source, UGroomAsset::StaticClass()});
		return Out;
	}
	if (Prepared.Type == TEXT("mesh") || Prepared.Type == TEXT("stmesh"))
	{
		const bool bSkinned = !Prepared.Mesh.Bones.IsEmpty();
		for (const auto& Hair : Prepared.OwnedGrooms)
		{
			for (auto Target : Targets(*Hair, Request))
			{
				Target.bDependency = true;
				Target.bOptionalGroom = true;
				Out.Add(MoveTemp(Target));
			}
			if (bSkinned)
			{
				Out.Add({GroomBindingPackage(Request, Prepared.LogicalPath, Hair->LogicalPath), Prepared.LogicalPath + TEXT("|") + Hair->Source, UGroomBindingAsset::StaticClass(), true, true});
			}
		}
		if (bSkinned && Request.MeshSkeleton.IsEmpty())
		{
			Out.Add({TargetPackage(Request, Prepared.LogicalPath, TEXT("SKEL_")), Prepared.Source + TEXT("|skeleton"), USkeleton::StaticClass(), true});
		}
		if (Prepared.ShadowMesh)
		{
			Out.Add({TargetPackage(Request, Prepared.LogicalPath, TEXT("SH_")), Prepared.Source + TEXT("|shadow"), bSkinned ? USkeletalMesh::StaticClass() : UStaticMesh::StaticClass()});
		}
		Out.Add({TargetPackage(Request, Prepared.LogicalPath, bSkinned ? TEXT("SK_") : TEXT("SM_")), Prepared.Source, bSkinned ? USkeletalMesh::StaticClass() : UStaticMesh::StaticClass()});
	}
	return Out;
}

void FREImportChanges::Cleanup(FREItemResult& Result) const
{
	// Walk only the graph touched by this import. Existing objects are never
	// rolled back; keep the new dependencies they actually reference.
	TArray<UObject*> Referencers = Modified;
	TSet<UObject*> Retained;
	for (int32 Index = 0; Index < Referencers.Num(); ++Index)
	{
		TArray<UObject*> References;
		FReferenceFinder Finder(References, nullptr, false, true, false, true);
		UObject* Owner = Referencers[Index];
		Finder.FindReferences(Owner);
		// A level owns its actors and components; their mesh references are not direct references of the UWorld.
		ForEachObjectWithOuter(Owner, [&](UObject* Inner) { Finder.FindReferences(Inner); }, EGetObjectsFlags::IncludeNestedObjects);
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
			RE2UE::Issue(Result,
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
		RE2UE::Issue(Result,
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
		if (FPackageName::DoesPackageExist(Package) || RE2UE::ExistingAsset(Package))
		{
			RE2UE::Issue(Result,
			    TEXT("CleanupResidual"),
			    TEXT("Cleanup"),
			    Package,
			    NSLOCTEXT("RE2UE", "NewAssetsCouldNotBeCleanedUp", "New assets could not be cleaned up").ToString(),
			    NSLOCTEXT("RE2UE", "CheckForLeftoverAssets", "Check for leftover assets").ToString(),
			    false);
		}
		else
		{
			Result.Assets.Remove(Package);
		}
	}
}

namespace RE2UE
{
static bool ImportPrimary(FREPreparedAsset& Prepared, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result, FREImportChanges* SceneChanges, TFunctionRef<void(FText, int32, int32)> Progress, const FString* GroomOwner, USkeletalMesh* GroomMesh)
{
	if (Prepared.Type == TEXT("motfsm2") || Prepared.Type == TEXT("fsmv2") || (IsPlayerLocomotionBank(Prepared.LogicalPath) && Request.AnimationOptions.UsesPlayerLocomotion(Request.LocomotionTargetMesh)))
	{
		return ImportMotfsm(Prepared, Request, Completed, Result);
	}
	if (Prepared.Type == TEXT("scn"))
	{
		return ImportScene(Prepared, Request, Completed, Result);
	}
	const bool bChain = Prepared.Type == TEXT("chain") || Prepared.Type == TEXT("chain2");
	USkeletalMesh* ChainMesh = nullptr;
	if (bChain)
	{
		ChainMesh = Request.ChainTargetMesh.IsEmpty() ? nullptr : LoadObject<USkeletalMesh>(nullptr, *Request.ChainTargetMesh);
		if (!ChainMesh)
		{
			Issue(Result,
			    TEXT("MissingChainMesh"),
			    TEXT("Preflight"),
			    Request.ChainTargetMesh,
			    NSLOCTEXT("RE2UE", "SelectChainMesh", "A target Skeletal Mesh is required to import bone physics.").ToString(),
			    NSLOCTEXT("RE2UE", "ChooseChainMesh", "Select the imported character's Skeletal Mesh in Import Options.").ToString());
			return false;
		}
		FString Error;
		TArray<FString> Warnings;
		const auto& Options = Request.ChainOptions;
		if (Options.bGeneratePostProcessAnimBP && Options.SimulationSpace == EREChainSimulationSpace::BaseBoneSpace &&
		    ChainMesh->GetRefSkeleton().FindBoneIndex(Options.BaseBone) == INDEX_NONE)
		{
			Issue(Result, TEXT("InvalidChainBaseBone"), TEXT("Preflight"), Options.BaseBone.ToString(),
			    NSLOCTEXT("RE2UE", "InvalidChainBaseBone", "The base bone is missing from the target Skeletal Mesh.").ToString(),
			    NSLOCTEXT("RE2UE", "ChooseChainBaseBone", "Enter a bone name from the selected Skeletal Mesh.").ToString());
			return false;
		}
		if (Options.bAssignToTargetMesh)
		{
			const FString Filename = FPackageName::LongPackageNameToFilename(ChainMesh->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension());
			if (IFileManager::Get().IsReadOnly(*Filename))
			{
				Issue(Result, TEXT("ReadOnlyTarget"), TEXT("Preflight"), Filename,
				    NSLOCTEXT("RE2UE", "TheTargetFileIsReadOnly", "The target file is read-only").ToString(),
				    NSLOCTEXT("RE2UE", "CheckOutTheFileOrSelectAWritableFolder", "Check out the file or select a writable folder").ToString());
				return false;
			}
		}
		if (!CheckChainMesh(Prepared.Chain, ChainMesh, Error, Warnings))
		{
			Issue(Result,
			    TEXT("IncompatibleChainMesh"),
			    TEXT("Preflight"),
			    Prepared.Source,
			    Error,
			    NSLOCTEXT("RE2UE", "ChooseMatchingChainMesh", "Choose a Skeletal Mesh with matching source bone names and hierarchy.").ToString());
			return false;
		}
	}
	if (!GroomOwner && Prepared.Type == TEXT("strands") && !Request.GroomTargetMesh.IsEmpty())
	{
		GroomMesh = LoadObject<USkeletalMesh>(nullptr, *Request.GroomTargetMesh);
		if (!GroomMesh)
		{
			Issue(Result,
			    TEXT("InvalidGroomTargetMesh"),
			    TEXT("Preflight"),
			    Request.GroomTargetMesh,
			    NSLOCTEXT("RE2UE", "GroomTargetMeshMissing", "Could not load the selected Skeletal Mesh.").ToString(),
			    NSLOCTEXT("RE2UE", "ChooseGroomTargetMesh", "Select an imported Skeletal Mesh in Import Options, or clear the field to import only the Groom asset.").ToString());
			return false;
		}
	}
	USkeleton* SharedSkeleton = nullptr;
	if (!Request.MeshSkeleton.IsEmpty() && !Prepared.Mesh.Bones.IsEmpty())
	{
		SharedSkeleton = LoadObject<USkeleton>(nullptr, *Request.MeshSkeleton);
		FString Error;
		if (!SharedSkeleton || !CheckMeshSkeleton(Prepared.Mesh, *SharedSkeleton, Error) ||
		    (Prepared.ShadowMesh && !CheckMeshSkeleton(*Prepared.ShadowMesh, *SharedSkeleton, Error)))
		{
			Issue(Result, TEXT("InvalidMeshSkeleton"), TEXT("Preflight"), Request.MeshSkeleton,
			    SharedSkeleton ? Error : NSLOCTEXT("RE2UE", "MeshSkeletonMissing", "Could not load the selected Skeleton.").ToString(),
			    NSLOCTEXT("RE2UE", "MeshSkeletonHint", "Choose a Skeleton with matching bone names and parents, or clear the selection to generate one.").ToString());
			return false;
		}
	}
	USkeleton* AnimationSkeleton = nullptr;
	TSharedPtr<FJsonObject> MotionSourceJson;
	if (Prepared.Type == TEXT("mot") || Prepared.Type == TEXT("motlist") || Prepared.Type == TEXT("motbank"))
	{
		const bool bHadPlayableClips = Prepared.Motions.Clips.ContainsByPredicate([&](const FREMotionClip& Clip) { return IsSelectedClip(Prepared, Clip, Request); });
		AnimationSkeleton = Request.AnimationSkeleton.IsEmpty() ? nullptr : LoadObject<USkeleton>(nullptr, *Request.AnimationSkeleton);
		if (bHadPlayableClips && !AnimationSkeleton)
		{
			Issue(Result,
			    TEXT("MissingAnimationSkeleton"),
			    TEXT("Preflight"),
			    Request.AnimationSkeleton,
			    NSLOCTEXT("RE2UE", "SelectAnimationSkeleton", "A target Skeleton is required to import animations.").ToString(),
			    NSLOCTEXT("RE2UE", "ChooseCharacterSkeleton", "Select the imported character's Skeleton in Import Options.").ToString());
			return false;
		}
		if (Prepared.bAnimationMetadataOnly)
		{
			for (const FREFileStamp& Stamp : Prepared.Files)
			{
				if (IFileManager::Get().FileSize(*Stamp.Path) == Stamp.Size && IFileManager::Get().GetTimeStamp(*Stamp.Path) == Stamp.Modified)
				{
					continue;
				}
				Issue(Result,
				    TEXT("AnimationSourceChanged"),
				    TEXT("Preflight"),
				    Prepared.Source,
				    NSLOCTEXT("RE2UE", "AnimationSourceChanged", "The animation source changed after preparation.").ToString(),
				    NSLOCTEXT("RE2UE", "StartTheImportAgain", "Start the import again").ToString());
				return false;
			}
			TArray<uint8> Bytes;
			FString Error;
			auto ReadExternalMotion = [&](const FString& Resource, TArray<uint8>& Data, FString& ReadError)
			{
				const FString* Source = Prepared.ExternalMotionSources.Find(Resource);
				if (Source && FFileHelper::LoadFileToArray(Data, **Source)) return true;
				ReadError = TEXT("external MOT source unavailable: ") + Resource;
				return false;
			};
			if (Prepared.Type == TEXT("motbank"))
			{
				FREMotionList Reloaded;
				for (int32 I = 0; I < Prepared.MotionBank.Entries.Num(); ++I)
				{
					const FString* Source = Prepared.MotionBankSources.Find(I);
					if (!Source)
					{
						continue; // References which failed preparation remain diagnosed and omitted.
					}
					FREMotionList List;
					if (!FFileHelper::LoadFileToArray(Bytes, **Source))
					{
						Error = TEXT("Could not reload MOTLIST: ") + *Source;
						break;
					}
					if (!ReadMotlist(Bytes, *Source, List, Error))
					{
						break;
					}
					ResolveExternalMotionActions(List, ReadExternalMotion);
					for (auto& Clip : List.Clips)
					{
						Clip.BankEntryIndex = I;
						Clip.MotlistSource = *Source;
						Reloaded.Clips.Add(MoveTemp(Clip));
					}
					for (auto& Clip : List.UnboundActions)
					{
						Clip.BankEntryIndex = I;
						Reloaded.UnboundActions.Add(MoveTemp(Clip));
					}
					for (auto& Tree : List.Trees)
					{
						Tree->SetNumberField(TEXT("bankEntryIndex"), I);
						Reloaded.Trees.Add(MoveTemp(Tree));
					}
					for (auto& Empty : List.EmptyActions)
					{
						Empty.BankEntryIndex = I;
						Reloaded.EmptyActions.Add(MoveTemp(Empty));
					}
				}
				if (Error.IsEmpty())
				{
					Prepared.Motions.Clips = MoveTemp(Reloaded.Clips);
					Prepared.Motions.UnboundActions = MoveTemp(Reloaded.UnboundActions);
					Prepared.Motions.Trees = MoveTemp(Reloaded.Trees);
					Prepared.Motions.EmptyActions = MoveTemp(Reloaded.EmptyActions);
					Prepared.bAnimationMetadataOnly = false;
				}
			}
			else if (!FFileHelper::LoadFileToArray(Bytes, *Prepared.Source))
			{
				Error = NSLOCTEXT("RE2UE", "CouldNotReadTheSourceFile", "Could not read the source file").ToString();
			}
			else if (Prepared.Type == TEXT("mot"))
			{
				Prepared.bAnimationMetadataOnly = !ReadStandaloneMotion(Bytes, Prepared.Source, Prepared.Motions, Error);
			}
			else if (ReadMotlist(Bytes, Prepared.Source, Prepared.Motions, Error))
			{
				ResolveExternalMotionActions(Prepared.Motions, ReadExternalMotion);
				Prepared.bAnimationMetadataOnly = false;
			}
			if (Prepared.bAnimationMetadataOnly)
			{
				Issue(Result, TEXT("AnimationReloadFailed"), TEXT("Preflight"), Prepared.Source, Error, NSLOCTEXT("RE2UE", "StartTheImportAgain", "Start the import again").ToString());
				return false;
			}
		}
		// Preserve source identities before target-specific compatibility removes clips.
		if (Request.AnimationOptions.bImportMotionSourceData && HasMotionSourceData(Prepared))
		{
			MotionSourceJson = MotionSourceData(Prepared);
			Prepared.bKeepMotionSourceData = true;
		}
		Prepared.Motions.Clips.RemoveAll([&](const FREMotionClip& Clip)
		{
			if (!IsSelectedClip(Prepared, Clip, Request)) return true;
			FString Error;
			TArray<FString> Warnings;
			const bool bCompatible = CheckAnimationSkeleton(Clip, AnimationSkeleton, Error, Warnings);
			if (!bCompatible)
			{
				Warnings.Add(Error);
			}
			for (const FString& Warning : Warnings)
			{
				Issue(Result,
				    bCompatible ? TEXT("AnimationBindingWarning") : TEXT("IncompatibleMotion"),
				    TEXT("Animation"),
				    Clip.Name,
				    Warning,
				    NSLOCTEXT("RE2UE", "ReviewAnimationSkeletonBinding", "Review the source and target skeletons. Automatic retargeting is not applied.").ToString(),
				    false);
			}
			return !bCompatible;
		});
		if (Prepared.Type == TEXT("mot") && Request.AnimationOptions.FrameRangeMode == EREFrameRangeMode::SetRange)
		{
			const FInt32Interval& Range = Request.AnimationOptions.FrameImportRange;
			for (auto& Clip : Prepared.Motions.Clips)
			{
				if (Range.Min < 0 || Range.Max < Range.Min || double(Range.Max) > Clip.EndFrame)
				{
					Issue(Result, TEXT("InvalidFrameRange"), TEXT("Preflight"), Prepared.Source,
					    NSLOCTEXT("RE2UE", "MotionFrameRangeOutside", "The frame range must be inside the source motion.").ToString(),
					    NSLOCTEXT("RE2UE", "ChangeMotionFrameRange", "Choose a valid inclusive frame range or use Exported Time.").ToString());
					return false;
				}
				Clip.ImportFrameRange = FVector2f(Range.Min, Range.Max);
			}
		}
		if (!bHadPlayableClips && !MotionSourceJson)
		{
			Result.Outcome = EREItemOutcome::Skipped;
			return true;
		}
		if (bHadPlayableClips && Prepared.Motions.Clips.IsEmpty())
		{
			Issue(Result,
			    TEXT("NoCompatibleMotions"),
			    TEXT("Preflight"),
			    Prepared.Source,
			    NSLOCTEXT("RE2UE", "NoMotionsMatchSkeleton", "No supported motions can be bound to the selected Skeleton.").ToString(),
			    NSLOCTEXT("RE2UE", "ChooseMatchingSkeleton", "Choose a Skeleton with matching source bone names and hierarchy.").ToString());
			return false;
		}
	}
	if (Prepared.Type == TEXT("mdf2") && Prepared.Materials.IsEmpty())
	{
		Issue(Result,
		    TEXT("EmptyMaterialFile"),
		    TEXT("Import"),
		    Prepared.Source,
		    NSLOCTEXT("RE2UE", "EmptyMaterialFile", "The MDF contains no material definitions to import.").ToString(),
		    NSLOCTEXT("RE2UE", "SelectMaterialDefinitions", "Select an MDF containing material definitions.").ToString());
		return false;
	}
	TArray<FREAssetTarget> Plan = Targets(Prepared, Request);
	FString BindingPackage;
	if (GroomOwner)
	{
		Plan.Last().bDependency = true;
		if (GroomMesh)
		{
			BindingPackage = GroomBindingPackage(Request, *GroomOwner, Prepared.LogicalPath);
			Plan.Insert(FREAssetTarget{BindingPackage, *GroomOwner + TEXT("|") + Prepared.Source, UGroomBindingAsset::StaticClass(), true}, 0);
		}
	}
	else if (Prepared.Type == TEXT("strands") && GroomMesh)
	{
		BindingPackage = StandaloneGroomBindingPackage(Request, Prepared.LogicalPath, GroomMesh->GetPathName());
	}
	TSet<FString> KeptDependencies;
	for (const auto& Target : Plan)
	{
		// A directly selected asset may override a dependency built earlier in the same batch.
		if (Target.bDependency && (!Request.ShouldReplaceDependencies() || Completed.Contains(Target.Package)))
		{
			KeptDependencies.Add(Target.Package);
		}
	}
	for (const auto& T : Prepared.Textures)
	{
		if (T.bReuseExisting)
		{
			KeptDependencies.Add(TextureTargetPackage(Request, T.LogicalPath, T.bSRGB));
		}
	}
	for (const auto& M : Prepared.Materials)
	{
		if (M.bReuseExisting)
		{
			KeptDependencies.Add(PreparedMaterialPackage(Request, Prepared, M.Data.Name));
		}
	}
	const bool bRepairKeptChainBlueprint = bChain && !Request.bReplaceExisting && !ExistingAsset(Plan[0].Package);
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
		if (M.bReuseExisting && !ExistingAsset(PreparedMaterialPackage(Request, Prepared, M.Data.Name)))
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
		if (SharedSkeleton && !Request.bReplaceExisting && Existing && Existing->IsA<USkeletalMesh>() && CastChecked<USkeletalMesh>(Existing)->GetSkeleton() != SharedSkeleton)
		{
			Issue(Result, TEXT("MeshSkeletonConflict"), TEXT("Preflight"), Target.Package,
			    NSLOCTEXT("RE2UE", "KeptMeshSkeletonDiffers", "The existing Skeletal Mesh uses a different Skeleton.").ToString(),
			    NSLOCTEXT("RE2UE", "EnableOverrideToUpdateExistingAssets", "Enable Override to update existing assets").ToString());
			return false;
		}
		if (AnimationSkeleton && Existing && Existing->IsA<UAnimSequence>() && !Request.bReplaceExisting && CastChecked<UAnimSequence>(Existing)->GetSkeleton() != AnimationSkeleton)
		{
			Issue(Result,
			    TEXT("AnimationSkeletonConflict"),
			    TEXT("Preflight"),
			    Target.Package,
			    NSLOCTEXT("RE2UE", "ExistingAnimationSkeletonDiffers", "An existing animation uses a different Skeleton.").ToString(),
			    NSLOCTEXT("RE2UE", "OverrideAnimationSkeleton", "Enable Override to update the animation, or choose another import folder.").ToString());
			return false;
		}
		if (bChain && Existing && !Request.bReplaceExisting && Existing->GetOutermost()->GetMetaData().GetValue(Existing, TEXT("RE2UE.Chain.TargetMesh")) != ChainMesh->GetPathName())
		{
			Issue(Result,
			    TEXT("ChainMeshConflict"),
			    TEXT("Preflight"),
			    Target.Package,
			    NSLOCTEXT("RE2UE", "ExistingChainMeshDiffers", "An existing chain asset was created for a different or unrecorded Skeletal Mesh.").ToString(),
			    NSLOCTEXT("RE2UE", "OverrideChainMesh", "Enable Override to update the chain assets, or choose another import folder.").ToString());
			return false;
		}
		const FString Filename = FPackageName::LongPackageNameToFilename(Target.Package, FPackageName::GetAssetPackageExtension());
		const bool bSharedRoute = Target.Identity.StartsWith(TEXT("MR_"));
		if (IFileManager::Get().IsReadOnly(*Filename) && (!Existing || (Request.bReplaceExisting && !bSharedRoute && !KeptDependencies.Contains(Target.Package)) || (bRepairKeptChainBlueprint && Target.Class == UAnimBlueprint::StaticClass())))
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
	const bool bMultipleOutputs = Prepared.Type == TEXT("mot") || Prepared.Type == TEXT("motlist") || Prepared.Type == TEXT("motbank") || Prepared.Type == TEXT("mdf2") || bChain || GroomMesh || (Prepared.Type == TEXT("strands") && Plan.Num() > 1);
	const FString ShadowPackage = Prepared.ShadowMesh ? TargetPackage(Request, Prepared.LogicalPath, TEXT("SH_")) : FString();
	const bool bShadowExists = !Prepared.ShadowMesh || (ExistingAsset(ShadowPackage) && FPackageName::DoesPackageExist(ShadowPackage));
	const bool bAllOutputsExist =
	    !bMultipleOutputs || !Plan.ContainsByPredicate([](const FREAssetTarget& Target) { return !ExistingAsset(Target.Package) || !FPackageName::DoesPackageExist(Target.Package); });
	if (!Request.bReplaceExisting && ExistingAsset(MainPackage) && bAllOutputsExist && bShadowExists && !(bChain && Request.ChainOptions.bAssignToTargetMesh))
	{
		if (bMultipleOutputs)
		{
			for (const auto& Target : Plan)
			{
				Result.Assets.AddUnique(Target.Package);
			}
		}
		if (Prepared.ShadowMesh)
		{
			Result.Assets.AddUnique(MainPackage);
			Result.Assets.AddUnique(ShadowPackage);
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
		if (Material.bDefaultSlot || Material.bReuseExisting || Parents.Contains(Material.Parent))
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
	FREImportChanges Changes;
	TArray<UObject*> ToSave;
	auto Acquire = [&](const FString& Package, UClass* Class, bool& bWrite, bool bShared = false) -> UObject*
	{
		UObject* Object = ExistingAsset(Package);
		bWrite = !Object || (!bShared && Request.bReplaceExisting && !KeptDependencies.Contains(Package));
		if (!Object)
		{
			Object = Class == UAnimBlueprint::StaticClass()
			             ? FKismetEditorUtilities::CreateBlueprint(UAnimInstance::StaticClass(),
			                   CreatePackage(*Package),
			                   FName(FPackageName::GetShortName(Package)),
			                   BPTYPE_Normal,
			                   UAnimBlueprint::StaticClass(),
			                   UAnimBlueprintGeneratedClass::StaticClass())
			             : NewObject<UObject>(CreatePackage(*Package), Class, FName(FPackageName::GetShortName(Package)), RF_Public | RF_Standalone | RF_Transactional);
			Changes.Created.Add(Object);
			FAssetRegistryModule::AssetCreated(Object);
		}
		else if (bWrite)
		{
			Object->Modify();
			Changes.Modified.Add(Object);
		}
		// A failed earlier import can retain a new route through a modified MI.
		// Reuse its configuration, but still save it if no package exists on disk.
		if (bWrite || ((bShared || bMultipleOutputs || Package == ShadowPackage) && !FPackageName::DoesPackageExist(Package)))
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
		// Old objects modified by a failed child may still reference an earlier scene dependency.
		if (SceneChanges)
		{
			SceneChanges->Modified.Append(Changes.Modified);
		}
		Changes.Cleanup(Result);
		return false;
	};
	TMap<FString, UTexture*> Textures;
	int32 TaskStageTexturesIndex = 0;
	for (const auto& T : Prepared.Textures)
	{
		Progress(NSLOCTEXT("RE2UE", "TaskStageTextures", "Prepare textures"), TaskStageTexturesIndex++, Prepared.Textures.Num());
		const FString Package = TextureTargetPackage(Request, T.LogicalPath, T.bSRGB);
		bool bWrite;
		auto* Texture = CastChecked<UTexture>(Acquire(Package, TextureClass(T.Shape), bWrite));
		Textures.Add(Package, Texture);
		if (!bWrite)
		{
			continue;
		}
		Texture->PreEditChange(nullptr);
		auto& Metadata = Texture->GetOutermost()->GetMetaData();
		if (Prepared.Type == TEXT("tex") && Request.TextureOptions.SRGBMode != ERESRGBMode::Auto) Metadata.SetValue(Texture, TEXT("RE2UE.ForcedColorSpace"), TEXT("1"));
		else Metadata.RemoveValue(Texture, TEXT("RE2UE.ForcedColorSpace"));
		Texture->Source.Init(T.Image);
		Texture->SRGB = T.bSRGB && T.Image.Format != ERawImageFormat::RGBA32F;
		const bool bStandalone = Prepared.Type == TEXT("tex");
		const auto Compression = bStandalone ? Request.TextureOptions.CompressionPreset :
		    Prepared.Type == TEXT("mdf2") ? Request.MaterialOptions.TextureCompression : ERETextureCompressionPreset::AutoBC7;
		const bool bHDR = T.Image.Format == ERawImageFormat::RGBA32F || T.Image.Format == ERawImageFormat::RGBA16F;
		Texture->CompressionSettings = T.Image.Format == ERawImageFormat::RGBA32F ? TC_HDR_F32 :
		    T.Image.Format == ERawImageFormat::RGBA16F ? TC_HDR :
		    Compression == ERETextureCompressionPreset::DefaultDXT ? TC_Default :
		    Compression == ERETextureCompressionPreset::Normalmap ? TC_Normalmap : TC_BC7;
		Texture->CompressionNone = T.bUncompressed || (!bHDR && Compression == ERETextureCompressionPreset::Uncompressed);
		Texture->MipGenSettings = bStandalone ? Request.TextureOptions.MipGenSettings.GetValue() : TMGS_FromTextureGroup;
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
	int32 TaskStageMaterialsIndex = 0;
	for (const auto& M : Prepared.Materials)
	{
		Progress(NSLOCTEXT("RE2UE", "TaskStageMaterials", "Prepare material instances"), TaskStageMaterialsIndex++, Prepared.Materials.Num());
		if (M.bDefaultSlot)
		{
			Materials.Add(UMaterial::GetDefaultMaterial(MD_Surface));
			continue;
		}
		const FString Package = PreparedMaterialPackage(Request, Prepared, M.Data.Name);
		bool bWrite;
		auto* Material = CastChecked<UMaterialInstanceConstant>(Acquire(Package, UMaterialInstanceConstant::StaticClass(), bWrite));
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
		ApplyMaterialInputs(Material, RouteInstance, M, [&](const FString& Path, bool bColor)
		{
			return Textures.FindChecked(TextureTargetPackage(Request, Path, bColor));
		});
		Material->MarkPackageDirty();
	}
	UPhysicsAsset* AssignedPhysics = nullptr;
	UAnimBlueprint* AssignedBlueprint = nullptr;
	if (bChain)
	{
		FString Error;
		TArray<FString> Warnings;
		bool bWritePhysics;
		auto* Physics = CastChecked<UPhysicsAsset>(Acquire(Plan[0].Package, UPhysicsAsset::StaticClass(), bWritePhysics));
		if (bWritePhysics && !BuildChainPhysics(Physics, ChainMesh, Prepared.Chain, Prepared.Source, Error, Warnings))
		{
			return Fail(Plan[0].Package, Error);
		}
		UAnimBlueprint* Blueprint = nullptr;
		if (Request.ChainOptions.bGeneratePostProcessAnimBP)
		{
			bool bWriteBlueprint;
			Blueprint = CastChecked<UAnimBlueprint>(Acquire(Plan[1].Package, UAnimBlueprint::StaticClass(), bWriteBlueprint));
			if (bWriteBlueprint && !BuildChainAnimation(Blueprint, ChainMesh, Physics, Error, Request.ChainOptions))
			{
				return Fail(Plan[1].Package, Error);
			}
			if (bWritePhysics && !bWriteBlueprint)
			{
				// Deleting a Physics Asset can clear the surviving graph's reference.
				// Restore only that reference; do not replace a kept user's graph.
				Blueprint->Modify();
				Changes.Modified.AddUnique(Blueprint);
				if (!RepairChainAnimationPhysics(Blueprint, Physics, Error))
				{
					return Fail(Plan[1].Package, Error);
				}
				ToSave.AddUnique(Blueprint);
				Issue(Result,
				    TEXT("ChainReferenceRepaired"),
				    TEXT("Physics"),
				    Plan[1].Package,
				    NSLOCTEXT("RE2UE", "ChainReferenceRepaired", "Restored the Physics Asset reference. Existing Animation Blueprint settings, including gravity, were preserved.").ToString(),
				    NSLOCTEXT("RE2UE", "RebuildChainSettings", "Enable Override to rebuild both chain assets from the source settings.").ToString(),
				    false);
			}
		}
		if (Request.ChainOptions.bAssignToTargetMesh &&
		    (ChainMesh->GetPhysicsAsset() != Physics || (Blueprint && ChainMesh->GetPostProcessAnimBlueprint() != Blueprint->GeneratedClass.Get())))
		{
			// Save generated assets first. Only assign them immediately before saving the target mesh.
			AssignedPhysics = Physics;
			AssignedBlueprint = Blueprint;
			ToSave.AddUnique(ChainMesh);
		}
		for (const FString& Warning : Warnings)
		{
			Issue(Result,
			    TEXT("ChainBindingWarning"),
			    TEXT("Physics"),
			    Prepared.Source,
			    Warning,
			    NSLOCTEXT("RE2UE", "ReviewChainSimulation", "Preview the generated Physics Asset and Animation Blueprint, and adjust the simulation for your character.").ToString(),
			    false);
		}
		if (Blueprint && !Request.ChainOptions.bAssignToTargetMesh)
		{
			Issue(Result,
			    TEXT("ChainSetup"),
			    TEXT("Physics"),
			    Plan[1].Package,
			    NSLOCTEXT("RE2UE",
			        "ChainSetup",
			        "Assign the generated Animation Blueprint as the Skeletal Mesh's Post Process Anim Blueprint to enable simulation. Existing mesh settings have not been changed.")
			        .ToString(),
			    NSLOCTEXT("RE2UE", "ReviewChainSimulation", "Preview the generated Physics Asset and Animation Blueprint, and adjust the simulation for your character.").ToString(),
			    false);
		}
	}
	if (Prepared.Type == TEXT("mot") || Prepared.Type == TEXT("motlist") || Prepared.Type == TEXT("motbank"))
	{
		if (Request.AnimationOptions.bImportMotionSourceData && HasMotionSourceData(Prepared))
		{
			bool bWrite;
			auto* SourceAsset = CastChecked<UREMotionLibrarySource>(Acquire(TargetPackage(Request, Prepared.LogicalPath, TEXT("ML_")), UREMotionLibrarySource::StaticClass(), bWrite));
			if (bWrite)
			{
				SourceAsset->SourcePath = Prepared.Source;
				SourceAsset->LibraryJson.Reset();
				FJsonSerializer::Serialize(MotionSourceJson.ToSharedRef(), TJsonWriterFactory<>::Create(&SourceAsset->LibraryJson));
				SourceAsset->ImportNotes = TEXT(
				    "Source motion trees, variables, joint maps and unbound curves are preserved for inspection. Runtime rules are not executed. Unbound curves lack a verified source hierarchy/default pose and are not playable AnimSequence assets.");
			}
		}
		int32 TaskStageAnimationsIndex = 0;
		for (const auto& Clip : Prepared.Motions.Clips)
		{
			Progress(NSLOCTEXT("RE2UE", "TaskStageAnimations", "Prepare animation sequences"), TaskStageAnimationsIndex++, Prepared.Motions.Clips.Num());
			const FString Package = TargetPackage(Request, MotionLogicalPath(Prepared, Clip), TEXT("A_"));
			bool bWrite;
			auto* Sequence = CastChecked<UAnimSequence>(Acquire(Package, UAnimSequence::StaticClass(), bWrite));
			if (bWrite)
			{
				FString Error;
				const FString& MotionSource = Clip.BankEntryIndex == INDEX_NONE ? Prepared.Source : Clip.MotlistSource;
				if (!BuildAnimation(Sequence, AnimationSkeleton, Clip, MotionSource, Error, Request.AnimationOptions))
				{
					return Fail(Package, Error);
				}
				if (Clip.BankEntryIndex != INDEX_NONE)
				{
					const auto& Entry = Prepared.MotionBank.Entries[Clip.BankEntryIndex];
					auto& Metadata = Sequence->GetOutermost()->GetMetaData();
					Metadata.SetValue(Sequence, TEXT("RE2UE.Motbank.Source"), *Prepared.Source);
					Metadata.SetValue(Sequence, TEXT("RE2UE.Motbank.Entry"), *FString::FromInt(Clip.BankEntryIndex));
					Metadata.SetValue(Sequence, TEXT("RE2UE.Motbank.Identity"), *FString::Printf(TEXT("%llu"), Entry.Identity));
					Metadata.SetValue(Sequence, TEXT("RE2UE.Motbank.Attributes"), *FString::Printf(TEXT("%llu"), Entry.Attributes));
				}
			}
		}
	}
	if (Prepared.Type == TEXT("mesh") || Prepared.Type == TEXT("stmesh"))
	{
		Progress(NSLOCTEXT("RE2UE", "TaskStageMesh", "Build mesh"), 0, 1);
		FString Error;
		bool bWrite;
		if (Prepared.Mesh.Bones.IsEmpty())
		{
			auto* Mesh = CastChecked<UStaticMesh>(Acquire(MainPackage, UStaticMesh::StaticClass(), bWrite));
			if (bWrite && !BuildStatic(Mesh, Prepared.Mesh, Materials, Prepared.Source, Error, Request.MeshOptions))
			{
				return Fail(MainPackage, Error);
			}
			if (bWrite)
			{
				auto& Metadata = Mesh->GetOutermost()->GetMetaData();
				if (Request.MeshOptions.bImportAsStaticMesh) Metadata.SetValue(Mesh, TEXT("RE2UE.ForcedStaticMesh"), TEXT("1"));
				else Metadata.RemoveValue(Mesh, TEXT("RE2UE.ForcedStaticMesh"));
			}
			if (Prepared.ShadowMesh)
			{
				auto* Shadow = CastChecked<UStaticMesh>(Acquire(ShadowPackage, UStaticMesh::StaticClass(), bWrite));
				if (bWrite && !BuildStatic(Shadow, *Prepared.ShadowMesh, Materials, Prepared.Source, Error, Request.MeshOptions)) return Fail(ShadowPackage, Error);
			}
		}
		else
		{
			auto* Mesh = CastChecked<USkeletalMesh>(Acquire(MainPackage, USkeletalMesh::StaticClass(), bWrite));
			bool bWriteSkeleton = false;
			auto* Skeleton = SharedSkeleton;
			if (!Skeleton)
			{
				Skeleton = bWrite ? CastChecked<USkeleton>(Acquire(TargetPackage(Request, Prepared.LogicalPath, TEXT("SKEL_")), USkeleton::StaticClass(), bWriteSkeleton)) : Mesh->GetSkeleton();
			}
			if (bWrite && !BuildSkeletal(Mesh, Skeleton, Prepared.Mesh, Materials, Prepared.Source, Error, bWriteSkeleton, Request.MeshOptions))
			{
				return Fail(MainPackage, Error);
			}
			if (Prepared.ShadowMesh)
			{
				bool bWriteShadow;
				auto* Shadow = CastChecked<USkeletalMesh>(Acquire(ShadowPackage, USkeletalMesh::StaticClass(), bWriteShadow));
				if (bWriteShadow && (!Skeleton || !BuildSkeletal(Shadow, Skeleton, *Prepared.ShadowMesh, Materials, Prepared.Source, Error, false, Request.MeshOptions)))
				{
					return Fail(ShadowPackage, Skeleton ? Error : TEXT("The kept main mesh has no skeleton for its shadow mesh"));
				}
			}
			if (bWrite && Prepared.OwnedChain)
			{
				AttachOwnedChain(*Prepared.OwnedChain, Mesh, Request, Completed, Result);
			}
		}
	}
	if (Prepared.Type == TEXT("strands"))
	{
		bool bWrite;
		if (!Prepared.GroomPhysics.Capsules.IsEmpty())
		{
			const FString CollisionPackage = MainPackage + TEXT("_Collision");
			auto* Asset = CastChecked<UPhysicsAsset>(Acquire(CollisionPackage, UPhysicsAsset::StaticClass(), bWrite));
			FString CollisionError;
			if (bWrite && !BuildGroomCollision(*Asset, GroomMesh, Prepared.GroomPhysics.Capsules, CollisionError)) return Fail(CollisionPackage, CollisionError);
		}
		auto* Groom = CastChecked<UGroomAsset>(Acquire(MainPackage, UGroomAsset::StaticClass(), bWrite));
		if (bWrite && !BuildGroom(*Groom, Prepared, Materials.IsEmpty() ? nullptr : Materials[0], Request.GroomOptions)) return Fail(Prepared.Source, TEXT("Unreal could not build the groom curves."));
		if (GroomMesh)
		{
			auto* Binding = CastChecked<UGroomBindingAsset>(Acquire(BindingPackage, UGroomBindingAsset::StaticClass(), bWrite));
			if (bWrite)
			{
				UObject* Inputs[] = {GroomMesh, Groom};
				FAssetCompilingManager::Get().FinishCompilationForObjects(Inputs);
				Binding->SetGroom(Groom);
				Binding->SetTargetSkeletalMesh(GroomMesh);
				Binding->Build();
				UObject* Outputs[] = {Binding};
				FAssetCompilingManager::Get().FinishCompilationForObjects(Outputs);
				if (!Binding->IsValid()) return Fail(BindingPackage, TEXT("Unreal could not bind the groom roots to the skeletal mesh."));
			}
		}
	}
	FAssetCompilingManager::Get().FinishCompilationForObjects(ToSave);
	int32 TaskStageSaveIndex = 0;
	for (UObject* Object : ToSave)
	{
		Progress(NSLOCTEXT("RE2UE", "TaskStageSave", "Save asset packages"), TaskStageSaveIndex++, ToSave.Num());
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
		UPhysicsAsset* PreviousPhysics = nullptr;
		TSubclassOf<UAnimInstance> PreviousBlueprint;
		if (Object == ChainMesh)
		{
			PreviousPhysics = ChainMesh->GetPhysicsAsset();
			PreviousBlueprint = ChainMesh->GetPostProcessAnimBlueprint();
			ChainMesh->Modify();
			ChainMesh->SetPhysicsAsset(AssignedPhysics);
			if (AssignedBlueprint) ChainMesh->SetPostProcessAnimBlueprint(AssignedBlueprint->GeneratedClass.Get());
			ChainMesh->MarkPackageDirty();
		}
		if (!UPackage::SavePackage(Package, Object, *Filename, Args))
		{
			if (Object == ChainMesh)
			{
				ChainMesh->SetPhysicsAsset(PreviousPhysics);
				ChainMesh->SetPostProcessAnimBlueprint(PreviousBlueprint);
			}
			return Fail(Package->GetName(), NSLOCTEXT("RE2UE", "UEFailedToSaveTheAsset", "UE failed to save the asset").ToString());
		}
	}
	for (const UObject* Object : ToSave)
	{
		Completed.Add(Object->GetOutermost()->GetName());
	}
	if (SceneChanges)
	{
		SceneChanges->Created.Append(Changes.Created);
		SceneChanges->Modified.Append(Changes.Modified);
	}
	Result.MainAsset = MainPackage;
	Result.Outcome = EREItemOutcome::Imported;
	return true;
}
} // namespace RE2UE

bool RE2UE::ImportPrepared(FREPreparedAsset& Prepared, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result, FREImportChanges* SceneChanges, TFunctionRef<void(FText, int32, int32)> Progress)
{
	// Save the model before building its optional hairstyles. Each hairstyle has its own rollback set.
	auto Hairstyles = MoveTemp(Prepared.OwnedGrooms);
	const bool bImported = ImportPrimary(Prepared, Request, Completed, Result, SceneChanges, Progress, nullptr, nullptr);
	Prepared.OwnedGrooms = MoveTemp(Hairstyles);
	if (!bImported || Prepared.OwnedGrooms.IsEmpty()) return bImported;

	Result.Assets.AddUnique(Result.MainAsset);
	FREOperationRequest Child = Request;
	Child.bReplaceExisting = Request.ShouldReplaceDependencies();
	Child.GroomTargetMesh.Reset();
	auto* Mesh = Cast<USkeletalMesh>(ExistingAsset(Result.MainAsset));
	for (const auto& Hair : Prepared.OwnedGrooms)
	{
		FREItemResult ChildResult;
		const bool bBuilt = ImportPrimary(*Hair, Child, Completed, ChildResult, SceneChanges, Progress, &Prepared.LogicalPath, Mesh);
		for (const auto& IssueDetail : ChildResult.Issues)
		{
			if (IssueDetail.Code != TEXT("KeptExisting"))
				Issue(Result, IssueDetail.Code, IssueDetail.Stage, IssueDetail.Path, IssueDetail.Message, IssueDetail.Action, false);
		}
		if (bBuilt)
		{
			Result.Assets.AddUnique(ChildResult.MainAsset);
			for (const FString& Package : ChildResult.Assets) Result.Assets.AddUnique(Package);
			if (ChildResult.Outcome == EREItemOutcome::Imported) Result.Outcome = EREItemOutcome::Imported;
		}
	}
	return true;
}
