#include "REMotfsmImporter.h"
#include "RELocomotionBuilder.h"
#include "REAnimationBuilder.h"
#include "RELocomotionSkeleton.h"
#include "Operations/RELocomotionPreparation.h"
#include "REMotionFsmSource.h"
#include "REMotionLibrarySource.h"
#include "REMotionSourceData.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/BlendSpace1D.h"
#include "Animation/Skeleton.h"
#include "Engine/Blueprint.h"
#include "Engine/SkeletalMesh.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetCompilingManager.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/MetaData.h"
#include "UObject/SavePackage.h"
#include "ObjectTools.h"

static FString LocomotionDirectory(const FREPreparedAsset& Prepared, const FREOperationRequest& Request)
{
	return RE2UE::TargetPackage(Request, Prepared.LogicalPath, TEXT("LOC_"));
}

static FString LocomotionClipPackage(const FString& Directory, int32 Index, const FREMotionClip& Clip)
{
	return Directory / FString::Printf(TEXT("A_%02d_%s"), Index, *Clip.Name);
}

TArray<FREAssetTarget> RE2UE::MotfsmTargets(const FREPreparedAsset& Prepared, const FREOperationRequest& Request)
{
	TArray<FREAssetTarget> Plan;
	const bool bPlayerBank = IsPlayerLocomotionBank(Prepared.LogicalPath);
	const auto& Clips = bPlayerBank ? Prepared.PlayerLocomotionClips : Prepared.Motions.Clips;
	Plan.Add({TargetPackage(Request, Prepared.LogicalPath, bPlayerBank ? TEXT("ML_") : TEXT("FSM_")),
	    Prepared.Source,
	    bPlayerBank ? UREMotionLibrarySource::StaticClass() : UREMotionFsmSource::StaticClass()});
	if (bPlayerBank || (IsCh00Locomotion(Prepared.LogicalPath) && Request.LocomotionOptions.bGenerateLocomotionSetup))
	{
		const FString Directory = LocomotionDirectory(Prepared, Request);
		for (int32 I = 0; I < Clips.Num(); ++I)
		{
			const auto& Clip = Clips[I];
			Plan.Add({LocomotionClipPackage(Directory, I, Clip), Clip.MotlistSource + FString::Printf(TEXT("|motion:%u"), Clip.MotionId), UAnimSequence::StaticClass()});
		}
		Plan.Add({Directory / TEXT("BS_Move"), Prepared.Source + TEXT("|move"), UBlendSpace::StaticClass()});
		Plan.Add({Directory / TEXT("BS_WeaponMove"), Prepared.Source + TEXT("|weapon"), UBlendSpace1D::StaticClass()});
		Plan.Add({Directory / TEXT("ABP_Locomotion"), Prepared.Source + TEXT("|animation"), UAnimBlueprint::StaticClass()});
		Plan.Add({Directory / TEXT("BP_LocomotionCharacter"), Prepared.Source + TEXT("|character"), UBlueprint::StaticClass()});
	}
	return Plan;
}

bool RE2UE::ImportMotfsm(FREPreparedAsset& Prepared, const FREOperationRequest& Request, TSet<FString>& Completed, FREItemResult& Result)
{
	TArray<FREAssetTarget> Plan;
	TSet<FString> ExistingAtStart;
	TArray<UObject*> Modified;
	bool bWritingStarted = false;
	auto Fail = [&](const FString& Code, const FString& Path, const FString& Message)
	{
		Issue(Result,
		    Code,
		    TEXT("MotionFsmImport"),
		    Path,
		    Message,
		    NSLOCTEXT("RE2UE", "ReviewLocomotionImport", "Review the target mesh and source diagnostics, or choose a new import folder.").ToString());
		if (bWritingStarted)
		{
			TArray<UObject*> Discard;
			for (const auto& Target : Plan)
			{
				if (!ExistingAtStart.Contains(Target.Package))
				{
					if (UObject* Asset = ExistingAsset(Target.Package))
					{
						Discard.Add(Asset);
					}
				}
			}
			// Generated graphs reference only the selected mesh and clips. Existing
			// objects modified here (source strings/clip tracks) never reference them.
			if (!Discard.IsEmpty())
			{
				ObjectTools::ForceDeleteObjects(Discard, false);
			}
			for (UObject* Asset : Modified)
			{
				Issue(Result,
				    TEXT("ModifiedNotRolledBack"),
				    TEXT("Cleanup"),
				    Asset->GetPathName(),
				    NSLOCTEXT("RE2UE", "ExistingObjectsWereModifiedAndMayBeUnsavedOr", "Existing objects were modified and may be unsaved or partially saved; changes were not rolled back").ToString(),
				    NSLOCTEXT("RE2UE", "ReviewTheChangesAndRetryTheImport", "Review the changes and retry the import").ToString(),
				    false);
			}
		}
		return false;
	};
	const bool bPlayerBank = IsPlayerLocomotionBank(Prepared.LogicalPath);
	const bool bProfile = bPlayerBank || (IsCh00Locomotion(Prepared.LogicalPath) && Request.LocomotionOptions.bGenerateLocomotionSetup);
	auto& Clips = bPlayerBank ? Prepared.PlayerLocomotionClips : Prepared.Motions.Clips;
	if (bProfile && bPlayerBank && (!Prepared.PlayerLocomotionError.IsEmpty() || Prepared.LocomotionRoles.IsEmpty()))
	{
		return Fail(TEXT("PlayerLocomotionSource"), Prepared.Source, Prepared.PlayerLocomotionError.IsEmpty() ? TEXT("No player locomotion roles were prepared") : Prepared.PlayerLocomotionError);
	}
	const FName WeaponLayerBone = !Request.LocomotionOptions.WeaponLayerBone.IsNone() ? Request.LocomotionOptions.WeaponLayerBone :
	    Prepared.LogicalPath.Equals(TEXT("animation/player/pl0000/pl0000.motbank"), ESearchCase::IgnoreCase) ? FName(TEXT("Stomach")) : FName(TEXT("Spine_0"));
	USkeletalMesh* Mesh = nullptr;
	if (bProfile)
	{
		Mesh = LoadObject<USkeletalMesh>(nullptr, *Request.LocomotionTargetMesh);
		if (!Mesh || !Mesh->GetSkeleton())
		{
			return Fail(TEXT("MissingLocomotionMesh"),
			    Request.LocomotionTargetMesh,
			    NSLOCTEXT("RE2UE", "SelectLocomotionMesh", "Select the imported ch00 Skeletal Mesh for the locomotion profile.").ToString());
		}
		if (Mesh->GetRefSkeleton().FindBoneIndex(WeaponLayerBone) == INDEX_NONE)
		{
			return Fail(TEXT("LocomotionLayerBoneMissing"), Request.LocomotionTargetMesh, FString::Printf(TEXT("The locomotion weapon layer requires %s in the target mesh"), *WeaponLayerBone.ToString()));
		}
		const auto& Settings = Request.LocomotionOptions;
		if (!(Settings.WalkSpeed > 0 && Settings.RunSpeed > Settings.WalkSpeed && Settings.DashSpeed > Settings.RunSpeed && FMath::IsFinite(Settings.DashSpeed)))
		{
			return Fail(TEXT("InvalidLocomotionSpeeds"), Prepared.Source,
			    NSLOCTEXT("RE2UE", "InvalidLocomotionSpeeds", "Movement speeds must increase from walk to run to dash, starting above zero.").ToString());
		}
		for (auto& Clip : Clips)
		{
			FString Error;
			TArray<FString> Warnings;
			if (!(bPlayerBank ? CheckAnimationSkeleton(Clip, Mesh->GetSkeleton(), Error, Warnings) : PrepareCh00LocomotionClip(Clip, Mesh, Error, Warnings)))
			{
				return Fail(TEXT("LocomotionSkeletonMismatch"), Clip.MotlistSource, Error);
			}
			for (const FString& Warning : Warnings)
			{
				Issue(Result,
				    TEXT("LocomotionSkeletonApproximation"),
				    TEXT("MotionFsmImport"),
				    Clip.MotlistSource,
				    Warning,
				    NSLOCTEXT("RE2UE", "ReviewLocomotionAttachments", "Review the omitted unweighted attachment bones; the body motion is preserved and the target Skeleton is unchanged.").ToString(),
				    false);
			}
		}
	}
	Plan = MotfsmTargets(Prepared, Request);
	bool bAllExist = true;
	for (const auto& Target : Plan)
	{
		if (!Target.Package.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(Target.Package))
		{
			return Fail(TEXT("InvalidTarget"), Target.Package, TEXT("Select a valid writable folder under /Game"));
		}
		UObject* Existing = ExistingAsset(Target.Package);
		if (Existing)
		{
			ExistingAtStart.Add(Target.Package);
		}
		if (Existing && Existing->GetClass() != Target.Class)
		{
			return Fail(TEXT("TypeConflict"), Target.Package, TEXT("A different asset type already exists at the target"));
		}
		bAllExist &= Existing && FPackageName::DoesPackageExist(Target.Package);
		// The same source graph or bank can be imported before choosing a locomotion mesh.
		if (Existing && bProfile && Target.Package != Plan[0].Package &&
		    Existing->GetOutermost()->GetMetaData().GetValue(Existing, TEXT("RE2UE.Locomotion.Mesh")) != Mesh->GetPathName())
		{
			return Fail(TEXT("LocomotionMeshConflict"), Target.Package, TEXT("Existing profile asset belongs to a different or unrecorded mesh"));
		}
		if (IFileManager::Get().IsReadOnly(*FPackageName::LongPackageNameToFilename(Target.Package, FPackageName::GetAssetPackageExtension())) && (!Existing || Request.bReplaceExisting))
		{
			return Fail(TEXT("ReadOnlyTarget"), Target.Package, TEXT("The target file is read-only"));
		}
	}
	if (bAllExist && !Request.bReplaceExisting)
	{
		for (const auto& Target : Plan)
		{
			Result.Assets.Add(Target.Package);
		}
		Result.MainAsset = Plan.Last().Package;
		Result.Outcome = EREItemOutcome::Skipped;
		return true;
	}
	if (bProfile && !Request.bReplaceExisting && Plan.ContainsByPredicate([](const FREAssetTarget& Target) { return ExistingAsset(Target.Package) != nullptr; }))
	{
		return Fail(TEXT("LocomotionPartialSet"),
		    Plan.Last().Package,
		    NSLOCTEXT("RE2UE", "LocomotionPartialSet", "This output folder contains a partial locomotion import. Use a new folder to preserve the existing editable assets.").ToString());
	}
	// Generated graphs are editable user assets. This first profile generator only
	// creates a new graph set; do not destroy edits or silently create renamed copies.
	if (bProfile)
	{
		for (const auto& Target : Plan)
		{
			if ((Target.Class == UBlueprint::StaticClass() || Target.Class == UAnimBlueprint::StaticClass() || Target.Class->IsChildOf(UBlendSpace::StaticClass())) && ExistingAsset(Target.Package))
			{
				return Fail(TEXT("LocomotionGraphExists"),
				    Target.Package,
				    NSLOCTEXT("RE2UE",
				        "LocomotionGraphExists",
				        "This profile creates new editable graphs. Existing or partially imported graph sets must be imported to a new folder; graph Override is not supported.")
				        .ToString());
			}
		}
	}
	for (const auto& File : Prepared.Files)
	{
		if (IFileManager::Get().FileSize(*File.Path) != File.Size || IFileManager::Get().GetTimeStamp(*File.Path) != File.Modified)
		{
			return Fail(TEXT("MotionFsmSourceChanged"), File.Path, TEXT("Source changed after validation; start the import again"));
		}
	}
	TArray<UObject*> ToSave;
	bWritingStarted = true;
	UObject* SourceAsset = ExistingAsset(Plan[0].Package);
	if (!SourceAsset)
	{
		SourceAsset = NewObject<UObject>(CreatePackage(*Plan[0].Package), Plan[0].Class, FName(FPackageName::GetShortName(Plan[0].Package)), RF_Public | RF_Standalone | RF_Transactional);
	}
	else
	{
		SourceAsset->Modify();
		Modified.Add(SourceAsset);
	}
	const FString ImportNotes =
	    bPlayerBank ? Prepared.PlayerLocomotionNotes
	    : bProfile
	        ? TEXT(
	              "DD2 ch00 UE approximation. Source HumanNormalLocomotionAction executes game code that is not translated. Battle stance is not all vocation combat logic. Shared normal dash/start/stop are explicit approximations. CharacterMovement drives translation; imported clips lock root motion. Edit the generated graph and speed thresholds.")
	        : TEXT("Source graph and RSZ fields preserved. Game action code and MTRE are not translated.");
	if (bPlayerBank)
	{
		auto* BankSource = CastChecked<UREMotionLibrarySource>(SourceAsset);
		BankSource->SourcePath = Prepared.Source;
		BankSource->LibraryJson.Reset();
		BankSource->ImportNotes = ImportNotes;
		FJsonSerializer::Serialize(MotionSourceData(Prepared), TJsonWriterFactory<>::Create(&BankSource->LibraryJson));
	}
	else
	{
		auto* FsmSource = CastChecked<UREMotionFsmSource>(SourceAsset);
		FsmSource->SourcePath = Prepared.Source;
		FsmSource->GraphJson.Reset();
		FsmSource->ImportNotes = ImportNotes;
		FJsonSerializer::Serialize(Prepared.MotionFsm.Metadata.ToSharedRef(), TJsonWriterFactory<>::Create(&FsmSource->GraphJson));
	}
	ToSave.Add(SourceAsset);
	FString Error;
	if (bProfile)
	{
		FLocomotionBuildInput Input;
		Input.Mesh = Mesh;
		Input.PackagePath = LocomotionDirectory(Prepared, Request);
		Input.WeaponLayerBone = WeaponLayerBone;
		Input.WalkSpeed = Request.LocomotionOptions.WalkSpeed;
		Input.RunSpeed = Request.LocomotionOptions.RunSpeed;
		Input.DashSpeed = Request.LocomotionOptions.DashSpeed;
		TArray<UAnimSequence*> Sequences;
		for (int32 I = 0; I < Clips.Num(); ++I)
		{
			const auto& Clip = Clips[I];
			const FString Package = LocomotionClipPackage(Input.PackagePath, I, Clip);
			auto* Sequence = Cast<UAnimSequence>(ExistingAsset(Package));
			if (!Sequence)
			{
				Sequence = NewObject<UAnimSequence>(CreatePackage(*Package), FName(FPackageName::GetShortName(Package)), RF_Public | RF_Standalone | RF_Transactional);
			}
			else
			{
				Sequence->Modify();
				Modified.Add(Sequence);
			}
			if (!BuildAnimation(Sequence, Mesh->GetSkeleton(), Clip, Clip.MotlistSource, Error))
			{
				return Fail(TEXT("LocomotionClipBuild"), Package, Error);
			}
			Sequence->bForceRootLock = true;
			// A sampled airborne interval may begin metres down the original cliff path.
			// Keep its source keys, but let CharacterMovement own the actor's root origin.
			Sequence->RootMotionRootLock = Clip.ImportFrameRange.IsSet() ? ERootMotionRootLock::Zero : ERootMotionRootLock::AnimFirstFrame;
			ToSave.Add(Sequence);
			Sequences.Add(Sequence);
		}
		for (const auto& Role : Prepared.LocomotionRoles)
		{
			Input.Sequences.Add(Role.Key, Sequences[Role.Value]);
		}
		FLocomotionBuildResult Built;
		if (!BuildLocomotion(Input, Built, Error))
		{
			return Fail(TEXT("LocomotionGraphBuild"), Input.PackagePath, Error);
		}
		ToSave.Append(Built.Assets);
		for (const auto& Warning : Built.Warnings)
		{
			Issue(Result, TEXT("LocomotionApproximation"), TEXT("MotionFsmImport"), Prepared.Source, Warning, ImportNotes, false);
		}
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	for (UObject* Asset : ToSave)
	{
		if (auto* Sequence = Cast<UAnimSequence>(Asset))
		{
			Sequence->WaitOnExistingCompression();
			if (!Sequence->IsCompressedDataValid())
			{
				return Fail(TEXT("AnimationCompressionFailed"), Sequence->GetPathName(),
				    NSLOCTEXT("RE2UE", "AnimationCompressionFailed", "Animation compression did not produce valid playback data.").ToString());
			}
		}
	}
	for (UObject* Asset : ToSave)
	{
		UPackage* Package = Asset->GetOutermost();
		if (Mesh)
		{
			Package->GetMetaData().SetValue(Asset, TEXT("RE2UE.Locomotion.Mesh"), *Mesh->GetPathName());
		}
		Package->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(Asset);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Package, Asset, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args))
		{
			return Fail(TEXT("SaveFailed"), Package->GetName(), TEXT("Could not save generated asset"));
		}
		Result.Assets.AddUnique(Package->GetName());
		Completed.Add(Package->GetName());
	}
	Result.MainAsset = Plan.Last().Package;
	Result.Outcome = EREItemOutcome::Imported;
	return true;
}
