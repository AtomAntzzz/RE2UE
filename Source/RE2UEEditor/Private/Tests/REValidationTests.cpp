#include "Operations/REValidationCache.h"
#include "Misc/AutomationTest.h"
#include "Operations/REValidation.h"
#include "HAL/PlatformMisc.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "Engine/Texture2D.h"
#include "EditorFramework/AssetImportData.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Import/REAssetBuilder.h"
#include "Misc/ConfigCacheIni.h"
#include "JsonObjectConverter.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/StaticMesh.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMappingHistoryTest,
    "RE2UE.Operations.MappingHistory",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMappingHistoryTest::RunTest(const FString&)
{
	const FString Config = FPaths::ProjectSavedDir() / TEXT("RE2UE/Mappings.ini");
	const FString Key = TEXT("missing-mapping-") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Target = TEXT("/Game/RE2UEAcceptance/Missing_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	GConfig->SetArray(*Key, TEXT("Targets"), {Target}, Config);
	TestEqual(TEXT("Missing target remains in mapping history"),
	    GEditor->GetEditorSubsystem<URE2UESubsystem>()->GetMappings(Key).Num(),
	    1);
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	auto Details = Service->GetMappingDetails(Key);
	if (TestEqual(TEXT("One missing mapping detail"), Details.Num(), 1))
	{
		TestEqual(TEXT("Missing target reported"), Details[0].State, EREMappingState::Missing);
		TestTrue(TEXT("Old source is unrecorded"), Details[0].Source.Root.IsEmpty());
	}
	const FString WrongTarget = Target + TEXT("_WrongType");
	auto* Texture = NewObject<UTexture2D>(
	    CreatePackage(*WrongTarget), *FPaths::GetCleanFilename(WrongTarget), RF_Public | RF_Standalone);
	FAssetRegistryModule::AssetCreated(Texture);
	GConfig->SetString(
	    *WrongTarget, TEXT("ExpectedClass"), *UStaticMesh::StaticClass()->GetClassPathName().ToString(), Config);
	GConfig->SetBool(*WrongTarget, TEXT("NeedsRecheck"), true, Config);
	GConfig->SetArray(*Key, TEXT("Targets"), {Target, WrongTarget}, Config);
	Details = Service->GetMappingDetails(Key);
	if (TestEqual(TEXT("Both targets retained"), Details.Num(), 2))
	{
		TestEqual(TEXT("Wrong type detected without object loading"), Details[1].State, EREMappingState::WrongType);
		TestTrue(TEXT("Recheck flag remains visible"), Details[1].bNeedsRecheck);
	}
	FAssetRegistryModule::AssetDeleted(Texture);
	Texture->ClearFlags(RF_Public | RF_Standalone);
	Texture->MarkAsGarbage();
	GConfig->EmptySection(*WrongTarget, Config);
	GConfig->EmptySection(*Key, Config);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREValidationTest,
    "RE2UE.Operations.Validation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREValidationTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("240423143")},
	    {TEXT("MDF2_VERSION"), TEXT("40")},
	    {TEXT("TEX_VERSION"), TEXT("760230703")}};
	FRESourceBinding Binding;
	Binding.Id = TEXT("DD2");
	Binding.LibraryId = TEXT("DD2");
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	const FString Samples[] = {
	    TEXT("environment/props/sm8x/sm82/sm82_025/sm82_025_00.mesh"), TEXT("character/wp/wp05/009/wp05_009.mesh")};
	for (const auto& Sample : Samples)
	{
		FREAssetEntry Entry;
		Entry.Key = Sample;
		Entry.Path = Sample;
		Entry.Type = TEXT("mesh");
		auto Result = RE2UE::Prepare(Library, Entry, Binding, false);
		if (!TestEqual(TEXT("Core valid; optional effects warned"), Result.Result.Check, ERECheckState::Warning))
		{
			for (const auto& I : Result.Result.Issues)
			{
				AddInfo(I.Message + TEXT(" ") + I.Path);
			}
			return false;
		}
		TestEqual(TEXT("Source available"), Result.Result.Source, ERESourceState::Available);
		TestTrue(TEXT("Every used material resolved"), Result.Materials.Num() == Result.Mesh.Materials.Num());
		TestTrue(TEXT("Dependency stamps captured"), Result.Files.Num() > 4);
		auto Missing = Binding;
		Missing.Root = Binding.Root / TEXT("__RE2UE_missing__");
		TestEqual(TEXT("Missing exact source"),
		    RE2UE::Prepare(Library, Entry, Missing, false).Result.Source,
		    ERESourceState::Missing);
		auto Unconfigured = Binding;
		Unconfigured.Root.Reset();
		TestEqual(TEXT("Unconfigured"),
		    RE2UE::Prepare(Library, Entry, Unconfigured, false).Result.Source,
		    ERESourceState::Unconfigured);
	}
	FREAssetEntry Unsupported;
	Unsupported.Key = TEXT("animation");
	Unsupported.Type = TEXT("motfsm");
	Unsupported.Path = TEXT("test.motfsm");
	TestEqual(TEXT("Unsupported stays explicit"),
	    RE2UE::Prepare(Library, Unsupported, Binding, false).Result.Check,
	    ERECheckState::Unsupported);
	FREAssetEntry Weapon;
	Weapon.Key = Samples[1];
	Weapon.Path = Samples[1];
	Weapon.Type = TEXT("mesh");
	auto Prepared = RE2UE::Prepare(Library, Weapon, Binding, false);
	auto Isolated = Binding;
	Isolated.Root = FPaths::ConvertRelativePathToFull(
	    FPaths::ProjectSavedDir() / TEXT("RE2UE/BoundaryFixtures") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	FString Exact, Error;
	Library.SourcePath(Weapon, Isolated.Root, TEXT("stm"), Exact, Error);
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Exact), true);
	const FString Old = FPaths::ChangeExtension(Exact, TEXT("231011879"));
	TestEqual(TEXT("Copy old suffix fixture"), IFileManager::Get().Copy(*Old, *Prepared.Source), COPY_OK);
	auto OldOnly = RE2UE::Prepare(Library, Weapon, Isolated, false);
	TestEqual(TEXT("Old suffix cannot satisfy exact version"), OldOnly.Result.Source, ERESourceState::Missing);
	TestTrue(TEXT("Missing report names exact version"),
	    OldOnly.Result.Issues.ContainsByPredicate([&](const auto& Issue) { return Issue.Path == Exact; }));
	FString MissingStream;
	for (const auto& File : Prepared.Files)
	{
		if (MissingStream.IsEmpty() && File.Path.Contains(TEXT("/streaming/")))
		{
			MissingStream = Isolated.Root / File.Path.RightChop(Binding.Root.Len() + 1);
			continue;
		}
		const FString Copy = Isolated.Root / File.Path.RightChop(Binding.Root.Len() + 1);
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Copy), true);
		TestEqual(TEXT("Copy dependency fixture"), IFileManager::Get().Copy(*Copy, *File.Path), COPY_OK);
	}
	auto NoStream = RE2UE::Prepare(Library, Weapon, Isolated, false);
	TestFalse(TEXT("Missing streaming fixture selected"), MissingStream.IsEmpty());
	TestEqual(TEXT("Missing required high resolution blocks"), NoStream.Result.Outcome, EREItemOutcome::Failed);
	TestTrue(TEXT("Missing report names required stream"),
	    NoStream.Result.Issues.ContainsByPredicate(
	        [&](const auto& Issue) { return Issue.Path == MissingStream && Issue.Code == TEXT("MissingSource"); }));
	FREAssetEntry Variant;
	Variant.Path = TEXT("gui/ui02/ui0204/tex_ui020401_01_cmn_iam.tex");
	Variant.Type = TEXT("tex");
	Variant.Platform = TEXT("x64");
	Variant.Key = TEXT("variant");
	auto Texture = RE2UE::Prepare(Library, Variant, Binding, true);
	TestEqual(TEXT("Real platform TEX variant prepared"), Texture.Result.Outcome, EREItemOutcome::Validated);
	if (Texture.Result.Outcome == EREItemOutcome::Validated)
	{
		TestTrue(
		    TEXT("Exact variant source retained"), Texture.Textures[0].UsedSource.EndsWith(TEXT(".760230703.x64")));
		FREOperationRequest R;
		R.Mode = EREImportMode::Flat;
		R.FlatTarget = TEXT("/Game/RE2UEAcceptance/Variant");
		R.bReplaceExisting = true;
		TSet<FString> Completed;
		auto Result = Texture.Result;
		TestTrue(TEXT("Real variant imported"), RE2UE::ImportPrepared(Texture, R, Completed, Result));
		auto* Asset = Cast<UTexture2D>(RE2UE::ExistingAsset(Result.MainAsset));
		if (TestNotNull(TEXT("Variant texture saved"), Asset))
		{
			TestTrue(TEXT("Native metadata uses variant"),
			    Asset->AssetImportData->GetFirstFilename().EndsWith(TEXT(".760230703.x64")));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryRefreshTest,
    "RE2UE.Operations.LibraryRefresh",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryRefreshTest::RunTest(const FString&)
{
	const FString Id = TEXT("RE2UERefreshTest");
	const FString Installed =
	    FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries") / (Id + TEXT(".reassetlib"));
	FString Error;
	if (!TestTrue(TEXT("Install current library"),
	        FREAssetLibrary::Install(
	            FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE")), Id, Installed, Error)))
	{
		AddError(Error);
		return false;
	}
	auto Old = MakeShared<FREAssetLibrary>();
	Old->Id = Id;
	Old->Game = TEXT("DD2");
	auto Entry = MakeShared<FREAssetEntry>();
	Entry->Key = TEXT("removed-entry");
	Entry->Type = TEXT("motlist");
	Old->ByKey.Add(Entry->Key, Entry);
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	Service->RegisterLibrary(Old);
	FREOperationRequest R;
	R.LibraryId = Id;
	R.BindingId = Id;
	R.AssetKeys = {Entry->Key};
	const auto OldJob = Service->StartValidate(R);
	Service->InvalidateLibrary(Id);
	R.AssetKeys = {Id + TEXT("|DD2|character/wp/wp05/009/wp05_009.mesh||")};
	const auto NewJob = Service->StartValidate(R);
	TestTrue(
	    TEXT("New request loads installed snapshot"), Service->GetTask(NewJob).State != ERETaskState::InvalidRequest);
	TestEqual(TEXT("Captured old request is still valid"), Service->GetTask(OldJob).Items.Num(), 1);
	Service->CancelTask(NewJob);
	Service->CancelTask(OldJob);
	IFileManager::Get().Delete(*Installed);
	IFileManager::Get().Delete(*(Installed + TEXT(".index")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETaskContractTest,
    "RE2UE.Operations.TaskContract",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETaskContractTest::RunTest(const FString&)
{
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	FREOperationRequest Empty;
	const auto Task = Service->GetTask(Service->StartImport(Empty));
	TestEqual(TEXT("Missing explicit request fields"), Task.State, ERETaskState::InvalidRequest);
	TestFalse(TEXT("Cannot cancel missing task"), Service->CancelTask(TEXT("unknown")));
	TestEqual(
	    TEXT("Unknown task explicit error"), Service->GetTask(TEXT("unknown")).State, ERETaskState::InvalidRequest);
	FRESourceBinding Binding;
	Binding.Id = TEXT("RE2UETest");
	Binding.LibraryId = TEXT("DD2");
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	Binding.ImportRoot = TEXT("/Game/RE2UEAcceptance/Automated");
	FString Error;
	TestTrue(TEXT("Persist minimal binding"), Service->SetBinding(Binding, Error));
	TestEqual(TEXT("Binding restored"), Service->GetBinding(Binding.Id).Root, Binding.Root);
	return true;
}

class FRETaskLifecycleCommand : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	URE2UESubsystem* Service;
	TSharedPtr<FREAssetLibrary> Library;
	FREOperationRequest Request;
	FString Id;
	int32 Phase = 0;
	double Deadline = FPlatformTime::Seconds() + 90;
	UTexture2D* Existing = nullptr;

public:
	FRETaskLifecycleCommand(FAutomationTestBase* InTest,
	    URE2UESubsystem* InService,
	    FREOperationRequest InRequest,
	    TSharedPtr<FREAssetLibrary> InLibrary)
	    : Test(InTest), Service(InService), Library(InLibrary), Request(InRequest)
	{
		Id = Service->StartValidate(Request);
		Test->TestFalse(TEXT("Queued task has explicit phase"), Service->GetTask(Id).Phase.IsEmpty());
		Test->TestEqual(TEXT("Queued task has real total"), Service->GetTask(Id).Total, Request.AssetKeys.Num());
	}
	virtual bool Update() override
	{
		if (FPlatformTime::Seconds() > Deadline)
		{
			Service->CancelTask(Id);
			Test->AddError(TEXT("Operation timed out"));
			return true;
		}
		const auto Result = Service->GetTask(Id);
		if (Result.State == ERETaskState::Preparing || Result.State == ERETaskState::Running)
		{
			return false;
		}
		if (Phase == 0)
		{
			Test->TestEqual(TEXT("Batch completed"), Result.State, ERETaskState::Completed);
			if (!Test->TestEqual(TEXT("Three separate results"), Result.Items.Num(), 3))
			{
				return true;
			}
			Test->TestEqual(TEXT("Static validated"), Result.Items[0].Outcome, EREItemOutcome::Validated);
			Test->TestEqual(TEXT("Skeletal validated"), Result.Items[1].Outcome, EREItemOutcome::Validated);
			Test->TestEqual(TEXT("Unsupported isolated"), Result.Items[2].Check, ERECheckState::Unsupported);
			Test->TestEqual(TEXT("Validation cache available"),
			    Service->GetEntryStatus(Request.BindingId, TEXT("static")).Check,
			    ERECheckState::Warning);
			Test->TestEqual(TEXT("Unsupported result remains available to UI"),
			    Service->GetEntryStatus(Request.BindingId, TEXT("unsupported")).Check,
			    ERECheckState::Unsupported);
			auto Partial = Result.Items[0];
			RE2UE::Issue(Partial,
			    TEXT("KeptDependency"),
			    TEXT("Import"),
			    TEXT("fixture material"),
			    TEXT("Source check skipped for existing dependency"),
			    TEXT("Validate"),
			    false);
			Partial.Dependencies.Reset();
			FString Json;
			FJsonObjectConverter::UStructToJsonObjectString(Partial, Json);
			GConfig->SetString(*(Request.BindingId + TEXT("|static")),
			    TEXT("Result"),
			    *Json,
			    RE2UE::ValidationConfig(Request.BindingId));
			auto Check = Request;
			Check.AssetKeys = {TEXT("static")};
			Check.bRecheck = false;
			Id = Service->StartValidate(Check);
			Phase = 10;
			return false;
		}
		else if (Phase == 10)
		{
			Test->TestFalse(TEXT("Validate does not reuse an incomplete dependency check"),
			    Result.Items[0].Issues.ContainsByPredicate(
			        [](const auto& I) { return I.Code == TEXT("KeptDependency"); }));
			Test->TestTrue(
			    TEXT("Validate checks full dependencies after reuse import"), Result.Items[0].Dependencies.Num() > 4);
			Phase = 0;
			Service->InvalidateLibrary(Request.LibraryId);
			Test->TestEqual(TEXT("Install invalidation clears cache despite same file stamps"),
			    Service->GetEntryStatus(Request.BindingId, TEXT("static")).Check,
			    ERECheckState::Unchecked);
			Service->RegisterLibrary(Library); // The remainder uses an in-memory fixture, not an installed catalog.
			FString Error;
			auto Binding = Service->GetBinding(Request.BindingId);
			Binding.Root /= TEXT("__missing_for_skip_test__");
			Service->SetBinding(Binding, Error);
			Test->TestEqual(TEXT("Changed binding invalidates validation"),
			    Service->GetEntryStatus(Request.BindingId, TEXT("static")).Check,
			    ERECheckState::Unchecked);
			Request.AssetKeys = {TEXT("reuse")};
			Request.Mode = EREImportMode::Flat;
			Request.FlatTarget =
			    TEXT("/Game/RE2UEAcceptance/Transient_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
			Existing = NewObject<UTexture2D>(
			    CreatePackage(*(Request.FlatTarget / TEXT("T_absent"))), TEXT("T_absent"), RF_Public | RF_Standalone);
			Id = Service->StartImport(Request);
			++Phase;
		}
		else if (Phase == 1)
		{
			if (Test->TestEqual(TEXT("One skipped result"), Result.Items.Num(), 1))
			{
				Test->TestEqual(
				    TEXT("Existing main skips missing source"), Result.Items[0].Outcome, EREItemOutcome::Skipped);
				Test->TestEqual(
				    TEXT("Skip does not pretend source validation"), Result.Items[0].Check, ERECheckState::Unchecked);
				Test->TestTrue(TEXT("Skip does not write native source metadata"),
				    !Existing->AssetImportData || Existing->AssetImportData->GetFirstFilename().IsEmpty());
			}
			Existing->ClearFlags(RF_Public | RF_Standalone);
			Existing->MarkAsGarbage();
			Request.AssetKeys = {TEXT("static"), TEXT("skeletal")};
			Id = Service->StartValidate(Request);
			Service->CancelTask(Id);
			++Phase;
		}
		else
		{
			Test->TestEqual(TEXT("Queued task cancellation"), Result.State, ERETaskState::Cancelled);
			return true;
		}
		return false;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETaskLifecycleTest,
    "RE2UE.Operations.TaskLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETaskLifecycleTest::RunTest(const FString&)
{
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("RE2UETest");
	Library->Game = TEXT("DD2");
	Library->Revision = TEXT("fixture1");
	Library->PackagePath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE"));
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("240423143")},
	    {TEXT("MDF2_VERSION"), TEXT("40")},
	    {TEXT("TEX_VERSION"), TEXT("760230703")}};
	const FString Paths[] = {TEXT("environment/props/sm8x/sm82/sm82_025/sm82_025_00.mesh"), TEXT("character/wp/wp05/009/wp05_009.mesh"), TEXT("test.motfsm"), TEXT("absent.tex")};
	const FString Keys[] = {TEXT("static"), TEXT("skeletal"), TEXT("unsupported"), TEXT("reuse")};
	for (int32 I = 0; I < 4; ++I)
	{
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Key = Keys[I];
		Entry->Path = Paths[I];
		Entry->Type = I < 2 ? TEXT("mesh") : (I == 2 ? TEXT("motfsm") : TEXT("tex"));
		Library->ByKey.Add(Entry->Key, Entry);
	}
	Service->RegisterLibrary(Library);
	FRESourceBinding Binding;
	Binding.Id = TEXT("RE2UETaskTest");
	Binding.LibraryId = Library->Id;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	Binding.ImportRoot = TEXT("/Game/RE2UEAcceptance/Automated");
	FString Error;
	if (!TestTrue(TEXT("Test binding"), Service->SetBinding(Binding, Error)))
	{
		return false;
	}
	FREOperationRequest Request;
	Request.LibraryId = Library->Id;
	Request.BindingId = Binding.Id;
	Request.AssetKeys = {Keys[0], Keys[1], Keys[2]};
	Request.bRecheck = true;
	FAutomationTestFramework::Get().EnqueueLatentCommand(
	    MakeShared<FRETaskLifecycleCommand>(this, Service, Request, Library));
	return true;
}
