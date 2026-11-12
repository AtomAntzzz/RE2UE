#include "REFormats.h"
#include "REBinaryReader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

bool RE2UE::ReadMesh(TConstArrayView<uint8> Bytes, const FString& Source, FREMesh& Out, FString& Error)
{
	// DD2 .240423143 header: names=20, LOD=32, vertex header=72, bones=104,
	// material name indices=112, bone name indices=120, name pointer table=136.
	// Vertex header: declarations=0, buffer=8, buffer bytes=24, indices=28, declaration count=32.
	// LOD header: count=0, materials=1, index width=6, LOD0 pointer=64.
	FREBinaryReader R(Bytes, Source, Error);
	if (!R.Range(0, 144, 1, TEXT("MESH header")))
	{
		return false;
	}
	const uint32 Version = R.Read<uint32>(4, TEXT("version"));
	const bool bCurrent = Version == 251205828;
	if (R.Read<uint32>(0, TEXT("magic")) != 0x4853454d || (Version != 230517984 && !bCurrent))
	{
		return R.Fail(TEXT("MESH header"), 0, TEXT("unsupported DD2 MESH version"));
	}
	if (bCurrent && !R.Range(0, 176, 1, TEXT("MESH header")))
	{
		return false;
	}
	if (R.Read<uint32>(8, TEXT("file size")) != uint32(Bytes.Num()))
	{
		return R.Fail(TEXT("file size"), 8, TEXT("declared length differs from input"));
	}
	FREMesh Mesh;
	// .260421070 / internal 251205828: 176-byte header and uint16 name count.
	const uint32 NameCount = bCurrent ? R.Read<uint16>(20, TEXT("name count")) : R.Read<uint32>(20, TEXT("name count"));
	const uint64 Main = R.Read<uint64>(bCurrent ? 48 : 32, TEXT("LOD header"));
	const uint64 BaseVB = R.Read<uint64>(bCurrent ? 88 : 72, TEXT("vertex header"));
	const uint64 BoneHeader = R.Read<uint64>(bCurrent ? 120 : 104, TEXT("bone header"));
	const uint64 MaterialIndices = R.Read<uint64>(bCurrent ? 128 : 112, TEXT("material names"));
	const uint64 BoneIndices = R.Read<uint64>(bCurrent ? 136 : 120, TEXT("bone names"));
	const uint64 Names = R.Read<uint64>(bCurrent ? 152 : 136, TEXT("name table"));
	if (!R.Range(Main, 72, 1, TEXT("LOD header")) || !R.Range(BaseVB, 48, 1, TEXT("vertex header")) || !R.Range(Names, NameCount, 8, TEXT("name table")))
	{
		return false;
	}
	Mesh.SourceLODCount = R.Read<uint8>(Main, TEXT("LOD count"));
	const uint8 MaterialCount = R.Read<uint8>(Main + 1, TEXT("material count"));
	const bool bIndex32 = R.Read<uint8>(Main + 6, TEXT("index width")) != 0;
	if (!Mesh.SourceLODCount || !MaterialCount)
	{
		return R.Fail(TEXT("LOD header"), Main, TEXT("empty geometry"));
	}
	auto ReadName = [&](uint64 IndexOffset) -> FString
	{
		uint16 Index = R.Read<uint16>(IndexOffset, TEXT("name index"));
		if (Index >= NameCount)
		{
			R.Fail(TEXT("name index"), IndexOffset, TEXT("outside name table"));
			return {};
		}
		return R.String(R.Read<uint64>(Names + Index * 8, TEXT("name pointer")), false, TEXT("name"));
	};
	if (!R.Range(MaterialIndices, MaterialCount, 2, TEXT("material name indices")))
	{
		return false;
	}
	for (uint32 I = 0; I < MaterialCount; ++I)
	{
		Mesh.Materials.Add(ReadName(MaterialIndices + I * 2));
	}
	TArray<uint16> Palette;
	if (BoneHeader)
	{
		if (!R.Range(BoneHeader, 48, 1, TEXT("bone header")))
		{
			return false;
		}
		uint32 Count = R.Read<uint32>(BoneHeader, TEXT("bone count"));
		uint32 PaletteCount = R.Read<uint32>(BoneHeader + 4, TEXT("bone palette count"));
		uint64 Hierarchy = R.Read<uint64>(BoneHeader + 16, TEXT("hierarchy"));
		uint64 Local = R.Read<uint64>(BoneHeader + 24, TEXT("local transforms"));
		if (!R.Range(Hierarchy, Count, 16, TEXT("hierarchy")) || !R.Range(Local, Count, 64, TEXT("local transforms")) || !R.Range(BoneIndices, Count, 2, TEXT("bone names")) ||
		    !R.Range(BoneHeader + 48, PaletteCount, 2, TEXT("bone palette")))
		{
			return false;
		}
		for (uint32 I = 0; I < Count; ++I)
		{
			FREBone Bone;
			Bone.Name = ReadName(BoneIndices + I * 2);
			Bone.Parent = R.Read<int16>(Hierarchy + I * 16 + 2, TEXT("bone parent"));
			if (Bone.Parent < -1 || Bone.Parent >= int32(I))
			{
				return R.Fail(TEXT("bone parent"), Hierarchy + I * 16 + 2, TEXT("parent must precede child"));
			}
			for (int32 Row = 0; Row < 4; ++Row)
			{
				for (int32 Col = 0; Col < 4; ++Col)
				{
					float V = R.Read<float>(Local + I * 64 + (Row * 4 + Col) * 4, TEXT("bone matrix"));
					if (!FMath::IsFinite(V))
					{
						return R.Fail(TEXT("bone matrix"), Local + I * 64, TEXT("non-finite transform"));
					}
					Bone.Local.M[Row][Col] = V;
				}
			}
			Mesh.Bones.Add(MoveTemp(Bone));
		}
		for (uint32 I = 0; I < PaletteCount; ++I)
		{
			uint16 Index = R.Read<uint16>(BoneHeader + 48 + I * 2, TEXT("bone palette"));
			if (Index >= Count)
			{
				return R.Fail(TEXT("bone palette"), BoneHeader + 48 + I * 2, TEXT("invalid bone index"));
			}
			Palette.Add(Index);
		}
	}
	struct FElement
	{
		uint16 Type, Stride;
		uint32 Offset;
	};
	struct FBuffer
	{
		TArray<FElement> Elements;
		uint64 ElementTable, VertexStart;
		uint32 BufferSize, IndexRelative;
		uint16 ElementCount;
		int32 UVChannels;
		FString Source;
	};
	TMap<uint8, FBuffer> Buffers;
	TArray<uint8> StreamingBytes;
	auto LoadBuffer = [&](uint8 BufferSlot) -> bool
	{
		if (Buffers.Contains(BufferSlot)) return true;
		const uint64 VB = BaseVB + (bCurrent ? uint64(BufferSlot) * 80 : 0);
		FString GeometrySource = Source;
		if (BufferSlot)
		{
			const uint64 Streaming = R.Read<uint64>(160, TEXT("streaming header"));
			if (!R.Range(Streaming, 16, 1, TEXT("streaming header")))
			{
				return false;
			}
			const uint32 StreamCount = R.Read<uint32>(Streaming, TEXT("streaming count"));
			const uint64 Entries = R.Read<uint64>(Streaming + 8, TEXT("streaming entries"));
			if (BufferSlot > StreamCount || !R.Range(Entries, StreamCount, 8, TEXT("streaming entries")))
			{
				return R.Fail(TEXT("geometry buffer slot"), VB, TEXT("outside streaming table"));
			}
			// The main and external buffer descriptors are consecutive 80-byte records.
			// VB identifies this slot in the consecutive descriptor table.
			if (!R.Range(VB, 80, 1, TEXT("streaming vertex header")))
			{
				return false;
			}
			const uint64 Entry = Entries + (BufferSlot - 1) * 8;
			if (R.Read<uint64>(VB + 8, TEXT("streaming buffer offset")) != R.Read<uint32>(Entry, TEXT("streaming range start")) ||
			    R.Read<uint32>(VB + 24, TEXT("streaming buffer length")) != R.Read<uint32>(Entry + 4, TEXT("streaming range length")))
			{
				return R.Fail(TEXT("streaming vertex header"), VB, TEXT("buffer disagrees with streaming range"));
			}
			FPaths::NormalizeFilename(GeometrySource);
			const FString Marker = TEXT("/natives/stm/");
			const int32 MarkerIndex = GeometrySource.Find(Marker, ESearchCase::IgnoreCase);
			if (MarkerIndex == INDEX_NONE)
			{
				return R.Fail(TEXT("streaming companion"), Streaming, TEXT("source must identify a natives/stm file"));
			}
			const int32 Split = MarkerIndex + Marker.Len();
			GeometrySource = GeometrySource.Left(Split) + TEXT("streaming/") + GeometrySource.Mid(Split);
			if (StreamingBytes.IsEmpty() && !FFileHelper::LoadFileToArray(StreamingBytes, *GeometrySource))
			{
				return R.Fail(TEXT("streaming companion"), Streaming, *(TEXT("cannot read ") + GeometrySource));
			}
		}
		const TConstArrayView<uint8> GeometryBytes = BufferSlot ? TConstArrayView<uint8>(StreamingBytes) : Bytes;
		FREBinaryReader Geometry(GeometryBytes, GeometrySource, Error);
		FBuffer Buffer;
		Buffer.Source = GeometrySource;
		Buffer.ElementTable = R.Read<uint64>(VB, TEXT("vertex elements"));
		Buffer.VertexStart = R.Read<uint64>(VB + 8, TEXT("vertex buffer"));
		Buffer.BufferSize = R.Read<uint32>(VB + 24, TEXT("buffer length"));
		Buffer.IndexRelative = R.Read<uint32>(VB + 28, TEXT("index offset"));
		Buffer.ElementCount = R.Read<uint16>(VB + 32, TEXT("element count"));
		if (!R.Range(Buffer.ElementTable, Buffer.ElementCount, 8, TEXT("vertex elements")) || !Geometry.Range(Buffer.VertexStart, Buffer.BufferSize, 1, TEXT("vertex buffer")))
		{
			return false;
		}
		if (Buffer.IndexRelative > Buffer.BufferSize)
		{
			return R.Fail(TEXT("index offset"), VB + 28, TEXT("outside buffer"));
		}
		const uint16 ExpectedStrides[] = {12, 8, 4, 4, 16, 4};
		uint32 Types = 0;
		for (uint32 I = 0; I < Buffer.ElementCount; ++I)
		{
			uint64 P = Buffer.ElementTable + I * 8;
			FElement E{R.Read<uint16>(P, TEXT("element type")), R.Read<uint16>(P + 2, TEXT("element stride")), R.Read<uint32>(P + 4, TEXT("element offset"))};
			if (E.Type > 5 || E.Stride != ExpectedStrides[E.Type] || (Types & (1 << E.Type)))
			{
				return R.Fail(TEXT("vertex declaration"), P, TEXT("unsupported or duplicate element"));
			}
			Types |= 1 << E.Type;
			Buffer.Elements.Add(E);
		}
		if ((Types & 7) != 7 || (!Mesh.Bones.IsEmpty() && !(Types & (1 << 4))))
		{
			return R.Fail(TEXT("vertex declaration"), Buffer.ElementTable, TEXT("missing required attribute"));
		}
		Buffer.UVChannels = (Types & (1 << 3)) ? 2 : 1;
		if (!R.Ok() || !Geometry.Ok()) return false;
		Buffers.Add(BufferSlot, MoveTemp(Buffer));
		return true;
	};
	if (!R.Range(Main + 64, Mesh.SourceLODCount, 8, TEXT("LOD pointers"))) return false;
	for (int32 LODIndex = 0; LODIndex < Mesh.SourceLODCount; ++LODIndex)
	{
		auto& MeshLOD = Mesh.LODs.AddDefaulted_GetRef();
		const uint64 LOD = R.Read<uint64>(Main + 64 + LODIndex * 8, TEXT("LOD"));
		if (!R.Range(LOD, 16, 1, TEXT("LOD"))) return false;
		const uint8 GroupCount = R.Read<uint8>(LOD, TEXT("group count"));
		const uint64 Groups = R.Read<uint64>(LOD + 8, TEXT("group table"));
		if (!GroupCount || !R.Range(Groups, GroupCount, 8, TEXT("group table")))
		{
			return R.Fail(TEXT("group table"), Groups, TEXT("empty or invalid LOD groups"));
		}
		const uint32 SubmeshStride = bCurrent ? 32 : 28;
		const uint32 GeometryFieldOffset = bCurrent ? 8 : 4;
		for (uint32 G = 0; G < GroupCount; ++G)
		{
			const uint64 Group = R.Read<uint64>(Groups + G * 8, TEXT("group"));
			if (!R.Range(Group, 16, 1, TEXT("group")))
			{
				return false;
			}
			const uint8 SubCount = R.Read<uint8>(Group + 1, TEXT("submesh count"));
			const uint32 GroupVertices = R.Read<uint32>(Group + 8, TEXT("group vertices"));
			if (!SubCount || !R.Range(Group + 16, SubCount, SubmeshStride, TEXT("submeshes")))
			{
				return R.Fail(TEXT("submeshes"), Group + 16, TEXT("empty or invalid LOD submeshes"));
			}
			const uint32 GroupVertexStart = R.Read<uint32>(Group + 16 + GeometryFieldOffset + 8, TEXT("group first vertex"));
			const uint64 GroupEnd = uint64(GroupVertexStart) + GroupVertices;
			for (uint32 S = 0; S < SubCount; ++S)
			{
				const uint64 P = Group + 16 + S * SubmeshStride;
				FRESubMesh Sub;
				Sub.Material = bCurrent ? R.Read<uint8>(P, TEXT("submesh material")) : R.Read<uint16>(P, TEXT("submesh material"));
				const uint8 BufferSlot = bCurrent ? R.Read<uint8>(P + 2, TEXT("geometry buffer slot")) : 0;
				if (!LoadBuffer(BufferSlot)) return false;
				const auto& Buffer = Buffers.FindChecked(BufferSlot);
				FREBinaryReader Geometry(BufferSlot ? TConstArrayView<uint8>(StreamingBytes) : Bytes, Buffer.Source, Error);
				const auto& Elements = Buffer.Elements;
				const uint64 VertexStart = Buffer.VertexStart;
				const uint32 BufferSize = Buffer.BufferSize, IndexRelative = Buffer.IndexRelative;
				MeshLOD.UVChannels = FMath::Max(MeshLOD.UVChannels, Buffer.UVChannels);
				const uint32 IndexCount = R.Read<uint32>(P + GeometryFieldOffset, TEXT("index count"));
				const uint32 IndexStart = R.Read<uint32>(P + GeometryFieldOffset + 4, TEXT("first index"));
				const uint32 First = R.Read<uint32>(P + GeometryFieldOffset + 8, TEXT("first vertex"));
				const uint64 End = S + 1 < SubCount ? R.Read<uint32>(P + SubmeshStride + GeometryFieldOffset + 8, TEXT("next vertex")) : GroupEnd;
				if (Sub.Material >= MaterialCount || First < GroupVertexStart || End < First || End > GroupEnd || IndexCount % 3)
				{
					return R.Fail(TEXT("submesh"), P, TEXT("invalid material or geometry range"));
				}
				Sub.FirstVertex = MeshLOD.Vertices.Num();
				Sub.VertexCount = int32(End - First);
				for (const auto& E : Elements)
				{
					if (uint64(E.Offset) + End * E.Stride > IndexRelative)
					{
						return R.Fail(TEXT("vertex attribute"), VertexStart + E.Offset, TEXT("outside vertex region"));
					}
				}
				for (uint64 V = First; V < End; ++V)
				{
					FREVertex Vertex{};
					for (const auto& E : Elements)
					{
						const uint64 A = VertexStart + E.Offset + V * E.Stride;
						switch (E.Type)
						{
						case 0:
							Vertex.Position = FVector3f(Geometry.Read<float>(A, TEXT("position")), Geometry.Read<float>(A + 4, TEXT("position")), Geometry.Read<float>(A + 8, TEXT("position")));
							if (Vertex.Position.ContainsNaN())
							{
								return Geometry.Fail(TEXT("position"), A, TEXT("non-finite position"));
							}
							break;
						case 1:
							for (int32 C = 0; C < 3; ++C)
							{
								Vertex.Normal[C] = FMath::Max(-1.f, Geometry.Read<int8>(A + C, TEXT("normal")) / 127.f);
								Vertex.Tangent[C] = FMath::Max(-1.f, Geometry.Read<int8>(A + 4 + C, TEXT("tangent")) / 127.f);
							}
							Vertex.TangentSign = Geometry.Read<int8>(A + 7, TEXT("tangent sign")) < 0 ? -1.f : 1.f;
							break;
						case 2:
						case 3:
							Vertex.UV[E.Type - 2] = FVector2f(Geometry.Half(A, TEXT("UV")), Geometry.Half(A + 2, TEXT("UV")));
							if (Vertex.UV[E.Type - 2].ContainsNaN())
							{
								return Geometry.Fail(TEXT("UV"), A, TEXT("non-finite UV"));
							}
							break;
						case 4:
						{
							float Sum = 0;
							for (int32 W = 0; W < 8; ++W)
							{
								const uint8 Weight = Geometry.Read<uint8>(A + 8 + W, TEXT("weight"));
								if (!Weight)
								{
									continue;
								}
								const uint8 Bone = Geometry.Read<uint8>(A + W, TEXT("weight bone"));
								if (!Palette.IsValidIndex(Bone))
								{
									return Geometry.Fail(TEXT("weight bone"), A + W, TEXT("outside bone palette"));
								}
								Vertex.Bones[W] = Palette[Bone];
								Vertex.Weights[W] = Weight / 255.f;
								Sum += Vertex.Weights[W];
							}
							if (Sum <= 0 && !Palette.IsEmpty())
							{
								return Geometry.Fail(TEXT("weights"), A + 8, TEXT("unweighted skeletal vertex"));
							}
							if (Sum > 0)
							{
								for (float& W : Vertex.Weights)
								{
									W /= Sum;
								}
							}
							break;
						}
						case 5:
							Vertex.Color = FColor(
							    Geometry.Read<uint8>(A, TEXT("color")), Geometry.Read<uint8>(A + 1, TEXT("color")), Geometry.Read<uint8>(A + 2, TEXT("color")), Geometry.Read<uint8>(A + 3, TEXT("color")));
							break;
						}
					}
					MeshLOD.Vertices.Add(Vertex);
				}
				uint32 Width = bIndex32 ? 4 : 2;
				if ((uint64(IndexStart) + IndexCount) * Width > BufferSize - IndexRelative)
				{
					return R.Fail(TEXT("indices"), P + GeometryFieldOffset + 4, TEXT("outside index buffer"));
				}
				for (uint32 I = 0; I < IndexCount; ++I)
				{
					uint64 A = VertexStart + IndexRelative + (uint64(IndexStart) + I) * Width;
					uint32 Index = bIndex32 ? Geometry.Read<uint32>(A, TEXT("index")) : Geometry.Read<uint16>(A, TEXT("index"));
					if (Index >= uint32(Sub.VertexCount))
					{
						return Geometry.Fail(TEXT("index"), A, TEXT("outside submesh vertices"));
					}
					Sub.Indices.Add(Sub.FirstVertex + Index);
				}
				if (!Geometry.Ok()) return false;
				MeshLOD.SubMeshes.Add(MoveTemp(Sub));
			}
		}
		if (!R.Ok())
		{
			return false;
		}
	}
	// Some rigid DD2 objects retain attachment bones but have no skin palette.
	// Their vertex weights are zero; importing these as skeletal would invent skinning.
	if (Palette.IsEmpty())
	{
		Mesh.Bones.Reset();
	}
	Out = MoveTemp(Mesh);
	return true;
}
