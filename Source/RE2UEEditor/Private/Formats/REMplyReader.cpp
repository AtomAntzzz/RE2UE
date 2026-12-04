#include "REFormats.h"
#include "RE2UELog.h"
#include "REBinaryReader.h"

bool RE2UE::ReadMply(TConstArrayView<uint8> Bytes, const FString& Source, FREMesh& Out, FString& Error, EREMeshReadMode Mode, int32 MaxLODs)
{
	// DD2, Wilds, Onimusha and PRAGMATA keep compressed meshlet attributes
	// and byte indices in the main file; streaming holds an index copy.
	FREBinaryReader R(Bytes, Source, Error);
	if (!R.Range(0, 176, 1, TEXT("MPLY header")))
	{
		return false;
	}
	const uint32 Version = R.Read<uint32>(4, TEXT("version"));
	const bool bWilds = Version == 240704828;
	const bool bRE9 = Version == 250904410;
	const bool bPragmata = Version == 250707828;
	if (R.Read<uint32>(0, TEXT("magic")) != 0x594c504d ||
	    (Version != 251205828 && Version != 250203152 && !bWilds && !bPragmata && !bRE9))
	{
		return R.Fail(TEXT("MPLY header"), 0, TEXT("unsupported MPLY version"));
	}
	if (R.Read<uint32>(8, TEXT("file size")) != uint32(Bytes.Num()))
	{
		return R.Fail(TEXT("file size"), 8, TEXT("declared length differs from input"));
	}
	const uint32 NameCount = R.Read<uint16>(20, TEXT("name count"));
	const uint64 GPU = R.Read<uint64>(40, TEXT("meshlet buffer"));
	const uint64 Layout = R.Read<uint64>(56, TEXT("meshlet layout"));
	const uint64 BVH = R.Read<uint64>(64, TEXT("meshlet BVH"));
	const uint64 BoneHeader = R.Read<uint64>(120, TEXT("bone header"));
	const uint64 MaterialIndices = R.Read<uint64>(128, TEXT("material names"));
	const uint64 BoneIndices = R.Read<uint64>(136, TEXT("bone names"));
	const uint64 Names = R.Read<uint64>(152, TEXT("name table"));
	if (!R.Range(GPU, 1, 1, TEXT("meshlet buffer")) ||
	    !R.Range(Layout, 160, 1, TEXT("meshlet layout")) ||
	    !R.Range(BVH, 128, 1, TEXT("meshlet BVH")) ||
	    !R.Range(Names, NameCount, 8, TEXT("name table")))
	{
		return false;
	}
	FREMesh Mesh;
	const bool bThumbnail = Mode == EREMeshReadMode::StaticThumbnail;
	int32 ReplacedUVs = 0, UnweightedVertices = 0;
	Mesh.SourceLODCount = R.Read<uint8>(Layout + 20, TEXT("LOD count"));
	if (Mesh.SourceLODCount < 1 || Mesh.SourceLODCount > 8 ||
	    R.Read<uint64>(Layout, TEXT("layout meshlet buffer")) != GPU)
	{
		return R.Fail(TEXT("meshlet layout"), Layout, TEXT("invalid LOD count or buffer pointer"));
	}
	auto ReadName = [&](uint16 Index, uint64 Offset) -> FString
	{
		if (Index >= NameCount)
		{
			R.Fail(TEXT("name index"), Offset, TEXT("outside name table"));
			return {};
		}
		return R.String(R.Read<uint64>(Names + uint64(Index) * 8, TEXT("name pointer")), false, TEXT("name"));
	};
	TArray<uint16> Palette;
	uint32 BoneCount = 0;
	if (BoneHeader)
	{
		if (!R.Range(BoneHeader, 48, 1, TEXT("bone header")))
		{
			return false;
		}
		BoneCount = R.Read<uint32>(BoneHeader, TEXT("bone count"));
		const uint32 PaletteCount = R.Read<uint32>(BoneHeader + 4, TEXT("bone palette count"));
		const uint64 Hierarchy = R.Read<uint64>(BoneHeader + 16, TEXT("hierarchy"));
		const uint64 Local = R.Read<uint64>(BoneHeader + 24, TEXT("local transforms"));
		if (!R.Range(Hierarchy, BoneCount, 16, TEXT("hierarchy")) ||
		    !R.Range(Local, BoneCount, 64, TEXT("local transforms")) ||
		    !R.Range(BoneIndices, BoneCount, 2, TEXT("bone names")) ||
		    !R.Range(BoneHeader + 48, PaletteCount, 2, TEXT("bone palette")))
		{
			return false;
		}
		for (uint32 I = 0; I < BoneCount; ++I)
		{
			FREBone Bone;
			const uint64 NameEntry = BoneIndices + I * 2;
			Bone.Name = ReadName(R.Read<uint16>(NameEntry, TEXT("bone name index")), NameEntry);
			Bone.Parent = R.Read<int16>(Hierarchy + I * 16 + 2, TEXT("bone parent"));
			if (Bone.Parent < -1 || Bone.Parent >= int32(I))
			{
				return R.Fail(TEXT("bone parent"), Hierarchy + I * 16 + 2, TEXT("parent must precede child"));
			}
			for (int32 Row = 0; Row < 4; ++Row)
			{
				for (int32 Col = 0; Col < 4; ++Col)
				{
					const float Value = R.Read<float>(Local + I * 64 + (Row * 4 + Col) * 4, TEXT("bone matrix"));
					if (!FMath::IsFinite(Value))
					{
						return R.Fail(TEXT("bone matrix"), Local + I * 64, TEXT("non-finite transform"));
					}
					Bone.Local.M[Row][Col] = Value;
				}
			}
			Mesh.Bones.Add(MoveTemp(Bone));
		}
		for (uint32 I = 0; I < PaletteCount; ++I)
		{
			const uint16 Index = R.Read<uint16>(BoneHeader + 48 + I * 2, TEXT("bone palette"));
			if (Index >= BoneCount)
			{
				return R.Fail(TEXT("bone palette"), BoneHeader + 48 + I * 2, TEXT("invalid bone index"));
			}
			Palette.Add(Index);
		}
	}
	if (Mode == EREMeshReadMode::SkeletonPreview)
	{
		if (!R.Ok()) return false;
		if (Palette.IsEmpty()) Mesh.Bones.Reset();
		Out = MoveTemp(Mesh);
		return true;
	}
	if (NameCount <= BoneCount)
	{
		return R.Fail(TEXT("name count"), 20, TEXT("no material names"));
	}
	const uint32 MaterialCount = NameCount - BoneCount;
	if (!R.Range(MaterialIndices, MaterialCount, 2, TEXT("material name indices")))
	{
		return false;
	}
	// Keep the authored slot order for UE. Unlike ordinary MESH submeshes, MPLY
	// clusters identify a material by its index in the raw name table.
	TArray<int32> SlotByNameIndex;
	SlotByNameIndex.Init(INDEX_NONE, NameCount);
	for (uint32 Slot = 0; Slot < MaterialCount; ++Slot)
	{
		const uint64 NameEntry = MaterialIndices + Slot * 2;
		const uint16 NameIndex = R.Read<uint16>(NameEntry, TEXT("material name index"));
		Mesh.Materials.Add(ReadName(NameIndex, NameEntry));
		if (!R.Ok())
		{
			return false;
		}
		if (SlotByNameIndex[NameIndex] != INDEX_NONE)
		{
			return R.Fail(TEXT("material name index"), NameEntry, TEXT("duplicate material slot"));
		}
		SlotByNameIndex[NameIndex] = Slot;
	}
	const int32 LODCount = bThumbnail ? 1 : FMath::Min<int32>(Mesh.SourceLODCount, MaxLODs);
	for (int32 LODIndex = 0; LODIndex < LODCount; ++LODIndex)
	{
		auto& LOD = Mesh.LODs.AddDefaulted_GetRef();
		const uint32 ClusterCount = R.Read<uint16>(BVH + 32 + LODIndex * 4, TEXT("LOD cluster count"));
		const uint64 CompactBase = R.Read<uint64>(BVH, TEXT("compact headers"));
		if (!R.Range(CompactBase, 1, 1, TEXT("compact headers")))
		{
			return false;
		}
		const uint64 Compact = CompactBase + R.Read<uint32>(BVH + 64 + LODIndex * 4, TEXT("LOD compact offset"));
		const uint64 Table = GPU + R.Read<uint32>(Layout + 40 + LODIndex * 4, TEXT("LOD table offset"));
		if (!ClusterCount || !R.Range(Compact, ClusterCount, 16, TEXT("compact headers")) ||
		    !R.Range(Table, uint64(ClusterCount) + 1, 4, TEXT("LOD table")))
		{
			return R.Fail(TEXT("LOD"), Table, TEXT("empty or invalid cluster table"));
		}
		if (R.Read<uint32>(Table, TEXT("LOD entry count")) != ClusterCount)
		{
			return R.Fail(TEXT("LOD entry count"), Table, TEXT("cluster counts disagree"));
		}
		for (uint32 I = 0; I < ClusterCount; ++I)
		{
			const uint64 Entry = GPU + R.Read<uint32>(Table + 4 + I * 4, TEXT("cluster offset"));
			if (!R.Range(Entry, 32, 1, TEXT("cluster header")))
			{
				return false;
			}
			const uint32 VertexCount = R.Read<uint8>(Entry + 12, TEXT("cluster vertex count"));
			const uint32 IndexCount = uint32(R.Read<uint8>(Entry + 13, TEXT("cluster face count"))) * 3;
			const uint32 MaterialNameIndex = R.Read<uint8>(Entry + 14, TEXT("cluster material"));
			const uint64 Packed = R.Read<uint64>(Compact + I * 16, TEXT("compact cluster"));
			const uint32 Flags = R.Read<uint32>(Entry + 28, TEXT("cluster flags"));
			const bool bSkin = !bWilds && (Flags & 0x40);
			if (!VertexCount || !IndexCount || MaterialNameIndex >= NameCount || SlotByNameIndex[MaterialNameIndex] == INDEX_NONE ||
			    VertexCount != (Packed & 255) ||
			    IndexCount != ((Packed >> 8) & 511) || MaterialNameIndex != ((Packed >> 23) & 255))
			{
				return R.Fail(TEXT("cluster header"), Entry, TEXT("invalid or inconsistent geometry counts/material"));
			}
			// 0x4000 changes the meshlet metadata, not the attribute lengths. 0x8000
			// stores a tangent bitset only for the normal-only layout in this version.
			if ((Flags & 0x3000) == 0x3000 || (Flags & 0x800))
			{
				return R.Fail(TEXT("cluster flags"), Entry + 28, TEXT("unsupported position or skin encoding"));
			}
			if (!Palette.IsEmpty() && !bSkin)
			{
				return R.Fail(TEXT("cluster skin"), Entry + 28, TEXT("deforming meshlet is missing weights"));
			}
			const uint32 PositionBits = Flags & 0x2000 ? 8 : Flags & 0x1000 ? 10 : 16;
			const uint32 PositionStride = PositionBits == 8 ? 3 : PositionBits == 10 ? 4 : 6;
			const uint64 Positions = GPU + R.Read<uint32>(Compact + I * 16 + 8, TEXT("cluster positions"));
			if (Positions != Align(Entry + 32 + IndexCount, uint64(4)))
			{
				return R.Fail(TEXT("cluster positions"), Positions, TEXT("position pointer disagrees with cluster layout"));
			}
			if (!R.Range(Entry + 32, IndexCount, 1, TEXT("cluster indices")) ||
			    !R.Range(Positions, VertexCount, PositionStride, TEXT("cluster positions")))
			{
				return false;
			}
			uint64 Cursor = Align(Positions + VertexCount * PositionStride, uint64(4));
			const uint64 Normals = Cursor;
			const uint32 NormalStride = Flags & (bWilds ? 0x40 : 0x20) ? 4 : 8;
			const uint32 NormalCount = Flags & 1 ? 1 : VertexCount;
			if (!R.Range(Cursor, NormalCount, NormalStride, TEXT("cluster normals")))
			{
				return false;
			}
			Cursor += NormalCount * NormalStride;
			LOD.bRecomputeTangents |= NormalStride == 4;
			if (!bPragmata && (Flags & 0x8000) && (bWilds || NormalStride == 4))
			{
				const uint32 Size = ((VertexCount + 31) / 32) * 4;
				if (!R.Range(Cursor, Size, 1, TEXT("tangent bitset")))
				{
					return false;
				}
				Cursor += Size;
			}
			uint64 UVs[3] = {};
			for (uint32 Channel = 0; Channel < 3; ++Channel)
			{
				if (Channel == 0 || (Flags & (0x100 << Channel)))
				{
					UVs[Channel] = Cursor;
					const uint32 Count = Flags & (2 << Channel) ? 1 : VertexCount;
					if (!R.Range(Cursor, Count, 4, TEXT("cluster UVs")))
					{
						return false;
					}
					Cursor += Count * 4;
					LOD.UVChannels = FMath::Max(LOD.UVChannels, int32(Channel + 1));
				}
			}
			const uint64 Skin = Cursor;
			if (bSkin)
			{
				const uint32 Count = Flags & 0x80 ? 1 : VertexCount;
				if (!R.Range(Cursor, Count, 16, TEXT("cluster skin")))
				{
					return false;
				}
				Cursor += Count * 16;
			}
			const uint64 Colors = Cursor;
			if (Flags & 0x100)
			{
				const uint32 Count = Flags & 0x10 ? 1 : VertexCount;
				if (!R.Range(Cursor, Count, 4, TEXT("cluster colors")))
				{
					return false;
				}
				Cursor += Count * 4;
			}
			if (I + 1 < ClusterCount && Cursor != GPU + R.Read<uint32>(Table + 8 + I * 4, TEXT("next cluster")))
			{
				return R.Fail(TEXT("cluster attributes"), Cursor, TEXT("attribute sizes disagree with next cluster"));
			}
			// Compact 8/10-bit positions retain the 16-bit quantization step;
			// only the midpoint and stored integer width change.
			const double PositionStep = FMath::Pow(2.0, int32(Flags >> 24) - 127) / 65535.0;
			const double CenterScale = FMath::Pow(2.0, int32((Flags >> 16) & 255) - 127);
			const double Midpoint = ((1u << PositionBits) - 1) * 0.5;
			FVector3d Center;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Center[Axis] = R.Read<float>(Entry + Axis * 4, TEXT("part center")) +
				               (R.Read<uint16>(Entry + 16 + Axis * 4, TEXT("cluster center")) / 65535.0 - 0.5) * CenterScale;
			}
			FRESubMesh Sub;
			Sub.Material = SlotByNameIndex[MaterialNameIndex];
			Sub.FirstVertex = LOD.Vertices.Num();
			Sub.VertexCount = VertexCount;
			for (uint32 V = 0; V < VertexCount; ++V)
			{
				FREVertex Vertex{};
				Vertex.Tangent = FVector3f::ZeroVector;
				for (FVector2f& UV : Vertex.UV)
				{
					UV = FVector2f::ZeroVector;
				}
				const uint64 P = Positions + V * PositionStride;
				const uint32 PositionWord = PositionBits == 10 ? R.Read<uint32>(P, TEXT("packed position")) : 0;
				const uint64 N = Normals + (Flags & 1 ? 0 : V * NormalStride);
				for (uint32 Axis = 0; Axis < 3; ++Axis)
				{
					const uint32 Raw = PositionBits == 8 ? R.Read<uint8>(P + Axis, TEXT("position")) :
					                   PositionBits == 10 ? ((PositionWord >> (Axis * 10)) & 1023) :
					                   R.Read<uint16>(P + Axis * 2, TEXT("position"));
					Vertex.Position[Axis] = float(Center[Axis] + (double(Raw) - Midpoint) * PositionStep);
					Vertex.Normal[Axis] = FMath::Max(-1.f, R.Read<int8>(N + Axis, TEXT("normal")) / 127.f);
					if (NormalStride == 8)
					{
						Vertex.Tangent[Axis] = FMath::Max(-1.f, R.Read<int8>(N + 4 + Axis, TEXT("tangent")) / 127.f);
					}
				}
				if (Vertex.Position.ContainsNaN())
				{
					return R.Fail(TEXT("position"), P, TEXT("non-finite position"));
				}
				if (NormalStride == 8)
				{
					Vertex.TangentSign = R.Read<int8>(N + 7, TEXT("tangent sign")) < 0 ? -1.f : 1.f;
				}
				for (uint32 Channel = 0; Channel < 3; ++Channel)
				{
					if (UVs[Channel])
					{
						const uint64 U = UVs[Channel] + (Flags & (2 << Channel) ? 0 : V * 4);
						Vertex.UV[Channel] = FVector2f(R.Half(U, TEXT("UV")), R.Half(U + 2, TEXT("UV")));
						if (Vertex.UV[Channel].ContainsNaN())
						{
							if (!bThumbnail) return R.Fail(TEXT("UV"), U, TEXT("non-finite UV"));
							Vertex.UV[Channel] = FVector2f::ZeroVector;
							++ReplacedUVs;
						}
					}
				}
				if (bThumbnail && bSkin && !Palette.IsEmpty() && R.Read<uint64>(Skin + (Flags & 0x80 ? 0 : V * 16) + 8, TEXT("weight bytes")) == 0) ++UnweightedVertices;
				if (bSkin && !bThumbnail)
				{
					const uint64 W = Skin + (Flags & 0x80 ? 0 : V * 16);
					const bool bPackedBones = Version != 251205828 && !bRE9;
					if (bPackedBones &&
					    ((R.Read<uint32>(W, TEXT("packed weight bones")) >> 30) != 3 ||
					     (R.Read<uint32>(W + 4, TEXT("packed weight bones")) >> 30) != 3 ||
					     R.Read<uint16>(W + 14, TEXT("unused weights"))))
					{
						return R.Fail(TEXT("cluster skin"), W, TEXT("unsupported packed weight layout"));
					}
					uint32 Sum = 0;
					for (uint32 Influence = 0; Influence < (bPackedBones ? 6u : 8u); ++Influence)
					{
						const uint8 Weight = R.Read<uint8>(W + 8 + Influence, TEXT("weight"));
						const uint16 Bone = bPackedBones ?
						    (R.Read<uint32>(W + (Influence / 3) * 4, TEXT("weight bone")) >> ((Influence % 3) * 10)) & 1023 :
						    R.Read<uint8>(W + Influence, TEXT("weight bone"));
						if (Weight && !Palette.IsValidIndex(Bone))
						{
							return R.Fail(TEXT("weight bone"), W + Influence, TEXT("outside bone palette"));
						}
						Vertex.Bones[Influence] = Weight ? Palette[Bone] : 0;
						Vertex.Weights[Influence] = Weight / 255.f;
						Sum += Weight;
					}
					if (!Sum && !Palette.IsEmpty())
					{
						return R.Fail(TEXT("weights"), W, TEXT("zero total weight"));
					}
					if (Sum)
					{
						for (float& Weight : Vertex.Weights)
						{
							Weight *= 255.f / Sum;
						}
					}
				}
				if (Flags & 0x100)
				{
					const uint64 C = Colors + (Flags & 0x10 ? 0 : V * 4);
					Vertex.Color = FColor(R.Read<uint8>(C, TEXT("color")), R.Read<uint8>(C + 1, TEXT("color")),
					    R.Read<uint8>(C + 2, TEXT("color")), R.Read<uint8>(C + 3, TEXT("color")));
				}
				LOD.Vertices.Add(Vertex);
			}
			for (uint32 Index = 0; Index < IndexCount; ++Index)
			{
				const uint8 Local = R.Read<uint8>(Entry + 32 + Index, TEXT("triangle index"));
				if (Local >= VertexCount)
				{
					return R.Fail(TEXT("triangle index"), Entry + 32 + Index, TEXT("outside cluster"));
				}
				Sub.Indices.Add(uint32(Sub.FirstVertex) + Local);
			}
			LOD.SubMeshes.Add(MoveTemp(Sub));
		}
	}
	if (!R.Ok())
	{
		return false;
	}
	// Six DD2 props retain authoring bones but have no palette and all-zero
	// weights. They have no deformation; nonzero weights were rejected above.
	if (Palette.IsEmpty())
	{
		Mesh.Bones.Reset();
	}
	if (ReplacedUVs || UnweightedVertices)
	{
		UE_LOG(LogRE2UE, Warning, TEXT("Static thumbnail %s: replaced %d non-finite UV pairs, ignored skinning on %d unweighted vertices"), *Source, ReplacedUVs, UnweightedVertices);
	}
	Out = MoveTemp(Mesh);
	return true;
}
