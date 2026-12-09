#include "Misc/AutomationTest.h"
#include "Library/RELibraryDownload.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformProcess.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDownloadLocalStateTest,
    "RE2UE.Library.DownloadLocalState",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDownloadLocalStateTest::RunTest(const FString&)
{
	FRELibraryCard Card;
	Card.Id = TEXT("Acceptance_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Card.Game = TEXT("DD2");
	Card.DirectoryUrl = TEXT("http://127.0.0.1:1/unavailable");
	const FString Path =
	    FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries") / (Card.Id + TEXT(".reassetlib"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	TestEqual(TEXT("Prepare isolated installed library"),
	    IFileManager::Get().Copy(*Path, *FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE"))),
	    uint32(COPY_OK));
	TSharedPtr<FRELibraryDownload> Job = MakeShared<FRELibraryDownload>();
	Job->Start(Card, false);
	TestTrue(TEXT("Installed state exists before online query"), Job->bInstalled);
	TestEqual(TEXT("Browse path exists even when query unavailable"), Job->InstalledPath, Path);
	Job->Cancel();
	Job.Reset();
	IFileManager::Get().Delete(*Path);
	return true;
}

class FREDownloadLiveCommand : public IAutomationLatentCommand
{
	TSharedPtr<FRELibraryDownload> Job;
	FAutomationTestBase* Test;
	double Deadline = FPlatformTime::Seconds() + 240;
	int32 Phase = 0;
	FDateTime InstalledTime;

public:
	FREDownloadLiveCommand(TSharedPtr<FRELibraryDownload> InJob, FAutomationTestBase* InTest) : Job(InJob), Test(InTest)
	{
	}
	virtual bool Update() override
	{
		Job->Tick();
		if (FPlatformTime::Seconds() > Deadline)
		{
			Job->Cancel();
			Test->AddError(TEXT("Live download timed out"));
			return true;
		}
		if (Phase == 0 && !Job->bBusy)
		{
			if (!Test->TestTrue(*Job->Status, Job->bSucceeded))
			{
				return true;
			}
			Test->TestEqual(
			    TEXT("Installed package size"), IFileManager::Get().FileSize(*Job->InstalledPath), int64(160884421));
			Test->TestTrue(TEXT("Successful install is browsable"), Job->bInstalled);
			Test->TestTrue(TEXT("Successful install has known revision"), Job->bUpdateKnown);
			Test->TestFalse(TEXT("Successful install clears update marker"), Job->bUpdateAvailable);
			InstalledTime = IFileManager::Get().GetTimeStamp(*Job->InstalledPath);
			const FRELibraryCard Card = Job->GetCard();
			Job->Start(Card);
			Phase = 1;
		}
		else if (Phase == 1 && Job->Received > 0)
		{
			Job->Cancel();
			Phase = 2;
		}
		else if (Phase == 2 && !Job->bBusy)
		{
			Test->TestFalse(TEXT("Cancelled transfer is not success"), Job->bSucceeded);
			Test->TestFalse(TEXT("Cancelled download removed"),
			    IFileManager::Get().FileExists(*(Job->InstalledPath + TEXT(".download"))));
			Test->TestEqual(TEXT("Cancel preserves installed package"),
			    IFileManager::Get().GetTimeStamp(*Job->InstalledPath),
			    InstalledTime);
			return true;
		}
		return false;
	}
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDownloadLiveTest,
    "RE2UE.Network.DownloadAndCancel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDownloadLiveTest::RunTest(const FString&)
{
	if (FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_RUN_NETWORK")) != TEXT("1"))
	{
		AddInfo(TEXT("Network acceptance not requested; set RE2UE_RUN_NETWORK=1 to execute."));
		return true;
	}
	auto Cards = FRELibraryDownload::ConfiguredCards();
	const auto* Card = Cards.FindByPredicate([](const FRELibraryCard& Item) { return Item.Id == TEXT("DD2"); });
	if (!TestNotNull(TEXT("DD2 configured card"), Card))
	{
		return false;
	}
	AddInfo(TEXT("Directory URL: ") + Card->DirectoryUrl);
	auto Job = MakeShared<FRELibraryDownload>();
	Job->Start(*Card);
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FREDownloadLiveCommand>(Job, this));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDownloadMetadataTest,
    "RE2UE.Library.DownloadMetadata",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDownloadMetadataTest::RunTest(const FString&)
{
	FRELibraryCard Card;
	Card.Id = Card.Game = TEXT("DD2");
	FString Error;
	const FString Metadata = TEXT(
	    "{\"libraryList\":[{\"gameName\":\"OTHER\",\"CRC\":1},{\"gameName\":\"DD2\",\"displayName\":\"Dragons Dogma 2\",\"releaseDescription\":\"Sample\",\"timestamp\":\"2025-05-30 22:27:46\",\"CRC\":1561573544,\"uncompressedSize\":2807646331,\"compressedSize\":160884421,\"URL\":\"1KlKTRd3jrIau_Lxm5TbdoNDnsvOfVUQp\"}]}");
	TestTrue(TEXT("Select metadata for explicit game"), FRELibraryDownload::ReadMetadata(Metadata, Card, Error));
	TestEqual(TEXT("Expected full-package CRC"), Card.CRC, uint32(1561573544));

	TestEqual(TEXT("Compressed bytes"), Card.Size, int64(160884421));
	TestEqual(TEXT("Unpacked size above 2 GiB is retained"), Card.UncompressedSize, int64(2807646331));
	for (const TCHAR* Invalid : {TEXT("-1"), TEXT("0"), TEXT("1.5"), TEXT("9007199254740992")})
	{
		TestFalse(TEXT("Reject invalid unpacked byte count"),
		    FRELibraryDownload::ReadMetadata(Metadata.Replace(TEXT("2807646331"), Invalid), Card, Error));
	}
	TestFalse(TEXT("Reject absent unpacked byte count"),
	    FRELibraryDownload::ReadMetadata(
	        Metadata.Replace(TEXT("\"uncompressedSize\":2807646331,"), TEXT("")), Card, Error));

	const FString Editions = TEXT(
	    "{\"libraryList\":[{\"gameName\":\"RE2RT\",\"timestamp\":\"2026-04-07\",\"CRC\":11,\"uncompressedSize\":1000,\"compressedSize\":100,\"URL\":\"dx11\"},{\"gameName\":\"RE2RT\",\"timestamp\":\"2026-04-07\",\"CRC\":22,\"uncompressedSize\":2000,\"compressedSize\":200,\"URL\":\"rt\"}]}");
	FRELibraryCard Edition;
	Edition.Game = TEXT("RE2RT");
	TestFalse(
	    TEXT("Ambiguous game requires explicit source"), FRELibraryDownload::ReadMetadata(Editions, Edition, Error));
	Edition.FileId = TEXT("dx11");
	TestTrue(TEXT("Select DX11 by explicit download ID"), FRELibraryDownload::ReadMetadata(Editions, Edition, Error));
	TestEqual(TEXT("DX11 metadata is not overwritten by RT"), Edition.CRC, uint32(11));
	Edition.FileId = TEXT("rt");
	TestTrue(TEXT("Select RT by explicit download ID"), FRELibraryDownload::ReadMetadata(Editions, Edition, Error));
	TestEqual(TEXT("RT metadata"), Edition.CRC, uint32(22));
	Edition.FileId = TEXT("missing");
	TestFalse(TEXT("Missing explicit source does not select another edition"),
	    FRELibraryDownload::ReadMetadata(Editions, Edition, Error));

	TestFalse(TEXT("Reject HTML response"),
	    FRELibraryDownload::ReadMetadata(TEXT("<html>Access denied</html>"), Card, Error));
	TestFalse(TEXT("Reject incomplete metadata"),
	    FRELibraryDownload::ReadMetadata(TEXT("{\"libraryList\":[{\"gameName\":\"DD2\"}]}"), Card, Error));

	FRELibraryCard DirectCard;
	DirectCard.Id = DirectCard.Game = TEXT("ONIMUSHA");
	const FString DirectUrl = TEXT("https://github.com/AtomAntzzz/RE2UE-Asset-Libraries/releases/download/v1/ONIMUSHA.reassetlib");
	const FString DirectMetadata = FString::Printf(TEXT(
	    "{\"libraryList\":[{\"gameName\":\"ONIMUSHA\",\"timestamp\":\"2026-12-09 00:00:00\",\"CRC\":12345,\"uncompressedSize\":4096,\"compressedSize\":1024,\"URL\":\"%s\"}]}"),
	    *DirectUrl);
	TestTrue(TEXT("Accept direct HTTPS release URL in metadata"), FRELibraryDownload::ReadMetadata(DirectMetadata, DirectCard, Error));
	FString ResolvedDirect;
	TestTrue(TEXT("Resolve direct HTTPS URL verbatim"), FRELibraryDownload::ResolveDownloadUrl(DirectCard.FileId, ResolvedDirect));
	TestEqual(TEXT("Direct HTTPS URL preserved"), ResolvedDirect, DirectUrl);

	FString ResolvedLegacy;
	TestTrue(TEXT("Resolve legacy Google Drive ID"), FRELibraryDownload::ResolveDownloadUrl(TEXT("1KlKTRd3jrIau_Lxm5TbdoNDnsvOfVUQp"), ResolvedLegacy));
	TestEqual(TEXT("Legacy Google Drive URL format"), ResolvedLegacy, FString(TEXT("https://drive.usercontent.google.com/download?export=download&confirm=t&id=1KlKTRd3jrIau_Lxm5TbdoNDnsvOfVUQp")));

	FString UnusedUrl;
	TestFalse(TEXT("Reject plain HTTP download URL"), FRELibraryDownload::ResolveDownloadUrl(TEXT("http://example.com/a.reassetlib"), UnusedUrl));
	TestFalse(TEXT("Reject HTTPS URL with whitespace"), FRELibraryDownload::ResolveDownloadUrl(TEXT("https://example.com/a b.reassetlib"), UnusedUrl));
	TestFalse(TEXT("Reject bare https scheme"), FRELibraryDownload::ResolveDownloadUrl(TEXT("https://"), UnusedUrl));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDownloadIntegrityTest,
    "RE2UE.Library.DownloadIntegrity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDownloadIntegrityTest::RunTest(const FString&)
{
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE"));
	const FString Destination = FPaths::ProjectSavedDir() / TEXT("RE2UE/IntegrityTest.reassetlib");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination), true);
	FFileHelper::SaveStringToFile(TEXT("existing installed package"), *Destination);
	FRELibraryCard Card;
	Card.Id = Card.Game = TEXT("DD2");
	Card.Size = IFileManager::Get().FileSize(*Source);
	Card.CRC = 0;
	TestTrue(TEXT("Bad CRC is rejected before install"),
	    FRELibraryDownload::InstallDownloaded(Source, Destination, Card).Contains(TEXT("CRC")));
	Card.Size += 1;
	TestTrue(TEXT("Bad length is rejected before install"),
	    !FRELibraryDownload::InstallDownloaded(Source, Destination, Card).IsEmpty());
	FString Preserved;
	FFileHelper::LoadFileToString(Preserved, *Destination);
	TestEqual(TEXT("Integrity failures preserve old installed bytes"),
	    Preserved,
	    FString(TEXT("existing installed package")));
	IFileManager::Get().Delete(*Destination);
	return true;
}
