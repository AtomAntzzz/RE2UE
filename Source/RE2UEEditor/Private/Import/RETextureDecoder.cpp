#include "RETextureDecoder.h"
#include "TextureFormatManager.h"
#include "Interfaces/ITextureFormat.h"
#include "Memory/SharedBuffer.h"
#define BCDEC_STATIC
#define BCDEC_IMPLEMENTATION
THIRD_PARTY_INCLUDES_START
#include "../../../ThirdParty/bcdec/bcdec.h"
THIRD_PARTY_INCLUDES_END

bool RE2UE::DecodeBC(TConstArrayView<uint8> Bytes,
    int32 Width,
    int32 Height,
    EPixelFormat PixelFormat,
    bool bSRGB,
    FImage& Image,
	FString& Error,
	bool bSignedBC6)
{
	if (PixelFormat == PF_G8 || PixelFormat == PF_FloatRGBA)
	{
		const int32 PixelBytes = PixelFormat == PF_G8 ? 1 : 8;
		if (Width <= 0 || Height <= 0 || int64(Width) * Height * PixelBytes != Bytes.Num())
		{
			Error = TEXT("Invalid raw texture dimensions or pixel length");
			return false;
		}
		Image.Init(Width, Height, PixelFormat == PF_G8 ? ERawImageFormat::G8 : ERawImageFormat::RGBA16F,
		    PixelFormat == PF_G8 && bSRGB ? EGammaSpace::sRGB : EGammaSpace::Linear);
		FMemory::Memcpy(Image.RawData.GetData(), Bytes.GetData(), Bytes.Num());
		return true;
	}
	if (PixelFormat == PF_R8G8B8A8)
	{
		if (Width <= 0 || Height <= 0 || Bytes.Num() % 4 != 0 || int64(Width) * Height != Bytes.Num() / 4)
		{
			Error = TEXT("Invalid RGBA8 dimensions or pixel length");
			return false;
		}
		Image.Init(Width, Height, ERawImageFormat::BGRA8, bSRGB ? EGammaSpace::sRGB : EGammaSpace::Linear);
		auto Pixels = Image.AsBGRA8();
		for (int32 I = 0; I < Bytes.Num() / 4; ++I)
		{
			Pixels[I] = FColor(Bytes[I * 4], Bytes[I * 4 + 1], Bytes[I * 4 + 2], Bytes[I * 4 + 3]);
		}
		return true;
	}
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
	case PF_DXT5:
		Name = TEXT("TFO_DXT5");
		BlockBytes = 16;
		break;
	case PF_BC5:
		Name = TEXT("TFO_BC5");
		BlockBytes = 16;
		break;
	case PF_BC6H:
		Name = TEXT("TFO_BC6H");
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
	if (bSignedBC6)
	{
		Image.Init(Width, Height, ERawImageFormat::RGBA16F, EGammaSpace::Linear);
		uint16* Pixels = reinterpret_cast<uint16*>(Image.RawData.GetData());
		const int32 BlocksX = (Width + 3) / 4;
		for (int32 Y = 0; Y < Height; Y += 4)
		{
			for (int32 X = 0; X < Width; X += 4)
			{
				uint16 RGB[48];
				bcdec_bc6h_half(Bytes.GetData() + ((Y / 4) * BlocksX + X / 4) * 16, RGB, 12, 1);
				for (int32 J = 0; J < FMath::Min(4, Height - Y); ++J)
				{
					for (int32 I = 0; I < FMath::Min(4, Width - X); ++I)
					{
						uint16* Dest = Pixels + ((Y + J) * Width + X + I) * 4;
						FMemory::Memcpy(Dest, RGB + (J * 4 + I) * 3, 6);
						Dest[3] = 0x3c00; // half-float 1.0 alpha
					}
				}
			}
		}
		return true;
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
	Image.GammaSpace = bSRGB && PixelFormat != PF_BC6H ? EGammaSpace::sRGB : EGammaSpace::Linear;
	return true;
}
