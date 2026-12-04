#include "REDependencyReader.h"
#include "REBinaryReader.h"

bool RE2UE::ReadMeshMaterialNames(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FString>& Names, FString& Error)
{
	FREBinaryReader Reader(Bytes, Source, Error);
	if (!Reader.Range(0, 12, 1, TEXT("mesh header")))
	{
		return false;
	}
	const uint32 Magic = Reader.Read<uint32>(0, TEXT("magic"));
	if (Magic == 0x384d5453)
	{
		const bool bRE4 = Source.EndsWith(TEXT(".stmesh.221108255"));
		const bool bKnown = bRE4 || Source.EndsWith(TEXT(".stmesh.241111606")) || Source.EndsWith(TEXT(".stmesh.260209350")) || Source.EndsWith(TEXT(".stmesh.251008524"));
		const uint32 Buffer = Reader.Read<uint32>(12, TEXT("STM8 buffer descriptor"));
		if (!bKnown || Reader.Read<uint32>(4, TEXT("STM8 reserved")) || Reader.Read<uint32>(8, TEXT("STM8 runtime offset")) != 16 || Buffer < 16u + (bRE4 ? 0x470u : 0x480u))
			return Reader.Fail(TEXT("STM8 header"), 0, TEXT("unsupported STM8 material profile"));
		if (!Reader.Range(16, Buffer - 16, 1, TEXT("STM8 runtime metadata"))) return false;
		FREBinaryReader Runtime(Bytes.Slice(16, int32(Buffer - 16)), Source + TEXT(" [STM8 runtime]"), Error);
		const uint8 Count = Runtime.Read<uint8>(0x42, TEXT("material count"));
		const uint64 Table = Runtime.Read<uint64>(0x68, TEXT("material names"));
		if (!Count || !Runtime.Range(Table, Count, 8, TEXT("material names"))) return Runtime.Fail(TEXT("material names"), Table, TEXT("missing material names"));
		TArray<FString> Parsed;
		for (uint32 I = 0; I < Count; ++I)
		{
			FString Name = Runtime.String(Runtime.Read<uint64>(Table + I * 8, TEXT("material name pointer")), true, TEXT("material name"));
			if (!Runtime.Ok()) return false;
			if (Name.IsEmpty() || Parsed.Contains(Name)) return Runtime.Fail(TEXT("material name"), Table + I * 8, TEXT("empty or duplicate material name"));
			Parsed.Add(MoveTemp(Name));
		}
		Names = MoveTemp(Parsed);
		return true;
	}
	const uint32 Version = Reader.Read<uint32>(4, TEXT("version"));
	const bool bMply = Magic == 0x594c504d;
	const bool bDmc5 = Version == 386270720;
	const bool bLegacyRE4 = Version == 220822879;
	const bool bCurrent = Version == 251205828 || Version == 240704828 || Version == 250203152 || Version == 250707828 || Version == 250904410;
	if ((Magic != 0x4853454d && !bMply) || (Version != 230517984 && !bDmc5 && !bLegacyRE4 && !bCurrent) || (bMply && !bCurrent))
	{
		return Reader.Fail(TEXT("mesh header"), 0, TEXT("unsupported MESH/MPLY version"));
	}
	if (!Reader.Range(0, bDmc5 ? 128 : bCurrent ? 176 : bLegacyRE4 ? 168 : 144, 1, TEXT("mesh header")))
	{
		return false;
	}
	if (Reader.Read<uint32>(8, TEXT("file size")) != uint32(Bytes.Num()))
	{
		return Reader.Fail(TEXT("file size"), 8, TEXT("declared length differs from input"));
	}
	const uint32 NameCount = bDmc5 ? Reader.Read<uint16>(18, TEXT("name count")) : bCurrent ? Reader.Read<uint16>(20, TEXT("name count")) : Reader.Read<uint32>(20, TEXT("name count"));
	const uint64 MaterialIndices = Reader.Read<uint64>(bDmc5 ? 96 : bCurrent ? 128 : 112, TEXT("material names"));
	const uint64 NameTable = Reader.Read<uint64>(bDmc5 ? 120 : bCurrent ? 152 : bLegacyRE4 ? 144 : 136, TEXT("name table"));
	uint32 MaterialCount = 0;
	if (bMply)
	{
		const uint64 BoneHeader = Reader.Read<uint64>(120, TEXT("bone header"));
		const uint32 BoneCount = BoneHeader ? Reader.Read<uint32>(BoneHeader, TEXT("bone count")) : 0;
		if (!Reader.Ok())
		{
			return false;
		}
		if (BoneCount > NameCount)
		{
			return Reader.Fail(TEXT("bone count"), BoneHeader, TEXT("exceeds name count"));
		}
		MaterialCount = NameCount - BoneCount;
	}
	else
	{
		const uint64 Main = Reader.Read<uint64>(bDmc5 ? 24 : bCurrent ? 48 : 32, TEXT("LOD header"));
		if ((bDmc5 || bLegacyRE4 || Version == 250707828 || Version == 250904410) && !Main && !NameCount && !MaterialIndices &&
		    Reader.Read<uint64>(bDmc5 ? 40 : bLegacyRE4 ? 48 : 64, TEXT("occlusion LOD")) && !Reader.Read<uint64>(bDmc5 ? 48 : bLegacyRE4 ? 104 : 120, TEXT("bone header")))
		{
			Names = {TEXT("Occlusion")};
			return Reader.Ok();
		}
		if (!Reader.Range(Main, 2, 1, TEXT("LOD header")))
		{
			return false;
		}
		MaterialCount = Reader.Read<uint8>(Main + 1, TEXT("material count"));
	}
	if (!Reader.Range(NameTable, NameCount, 8, TEXT("name table")) || !Reader.Range(MaterialIndices, MaterialCount, 2, TEXT("material name indices")))
	{
		return false;
	}
	TArray<FString> Parsed;
	Parsed.Reserve(MaterialCount);
	for (uint32 I = 0; I < MaterialCount; ++I)
	{
		const uint64 IndexOffset = MaterialIndices + uint64(I) * 2;
		const uint16 Index = Reader.Read<uint16>(IndexOffset, TEXT("name index"));
		if (Index >= NameCount)
		{
			return Reader.Fail(TEXT("name index"), IndexOffset, TEXT("outside name table"));
		}
		Parsed.Add(Reader.String(Reader.Read<uint64>(NameTable + uint64(Index) * 8, TEXT("name pointer")), false, TEXT("material name")));
		if (!Reader.Ok())
		{
			return false;
		}
	}
	Names = MoveTemp(Parsed);
	return true;
}

bool RE2UE::ReadResourceReferences(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FString>& References, FString& Error)
{
	FREBinaryReader Header(Bytes, Source, Error);
	if (!Header.Range(0, 4, 1, TEXT("resource header")))
	{
		return false;
	}
	const uint32 Magic = Header.Read<uint32>(0, TEXT("magic"));
	const bool bScene = Magic == 0x004e4353;
	if (Magic != 0x00424650 && !bScene)
	{
		return Header.Fail(TEXT("resource header"), 0, TEXT("unsupported PFB/SCN magic"));
	}
	const bool bInlinePaths = !bScene && (Source.EndsWith(TEXT(".pfb.16")) || Source.EndsWith(TEXT(".pfb.16.x64")));
	const uint32 HeaderSize = bScene ? 64 : bInlinePaths ? 40 : 56;
	if (!Header.Range(0, HeaderSize, 1, TEXT("resource header")))
	{
		return false;
	}
	// PFB18 / SCN21 resource strings precede RSZ object data. Callers may
	// supply only this metadata prefix, as the material resolver already does.
	const uint32 Count = Header.Read<uint32>(8, TEXT("resource count"));
	const uint64 Table = Header.Read<uint64>(bInlinePaths ? 24 : 32, TEXT("resource table"));
	const uint64 MetadataEnd = Header.Read<uint64>(HeaderSize - 8, TEXT("RSZ offset"));
	if (MetadataEnd < HeaderSize || MetadataEnd > uint64(Bytes.Num()))
	{
		return Header.Fail(TEXT("RSZ offset"), HeaderSize - 8, TEXT("invalid resource metadata extent"));
	}
	FREBinaryReader Reader(Bytes.Slice(0, int32(MetadataEnd)), Source, Error);
	if (!Reader.Range(Table, Count, bInlinePaths ? 2 : 8, TEXT("resource table")))
	{
		return false;
	}
	TArray<FString> Parsed;
	Parsed.Reserve(Count);
	uint64 Cursor = Table;
	for (uint32 I = 0; I < Count; ++I)
	{
		const uint64 Offset = bInlinePaths ? Cursor : Reader.Read<uint64>(Table + uint64(I) * 8, TEXT("resource pointer"));
		Parsed.Add(Reader.String(Offset, true, TEXT("resource path")));
		if (bInlinePaths) Cursor += (uint64(Parsed.Last().Len()) + 1) * 2;
		if (!Reader.Ok())
		{
			return false;
		}
	}
	References = MoveTemp(Parsed);
	return true;
}
