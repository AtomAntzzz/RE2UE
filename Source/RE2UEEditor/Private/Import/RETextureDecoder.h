#pragma once
#include "CoreMinimal.h"
#include "ImageCore.h"
#include "PixelFormat.h"

namespace RE2UE
{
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
