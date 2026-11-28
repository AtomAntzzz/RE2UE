#include "UI/SRELibraryCreator.h"
#include "Async/Async.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Library/RELibraryIO.h"
#include "Library/RELibraryThumbnailWriter.h"
#include "Library/RELibraryWorkspace.h"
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
	TestTrue(TEXT("Creation starts from a RETool list"), Creator->Request.Source == ERELibraryCreationSource::ListFile);
	for (const FString Game : {TEXT("ONIMUSHA"), TEXT("MHWILDS"), TEXT("PRAGMATA"), TEXT("ONI2")})
	{
		const auto* Option = Creator->GameOptions.FindByPredicate([&](const auto& Item) { return Item->Id == Game; });
		TestNotNull(*FString::Printf(TEXT("Creator offers the supported game identity %s"), *Game), Option);
	}
	TestFalse(TEXT("New Pragmata libraries do not use the unsupported legacy PRAG identity"),
	    Creator->GameOptions.ContainsByPredicate([](const auto& Item) { return Item->Id == TEXT("PRAG"); }));
	auto MaintenanceSource = MakeShared<FREAssetLibrary>();
	MaintenanceSource->Game = TEXT("TEST");
	MaintenanceSource->Id = TEXT("TEST");
	MaintenanceSource->FileTypeWhiteList = {TEXT("mesh")};
	FString MaintenanceError;
	TestTrue(TEXT("Parse maintenance catalog"),
	    MaintenanceSource->ParseCatalog(
	        TEXT("File Path\tDisplay Name\tCategory (Forward Slash Separated)\tTags (Comma Separated)\tPlatform Extension\tLanguage Extension\nmodel.mesh\tEdited model\t\t\t\t\n"), MaintenanceError));
	auto Maintenance = SNew(SRELibraryCreator).MaintenanceLibrary(MaintenanceSource).MeshSourceRoot(Root).NativePlatform(TEXT("stm")).ThumbnailDirectory(Root / TEXT("thumbnails"));
	TestTrue(TEXT("Maintenance opens existing catalog without source rescan"), Maintenance->bHasPreview);
	TestEqual(TEXT("Maintenance retains edited catalog rows"), Maintenance->VisibleEntries.Num(), 1);
	TestTrue(TEXT("Maintenance uses extracted source for thumbnails"), Maintenance->Request.Source == ERELibraryCreationSource::NativesDirectory);
	IFileManager::Get().MakeDirectory(*(Root / TEXT("natives/stm")), true);
	auto UnboundMaintenance = SNew(SRELibraryCreator).MaintenanceLibrary(MaintenanceSource).MeshSourceRoot(Root).ThumbnailDirectory(Root / TEXT("unbound-thumbnails"));
	TestEqual(TEXT("Maintenance derives sole native platform without source binding"), UnboundMaintenance->NativePlatform, FString(TEXT("stm")));
	IFileManager::Get().MakeDirectory(*(Root / TEXT("natives/x64")), true);
	auto MultiplePlatforms = SNew(SRELibraryCreator).MaintenanceLibrary(MaintenanceSource).MeshSourceRoot(Root).ThumbnailDirectory(Root / TEXT("multi-thumbnails"));
	TestTrue(TEXT("Several platforms require a selection instead of guessing"), MultiplePlatforms->NativePlatform.IsEmpty());
	TestEqual(TEXT("Both native platforms are offered"), MultiplePlatforms->NativePlatformOptions.Num(), 2);
	const FString Incoming = Root / TEXT("incoming");
	IFileManager::Get().MakeDirectory(*Incoming, true);
	FImage ImportImage(64, 64, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	FMemory::Memset(ImportImage.RawData.GetData(), 128, ImportImage.RawData.Num());
	TArray<uint8> Encoded;
	if (!TestTrue(TEXT("Encode import fixture"), RE2UE::EncodeLibraryThumbnail(ImportImage, Encoded, MaintenanceError)))
	{
		return false;
	}
	const FString ThumbnailName = FPaths::GetCleanFilename(MaintenanceSource->ThumbnailMember(*MaintenanceSource->Entries[0]));
	FFileHelper::SaveArrayToFile(Encoded, *(Incoming / ThumbnailName));
	int32 ThumbnailUpdates = 0;
	Maintenance->ThumbnailsUpdated = FSimpleDelegate::CreateLambda([&] { ++ThumbnailUpdates; });
	Maintenance->StartThumbnailImport(Incoming);
	Maintenance->Future.Wait();
	Maintenance->Tick(FGeometry(), 0, 0);
	TArray<uint8> Imported;
	TestTrue(TEXT("Standalone import writes workspace thumbnail"), FFileHelper::LoadFileToArray(Imported, *(Root / TEXT("thumbnails") / ThumbnailName)));
	TestTrue(TEXT("Standalone import preserves JP2 bytes"), Imported == Encoded);
	TestEqual(TEXT("Standalone import requests browser refresh"), ThumbnailUpdates, 1);
	TestTrue(TEXT("Standalone import does not create a library package"), Maintenance->PackagePath.IsEmpty());
	FFileHelper::SaveStringToFile(TEXT("invalid replacement"), *(Incoming / ThumbnailName));
	Maintenance->StartThumbnailImport(Incoming);
	Maintenance->Future.Wait();
	Maintenance->Tick(FGeometry(), 0, 0);
	FFileHelper::LoadFileToArray(Imported, *(Root / TEXT("thumbnails") / ThumbnailName));
	TestTrue(TEXT("Existing thumbnail remains unchanged"), Imported == Encoded);
	IFileManager::Get().Delete(*(Root / TEXT("thumbnails") / ThumbnailName));
	Maintenance->StartThumbnailImport(Incoming);
	Maintenance->Future.Wait();
	Maintenance->Tick(FGeometry(), 0, 0);
	TestEqual(TEXT("Invalid imported thumbnail is reported"), Maintenance->SourceWarnings.Num(), 1);
	TestFalse(TEXT("Invalid imported thumbnail leaves no output"), IFileManager::Get().FileExists(*(Root / TEXT("thumbnails") / ThumbnailName)));
	Creator->Request.Name = TEXT("UI sample");
	Creator->Request.Game = TEXT("TEST");
	Creator->Request.Source = ERELibraryCreationSource::ListFile;
	Creator->Request.SourcePath = Root / TEXT("source.list");
	TestTrue(TEXT("Write source"), FFileHelper::SaveStringToFile(TEXT("natives/stm/a.mesh.240423143\nnatives/stm/b.mov.53\n"), *Creator->Request.SourcePath));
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
	Creator->Search = TEXT("b.mov");
	Creator->RefreshEntries();
	TestEqual(TEXT("Preview path search"), Creator->VisibleEntries.Num(), 1);
	Creator->StartCreation();
	Creator->Future.Wait();
	Creator->Tick(FGeometry(), 0, 0);
	TestEqual(TEXT("Successful package delivered once"), CreatedCount, 1);
	FREAssetLibrary Loaded;
	FString Error;
	TestTrue(TEXT("UI callback points to a loadable package"), Loaded.Load(CreatedPath, TEXT("TEST"), Error));
	FRELibraryWorkspace CreatedWorkspace;
	TestTrue(TEXT("Open new editable library"), CreatedWorkspace.Open(Loaded, Error));
	TestTrue(TEXT("Creation initializes editable catalog beside package"), IFileManager::Get().FileExists(*CreatedWorkspace.CatalogPath()));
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
		ClosingCreator->Future = Async(EAsyncExecution::ThreadPool,
		    [Job = ClosingCreator->Work, WorkerFinished]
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRELibraryCreatorMeshReadTest, "RE2UE.UI.LibraryCreatorThumbnailMeshRead", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRELibraryCreatorMeshReadTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PRAGMATA_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Actual PRAG source root is configured"), Root.IsEmpty())) return false;
	struct FSample { const TCHAR* Path; const TCHAR* Type; const TCHAR* Version; const ANSICHAR* Magic; };
	const FSample Samples[] = {
	    {TEXT("environment/sm/sm2x/sm26/sm26_008/sm26_008_09.mesh"), TEXT("mesh"), TEXT("251121828"), "MPLY"},
	    {TEXT("character/ch/ch00/ch0000/00/ch0000_00_playergame.mesh"), TEXT("mesh"), TEXT("251121828"), "MESH"},
	    {TEXT("environment/sm/sm1x/sm13/sm13_020/sm13_020_00.stmesh"), TEXT("stmesh"), TEXT("251008524"), "STM8"}};
	const FString Output = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/CreatorRead") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	for (const auto& Sample : Samples)
	{
		const FString Source = Root / TEXT("natives/stm") / (FString(Sample.Path) + TEXT(".") + Sample.Version);
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Read actual model: ") + Source, FFileHelper::LoadFileToArray(Bytes, *Source))) return false;
		if (!TestTrue(TEXT("Sample has the pinned source magic"), Bytes.Num() >= 4 && FMemory::Memcmp(Bytes.GetData(), Sample.Magic, 4) == 0)) return false;
		FREMesh Expected;
		FString Error;
		const bool bMply = FMemory::Memcmp(Bytes.GetData(), "MPLY", 4) == 0;
		if (bMply)
		{
			FREMesh Rejected;
			TestFalse(TEXT("The ordinary reader reproduces the previous MPLY dispatch failure"), RE2UE::ReadMesh(Bytes, Source, Rejected, Error));
			TestTrue(TEXT("Previous failure is the MESH header mismatch"), Error.Contains(TEXT("unsupported MESH version")));
			Error.Reset();
		}
		const bool bExpected = FCString::Strcmp(Sample.Type, TEXT("stmesh")) == 0 ? RE2UE::ReadStmesh(Bytes, Source, Expected, Error) :
		    bMply ? RE2UE::ReadMply(Bytes, Source, Expected, Error) : RE2UE::ReadMesh(Bytes, Source, Expected, Error);
		if (!TestTrue(TEXT("Pinned reader accepts source: ") + Error, bExpected)) return false;
		auto Creator = SNew(SRELibraryCreator).DestinationDirectory(Output);
		Creator->Request.SourcePath = Root;
		Creator->Request.ThumbnailDirectory = Output;
		Creator->Preview.Library.Game = TEXT("PRAGMATA");
		Creator->Preview.NativePlatforms = {TEXT("stm")};
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Key = Entry->Path = Sample.Path;
		Entry->Type = Sample.Type;
		Entry->Version = Sample.Version;
		Creator->ThumbnailEntries = {Entry};
		Creator->Work = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
		Creator->StartNextThumbnail();
		if (!TestTrue(TEXT("Actual creator starts the mesh read worker"), Creator->Future.IsValid())) return false;
		Creator->Future.Wait();
		auto Result = Creator->Future.Get();
		Creator->Operation = SRELibraryCreator::EOperation::Idle;
		// Deliberately do not Tick: consuming ReadMesh through Tick starts the RHI renderer.
		if (!TestTrue(TEXT("Thumbnail worker accepts source: ") + Result.Error, Result.bSucceeded)) return false;
		TestTrue(TEXT("All material identities match the pinned reader"), Result.Mesh.Materials == Expected.Materials);
		TestEqual(TEXT("Static thumbnails read LOD0 only"), Result.Mesh.LODs.Num(), 1);
		TestEqual(TEXT("Original LOD count retained"), Result.Mesh.SourceLODCount, Expected.SourceLODCount);
		TestEqual(TEXT("Bones remain unchanged"), Result.Mesh.Bones.Num(), Expected.Bones.Num());
		if (!TestTrue(TEXT("Actual geometry is present"), !Result.Mesh.LODs.IsEmpty() && !Result.Mesh.LODs[0].Vertices.IsEmpty())) return false;
		for (int32 LOD = 0; LOD < FMath::Min(Result.Mesh.LODs.Num(), Expected.LODs.Num()); ++LOD)
		{
			TestEqual(TEXT("LOD vertex count unchanged"), Result.Mesh.LODs[LOD].Vertices.Num(), Expected.LODs[LOD].Vertices.Num());
			TestEqual(TEXT("LOD submesh count unchanged"), Result.Mesh.LODs[LOD].SubMeshes.Num(), Expected.LODs[LOD].SubMeshes.Num());
			TestEqual(TEXT("LOD source UV count unchanged"), Result.Mesh.LODs[LOD].UVChannels, Expected.LODs[LOD].UVChannels);
		}
		TestEqual(TEXT("Reader-only test performs no rendering"), Creator->GeneratedThumbnails, 0);
		TestFalse(TEXT("Reader-only test writes no thumbnail"), IFileManager::Get().FileExists(*Creator->ThumbnailPath));
	}
	// The full importer needs valid skinning and UVs. A static thumbnail can still
	// display the original LOD0 triangles from these two real PRAGMATA models.
	for (const TCHAR* Path : {TEXT("character/ch/ch01/ch0150/40/ch0150_40.mesh.251121828"), TEXT("environment/sm/sm3x/sm33/sm33_029/sm33_029_00.mesh.251121828")})
	{
		const FString Source = Root / TEXT("natives/stm") / Path;
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Read model with a known unusable attribute"), FFileHelper::LoadFileToArray(Bytes, *Source))) return false;
		FString Error;
		FREMesh Mesh;
		const bool bMply = FMemory::Memcmp(Bytes.GetData(), "MPLY", 4) == 0;
		const auto Reader = bMply ? RE2UE::ReadMply : RE2UE::ReadMesh;
		TestFalse(TEXT("Full reader still rejects unusable source attributes"), Reader(Bytes, Source, Mesh, Error, EREMeshReadMode::Full, MAX_int32));
		TestTrue(TEXT("Expected source attribute error"), Error.Contains(bMply ? TEXT("non-finite UV") : TEXT("unweighted skeletal vertex")));
		Error.Reset();
		if (!TestTrue(TEXT("Preview reader accepts the same source"), Reader(Bytes, Source, Mesh, Error, EREMeshReadMode::StaticThumbnail, 1))) return false;
		if (!TestEqual(TEXT("One preview LOD"), Mesh.LODs.Num(), 1)) return false;
		TestTrue(TEXT("Preview has geometry"), !Mesh.LODs[0].Vertices.IsEmpty() && !Mesh.LODs[0].SubMeshes.IsEmpty());
		TestFalse(TEXT("All preview UVs are finite"), Mesh.LODs[0].Vertices.ContainsByPredicate([](const FREVertex& Vertex)
		{
			return Vertex.UV[0].ContainsNaN() || Vertex.UV[1].ContainsNaN() || Vertex.UV[2].ContainsNaN();
		}));
	}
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
	const FString Platform = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT")) / TEXT("natives/stm");
	const FString Mesh = TEXT("environment/props/sm8x/sm82/sm82_025/sm82_025_00.mesh.260421070");
	const FString Mdf = FPaths::ChangeExtension(FPaths::GetBaseFilename(Mesh, false), TEXT("mdf2.51"));
	auto CopyFixture = [&](const FString& Input, const FString& Output)
	{
		const FString Destination = Root / TEXT("natives/stm") / Output;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
		return TestEqual(TEXT("Copy DD2 fixture ") + Input, IFileManager::Get().Copy(*Destination, *(Platform / Input)), COPY_OK);
	};
	if (!CopyFixture(Mesh, TEXT("model.mesh.260421070")) || !CopyFixture(Mdf, TEXT("model.mdf2.51")) ||
	    !CopyFixture(Mesh, TEXT("plain/model.mesh.260421070")))
	{
		return false;
	}
	for (const FString& Albedo : {FString(TEXT("environment/props/sm2x/sm24/sm24_019/sm24_019_sginfjhb_2k_albd.tex.251211553")),
	         FString(TEXT("environment/props/sm2x/sm22/sm22_025/tgorecfs_2k_albd.tex.251211553"))})
	{
		if (!CopyFixture(Albedo, Albedo)) return false;
	}
	const FString Weapon = TEXT("character/wp/wp02/000/wp02_000");
	for (const TCHAR* Suffix : {TEXT(".mesh.260421070"), TEXT(".mdf2.51"), TEXT("_0_0_albd.tex.251211553"),
	         TEXT("_0_0_atos.tex.251211553"), TEXT("_0_0_nrmr.tex.251211553"), TEXT("_0_0_wpms.tex.251211553")})
	{
		if (!CopyFixture(Weapon + Suffix, Weapon + Suffix)) return false;
	}
	TestTrue(TEXT("Write unsupported mesh fixture"), FFileHelper::SaveStringToFile(TEXT("unsupported mesh"), *(Root / TEXT("natives/stm/unsupported.mesh.260421070"))));
	auto Creator = SNew(SRELibraryCreator).DestinationDirectory(Root);
	Creator->Request.Source = ERELibraryCreationSource::NativesDirectory;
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
	TestEqual(TEXT("Supported model generated"), Creator->GeneratedThumbnails, 3);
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
	const auto* Plain = Loaded.Entries.FindByPredicate([](const TSharedPtr<FREAssetEntry>& Entry) { return Entry->Path == TEXT("plain/model.mesh"); });
	FImage PlainImage;
	if (!TestNotNull(TEXT("Model without MDF remains indexed"), Plain) ||
	    !TestTrue(TEXT("Read neutral preview"), RE2UE::ReadArchiveFile(Creator->PackagePath, Loaded.ThumbnailMember(**Plain), Bytes, Error) && RE2UE::DecodeThumbnail(Bytes, PlainImage, Error)))
	{
		return false;
	}
	const auto PlainColors = PlainImage.AsBGRA8();
	int32 ChangedPixels = 0;
	for (int32 I = 0; I < Image.SizeX * Image.SizeY; ++I)
	{
		ChangedPixels += Colors[I].A > 224 && PlainColors[I].A > 224 && FMath::Abs(int32(Colors[I].R) - PlainColors[I].R) > 16;
	}
	TestTrue(TEXT("Background is transparent"), Colors[0].A < 8 && PlainColors[0].A < 8);
	TestTrue(TEXT("Source material visibly changes the rendered model"), ChangedPixels > 256);
	int32 Refreshed = 0;
	auto Maintenance = SNew(SRELibraryCreator)
	                       .MaintenanceLibrary(MakeShared<FREAssetLibrary>(Loaded))
	                       .MeshSourceRoot(Root)
	                       .NativePlatform(TEXT("stm"))
	                       .ThumbnailDirectory(Root / TEXT("maintenance"))
	                       .OnThumbnailsUpdated_Lambda([&] { ++Refreshed; });
	Maintenance->StartCreation();
	while (Maintenance->IsBusy())
	{
		Maintenance->Future.Wait();
		Maintenance->Tick(FGeometry(), 0, 0);
	}
	TestEqual(TEXT("Maintenance skips thumbnails already in the package"), Maintenance->GeneratedThumbnails, 0);
	TestEqual(TEXT("Maintenance counts existing archived thumbnail"), Maintenance->ExistingThumbnails, 3);
	TestEqual(TEXT("Maintenance completion requests browser refresh"), Refreshed, 1);
	TestTrue(TEXT("Maintenance never recreates package"), Maintenance->PackagePath.IsEmpty());
	return true;
}
