#include "Misc/AutomationTest.h"
#include "UI/SRETaskResults.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SExpandableArea.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SWindow.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "ImageUtils.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHIGlobals.h"

class FRETaskResultsCaptureCommand : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	TSharedRef<SWindow> Window;
	TSharedRef<SExpandableArea> LogArea;
	FString Directory;
	int32 Frames = 0;
	bool bExpanded = false;

public:
	FRETaskResultsCaptureCommand(FAutomationTestBase* InTest, TSharedRef<SWindow> InWindow,
		TSharedRef<SExpandableArea> InLogArea, const FString& InDirectory)
		: Test(InTest), Window(InWindow), LogArea(InLogArea), Directory(InDirectory)
	{
	}

	virtual ~FRETaskResultsCaptureCommand() override
	{
		Window->RequestDestroyWindow();
	}

	virtual bool Update() override
	{
		// Let normal editor frames lay out and paint the window after creation/expansion.
		if (++Frames < 4) return false;
		TArray<FColor> Pixels;
		FIntVector Size;
		if (!Test->TestTrue(TEXT("Capture native task results pixels"), FSlateApplication::Get().TakeScreenshot(Window, Pixels, Size))) return true;
		TArray64<uint8> PNG;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, PNG);
		const FString Path = Directory / (bExpanded ? TEXT("task-results-expanded.png") : TEXT("task-results-collapsed.png"));
		if (!Test->TestTrue(TEXT("Write task results PNG"), FFileHelper::SaveArrayToFile(PNG, *Path))) return true;
		Test->AddInfo(FString::Printf(TEXT("Slate capture: %s (%d x %d)"), *Path, Size.X, Size.Y));
		if (bExpanded) return true;
		LogArea->SetExpanded(true);
		bExpanded = true;
		Frames = 0;
		return false;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETaskResultsTest, "RE2UE.UI.TaskResults", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETaskResultsTest::RunTest(const FString&)
{
	FRETaskResult Queued;
	Queued.Total = 20;
	auto QueuedWidget = SNew(SRETaskResults)
		.Validate(true)
		.OnGetTask_Lambda([&Queued]() -> const FRETaskResult& { return Queued; })
		.OnCancel(FSimpleDelegate::CreateLambda([] {}));
	TestEqual(TEXT("All requested assets are pending before results are published"), QueuedWidget->CountTexts[4]->GetText().ToString(), FString(TEXT("20 / 20")));
	Queued.Current = 7;
	QueuedWidget->Refresh(0, 0);
	TestEqual(TEXT("Preparation progress alone does not claim validated assets"), QueuedWidget->CountTexts[4]->GetText().ToString(), FString(TEXT("20 / 20")));
	Queued.Items.SetNum(20);
	Queued.Items[0].Outcome = EREItemOutcome::Validated;
	Queued.State = ERETaskState::Running;
	// The state change must publish results even if Current has not changed.
	QueuedWidget->Refresh(0, 0);
	TestEqual(TEXT("Publishing prepared results updates pending count"), QueuedWidget->CountTexts[4]->GetText().ToString(), FString(TEXT("19 / 20")));
	TestEqual(TEXT("Publishing prepared results updates ready count"), QueuedWidget->CountTexts[0]->GetText().ToString(), FString(TEXT("1 / 20")));

	// A warning must remain ready; failed/cancelled items must never inflate readiness.
	FRETaskResult Task;
	Task.Total = 5;
	Task.Items.SetNum(5);
	Task.Items[0].Outcome = EREItemOutcome::Validated;
	Task.Items[0].Check = ERECheckState::Passed;
	Task.Items[1].Key = TEXT("warning.mesh");
	Task.Items[1].Outcome = EREItemOutcome::Validated;
	Task.Items[1].Check = ERECheckState::Warning;
	FREIssue Issue;
	Issue.Message = TEXT("Missing optional material");
	Task.Items[1].Issues.Add(Issue);
	Task.Items[2].Outcome = EREItemOutcome::Failed;
	Task.Items[3].Outcome = EREItemOutcome::Cancelled;
	auto Widget = SNew(SRETaskResults)
		.Validate(true)
		.OnGetTask_Lambda([&Task]() -> const FRETaskResult& { return Task; })
		.OnCancel(FSimpleDelegate::CreateLambda([] {}));
	TestFalse(TEXT("Detailed log starts collapsed"), Widget->LogArea->IsExpanded());
	TestTrue(TEXT("Collapsed log is not built"), Widget->LogText->GetText().IsEmpty());
	TestEqual(TEXT("Warning is included in ready assets"), Widget->CountTexts[0]->GetText().ToString(), FString(TEXT("2 / 5")));
	TestEqual(TEXT("Warning is also reported separately"), Widget->CountTexts[2]->GetText().ToString(), FString(TEXT("1 / 5")));
	TestEqual(TEXT("Failed asset is reported"), Widget->CountTexts[3]->GetText().ToString(), FString(TEXT("1 / 5")));
	TestEqual(TEXT("Unprocessed asset remains pending"), Widget->CountTexts[4]->GetText().ToString(), FString(TEXT("1 / 5")));
	TestEqual(TEXT("Cancelled asset is separate"), Widget->CountTexts[5]->GetText().ToString(), FString(TEXT("1 / 5")));
	Widget->LogArea->SetExpanded(true);
	TestTrue(TEXT("Expanding shows diagnostic details"), Widget->LogText->GetText().ToString().Contains(Issue.Message));
	Widget->LogArea->SetExpanded(false);
	Task.Items[4].Outcome = EREItemOutcome::Validated;
	Task.Items[4].Key = TEXT("finished.mesh");
	Task.State = ERETaskState::Completed;
	TestEqual(TEXT("Completed task stops refreshing"), Widget->Refresh(0, 0), EActiveTimerReturnType::Stop);
	TestEqual(TEXT("Finished result updates ready count"), Widget->CountTexts[0]->GetText().ToString(), FString(TEXT("3 / 5")));
	TestFalse(TEXT("Completed task cannot be cancelled"), Widget->CancelButton->IsEnabled());
	TestFalse(TEXT("Collapsed log avoids rebuilding on completion"), Widget->LogText->GetText().ToString().Contains(TEXT("finished.mesh")));
	Widget->LogArea->SetExpanded(true);
	TestTrue(TEXT("Reopening completed log shows latest results"), Widget->LogText->GetText().ToString().Contains(TEXT("finished.mesh")));

	// Validation-ready items are still pending during an import task.
	Task.State = ERETaskState::Running;
	Task.Items[0].Outcome = EREItemOutcome::Imported;
	Task.Items[1].Outcome = EREItemOutcome::Skipped;
	auto Import = SNew(SRETaskResults)
		.Validate(false)
		.OnGetTask_Lambda([&Task]() -> const FRETaskResult& { return Task; })
		.OnCancel(FSimpleDelegate::CreateLambda([] {}));
	TestEqual(TEXT("Import counts only imported assets"), Import->CountTexts[0]->GetText().ToString(), FString(TEXT("1 / 5")));
	TestEqual(TEXT("Skipped assets are separate"), Import->CountTexts[1]->GetText().ToString(), FString(TEXT("1 / 5")));
	TestEqual(TEXT("Prepared assets remain pending import"), Import->CountTexts[4]->GetText().ToString(), FString(TEXT("1 / 5")));

	const FString CaptureDirectory = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_UI_CAPTURE_DIR"));
	if (!CaptureDirectory.IsEmpty())
	{
		if (!FApp::CanEverRender() || GUsingNullRHI)
		{
			AddInfo(TEXT("Native Slate captures require a graphics RHI; capture skipped under NullRHI."));
			return true;
		}
		if (!TestTrue(TEXT("Create Slate capture directory"), IFileManager::Get().MakeDirectory(*CaptureDirectory, true))) return false;
		auto CaptureTask = MakeShared<FRETaskResult>();
		CaptureTask->State = ERETaskState::Completed;
		CaptureTask->Progress = 1;
		CaptureTask->Current = CaptureTask->Total = 20;
		CaptureTask->Message = NSLOCTEXT("RE2UE", "Completed", "Completed").ToString();
		for (int32 Index = 0; Index < 20; ++Index)
		{
			FREItemResult Item;
			Item.Key = FString::Printf(TEXT("environment/props/validation_fixture_%02d.mesh"), Index + 1);
			Item.Source = ERESourceState::Available;
			Item.Outcome = EREItemOutcome::Validated;
			Item.Check = Index < 3 ? ERECheckState::Warning : ERECheckState::Passed;
			if (Index < 3) Item.Issues.Add(Issue);
			CaptureTask->Items.Add(MoveTemp(Item));
		}
		auto CaptureWidget = SNew(SRETaskResults)
			.Header(FText::Format(NSLOCTEXT("RE2UE", "TaskHeader", "{0} · {1}"), FText::FromString(TEXT("DD2")), NSLOCTEXT("RE2UE", "Validate", "Validate")))
			.Validate(true)
			.OnGetTask_Lambda([CaptureTask]() -> const FRETaskResult& { return *CaptureTask; })
			.OnCancel(FSimpleDelegate::CreateLambda([] {}));
		auto Window = SNew(SWindow)
			.Title(NSLOCTEXT("RE2UE", "RE2UETaskResults", "RE2UE Task Results"))
			.SizingRule(ESizingRule::Autosized).SupportsMaximize(false).SupportsMinimize(false)
			.FocusWhenFirstShown(false).ActivationPolicy(EWindowActivationPolicy::Never)
			[
				SNew(SBox).WidthOverride(860)[CaptureWidget]
			];
		FSlateApplication::Get().AddWindow(Window);
		ADD_LATENT_AUTOMATION_COMMAND(FRETaskResultsCaptureCommand(this, Window, CaptureWidget->LogArea.ToSharedRef(), CaptureDirectory));
	}
	return true;
}
