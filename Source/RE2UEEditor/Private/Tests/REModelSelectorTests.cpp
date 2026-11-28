#include "UI/ImportOptions/REImportDialogModel.h"
#include "UI/ImportOptions/REModelImportSelectors.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformMisc.h"
#include "Misc/ScopeExit.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SCheckBox.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Text/STextBlock.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMeshMaterialModeTest, "RE2UE.ImportOptions.MaterialMode", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMeshMaterialModeTest::RunTest(const FString&)
{
	FREMeshImportSettings Settings;
	TestTrue(TEXT("Default imports material instances"), Settings.GetMaterialMode() == EREMeshMaterialMode::Import);
	Settings.bReuseExistingMaterialsOnly = true;
	TestTrue(TEXT("An existing caller enabling both flags still imports materials"), Settings.GetMaterialMode() == EREMeshMaterialMode::Import);
	Settings.SetMaterialMode(EREMeshMaterialMode::BindExisting);
	TestTrue(TEXT("Bind existing uses the established flags"), !Settings.bImportMaterials && Settings.bReuseExistingMaterialsOnly);
	Settings.SetMaterialMode(EREMeshMaterialMode::None);
	TestTrue(TEXT("No materials disables both paths"), !Settings.bImportMaterials && !Settings.bReuseExistingMaterialsOnly);
	Settings.SetMaterialMode(EREMeshMaterialMode::Import);
	TestTrue(TEXT("Import resets the previous bind-only preference"), Settings.bImportMaterials && !Settings.bReuseExistingMaterialsOnly);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMdfSelectionCountTest, "RE2UE.ImportOptions.MdfSelectionCount", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMdfSelectionCountTest::RunTest(const FString&)
{
	const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT")) /
	    TEXT("natives/stm/environment/props/sm5x/sm50/sm50_001/sm50_001_01.mdf2.51");
	TStrongObjectPtr<UREImportDialogModel> Model(NewObject<UREImportDialogModel>());
	Model->Request.MaterialOptions.ExcludedSlots = {TEXT("sm00_975_A_mat")};
	const auto Picker = RE2UE::MakeMaterialSlotPicker(Path, Model.Get());
	const auto Window = SNew(SWindow).ClientSize(FVector2D(440, 120))[Picker];
	FSlateApplication::Get().AddWindow(Window);

	struct FWaitForRecords : IAutomationLatentCommand
	{
		FAutomationTestBase& Test;
		TStrongObjectPtr<UREImportDialogModel> Model;
		TSharedRef<SWidget> Picker;
		TSharedRef<SWindow> Window;
		double Deadline = FPlatformTime::Seconds() + 10;

		FWaitForRecords(FAutomationTestBase& InTest, UREImportDialogModel* InModel, TSharedRef<SWidget> InPicker, TSharedRef<SWindow> InWindow)
		    : Test(InTest), Model(InModel), Picker(InPicker), Window(InWindow) {}

		bool Update() override
		{
			auto FindByType = [](TSharedRef<SWidget> Root, FName Type)
			{
				TArray<TSharedRef<SWidget>> Queue = {Root}, Found;
				for (int32 I = 0; I < Queue.Num(); ++I)
				{
					if (Queue[I]->GetType() == Type) Found.Add(Queue[I]);
					FChildren* Children = Queue[I]->GetChildren();
					for (int32 J = 0; J < Children->Num(); ++J) Queue.Add(Children->GetChildAt(J));
				}
				return Found;
			};
			const auto Labels = FindByType(Picker, TEXT("STextBlock"));
			auto* Summary = Labels.FindByPredicate([](const TSharedRef<SWidget>& W) { return W->GetTag() == TEXT("RE2UE.MaterialRecordSummary"); });
			if (!Summary)
			{
				Test.AddError(TEXT("Closed picker has no selected-count label"));
				Window->RequestDestroyWindow();
				return true;
			}
			const auto Label = StaticCastSharedRef<STextBlock>(*Summary);
			Picker->Tick(FGeometry(), FPlatformTime::Seconds(), 0);
			if (Label->GetText().EqualTo(NSLOCTEXT("RE2UE", "MdfReadingRecords", "Reading material records…")) && FPlatformTime::Seconds() < Deadline) return false;
			ON_SCOPE_EXIT { Window->RequestDestroyWindow(); };
			const auto Count = [](int32 N) { return FText::Format(NSLOCTEXT("RE2UE", "MdfSelectedRecords", "{0} of {1} material records selected"), FText::AsNumber(N), FText::AsNumber(2)); };
			if (!Test.TestEqual(TEXT("Source has two records, one selected"), Label->GetText().ToString(), Count(1).ToString())) return true;
			const auto Buttons = FindByType(Picker, TEXT("SComboButton"));
			if (!Test.TestEqual(TEXT("One material record menu"), Buttons.Num(), 1)) return true;
			const auto Combo = StaticCastSharedRef<SComboButton>(Buttons[0]);
			Combo->SetIsOpen(true, false);
			auto Popup = Combo->GetMenuWindow();
			if (!Test.TestTrue(TEXT("Open material records"), Popup.IsValid())) return true;
			const auto Rows = FindByType(Popup.ToSharedRef(), TEXT("SCheckBox"));
			if (!Test.TestEqual(TEXT("Two real checkbox rows"), Rows.Num(), 2)) return true;
			auto First = StaticCastSharedRef<SCheckBox>(Rows[0]);
			Test.TestEqual(TEXT("First authored slot starts unchecked"), First->GetCheckedState(), ECheckBoxState::Unchecked);
			First->ToggleCheckedState();
			Test.TestTrue(TEXT("Click updates exclusions"), Model->Request.MaterialOptions.ExcludedSlots.IsEmpty());
			Test.TestEqual(TEXT("Closed-button summary updates after selection"), Label->GetText().ToString(), Count(2).ToString());
			Combo->SetIsOpen(false);

			Combo->SetIsOpen(true, false);
			Popup = Combo->GetMenuWindow();
			if (!Test.TestTrue(TEXT("Reopen material records"), Popup.IsValid())) return true;
			const auto ReopenedRows = FindByType(Popup.ToSharedRef(), TEXT("SCheckBox"));
			if (!Test.TestEqual(TEXT("Reopened rows"), ReopenedRows.Num(), 2)) return true;
			auto Second = StaticCastSharedRef<SCheckBox>(ReopenedRows[1]);
			// Replace the settings while delegates from the reopened popup are still live.
			Model->Request.MaterialOptions = FREMaterialImportSettings();
			Second->ToggleCheckedState();
			Test.TestTrue(TEXT("Reopened row updates current settings"), Model->Request.MaterialOptions.ExcludedSlots.Contains(TEXT("tx_024")));
			Combo->SetIsOpen(false);
			Model->Request.MaterialOptions = FREMaterialImportSettings();
			Picker->Tick(FGeometry(), FPlatformTime::Seconds(), 0);
			Test.TestEqual(TEXT("Reset refreshes the count without reloading"), Label->GetText().ToString(), Count(2).ToString());
			auto* Released = Model.Get();
			Model.Reset();
			Released->MarkAsGarbage();
			Second->ToggleCheckedState();
			Second->UpdateAllAttributes();
			Test.TestFalse(TEXT("Expired owner disables stale rows"), Second->IsEnabled());
			return true;
		}
	};
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FWaitForRecords>(*this, Model.Get(), Picker, Window));
	return true;
}
