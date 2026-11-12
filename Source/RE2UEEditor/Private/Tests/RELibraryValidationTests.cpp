#include "Misc/AutomationTest.h"
#include "RE2UESubsystem.h"
#include "Library/REAssetLibrary.h"
#include "Editor.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "JsonObjectConverter.h"

class FRELibrarySurveyCommand : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	URE2UESubsystem* Service;
	FString TaskId;
	int32 Population, ExpectedCount;
	TUniquePtr<FArchive> Output;
	double Deadline = FPlatformTime::Seconds() + 1200;
	ERETaskState LastState = ERETaskState::InvalidRequest;
	int32 LastProgress = -1;

public:
	FRELibrarySurveyCommand(FAutomationTestBase* InTest, URE2UESubsystem* InService, const FString& InTaskId, int32 InPopulation, int32 InExpectedCount, TUniquePtr<FArchive> InOutput)
	    : Test(InTest), Service(InService), TaskId(InTaskId), Population(InPopulation), ExpectedCount(InExpectedCount), Output(MoveTemp(InOutput))
	{
	}

	virtual bool Update() override
	{
		const FRETaskResult& Task = *Service->FindTask(TaskId);
		if (Task.State != LastState || Task.Current / 100 != LastProgress / 100)
		{
			UE_LOG(LogTemp, Display, TEXT("DD2 survey task %s; %s %d/%d"), *TaskId, *Task.Phase, Task.Current, Task.Total);
			LastState = Task.State;
			LastProgress = Task.Current;
		}
		if (Task.State == ERETaskState::Preparing || Task.State == ERETaskState::Running)
		{
			if (FPlatformTime::Seconds() < Deadline)
			{
				return false;
			}
			Service->CancelTask(TaskId);
			Test->AddError(FString::Printf(TEXT("DD2 survey task %s exceeded 1200 seconds during %s (%d/%d). Cancellation requested."), *TaskId, *Task.Phase, Task.Current, Task.Total));
			Output->Close();
			return true;
		}

		int32 Passed = 0, Warnings = 0, Failed = 0, Cancelled = 0;
		for (const FREItemResult& Item : Task.Items)
		{
			Passed += Item.Outcome == EREItemOutcome::Validated;
			Warnings += Item.Check == ERECheckState::Warning;
			Failed += Item.Outcome == EREItemOutcome::Failed;
			Cancelled += Item.Outcome == EREItemOutcome::Cancelled;
			FString Json;
			FJsonObjectConverter::UStructToJsonObjectString(Item, Json, 0, 0, 0, nullptr, false);
			Json += TEXT("\n");
			FTCHARToUTF8 Utf8(*Json);
			Output->Serialize(const_cast<ANSICHAR*>(Utf8.Get()), Utf8.Length());
		}
		Output->Close();
		Test->TestFalse(TEXT("Write survey report without errors"), Output->IsError());
		Test->AddInfo(FString::Printf(TEXT("DD2 population %d; tested %d; validated %d; warnings %d; failed %d; cancelled %d; seed 20261103; task %s"),
		    Population,
		    Task.Items.Num(),
		    Passed,
		    Warnings,
		    Failed,
		    Cancelled,
		    *TaskId));
		Test->TestEqual(TEXT("Real validation task completed"), Task.State, ERETaskState::Completed);
		Test->TestEqual(TEXT("Task total matches requested survey size"), Task.Total, ExpectedCount);
		Test->TestEqual(TEXT("Every requested mesh has a result"), Task.Items.Num(), ExpectedCount);
		Test->TestEqual(TEXT("All sampled meshes can be validated"), Passed, ExpectedCount);
		return true;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryValidationSurvey, "RE2UE.Survey.DD2Meshes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryValidationSurvey::RunTest(const FString&)
{
	const FString Report = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_SURVEY_REPORT"));
	if (Report.IsEmpty())
	{
		AddInfo(TEXT("Set RE2UE_SURVEY_REPORT to run the real-library survey."));
		return true;
	}
	auto Library = MakeShared<FREAssetLibrary>();
	FString Error;
	const FString Package = FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries/DD2.reassetlib");
	if (!TestTrue(TEXT("Load installed DD2 catalog"), Library->Load(Package, TEXT("DD2"), Error)))
	{
		AddError(Error);
		return false;
	}
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	const FRESourceBinding Binding = Service->GetBinding(TEXT("DD2"));
	const FString SourceRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Survey source root is explicitly configured"), SourceRoot.IsEmpty()) ||
	    !TestTrue(TEXT("Existing DD2 binding matches the survey source root"), FPaths::IsSamePath(Binding.Root, SourceRoot)) ||
	    !TestEqual(TEXT("Existing binding uses the installed DD2 library"), Binding.LibraryId, Library->Id) ||
	    !TestEqual(TEXT("Existing binding uses the installed library game"), Binding.Game, Library->Game))
	{
		return false;
	}
	TArray<TSharedPtr<FREAssetEntry>> Meshes;
	for (const auto& Entry : Library->Entries)
	{
		if (Entry->Type == TEXT("mesh"))
		{
			Meshes.Add(Entry);
		}
	}
	Meshes.Sort([](const auto& A, const auto& B) { return A->Key < B->Key; });
	FRandomStream Random(20261103);
	for (int32 I = Meshes.Num() - 1; I > 0; --I)
	{
		Meshes.Swap(I, Random.RandRange(0, I));
	}
	const int32 Limit = FCString::Atoi(*FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_SURVEY_LIMIT")));
	const int32 Count = Limit > 0 ? FMath::Min(Limit, Meshes.Num()) : Meshes.Num();
	if (!TestTrue(TEXT("Installed catalog contains meshes"), Count > 0))
	{
		return false;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Report), true);
	TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*Report));
	if (!TestTrue(TEXT("Create survey report"), Output.IsValid()))
	{
		return false;
	}
	Service->RegisterLibrary(Library);
	FREOperationRequest Request;
	Request.LibraryId = Library->Id;
	Request.BindingId = TEXT("DD2");
	Request.bRecheck = true;
	for (int32 I = 0; I < Count; ++I)
	{
		Request.AssetKeys.Add(Meshes[I]->Key);
	}
	const FString TaskId = Service->StartValidate(Request);
	ADD_LATENT_AUTOMATION_COMMAND(FRELibrarySurveyCommand(this, Service, TaskId, Meshes.Num(), Count, MoveTemp(Output)));
	return true;
}
