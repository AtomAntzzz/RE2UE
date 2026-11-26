#include "Misc/AutomationTest.h"
#include "UI/SRETaskResults.h"
#include "UI/SREAssetBrowser.h"
#include "RE2UESubsystem.h"
#include "Editor.h"
#include "HAL/PlatformProcess.h"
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
	TSharedRef<SRETaskResults> Results;
	FString Directory;
	int32 Frames = 0;
	int32 Shot = 0;
	float CollapsedListHeight = 0.f;
	float ExpandedListHeight = 0.f;

public:
	FRETaskResultsCaptureCommand(FAutomationTestBase* InTest, TSharedRef<SWindow> InWindow,
		TSharedRef<SRETaskResults> InResults, const FString& InDirectory)
		: Test(InTest), Window(InWindow), Results(InResults), Directory(InDirectory)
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
		const TCHAR* Names[] = {TEXT("task-results-collapsed.png"), TEXT("task-results-last-open.png"),
			TEXT("task-results-last-closed.png"), TEXT("task-results-expanded.png"), TEXT("task-results-cancelled.png"),
			TEXT("task-results-small-window.png")};
		const FString Path = Directory / Names[Shot];
		if (!Test->TestTrue(TEXT("Write task results PNG"), FFileHelper::SaveArrayToFile(PNG, *Path))) return true;
		Test->AddInfo(FString::Printf(TEXT("Slate capture: %s (%d x %d)"), *Path, Size.X, Size.Y));
		const float ListHeight = Results->List->GetCachedGeometry().GetLocalSize().Y;
		const FGeometry& Panel = Results->GetCachedGeometry();
		const FGeometry& Button = Results->CancelButton->GetCachedGeometry();
		const float FooterGap = Panel.GetLocalSize().Y - Panel.AbsoluteToLocal(Button.GetAbsolutePositionAtCoordinates(FVector2D(0, 1))).Y;
		Test->AddInfo(FString::Printf(TEXT("%s: list height %.1f, footer bottom inset %.1f"), Names[Shot], ListHeight, FooterGap));
		Test->TestTrue(TEXT("Footer stays at the panel bottom padding"), FMath::IsNearlyEqual(FooterGap, 16.f, 1.f));
		if (Shot <= 2)
		{
			const auto Last = Results->List->WidgetFromItem(Results->Rows.Last());
			if (!Test->TestTrue(TEXT("Last row is present"), Last.IsValid())) return true;
			auto Area = StaticCastSharedPtr<SExpandableArea>(Last->GetContent());
			if (Shot == 0)
			{
				CollapsedListHeight = ListHeight;
				Area->SetExpanded(true);
			}
			else if (Shot == 1)
			{
				ExpandedListHeight = ListHeight;
				Test->TestTrue(TEXT("Last row expansion increases the list height"), ListHeight > CollapsedListHeight + 1.f);
				Area->SetExpanded(false);
			}
			else
			{
				Test->TestTrue(TEXT("Last row collapse releases its list space"), ListHeight < ExpandedListHeight - 1.f);
				Test->TestTrue(TEXT("Collapsed rows recover their original layout"), FMath::IsNearlyEqual(ListHeight, CollapsedListHeight, 1.f));
				const auto First = Results->List->WidgetFromItem(Results->Rows[0]);
				StaticCastSharedPtr<SExpandableArea>(First->GetContent())->SetExpanded(true);
			}
		}
		else if (Shot == 3)
		{
			Results->CancelButton->SimulateClick();
			Test->TestTrue(TEXT("Cancel button invokes bound request"), Results->GetTask.Execute().bCancelRequested);
			Test->TestFalse(TEXT("Clicked button is disabled"), Results->CancelButton->IsEnabled());
		}
		else if (Shot == 4)
		{
			Window->Resize(FVector2D(640, 240));
			Results->List->RequestScrollIntoView(Results->Rows.Last());
		}
		else
		{
			Test->TestTrue(TEXT("Overflowing list can scroll to the last row"), Results->List->GetScrollOffset() > 0.f);
			return true;
		}
		++Shot;
		Frames = 0;
		return false;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETaskResultsTest, "RE2UE.UI.TaskResults", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETaskResultsTest::RunTest(const FString&)
{
	auto Fixture = MakeShared<FRETaskResult>();
	auto& Task = *Fixture;
	Task.State = ERETaskState::Running;
	Task.Total = 4;
	Task.Current = 3;
	Task.Items.SetNum(4);
	Task.RequestPaths = {TEXT("character/ch001_00_10.mesh"), TEXT("motion/plc_basemove.motlist"),
		TEXT("character/ch031_00_70_B.mesh"), TEXT("scene/evc0406_chara.scn")};
	Task.Items[0].Outcome = EREItemOutcome::Validated;
	Task.ActiveItem = 0;
	Task.Stages.Add(0, {{NSLOCTEXT("RE2UE", "TaskStagePrepare", "Check source and dependencies"),1,1},
		{NSLOCTEXT("RE2UE", "TaskStageMaterials", "Prepare material instances"),3,8}});
	FREDependencyInfo Dependency;
	Dependency.Path = TEXT("character/body_alb.tex");
	Dependency.bAvailable = Dependency.bChecked = true;
	Task.Items[0].Dependencies.Add(Dependency);
	Task.Items[1].Outcome = EREItemOutcome::Imported;
	Task.Items[2].Outcome = EREItemOutcome::Imported;
	Task.Items[2].Check = ERECheckState::Warning;
	Task.Items[2].Issues.AddDefaulted_GetRef().Code = TEXT("KeptExisting");
	Task.Items[2].Issues.AddDefaulted_GetRef().Code = TEXT("ModelPartsContextChecked");
	Task.Items[2].Issues.AddDefaulted_GetRef().Message = TEXT("Missing optional material");
	auto Widget = SNew(SRETaskResults)
		.Header(FText::FromString(TEXT("ONI · /Game/Characters"))).Validate(false)
		.OnGetTask_Lambda([Fixture]() -> const FRETaskResult& { return *Fixture; })
		.OnCancel_Lambda([Fixture]
		{
			Fixture->bCancelRequested = true;
			Fixture->Items[3].Outcome = EREItemOutcome::Cancelled;
			Fixture->Message = NSLOCTEXT("RE2UE", "CancellingMainAssetsAlreadyBeingSavedWillFinishFirst", "Cancelling; main assets already being saved will finish first").ToString();
		});
	const auto CancelLabel = StaticCastSharedRef<STextBlock>(Widget->CancelButton->GetContent());
	TestEqual(TEXT("Task button uses the localized Cancel label"), CancelLabel->GetText().ToString(),
		NSLOCTEXT("RE2UE", "Cancel", "Cancel").ToString());
	TestEqual(TEXT("Only request rows"), Widget->Rows.Num(), 4);
	TestTrue(TEXT("Opening a running task expands its active item"), Widget->Expanded.Contains(Task.ActiveItem));
	TestTrue(TEXT("Prepared item remains pending import"), Widget->ProcessedText->GetText().ToString().Contains(TEXT("2 / 4")));
	TestTrue(TEXT("Warning visible on successful parent"), Widget->RowStatus(2).ToString().Contains(TEXT("1")));
	TestTrue(TEXT("Real substage count"), Widget->Details(0).ToString().Contains(TEXT("3 / 8")));
	TestTrue(TEXT("Dependency appears under owner"), Widget->Details(0).ToString().Contains(Dependency.Path));
	TestTrue(TEXT("Issue detail appears under owner"), Widget->Details(2).ToString().Contains(TEXT("Missing optional material")));
	TestTrue(TEXT("Remaining item can be cancelled"), Widget->CancelButton->IsEnabled());
	Task.bCancelRequested = true;
	Widget->Refresh(0, 0);
	TestFalse(TEXT("Cancel cannot be requested twice"), Widget->CancelButton->IsEnabled());
	Task.bCancelRequested = false;
	Task.Items[3].Outcome = EREItemOutcome::Cancelled;
	Widget->Refresh(0, 0);
	TestTrue(TEXT("Cancelled row is resolved without completing current item"), Widget->ProcessedText->GetText().ToString().Contains(TEXT("3 / 4")));
	auto Validate = SNew(SRETaskResults).Validate(true)
		.OnGetTask_Lambda([Fixture]() -> const FRETaskResult& { return *Fixture; });
	TestTrue(TEXT("Validated is final for verification"), Validate->ProcessedText->GetText().ToString().Contains(TEXT("4 / 4")));
	Task.Items[3].Outcome = EREItemOutcome::Pending;
	Widget->Refresh(0, 0);

	const FString CaptureDirectory = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_UI_CAPTURE_DIR"));
	if (!CaptureDirectory.IsEmpty())
	{
		if (!FApp::CanEverRender() || GUsingNullRHI)
		{
			AddInfo(TEXT("Native Slate captures require a graphics RHI; capture skipped under NullRHI."));
			return true;
		}
		if (!TestTrue(TEXT("Create Slate capture directory"), IFileManager::Get().MakeDirectory(*CaptureDirectory, true))) return false;
		auto Window = SNew(SWindow)
			.Title(NSLOCTEXT("RE2UE", "RE2UETaskResults", "RE2UE Task Results"))
			.ClientSize(FVector2D(720, 440)).SupportsMaximize(false).SupportsMinimize(false)
			.FocusWhenFirstShown(false).ActivationPolicy(EWindowActivationPolicy::Never)
			[
				Widget
			];
		Widget->Expanded.Reset();
		FSlateApplication::Get().AddWindow(Window);
		ADD_LATENT_AUTOMATION_COMMAND(FRETaskResultsCaptureCommand(this, Window, Widget, CaptureDirectory));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRERealTaskWindowTest, "RE2UE.UI.OnimushaTaskCapture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRERealTaskWindowTest::RunTest(const FString&)
{
	const FString Directory = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_UI_CAPTURE_DIR"));
	if (Directory.IsEmpty() || GUsingNullRHI)
	{
		AddInfo(TEXT("Real import screenshot requires RE2UE_UI_CAPTURE_DIR and a graphics RHI."));
		return true;
	}
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	const FString Game = TEXT("ONIMUSHA");
	const FString Path = TEXT("art/model/character/ch0/ch001_00/10/ch001_00_10.mesh");
	const FString Package = FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries/ONIMUSHA.reassetlib");
	auto Library = MakeShared<FREAssetLibrary>();
	FString Error;
	if (!TestTrue(TEXT("Load installed Onimusha library"), Library->Load(Package, Game, Error)))
	{
		AddError(Error);
		return false;
	}
	const auto* Entry = Library->Entries.FindByPredicate([&](const auto& Item){ return Item->Path.Equals(Path, ESearchCase::IgnoreCase); });
	if (!TestNotNull(TEXT("Find real head mesh in catalog"), Entry)) return false;
	Service->RegisterLibrary(Library);
	FREOperationRequest Request;
	Request.BindingId = Request.LibraryId = Game;
	Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/TaskWindow_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Request.AssetKeys.Add((*Entry)->Key);
	auto Browser = SNew(SREAssetBrowser);
	const FString Id = Service->StartImport(Request);
	Browser->ShowTask(Id, Request, false);
	auto Window = Browser->Windows.Last().Pin().ToSharedRef();
	const double Deadline = FPlatformTime::Seconds() + 180;
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FFunctionLatentCommand>([this, Service, Browser, Window, Id, Directory, Deadline, FirstTerminal = 0.]() mutable
	{
		const auto& Task = *Service->FindTask(Id);
		if (Task.State == ERETaskState::Preparing || Task.State == ERETaskState::Running)
		{
			if (FPlatformTime::Seconds() < Deadline) return false;
			Service->CancelTask(Id);
			AddError(TEXT("Timed out waiting for real Onimusha import"));
		}
		if (FirstTerminal == 0.)
		{
			FirstTerminal = FPlatformTime::Seconds();
			return false;
		}
		if (FPlatformTime::Seconds() - FirstTerminal < .5) return false;
		const bool bImported = Task.Items.Num() == 1 && Task.Items[0].Outcome == EREItemOutcome::Imported;
		TestTrue(TEXT("Real source imported through task service"), bImported);
		if (bImported)
		{
			AddInfo(Task.Items[0].MainAsset);
			const auto* Stages = Task.Stages.Find(0);
			TestTrue(TEXT("Real preparation, materials, mesh and package save reported"), Stages && Stages->Num() >= 4);
			if (Stages)
			{
				for (const auto& Stage : *Stages)
				{
					AddInfo(FString::Printf(TEXT("%s %d/%d"), *Stage.Label.ToString(), Stage.Done, Stage.Total));
					TestEqual(TEXT("Completed stage reached actual total"), Stage.Done, Stage.Total);
				}
			}
		}
		else
		{
			AddError(Task.Message);
			for (const auto& Item : Task.Items)
			{
				for (const auto& Issue : Item.Issues) AddInfo(Issue.Message);
			}
		}
		TArray<FColor> Pixels;
		FIntVector Size;
		if (TestTrue(TEXT("Capture actual browser task window"), FSlateApplication::Get().TakeScreenshot(Window, Pixels, Size)))
		{
			TArray64<uint8> PNG;
			FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, PNG);
			TestTrue(TEXT("Write actual task window PNG"), FFileHelper::SaveArrayToFile(PNG, *(Directory / TEXT("task-results-onimusha.png"))));
		}
		Window->RequestDestroyWindow();
		return true;
	}));
	return true;
}
