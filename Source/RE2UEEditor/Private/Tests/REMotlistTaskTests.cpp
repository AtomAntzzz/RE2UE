#include "REMotbankFixture.h"
#include "RE2UESubsystem.h"
#include "Import/REAssetBuilder.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ObjectTools.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "REMotionLibrarySource.h"

namespace
{
	// Shared with the latent command so every exit cleans only this test's section.
	class FRETaskBindingFixture
	{
		FAutomationTestBase* Test;
		FString BindingId;
		TMap<FString, FConfigFile> Before;

	public:
		FRETaskBindingFixture(FAutomationTestBase* InTest, const FString& InBindingId)
		    : Test(InTest), BindingId(InBindingId)
		{
			for (const FString& Path : {FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Bindings.ini"), FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini")})
			{
				const FConfigFile& File = *GConfig->FindConfigFile(Path);
				Before.Add(Path, File);
			}
		}

		~FRETaskBindingFixture()
		{
			const auto SectionValues = [](const FConfigSection& Section)
			{
				TArray<TPair<FName, FString>> Values;
				for (const auto& Entry : Section)
					Values.Emplace(Entry.Key, Entry.Value.GetSavedValue());
				return Values;
			};
			for (const auto& Snapshot : Before)
			{
				GConfig->EmptySection(*BindingId, Snapshot.Key);
				FConfigFile& Current = *GConfig->FindConfigFile(Snapshot.Key);
				Test->TestTrue(TEXT("Remove only the task binding fixture"), Current.Write(Snapshot.Key));
				Test->TestFalse(TEXT("Task binding fixture removed from memory"), Current.Contains(BindingId));
				FConfigFile Saved;
				Saved.Read(Snapshot.Key);
				Test->TestFalse(TEXT("Task binding fixture removed from disk"), Saved.Contains(BindingId));
				for (const auto& Section : Snapshot.Value)
				{
					const FConfigSection* MemorySection = Current.FindSection(Section.Key);
					const FConfigSection* DiskSection = Saved.FindSection(Section.Key);
					const auto Expected = SectionValues(Section.Value);
					Test->TestTrue(TEXT("Existing configuration preserved in memory: ") + Section.Key, MemorySection && SectionValues(*MemorySection) == Expected);
					Test->TestTrue(TEXT("Existing configuration preserved on disk: ") + Section.Key, DiskSection && SectionValues(*DiskSection) == Expected);
				}
			}
		}
	};

	class FREMotlistTaskCommand : public IAutomationLatentCommand
	{
		FAutomationTestBase* Test;
		URE2UESubsystem* Service;
		FREOperationRequest Request;
		TSharedRef<FRETaskBindingFixture> BindingFixture;
		FString Id, DeletedTarget, SurvivingTarget, KeptSourceJson, SourceTarget;
		int32 ExpectedOutputs;
		int32 Phase = 0;
		double Deadline = FPlatformTime::Seconds() + 240;

	public:
		FREMotlistTaskCommand(FAutomationTestBase* InTest, URE2UESubsystem* InService, const FREOperationRequest& InRequest, bool bBank, TSharedRef<FRETaskBindingFixture> InBindingFixture)
		    : Test(InTest), Service(InService), Request(InRequest), BindingFixture(MoveTemp(InBindingFixture)), Id(Service->StartImport(Request)), ExpectedOutputs(bBank ? 3 : 2)
		{
		}

		bool Update() override
		{
			const FRETaskResult Task = Service->GetTask(Id);
			if (FPlatformTime::Seconds() > Deadline)
			{
				Service->CancelTask(Id);
				Test->AddError(TEXT("Real MOTLIST task timed out"));
				return true;
			}
			if (Task.State == ERETaskState::Preparing || Task.State == ERETaskState::Running)
			{
				return false;
			}
			if (!Test->TestEqual(TEXT("Real MOTLIST task completed"), Task.State, ERETaskState::Completed) ||
			    !Test->TestEqual(TEXT("One source container produces one task result"), Task.Items.Num(), 1))
			{
				return true;
			}
			const FREItemResult& Item = Task.Items[0];
			if (Phase == 2)
			{
				Test->TestEqual(TEXT("Partial reimport creates the missing action"), Item.Outcome, EREItemOutcome::Imported);
				Test->TestTrue(TEXT("Missing first action is saved again"), FPackageName::DoesPackageExist(DeletedTarget));
				Test->TestTrue(TEXT("Kept second action remains saved"), FPackageName::DoesPackageExist(SurvivingTarget));
				if (!SourceTarget.IsEmpty())
				{
					Test->TestTrue(TEXT("Repair preserves the bank source asset"), FPackageName::DoesPackageExist(SourceTarget));
				}
				const auto Details = Service->GetMappingDetails(Request.AssetKeys[0]);
				Test->TestEqual(TEXT("Repair retains individual action and source mappings"), Details.Num(), ExpectedOutputs);
				Test->TestTrue(TEXT("Newly created first action has current provenance and a clean valid mapping"),
				    Details.ContainsByPredicate([&](const FREImportMapping& Mapping)
				{ return Mapping.Target == DeletedTarget && Mapping.State == EREMappingState::Valid && !Mapping.bNeedsRecheck && Mapping.Source.LibraryRevision == TEXT("real-animation-task"); }));
				Test->TestTrue(TEXT("Kept action preserves old provenance and the recheck flag"),
				    Details.ContainsByPredicate([&](const FREImportMapping& Mapping)
				{ return Mapping.Target == SurvivingTarget && Mapping.State == EREMappingState::Valid && Mapping.bNeedsRecheck && Mapping.Source.LibraryRevision == TEXT("old-marker"); }));
				FString CurrentSourceJson;
				GConfig->GetString(*SurvivingTarget, TEXT("Source"), CurrentSourceJson, FPaths::ProjectSavedDir() / TEXT("RE2UE/Mappings.ini"));
				Test->TestEqual(TEXT("Keeping an action preserves its entire recorded source unchanged"), CurrentSourceJson, KeptSourceJson);
				return true;
			}
			if (Phase == 1)
			{
				Test->TestEqual(TEXT("Deleting UE output does not invalidate the unchanged source"), Item.Outcome, EREItemOutcome::Validated);
				Test->TestTrue(TEXT("Validation identifies the independently missing first action"),
				    Item.Issues.ContainsByPredicate([&](const FREIssue& Issue) { return Issue.Code == TEXT("MappingNeedsAttention") && Issue.Path == DeletedTarget; }));
				Test->TestFalse(TEXT("Validation does not report the surviving action as missing"),
				    Item.Issues.ContainsByPredicate([&](const FREIssue& Issue) { return Issue.Code == TEXT("MappingNeedsAttention") && Issue.Path == SurvivingTarget; }));
				const auto Details = Service->GetMappingDetails(Request.AssetKeys[0]);
				Test->TestTrue(TEXT("Missing action mapping remains visible after validation"),
				    Details.ContainsByPredicate([&](const FREImportMapping& Mapping) { return Mapping.Target == DeletedTarget && Mapping.State == EREMappingState::Missing; }));
				Test->TestTrue(TEXT("Other action mapping remains valid after validation"),
				    Details.ContainsByPredicate([&](const FREImportMapping& Mapping) { return Mapping.Target == SurvivingTarget && Mapping.State == EREMappingState::Valid; }));
				const auto* Kept = Details.FindByPredicate([&](const FREImportMapping& Mapping) { return Mapping.Target == SurvivingTarget; });
				if (!Test->TestNotNull(TEXT("Find the surviving action's original source record"), Kept))
				{
					return true;
				}
				FREImportSource OldSource = Kept->Source;
				OldSource.LibraryRevision = TEXT("old-marker");
				if (!Test->TestTrue(TEXT("Serialize older provenance for the kept action"), FJsonObjectConverter::UStructToJsonObjectString(OldSource, KeptSourceJson)))
				{
					return true;
				}
				const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Mappings.ini");
				GConfig->SetString(*SurvivingTarget, TEXT("Source"), *KeptSourceJson, Config);
				GConfig->SetBool(*SurvivingTarget, TEXT("NeedsRecheck"), true, Config);
				Request.bReplaceExisting = false;
				Id = Service->StartImport(Request);
				Phase = 2;
				return false;
			}
			if (!Test->TestEqual(TEXT("Queued metadata reload imports the real motions"), Item.Outcome, EREItemOutcome::Imported))
			{
				for (const auto& Issue : Item.Issues)
				{
					Test->AddInfo(Issue.Code + TEXT(": ") + Issue.Message);
				}
				return true;
			}
			if (!Test->TestEqual(TEXT("Action assets and bank source are returned"), Item.Assets.Num(), ExpectedOutputs))
			{
				return true;
			}
			const auto Details = Service->GetMappingDetails(Request.AssetKeys[0]);
			if (!Test->TestEqual(TEXT("Every output gets its own mapping"), Details.Num(), ExpectedOutputs))
			{
				return true;
			}
			TArray<FString> AnimationTargets;
			for (const auto& Mapping : Details)
			{
				Test->TestEqual(TEXT("Action mapping is valid"), Mapping.State, EREMappingState::Valid);
				if (Mapping.ExpectedClass == UREMotionLibrarySource::StaticClass()->GetPathName())
				{
					Test->TestTrue(TEXT("Source mapping belongs to an emitted asset"), Item.Assets.Contains(Mapping.Target));
					auto* SourceAsset = Cast<UREMotionLibrarySource>(RE2UE::ExistingAsset(Mapping.Target));
					if (!Test->TestNotNull(TEXT("Mapped bank source is a source-data asset"), SourceAsset))
					{
						return true;
					}
					TSharedPtr<FJsonObject> SourceData;
					if (!Test->TestTrue(TEXT("Mapped bank source has readable JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(SourceAsset->LibraryJson), SourceData)))
					{
						return true;
					}
					Test->TestEqual(TEXT("Mapped bank source preserves its entry"), SourceData->GetArrayField(TEXT("entries")).Num(), 1);
					SourceTarget = Mapping.Target;
					continue;
				}
				Test->TestEqual(TEXT("Action mapping records AnimSequence type"), Mapping.ExpectedClass, UAnimSequence::StaticClass()->GetPathName());
				AnimationTargets.Add(Mapping.Target);
				Test->TestTrue(TEXT("Action mapping can locate an individual result"), Item.Assets.Contains(Mapping.Target));
				Test->TestEqual(TEXT("Action mapping captures source version"), Mapping.Source.UsedVersions.FindRef(TEXT("MOTLIST_VERSION")), FString(TEXT("1057")));
				auto* Sequence = Cast<UAnimSequence>(RE2UE::ExistingAsset(Mapping.Target));
				if (!Test->TestNotNull(TEXT("Each mapped action can be located"), Sequence))
				{
					return true;
				}
				if (!Test->TestNotNull(TEXT("Each mapped action has a Skeleton"), Sequence->GetSkeleton()))
				{
					return true;
				}
				Test->TestEqual(TEXT("Each mapped action binds the real imported Skeleton"), Sequence->GetSkeleton()->GetPathName(), Request.AnimationSkeleton);
			}
			// Remove the first action, deliberately keeping the historical main/last target.
			if (!Test->TestEqual(TEXT("Exactly two playable action mappings"), AnimationTargets.Num(), 2))
			{
				return true;
			}
			Test->TestEqual(TEXT("Only banks emit a source mapping here"), SourceTarget.IsEmpty(), ExpectedOutputs == 2);
			// Preserve the main/last animation irrespective of source-asset ordering.
			DeletedTarget = AnimationTargets[0] == Item.MainAsset ? AnimationTargets[1] : AnimationTargets[0];
			SurvivingTarget = AnimationTargets[0] == DeletedTarget ? AnimationTargets[1] : AnimationTargets[0];
			if (!Test->TestTrue(TEXT("Only this test's independent target may be deleted"), DeletedTarget.StartsWith(Request.FlatTarget + TEXT("/"))) ||
			    !Test->TestTrue(TEXT("Deleted action is not the main/last action"), DeletedTarget != Item.MainAsset))
			{
				return true;
			}
			UObject* Removed = RE2UE::ExistingAsset(DeletedTarget);
			if (!Test->TestNotNull(TEXT("Test-created animation exists before deletion"), Removed))
			{
				return true;
			}
			FAssetRegistryModule::AssetDeleted(Removed);
			TArray<UObject*> Objects = {Removed};
			Test->TestEqual(TEXT("Delete only the test-created first animation"), ObjectTools::ForceDeleteObjects(Objects, false), 1);
			Objects.Reset();
			Removed = nullptr;
			CollectGarbage(RF_NoFlags);
			Test->TestFalse(TEXT("First animation file was removed"), FPackageName::DoesPackageExist(DeletedTarget));
			Test->TestTrue(TEXT("Second animation file survives"), FPackageName::DoesPackageExist(SurvivingTarget));
			if (!SourceTarget.IsEmpty())
			{
				Test->TestTrue(TEXT("Deleting animation preserves bank source file"), FPackageName::DoesPackageExist(SourceTarget));
			}
			const auto AfterDelete = Service->GetMappingDetails(Request.AssetKeys[0]);
			Test->TestTrue(TEXT("Mapping details detect missing first action immediately"),
			    AfterDelete.ContainsByPredicate([&](const FREImportMapping& Mapping) { return Mapping.Target == DeletedTarget && Mapping.State == EREMappingState::Missing; }));
			Test->TestTrue(TEXT("Deleting first action preserves the other mapping"),
			    AfterDelete.ContainsByPredicate([&](const FREImportMapping& Mapping) { return Mapping.Target == SurvivingTarget && Mapping.State == EREMappingState::Valid; }));
			Request.bRecheck = true;
			Id = Service->StartValidate(Request);
			Phase = 1;
			return false;
		}
	};
} // namespace

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FREMotlistTaskImportTest, "RE2UE.Animation.TaskImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FREMotlistTaskImportTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = {TEXT("Motlist"), TEXT("Motbank")};
	Commands = Names;
}

bool FREMotlistTaskImportTest::RunTest(const FString& Parameters)
{
	const bool bBank = Parameters == TEXT("Motbank");
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Real current source root configured"), Root.IsEmpty()))
	{
		return false;
	}
	const FString ManifestPath = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motlist-2026-11-12/real-import-manifest.json");
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("RealImport ran and saved its manifest"), FFileHelper::LoadFileToString(Json, *ManifestPath)) ||
	    !TestTrue(TEXT("Parse actual character manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest)))
	{
		return false;
	}
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("MotlistTask_") + Token;
	Library->Game = TEXT("DD2");
	Library->Revision = TEXT("real-animation-task");
	Library->Versions.Add(TEXT("MOTLIST_VERSION"), TEXT("1057"));
	auto Entry = MakeShared<FREAssetEntry>();
	Entry->Key = Library->Id + TEXT("_comlu");
	Entry->Path = TEXT("animation/ch/ch20/motlist/ch20_000_comlu.motlist");
	Entry->Type = TEXT("motlist");
	Library->Entries.Add(Entry);
	Library->ByKey.Add(Entry->Key, Entry);
	FRESourceBinding Binding;
	Binding.Id = Binding.LibraryId = Library->Id;
	Binding.Game = Library->Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Root;
	if (bBank)
	{
		Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/MotbankTaskSources") / Token);
		IFileManager::Get().MakeDirectory(*(Binding.Root / TEXT("natives/stm")), true);
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Read real task motion"), FFileHelper::LoadFileToArray(Bytes, *(Root / TEXT("natives/stm") / (Entry->Path + TEXT(".1057"))))))
		{
			return false;
		}
		FFileHelper::SaveArrayToFile(Bytes, *(Binding.Root / TEXT("natives/stm/test.motlist.1057")));
		FFileHelper::SaveArrayToFile(REMotbankTest::Bank({TEXT("test.motlist")}), *(Binding.Root / TEXT("natives/stm/test.motbank.4")));
		Library->Versions.Add(TEXT("MOTBANK_VERSION"), TEXT("4"));
		Entry->Path = TEXT("test.motbank");
		Entry->Type = TEXT("motbank");
	}
	Binding.ImportRoot = TEXT("/Game/RE2UEAcceptance/MotlistTask_") + Token;
	FREOperationRequest Request;
	Request.LibraryId = Library->Id;
	Request.BindingId = Binding.Id;
	Request.AssetKeys = {Entry->Key};
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = Binding.ImportRoot;
	Request.AnimationSkeleton = Manifest->GetStringField(TEXT("skeleton"));
	if (!TestNotNull(TEXT("Use the previously imported real character Skeleton"), LoadObject<USkeleton>(nullptr, *Request.AnimationSkeleton)))
	{
		return false;
	}
	AddInfo(TEXT("Queued MOTLIST test artifacts: ") + Request.FlatTarget);
	// Exercise the explicit metadata boundary without changing any source bytes.
	FREPreparedAsset Prepared = RE2UE::Prepare(*Library, *Entry, Binding, true);
	if (!TestEqual(TEXT("Prepare real animation metadata fixture"), Prepared.Result.Outcome, EREItemOutcome::Validated) ||
	    !TestEqual(TEXT("Real two-action fixture"), Prepared.Motions.Clips.Num(), 2) || !TestEqual(TEXT("One source stamp protects the container"), Prepared.Files.Num(), bBank ? 2 : 1))
	{
		return false;
	}
	TArray<int32> BoneCounts, TrackCounts;
	for (auto& Clip : Prepared.Motions.Clips)
	{
		BoneCounts.Add(Clip.Bones.Num());
		TrackCounts.Add(Clip.Tracks.Num());
		Clip.Bones.Empty();
		Clip.Tracks.Empty();
	}
	Prepared.bAnimationMetadataOnly = true;
	FREOperationRequest MetadataRequest = Request;
	MetadataRequest.FlatTarget += TEXT("_Metadata");
	const auto Targets = RE2UE::Targets(Prepared, MetadataRequest);
	TestEqual(TEXT("Metadata preserves action and source identities"), Targets.Num(), bBank ? 3 : 2);
	TSet<FString> Completed;
	for (int32 ChangedField = 0; ChangedField < 2; ++ChangedField)
	{
		FREPreparedAsset Changed = Prepared;
		if (ChangedField == 0)
		{
			++Changed.Files.Last().Size;
		}
		else
		{
			Changed.Files.Last().Modified += FTimespan::FromSeconds(1);
		}
		FREItemResult Result = Changed.Result;
		TestFalse(TEXT("Reject source stamp change before re-decoding or publication"), RE2UE::ImportPrepared(Changed, MetadataRequest, Completed, Result));
		TestTrue(TEXT("Source change gets an explicit diagnostic"), Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("AnimationSourceChanged"); }));
		TestTrue(TEXT("Rejected source stays metadata-only"), Changed.bAnimationMetadataOnly);
		for (const auto& Target : Targets)
		{
			TestNull(TEXT("Rejected source publishes no asset"), RE2UE::ExistingAsset(Target.Package));
		}
	}
	FREItemResult MetadataResult = Prepared.Result;
	if (!TestTrue(TEXT("Unchanged source re-decodes metadata-only item"), RE2UE::ImportPrepared(Prepared, MetadataRequest, Completed, MetadataResult)))
	{
		for (const auto& Issue : MetadataResult.Issues)
		{
			AddInfo(Issue.Code + TEXT(": ") + Issue.Message);
		}
		return false;
	}
	TestFalse(TEXT("Re-decoding clears the metadata marker"), Prepared.bAnimationMetadataOnly);
	if (!TestEqual(TEXT("Re-decoding retains both actions"), Prepared.Motions.Clips.Num(), 2))
	{
		return false;
	}
	for (int32 Index = 0; Index < Prepared.Motions.Clips.Num(); ++Index)
	{
		TestEqual(TEXT("Re-decoding restores real source bones"), Prepared.Motions.Clips[Index].Bones.Num(), BoneCounts[Index]);
		TestEqual(TEXT("Re-decoding restores real source tracks"), Prepared.Motions.Clips[Index].Tracks.Num(), TrackCounts[Index]);
	}
	for (const auto& Target : Targets)
	{
		TestTrue(TEXT("Metadata import saves every target"), FPackageName::DoesPackageExist(Target.Package));
		auto* Asset = RE2UE::ExistingAsset(Target.Package);
		if (!TestNotNull(TEXT("Metadata target can be loaded"), Asset))
		{
			return false;
		}
		TestEqual(TEXT("Metadata target has its declared output class"), Asset->GetClass(), Target.Class);
	}
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	Service->RegisterLibrary(Library);
	const auto BindingFixture = MakeShared<FRETaskBindingFixture>(this, Binding.Id);
	FString Error;
	if (!TestTrue(TEXT("Register real source binding"), Service->SetBinding(Binding, Error)))
	{
		AddError(Error);
		return false;
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FREMotlistTaskCommand>(this, Service, Request, bBank, BindingFixture));
	return true;
}
