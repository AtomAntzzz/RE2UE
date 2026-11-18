#include "Formats/REFormats.h"
#include "Import/RETextureDecoder.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

namespace
{
	TArray<uint8> RGBA8Fixture(uint32 Version, uint32 Format)
	{
		TArray<uint8> Bytes;
		Bytes.SetNumZeroed(100);
		auto Write = [&Bytes](int32 Offset, auto Value)
		{
			FMemory::Memcpy(Bytes.GetData() + Offset, &Value, sizeof(Value));
		};
		Write(0, uint32(0x00584554));
		Write(4, Version);
		Write(8, uint16(2));
		Write(10, uint16(2));
		Write(12, uint16(1));
		Write(14, uint8(1));
		Write(15, uint8(32));
		Write(16, Format);
		Write(40, uint64(72));
		Write(48, uint32(12));
		Write(52, uint32(24));
		Write(56, uint64(96));
		Write(64, uint32(4));
		Write(68, uint32(4));
		// Two RGBA pixels per row, four padding bytes, then a 1x1 mip.
		const uint8 Pixels[] = {10, 20, 30, 40, 50, 60, 70, 80, 238, 238, 238, 238,
		    90, 100, 110, 120, 130, 140, 150, 160, 238, 238, 238, 238, 1, 2, 3, 4};
		FMemory::Memcpy(Bytes.GetData() + 72, Pixels, sizeof(Pixels));
		return Bytes;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureRGBA8PixelsTest,
    "RE2UE.Formats.RGBA8.PixelsAndRows",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureRGBA8PixelsTest::RunTest(const FString&)
{
	for (uint32 Version : {760230703u, 251211553u})
	{
		for (uint32 Format : {28u, 29u})
		{
			const auto Bytes = RGBA8Fixture(Version, Format);
			FRETexture Texture;
			FString Error;
			if (!TestTrue(TEXT("Read uncompressed RGBA8 with padded rows and a second mip"),
			        RE2UE::ReadTex(Bytes, TEXT("RGBA8.tex"), Texture, Error)))
			{
				AddError(Error);
				return false;
			}
			TestEqual(TEXT("RGBA source pixel format"), Texture.Format, PF_R8G8B8A8);
			TestEqual(TEXT("DXGI29 records sRGB, DXGI28 records linear"), Texture.bSRGB, Format == 29);
			TestEqual(TEXT("Only packed top mip pixels retained"), Texture.Blocks.Num(), 16);
			FImage Image;
			if (!TestTrue(TEXT("Decode RGBA8 through the existing texture import entry point"),
			        RE2UE::DecodeBC(Texture.Blocks, Texture.Width, Texture.Height, Texture.Format, Texture.bSRGB, Image, Error, Texture.bSignedBC6)))
			{
				AddError(Error);
				return false;
			}
			TestEqual(TEXT("Width"), Image.SizeX, 2);
			TestEqual(TEXT("Height"), Image.SizeY, 2);
			TestEqual(TEXT("Decoded image uses UE BGRA order"), Image.Format, ERawImageFormat::BGRA8);
			TestEqual(TEXT("Decode retains requested gamma metadata"), Image.GammaSpace, Format == 29 ? EGammaSpace::sRGB : EGammaSpace::Linear);
			const uint8 Expected[] = {30, 20, 10, 40, 70, 60, 50, 80, 110, 100, 90, 120, 150, 140, 130, 160};
			if (TestEqual(TEXT("Decoded byte count"), Image.RawData.Num(), int64(UE_ARRAY_COUNT(Expected))))
			{
				for (int32 I = 0; I < UE_ARRAY_COUNT(Expected); ++I)
				{
					TestEqual(FString::Printf(TEXT("Exact BGRA byte %d without gamma conversion"), I), Image.RawData[I], Expected[I]);
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureRGBA8InvalidTest,
    "RE2UE.Formats.RGBA8.RejectInvalidInput",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureRGBA8InvalidTest::RunTest(const FString&)
{
	const auto Valid = RGBA8Fixture(251211553, 28);
	FRETexture Texture;
	FString Error;
	TestFalse(TEXT("Truncated lower mip is rejected even though mip zero is complete"),
	    RE2UE::ReadTex(MakeArrayView(Valid).Left(99), TEXT("truncated.tex"), Texture, Error));
	auto Invalid = Valid;
	Invalid[48] = 7;
	TestFalse(TEXT("Row pitch smaller than RGBA pixels is rejected"),
	    RE2UE::ReadTex(Invalid, TEXT("pitch.tex"), Texture, Error));
	Invalid = Valid;
	Invalid[52] = 23;
	TestFalse(TEXT("Mip size missing one padded row byte is rejected"),
	    RE2UE::ReadTex(Invalid, TEXT("size.tex"), Texture, Error));
	Invalid = Valid;
	Invalid[14] = 2;
	TestFalse(TEXT("Array declaration without a complete second image table is rejected"), RE2UE::ReadTex(Invalid, TEXT("array.tex"), Texture, Error));
	FImage Image;
	const uint8 Pixels[] = {1, 2, 3, 4, 5};
	TestFalse(TEXT("Short RGBA pixel is rejected"),
	    RE2UE::DecodeBC(MakeArrayView(Pixels).Left(3), 1, 1, PF_R8G8B8A8, false, Image, Error, false));
	TestFalse(TEXT("Trailing RGBA byte is rejected"),
	    RE2UE::DecodeBC(Pixels, 1, 1, PF_R8G8B8A8, false, Image, Error, false));
	TestFalse(TEXT("Wrong RGBA dimensions are rejected"),
	    RE2UE::DecodeBC(MakeArrayView(Pixels).Left(4), 2, 1, PF_R8G8B8A8, false, Image, Error, false));
	TestFalse(TEXT("Empty RGBA dimensions are rejected"),
	    RE2UE::DecodeBC(MakeArrayView(Pixels).Left(4), 0, 1, PF_R8G8B8A8, false, Image, Error, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureRGBA8CurrentSamplesTest,
    "RE2UE.Formats.RGBA8.CurrentDD2Samples",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureRGBA8CurrentSamplesTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Current DD2 source root explicitly configured"), Root.IsEmpty()))
	{
		return false;
	}
	// Independently read with Python struct: the 8x8 normal has 256-byte padded rows.
	struct FSample
	{
		const TCHAR* Path;
		int32 Size;
		FColor FirstPixel;
	};
	const FSample Samples[] = {
	    {TEXT("systems/rendering/nullnormal.tex.251211553"), 8, FColor(127, 127, 254, 0)},
	    {TEXT("character/ch/ch70_000/ch70_000_tentacle_atoc.tex.251211553"), 256, FColor(0, 255, 221, 147)}};
	for (const FSample& Sample : Samples)
	{
		const FString Path = Root / TEXT("natives/stm") / Sample.Path;
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Load actual RGBA8 texture: ") + Path, FFileHelper::LoadFileToArray(Bytes, *Path)))
		{
			return false;
		}
		FRETexture Texture;
		FString Error;
		if (!TestTrue(TEXT("Read actual NormalMap/ATOC texture"), RE2UE::ReadTex(Bytes, Path, Texture, Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("Actual texture width"), Texture.Width, Sample.Size);
		TestEqual(TEXT("Actual texture height"), Texture.Height, Sample.Size);
		TestEqual(TEXT("Actual DXGI28 texture is RGBA8"), Texture.Format, PF_R8G8B8A8);
		TestFalse(TEXT("NormalMap/ATOC data remains linear"), Texture.bSRGB);
		TestEqual(TEXT("File row padding removed"), Texture.Blocks.Num(), Sample.Size * Sample.Size * 4);
		FImage Image;
		if (!TestTrue(TEXT("Decode actual RGBA8 import payload"),
		        RE2UE::DecodeBC(Texture.Blocks, Texture.Width, Texture.Height, Texture.Format, false, Image, Error, Texture.bSignedBC6)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("Independent first pixel preserves all four channels"), Image.AsBGRA8()[0], Sample.FirstPixel);
	}
	return true;
}
