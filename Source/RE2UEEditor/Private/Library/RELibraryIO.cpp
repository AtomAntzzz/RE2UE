#include "RELibraryIO.h"
#include "FileUtilities/ZipArchiveReader.h"
#include "HAL/PlatformFileManager.h"
THIRD_PARTY_INCLUDES_START
#include "Windows/AllowWindowsPlatformTypes.h"
#include "FreeImage.h"
#include "Windows/HideWindowsPlatformTypes.h"
THIRD_PARTY_INCLUDES_END

bool RE2UE::ReadArchiveFile(const FString& Path, const FString& Member, TArray<uint8>& Data, FString& Error)
{
	IFileHandle* Handle = FPlatformFileManager::Get().GetPlatformFile().OpenRead(*Path);
	if (!Handle)
	{
		Error = TEXT("Cannot open archive: ") + Path;
		return false;
	}
	FZipArchiveReader Archive(Handle);
	if (!Archive.IsValid())
	{
		Error = TEXT("Invalid ZIP: ") + Path;
		return false;
	}
	if (!Archive.TryReadFile(Member, Data))
	{
		Error = TEXT("Cannot read ZIP member: ") + Member;
		return false;
	}
	return true;
}

bool RE2UE::DecodeThumbnail(TConstArrayView<uint8> Data, FImage& Image, FString& Error)
{
	if (Data.IsEmpty())
	{
		Error = TEXT("Empty thumbnail");
		return false;
	}
	FIMEMORY* Memory = FreeImage_OpenMemory(const_cast<BYTE*>(Data.GetData()), Data.Num());
	FIBITMAP* Source = FreeImage_LoadFromMemory(FIF_JP2, Memory, 0);
	FreeImage_CloseMemory(Memory);
	if (!Source)
	{
		Error = TEXT("Cannot decode JP2");
		return false;
	}
	FIBITMAP* Bitmap = FreeImage_ConvertTo32Bits(Source);
	FreeImage_Unload(Source);
	if (!Bitmap)
	{
		Error = TEXT("Cannot convert JP2 to BGRA8");
		return false;
	}
	Image.Init(FreeImage_GetWidth(Bitmap), FreeImage_GetHeight(Bitmap), ERawImageFormat::BGRA8, EGammaSpace::sRGB);
	for (int32 Y = 0; Y < Image.SizeY; ++Y)
	{
		FMemory::Memcpy(Image.RawData.GetData() + int64(Y) * Image.SizeX * 4,
		    FreeImage_GetScanLine(Bitmap, Image.SizeY - Y - 1),
		    Image.SizeX * 4);
	}
	FreeImage_Unload(Bitmap);
	return true;
}
