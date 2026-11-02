#pragma once
#include "CoreMinimal.h"
#include "ImageCore.h"

namespace RE2UE
{
	bool ReadArchiveFile(const FString& ArchivePath, const FString& Member, TArray<uint8>& Data, FString& Error);
	bool DecodeThumbnail(TConstArrayView<uint8> Data, FImage& Image, FString& Error);
} // namespace RE2UE
