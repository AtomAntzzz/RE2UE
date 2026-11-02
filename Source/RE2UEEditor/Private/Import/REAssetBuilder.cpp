#include "REAssetBuilder.h"
#include "REMeshBuilder.h"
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

TArray<FREAssetTarget> RE2UE::Targets(const FREPreparedAsset& Prepared, const FREOperationRequest& Request)
{
	TArray<FREAssetTarget> Out;
	for (const auto& T : Prepared.Textures)
	{
		Out.Add({TargetPackage(Request, T.LogicalPath, TEXT("T_")),
		    T.Identity + (T.bSRGB ? TEXT("|color") : TEXT("|data")),
		    UTexture2D::StaticClass()});
	}
	for (const auto& M : Prepared.Materials)
	{
		FString Logical = FPaths::GetPath(Prepared.LogicalPath) / (M.Data.Name + TEXT(".material"));
		Out.Add({TargetPackage(Request, Logical, TEXT("MI_")),
		    Prepared.LogicalPath + TEXT("|") + M.Data.Name,
		    UMaterialInstanceConstant::StaticClass()});
	}
	if (Prepared.Type == TEXT("mesh"))
	{
		const bool bSkinned = !Prepared.Mesh.Bones.IsEmpty();
		if (bSkinned)
		{
			Out.Add({TargetPackage(Request, Prepared.LogicalPath, TEXT("SKEL_")),
			    Prepared.Source + TEXT("|skeleton"),
			    USkeleton::StaticClass()});
		}
		Out.Add({TargetPackage(Request, Prepared.LogicalPath, bSkinned ? TEXT("SK_") : TEXT("SM_")),
		    Prepared.Source,
		    bSkinned ? USkeletalMesh::StaticClass() : UStaticMesh::StaticClass()});
	}
	return Out;
}

bool RE2UE::ImportPrepared(
    FREPreparedAsset& Prepared, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result)
{
	if (Prepared.Type == TEXT("mdf2"))
	{
		Issue(Result,
		    TEXT("ImportFromMesh"),
		    TEXT("Import"),
		    Prepared.Source,
		    NSLOCTEXT("RE2UE",
		        "ImportStandaloneMDFThroughItsAssociatedMESH",
		        "Import standalone MDF through its associated MESH")
		        .ToString(),
		    NSLOCTEXT("RE2UE", "SelectTheAssociatedMESH", "Select the associated MESH").ToString());
		return false;
	}
	const TArray<FREAssetTarget> Plan = Targets(Prepared, Request);
	for (const auto& T : Prepared.Textures)
	{
		if (T.bReuseExisting && !ExistingAsset(TargetPackage(Request, T.LogicalPath, TEXT("T_"))))
		{
			Issue(Result,
			    TEXT("DependencyChanged"),
			    TEXT("Preflight"),
			    T.LogicalPath,
			    NSLOCTEXT("RE2UE",
			        "ATextureReusedDuringPreparationWasRemoved",
			        "A texture reused during preparation was removed")
			        .ToString(),
			    NSLOCTEXT("RE2UE", "StartTheImportAgain", "Start the import again").ToString());
			return false;
		}
	}
	for (const auto& M : Prepared.Materials)
	{
		if (M.bReuseExisting &&
		    !ExistingAsset(TargetPackage(
		        Request, FPaths::GetPath(Prepared.LogicalPath) / (M.Data.Name + TEXT(".material")), TEXT("MI_"))))
		{
			Issue(Result,
			    TEXT("DependencyChanged"),
			    TEXT("Preflight"),
			    M.Data.Name,
			    NSLOCTEXT("RE2UE",
			        "AMaterialReusedDuringPreparationWasRemoved",
			        "A material reused during preparation was removed")
			        .ToString(),
			    NSLOCTEXT("RE2UE", "StartTheImportAgain", "Start the import again").ToString());
			return false;
		}
	}
	TMap<FString, FString> Identities;
	for (const auto& Target : Plan)
	{
		FText Reason;
		if (!(Target.Package.StartsWith(TEXT("/Game/"))) ||
		    !FPackageName::IsValidLongPackageName(Target.Package, false, &Reason))
		{
			Issue(Result,
			    TEXT("InvalidTarget"),
			    TEXT("Preflight"),
			    Target.Package,
			    Reason.ToString(),
			    NSLOCTEXT("RE2UE", "SelectAWritableFolderUnderGame", "Select a writable folder under /Game")
			        .ToString());
			return false;
		}
		const FString* Identity = Identities.Find(Target.Package);
		if (Identity && *Identity != Target.Identity)
		{
			Issue(Result,
			    TEXT("TargetCollision"),
			    TEXT("Preflight"),
			    Target.Package,
			    NSLOCTEXT("RE2UE", "DifferentSourcesMapToTheSameTarget", "Different sources map to the same target")
			        .ToString(),
			    NSLOCTEXT("RE2UE",
			        "UseOriginalPathImportOrSelectADifferentTarget",
			        "Use original-path import or select a different target")
			        .ToString());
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
			    NSLOCTEXT("RE2UE",
			        "ADifferentAssetTypeAlreadyExistsAtTheTarget",
			        "A different asset type already exists at the target")
			        .ToString(),
			    NSLOCTEXT("RE2UE",
			        "SelectAnotherFolderExistingAssetsWillNotBeRenamed",
			        "Select another folder; existing assets will not be renamed or deleted automatically")
			        .ToString());
			return false;
		}
		const FString Filename =
		    FPackageName::LongPackageNameToFilename(Target.Package, FPackageName::GetAssetPackageExtension());
		if (IFileManager::Get().IsReadOnly(*Filename) && (!Existing || Request.bReplaceExisting))
		{
			Issue(Result,
			    TEXT("ReadOnlyTarget"),
			    TEXT("Preflight"),
			    Target.Package,
			    NSLOCTEXT("RE2UE", "TheTargetFileIsReadOnly", "The target file is read-only").ToString(),
			    NSLOCTEXT(
			        "RE2UE", "CheckOutTheFileOrSelectAWritableFolder", "Check out the file or select a writable folder")
			        .ToString());
			return false;
		}
	}
	const FString MainPackage = Plan.Last().Package;
	if (!Request.bReplaceExisting && ExistingAsset(MainPackage))
	{
		Result.MainAsset = MainPackage;
		Result.Outcome = EREItemOutcome::Skipped;
		Issue(Result,
		    TEXT("KeptExisting"),
		    TEXT("Import"),
		    MainPackage,
		    NSLOCTEXT("RE2UE",
		        "KeptTheExistingMainAssetWithoutComparingItsContent",
		        "Kept the existing main asset without comparing its content to the source")
		        .ToString(),
		    NSLOCTEXT("RE2UE", "EnableOverrideToUpdateExistingAssets", "Enable Override to update existing assets")
		        .ToString(),
		    false);
		return true;
	}
	UMaterialInterface* Parents[2] = {nullptr, nullptr};
	if (!Prepared.Materials.IsEmpty())
	{
		Parents[0] =
		    LoadObject<UMaterialInterface>(nullptr, TEXT("/RE2UE/Materials/M_DD2BasicV1_NRMR.M_DD2BasicV1_NRMR"));
		Parents[1] =
		    LoadObject<UMaterialInterface>(nullptr, TEXT("/RE2UE/Materials/M_DD2BasicV1_NRRA.M_DD2BasicV1_NRRA"));
		if (!Parents[0] || !Parents[1])
		{
			Issue(Result,
			    TEXT("MissingMotherMaterial"),
			    TEXT("Preflight"),
			    TEXT("/RE2UE/Materials"),
			    NSLOCTEXT("RE2UE", "APluginParentMaterialIsMissing", "A plugin parent material is missing").ToString(),
			    NSLOCTEXT("RE2UE", "RepairThePluginContentInstallation", "Repair the plugin content installation")
			        .ToString());
			return false;
		}
	}
	TArray<UObject*> Created, Modified, ToSave;
	auto Acquire = [&](const FString& Package, UClass* Class, bool& bWrite) -> UObject*
	{
		UObject* Object = ExistingAsset(Package);
		bWrite = !Object || (Request.bReplaceExisting && !Completed.Contains(Package));
		if (!Object)
		{
			Object = NewObject<UObject>(CreatePackage(*Package),
			    Class,
			    FName(FPackageName::GetShortName(Package)),
			    RF_Public | RF_Standalone | RF_Transactional);
			Created.Add(Object);
			FAssetRegistryModule::AssetCreated(Object);
		}
		else if (bWrite)
		{
			Object->Modify();
			Modified.Add(Object);
		}
		if (bWrite)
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
		    NSLOCTEXT("RE2UE",
		        "FixTheIssuesAndReimportSeeTheAffectedObject",
		        "Fix the issues and reimport; see the affected object list")
		        .ToString());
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
				    NSLOCTEXT("RE2UE",
				        "KeepNewDependenciesReferencedByModifiedObjects",
				        "Keep new dependencies referenced by modified objects")
				        .ToString(),
				    NSLOCTEXT(
				        "RE2UE", "ReviewTogetherWithTheAffectedAssets", "Review together with the affected assets")
				        .ToString(),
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
			    NSLOCTEXT("RE2UE",
			        "ExistingObjectsWereModifiedAndMayBeUnsavedOr",
			        "Existing objects were modified and may be unsaved or partially saved; changes were not rolled back")
			        .ToString(),
			    NSLOCTEXT("RE2UE", "ReviewTheChangesAndRetryTheImport", "Review the changes and retry the import")
			        .ToString(),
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
		const FString Package = TargetPackage(Request, T.LogicalPath, TEXT("T_"));
		bool bWrite;
		auto* Texture = CastChecked<UTexture2D>(Acquire(Package, UTexture2D::StaticClass(), bWrite));
		Textures.Add(T.LogicalPath, Texture);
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
		auto* Material = CastChecked<UMaterialInstanceConstant>(
		    Acquire(TargetPackage(Request, Logical, TEXT("MI_")), UMaterialInstanceConstant::StaticClass(), bWrite));
		Materials.Add(Material);
		if (!bWrite)
		{
			continue;
		}
		Material->PreEditChange(nullptr);
		Material->ClearParameterValuesEditorOnly();
		Material->SetParentEditorOnly(Parents[M.bNRRA ? 1 : 0]);
		Material->SetTextureParameterValueEditorOnly(
		    FMaterialParameterInfo(TEXT("BaseMap")), Textures.FindChecked(M.BaseTexture));
		Material->SetTextureParameterValueEditorOnly(
		    FMaterialParameterInfo(TEXT("PackedMap")), Textures.FindChecked(M.NormalTexture));
		auto Scalar = [&](const TCHAR* Name, float Default) -> float
		{
			const auto* Value = M.Data.Parameters.Find(Name);
			return Value && Value->Num() == 1 ? (*Value)[0] : Default;
		};
		if (const auto* Color = M.Data.Parameters.Find(TEXT("BaseColor")); Color && Color->Num() == 4)
		{
			Material->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColor")),
			    FLinearColor((*Color)[0], (*Color)[1], (*Color)[2], (*Color)[3]));
		}
		FLinearColor Tiling(1, 1, 0, 0);
		if (const auto* UV = M.Data.Parameters.Find(TEXT("UV_Tiling_Offset")); UV && UV->Num() == 4)
		{
			Tiling = FLinearColor((*UV)[0], (*UV)[1], (*UV)[2], (*UV)[3]);
		}
		Tiling.R *= Scalar(TEXT("UV_Tiling"), 1);
		Tiling.G *= Scalar(TEXT("UV_Tiling"), 1);
		Material->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UVTilingOffset")), Tiling);
		float Secondary = Scalar(TEXT("BaseLayer_UseSecondaryUV"), 0);
		if (Secondary > .5f && Prepared.Mesh.UVChannels < 2)
		{
			Secondary = 0;
			Issue(Result,
			    TEXT("MissingSecondaryUV"),
			    TEXT("Material"),
			    Logical,
			    NSLOCTEXT("RE2UE",
			        "TheBaseLayerSpecifiesUV1ButTheMeshOnly",
			        "The base layer specifies UV1, but the mesh only has UV0; the approximation uses UV0")
			        .ToString(),
			    NSLOCTEXT("RE2UE", "LayeredEffectsSuchAsDirtAreDeferred", "Layered effects such as Dirt are deferred")
			        .ToString(),
			    false);
		}
		Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseUV1")), Secondary);
		Material->SetScalarParameterValueEditorOnly(
		    FMaterialParameterInfo(TEXT("RoughnessScale")), Scalar(TEXT("Roughness"), 1));
		auto& Overrides = Material->BasePropertyOverrides;
		Overrides.bOverride_BlendMode = true;
		Overrides.BlendMode = M.bMasked ? BLEND_Masked : BLEND_Opaque;
		Overrides.bOverride_TwoSided = true;
		Overrides.TwoSided = M.bTwoSided;
		Overrides.bOverride_OpacityMaskClipValue = true;
		Overrides.OpacityMaskClipValue = Scalar(TEXT("AlphaTestRef"), .5f);
		Material->PostEditChange();
		Material->MarkPackageDirty();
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
			auto* Skeleton = CastChecked<USkeleton>(Acquire(
			    TargetPackage(Request, Prepared.LogicalPath, TEXT("SKEL_")), USkeleton::StaticClass(), bWriteSkeleton));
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
		UPackage* Package = Object->GetOutermost();
		const FString Filename =
		    FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Package, Object, *Filename, Args))
		{
			return Fail(Package->GetName(),
			    NSLOCTEXT("RE2UE", "UEFailedToSaveTheAsset", "UE failed to save the asset").ToString());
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
