#pragma once

#include "CoreMinimal.h"
#include "ImageCore.h"

namespace RE2UE
{
	// Encode one rendered image as the JP2 bytes expected by FREAssetLibrary::ThumbnailMember.
	// The caller owns capture and file placement; this function does not create assets or launch processes.
	bool EncodeLibraryThumbnail(const FImageView& Image, TArray<uint8>& Data, FString& Error);
} // namespace RE2UE
