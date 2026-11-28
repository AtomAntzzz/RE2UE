#include "Operations/REValidationCache.h"
#include "Misc/AutomationTest.h"
#include "UI/SREAssetBrowser.h"
#include "UI/SREAssetToolTip.h"
#include "RE2UESubsystem.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Editor.h"
#include "Engine/StaticMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "ImageUtils.h"
#include "JsonObjectConverter.h"
#include "Layout/ArrangedChildren.h"
#include "Misc/App.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RHIGlobals.h"
#include "Styling/AppStyle.h"
#include "UObject/GarbageCollection.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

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

namespace
{
class FREAssetToolTipCaptureCommand : public IAutomationLatentCommand
{
	FAutomationTestBase* Test;
	TSharedRef<SWindow> Window;
	FString OutputPath;
	TFunction<void()> Cleanup;
	int32 Frames = 0;

public:
	FREAssetToolTipCaptureCommand(FAutomationTestBase* InTest, TSharedRef<SWindow> InWindow,
		FString InOutputPath, TFunction<void()> InCleanup)
		: Test(InTest), Window(InWindow), OutputPath(MoveTemp(InOutputPath)), Cleanup(MoveTemp(InCleanup))
	{
	}

	virtual ~FREAssetToolTipCaptureCommand() override
	{
		Window->RequestDestroyWindow();
		if (Cleanup)
		{
			Cleanup();
		}
	}

	virtual bool Update() override
	{
		if (++Frames < 4)
		{
			return false;
		}
		TArray<FColor> Pixels;
		FIntVector Size;
		if (!Test->TestTrue(TEXT("Capture asset tooltip pixels"), FSlateApplication::Get().TakeScreenshot(Window, Pixels, Size)))
		{
			return true;
		}
		TArray64<uint8> PNG;
		FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, PNG);
		if (Test->TestTrue(TEXT("Write asset tooltip PNG"), FFileHelper::SaveArrayToFile(PNG, *OutputPath)))
		{
			Test->AddInfo(FString::Printf(TEXT("ToolTip capture: %s (%d x %d)"), *OutputPath, Size.X, Size.Y));
		}
		return true;
	}
};

void InspectToolTipRow(const TSharedRef<SWidget>& Widget, const FGeometry& Geometry, const FString& TargetText,
	bool& bFoundText, FVector2D& OutTextSize, bool& bFoundIcon, FVector2D& OutIconSize)
{
	if (Widget->GetType() == TEXT("SHorizontalBox"))
	{
		FArrangedChildren RowChildren(EVisibility::Visible);
		Widget->ArrangeChildren(Geometry, RowChildren);
		bool bMatchesRow = false;
		FVector2D TextSize = FVector2D::ZeroVector;
		for (int32 Index = 0; Index < RowChildren.Num(); ++Index)
		{
			const TSharedRef<SWidget>& Child = RowChildren[Index].Widget;
			if (Child->GetType() == TEXT("STextBlock"))
			{
				const FString Text = StaticCastSharedRef<STextBlock>(Child)->GetText().ToString();
				if (Text.Contains(TargetText))
				{
					bMatchesRow = true;
					TextSize = RowChildren[Index].Geometry.GetLocalSize();
					break;
				}
			}
		}
		if (bMatchesRow)
		{
			bFoundText = true;
			OutTextSize = TextSize;
			auto FindImage = [&](auto& Self, const TSharedRef<SWidget>& Node, const FGeometry& NodeGeometry) -> void
			{
				if (bFoundIcon)
				{
					return;
				}
				if (Node->GetType() == TEXT("SImage"))
				{
					bFoundIcon = true;
					OutIconSize = NodeGeometry.GetLocalSize();
					return;
				}
				FArrangedChildren SubChildren(EVisibility::Visible);
				Node->ArrangeChildren(NodeGeometry, SubChildren);
				for (int32 SubIndex = 0; SubIndex < SubChildren.Num(); ++SubIndex)
				{
					Self(Self, SubChildren[SubIndex].Widget, SubChildren[SubIndex].Geometry);
				}
			};
			for (int32 Index = 0; Index < RowChildren.Num(); ++Index)
			{
				FindImage(FindImage, RowChildren[Index].Widget, RowChildren[Index].Geometry);
			}
			return;
		}
	}
	FArrangedChildren Arranged(EVisibility::Visible);
	Widget->ArrangeChildren(Geometry, Arranged);
	for (int32 Index = 0; Index < Arranged.Num(); ++Index)
	{
		InspectToolTipRow(Arranged[Index].Widget, Arranged[Index].Geometry, TargetText, bFoundText, OutTextSize, bFoundIcon, OutIconSize);
	}
}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREAssetToolTipLayoutTest, "RE2UE.UI.AssetToolTipLayout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREAssetToolTipLayoutTest::RunTest(const FString&)
{
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("ToolTipFixture_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Library->Game = TEXT("DD2");
	Library->Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	auto Entry = MakeShared<FREAssetEntry>();
	Entry->Key = Library->Id + TEXT("_mesh");
	Entry->Path = TEXT("natives/stm/character/ch00/ch00_000/ch00_000_00.mesh");
	Entry->DisplayName = TEXT("Hero Armor Set");
	Entry->DisplayNameZhHans = TEXT("主角铠甲套装");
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

	const FString Mappings = FPaths::ProjectSavedDir() / TEXT("RE2UE/Mappings.ini");
	const TArray<FString> Targets = {
		TEXT("/Game/RE2UEAcceptance/") + Binding.Id + TEXT("_A"),
		TEXT("/Game/RE2UEAcceptance/") + Binding.Id + TEXT("_B"),
		TEXT("/Game/RE2UEAcceptance/") + Binding.Id + TEXT("_C"),
	};
	GConfig->SetArray(*Entry->Key, TEXT("Targets"), Targets, Mappings);
	for (const FString& Target : Targets)
	{
		GConfig->SetString(*Target, TEXT("ExpectedClass"), *UStaticMesh::StaticClass()->GetClassPathName().ToString(), Mappings);
		GConfig->SetBool(*Target, TEXT("NeedsRecheck"), true, Mappings);
	}

	auto Browser = SNew(SREAssetBrowser);
	if (Browser->Loading.IsValid())
	{
		Browser->Loading.Wait();
		Browser->Tick(FGeometry(), 0, 0);
	}
	Browser->Library = Library;
	Browser->BindingId = Binding.Id;

	const FString CollectionsFile = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests") / (Library->Id + TEXT("_Collections.json"));
	Browser->Collections.Load(CollectionsFile);
	const FString LongCollectionA = TEXT("CharacterArmorLookDevVerificationCollectionAlpha_01_MainBodyAndEquipment");
	const FString LongCollectionB = TEXT("CharacterArmorLookDevVerificationCollectionBeta_02_MaterialAndShaderPass");
	const FString LongCollectionC = TEXT("CharacterArmorLookDevVerificationCollectionGamma_03_MultiLineTooltipCheck");
	Browser->Collections.Create(Library->Id, LongCollectionA, {Entry->Key}, Error);
	Browser->Collections.Create(Library->Id, LongCollectionB, {Entry->Key}, Error);
	Browser->Collections.Create(Library->Id, LongCollectionC, {Entry->Key}, Error);

	auto Cleanup = [Browser, Service, Binding, Key = Entry->Key, Mappings, Targets, CollectionsFile]()
	{
		Browser->Shutdown();
		Service->InvalidateLibrary(Binding.LibraryId);
		GConfig->EmptySection(*Key, Mappings);
		for (const FString& Target : Targets)
		{
			GConfig->EmptySection(*Target, Mappings);
		}
		for (const FString& Config : {FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Bindings.ini"), FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini")})
		{
			GConfig->EmptySection(*Binding.Id, Config);
			if (FConfigFile* File = GConfig->FindConfigFile(Config))
			{
				File->Write(Config);
			}
		}
		IFileManager::Get().Delete(*CollectionsFile, false, true, true);
	};

	const auto Presentation = Browser->EntryPresentation(Entry->Key);
	if (Browser->History.IsEmpty())
	{
		Browser->History.Add({FString(), {}});
		Browser->HistoryIndex = 0;
	}
	Browser->Status = TEXT("Transient footer message");
	Browser->Library->Directories.Add(TEXT("Characters"));
	Browser->Navigate(TEXT("Characters"));
	TestTrue(TEXT("Navigating clears stale transient footer status"), Browser->Status.IsEmpty());
	Browser->Status = TEXT("Stale history message");
	Browser->MoveHistory(-1);
	TestTrue(TEXT("Moving history clears stale transient footer status"), Browser->Status.IsEmpty());
	Browser->Status = TEXT("Stale collection message");
	Browser->SelectCollection(Browser->Collections.Find(Library->Id, LongCollectionA), ESelectInfo::OnMouseClick);
	TestTrue(TEXT("Selecting a collection clears stale transient footer status"), Browser->Status.IsEmpty());
	auto ToolTip = SNew(SREAssetToolTip).Browser(Browser).Key(Entry->Key);
	ToolTip->OnOpening();
	ToolTip->SlatePrepass(1.f);
	const FVector2D Desired = ToolTip->GetDesiredSize();
	const FGeometry RootGeometry = FGeometry::MakeRoot(Desired, FSlateLayoutTransform());

	bool bFoundStatusText = false, bFoundStatusIcon = false;
	FVector2D StatusTextSize = FVector2D::ZeroVector, StatusIconSize = FVector2D::ZeroVector;
	InspectToolTipRow(ToolTip, RootGeometry, Presentation.Text, bFoundStatusText, StatusTextSize, bFoundStatusIcon, StatusIconSize);
	TestTrue(TEXT("Status text row found in tooltip"), bFoundStatusText);
	TestTrue(TEXT("Status icon found in tooltip"), bFoundStatusIcon);
	TestTrue(TEXT("Status description spans more than two lines"), StatusTextSize.Y > 36.f);
	TestTrue(FString::Printf(TEXT("Status icon width stays 16 (actual %.1f)"), StatusIconSize.X), FMath::IsNearlyEqual(StatusIconSize.X, 16.f, 0.5f));
	TestTrue(FString::Printf(TEXT("Status icon height stays 16 without vertical stretching (actual %.1f)"), StatusIconSize.Y), FMath::IsNearlyEqual(StatusIconSize.Y, 16.f, 0.5f));

	bool bFoundCollectionText = false, bFoundCollectionIcon = false;
	FVector2D CollectionTextSize = FVector2D::ZeroVector, CollectionIconSize = FVector2D::ZeroVector;
	InspectToolTipRow(ToolTip, RootGeometry, LongCollectionA, bFoundCollectionText, CollectionTextSize, bFoundCollectionIcon, CollectionIconSize);
	TestTrue(TEXT("Collections row found in tooltip"), bFoundCollectionText);
	TestTrue(TEXT("Collections icon found in tooltip"), bFoundCollectionIcon);
	TestTrue(TEXT("Collections text wraps onto multiple lines"), CollectionTextSize.Y > 24.f);
	TestTrue(FString::Printf(TEXT("Collections icon width stays 16 (actual %.1f)"), CollectionIconSize.X), FMath::IsNearlyEqual(CollectionIconSize.X, 16.f, 0.5f));
	TestTrue(FString::Printf(TEXT("Collections icon height stays 16 without vertical stretching (actual %.1f)"), CollectionIconSize.Y), FMath::IsNearlyEqual(CollectionIconSize.Y, 16.f, 0.5f));

	const FString CaptureDirectory = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_UI_CAPTURE_DIR"));
	if (!CaptureDirectory.IsEmpty())
	{
		if (!FApp::CanEverRender() || GUsingNullRHI)
		{
			AddInfo(TEXT("Native Slate captures require a graphics RHI; capture skipped under NullRHI."));
			Cleanup();
			return true;
		}
		if (!TestTrue(TEXT("Create Slate capture directory"), IFileManager::Get().MakeDirectory(*CaptureDirectory, true)))
		{
			Cleanup();
			return false;
		}
		const FVector2D WindowSize(FMath::CeilToFloat(Desired.X) + 32.f, FMath::CeilToFloat(Desired.Y) + 32.f);
		auto Window = SNew(SWindow)
			.Title(FText::FromString(TEXT("SREAssetToolTip — Multi-Line Status Icon Check")))
			.ClientSize(WindowSize)
			.SupportsMaximize(false)
			.SupportsMinimize(false)
			.FocusWhenFirstShown(false)
			.ActivationPolicy(EWindowActivationPolicy::Never)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush(TEXT("Brushes.Panel")))
				.Padding(16.f)
				[
					ToolTip
				]
			];
		FSlateApplication::Get().AddWindow(Window);
		ADD_LATENT_AUTOMATION_COMMAND(FREAssetToolTipCaptureCommand(this, Window, CaptureDirectory / TEXT("asset-tooltip-multiline.png"), MoveTemp(Cleanup)));
		return true;
	}

	Cleanup();
	return true;
}
