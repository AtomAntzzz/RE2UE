#include "REFormats.h"
#include "REBinaryReader.h"
#include "HAL/PlatformProcess.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/Paths.h"

namespace
{
	bool DecodeGDeflate(TConstArrayView<uint8> Bytes, uint32 ExpectedSize, TArray<uint8>& Out, const FString& Source, FString& Error)
	{
		FREBinaryReader R(Bytes, Source, Error);
		if (!R.Range(0, 8, 1, TEXT("GDeflate header"))) return false;
		const uint32 Tiles = R.Read<uint16>(2, TEXT("GDeflate tile count"));
		const uint32 Flags = R.Read<uint32>(4, TEXT("GDeflate tile size"));
		const uint32 LastSize = (Flags >> 2) & 0x3ffff;
		if (R.Read<uint16>(0, TEXT("GDeflate magic")) != 0xfb04 || !Tiles || (Flags & 3) != 1 ||
		    (Flags >> 20) || LastSize > 65536 || uint64(Tiles) * 65536 - (LastSize ? 65536 - LastSize : 0) != ExpectedSize ||
		    uint64(Tiles) * 65536 > MAX_int32)
			return R.Fail(TEXT("GDeflate header"), 0, TEXT("invalid tile layout or decompressed length"));
		if (!R.Range(8, Tiles, 4, TEXT("GDeflate tile table"))) return false;
		const uint64 Payload = 8 + uint64(Tiles) * 4;
		for (uint32 I = 0; I < Tiles; ++I)
		{
			const uint32 Start = I ? R.Read<uint32>(8 + I * 4, TEXT("tile start")) : 0;
			const uint64 End = I + 1 < Tiles ? R.Read<uint32>(12 + I * 4, TEXT("next tile")) : uint64(Start) + R.Read<uint32>(8, TEXT("last tile size"));
			if (End <= Start || !R.Range(Payload + Start, End - Start, 1, TEXT("GDeflate tile")))
				return R.Fail(TEXT("GDeflate tile"), Payload + Start, TEXT("invalid compressed tile range"));
		}
		using FDecode = int (*)(uint8*, size_t, const uint8*, size_t);
		static void* Handle = FPlatformProcess::GetDllHandle(*(IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Source/ThirdParty/GDeflate/Win64/pragmata_gdeflate_x64.dll")));
		static FDecode Decode = Handle ? reinterpret_cast<FDecode>(FPlatformProcess::GetDllExport(Handle, TEXT("pragmata_gdeflate_decompress"))) : nullptr;
		if (!Decode) return R.Fail(TEXT("GDeflate decoder"), 0, TEXT("bundled Win64 decoder is unavailable"));
		Out.SetNumUninitialized(Tiles * 65536);
		if (Decode(Out.GetData(), Out.Num(), Bytes.GetData(), Bytes.Num()) != 1)
			return R.Fail(TEXT("GDeflate payload"), 0, TEXT("decompression failed"));
		Out.SetNum(ExpectedSize, EAllowShrinking::No);
		return true;
	}
}

bool RE2UE::ReadTex(TConstArrayView<uint8> Bytes, const FString& Source, FRETexture& Out, FString& Error)
{
	constexpr uint32 DD2TexVersion = 760230703;
	constexpr uint32 CurrentDD2TexVersion = 251211553;
	// On-disk DXGI identifiers; do not confuse these with UE's EPixelFormat values.
	enum class EDxgiFormat : uint32
	{
		RGBA16Float = 10,
		RGBA8Unorm = 28,
		RGBA8UnormSRGB = 29,
		R8Unorm = 61,
		BC1Unorm = 71,
		BC1UnormSRGB = 72,
		BC3Unorm = 77,
		BC3UnormSRGB = 78,
		BC4Unorm = 80,
		BC5Unorm = 83,
		BC6Unsigned = 95,
		BC6Signed = 96,
		BC7Unorm = 98,
		BC7UnormSRGB = 99
	};
	// Header: width=8, height=10, depth=12, images=14, mip table bytes=15, format=16.
	// 16-byte mip records start at 40: data offset=0, row pitch=8, data bytes=12.
	FREBinaryReader R(Bytes, Source, Error);
	if (!R.Range(0, 40, 1, TEXT("header")))
	{
		return false;
	}
	const uint32 Version = R.Read<uint32>(4, TEXT("version"));
	const bool bChunkVersion = Version == 241106027 || Version == 251111100;
	if (R.Read<uint32>(0, TEXT("magic")) != 0x00584554 ||
	    (Version != DD2TexVersion && Version != CurrentDD2TexVersion && Version != 143221013 && !bChunkVersion))
	{
		return R.Fail(TEXT("header"), 0, TEXT("unsupported TEX profile"));
	}
	FRETexture Texture;
	Texture.Width = R.Read<uint16>(8, TEXT("width"));
	Texture.Height = R.Read<uint16>(10, TEXT("height"));
	const uint8 Images = R.Read<uint8>(14, TEXT("images")), TableBytes = R.Read<uint8>(15, TEXT("mip table size"));
	if (!Texture.Width || !Texture.Height || R.Read<uint16>(12, TEXT("depth")) != 1 || Images != 1 || !TableBytes ||
	    TableBytes % 16)
	{
		return R.Fail(TEXT("dimensions"), 8, TEXT("only nonempty 2D single-image textures are supported"));
	}
	const EDxgiFormat Format = static_cast<EDxgiFormat>(R.Read<uint32>(16, TEXT("DXGI format")));
	int32 BlockSize = 16, BlockWidth = 4;
	switch (Format)
	{
	case EDxgiFormat::RGBA16Float:
		Texture.Format = PF_FloatRGBA;
		BlockSize = 8;
		BlockWidth = 1;
		break;
	case EDxgiFormat::R8Unorm:
		Texture.Format = PF_G8;
		BlockSize = 1;
		BlockWidth = 1;
		break;
	case EDxgiFormat::RGBA8Unorm:
	case EDxgiFormat::RGBA8UnormSRGB:
		Texture.Format = PF_R8G8B8A8;
		Texture.bSRGB = Format == EDxgiFormat::RGBA8UnormSRGB;
		BlockSize = 4;
		BlockWidth = 1;
		break;
	case EDxgiFormat::BC1Unorm:
	case EDxgiFormat::BC1UnormSRGB:
		Texture.Format = PF_DXT1;
		Texture.bSRGB = Format == EDxgiFormat::BC1UnormSRGB;
		BlockSize = 8;
		break;
	case EDxgiFormat::BC4Unorm:
		Texture.Format = PF_BC4;
		BlockSize = 8;
		break;
	case EDxgiFormat::BC3Unorm:
	case EDxgiFormat::BC3UnormSRGB:
		Texture.Format = PF_DXT5;
		Texture.bSRGB = Format == EDxgiFormat::BC3UnormSRGB;
		break;
	case EDxgiFormat::BC5Unorm:
		Texture.Format = PF_BC5;
		break;
	case EDxgiFormat::BC6Unsigned:
	case EDxgiFormat::BC6Signed:
		Texture.Format = PF_BC6H;
		Texture.bSignedBC6 = Format == EDxgiFormat::BC6Signed;
		break;
	case EDxgiFormat::BC7Unorm:
	case EDxgiFormat::BC7UnormSRGB:
		Texture.Format = PF_BC7;
		Texture.bSRGB = Format == EDxgiFormat::BC7UnormSRGB;
		break;
	default:
		return R.Fail(TEXT("DXGI format"), 16, TEXT("unsupported texture encoding"));
	}
	if (!R.Range(40, TableBytes, 1, TEXT("mip table")))
	{
		return false;
	}
	const uint64 TableEnd = 40 + TableBytes;
	const uint32 MipCount = TableBytes / 16;
	const uint64 Payload = TableEnd + MipCount * 8;
	bool bChunked = bChunkVersion && Payload <= uint64(Bytes.Num());
	uint64 PhysicalEnd = Payload, LogicalEnd = TableEnd;
	for (uint32 Mip = 0; bChunkVersion && Mip < MipCount; ++Mip)
	{
		const uint64 H = 40 + Mip * 16;
		const uint64 Offset = R.Read<uint64>(H, TEXT("logical mip offset"));
		const uint32 Size = R.Read<uint32>(H + 12, TEXT("logical mip size"));
		if (Offset != LogicalEnd) return R.Fail(TEXT("logical mip offset"), H, TEXT("noncontiguous mip layout"));
		LogicalEnd += Size;
		if (bChunked)
		{
			const uint32 Stored = R.Read<uint32>(TableEnd + Mip * 8, TEXT("stored mip size"));
			const uint32 Relative = R.Read<uint32>(TableEnd + Mip * 8 + 4, TEXT("stored mip offset"));
			bChunked = Stored > 0 && Payload + Relative == PhysicalEnd && PhysicalEnd + Stored <= uint64(Bytes.Num());
			PhysicalEnd += Stored;
		}
	}
	bChunked &= PhysicalEnd == uint64(Bytes.Num());
	// PRAGMATA/Onimusha samples also contain the exact contiguous raw layout.
	if (bChunkVersion && !bChunked && !(Version == 251111100 && LogicalEnd == uint64(Bytes.Num())))
		return R.Fail(TEXT("physical mip layout"), TableEnd, TEXT("neither a complete chunk table nor the observed raw layout"));
	for (int32 Mip = 0; Mip < TableBytes / 16; ++Mip)
	{
		const uint64 Header = 40 + Mip * 16;
		const uint64 Offset = R.Read<uint64>(Header, TEXT("mip offset"));
		const uint32 Pitch = R.Read<uint32>(Header + 8, TEXT("mip row pitch")),
		             Size = R.Read<uint32>(Header + 12, TEXT("mip size"));
		const int32 Width = FMath::Max(1, Texture.Width >> Mip), Height = FMath::Max(1, Texture.Height >> Mip);
		const int32 Row = ((Width + BlockWidth - 1) / BlockWidth) * BlockSize,
		            Rows = (Height + BlockWidth - 1) / BlockWidth;
		const uint32 StoredSize = bChunked ? R.Read<uint32>(TableEnd + Mip * 8, TEXT("stored mip size")) : Size;
		const uint64 PhysicalOffset = bChunked ? Payload + R.Read<uint32>(TableEnd + Mip * 8 + 4, TEXT("stored mip offset")) : Offset;
		if (!R.Range(PhysicalOffset, StoredSize, 1, TEXT("mip data")))
		{
			return false;
		}
		if (Pitch < uint32(Row) || uint64(Pitch) * Rows > Size)
		{
			return R.Fail(TEXT("mip pitch/size"), Header, TEXT("incomplete texture rows"));
		}
		if (Mip == 0)
		{
			TArray<uint8> Decoded;
			const uint8* Pixels = Bytes.GetData() + PhysicalOffset;
			if (bChunked && StoredSize != Size)
			{
				if (!DecodeGDeflate(Bytes.Slice(PhysicalOffset, StoredSize), Size, Decoded, Source, Error)) return false;
				Pixels = Decoded.GetData();
			}
			Texture.Blocks.SetNumUninitialized(Row * Rows);
			for (int32 Y = 0; Y < Rows; ++Y)
			{
				FMemory::Memcpy(Texture.Blocks.GetData() + Y * Row, Pixels + uint64(Y) * Pitch, Row);
			}
		}
	}
	Out = MoveTemp(Texture);
	return true;
}
