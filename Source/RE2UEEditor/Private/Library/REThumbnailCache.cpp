#include "REThumbnailCache.h"
#include "RELibraryIO.h"
#include "Async/Async.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

FREThumbnailCache::~FREThumbnailCache()
{
	for (auto& Work : Pending)
	{
		Work.Future.Wait();
	}
}

TSharedPtr<FREThumbnail> FREThumbnailCache::Request(const FString& Package, const FString& Member)
{
	if (auto* Existing = Images.Find(Member))
	{
		return *Existing;
	}
	auto Thumbnail = MakeShared<FREThumbnail>();
	Thumbnail->Package = Package;
	Thumbnail->Member = Member;
	Images.Add(Member, Thumbnail);
	return Thumbnail;
}

void FREThumbnailCache::Invalidate(const FString& Member)
{
	Images.Remove(Member);
}

void FREThumbnailCache::Tick()
{
	for (int32 I = Pending.Num() - 1; I >= 0; --I)
	{
		auto& Work = Pending[I];
		if (!Work.Future.IsReady())
		{
			continue;
		}
		FDecoded Result = Work.Future.Get();
		Work.Thumbnail->Error = Result.Error;
		if (Result.Error.IsEmpty())
		{
			TArray<uint8> Pixels;
			Pixels.Append(Result.Image.RawData.GetData(), Result.Image.RawData.Num());
			Work.Thumbnail->Brush = FSlateDynamicImageBrush::CreateWithImageData(FName(Work.Name), FVector2D(Result.Image.SizeX, Result.Image.SizeY), Pixels);
			Work.Thumbnail->Bytes = Pixels.Num();
		}
		Pending.RemoveAtSwap(I);
	}
	for (auto& Pair : Images)
	{
		if (Pending.Num() >= 4)
		{
			break;
		}
		auto& Thumbnail = Pair.Value;
		if (Thumbnail->bRequested || Thumbnail.GetSharedReferenceCount() == 1)
		{
			continue;
		}
		Thumbnail->bRequested = true;
		FPending Work;
		Work.Name = TEXT("RE2UE_") + FGuid::NewGuid().ToString();
		Work.Thumbnail = Thumbnail;
		Work.Future = Async(EAsyncExecution::ThreadPool,
		    [Package = Thumbnail->Package, Member = Thumbnail->Member]
		{
			FDecoded Result;
			TArray<uint8> Bytes;
			const FString LocalThumbnail = Package + TEXT(".workspace/Thumbnails/") + FPaths::GetCleanFilename(Member);
			if (IFileManager::Get().FileExists(*LocalThumbnail))
			{
				if (!FFileHelper::LoadFileToArray(Bytes, *LocalThumbnail))
				{
					Result.Error = TEXT("Cannot read workspace thumbnail: ") + LocalThumbnail;
				}
			}
			else
			{
				RE2UE::ReadArchiveFile(Package, Member, Bytes, Result.Error);
			}
			if (Result.Error.IsEmpty())
			{
				RE2UE::DecodeThumbnail(Bytes, Result.Image, Result.Error);
			}
			return Result;
		});
		Pending.Add(MoveTemp(Work));
	}
	int64 Bytes = 0;
	for (const auto& Pair : Images)
	{
		Bytes += Pair.Value->Bytes;
	}
	for (auto It = Images.CreateIterator(); It && (Bytes > 128ll * 1024 * 1024 || Images.Num() > 512); ++It)
	{
		if (It.Value().GetSharedReferenceCount() == 1)
		{
			Bytes -= It.Value()->Bytes;
			It.RemoveCurrent();
		}
	}
	CSV_CUSTOM_STAT_GLOBAL(RE2UEThumbnailMiB, float(Bytes) / 1048576.f, ECsvCustomStatOp::Set);
	CSV_CUSTOM_STAT_GLOBAL(RE2UEThumbnailEntries, Images.Num(), ECsvCustomStatOp::Set);
}
