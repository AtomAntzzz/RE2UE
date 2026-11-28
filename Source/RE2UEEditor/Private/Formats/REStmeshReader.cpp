#include "REFormats.h"
#include "REBinaryReader.h"
#include "REDependencyReader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

// STM8 meshlet layout/quantization: Battlezone REasy, MIT, commit
// 7277c235520d582ebd14e9d54df8649541ab89d0. See ThirdParty/REasy/LICENSE.txt.
// Wilds/Onimusha flag differences are verified against the extracted source sets.

bool RE2UE::ReadStmesh(TConstArrayView<uint8> Bytes, const FString& Source, FREMesh& Out, FString& Error, EREMeshReadMode Mode, int32 MaxLODs)
{
	FREBinaryReader R(Bytes, Source, Error);
	const bool bRE4 = Source.EndsWith(TEXT(".stmesh.221108255"));
	const uint32 RuntimeEnd = 16 + (bRE4 ? 0x470 : 0x480);
	if (!R.Range(0, RuntimeEnd, 1, TEXT("STM8 header"))) return false;
	const bool bPragmata = Source.EndsWith(TEXT(".stmesh.251008524"));
	const bool bWilds = Source.EndsWith(TEXT(".stmesh.241111606"));
	if (R.Read<uint32>(0, TEXT("magic")) != 0x384d5453 || (!bRE4 && !bPragmata && !bWilds && !Source.EndsWith(TEXT(".stmesh.260209350"))) ||
	    R.Read<uint32>(4, TEXT("reserved")) || R.Read<uint32>(8, TEXT("runtime offset")) != 16)
		return R.Fail(TEXT("STM8 header"), 0, TEXT("unsupported STM8 geometry profile"));
	const uint64 Buffer = R.Read<uint32>(12, TEXT("buffer descriptor"));
	if (Buffer < RuntimeEnd) return R.Fail(TEXT("buffer descriptor"), Buffer, TEXT("overlaps runtime metadata"));
	if (!R.Range(Buffer, bRE4 ? 0xe0 : 0x210, 1, TEXT("buffer descriptor"))) return false;
	const uint8 Flags = R.Read<uint8>(16 + 0x40, TEXT("runtime flags"));
	const uint8 LODCount = R.Read<uint8>(16 + 0x41, TEXT("LOD count"));
	const bool bOrdinary = bRE4 || bPragmata;
	if ((bOrdinary ? Flags != 2 : (Flags != 38 && Flags != 46 && Flags != 54 && Flags != 62)) || !LODCount || LODCount > 8 ||
	    (!bOrdinary && R.Read<uint64>(16 + 0x60, TEXT("separate geometry"))) || R.Read<uint8>(16 + 0x459, TEXT("runtime layout")) ||
	    (R.Read<uint8>(16 + 0x45b, TEXT("runtime layout")) & ~1))
		return R.Fail(TEXT("runtime geometry"), 16 + 0x40, TEXT("unsupported runtime geometry layout"));
	FREMesh Mesh;
	if (!ReadMeshMaterialNames(Bytes, Source, Mesh.Materials, Error)) return false;
	Mesh.SourceLODCount = LODCount;
	const uint32 ReadLODs = Mode == EREMeshReadMode::StaticThumbnail ? 1 : FMath::Min<int32>(LODCount, MaxLODs);
	FVector3f Directions[256];
	for (int32 I = 0; I < 256; ++I)
	{
		const double Z = .99609375 - I / 128.0;
		const float Radius = float(FMath::Sqrt(1.0 - Z * Z));
		const float Angle = float(I * 2.3999631404876709);
		Directions[I] = FVector3f(float(FMath::Cos(double(Angle))) * Radius, float(FMath::Sin(double(Angle))) * Radius, float(Z));
	}
	if (bOrdinary)
	{
		// RE4 can append two billboard streams after the three ordinary streams.
		const uint32 TotalVertices = R.Read<uint32>(16 + 0x44, TEXT("vertex count"));
		const uint64 VertexSize = R.Read<uint32>(Buffer, TEXT("vertex size")), IndexSize = R.Read<uint32>(Buffer + 4, TEXT("index size"));
		const uint64 VertexAt = R.Read<uint32>(Buffer + 8, TEXT("vertex offset")), IndexAt = R.Read<uint32>(Buffer + 12, TEXT("index offset"));
		const uint64 Counts = Buffer + (bRE4 ? 0xd0 : 0x1b0);
		const uint32 BillboardStreams = R.Read<uint32>(Counts + 4, TEXT("billboard stream count"));
		if (!TotalVertices || VertexAt != Buffer + (bRE4 ? 0xe0 : 0x210) || IndexAt < VertexAt + VertexSize || IndexSize % 2 ||
		    R.Read<uint32>(Counts, TEXT("stream count")) != 3 || (BillboardStreams && (!bRE4 || BillboardStreams != 2)))
			return R.Fail(TEXT("ordinary streams"), Buffer, TEXT("unsupported or inconsistent stream layout"));
		if (!R.Range(VertexAt, VertexSize, 1, TEXT("vertices")) || !R.Range(IndexAt, IndexSize, 1, TEXT("indices"))) return false;
		if (bRE4)
		{
			if (!R.Range(R.Read<uint32>(Counts + 8, TEXT("group pivots")), R.Read<uint32>(Counts + 12, TEXT("pivot count")), 12, TEXT("group pivots"))) return false;
		}
		else if (R.Read<uint64>(Counts + 8, TEXT("group pivots")) || R.Read<uint64>(Buffer + 0x1c0, TEXT("meshlets")))
			return R.Fail(TEXT("ordinary streams"), Counts, TEXT("unsupported pivots or meshlets"));
		const uint32 Strides[] = {bRE4 ? 24u : 16u, 8, 4};
		const uint32 OrdinarySize = BillboardStreams ? R.Read<uint32>(Buffer + 0x90, TEXT("billboard offset")) : VertexSize;
		const uint32 OrdinaryStride = Strides[0] + 12;
		const uint32 OrdinaryVertices = OrdinarySize / OrdinaryStride;
		if (OrdinarySize > VertexSize || OrdinarySize % OrdinaryStride || !OrdinaryVertices)
			return R.Fail(TEXT("ordinary streams"), Buffer, TEXT("inconsistent vertex span"));
		const uint32 BillboardVertices = (VertexSize - OrdinarySize) / 16;
		if ((VertexSize - OrdinarySize) % 16 || uint64(OrdinaryVertices) + BillboardVertices != TotalVertices ||
		    (BillboardStreams && (!BillboardVertices || R.Read<uint32>(Buffer + 0x70, TEXT("billboard slot")) != 0 ||
		     R.Read<uint32>(Buffer + 0x74, TEXT("billboard color slot")) != 1 ||
		     R.Read<uint32>(Buffer + 0xb0, TEXT("billboard stride")) != 12 || R.Read<uint32>(Buffer + 0xb4, TEXT("billboard color stride")) != 4 ||
		     R.Read<uint32>(Buffer + 0x94, TEXT("billboard color offset")) != OrdinarySize + uint64(BillboardVertices) * 12)))
			return R.Fail(TEXT("billboard streams"), Buffer, TEXT("inconsistent vertex count or billboard layout"));
		uint64 StreamAt[3];
		uint64 Offset = 0;
		for (uint32 S = 0; S < 3; ++S)
		{
			if (R.Read<uint32>(Buffer + 0x10 + S * 4, TEXT("stream slot")) != S ||
			    R.Read<uint32>(Buffer + 0x30 + S * 4, TEXT("stream offset")) != Offset ||
			    R.Read<uint32>(Buffer + (bRE4 ? 0x50 : 0x130) + S * 4, TEXT("stream stride")) != Strides[S])
				return R.Fail(TEXT("ordinary streams"), Buffer, TEXT("unsupported vertex stream"));
			StreamAt[S] = VertexAt + Offset;
			Offset += uint64(OrdinaryVertices) * Strides[S];
		}
		const uint64 Table = 16 + R.Read<uint64>(16 + 0x60, TEXT("LOD table"));
		if (Table < RuntimeEnd || Table + uint64(LODCount) * 8 > Buffer) return R.Fail(TEXT("LOD table"), Table, TEXT("outside runtime metadata"));
		for (uint32 L = 0; L < ReadLODs; ++L)
		{
			const uint64 At = 16 + R.Read<uint64>(Table + L * 8, TEXT("LOD offset"));
			if (At < Table + uint64(LODCount) * 8 || At + 16 > Buffer) return R.Fail(TEXT("LOD"), At, TEXT("outside runtime metadata"));
			const uint8 Count = R.Read<uint8>(At, TEXT("draw count"));
			if (!Count || At + 16 + uint64(Count) * 32 > Buffer) return R.Fail(TEXT("draw table"), At, TEXT("invalid draw count"));
			FREMeshLOD& LOD = Mesh.LODs.AddDefaulted_GetRef();
			for (uint32 C = 0; C < Count; ++C)
			{
				const uint64 Draw = At + 16 + C * 32;
				const uint32 IndexCount = R.Read<uint32>(Draw, TEXT("draw index count")), StartIndex = R.Read<uint32>(Draw + 4, TEXT("draw first index"));
				const uint32 BaseVertex = R.Read<uint32>(Draw + 8, TEXT("draw base vertex"));
				const uint64 MaterialAt = Draw + (bRE4 ? 0x10 : 0x1c);
				const uint8 Material = R.Read<uint8>(MaterialAt, TEXT("draw material")), Batch = R.Read<uint8>(MaterialAt + 1, TEXT("draw batch type"));
				const bool bBillboard = bRE4 && Batch == 3;
				if (!IndexCount || IndexCount % 3 || uint64(StartIndex) + IndexCount > IndexSize / 2 || !Mesh.Materials.IsValidIndex(Material) || (Batch != 0 && Batch != 1 && !bBillboard && (bRE4 || Batch != 5)))
					return R.Fail(TEXT("draw"), Draw, TEXT("invalid draw extent/material or unsupported batch type"));
				uint32 First = MAX_uint32, Last = 0;
				for (uint32 I = 0; I < IndexCount; ++I)
				{
					const uint32 Index = R.Read<uint16>(IndexAt + (uint64(StartIndex) + I) * 2, TEXT("index"));
					First = FMath::Min(First, Index); Last = FMath::Max(Last, Index);
				}
				if (uint64(BaseVertex) + Last >= (bBillboard ? BillboardVertices : OrdinaryVertices)) return R.Fail(TEXT("draw vertices"), Draw, TEXT("draw exceeds vertex streams"));
				FRESubMesh Sub;
				Sub.Material = Material; Sub.FirstVertex = LOD.Vertices.Num(); Sub.VertexCount = Last - First + 1;
				for (uint32 V = BaseVertex + First; V <= BaseVertex + Last; ++V)
				{
					FREVertex Vertex{};
					for (FVector2f& UV : Vertex.UV) UV = FVector2f::ZeroVector;
					uint64 P, Color;
					if (bBillboard)
					{
						P = VertexAt + OrdinarySize + uint64(V) * 12;
						Color = VertexAt + OrdinarySize + uint64(BillboardVertices) * 12 + uint64(V) * 4;
						for (uint32 Axis = 0; Axis < 3; ++Axis) Vertex.Position[Axis] = R.Half(P + Axis * 2, TEXT("billboard position"));
						Vertex.UV[0] = FVector2f(R.Half(P + 8, TEXT("UV U")), R.Half(P + 10, TEXT("UV V")));
						Vertex.Normal = FVector3f(0, 0, 1);
						Vertex.Tangent = FVector3f(1, 0, 0);
						Vertex.TangentSign = 1.f;
					}
					else
					{
						P = StreamAt[0] + uint64(V) * Strides[0];
						Color = StreamAt[2] + uint64(V) * 4;
						for (uint32 Axis = 0; Axis < 3; ++Axis)
							Vertex.Position[Axis] = bRE4 ? R.Read<float>(P + Axis * 4, TEXT("position")) : R.Half(P + Axis * 2, TEXT("position"));
						Vertex.UV[0] = FVector2f(R.Half(P + (bRE4 ? 20 : 6), TEXT("UV U")), R.Half(P + (bRE4 ? 22 : 14), TEXT("UV V")));
						const uint64 N = StreamAt[1] + uint64(V) * 8;
						Vertex.Normal = Directions[R.Read<uint8>(N, TEXT("normal"))];
						Vertex.Tangent = Directions[R.Read<uint8>(N + 2, TEXT("tangent"))];
						const FVector3f Bitangent = Directions[R.Read<uint8>(N + 1, TEXT("bitangent"))];
						Vertex.TangentSign = FVector3f::DotProduct(FVector3f::CrossProduct(Vertex.Normal, Vertex.Tangent), Bitangent) > 0 ? 1.f : -1.f;
					}
					Vertex.Color = FColor(R.Read<uint8>(Color, TEXT("color")), R.Read<uint8>(Color + 1, TEXT("color")), R.Read<uint8>(Color + 2, TEXT("color")), R.Read<uint8>(Color + 3, TEXT("color")));
					if (Vertex.Position.ContainsNaN() || Vertex.UV[0].ContainsNaN()) return R.Fail(TEXT("vertex"), P, TEXT("non-finite position or UV"));
					LOD.Vertices.Add(Vertex);
				}
				for (uint32 I = 0; I < IndexCount; ++I) Sub.Indices.Add(Sub.FirstVertex + R.Read<uint16>(IndexAt + (uint64(StartIndex) + I) * 2, TEXT("index")) - First);
				LOD.SubMeshes.Add(MoveTemp(Sub));
			}
		}
		if (!R.Ok()) return false;
		Out = MoveTemp(Mesh);
		return true;
	}
	for (uint32 I = 0; I < 4; ++I)
		if (R.Read<uint32>(Buffer + I * 4, TEXT("separate vertex streams")) || R.Read<uint32>(Buffer + 0x1b0 + I * 4, TEXT("separate index streams")))
			return R.Fail(TEXT("buffer descriptor"), Buffer, TEXT("separate streams are not this STM8 profile"));
	TArray<int32> MaterialOrder;
	for (int32 I = 0; I < Mesh.Materials.Num(); ++I) MaterialOrder.Add(I);
	MaterialOrder.Sort([&](int32 A, int32 B) { return Mesh.Materials[A].Compare(Mesh.Materials[B], ESearchCase::CaseSensitive) < 0; });
	const uint64 Blob = R.Read<uint32>(Buffer + 0x1c0, TEXT("cluster blob"));
	const uint32 BlobSize = R.Read<uint32>(Buffer + 0x1c4, TEXT("cluster blob size"));
	if (Blob < Buffer + 0x210 || BlobSize < 0xc90 || !R.Range(Blob, BlobSize, 1, TEXT("cluster blob")))
		return R.Fail(TEXT("cluster blob"), Blob, TEXT("invalid cluster blob extent"));
	const uint64 Copy = 16 + R.Read<uint64>(16 + 0x468, TEXT("cluster header copy"));
	if (!R.Range(Copy, 0x90, 1, TEXT("cluster header copy"))) return false;
	if (Copy + 0x90 > Buffer || FMemory::Memcmp(Bytes.GetData() + Copy, Bytes.GetData() + Blob, 0x90) ||
	    (R.Read<uint32>(Blob + 12, TEXT("blob LOD count")) & 255) != LODCount ||
	    R.Read<uint32>(Blob + 28, TEXT("blob LOD mask")) != (1u << LODCount) - 1 ||
	    R.Read<uint32>(Blob + 0x80, TEXT("blob extension")) != 0x90ff)
		return R.Fail(TEXT("cluster header"), Blob, TEXT("runtime and blob headers disagree"));
	for (uint32 I = 1; I < 4; ++I)
		if (R.Read<uint32>(Blob + 0x80 + I * 4, TEXT("blob extension"))) return R.Fail(TEXT("blob extension"), Blob + 0x80, TEXT("unsupported extension"));
	const uint64 BVH = 16 + R.Read<uint64>(16 + 0x470, TEXT("BVH"));
	if (!R.Range(BVH, 0xa0, 1, TEXT("BVH"))) return false;
	if (BVH + 0xa0 > Buffer) return R.Fail(TEXT("BVH"), BVH, TEXT("outside runtime metadata"));
	FString StreamingPath = Source;
	FPaths::NormalizeFilename(StreamingPath);
	const FString Marker = TEXT("/natives/stm/");
	const int32 Split = StreamingPath.Find(Marker, ESearchCase::IgnoreCase);
	if (Split == INDEX_NONE) return R.Fail(TEXT("streaming indices"), 0, TEXT("source must identify a natives/stm file"));
	StreamingPath = StreamingPath.Left(Split + Marker.Len()) + TEXT("streaming/") + StreamingPath.Mid(Split + Marker.Len());
	TArray<uint8> Streaming;
	if (!FFileHelper::LoadFileToArray(Streaming, *StreamingPath)) return R.Fail(TEXT("streaming indices"), 0, *(TEXT("cannot read ") + StreamingPath));
	uint64 StreamCursor = 0;
	TArray<TPair<uint64, uint64>> Spans;
	for (uint32 L = 0; L < ReadLODs; ++L)
	{
		FREMeshLOD& LOD = Mesh.LODs.AddDefaulted_GetRef();
		const uint64 Table = Blob + R.Read<uint32>(Blob + 0x20 + L * 4, TEXT("cluster table"));
		const uint64 End = R.Read<uint32>(Blob + 0x60 + L * 4, TEXT("LOD end"));
		const uint32 Count = R.Read<uint32>(Table, TEXT("cluster count"));
		if (!Count || Count != (R.Read<uint32>(BVH + 0x20 + L * 4, TEXT("BVH cluster count")) & 65535) ||
		    !R.Range(Table + 4, Count, 4, TEXT("cluster offsets")) || Table + 4 + uint64(Count) * 4 > Blob + BlobSize)
			return R.Fail(TEXT("cluster table"), Table, TEXT("invalid or inconsistent cluster count"));
		for (uint32 C = 0; C < Count; ++C)
		{
			const uint64 At = Blob + R.Read<uint32>(Table + 4 + C * 4, TEXT("cluster offset"));
			const uint64 Stop = C + 1 < Count ? Blob + R.Read<uint32>(Table + 8 + C * 4, TEXT("next cluster")) : End;
			if (At < Blob + 0xc90 || Stop <= At || Stop > Blob + BlobSize || Stop - At < 32)
				return R.Fail(TEXT("cluster extent"), At, TEXT("invalid cluster extent"));
			Spans.Add({At, Stop});
			const uint32 Vertices = R.Read<uint8>(At + 12, TEXT("vertex count")), Triangles = R.Read<uint8>(At + 13, TEXT("triangle count"));
			const uint8 Material = R.Read<uint8>(At + 14, TEXT("material index"));
			const uint32 ClusterFlags = R.Read<uint32>(At + 28, TEXT("cluster flags"));
			const uint32 PositionEncoding = (ClusterFlags >> 12) & 3;
			const uint32 LowFlags = ClusterFlags & 0xffff;
			const uint32 AttributeMask = bWilds ? 0xb0 : 0xd0;
			if (!Vertices || !Triangles || !MaterialOrder.IsValidIndex(Material) ||
			    PositionEncoding > (bWilds ? 1u : 2u) || (LowFlags & ~AttributeMask & ~0x3000u) != 0x100)
			{
				return R.Fail(TEXT("cluster header"), At + 12, TEXT("unsupported attributes or invalid counts/material"));
			}
			uint64 Cursor = At + 32;
			auto Take = [&](uint64 Size) -> uint64
			{
				const uint64 Offset = Cursor;
				const uint64 Stored = Align(Size, uint64(4));
				if (Cursor > Stop || Stored > Stop - Cursor)
				{
					R.Fail(TEXT("cluster attributes"), Cursor, TEXT("outside cluster"));
					return 0;
				}
				for (uint64 P = Size; P < Stored; ++P)
				{
					if (R.Read<uint8>(Cursor + P, TEXT("attribute padding")))
					{
						R.Fail(TEXT("attribute padding"), Cursor + P, TEXT("nonzero padding"));
						return 0;
					}
				}
				Cursor += Stored;
				return Offset;
			};
			const uint32 PositionStride = PositionEncoding == 0 ? 6 : PositionEncoding == 1 ? 4 : 3;
			const uint64 Indices = Take(Triangles * 3), Positions = Take(Vertices * PositionStride);
			Take(Vertices * PositionStride); // Source LOD morph positions; static rest geometry uses Positions.
			const uint64 UVs = Take(Vertices * 4), Normals = Take(Vertices * 4);
			Take(ClusterFlags & 0x80 ? 4 : Vertices * 4); // Wind data is retained in the source, not applied to static geometry.
			const uint64 Colors = Take(ClusterFlags & 0x10 ? 4 : Vertices * 4);
			Take(ClusterFlags & (bWilds ? 0x20 : 0x40) ? 6 : Vertices * 6);
			if (!R.Ok()) return false;
			if (Cursor != Stop) return R.Fail(TEXT("cluster attributes"), Cursor, TEXT("attribute sizes disagree with cluster extent"));
			const double Step = FMath::Pow(2.0, int32(ClusterFlags >> 24) - 143), OriginStep = FMath::Pow(2.0, int32((ClusterFlags >> 16) & 255) - 143);
			FVector3f Origin;
			for (uint32 Axis = 0; Axis < 3; ++Axis)
				Origin[Axis] = float(R.Read<float>(At + Axis * 4, TEXT("part center")) + (int32(R.Read<uint16>(At + 16 + Axis * 4, TEXT("cluster center"))) - 32768) * OriginStep);
			FRESubMesh Sub;
			Sub.Material = MaterialOrder[Material];
			Sub.FirstVertex = LOD.Vertices.Num();
			Sub.VertexCount = Vertices;
			for (uint32 V = 0; V < Vertices; ++V)
			{
				FREVertex Vertex{};
				for (FVector2f& UV : Vertex.UV) UV = FVector2f::ZeroVector;
				const uint64 P = Positions + V * PositionStride;
				const uint32 Word = PositionEncoding == 1 ? R.Read<uint32>(P, TEXT("packed position")) : 0;
				for (uint32 Axis = 0; Axis < 3; ++Axis)
				{
					const int32 Q = PositionEncoding == 0 ? R.Read<uint16>(P + Axis * 2, TEXT("position")) - 32768 :
					    PositionEncoding == 1 ? int32((Word >> (Axis * 10)) & 1023) - 512 : R.Read<uint8>(P + Axis, TEXT("position")) - 128;
					if (FMath::Abs(Q * Step) > (R.Read<uint16>(At + 18 + Axis * 4, TEXT("quantized half extent")) + 1.00001) * OriginStep)
						return R.Fail(TEXT("position"), P, TEXT("outside quantized cluster bounds"));
					Vertex.Position[Axis] = float(Origin[Axis] + Q * Step);
				}
				Vertex.Normal = Directions[R.Read<uint8>(Normals + V * 4, TEXT("normal index"))];
				Vertex.Tangent = Directions[R.Read<uint8>(Normals + V * 4 + 2, TEXT("tangent index"))];
				const FVector3f Bitangent = Directions[R.Read<uint8>(Normals + V * 4 + 1, TEXT("bitangent index"))];
				Vertex.TangentSign = FVector3f::DotProduct(FVector3f::CrossProduct(Vertex.Normal, Vertex.Tangent), Bitangent) > 0 ? 1.f : -1.f;
				Vertex.UV[0] = FVector2f(R.Half(UVs + V * 4, TEXT("UV")), R.Half(UVs + V * 4 + 2, TEXT("UV")));
				const uint64 Color = Colors + (ClusterFlags & 0x10 ? 0 : V * 4);
				Vertex.Color = FColor(R.Read<uint8>(Color, TEXT("color")), R.Read<uint8>(Color + 1, TEXT("color")), R.Read<uint8>(Color + 2, TEXT("color")), R.Read<uint8>(Color + 3, TEXT("color")));
				if (Vertex.Position.ContainsNaN() || Vertex.UV[0].ContainsNaN()) return R.Fail(TEXT("vertex"), P, TEXT("non-finite position or UV"));
				LOD.Vertices.Add(Vertex);
			}
			if (StreamCursor > uint64(Streaming.Num()) || uint64(Triangles) * 6 > uint64(Streaming.Num()) - StreamCursor)
				return R.Fail(TEXT("streaming indices"), StreamCursor, TEXT("truncated streaming index copy"));
			for (uint32 I = 0; I < Triangles * 3; ++I)
			{
				const uint8 Index = R.Read<uint8>(Indices + I, TEXT("triangle index"));
				uint16 CopyIndex;
				FMemory::Memcpy(&CopyIndex, Streaming.GetData() + StreamCursor, 2);
				StreamCursor += 2;
				if (Index >= Vertices || CopyIndex != Index) return R.Fail(TEXT("triangle index"), Indices + I, TEXT("invalid local index or streaming copy mismatch"));
				Sub.Indices.Add(Sub.FirstVertex + Index);
			}
			LOD.SubMeshes.Add(MoveTemp(Sub));
		}
	}
	Spans.Sort([](const auto& A, const auto& B) { return A.Key < B.Key; });
	for (int32 I = 1; I < Spans.Num(); ++I)
		if (Spans[I - 1].Value > Spans[I].Key) return R.Fail(TEXT("clusters"), Spans[I].Key, TEXT("overlapping cluster data"));
	if (ReadLODs == LODCount && StreamCursor != uint64(Streaming.Num())) return R.Fail(TEXT("streaming indices"), StreamCursor, TEXT("unused streaming index data"));
	if (!R.Ok()) return false;
	Out = MoveTemp(Mesh);
	return true;
}
