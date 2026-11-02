#include "UI/SRELibraryCreator.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Library/RELibraryIO.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryCreatorStateTest, "RE2UE.UI.LibraryCreatorState", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryCreatorStateTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Creator") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*Root, true);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	int32 CreatedCount = 0;
	FString CreatedPath;
	auto Creator = SNew(SRELibraryCreator)
	                   .DestinationDirectory(Root)
	                   .OnCreated_Lambda([&](const FString& Path)
	{
		++CreatedCount;
		CreatedPath = Path;
	});
	Creator->Request.Name = TEXT("UI sample");
	Creator->Request.Game = TEXT("TEST");
	Creator->Request.Source = ERELibraryCreationSource::ListFile;
	Creator->Request.SourcePath = Root / TEXT("source.list");
	TestTrue(TEXT("Write source"), FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.240423143\nnatives/stm/b.chain.53\n"), *Creator->Request.SourcePath));
	Creator->StartPreview();
	Creator->Future.Wait();
	Creator->Tick(FGeometry(), 0, 0);
	if (!TestTrue(TEXT("Async preview becomes available"), Creator->bHasPreview))
	{
		AddError(Creator->Status.ToString());
		return false;
	}
	TestEqual(TEXT("Preview displays browsable rows"), Creator->VisibleEntries.Num(), 2);
	TestFalse(TEXT("List source cannot generate local thumbnails"), Creator->CanGenerateThumbnails());
	Creator->Search = TEXT("b.chain");
	Creator->RefreshEntries();
	TestEqual(TEXT("Preview path search"), Creator->VisibleEntries.Num(), 1);
	Creator->StartCreation();
	Creator->Future.Wait();
	Creator->Tick(FGeometry(), 0, 0);
	TestEqual(TEXT("Successful package delivered once"), CreatedCount, 1);
	FREAssetLibrary Loaded;
	FString Error;
	TestTrue(TEXT("UI callback points to a loadable package"), Loaded.Load(CreatedPath, TEXT("TEST"), Error));
	TArray<uint8> Before, After;
	FFileHelper::LoadFileToArray(Before, *CreatedPath);
	Creator->StartCreation();
	TestFalse(TEXT("Repeated creation refuses an existing package"), Creator->IsBusy());
	FFileHelper::LoadFileToArray(After, *CreatedPath);
	TestTrue(TEXT("Existing package is unchanged"), Before == After);
	TestEqual(TEXT("Existing package does not trigger callback"), CreatedCount, 1);
	Creator->Request.Name = TEXT("Updated");
	Creator->InvalidatePreview();
	TestFalse(TEXT("Editing invalidates the successful preview"), Creator->bHasPreview);
	TestTrue(TEXT("Stale rows are removed"), Creator->VisibleEntries.IsEmpty());
	Creator->StartPreview();
	Creator->Cancel();
	Creator->Future.Wait();
	Creator->Tick(FGeometry(), 0, 0);
	TestFalse(TEXT("Cancelled preview cannot enable creation"), Creator->bHasPreview);
	TestFalse(TEXT("Cancelled preview returns to idle"), Creator->IsBusy());

	TSharedPtr<FRELibraryWork, ESPMode::ThreadSafe> ClosingWork;
	TFuture<SRELibraryCreator::FResult> ClosingFuture;
	{
		auto ClosingCreator = SNew(SRELibraryCreator).DestinationDirectory(Root);
		ClosingCreator->Request = Creator->Request;
		ClosingCreator->StartPreview();
		ClosingWork = ClosingCreator->Work;
		ClosingFuture = MoveTemp(ClosingCreator->Future);
	}
	TestTrue(TEXT("Destroying the widget cancels its detached worker"), ClosingWork->bCancel.Load());
	ClosingFuture.Wait();
	auto WorkerFinished = MakeShared<TAtomic<bool>, ESPMode::ThreadSafe>(false);
	{
		auto ClosingCreator = SNew(SRELibraryCreator).DestinationDirectory(Root);
		ClosingCreator->Work = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
		ClosingCreator->Future = Async(EAsyncExecution::ThreadPool, [Job = ClosingCreator->Work, WorkerFinished]
		{
			while (!Job->bCancel.Load())
			{
				FPlatformProcess::SleepNoStats(0.001f);
			}
			WorkerFinished->Store(true);
			return SRELibraryCreator::FResult();
		});
	}
	TestTrue(TEXT("Destroying the widget waits until its worker finishes"), WorkerFinished->Load());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FRELibraryCreatorRenderTest, "RE2UE.UI.LibraryCreatorModelThumbnails", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FRELibraryCreatorRenderTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/CreatorRender") / FGuid::NewGuid().ToString();
	IFileManager::Get().MakeDirectory(*(Root / TEXT("natives/stm")), true);
	IFileManager::Get().MakeDirectory(*(Root / TEXT("thumbnails")), true);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT")) / TEXT("natives/stm/environment/props/sm8x/sm82/sm82_025/sm82_025_00.mesh.240423143");
	if (!TestEqual(TEXT("Copy real DD2 mesh"), IFileManager::Get().Copy(*(Root / TEXT("natives/stm/model.mesh.240423143")), *Source), COPY_OK))
	{
		return false;
	}
	TestTrue(TEXT("Write unsupported mesh fixture"), FFileHelper::SaveStringToFile(TEXT("unsupported mesh"), *(Root / TEXT("natives/stm/unsupported.mesh.240423143"))));
	auto Creator = SNew(SRELibraryCreator).DestinationDirectory(Root);
	Creator->Request.Name = TEXT("Rendered");
	Creator->Request.Game = TEXT("DD2");
	Creator->Request.SourcePath = Root;
	Creator->Request.ThumbnailDirectory = Root / TEXT("thumbnails");
	Creator->StartPreview();
	Creator->Future.Wait();
	Creator->Tick(FGeometry(), 0, 0);
	if (!TestTrue(TEXT("Single-platform local preview allows rendering"), Creator->CanGenerateThumbnails()))
	{
		AddError(Creator->Status.ToString());
		return false;
	}
	Creator->bGenerateThumbnails = true;
	Creator->StartCreation();
	while (Creator->IsBusy())
	{
		Creator->Future.Wait();
		Creator->Tick(FGeometry(), 0, 0);
	}
	TestEqual(TEXT("Supported model generated"), Creator->GeneratedThumbnails, 1);
	TestEqual(TEXT("Unsupported model is reported"), Creator->ThumbnailErrors.Num(), 1);
	FREAssetLibrary Loaded;
	FString Error;
	if (!TestTrue(TEXT("Package remains usable with an unsupported model"), Loaded.Load(Creator->PackagePath, TEXT("DD2"), Error)))
	{
		AddError(Creator->Status.ToString());
		return false;
	}
	const TSharedPtr<FREAssetEntry>* Model = Loaded.Entries.FindByPredicate([](const TSharedPtr<FREAssetEntry>& Entry) { return Entry->Path == TEXT("model.mesh"); });
	TArray<uint8> Bytes;
	if (!TestNotNull(TEXT("Rendered model remains indexed"), Model) ||
	    !TestTrue(TEXT("Rendered JP2 is packed under the standard name"), RE2UE::ReadArchiveFile(Creator->PackagePath, Loaded.ThumbnailMember(**Model), Bytes, Error)))
	{
		return false;
	}
	FImage Image;
	if (!TestTrue(TEXT("Rendered thumbnail decodes"), RE2UE::DecodeThumbnail(Bytes, Image, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Rendered width"), Image.SizeX, 256);
	TestEqual(TEXT("Rendered height"), Image.SizeY, 256);
	const FColor* Colors = reinterpret_cast<const FColor*>(Image.RawData.GetData());
	bool bHasImageDetail = false;
	for (int32 Index = 1; Index < Image.SizeX * Image.SizeY; ++Index)
	{
		if (Colors[Index] != Colors[0])
		{
			bHasImageDetail = true;
			break;
		}
	}
	TestTrue(TEXT("Thumbnail contains rendered detail rather than a flat clear color"), bHasImageDetail);
	return true;
}
