#include "Import/REAssetBuilder.h"
#include "Import/REAnimationBuilder.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "PackageTools.h"
#include "REMotionFsmSource.h"
#include "UObject/MetaData.h"

namespace
{
	FRESourceBinding Dd2OptionsBinding(const FREAssetLibrary& Library)
	{
		FRESourceBinding Binding;
		Binding.LibraryId = Library.Id;
		Binding.Game = Library.Game;
		Binding.Platform = TEXT("stm");
		Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
		return Binding;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionOptionsRealBankTest, "RE2UE.Animation.ImportOptions.RealFilteredBank",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionOptionsRealBankTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Game = Library.Id = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MOTBANK_VERSION"), TEXT("4")},
	    {TEXT("MOTLIST_VERSION"), TEXT("1057")}, {TEXT("UVAR_VERSION"), TEXT("3")}, {TEXT("JMAP_VERSION"), TEXT("29")}};
	const auto Binding = Dd2OptionsBinding(Library);
	FREOperationRequest R;
	R.Mode = EREImportMode::Flat;
	R.FlatTarget = TEXT("/Game/RE2UEAcceptance/FilteredMotion_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	R.MeshOptions.bImportMaterials = false;
	R.MeshOptions.bImportMeshLODs = false;
	R.MeshOptions.bImportShadowMesh = false;
	FREAssetEntry Entry;
	Entry.Type = TEXT("mesh");
	Entry.Key = Entry.Path = TEXT("character/ch/ch20_000/ch20_000.mesh");
	auto Body = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &R);
	if (!TestEqual(TEXT("DD2 ch20 model prepares"), Body.Result.Outcome, EREItemOutcome::Validated)) return false;
	TSet<FString> Completed;
	FREItemResult MeshResult = Body.Result;
	if (!TestTrue(TEXT("Save original character skeleton"), RE2UE::ImportPrepared(Body, R, Completed, MeshResult))) return false;
	auto* Mesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(MeshResult.MainAsset));
	if (!TestNotNull(TEXT("Source mesh"), Mesh) || !TestNotNull(TEXT("Source skeleton"), Mesh->GetSkeleton())) return false;
	R.AnimationSkeleton = Mesh->GetSkeleton()->GetPathName();
	R.AnimationOptions.bImportMotionSourceData = false;
	R.AnimationOptions.bForceRootLock = true;
	R.AnimationOptions.RootMotionRootLock = ERootMotionRootLock::AnimFirstFrame;
	R.AnimationOptions.bEnableRootMotion = true;

	Entry.Type = TEXT("motbank");
	Entry.Key = Entry.Path = TEXT("appsystem/ch/ch220/motionbank/ch220000.motbank");
	auto Bank = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Real motion bank prepares"), Bank.Result.Outcome, EREItemOutcome::Validated) ||
	    !TestTrue(TEXT("Bank offers multiple actions"), Bank.Motions.Clips.Num() > 1)) return false;
	int32 SelectedBankEntry = INDEX_NONE;
	float ExpectedDuration = 0;
	for (auto& Clip : Bank.Motions.Clips)
	{
		FString Error;
		TArray<FString> Warnings;
		if (SelectedBankEntry == INDEX_NONE && Clip.EndFrame > 0 && RE2UE::CheckAnimationSkeleton(Clip, Mesh->GetSkeleton(), Error, Warnings))
		{
			SelectedBankEntry = Clip.BankEntryIndex;
			R.AnimationOptions.CustomSampleRate = Clip.FrameRate == 30 ? 60 : 30;
			ExpectedDuration = Clip.EndFrame / Clip.FrameRate;
		}
		else
		{
			R.AnimationOptions.ExcludedClips.Add(FREAnimationImportSettings::ClipKey(Entry.Key, Clip.BankEntryIndex, Clip.SlotIndex, Clip.MotionId));
		}
		Clip.Bones.Reset();
		Clip.Tracks.Reset();
	}
	Bank.bAnimationMetadataOnly = true;
	if (!TestTrue(TEXT("Found a compatible real action at a different source frame rate"), SelectedBankEntry != INDEX_NONE) ||
	    !TestEqual(TEXT("Preflight targets only the selected action"), RE2UE::Targets(Bank, R).Num(), 1)) return false;
	FREItemResult Result = Bank.Result;
	if (!TestTrue(TEXT("Re-read bank and import filtered sequence"), RE2UE::ImportPrepared(Bank, R, Completed, Result)) ||
	    !TestEqual(TEXT("One sequence published and no reference asset"), Result.Assets.Num(), 1))
	{
		for (const auto& Issue : Result.Issues) AddInfo(Issue.Code + TEXT(": ") + Issue.Message);
		return false;
	}
	auto* Sequence = Cast<UAnimSequence>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("Saved sequence"), Sequence)) return false;
	FText ReloadError;
	if (!TestTrue(TEXT("Reload sequence from its saved package"),
	    UPackageTools::ReloadPackages({Sequence->GetOutermost()}, ReloadError, UPackageTools::EReloadPackagesInteractionMode::AssumeNegative)))
	{
		AddError(ReloadError.ToString());
		return false;
	}
	Sequence = Cast<UAnimSequence>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("Reloaded sequence"), Sequence)) return false;
	TestTrue(TEXT("Root options persisted"), Sequence->bForceRootLock && Sequence->bEnableRootMotion && Sequence->RootMotionRootLock == ERootMotionRootLock::AnimFirstFrame);
	TestEqual(TEXT("Resampled frame rate persisted"), Sequence->GetDataModel()->GetFrameRate(), FFrameRate(R.AnimationOptions.CustomSampleRate, 1));
	TestTrue(TEXT("Playback timing within one output interval"), FMath::Abs(Sequence->GetPlayLength() - ExpectedDuration) <= 1.0 / R.AnimationOptions.CustomSampleRate + UE_KINDA_SMALL_NUMBER);
	TestEqual(TEXT("Reloaded sequence retains the selected bank entry"), FString(Sequence->GetOutermost()->GetMetaData().GetValue(Sequence, TEXT("RE2UE.Motbank.Entry"))), FString::FromInt(SelectedBankEntry));
	AddInfo(TEXT("Filtered bank sequence: ") + Result.MainAsset);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionOptionsRealFsmTest, "RE2UE.MotionFSM.ImportOptions.SourceOnly",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionOptionsRealFsmTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Game = Library.Id = TEXT("DD2");
	Library.Versions = {{TEXT("MOTFSM2_VERSION"), TEXT("45")}};
	const auto Binding = Dd2OptionsBinding(Library);
	FREOperationRequest R;
	R.Mode = EREImportMode::Flat;
	R.FlatTarget = TEXT("/Game/RE2UEAcceptance/SourceOnlyFsm_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	R.LocomotionOptions.bGenerateLocomotionSetup = false;
	FREAssetEntry Entry;
	Entry.Type = TEXT("motfsm2");
	Entry.Key = Entry.Path = TEXT("appsystem/ch/ch000/motionfsm/ch000000.motfsm2");
	auto Fsm = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &R);
	if (!TestEqual(TEXT("Ch00 profile prepares without loading locomotion clips"), Fsm.Result.Outcome, EREItemOutcome::Validated)) return false;
	TestTrue(TEXT("No generated profile tracks"), Fsm.Motions.Clips.IsEmpty() && Fsm.LocomotionRoles.IsEmpty());
	TSet<FString> Completed;
	FREItemResult Result = Fsm.Result;
	if (!TestTrue(TEXT("Import source graph without target mesh"), RE2UE::ImportPrepared(Fsm, R, Completed, Result)) ||
	    !TestEqual(TEXT("Only the FSM package emitted"), Result.Assets.Num(), 1)) return false;
	auto* Source = Cast<UREMotionFsmSource>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("Ch00 source graph"), Source)) return false;
	TestTrue(TEXT("Saved graph contains source values"), !Source->GraphJson.IsEmpty() && FPackageName::DoesPackageExist(Result.MainAsset));
	AddInfo(TEXT("Source-only FSM: ") + Result.MainAsset);
	return true;
}
