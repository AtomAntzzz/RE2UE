#pragma once
#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"
#include "Async/Future.h"

struct FRELibraryCard
{
    FString Id, Name, Game, DirectoryUrl, Description, Timestamp, FileId, PreviewMember;
    uint32 CRC = 0;
    int64 Size = 0;
};

class FRELibraryDownload : public TSharedFromThis<FRELibraryDownload>
{
    TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
    TSharedPtr<FArchive> Stream;
    TFuture<FString> Installing;
    FString Temporary;
    FRELibraryCard Card;
    bool bCancelled = false;
    void DownloadPackage();
public:
    ~FRELibraryDownload();
    FString Status, InstalledPath;
    int64 Received = 0, Total = 0;
    bool bBusy = false, bSucceeded = false;
    void Start(const FRELibraryCard& InCard, bool bDownload = true);
    const FRELibraryCard& GetCard() const { return Card; }
    bool bInstalled = false, bUpdateAvailable = false;
    void Cancel();
    void Tick();
    static bool ReadMetadata(const FString& Text, FRELibraryCard& Card, FString& Error);
    static FString InstallDownloaded(const FString& Source, const FString& Destination, const FRELibraryCard& Info);
    static TArray<FRELibraryCard> ConfiguredCards();
};
