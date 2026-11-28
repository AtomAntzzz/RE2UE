#include "REFormats.h"
#include "REBinaryReader.h"
#include "Misc/Paths.h"

bool RE2UE::ReadMdf(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FREMaterial>& Out, FString& Error)
{
	// DD2 MDF40: 16-byte header, followed by 100-byte material records.
	// Record offsets: name=0, value bytes=12, property count=16, texture count=20,
	// flags=40, property table=52, texture table=60, value data=76, master path=84.
	// Property records are 24 bytes (name=0, value offset=16, uint16 float count=20,
	// uint16 flags=22). The flags do not extend the value count.
	// texture records are 32 bytes (slot name=0, texture path=16).
	FREBinaryReader R(Bytes, Source, Error);
	if (!R.Range(0, 16, 1, TEXT("header")))
	{
		return false;
	}
	if (R.Read<uint32>(0, TEXT("magic")) != 0x0046444d || R.Read<uint16>(4, TEXT("version")) != 1)
	{
		return R.Fail(TEXT("header"), 0, TEXT("expected MDF magic and internal version 1"));
	}
	// The source may include platform and language extensions after the MDF version.
	FString Version;
	FPaths::GetCleanFilename(Source).Split(TEXT(".mdf2."), nullptr, &Version, ESearchCase::IgnoreCase, ESearchDir::FromEnd);
	int32 End;
	if (Version.FindChar(TEXT('.'), End)) Version.LeftInline(End);
	const bool bMdf10 = Version == TEXT("10"), bMdf51 = Version == TEXT("51");
	if (!bMdf10 && !bMdf51 && Version != TEXT("32") && Version != TEXT("40") && Version != TEXT("45"))
	{
		return R.Fail(TEXT("MDF version"), 0, TEXT("expected .mdf2.10, .32, .40, .45 or .51"));
	}
	const uint32 TextureStride = bMdf10 ? 24 : 32;
	const uint16 Count = R.Read<uint16>(6, TEXT("material count"));
	uint32 RecordSize = bMdf10 ? 64 : 100, PointerShift = 0, CountShift = 0;
	// The first texture table identifies which of the two observed MDF51 record sizes is present.
	if (bMdf51 && Count)
	{
		if (!R.Range(16, 108, 1, TEXT("MDF51 layout"))) return false;
		const bool bLayout104 = R.Read<uint64>(16 + 64, TEXT("104-byte texture table")) == 16 + uint64(Count) * 104;
		const bool bLayout108 = R.Read<uint64>(16 + 68, TEXT("108-byte texture table")) == 16 + uint64(Count) * 108;
		if (bLayout104 == bLayout108)
		{
			return R.Fail(TEXT("MDF51 layout"), 16, TEXT("unknown or ambiguous material record layout"));
		}
		RecordSize = bLayout104 ? 104 : 108;
		PointerShift = bLayout104 ? 4 : 8;
		CountShift = bLayout104 ? 4 : 0;
	}
	if (!R.Range(16, Count, RecordSize, TEXT("material table")))
	{
		return false;
	}
	TArray<FREMaterial> Materials;
	for (uint32 I = 0; I < Count; ++I)
	{
		const uint64 H = 16 + I * RecordSize;
		FREMaterial Material;
		Material.DefinitionSource = Source;
		Material.Name = R.String(R.Read<uint64>(H, TEXT("material name pointer")), true, TEXT("material name"));
		Material.Master = R.String(R.Read<uint64>(H + (bMdf10 ? 56 : 84 + PointerShift), TEXT("master pointer")), true, TEXT("master path"));
		Material.Flags = R.Read<uint32>(H + (bMdf10 ? 28 : 40 + CountShift), TEXT("flags"));
		const uint32 Properties = R.Read<uint32>(H + 16, TEXT("property count")), Textures = R.Read<uint32>(H + 20 + CountShift, TEXT("texture count"));
		const uint64 PropTable = R.Read<uint64>(H + (bMdf10 ? 32 : 52 + PointerShift), TEXT("property table")), TexTable = R.Read<uint64>(H + (bMdf10 ? 40 : 60 + PointerShift), TEXT("texture table")),
		             PropData = R.Read<uint64>(H + (bMdf10 ? 48 : 76 + PointerShift), TEXT("property data"));
		const uint32 PropSize = R.Read<uint32>(H + 12, TEXT("property data length"));
		if (!R.Range(PropTable, Properties, 24, TEXT("properties")) || !R.Range(TexTable, Textures, TextureStride, TEXT("textures")) || !R.Range(PropData, PropSize, 1, TEXT("property values")))
		{
			return false;
		}
		for (uint32 J = 0; J < Properties && R.Ok(); ++J)
		{
			const uint64 P = PropTable + J * 24;
			FString Name = R.String(R.Read<uint64>(P, TEXT("property name pointer")), true, TEXT("property name"));
			const uint32 Offset = R.Read<uint32>(P + (bMdf10 ? 20 : 16), TEXT("property offset"));
			const uint32 Floats = bMdf10 ? R.Read<uint32>(P + 16, TEXT("property length")) : R.Read<uint16>(P + 20, TEXT("property length"));
			if (Offset > PropSize || Floats > (PropSize - Offset) / 4)
			{
				return R.Fail(TEXT("property values"), P, TEXT("outside material value block"));
			}
			TArray<float> Values;
			for (uint32 K = 0; K < Floats; ++K)
			{
				const float V = R.Read<float>(PropData + Offset + K * 4, TEXT("property value"));
				if (!FMath::IsFinite(V))
				{
					return R.Fail(TEXT("property value"), P, TEXT("nonfinite number"));
				}
				Values.Add(V);
			}
			Material.Parameters.Add(Name, MoveTemp(Values));
		}
		for (uint32 J = 0; J < Textures && R.Ok(); ++J)
		{
			const uint64 P = TexTable + J * TextureStride;
			FString Slot = R.String(R.Read<uint64>(P, TEXT("texture slot pointer")), true, TEXT("texture slot"));
			FString Path = R.String(R.Read<uint64>(P + 16, TEXT("texture path pointer")), true, TEXT("texture path"));
			Path.ReplaceInline(TEXT("\\"), TEXT("/"));
			Path.ReplaceInline(TEXT("@"), TEXT(""));
			if (Path.StartsWith(TEXT("/")) || Path.Contains(TEXT(":")) || Path.Contains(TEXT("..")))
			{
				return R.Fail(TEXT("texture path"), P, TEXT("path outside source root"));
			}
			Material.Textures.Add(Slot, Path);
		}
		if (!R.Ok())
		{
			return false;
		}
		Materials.Add(MoveTemp(Material));
	}
	Out = MoveTemp(Materials);
	return true;
}
