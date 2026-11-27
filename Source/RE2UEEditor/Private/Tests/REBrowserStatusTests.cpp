#include "Operations/REValidationCache.h"
#include "Misc/AutomationTest.h"
#include "UI/SREAssetBrowser.h"
#include "RE2UESubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "HAL/PlatformProcess.h"
#include "JsonObjectConverter.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "UObject/GarbageCollection.h"

class FREBrowserStatusCommand : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	URE2UESubsystem* Service;
	FRESourceBinding Binding;
	FString Key, TaskId;
	TSharedPtr<SREAssetBrowser> Browser;
	double Deadline = 0;

public:
	FREBrowserStatusCommand(FAutomationTestBase* InTest, const FRESourceBinding& InBinding, const FString& InKey)
	    : Test(InTest), Service(GEditor->GetEditorSubsystem<URE2UESubsystem>()), Binding(InBinding), Key(InKey)
	{
		Browser = SNew(SREAssetBrowser);

	}

	virtual ~FREBrowserStatusCommand() override
	{
		Browser->Shutdown();
		Service->InvalidateLibrary(Binding.LibraryId);
		// Only unique fixture sections are removed; the user's settings stay intact.
		for (const FString& Config : {FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Bindings.ini"), FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini")})
		{
			GConfig->EmptySection(*Binding.Id, Config);
			GConfig->FindConfigFile(Config)->Write(Config);
		}
	}

	virtual bool Update() override
	{
		if (Browser->Loading.IsValid())
		{
			if (!Browser->Loading.IsReady())
			{
				return false;
			}
			Browser->Tick(FGeometry(), 0, 0);
			Browser->BindingId = Binding.Id;
		}
		if (TaskId.IsEmpty())
		{
			Browser->BindingId = Binding.Id;
			Test->TestEqual(TEXT("Unvalidated entry uses the unknown icon"), Browser->EntryPresentation(Key).Badge, FName(TEXT("SourceControl.StatusIcon.Unknown")));
			FREOperationRequest Request;
			Request.LibraryId = Binding.LibraryId;
			Request.BindingId = Binding.Id;
			Request.AssetKeys = {Key};
			TaskId = Service->StartValidate(Request);
			Deadline = FPlatformTime::Seconds() + 30;
			return false;
		}
		const FRETaskResult& Task = *Service->FindTask(TaskId);
		if (Task.State == ERETaskState::Preparing || Task.State == ERETaskState::Running)
		{
			if (FPlatformTime::Seconds() < Deadline)
			{
				return false;
			}
			Service->CancelTask(TaskId);
			Test->AddError(TEXT("Status fixture validation timed out"));
			return true;
		}
		if (!Test->TestEqual(TEXT("Fixture validation completes"), Task.State, ERETaskState::Completed))
		{
			return true;
		}
		Test->TestEqual(TEXT("Missing source is blocked through the real validation cache"), Service->GetEntryStatus(Binding.Id, Key).Check, ERECheckState::Blocked);
		Test->TestEqual(TEXT("Blocked entry uses the blocked icon"), Browser->EntryPresentation(Key).Badge, FName(TEXT("Perforce.MarkedForDelete")));

		// Keep the signature and stamps produced by the real service. Only vary the
		// persisted result to exercise the browser's state-to-presentation boundary.
		const FString Validation = RE2UE::ValidationConfig(Binding.Id);
		const FString Section = Binding.Id + TEXT("|") + Key;
		FREItemResult Cached = Service->GetEntryStatus(Binding.Id, Key);
		Cached.Source = ERESourceState::Available;
		Cached.Check = ERECheckState::Warning;
		Cached.Outcome = EREItemOutcome::Validated;
		Cached.Issues.Reset();
		FREIssue Warning;
		Warning.Code = TEXT("MissingMaterial");
		Warning.Message = TEXT("The missing material will use its default.");
		Cached.Issues.Add(Warning);
		FString Json;
		FJsonObjectConverter::UStructToJsonObjectString(Cached, Json);
		GConfig->SetString(*Section, TEXT("Result"), *Json, Validation);
		Test->TestEqual(TEXT("Warning cache reaches the UI"), Service->GetEntryStatus(Binding.Id, Key).Check, ERECheckState::Warning);
		const auto Ready = Browser->EntryPresentation(Key);
		Test->TestEqual(TEXT("An importable warning uses ready, not a warning badge"), Ready.Badge, FName(TEXT("SourceControl.StatusIcon.On")));
		Test->TestTrue(TEXT("Readiness is explained in the tooltip"), Ready.Text.Contains(NSLOCTEXT("RE2UE", "ReadyToImport", "Ready to import").ToString()));
		Cached.Check = ERECheckState::Passed;
		Cached.Issues.Reset();
		FJsonObjectConverter::UStructToJsonObjectString(Cached, Json);
		GConfig->SetString(*Section, TEXT("Result"), *Json, Validation);
		Test->TestEqual(TEXT("Passed validation also remains ready"), Browser->EntryPresentation(Key).Badge, Ready.Badge);

		const FString Mappings = FPaths::ProjectSavedDir() / TEXT("RE2UE/Mappings.ini");
		const FString Target = TEXT("/Game/RE2UEAcceptance/") + Binding.Id;
		auto* Mesh = NewObject<UStaticMesh>(CreatePackage(*Target), *Binding.Id, RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Mesh);
		GConfig->SetArray(*Key, TEXT("Targets"), {Target}, Mappings);
		GConfig->SetString(*Target, TEXT("ExpectedClass"), *UStaticMesh::StaticClass()->GetClassPathName().ToString(), Mappings);
		Test->TestEqual(TEXT("A real registered import uses the checkout icon"), Browser->EntryPresentation(Key).Badge, FName(TEXT("Perforce.CheckedOut")));
		FREImportSource Source;
		Source.SourcePath = TEXT("fixture.mesh.260421070");
		Source.ImporterVersion = FREImportSource::CurrentImporterVersion - 1;
		FJsonObjectConverter::UStructToJsonObjectString(Source, Json);
		GConfig->SetString(*Target, TEXT("Source"), *Json, Mappings);
		Test->TestEqual(TEXT("Mesh built in the previous coordinate system requires reimport"), Browser->EntryPresentation(Key).Badge, FName(TEXT("Perforce.NotAtHeadRevision")));
		Source.SourcePath = TEXT("fixture.motlist.1053.stm.en");
		FJsonObjectConverter::UStructToJsonObjectString(Source, Json);
		GConfig->SetString(*Target, TEXT("Source"), *Json, Mappings);
		Test->TestTrue(TEXT("Previous animated pose requires reimport"), Service->GetMappingDetails(Key)[0].bNeedsRecheck);
		Source.SourcePath = TEXT("fixture.mdf2.51");
		Source.ImporterVersion = 2;
		FJsonObjectConverter::UStructToJsonObjectString(Source, Json);
		GConfig->SetString(*Target, TEXT("Source"), *Json, Mappings);
		Test->TestFalse(TEXT("Current standalone material layout is unaffected by geometry conversion"), Service->GetMappingDetails(Key)[0].bNeedsRecheck);
		Source.SourcePath = TEXT("fixture.mesh.260421070");
		Source.ImporterVersion = FREImportSource::CurrentImporterVersion;
		FJsonObjectConverter::UStructToJsonObjectString(Source, Json);
		GConfig->SetString(*Target, TEXT("Source"), *Json, Mappings);
		Test->TestEqual(TEXT("Current importer version restores imported status"), Browser->EntryPresentation(Key).Badge, FName(TEXT("Perforce.CheckedOut")));
		GConfig->SetBool(*Target, TEXT("NeedsRecheck"), true, Mappings);
		Test->TestEqual(TEXT("A changed mapping replaces the imported icon"), Browser->EntryPresentation(Key).Badge, FName(TEXT("Perforce.NotAtHeadRevision")));
		GConfig->SetBool(*Target, TEXT("NeedsRecheck"), false, Mappings);
		Test->TestEqual(TEXT("Clearing recheck immediately restores the imported icon"), Browser->EntryPresentation(Key).Badge, FName(TEXT("Perforce.CheckedOut")));
		FAssetRegistryModule::AssetDeleted(Mesh);
		Mesh->ClearFlags(RF_Public | RF_Standalone);
		Mesh->MarkAsGarbage();
		// AssetRegistry queries still find loaded objects after the delete event.
		// Finish destruction before checking that the imported target is missing.
		Mesh = nullptr;
		CollectGarbage(RF_NoFlags);
		Test->TestNull(TEXT("Deleted fixture is no longer loaded"), FindObject<UObject>(nullptr, *(Target + TEXT(".") + Binding.Id)));
		Test->TestEqual(TEXT("Deleting the imported asset reports a mapping problem"), Browser->EntryPresentation(Key).Badge, FName(TEXT("Perforce.NotAtHeadRevision")));
		GConfig->EmptySection(*Target, Mappings);
		GConfig->EmptySection(*Key, Mappings);
		Service->InvalidateLibrary(Binding.LibraryId);
		Test->TestEqual(TEXT("Invalidated validation returns to unknown"), Browser->EntryPresentation(Key).Badge, FName(TEXT("SourceControl.StatusIcon.Unknown")));
		return true;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBrowserStatusTest, "RE2UE.UI.BrowserStatus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBrowserStatusTest::RunTest(const FString&)
{
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("StatusFixture_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Library->Game = TEXT("DD2");
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	auto Entry = MakeShared<FREAssetEntry>();
	Entry->Key = Library->Id + TEXT("_mesh");
	Entry->Path = TEXT("missing.mesh");
	Entry->Type = TEXT("mesh");
	Library->Entries.Add(Entry);
	Library->ByKey.Add(Entry->Key, Entry);
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	Service->RegisterLibrary(Library);
	FRESourceBinding Binding;
	Binding.Id = Binding.LibraryId = Library->Id;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests") / Library->Id);
	Binding.ImportRoot = TEXT("/Game/RE2UEAcceptance");
	FString Error;
	if (!TestTrue(TEXT("Fixture binding accepted"), Service->SetBinding(Binding, Error)))
	{
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FREBrowserStatusCommand(this, Binding, Entry->Key));
	return true;
}
