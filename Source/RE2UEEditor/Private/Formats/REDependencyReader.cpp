#include "REDependencyReader.h"
#include "REBinaryReader.h"

bool RE2UE::ReadMeshMaterialNames(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FString>& Names, FString& Error)
{
	FREBinaryReader Reader(Bytes, Source, Error);
	if (!Reader.Range(0, 144, 1, TEXT("mesh header")))
	{
		return false;
	}
	const uint32 Magic = Reader.Read<uint32>(0, TEXT("magic"));
	const uint32 Version = Reader.Read<uint32>(4, TEXT("version"));
	const bool bMply = Magic == 0x594c504d;
	const bool bCurrent = Version == 251205828;
	if ((Magic != 0x4853454d && !bMply) || (Version != 230517984 && !bCurrent) || (bMply && !bCurrent))
	{
		return Reader.Fail(TEXT("mesh header"), 0, TEXT("unsupported DD2 MESH/MPLY version"));
	}
	if (bCurrent && !Reader.Range(0, 176, 1, TEXT("mesh header")))
	{
		return false;
	}
	if (Reader.Read<uint32>(8, TEXT("file size")) != uint32(Bytes.Num()))
	{
		return Reader.Fail(TEXT("file size"), 8, TEXT("declared length differs from input"));
	}
	const uint32 NameCount = bCurrent ? Reader.Read<uint16>(20, TEXT("name count")) : Reader.Read<uint32>(20, TEXT("name count"));
	const uint64 MaterialIndices = Reader.Read<uint64>(bCurrent ? 128 : 112, TEXT("material names"));
	const uint64 NameTable = Reader.Read<uint64>(bCurrent ? 152 : 136, TEXT("name table"));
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
		const uint64 Main = Reader.Read<uint64>(bCurrent ? 48 : 32, TEXT("LOD header"));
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
	const uint32 HeaderSize = bScene ? 64 : 56;
	if (!Header.Range(0, HeaderSize, 1, TEXT("resource header")))
	{
		return false;
	}
	// PFB18 / SCN21 resource strings precede RSZ object data. Callers may
	// supply only this metadata prefix, as the material resolver already does.
	const uint32 Count = Header.Read<uint32>(8, TEXT("resource count"));
	const uint64 Table = Header.Read<uint64>(32, TEXT("resource table"));
	const uint64 MetadataEnd = Header.Read<uint64>(bScene ? 56 : 48, TEXT("RSZ offset"));
	if (MetadataEnd < HeaderSize || MetadataEnd > uint64(Bytes.Num()))
	{
		return Header.Fail(TEXT("RSZ offset"), bScene ? 56 : 48, TEXT("invalid resource metadata extent"));
	}
	FREBinaryReader Reader(Bytes.Slice(0, int32(MetadataEnd)), Source, Error);
	if (!Reader.Range(Table, Count, 8, TEXT("resource table")))
	{
		return false;
	}
	TArray<FString> Parsed;
	Parsed.Reserve(Count);
	for (uint32 I = 0; I < Count; ++I)
	{
		Parsed.Add(Reader.String(Reader.Read<uint64>(Table + uint64(I) * 8, TEXT("resource pointer")), true, TEXT("resource path")));
		if (!Reader.Ok())
		{
			return false;
		}
	}
	References = MoveTemp(Parsed);
	return true;
}
