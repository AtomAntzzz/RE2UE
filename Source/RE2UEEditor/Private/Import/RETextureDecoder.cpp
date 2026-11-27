#include "RETextureDecoder.h"
#include "Formats/REFormats.h"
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
	if (PixelFormat == PF_G8 || PixelFormat == PF_FloatRGBA || PixelFormat == PF_A32B32G32R32F)
	{
		const ERawImageFormat::Type Format = PixelFormat == PF_G8 ? ERawImageFormat::G8 :
		    PixelFormat == PF_FloatRGBA ? ERawImageFormat::RGBA16F : ERawImageFormat::RGBA32F;
		const int32 PixelBytes = ERawImageFormat::GetBytesPerPixel(Format);
		if (Width <= 0 || Height <= 0 || int64(Width) * Height * PixelBytes != Bytes.Num())
		{
			Error = TEXT("Invalid raw texture dimensions or pixel length");
			return false;
		}
		Image.Init(Width, Height, Format,
		    PixelFormat == PF_G8 && bSRGB ? EGammaSpace::sRGB : EGammaSpace::Linear);
		FMemory::Memcpy(Image.RawData.GetData(), Bytes.GetData(), Bytes.Num());
		return true;
	}
	if (PixelFormat == PF_R8G8B8A8 || PixelFormat == PF_R8G8)
	{
		const int32 Channels = PixelFormat == PF_R8G8 ? 2 : 4;
		if (Width <= 0 || Height <= 0 || int64(Width) * Height * Channels != Bytes.Num())
		{
			Error = TEXT("Invalid RG8/RGBA8 dimensions or pixel length");
			return false;
		}
		Image.Init(Width, Height, ERawImageFormat::BGRA8, bSRGB ? EGammaSpace::sRGB : EGammaSpace::Linear);
		auto Pixels = Image.AsBGRA8();
		for (int32 I = 0; I < Bytes.Num() / Channels; ++I)
		{
			Pixels[I] = FColor(Bytes[I * Channels], Bytes[I * Channels + 1], Channels == 4 ? Bytes[I * Channels + 2] : 0, Channels == 4 ? Bytes[I * Channels + 3] : 255);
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

bool RE2UE::DecodeTexture(const FRETexture& Texture, bool bSRGB, FImage& Image, FString& Error)
{
	const int32 Slices = Texture.Depth * Texture.Images;
	const int32 SliceBytes = Texture.Blocks.Num() / Slices;
	for (int32 S = 0; S < Slices; ++S)
	{
		FImage Slice;
		if (!DecodeBC(MakeArrayView(Texture.Blocks).Slice(S * SliceBytes, SliceBytes), Texture.Width, Texture.Height, Texture.Format, bSRGB, Slice, Error, Texture.bSignedBC6))
		{
			return false;
		}
		if (Slices == 1)
		{
			Image = MoveTemp(Slice);
			return true;
		}
		if (S == 0)
		{
			Image.Init(Texture.Width, Texture.Height, Slices, Slice.Format, Slice.GammaSpace);
		}
		FMemory::Memcpy(Image.RawData.GetData() + S * Slice.RawData.Num(), Slice.RawData.GetData(), Slice.RawData.Num());
	}
	return true;
}
