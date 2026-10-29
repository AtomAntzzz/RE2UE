#include "RELibraryDownload.h"
#include "REAssetLibrary.h"
#include "RELibraryIO.h"
#include "HttpModule.h"
#include "Interfaces/IHttpResponse.h"
#include "Interfaces/IPluginManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Paths.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"
#include "Async/Async.h"

bool FRELibraryDownload::ReadMetadata(const FString& Text, FRELibraryCard& Card, FString& Error)
{
    TSharedPtr<FJsonObject> Json;
    const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json->TryGetArrayField(TEXT("libraryList"), List))
    { Error = TEXT("无效的上游库目录"); return false; }
    int32 Matches = 0;
    for (const auto& Value : *List)
    {
        const TSharedPtr<FJsonObject>* Item = nullptr;
        FString Game;
        if (!Value->TryGetObject(Item) || !(*Item)->TryGetStringField(TEXT("gameName"), Game) || Game != Card.Game) continue;
        double CRC = 0, Size = 0;
        if (!(*Item)->TryGetStringField(TEXT("timestamp"), Card.Timestamp) || !(*Item)->TryGetStringField(TEXT("URL"), Card.FileId) ||
            !(*Item)->TryGetNumberField(TEXT("CRC"), CRC) || !(*Item)->TryGetNumberField(TEXT("compressedSize"), Size) ||
            CRC < 0 || CRC > MAX_uint32 || Size <= 0 || Size > MAX_int32)
        { Error = TEXT("上游库信息缺字段或超出支持范围"); return false; }
        for (TCHAR C : Card.FileId) if (!FChar::IsAlnum(C) && C != TEXT('_') && C != TEXT('-'))
        { Error = TEXT("无效的公开下载 ID"); return false; }
        (*Item)->TryGetStringField(TEXT("releaseDescription"), Card.Description);
        Card.CRC = uint32(CRC); Card.Size = int64(Size); ++Matches;
    }
    if (Matches != 1) { Error = TEXT("上游游戏项缺失或不唯一，需明确库卡片来源"); return false; }
    return true;
}

TArray<FRELibraryCard> FRELibraryDownload::ConfiguredCards()
{
    FConfigFile Config;
    Config.Read(IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Config/DefaultRE2UE.ini"));
    TArray<FString> Ids; Config.GetArray(TEXT("RE2UE"), TEXT("Libraries"), Ids);
    TArray<FRELibraryCard> Cards;
    for (const FString& Id : Ids)
    {
        FRELibraryCard Card; Card.Id = Id;
        const FString Section = TEXT("Library.") + Id;
        Config.GetString(*Section, TEXT("Name"), Card.Name);
        Config.GetString(*Section, TEXT("Game"), Card.Game);
        Config.GetString(*Section, TEXT("DirectoryURL"), Card.DirectoryUrl);
        Config.GetString(*Section, TEXT("PreviewMember"), Card.PreviewMember);
        Config.GetString(*Section, TEXT("PreviewImage"), Card.PreviewImage);
        Cards.Add(Card);
    }
    return Cards;
}
FRELibraryDownload::~FRELibraryDownload()
{
    if (Request) { Request->OnProcessRequestComplete().Unbind(); Request->OnRequestProgress64().Unbind(); Request->CancelRequest(); }
    if (Installing.IsValid()) Installing.Wait();
}
void FRELibraryDownload::Start(const FRELibraryCard& InCard, bool bDownload)
{
    if (bBusy) return;
    Card = InCard; bBusy = true; bCancelled = bSucceeded = false; Received = Total = 0; InstallWork.Reset();
    InstalledPath = FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries") / (Card.Id + TEXT(".reassetlib"));
    bInstalled = IFileManager::Get().FileExists(*InstalledPath);
    bUpdateAvailable = bUpdateKnown = false; InstalledRevision.Reset();
    if (bInstalled)
    {
        TArray<uint8> Bytes; FString Error, Text; TSharedPtr<FJsonObject> Json;
        if (RE2UE::ReadArchiveFile(InstalledPath,Card.Game/(TEXT("packageInfo_")+Card.Game+TEXT(".json")),Bytes,Error))
        { FFileHelper::BufferToString(Text,Bytes.GetData(),Bytes.Num()); if(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text),Json)) Json->TryGetStringField(TEXT("timestamp"),InstalledRevision); }
    }
    Status = TEXT("读取上游版本信息…");
    Request = FHttpModule::Get().CreateRequest(); Request->SetURL(Card.DirectoryUrl); Request->SetVerb(TEXT("GET"));
    Request->OnProcessRequestComplete().BindSPLambda(SharedThis(this), [this, bDownload](FHttpRequestPtr, FHttpResponsePtr Response, bool Ok)
    {
        if (bCancelled) { bBusy = false; return; }
        if (!Ok || !Response || Response->GetResponseCode() != 200) { Status = TEXT("更新状态未知：无法读取上游目录，可重查或浏览已安装库"); bBusy = false; return; }
        if (!ReadMetadata(Response->GetContentAsString(), Card, Status)) { bBusy = false; return; }
        bUpdateKnown = !bInstalled || !InstalledRevision.IsEmpty();
        bUpdateAvailable = bInstalled && bUpdateKnown && Card.Timestamp > InstalledRevision;
        if (bDownload) DownloadPackage();
        else { Status = bInstalled ? (!bUpdateKnown ? TEXT("已安装 · 更新状态未知：本地版本信息不可读") : bUpdateAvailable ? TEXT("已安装 · 可更新") : TEXT("已安装 · 无已知更新")) : TEXT("可下载"); bBusy = false; }
    });
    if (!Request->ProcessRequest()) { bBusy = false; Status = TEXT("无法启动 HTTP 请求"); }
}
void FRELibraryDownload::DownloadPackage()
{
    const FString Directory = FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries");
    IFileManager::Get().MakeDirectory(*Directory, true);
    InstalledPath = Directory / (Card.Id + TEXT(".reassetlib")); Temporary = InstalledPath + TEXT(".download");
    Stream = MakeShareable(IFileManager::Get().CreateFileWriter(*Temporary));
    if (!Stream) { Status = TEXT("无法创建临时下载文件"); bBusy = false; return; }
    Status = TEXT("下载 ") + Card.Name; Total = Card.Size;
    Request = FHttpModule::Get().CreateRequest(); Request->SetVerb(TEXT("GET"));
    Request->SetURL(TEXT("https://drive.usercontent.google.com/download?export=download&confirm=t&id=") + Card.FileId);
    if (!Request->SetResponseBodyReceiveStream(Stream.ToSharedRef())) { Stream->Close(); Stream.Reset(); IFileManager::Get().Delete(*Temporary); Status = TEXT("HTTP 文件流不可用"); bBusy = false; return; }
    Request->OnRequestProgress64().BindSPLambda(SharedThis(this), [this](FHttpRequestPtr, uint64, uint64 Bytes) { Received = Bytes; });
    Request->OnProcessRequestComplete().BindSPLambda(SharedThis(this), [this](FHttpRequestPtr, FHttpResponsePtr Response, bool Ok)
    {
        Stream->Close(); Stream.Reset();
        if (bCancelled || !Ok || !Response || Response->GetResponseCode() != 200 || Response->GetContentType().Contains(TEXT("text/html")))
        {
            IFileManager::Get().Delete(*Temporary);
            Status = bCancelled ? TEXT("下载已取消，旧库保留") : TEXT("下载失败或服务返回确认/权限页面，可重试或安装本地包");
            bBusy = false; return;
        }
        Status = TEXT("校验并安装库包…");
        InstallWork = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
        Installing = Async(EAsyncExecution::ThreadPool, [Source = Temporary, Destination = InstalledPath, Info = Card, Work = InstallWork]
        {
            return InstallDownloaded(Source, Destination, Info, Work.Get());
        });
    });
    if (!Request->ProcessRequest()) { Stream->Close(); Stream.Reset(); IFileManager::Get().Delete(*Temporary); Status = TEXT("无法启动下载"); bBusy = false; }
}
FString FRELibraryDownload::InstallDownloaded(const FString& Source, const FString& Destination, const FRELibraryCard& Info, FRELibraryWork* Work)
{
    TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Source));
    if (!Reader || Reader->TotalSize() != Info.Size) return FString(TEXT("库包长度不符，旧库保留"));
    uint32 CRC = 0;
    TArray<uint8> Buffer; Buffer.SetNumUninitialized(1024 * 1024);
    while (!Reader->AtEnd() && !Reader->IsError())
    {
        FString Error; if (Work && Work->CheckCancelled(Error)) return Error;
        const int32 Count = int32(FMath::Min<int64>(Buffer.Num(), Reader->TotalSize() - Reader->Tell()));
        Reader->Serialize(Buffer.GetData(), Count); CRC = FCrc::MemCrc32(Buffer.GetData(), Count, CRC);
    }
    const bool ReadError = Reader->IsError(); Reader.Reset();
    if (ReadError || CRC != Info.CRC) return FString(TEXT("库包 CRC 不符，旧库保留"));
    FString Error;
    FREAssetLibrary::Install(Source, Info.Id, Destination, Error, Work);
    return Error;
}
void FRELibraryDownload::Cancel()
{
    if (!CanCancel()) return;
    if (Installing.IsValid()) { InstallWork->bCancel = true; return; }
    bCancelled = true; Status = TEXT("正在取消下载…");
    if (Request) Request->CancelRequest();
}
void FRELibraryDownload::Tick()
{
    if (InstallWork && !InstallWork->CanCancel() && bBusy) Status = TEXT("正在完成安装，暂不可取消");
    if (Installing.IsValid() && Installing.IsReady())
    {
        const FString Error = Installing.Consume();
        IFileManager::Get().Delete(*Temporary);
        bBusy = false; bSucceeded = Error.IsEmpty();
        if (bSucceeded) { bInstalled = bUpdateKnown = true; bUpdateAvailable = false; InstalledRevision = Card.Timestamp; }
        Status = bSucceeded ? TEXT("安装完成") : Error;
    }
}
