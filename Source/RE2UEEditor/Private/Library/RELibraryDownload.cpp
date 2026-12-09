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

bool FRELibraryDownload::ResolveDownloadUrl(const FString& Source, FString& OutUrl)
{
	if (Source.IsEmpty())
	{
		return false;
	}
	if (Source.StartsWith(TEXT("https://"), ESearchCase::CaseSensitive))
	{
		if (Source.Len() <= 8)
		{
			return false;
		}
		for (TCHAR C : Source)
		{
			if (C <= 32)
			{
				return false;
			}
		}
		OutUrl = Source;
		return true;
	}
	for (TCHAR C : Source)
	{
		if (!FChar::IsAlnum(C) && C != TEXT('_') && C != TEXT('-'))
		{
			return false;
		}
	}
	OutUrl = TEXT("https://drive.usercontent.google.com/download?export=download&confirm=t&id=") + Source;
	return true;
}

bool FRELibraryDownload::ReadMetadata(const FString& Text, FRELibraryCard& Card, FString& Error)
{
	TSharedPtr<FJsonObject> Json;
	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) ||
	    !Json->TryGetArrayField(TEXT("libraryList"), List))
	{
		Error = NSLOCTEXT("RE2UE", "InvalidUpstreamLibraryDirectory", "Invalid upstream library directory").ToString();
		return false;
	}
	// JSON numbers are doubles; integer byte counts must remain exactly representable.
	constexpr double MaxExactJsonInteger = 9007199254740991.0;
	int32 Matches = 0;
	const FString RequestedFileId = Card.FileId;
	for (const auto& Value : *List)
	{
		const TSharedPtr<FJsonObject>* Item = nullptr;
		FString Game;
		if (!Value->TryGetObject(Item) || !(*Item)->TryGetStringField(TEXT("gameName"), Game) || Game != Card.Game)
		{
			continue;
		}
		FString FileId;
		if (!RequestedFileId.IsEmpty() && (!(*Item)->TryGetStringField(TEXT("URL"), FileId) || FileId != RequestedFileId))
		{
			continue;
		}
		double CRC = 0, Size = 0, UncompressedSize = 0;
		if (!(*Item)->TryGetStringField(TEXT("timestamp"), Card.Timestamp) ||
		    !(*Item)->TryGetStringField(TEXT("URL"), Card.FileId) || !(*Item)->TryGetNumberField(TEXT("CRC"), CRC) ||
		    !(*Item)->TryGetNumberField(TEXT("compressedSize"), Size) ||
		    !(*Item)->TryGetNumberField(TEXT("uncompressedSize"), UncompressedSize) || CRC < 0 || CRC > MAX_uint32 ||
		    Size <= 0 || Size > MAX_int32 || !FMath::IsFinite(UncompressedSize) || UncompressedSize <= 0 ||
		    UncompressedSize > MaxExactJsonInteger || FMath::FloorToDouble(UncompressedSize) != UncompressedSize)
		{
			Error = NSLOCTEXT("RE2UE", "UpstreamLibraryMetadataIsMissingFieldsOrOutsideThe", "Upstream library metadata is missing fields or outside the supported range").ToString();
			return false;
		}
		FString ResolvedUrl;
		if (!ResolveDownloadUrl(Card.FileId, ResolvedUrl))
		{
			Error = NSLOCTEXT("RE2UE", "InvalidPublicDownloadID", "Invalid public download ID").ToString();
			return false;
		}
		(*Item)->TryGetStringField(TEXT("releaseDescription"), Card.Description);
		Card.CRC = uint32(CRC);
		Card.Size = int64(Size);
		Card.UncompressedSize = int64(UncompressedSize);
		++Matches;
	}
	if (Matches != 1)
	{
		Error = NSLOCTEXT("RE2UE", "TheUpstreamGameEntryIsMissingOrAmbiguousSpecify", "The upstream game entry is missing or ambiguous; specify the library source").ToString();
		return false;
	}
	return true;
}

TArray<FRELibraryCard> FRELibraryDownload::ConfiguredCards()
{
	FConfigFile Config;
	Config.Read(IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Config/DefaultRE2UE.ini"));
	TArray<FString> Ids;
	Config.GetArray(TEXT("RE2UE"), TEXT("Libraries"), Ids);
	TArray<FRELibraryCard> Cards;
	for (const FString& Id : Ids)
	{
		FRELibraryCard Card;
		Card.Id = Id;
		const FString Section = TEXT("Library.") + Id;
		Config.GetString(*Section, TEXT("Name"), Card.Name);
		Config.GetString(*Section, TEXT("Game"), Card.Game);
		Config.GetString(*Section, TEXT("DirectoryURL"), Card.DirectoryUrl);
		Config.GetString(*Section, TEXT("FileId"), Card.FileId);
		Config.GetString(*Section, TEXT("Thumbnail"), Card.Thumbnail);
		Config.GetString(*Section, TEXT("Screenshot"), Card.Screenshot);
		Cards.Add(Card);
	}
	return Cards;
}

FRELibraryDownload::~FRELibraryDownload()
{
	if (Request)
	{
		Request->OnProcessRequestComplete().Unbind();
		Request->OnRequestProgress64().Unbind();
		Request->CancelRequest();
	}
	if (Installing.IsValid())
	{
		Installing.Wait();
	}
}

void FRELibraryDownload::Start(const FRELibraryCard& InCard, bool bDownload)
{
	if (bBusy)
	{
		return;
	}
	Card = InCard;
	bBusy = true;
	bCancelled = bSucceeded = bFailed = false;
	Received = Total = 0;
	InstallWork.Reset();
	InstalledPath = FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries") / (Card.Id + TEXT(".reassetlib"));
	bInstalled = IFileManager::Get().FileExists(*InstalledPath);
	bUpdateAvailable = bUpdateKnown = false;
	InstalledRevision.Reset();
	if (bInstalled)
	{
		TArray<uint8> Bytes;
		FString Error, Text;
		TSharedPtr<FJsonObject> Json;
		if (RE2UE::ReadArchiveFile(InstalledPath, Card.Game / (TEXT("packageInfo_") + Card.Game + TEXT(".json")), Bytes, Error))
		{
			FFileHelper::BufferToString(Text, Bytes.GetData(), Bytes.Num());
			if (FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json))
			{
				Json->TryGetStringField(TEXT("timestamp"), InstalledRevision);
			}
		}
	}
	Status = NSLOCTEXT("RE2UE", "ReadingUpstreamVersionInformation", "Reading upstream version information…").ToString();
	Request = FHttpModule::Get().CreateRequest();
	Request->SetURL(Card.DirectoryUrl);
	Request->SetVerb(TEXT("GET"));
	Request->OnProcessRequestComplete().BindSPLambda(SharedThis(this),
		[this, bDownload](FHttpRequestPtr, FHttpResponsePtr Response, bool bSucceededRequest)
		{
			if (bCancelled)
			{
				bBusy = false;
				return;
			}
			if (!bSucceededRequest || !Response || Response->GetResponseCode() != 200)
			{
				Status = NSLOCTEXT("RE2UE", "UpdateStatusUnknownCouldNotReadTheUpstreamDirectory", "Update status unknown: could not read the upstream directory; retry or browse the installed library").ToString();
				bBusy = false;
				bFailed = true;
				return;
			}
			if (!ReadMetadata(Response->GetContentAsString(), Card, Status))
			{
				bBusy = false;
				bFailed = true;
				return;
			}
			bUpdateKnown = !bInstalled || !InstalledRevision.IsEmpty();
			bUpdateAvailable = bInstalled && bUpdateKnown && Card.Timestamp > InstalledRevision;
			if (bDownload)
			{
				DownloadPackage();
			}
			else
			{
				if (!bInstalled)
				{
					Status = NSLOCTEXT("RE2UE", "Available", "Available").ToString();
				}
				else if (!bUpdateKnown)
				{
					Status = NSLOCTEXT("RE2UE", "InstalledUpdateStatusUnknownLocalVersionInformationIsUnreadable", "Installed · Update status unknown: local version information is unreadable").ToString();
				}
				else if (bUpdateAvailable)
				{
					Status = NSLOCTEXT("RE2UE", "UpdateAvailable", "Update available").ToString();
				}
				else
				{
					Status = NSLOCTEXT("RE2UE", "Installed", "Installed").ToString();
				}
				bBusy = false;
			}
		});
	if (!Request->ProcessRequest())
	{
		bBusy = false;
		bFailed = true;
		Status = NSLOCTEXT("RE2UE", "CouldNotStartTheHTTPRequest", "Could not start the HTTP request").ToString();
	}
}

void FRELibraryDownload::DownloadPackage()
{
	const FString Directory = FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Libraries");
	IFileManager::Get().MakeDirectory(*Directory, true);
	InstalledPath = Directory / (Card.Id + TEXT(".reassetlib"));
	Temporary = InstalledPath + TEXT(".download");
	Stream = MakeShareable(IFileManager::Get().CreateFileWriter(*Temporary));
	if (!Stream)
	{
		Status = NSLOCTEXT("RE2UE", "CouldNotCreateTheTemporaryDownloadFile", "Could not create the temporary download file").ToString();
		bBusy = false;
		bFailed = true;
		return;
	}
	Status = NSLOCTEXT("RE2UE", "Downloading", "Downloading ").ToString() + Card.Name;
	Total = Card.Size;
	FString DownloadUrl;
	if (!ResolveDownloadUrl(Card.FileId, DownloadUrl))
	{
		Stream->Close();
		Stream.Reset();
		IFileManager::Get().Delete(*Temporary);
		Status = NSLOCTEXT("RE2UE", "InvalidPublicDownloadID", "Invalid public download ID").ToString();
		bBusy = false;
		bFailed = true;
		return;
	}
	Request = FHttpModule::Get().CreateRequest();
	Request->SetVerb(TEXT("GET"));
	Request->SetURL(DownloadUrl);
	if (!Request->SetResponseBodyReceiveStream(Stream.ToSharedRef()))
	{
		Stream->Close();
		Stream.Reset();
		IFileManager::Get().Delete(*Temporary);
		Status = NSLOCTEXT("RE2UE", "HTTPFileStreamingIsUnavailable", "HTTP file streaming is unavailable").ToString();
		bBusy = false;
		bFailed = true;
		return;
	}
	Request->OnRequestProgress64().BindSPLambda(
		SharedThis(this),
		[this](FHttpRequestPtr, uint64, uint64 Bytes)
		{
			Received = Bytes;
		});
	Request->OnProcessRequestComplete().BindSPLambda(SharedThis(this),
		[this](FHttpRequestPtr, FHttpResponsePtr Response, bool bSucceededRequest)
		{
			Stream->Close();
			Stream.Reset();
			if (bCancelled || !bSucceededRequest || !Response || Response->GetResponseCode() != 200 || Response->GetContentType().Contains(TEXT("text/html")))
			{
				IFileManager::Get().Delete(*Temporary);
				Status = bCancelled
						? NSLOCTEXT("RE2UE", "DownloadCancelledTheOldLibraryWasPreserved", "Download cancelled; the old library was preserved").ToString()
						: NSLOCTEXT("RE2UE", "DownloadFailedOrReturnedAConfirmationPermissionPageRetry", "Download failed or returned a confirmation/permission page; retry or install a local package").ToString();
				bBusy = false;
				bFailed = !bCancelled;
				return;
			}
			Status = NSLOCTEXT("RE2UE", "VerifyingAndInstallingTheLibraryPackage", "Verifying and installing the library package…").ToString();
			InstallWork = MakeShared<FRELibraryWork, ESPMode::ThreadSafe>();
			Installing = Async(EAsyncExecution::ThreadPool,
				[Source = Temporary, Destination = InstalledPath, Info = Card, Work = InstallWork]
				{
					return InstallDownloaded(Source, Destination, Info, Work.Get());
				});
		});
	if (!Request->ProcessRequest())
	{
		Stream->Close();
		Stream.Reset();
		IFileManager::Get().Delete(*Temporary);
		Status = NSLOCTEXT("RE2UE", "CouldNotStartTheDownload", "Could not start the download").ToString();
		bBusy = false;
		bFailed = true;
	}
}

FString FRELibraryDownload::InstallDownloaded(const FString& Source, const FString& Destination, const FRELibraryCard& Info, FRELibraryWork* Work)
{
	TUniquePtr<FArchive> Reader(IFileManager::Get().CreateFileReader(*Source));
	if (!Reader || Reader->TotalSize() != Info.Size)
	{
		return FString(NSLOCTEXT("RE2UE", "LibraryPackageSizeMismatchTheOldLibraryWasPreserved", "Library package size mismatch; the old library was preserved").ToString());
	}
	uint32 CRC = 0;
	TArray<uint8> Buffer;
	Buffer.SetNumUninitialized(1024 * 1024);
	while (!Reader->AtEnd() && !Reader->IsError())
	{
		FString Error;
		if (Work && Work->CheckCancelled(Error))
		{
			return Error;
		}
		const int32 Count = int32(FMath::Min<int64>(Buffer.Num(), Reader->TotalSize() - Reader->Tell()));
		Reader->Serialize(Buffer.GetData(), Count);
		CRC = FCrc::MemCrc32(Buffer.GetData(), Count, CRC);
	}
	const bool bReadError = Reader->IsError();
	Reader.Reset();
	if (bReadError || CRC != Info.CRC)
	{
		return FString(NSLOCTEXT("RE2UE", "LibraryPackageCRCMismatchTheOldLibraryWasPreserved", "Library package CRC mismatch; the old library was preserved").ToString());
	}
	FString Error;
	FREAssetLibrary::Install(Source, Info.Id, Destination, Error, Work);
	return Error;
}

void FRELibraryDownload::Cancel()
{
	if (!CanCancel())
	{
		return;
	}
	if (Installing.IsValid())
	{
		InstallWork->bCancel = true;
		return;
	}
	bCancelled = true;
	Status = NSLOCTEXT("RE2UE", "CancellingDownload", "Cancelling download…").ToString();
	if (Request)
	{
		Request->CancelRequest();
	}
}

void FRELibraryDownload::Tick()
{
	if (InstallWork && !InstallWork->CanCancel() && bBusy)
	{
		Status = NSLOCTEXT("RE2UE", "FinishingInstallationCancellationIsTemporarilyUnavailable", "Finishing installation; cancellation is temporarily unavailable").ToString();
	}
	if (Installing.IsValid() && Installing.IsReady())
	{
		const FString Error = Installing.Consume();
		IFileManager::Get().Delete(*Temporary);
		bBusy = false;
		bSucceeded = Error.IsEmpty();
		bFailed = !bSucceeded && !InstallWork->bCancel.Load();
		if (bSucceeded)
		{
			bInstalled = bUpdateKnown = true;
			bUpdateAvailable = false;
			InstalledRevision = Card.Timestamp;
		}
		Status = bSucceeded ? NSLOCTEXT("RE2UE", "InstallationComplete", "Installation complete").ToString() : Error;
	}
}
