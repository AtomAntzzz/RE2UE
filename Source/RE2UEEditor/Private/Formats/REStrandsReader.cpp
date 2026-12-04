#include "Formats/REStrandsReader.h"
#include "Formats/REBinaryReader.h"
#include "Misc/Paths.h"

bool ReadREStrands(TConstArrayView<uint8> Bytes, const FString& Source, FREStrandsData& Out, FString& OutError)
{
	FREBinaryReader Reader(Bytes, Source, OutError);
	if (Reader.Read<uint32>(0, TEXT("STRD magic")) != 0x44525453)
	{
		return Reader.Fail(TEXT("STRD magic"), 0, TEXT("expected STRD"));
	}
	// STRD has no version field. The final resource extension selects the layout.
	const FString Extension = FPaths::GetExtension(Source);
	const bool bModern = Extension == TEXT("31") || Extension == TEXT("33");
	if (!bModern && Extension != TEXT("20"))
	{
		return Reader.Fail(TEXT("STRD version"), 0, TEXT("expected .strands.20, .strands.31 or .strands.33"));
	}

	FREStrandsData Result;
	Result.Version = FCString::Atoi(*Extension);
	uint64 Cursor = Result.Version == 33 ? 292 : (bModern ? 244 : 188);
	if (!Reader.Range(0, Cursor, 1, TEXT("STRD header")))
	{
		return false;
	}
	const auto Word = [&Reader](int32 Index) -> uint64 { return Reader.Read<uint32>(Index * 4, TEXT("STRD header")); };
	const uint64 UVSize = Word(bModern ? 29 : 25);
	const uint64 GroupSize = bModern ? Word(53) : 0;
	if (UVSize % 8 || (GroupSize && GroupSize != UVSize / 2))
	{
		return Reader.Fail(TEXT("curve UV/group sizes"), 0, TEXT("inconsistent table dimensions"));
	}

	uint64 VertexStart = 0, RootsStart = 0, SegmentStart = 0, MappingStart = 0;
	uint32 NumPoints = 0, NumCurves = 0;
	for (int32 LOD = 0; LOD < 4; ++LOD)
	{
		const uint64 VertexSize = Word(5 + LOD);
		const uint64 SegmentSize = Word(9 + LOD);
		const uint64 RootSize = Word(13 + LOD);
		const uint64 MappingSize = Word(17 + LOD);
		const uint64 Points = VertexSize / 16;
		const uint64 Curves = RootSize / 4;
		// v20 stores full guide records; v31 declares the size of one of six planes.
		const uint64 GuideSize = Word((bModern ? 38 : 33) + LOD) * (bModern ? 6 : 1);
		if (VertexSize % 16 || RootSize % 4 || Curves > Points || Curves > UVSize / 8 || (Points && !Curves) || SegmentSize != Word(1 + LOD) * 4 || SegmentSize != (Points - Curves) * 4 ||
		    MappingSize != Points * 4 || (GuideSize && GuideSize != Points * 24))
		{
			return Reader.Fail(TEXT("LOD dimensions"), (5 + LOD) * 4, TEXT("inconsistent curve/point/segment counts"));
		}
		if (Points && Result.SourceLOD == INDEX_NONE)
		{
			Result.SourceLOD = LOD;
			NumPoints = uint32(Points);
			NumCurves = uint32(Curves);
			VertexStart = Cursor;
			SegmentStart = Cursor + VertexSize;
			RootsStart = SegmentStart + SegmentSize;
			MappingStart = RootsStart + RootSize;
		}
		Cursor += VertexSize + SegmentSize + RootSize + MappingSize + GuideSize;
	}
	const uint64 UVStart = Cursor;
	Cursor += UVSize;
	for (int32 Extra = 0; Extra < (bModern ? 5 : 4); ++Extra)
	{
		Cursor += Word((bModern ? 42 : 37) + Extra);
	}
	const uint64 GroupStart = Cursor;
	if (Cursor + GroupSize != uint64(Bytes.Num()) || !NumCurves)
	{
		return Reader.Fail(TEXT("STRD payload"), Cursor, TEXT("declared sections do not match file size or no populated LOD"));
	}

	Result.Positions.Reserve(NumPoints);
	Result.PointWidths.Reserve(NumPoints);
	Result.CurvePointCounts.Reserve(NumCurves);
	Result.CurveRootUVs.Reserve(NumCurves);
	Result.CurveGroupIds.Reserve(NumCurves);
	uint32 First = Reader.Read<uint32>(RootsStart, TEXT("first curve"));
	if (First != 0)
	{
		return Reader.Fail(TEXT("first curve"), RootsStart, TEXT("must begin at vertex zero"));
	}
	// Validate the contiguous vertex ranges against the independent vertex-to-curve mapping.
	for (uint32 Curve = 0; Curve < NumCurves; ++Curve)
	{
		const uint64 Root = RootsStart + 4ull * Curve;
		const uint32 End = Curve + 1 < NumCurves ? Reader.Read<uint32>(Root + 4, TEXT("curve end")) : NumPoints;
		if (End <= First || End > NumPoints)
		{
			return Reader.Fail(TEXT("curve vertex range"), Root, TEXT("invalid curve end"));
		}
		const uint32 Count = End - First;
		const FVector2f UV = Reader.Read<FVector2f>(UVStart + 8ull * Curve, TEXT("root UV"));
		const uint32 Group = GroupSize ? Reader.Read<uint32>(GroupStart + 4ull * Curve, TEXT("group ID")) : 0;
		if (UV.ContainsNaN() || Group > MAX_int32)
		{
			return Reader.Fail(TEXT("curve attributes"), Root, TEXT("invalid root UV or group ID"));
		}
		for (uint32 Vertex = First; Vertex < End; ++Vertex)
		{
			const uint64 Offset = VertexStart + 16ull * Vertex;
			const FVector3f Position = Reader.Read<FVector3f>(Offset, TEXT("position"));
			if (Position.ContainsNaN() || Reader.Read<uint32>(MappingStart + 4ull * Vertex, TEXT("vertex mapping")) != Curve)
			{
				return Reader.Fail(TEXT("vertex"), Offset, TEXT("invalid position or vertex-to-curve mapping"));
			}
			if (Count > 1)
			{
				Result.Positions.Add(Position);
				const uint16 Radius = Reader.Read<uint16>(Offset + 12, TEXT("point radius"));
				Result.PointWidths.Add(float(Radius) * (2.0f / 65535.0f));
			}
		}
		if (Count > 1)
		{
			Result.CurvePointCounts.Add(Count);
			Result.CurveRootUVs.Add(UV);
			Result.CurveGroupIds.Add(int32(Group));
		}
		else
		{
			++Result.NumSinglePointCurves;
		}
		First = End;
	}
	if (Result.CurvePointCounts.IsEmpty())
	{
		return Reader.Fail(TEXT("curves"), RootsStart, TEXT("no curves contain a segment"));
	}
	// Segments can be stored out of order. Their start indices must cover every edge exactly once.
	TBitArray<> Seen(false, NumPoints);
	for (uint32 Segment = 0; Segment < NumPoints - NumCurves; ++Segment)
	{
		const uint64 Offset = SegmentStart + 4ull * Segment;
		const uint32 Record = Reader.Read<uint32>(Offset, TEXT("segment"));
		const uint32 Start = Record & 0x0fffffff;
		if (Start >= NumPoints - 1 || Seen[Start])
		{
			return Reader.Fail(TEXT("segment"), Offset, TEXT("invalid or repeated start vertex"));
		}
		const uint32 Curve = Reader.Read<uint32>(MappingStart + 4ull * Start, TEXT("segment curve"));
		const uint32 Root = Reader.Read<uint32>(RootsStart + 4ull * Curve, TEXT("curve root"));
		const uint32 End = Curve + 1 < NumCurves ? Reader.Read<uint32>(RootsStart + 4ull * (Curve + 1), TEXT("curve end")) : NumPoints;
		const uint32 Flags = (Start == Root ? 0x10000000u : 0) | (Start + 2 == End ? 0x20000000u : 0);
		if (Start + 1 >= End || (Record & 0x30000000u) != Flags)
		{
			return Reader.Fail(TEXT("segment"), Offset, TEXT("segment disagrees with curve boundaries"));
		}
		Seen[Start] = true;
	}
	Out = MoveTemp(Result);
	return true;
}

bool ReadREStrandBinding(TConstArrayView<uint8> Bytes, const FString& Source, const FString& ExpectedMesh, FString& OutError)
{
	FREBinaryReader Reader(Bytes, Source, OutError);
	if (!Reader.Range(0, 12, 1, TEXT("SBD header")) || Reader.Read<uint32>(0, TEXT("SDBD magic")) != 0x44424453u)
	{
		return Reader.Fail(TEXT("SDBD magic"), 0, TEXT("expected SDBD"));
	}
	const FString Version = FPaths::GetExtension(Source);
	const uint32 StoredVersion = Reader.Read<uint32>(4, TEXT("SBD version"));
	const bool bModern = (Version == TEXT("251121870") && StoredVersion == 251121870) || (Version == TEXT("250925255") && StoredVersion == 250925255);
	if (!bModern && !(Version == TEXT("7") && StoredVersion == 0))
	{
		return Reader.Fail(TEXT("SBD version"), 4, TEXT("unsupported version or extension mismatch"));
	}
	uint64 Sizes = 8;
	uint16 LODCount = 1;
	bool bQuantized = false;
	if (bModern)
	{
		LODCount = Reader.Read<uint16>(8, TEXT("LOD count"));
		const uint16 Quantized = Reader.Read<uint16>(10, TEXT("binding quantization"));
		if (!LODCount || LODCount > 8 || Quantized > 1)
		{
			return Reader.Fail(TEXT("SBD layout"), 8, TEXT("invalid LOD count or quantization flag"));
		}
		bQuantized = Quantized == 1;
		const uint32 PathSize = Reader.Read<uint32>(12, TEXT("target mesh path size"));
		const TConstArrayView<uint8> Path = Reader.View(16, PathSize, TEXT("target mesh path"));
		if (Path.Num() < 2 || Path.Last() != 0 || Path.LeftChop(1).Contains(uint8(0)))
		{
			return Reader.Fail(TEXT("target mesh path"), 16, TEXT("invalid terminated path"));
		}
		FString Mesh = UTF8_TO_TCHAR(reinterpret_cast<const char*>(Path.GetData()));
		FString Expected = ExpectedMesh;
		FPaths::NormalizeFilename(Mesh);
		FPaths::NormalizeFilename(Expected);
		if (!Mesh.Equals(Expected, ESearchCase::IgnoreCase))
		{
			OutError = FString::Printf(TEXT("%s: SBD targets '%s', expected '%s'"), *Source, *Mesh, *Expected);
			return false;
		}
		Sizes = 16ull + PathSize;
	}

	if (!Reader.Range(Sizes, LODCount, 4, TEXT("binding table sizes")))
	{
		return false;
	}
	uint64 Cursor = Sizes + 4ull * LODCount;
	const uint32 Stride = bQuantized ? 16 : 20;
	uint64 NumRecords = 0;
	for (uint16 LOD = 0; LOD < LODCount; ++LOD)
	{
		const uint32 Size = Reader.Read<uint32>(Sizes + 4ull * LOD, TEXT("binding table size"));
		if (Size % Stride || !Reader.Range(Cursor, Size, 1, TEXT("binding table")))
		{
			return Reader.Fail(TEXT("binding table size"), Cursor, TEXT("invalid table size"));
		}
		const uint64 End = Cursor + Size;
		for (; Cursor < End; Cursor += Stride)
		{
			// These are byte offsets into the source mesh's float3 position buffer.
			for (uint32 Corner = 0; Corner < 3; ++Corner)
			{
				if (Reader.Read<uint32>(Cursor + 4 * Corner, TEXT("triangle vertex offset")) % 12)
				{
					return Reader.Fail(TEXT("triangle vertex offset"), Cursor + 4 * Corner, TEXT("unaligned position"));
				}
			}
			if (!bQuantized && (!FMath::IsFinite(Reader.Read<float>(Cursor + 12, TEXT("weight"))) || !FMath::IsFinite(Reader.Read<float>(Cursor + 16, TEXT("weight")))))
			{
				return Reader.Fail(TEXT("binding weights"), Cursor + 12, TEXT("nonfinite barycentric weight"));
			}
		}
		NumRecords += Size / Stride;
	}
	if (!NumRecords || Cursor != uint64(Bytes.Num()))
	{
		return Reader.Fail(TEXT("binding payload"), Cursor, TEXT("empty binding or unexpected trailing data"));
	}
	return true;
}
