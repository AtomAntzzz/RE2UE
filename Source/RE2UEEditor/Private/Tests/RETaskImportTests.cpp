#include "Misc/AutomationTest.h"
#include "RE2UESubsystem.h"
#include "Library/REAssetLibrary.h"
#include "Import/REAssetBuilder.h"
#include "Editor.h"
#include "HAL/PlatformMisc.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Level.h"
#include "EngineUtils.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/PackageName.h"

class FREQueuedImportCommand : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	URE2UESubsystem* Service;
	FREOperationRequest Request;
	FString Id, SourceRoot;
	int32 Phase = 0;
	double Deadline = FPlatformTime::Seconds() + 240;
	UObject* Original = nullptr;
	TSet<AActor*> InitialActors;
	ULevel* InitialLevel = nullptr;
	FString LockedTexture;
	TUniquePtr<IFileHandle> Lock;

public:
	FREQueuedImportCommand(FAutomationTestBase* InTest, URE2UESubsystem* InService, FREOperationRequest InRequest)
	    : Test(InTest), Service(InService), Request(InRequest)
	{
		SourceRoot = Service->GetBinding(Request.BindingId).Root;
		Id = Service->StartImport(Request);
	}
	virtual bool Update() override
	{
		auto Result = Service->GetTask(Id);
		if (FPlatformTime::Seconds() > Deadline)
		{
			Service->CancelTask(Id);
			Test->AddError(TEXT("Queued import timeout"));
			return true;
		}
		if (Phase == 4 && Result.State == ERETaskState::Running && Result.Progress > 0)
		{
			Service->CancelTask(Id);
		}
		if (Phase == 8 && Result.State == ERETaskState::Running && Result.Progress == 0)
		{
			Service->CancelTask(Id);
		}
		if (Result.State == ERETaskState::Preparing || Result.State == ERETaskState::Running)
		{
			return false;
		}
		if (Phase < 2 || Phase == 3)
		{
			if (!Test->TestEqual(TEXT("Three batch results"), Result.Items.Num(), 3))
			{
				return true;
			}
			for (int32 I = 0; I < 2; ++I)
			{
				if (!Test->TestEqual(TEXT("Real queued import"), Result.Items[I].Outcome, EREItemOutcome::Imported))
				{
					for (const auto& Issue : Result.Items[I].Issues)
					{
						Test->AddInfo(Issue.Code + TEXT(": ") + Issue.Message + TEXT(" ") + Issue.Path);
					}
					return true;
				}
				if (!Test->TestTrue(TEXT("Main asset exists"),
				        !Result.Items[I].MainAsset.IsEmpty() && RE2UE::ExistingAsset(Result.Items[I].MainAsset) != nullptr))
				{
					return true;
				}
			}
			Test->TestEqual(
			    TEXT("Unsupported isolated from successes"), Result.Items[2].Check, ERECheckState::Unsupported);
		}
		if (Phase == 0)
		{
			Test->TestTrue(
			    TEXT("Original directories retained"), Result.Items[0].MainAsset.Contains(TEXT("/environment/props/")));
			Request.Mode = EREImportMode::Flat;
			Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/QueueFlat");
		}
		else if (Phase == 1)
		{
			for (const auto& Path : Result.Items[0].Assets)
			{
				if (FPackageName::GetShortName(Path).StartsWith(TEXT("T_")))
				{
					LockedTexture = Path;
					break;
				}
			}
			if (!Test->TestFalse(TEXT("Imported texture dependency available for later override lock"), LockedTexture.IsEmpty()))
			{
				return true;
			}
			for (int32 I = 0; I < 2; ++I)
			{
				for (const auto& Path : Result.Items[I].Assets)
				{
					Test->TestTrue(TEXT("Flat dependencies stay in selected directory"),
					    Path.StartsWith(Request.FlatTarget + TEXT("/")) &&
					        !Path.RightChop(Request.FlatTarget.Len() + 1).Contains(TEXT("/")));
				}
			}
			Original = RE2UE::ExistingAsset(Result.Items[1].MainAsset);
			Test->TestEqual(
			    TEXT("Two modes keep separate mappings"), Service->GetMappings(TEXT("queue-static")).Num(), 2);
			const auto Details = Service->GetMappingDetails(TEXT("queue-static"));
			for (const auto& Mapping : Details)
			{
				Test->TestEqual(TEXT("Imported main mapping valid"), Mapping.State, EREMappingState::Valid);
				Test->TestEqual(TEXT("Original source root captured"), Mapping.Source.Root, SourceRoot);
				Test->TestEqual(TEXT("Actual MESH version captured"),
				    Mapping.Source.UsedVersions.FindRef(TEXT("MESH_VERSION")),
				    FString(TEXT("240423143")));
			}
			Test->TestTrue(TEXT("Import publishes necessary source checks"),
			    Service->GetEntryStatus(Request.BindingId, TEXT("queue-static")).Check != ERECheckState::Unchecked);
			auto Binding = Service->GetBinding(Request.BindingId);
			Binding.Root /= TEXT("__absent__");
			FString Error;
			Service->SetBinding(Binding, Error);
			Request.bReplaceExisting = false;
		}
		else if (Phase == 2)
		{
			for (const auto& Mapping : Service->GetMappingDetails(TEXT("queue-static")))
			{
				Test->TestEqual(
				    TEXT("Changing binding does not rewrite import history"), Mapping.Source.Root, SourceRoot);
			}
			for (int32 I = 0; I < 2; ++I)
			{
				Test->TestEqual(
				    TEXT("No source read when main kept"), Result.Items[I].Outcome, EREItemOutcome::Skipped);
			}
			auto Binding = Service->GetBinding(Request.BindingId);
			Binding.Root = SourceRoot;
			FString Error;
			Service->SetBinding(Binding, Error);
			Request.bReplaceExisting = true;
		}
		else if (Phase == 3)
		{
			Test->TestTrue(TEXT("Queued override preserves object identity"),
			    RE2UE::ExistingAsset(Result.Items[1].MainAsset) == Original);
		}
		else if (Phase == 4)
		{
			Test->TestEqual(TEXT("Cancel between main assets"), Result.State, ERETaskState::Cancelled);
			Test->TestEqual(
			    TEXT("Completed main retained after cancel"), Result.Items[0].Outcome, EREItemOutcome::Imported);
			Test->TestEqual(TEXT("Remaining main cancelled"), Result.Items[1].Outcome, EREItemOutcome::Cancelled);
			Request.AssetKeys = {TEXT("queue-static")};
			Request.bReplaceExisting = false;
			Request.bPlace = true;
			Request.Placement.SetLocation(FVector(123, 456, 789));
			for (TActorIterator<AActor> It(GEditor->GetEditorWorldContext().World()); It; ++It)
			{
				InitialActors.Add(*It);
			}
		}
		else if (Phase >= 5 && Phase <= 7)
		{
			UWorld* World = GEditor->GetEditorWorldContext().World();
			int32 Added = 0;
			for (TActorIterator<AActor> It(World); It; ++It)
			{
				if (!InitialActors.Contains(*It))
				{
					++Added;
					Test->TestTrue(TEXT("Place mesh actor"), It->IsA<AStaticMeshActor>());
					Test->TestTrue(TEXT("Explicit placement transform"),
					    It->GetActorLocation().Equals(Request.Placement.GetLocation(), .01));
					World->DestroyActor(*It);
				}
			}
			Test->TestEqual(TEXT("Only successful unchanged-level request places"), Added, Phase == 5 ? 1 : 0);
			if (Phase == 5)
			{
				Test->TestEqual(TEXT("Skipped mesh may be placed"), Result.Items[0].Outcome, EREItemOutcome::Skipped);
				InitialLevel = World->GetCurrentLevel();
				Id = Service->StartImport(Request);
				++Phase;
				World->SetCurrentLevel(NewObject<ULevel>(World, NAME_None, RF_Transient));
				return false;
			}
			if (Phase == 6)
			{
				World->SetCurrentLevel(InitialLevel);
				Test->TestTrue(TEXT("Changed level reported separately"),
				    Result.Items[0].PlacementResult ==
				        NSLOCTEXT("RE2UE",
				            "AssetRetainedTheTargetLevelChangedSoPlacementWas",
				            "Asset retained; the target level changed, so placement was skipped")
				            .ToString());
				Request.AssetKeys = {TEXT("queue-unsupported")};
			}
			else
			{
				Request.AssetKeys = {TEXT("queue-static"), TEXT("queue-skeletal")};
				Request.bReplaceExisting = true;
				Request.bPlace = false;
			}
		}
		else if (Phase == 8)
		{
			Test->TestEqual(TEXT("Cancel after parse before publication"), Result.State, ERETaskState::Cancelled);
			for (const auto& Item : Result.Items)
			{
				Test->TestEqual(TEXT("Prepared main remains unimported"), Item.Outcome, EREItemOutcome::Cancelled);
			}
			Lock.Reset(FPlatformFileManager::Get().GetPlatformFile().OpenRead(
			    *FPackageName::LongPackageNameToFilename(LockedTexture, FPackageName::GetAssetPackageExtension()),
			    false));
			if (!Test->TestTrue(TEXT("Lock a prior dependency for actual failed override"), Lock.IsValid()))
			{
				return true;
			}
			Test->AddExpectedError(TEXT("Error (moving|deleting) file"), EAutomationExpectedErrorFlags::Contains, 0);
			Request.AssetKeys = {TEXT("queue-static")};
			Request.bReplaceExisting = true;
			Id = Service->StartImport(Request);
			Phase = 9;
			return false;
		}
		else if (Phase == 9)
		{
			Lock.Reset();
			Test->TestEqual(TEXT("Actual override save failure"), Result.Items[0].Outcome, EREItemOutcome::Failed);
			Test->TestTrue(TEXT("Failure marks mapping for recheck"),
			    Service->GetMappingDetails(TEXT("queue-static"))
			        .ContainsByPredicate([](const auto& Mapping)
			{ return Mapping.Mode == TEXT("Flat Import") && Mapping.bNeedsRecheck; }));
			Request.bRecheck = true;
			Id = Service->StartValidate(Request);
			Phase = 10;
			return false;
		}
		else if (Phase == 10)
		{
			Test->TestEqual(TEXT("Source check remains usable after failed override"),
			    Result.Items[0].Outcome,
			    EREItemOutcome::Validated);
			Test->TestTrue(TEXT("Validate reports mapping doubt"),
			    Result.Items[0].Issues.ContainsByPredicate(
			        [](const auto& Issue) { return Issue.Code == TEXT("MappingNeedsAttention"); }));
			Test->TestTrue(TEXT("Validate cannot clear failed override marker"),
			    Service->GetMappingDetails(TEXT("queue-static"))
			        .ContainsByPredicate([](const auto& Mapping) { return Mapping.bNeedsRecheck; }));
			Id = Service->StartImport(Request);
			Phase = 11;
			return false;
		}
		else if (Phase == 11)
		{
			Test->TestEqual(TEXT("Successful retry imported"), Result.Items[0].Outcome, EREItemOutcome::Imported);
			Test->TestFalse(TEXT("Successful override clears corresponding doubt"),
			    Service->GetMappingDetails(TEXT("queue-static"))
			        .ContainsByPredicate([](const auto& Mapping)
			{ return Mapping.Mode == TEXT("Flat Import") && Mapping.bNeedsRecheck; }));
			return true;
		}
		++Phase;
		Id = Service->StartImport(Request);
		return false;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREQueuedImportTest,
    "RE2UE.Operations.QueuedImport",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREQueuedImportTest::RunTest(const FString&)
{
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("RE2UEQueueTest");
	Library->Game = TEXT("DD2");
	Library->Revision = TEXT("fixture1");
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("240423143")},
	    {TEXT("MDF2_VERSION"), TEXT("40")},
	    {TEXT("TEX_VERSION"), TEXT("760230703")}};
	const FString Paths[] = {TEXT("environment/props/sm8x/sm82/sm82_025/sm82_025_00.mesh"),
	    TEXT("character/wp/wp05/009/wp05_009.mesh"),
	    TEXT("test.motbank")};
	FREOperationRequest Request;
	Request.LibraryId = Library->Id;
	Request.BindingId = Library->Id;
	Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/QueueOriginal");
	Request.bReplaceExisting = true;
	Request.AssetKeys = {TEXT("queue-static"), TEXT("queue-skeletal"), TEXT("queue-unsupported")};
	for (int32 I = 0; I < 3; ++I)
	{
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Key = Request.AssetKeys[I];
		Entry->Path = Paths[I];
		Entry->Type = I < 2 ? TEXT("mesh") : TEXT("motbank");
		Library->ByKey.Add(Entry->Key, Entry);
	}
	Service->RegisterLibrary(Library);
	FRESourceBinding Binding;
	Binding.Id = Library->Id;
	Binding.LibraryId = Library->Id;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	Binding.ImportRoot = Request.ImportRoot;
	FString Error;
	if (!TestTrue(TEXT("Queue binding"), Service->SetBinding(Binding, Error)))
	{
		return false;
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FREQueuedImportCommand>(this, Service, Request));
	return true;
}

class FRECollisionCommand : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	URE2UESubsystem* Service;
	FString Id, Target, BindingId;
	double Deadline = FPlatformTime::Seconds() + 60;

public:
	FRECollisionCommand(FAutomationTestBase* T, URE2UESubsystem* S, const FREOperationRequest& R)
	    : Test(T), Service(S), Target(R.FlatTarget), BindingId(R.BindingId)
	{
		Id = S->StartImport(R);
	}
	bool Update() override
	{
		const auto R = Service->GetTask(Id);
		if (FPlatformTime::Seconds() > Deadline)
		{
			Service->CancelTask(Id);
			Test->AddError(TEXT("Collision test timeout"));
			return true;
		}
		if (R.State == ERETaskState::Preparing || R.State == ERETaskState::Running)
		{
			return false;
		}
		Test->TestEqual(TEXT("Both colliding entries reported"), R.Items.Num(), 2);
		for (const auto& Item : R.Items)
		{
			Test->TestEqual(TEXT("Collision blocks each source"), Item.Outcome, EREItemOutcome::Failed);
			const auto SourceCheck = Service->GetEntryStatus(BindingId, Item.Key);
			Test->TestTrue(
			    TEXT("Target collision keeps completed source check"), SourceCheck.Check != ERECheckState::Unchecked);
			Test->TestFalse(TEXT("Target collision is not cached as source failure"),
			    SourceCheck.Issues.ContainsByPredicate(
			        [](const auto& I) { return I.Code == TEXT("BatchTargetCollision"); }));
			Test->TestTrue(TEXT("Collision reason"),
			    Item.Issues.ContainsByPredicate([](const auto& I) { return I.Code == TEXT("BatchTargetCollision"); }));
		}
		Test->TestNull(
		    TEXT("No object published before collision check"), RE2UE::ExistingAsset(Target / TEXT("T_duplicate")));
		Test->TestNull(
		    TEXT("No linear object published before collision check"), RE2UE::ExistingAsset(Target / TEXT("T_Linear_duplicate")));
		return true;
	}
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECollisionTest,
    "RE2UE.Operations.FlatCollision",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECollisionTest::RunTest(const FString&)
{
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("RE2UECollisionTest");
	Library->Game = TEXT("DD2");
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("240423143")},
	    {TEXT("MDF2_VERSION"), TEXT("40")},
	    {TEXT("TEX_VERSION"), TEXT("760230703")}};
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	TArray<FString> Textures;
	IFileManager::Get().FindFilesRecursive(
	    Textures, *(Root / TEXT("natives/stm/character/wp/wp05/009")), TEXT("*.tex.760230703"), true, false);
	if (!TestTrue(TEXT("Real texture fixture exists"), Textures.Num() > 0))
	{
		return false;
	}
	FRESourceBinding Binding;
	Binding.Id = Library->Id;
	Binding.LibraryId = Library->Id;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/CollisionSource"));
	Binding.ImportRoot = TEXT("/Game/RE2UEAcceptance/Collision_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	FREOperationRequest Request;
	Request.LibraryId = Library->Id;
	Request.BindingId = Binding.Id;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = Binding.ImportRoot;
	Request.bReplaceExisting = true;
	for (const FString& Directory : {FString(TEXT("first")), FString(TEXT("second"))})
	{
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Key = Directory;
		Entry->Path = Directory / TEXT("duplicate.tex");
		Entry->Type = TEXT("tex");
		Library->ByKey.Add(Entry->Key, Entry);
		Request.AssetKeys.Add(Entry->Key);
		const FString Target = Binding.Root / TEXT("natives/stm") / (Entry->Path + TEXT(".760230703"));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Target), true);
		if (!TestEqual(
		        TEXT("Copy independent logical source"), IFileManager::Get().Copy(*Target, *Textures[0]), COPY_OK))
		{
			return false;
		}
	}
	Service->RegisterLibrary(Library);
	FString Error;
	if (!TestTrue(TEXT("Collision binding"), Service->SetBinding(Binding, Error)))
	{
		return false;
	}
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FRECollisionCommand>(this, Service, Request));
	return true;
}
