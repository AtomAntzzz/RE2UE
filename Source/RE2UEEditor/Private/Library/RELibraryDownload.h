#pragma once
#include "CoreMinimal.h"
#include "Interfaces/IHttpRequest.h"
#include "Async/Future.h"
#include "REAssetLibrary.h"

struct FRELibraryCard
{
	FString Id, Name, Game, DirectoryUrl, Description, Timestamp, FileId, Thumbnail, Screenshot;
	uint32 CRC = 0;
	int64 Size = 0;
	int64 UncompressedSize = 0;
};

class FRELibraryDownload : public TSharedFromThis<FRELibraryDownload>
{
	TSharedPtr<IHttpRequest, ESPMode::ThreadSafe> Request;
	TSharedPtr<FArchive> Stream;
	TFuture<FString> Installing;
	FString Temporary;
	FRELibraryCard Card;
	FString InstalledRevision;
	TSharedPtr<FRELibraryWork, ESPMode::ThreadSafe> InstallWork;
	bool bCancelled = false;
	void DownloadPackage();

public:
	~FRELibraryDownload();
	FString Status, InstalledPath;
	int64 Received = 0, Total = 0;
	bool bBusy = false, bSucceeded = false, bFailed = false;
	void Start(const FRELibraryCard& InCard, bool bDownload = true);
	const FRELibraryCard& GetCard() const
	{
		return Card;
	}
	bool bInstalled = false, bUpdateAvailable = false, bUpdateKnown = false;
	void Cancel();
	bool CanCancel() const
	{
		return bBusy && (!InstallWork || InstallWork->CanCancel());
	}
	void Tick();
	static bool ReadMetadata(const FString& Text, FRELibraryCard& Card, FString& Error);
	static bool ResolveDownloadUrl(const FString& Source, FString& OutUrl);
	static FString InstallDownloaded(
	    const FString& Source, const FString& Destination, const FRELibraryCard& Info, FRELibraryWork* Work = nullptr);
	static TArray<FRELibraryCard> ConfiguredCards();
};
