#include "REFormats.h"
#include "REBinaryReader.h"

bool RE2UE::ReadTex(TConstArrayView<uint8> Bytes, const FString& Source, FRETexture& Out, FString& Error)
{
	constexpr uint32 DD2TexVersion = 760230703;
	// On-disk DXGI identifiers; do not confuse these with UE's EPixelFormat values.
	enum class EDxgiFormat : uint32
	{
		BC1Unorm = 71,
		BC1UnormSRGB = 72,
		BC4Unorm = 80,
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
	if (R.Read<uint32>(0, TEXT("magic")) != 0x00584554 || R.Read<uint32>(4, TEXT("version")) != DD2TexVersion)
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
	int32 BlockSize = 16;
	switch (Format)
	{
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
	for (int32 Mip = 0; Mip < TableBytes / 16; ++Mip)
	{
		const uint64 Header = 40 + Mip * 16;
		const uint64 Offset = R.Read<uint64>(Header, TEXT("mip offset"));
		const uint32 Pitch = R.Read<uint32>(Header + 8, TEXT("mip row pitch")),
		             Size = R.Read<uint32>(Header + 12, TEXT("mip size"));
		const int32 Width = FMath::Max(1, Texture.Width >> Mip), Height = FMath::Max(1, Texture.Height >> Mip);
		const int32 Row = ((Width + 3) / 4) * BlockSize, Rows = (Height + 3) / 4;
		if (!R.Range(Offset, Size, 1, TEXT("mip data")))
		{
			return false;
		}
		if (Pitch < uint32(Row) || uint64(Pitch) * Rows > Size)
		{
			return R.Fail(TEXT("mip pitch/size"), Header, TEXT("incomplete BC rows"));
		}
		if (Mip == 0)
		{
			Texture.Blocks.SetNumUninitialized(Row * Rows);
			for (int32 Y = 0; Y < Rows; ++Y)
			{
				FMemory::Memcpy(Texture.Blocks.GetData() + Y * Row, Bytes.GetData() + Offset + uint64(Y) * Pitch, Row);
			}
		}
	}
	Out = MoveTemp(Texture);
	return true;
}
