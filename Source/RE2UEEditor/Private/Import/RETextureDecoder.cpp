#include "RETextureDecoder.h"
#include "TextureFormatManager.h"
#include "Interfaces/ITextureFormat.h"
#include "Memory/SharedBuffer.h"

bool RE2UE::DecodeBC(TConstArrayView<uint8> Bytes,
    int32 Width,
    int32 Height,
    EPixelFormat PixelFormat,
    bool bSRGB,
    FImage& Image,
    FString& Error)
{
	FName Name;
	int32 BlockBytes;
	switch (PixelFormat)
	{
	case PF_DXT1:
		Name = TEXT("TFO_DXT1");
		BlockBytes = 8;
		break;
	case PF_BC4:
		Name = TEXT("TFO_BC4");
		BlockBytes = 8;
		break;
	case PF_BC7:
		Name = TEXT("TFO_BC7");
		BlockBytes = 16;
		break;
	default:
		Error = TEXT("Unsupported BC pixel format");
		return false;
	}
	if (Width <= 0 || Height <= 0 || int64((Width + 3) / 4) * ((Height + 3) / 4) * BlockBytes != Bytes.Num())
	{
		Error = TEXT("Invalid BC dimensions or block length");
		return false;
	}
	const ITextureFormat* Format = GetTextureFormatManagerRef().FindTextureFormat(Name);
	if (!Format || !Format->CanDecodeFormat(PixelFormat))
	{
		Error = TEXT("Native BC decoder unavailable");
		return false;
	}
	if (!Format->DecodeImage(Width,
	        Height,
	        1,
	        PixelFormat,
	        bSRGB,
	        Name,
	        FSharedBuffer::MakeView(Bytes.GetData(), Bytes.Num()),
	        Image,
	        TEXT("RE2UE")))
	{
		Error = TEXT("Native BC decode failed");
		return false;
	}
	// Decoded values retain their original encoding; metadata controls later interpretation.
	Image.GammaSpace = bSRGB ? EGammaSpace::sRGB : EGammaSpace::Linear;
	return true;
}
