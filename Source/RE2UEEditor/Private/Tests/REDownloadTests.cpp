#include "Misc/AutomationTest.h"
#include "Library/RELibraryDownload.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformProcess.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDownloadLocalStateTest,"RE2UE.Library.DownloadLocalState",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FREDownloadLocalStateTest::RunTest(const FString&)
{
    FRELibraryCard Card; Card.Id=TEXT("Acceptance_")+FGuid::NewGuid().ToString(EGuidFormats::Digits); Card.Game=TEXT("DD2");
    Card.DirectoryUrl=TEXT("http://127.0.0.1:1/unavailable");
    const FString Path=FString(FPlatformProcess::UserSettingsDir())/TEXT("RE2UE/Libraries")/(Card.Id+TEXT(".reassetlib"));
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path),true);
    TestEqual(TEXT("Prepare isolated installed library"),IFileManager::Get().Copy(*Path,*FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE"))),uint32(COPY_OK));
    TSharedPtr<FRELibraryDownload> Job=MakeShared<FRELibraryDownload>(); Job->Start(Card,false);
    TestTrue(TEXT("Installed state exists before online query"),Job->bInstalled);
    TestEqual(TEXT("Browse path exists even when query unavailable"),Job->InstalledPath,Path);
    Job->Cancel(); Job.Reset(); IFileManager::Get().Delete(*Path);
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
    FREDownloadLiveCommand(TSharedPtr<FRELibraryDownload> InJob, FAutomationTestBase* InTest) : Job(InJob), Test(InTest) {}
    virtual bool Update() override
    {
        Job->Tick();
        if (FPlatformTime::Seconds() > Deadline) { Job->Cancel(); Test->AddError(TEXT("Live download timed out")); return true; }
        if (Phase == 0 && !Job->bBusy)
        {
            if (!Test->TestTrue(*Job->Status, Job->bSucceeded)) return true;
            Test->TestEqual(TEXT("Installed package size"), IFileManager::Get().FileSize(*Job->InstalledPath), int64(160884421));
            Test->TestTrue(TEXT("Successful install is browsable"),Job->bInstalled);
            Test->TestTrue(TEXT("Successful install has known revision"),Job->bUpdateKnown);
            Test->TestFalse(TEXT("Successful install clears update marker"),Job->bUpdateAvailable);
            InstalledTime = IFileManager::Get().GetTimeStamp(*Job->InstalledPath);
            Job->Start(FRELibraryDownload::ConfiguredCards()[0]); Phase = 1;
        }
        else if (Phase == 1 && Job->Received > 0) { Job->Cancel(); Phase = 2; }
        else if (Phase == 2 && !Job->bBusy)
        {
            Test->TestFalse(TEXT("Cancelled transfer is not success"), Job->bSucceeded);
            Test->TestFalse(TEXT("Cancelled download removed"), IFileManager::Get().FileExists(*(Job->InstalledPath + TEXT(".download"))));
            Test->TestEqual(TEXT("Cancel preserves installed package"), IFileManager::Get().GetTimeStamp(*Job->InstalledPath), InstalledTime);
            return true;
        }
        return false;
    }
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDownloadLiveTest, "RE2UE.Network.DownloadAndCancel", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDownloadLiveTest::RunTest(const FString&)
{
    if (FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_RUN_NETWORK")) != TEXT("1"))
    { AddInfo(TEXT("Network acceptance not requested; set RE2UE_RUN_NETWORK=1 to execute.")); return true; }
    auto Cards = FRELibraryDownload::ConfiguredCards();
    if (!TestEqual(TEXT("DD2 configured card"), Cards.Num(), 1)) return false;
    AddInfo(TEXT("Directory URL: ") + Cards[0].DirectoryUrl);
    auto Job = MakeShared<FRELibraryDownload>(); Job->Start(Cards[0]);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FREDownloadLiveCommand>(Job, this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDownloadMetadataTest, "RE2UE.Library.DownloadMetadata", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDownloadMetadataTest::RunTest(const FString&)
{
    FRELibraryCard Card; Card.Id = Card.Game = TEXT("DD2");
    FString Error;
    const FString Metadata = TEXT("{\"libraryList\":[{\"gameName\":\"OTHER\",\"CRC\":1},{\"gameName\":\"DD2\",\"displayName\":\"Dragons Dogma 2\",\"releaseDescription\":\"Sample\",\"timestamp\":\"2025-05-30 22:27:46\",\"CRC\":1561573544,\"compressedSize\":160884421,\"URL\":\"1KlKTRd3jrIau_Lxm5TbdoNDnsvOfVUQp\"}]}");
    TestTrue(TEXT("Select metadata for explicit game"), FRELibraryDownload::ReadMetadata(Metadata, Card, Error));
    TestEqual(TEXT("Expected full-package CRC"), Card.CRC, uint32(1561573544));
    TestFalse(TEXT("Reject HTML response"), FRELibraryDownload::ReadMetadata(TEXT("<html>Access denied</html>"), Card, Error));
    TestFalse(TEXT("Reject incomplete metadata"), FRELibraryDownload::ReadMetadata(TEXT("{\"libraryList\":[{\"gameName\":\"DD2\"}]}"), Card, Error));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDownloadIntegrityTest, "RE2UE.Library.DownloadIntegrity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDownloadIntegrityTest::RunTest(const FString&)
{
    const FString Source=FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PACKAGE"));
    const FString Destination=FPaths::ProjectSavedDir()/TEXT("RE2UE/IntegrityTest.reassetlib");
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Destination),true);
    FFileHelper::SaveStringToFile(TEXT("existing installed package"),*Destination);
    FRELibraryCard Card; Card.Id=Card.Game=TEXT("DD2");
    Card.Size=IFileManager::Get().FileSize(*Source); Card.CRC=0;
    TestTrue(TEXT("Bad CRC is rejected before install"),FRELibraryDownload::InstallDownloaded(Source,Destination,Card).Contains(TEXT("CRC")));
    Card.Size+=1;
    TestTrue(TEXT("Bad length is rejected before install"),FRELibraryDownload::InstallDownloaded(Source,Destination,Card).Contains(TEXT("长度")));
    FString Preserved; FFileHelper::LoadFileToString(Preserved,*Destination);
    TestEqual(TEXT("Integrity failures preserve old installed bytes"),Preserved,FString(TEXT("existing installed package")));
    IFileManager::Get().Delete(*Destination);
    return true;
}
