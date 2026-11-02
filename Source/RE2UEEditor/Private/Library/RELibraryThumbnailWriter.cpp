#include "RELibraryThumbnailWriter.h"
#include "Misc/ScopeExit.h"
THIRD_PARTY_INCLUDES_START
#include "Windows/AllowWindowsPlatformTypes.h"
#include "FreeImage.h"
#include "Windows/HideWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_END

bool RE2UE::EncodeLibraryThumbnail(const FImageView& Image, TArray<uint8>& Data, FString& Error)
{
	Data.Reset();
	Error.Reset();
	if (Image.SizeX <= 0 || Image.SizeY <= 0 || Image.NumSlices != 1 || !Image.RawData)
	{
		Error = NSLOCTEXT("RE2UE", "ThumbnailRequiresOneImage", "Thumbnail encoding requires one non-empty image.").ToString();
		return false;
	}
	FImage Converted;
	Image.CopyTo(Converted, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	FIBITMAP* Bitmap = FreeImage_Allocate(Image.SizeX, Image.SizeY, 32);
	if (!Bitmap)
	{
		Error = NSLOCTEXT("RE2UE", "ThumbnailAllocationFailed", "Cannot allocate the thumbnail image.").ToString();
		return false;
	}
	ON_SCOPE_EXIT
	{
		FreeImage_Unload(Bitmap);
	};
	for (int32 Y = 0; Y < Image.SizeY; ++Y)
	{
		FMemory::Memcpy(FreeImage_GetScanLine(Bitmap, Image.SizeY - Y - 1), Converted.RawData.GetData() + int64(Y) * Image.SizeX * 4, int64(Image.SizeX) * 4);
	}
	FIMEMORY* Memory = FreeImage_OpenMemory();
	if (!Memory)
	{
		Error = NSLOCTEXT("RE2UE", "ThumbnailMemoryFailed", "Cannot allocate the thumbnail encoding buffer.").ToString();
		return false;
	}
	ON_SCOPE_EXIT
	{
		FreeImage_CloseMemory(Memory);
	};
	BYTE* Bytes = nullptr;
	DWORD Size = 0;
	if (!FreeImage_SaveToMemory(FIF_JP2, Bitmap, Memory, JP2_DEFAULT) || !FreeImage_AcquireMemory(Memory, &Bytes, &Size) || Size == 0 || Size > MAX_int32)
	{
		Error = NSLOCTEXT("RE2UE", "ThumbnailEncodingFailed", "Cannot encode the rendered thumbnail as JP2.").ToString();
		return false;
	}
	Data.Append(Bytes, int32(Size));
	return true;
}
