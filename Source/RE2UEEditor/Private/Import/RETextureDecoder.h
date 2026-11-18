#pragma once
#include "CoreMinimal.h"
#include "ImageCore.h"
#include "PixelFormat.h"
struct FRETexture;

namespace RE2UE
{
	// Input is a validated ReadTex result; keep image-major top-mip slice order.
	bool DecodeTexture(const FRETexture& Texture, bool bSRGB, FImage& Image, FString& Error);
	// Decodes supported BC and raw pixel formats into UE image storage.
	bool DecodeBC(TConstArrayView<uint8> Bytes,
	    int32 Width,
	    int32 Height,
	    EPixelFormat Format,
	    bool bSRGB,
	    FImage& Image,
	    FString& Error,
	    bool bSignedBC6);
}
