#include "REFormats.h"
#include "RE2UELog.h"
#include "REBinaryReader.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

bool RE2UE::ReadMeshSkeletonPreview(const FString& Source, FREMesh& Out, FString& Error)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *Source))
	{
		Error = FText::Format(NSLOCTEXT("RE2UE", "MeshPreviewReadFailed", "Could not read the source mesh {0}."), FText::FromString(Source)).ToString();
		return false;
	}
	const bool bMply = Bytes.Num() >= 4 && FMemory::Memcmp(Bytes.GetData(), "MPLY", 4) == 0;
	return bMply ? ReadMply(Bytes, Source, Out, Error, EREMeshReadMode::SkeletonPreview) :
	    ReadMesh(Bytes, Source, Out, Error, EREMeshReadMode::SkeletonPreview);
}

bool RE2UE::ReadMesh(TConstArrayView<uint8> Bytes, const FString& Source, FREMesh& Out, FString& Error, EREMeshReadMode Mode, int32 MaxLODs)
{
	// DD2 .240423143 header: names=20, LOD=32, vertex header=72, bones=104,
	// material name indices=112, bone name indices=120, name pointer table=136.
	// Vertex header: declarations=0, buffer=8, buffer bytes=24, indices=28, declaration count=32.
	// LOD header: count=0, materials=1, index width=6, LOD0 pointer=64.
	FREBinaryReader R(Bytes, Source, Error);
	if (!R.Range(0, 12, 1, TEXT("MESH header")))
	{
		return false;
	}
	const uint32 Version = R.Read<uint32>(4, TEXT("version"));
	const bool bDmc5 = Version == 386270720;
	const bool bLegacyRE4 = Version == 220822879;
	const bool bPackedBones = Version == 240704828 || Version == 250203152 || Version == 250707828;
	const bool bCurrent = Version == 251205828 || Version == 250904410 || bPackedBones;
	const bool bCompactStreamHeaders = Version == 250707828 || Version == 250904410;
	const uint32 MainBufferStride = Version == 240704828 ? 64 : bCompactStreamHeaders ? 96 : 80;
	if (R.Read<uint32>(0, TEXT("magic")) != 0x4853454d || (Version != 230517984 && !bDmc5 && !bLegacyRE4 && !bCurrent))
	{
		return R.Fail(TEXT("MESH header"), 0, TEXT("unsupported MESH version"));
	}
	if (!R.Range(0, bCurrent ? 176 : bLegacyRE4 ? 168 : bDmc5 ? 128 : 144, 1, TEXT("MESH header")))
	{
		return false;
	}
	if (R.Read<uint32>(8, TEXT("file size")) != uint32(Bytes.Num()))
	{
		return R.Fail(TEXT("file size"), 8, TEXT("declared length differs from input"));
	}
	FREMesh Mesh;
	const bool bThumbnail = Mode == EREMeshReadMode::StaticThumbnail;
	int32 ReplacedUVs = 0, UnweightedVertices = 0;
	// Current DD2, Wilds, Onimusha and PRAGMATA share the 176-byte top-level header.
	const uint32 NameCount = bDmc5 ? R.Read<uint16>(18, TEXT("name count")) : bCurrent ? R.Read<uint16>(20, TEXT("name count")) : R.Read<uint32>(20, TEXT("name count"));
	struct FHeaderOffsets
	{
		uint8 Main, Vertex, Skeleton, MaterialNames, BoneNames, Names;
	};
	const FHeaderOffsets Header = bDmc5 ? FHeaderOffsets{24, 80, 48, 96, 104, 120} :
	    bCurrent ? FHeaderOffsets{48, 88, 120, 128, 136, 152} :
	    FHeaderOffsets{32, 72, 104, 112, 120, uint8(bLegacyRE4 ? 144 : 136)};
	const uint64 BaseVB = R.Read<uint64>(Header.Vertex, TEXT("vertex header"));
	const uint64 ShadowHeader = bDmc5 ? R.Read<uint64>(32, TEXT("shadow LOD header")) : bLegacyRE4 ? R.Read<uint64>(40, TEXT("shadow LOD header")) : 0;
	// RE4 also stores a shadow LOD list when it reuses the main declarations and geometry.
	Mesh.bHasDedicatedShadow = ShadowHeader && (bDmc5 || R.Read<uint16>(BaseVB + 34, TEXT("total elements")) > R.Read<uint16>(BaseVB + 32, TEXT("main elements")));
	const bool bShadow = Mode == EREMeshReadMode::DedicatedShadow;
	if (bShadow && !Mesh.bHasDedicatedShadow) return R.Fail(TEXT("shadow LOD"), Header.Main + 8, TEXT("no dedicated shadow geometry"));
	const uint64 Main = bShadow ? ShadowHeader : R.Read<uint64>(Header.Main, TEXT("LOD header"));
	const uint64 BoneHeader = R.Read<uint64>(Header.Skeleton, TEXT("bone header"));
	const uint64 MaterialIndices = R.Read<uint64>(Header.MaterialNames, TEXT("material names"));
	const uint64 BoneIndices = R.Read<uint64>(Header.BoneNames, TEXT("bone names"));
	const uint64 Names = R.Read<uint64>(Header.Names, TEXT("name table"));
	const uint64 Occlusion = bDmc5 ? R.Read<uint64>(40, TEXT("occlusion LOD")) : bLegacyRE4 ? R.Read<uint64>(48, TEXT("occlusion LOD")) : bCurrent ? R.Read<uint64>(64, TEXT("occlusion LOD")) : 0;
	const bool bOcclusionOnly = (bCompactStreamHeaders || bDmc5 || bLegacyRE4) && !Main && Occlusion && !NameCount && !MaterialIndices && !BoneHeader;
	if (!Main && !bOcclusionOnly) return R.Fail(TEXT("LOD header"), Header.Main, TEXT("missing main geometry"));
	if (!R.Range(bOcclusionOnly ? Occlusion : Main, bOcclusionOnly ? 16 : 72, 1, TEXT("LOD header")) || !R.Range(BaseVB, 48, 1, TEXT("vertex header")) || !R.Range(Names, NameCount, 8, TEXT("name table")))
	{
		return false;
	}
	Mesh.SourceLODCount = bOcclusionOnly ? 1 : R.Read<uint8>(Main, TEXT("LOD count"));
	const uint8 MaterialCount = bOcclusionOnly ? 1 : R.Read<uint8>(Main + 1, TEXT("material count"));
	const bool bIndex32 = !bOcclusionOnly && R.Read<uint8>(Main + 6, TEXT("index width")) != 0;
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
		// Position-only occlusion meshes have a slot index but no material declarations.
		Mesh.Materials.Add(bOcclusionOnly ? TEXT("Occlusion") : ReadName(MaterialIndices + I * 2));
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
	// An additional bone bound denotes the implicit root after the stored palette.
	const uint64 Bounds = bDmc5 ? R.Read<uint64>(72, TEXT("bone bounds")) : bLegacyRE4 ? R.Read<uint64>(96, TEXT("bone bounds")) : 0;
	const bool bRootBone = (bDmc5 || bLegacyRE4) && !Mesh.Bones.IsEmpty() && Mesh.Bones[0].Parent == INDEX_NONE;
	// For legacy implicit root meshes, only the weights distinguish skinned
	// vertices from a rigid attachment. Let the regular reader decide that case.
	if (Mode == EREMeshReadMode::SkeletonPreview && (!Palette.IsEmpty() || !bRootBone))
	{
		if (!R.Ok()) return false;
		if (Palette.IsEmpty()) Mesh.Bones.Reset();
		Out = MoveTemp(Mesh);
		return true;
	}
	bool bTrailingRoot = false;
	if (bRootBone && Bounds)
	{
		const uint64 Count = R.Read<uint64>(Bounds, TEXT("bone bound count"));
		const uint64 Table = R.Read<uint64>(Bounds + 8, TEXT("bone bound table"));
		if (!R.Range(Table, Count, 32, TEXT("bone bounds"))) return false;
		bTrailingRoot = Count == uint64(Palette.Num()) + 1;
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
		uint64 IndexData;
		uint32 VertexBytes, IndexBytes;
		uint16 ElementCount;
		int32 UVChannels;
		int64 ExtraWeightOffset = -1;
		FString Source;
	};
	TMap<uint8, FBuffer> Buffers;
	TArray<uint8> StreamingBytes;
	auto LoadBuffer = [&](uint8 BufferSlot) -> bool
	{
		if (Buffers.Contains(BufferSlot)) return true;
		const uint64 VB = BaseVB + (BufferSlot ? MainBufferStride + uint64(BufferSlot - 1) * (bCompactStreamHeaders ? 80 : MainBufferStride) : 0);
		const bool bCompactStream = bCompactStreamHeaders && BufferSlot;
		if (!R.Range(VB, bCurrent ? (bCompactStream ? 80 : MainBufferStride) : 48, 1, TEXT("vertex header"))) return false;
		uint32 StreamStart = 0;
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
			const uint64 Entry = Entries + (BufferSlot - 1) * 8;
			StreamStart = R.Read<uint32>(Entry, TEXT("streaming range start"));
			if ((!bCompactStream && R.Read<uint64>(VB + 8, TEXT("streaming buffer offset")) != StreamStart) ||
			    R.Read<uint32>(VB + (bCompactStream ? 8 : 24), TEXT("streaming buffer length")) != R.Read<uint32>(Entry + 4, TEXT("streaming range length")))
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
		Buffer.ElementCount = R.Read<uint16>(VB + (bCompactStream ? 16 : 32), TEXT("element count"));
		Buffer.ElementTable = bCompactStream ?
		    R.Read<uint64>(BaseVB + 80, TEXT("streaming vertex elements")) + uint64(BufferSlot - 1) * Align(uint32(Buffer.ElementCount) * 8, 16u) :
		    R.Read<uint64>(VB, TEXT("vertex elements"));
		if (bShadow)
		{
			const uint16 Total = R.Read<uint16>(VB + 34, TEXT("total element count"));
			if (Total <= Buffer.ElementCount) return R.Fail(TEXT("shadow vertex declarations"), VB + 34, TEXT("missing secondary elements"));
			Buffer.ElementTable += uint64(Buffer.ElementCount) * 8;
			Buffer.ElementCount = Total - Buffer.ElementCount;
		}
		else if (bOcclusionOnly)
		{
			const uint16 TotalElements = R.Read<uint16>(VB + 34, TEXT("total element count"));
			if (TotalElements != Buffer.ElementCount + 1)
				return R.Fail(TEXT("occlusion vertex declaration"), VB + 34, TEXT("expected one position element after the main declarations"));
			Buffer.ElementTable += uint64(Buffer.ElementCount) * 8;
			Buffer.ElementCount = 1;
		}
		Buffer.VertexStart = bCompactStream ? StreamStart : R.Read<uint64>(VB + 8, TEXT("vertex buffer"));
		const uint32 FirstSize = R.Read<uint32>(VB + (bCompactStream ? 8 : 24), TEXT("buffer length"));
		const uint32 SecondSize = R.Read<uint32>(VB + (bCompactStream ? 12 : 28), TEXT("index offset"));
		// DMC5 stores two absolute buffer addresses and two independent lengths.
		Buffer.VertexBytes = bDmc5 ? FirstSize : SecondSize;
		Buffer.IndexData = bDmc5 ? R.Read<uint64>(VB + 16, TEXT("index buffer")) : Buffer.VertexStart + SecondSize;
		if (!bDmc5 && SecondSize > FirstSize) return R.Fail(TEXT("index offset"), VB + 28, TEXT("outside buffer"));
		Buffer.IndexBytes = bDmc5 ? SecondSize : FirstSize - SecondSize;
		if (bDmc5 && (Buffer.IndexData < Buffer.VertexStart || Buffer.IndexData - Buffer.VertexStart < Buffer.VertexBytes))
			return R.Fail(TEXT("index buffer"), VB + 16, TEXT("overlaps vertex buffer"));
		if (bShadow)
		{
			const uint32 StoredStart = R.Read<uint32>(VB + 36, TEXT("secondary index offset"));
			// RE4 measures from VertexStart. DMC5 measures from its separate index buffer.
			if (bLegacyRE4 && StoredStart <= SecondSize) return R.Fail(TEXT("secondary index offset"), VB + 36, TEXT("outside index buffer"));
			const uint32 Start = bLegacyRE4 ? StoredStart - SecondSize : StoredStart;
			if (!Start || Start >= Buffer.IndexBytes) return R.Fail(TEXT("secondary index offset"), VB + 36, TEXT("invalid secondary buffer"));
			Buffer.IndexData += Start;
			Buffer.IndexBytes -= Start;
		}
		if (!R.Range(Buffer.ElementTable, Buffer.ElementCount, 8, TEXT("vertex elements")) || !Geometry.Range(Buffer.VertexStart, Buffer.VertexBytes, 1, TEXT("vertex buffer")) ||
		    !Geometry.Range(Buffer.IndexData, Buffer.IndexBytes, 1, TEXT("index buffer")))
		{
			return false;
		}
		const uint16 ExpectedStrides[] = {12, 8, 4, 4, 16, 4, 4, 16};
		uint32 Types = 0;
		for (uint32 I = 0; I < Buffer.ElementCount; ++I)
		{
			uint64 P = Buffer.ElementTable + I * 8;
			FElement E{R.Read<uint16>(P, TEXT("element type")), R.Read<uint16>(P + 2, TEXT("element stride")), R.Read<uint32>(P + 4, TEXT("element offset"))};
			if ((E.Type > 5 && !(bPackedBones && E.Type == 7) && !((Version == 240704828 || Version == 250904410) && E.Type == 6)) || E.Stride != ExpectedStrides[E.Type] || (Types & (1 << E.Type)))
			{
				return R.Fail(TEXT("vertex declaration"), P, TEXT("unsupported or duplicate element"));
			}
			Types |= 1 << E.Type;
			if (E.Type == 7) Buffer.ExtraWeightOffset = E.Offset;
			Buffer.Elements.Add(E);
		}
		if ((bOcclusionOnly ? Types != 1 : (Types & 7) != 7) || ((!Palette.IsEmpty() || Buffer.ExtraWeightOffset >= 0) && !(Types & (1 << 4))))
		{
			return R.Fail(TEXT("vertex declaration"), Buffer.ElementTable, TEXT("missing required attribute"));
		}
		Buffer.UVChannels = (Types & (1 << 6)) ? 3 : (Types & (1 << 3)) ? 2 : 1;
		if (!R.Ok() || !Geometry.Ok()) return false;
		Buffers.Add(BufferSlot, MoveTemp(Buffer));
		return true;
	};
	const uint64 LodPointers = bDmc5 && !bOcclusionOnly ? R.Read<uint64>(Main + (bShadow ? 16 : 64), TEXT("LOD pointer table")) : Main + 64;
	if (!bOcclusionOnly && !R.Range(LodPointers, Mesh.SourceLODCount, 8, TEXT("LOD pointers"))) return false;
	const int32 LODCount = bThumbnail ? 1 : FMath::Min<int32>(Mesh.SourceLODCount, MaxLODs);
	for (int32 LODIndex = 0; LODIndex < LODCount; ++LODIndex)
	{
		auto& MeshLOD = Mesh.LODs.AddDefaulted_GetRef();
		MeshLOD.bRecomputeNormals = bOcclusionOnly;
		MeshLOD.bRecomputeTangents = bOcclusionOnly;
		const uint64 LOD = bOcclusionOnly ? Occlusion : R.Read<uint64>(LodPointers + LODIndex * 8, TEXT("LOD"));
		if (!R.Range(LOD, 16, 1, TEXT("LOD"))) return false;
		const uint8 GroupCount = R.Read<uint8>(LOD, TEXT("group count"));
		const uint64 Groups = R.Read<uint64>(LOD + 8, TEXT("group table"));
		if (!GroupCount || !R.Range(Groups, GroupCount, 8, TEXT("group table")))
		{
			return R.Fail(TEXT("group table"), Groups, TEXT("empty or invalid LOD groups"));
		}
		const uint32 SubmeshStride = bDmc5 ? 16 : bCurrent ? 32 : bLegacyRE4 ? 24 : 28;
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
				Sub.PartId = R.Read<uint8>(Group, TEXT("part ID"));
				Sub.Material = (bCurrent || bDmc5) ? R.Read<uint8>(P, TEXT("submesh material")) : R.Read<uint16>(P, TEXT("submesh material"));
				const uint8 BufferSlot = bCurrent ? R.Read<uint8>(P + 2, TEXT("geometry buffer slot")) : 0;
				if (!LoadBuffer(BufferSlot)) return false;
				const auto& Buffer = Buffers.FindChecked(BufferSlot);
				FREBinaryReader Geometry(BufferSlot ? TConstArrayView<uint8>(StreamingBytes) : Bytes, Buffer.Source, Error);
				const auto& Elements = Buffer.Elements;
				const uint64 VertexStart = Buffer.VertexStart;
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
					if (uint64(E.Offset) + End * E.Stride > Buffer.VertexBytes)
					{
						return R.Fail(TEXT("vertex attribute"), VertexStart + E.Offset, TEXT("outside vertex region"));
					}
				}
				for (uint64 V = First; V < End; ++V)
				{
					FREVertex Vertex{};
					// Type 6 may supply UV2 without a UV1 declaration. Preserve that gap as zero.
					for (FVector2f& UV : Vertex.UV) UV = FVector2f::ZeroVector;
					if (bOcclusionOnly)
					{
						Vertex.Normal = Vertex.Tangent = FVector3f::ZeroVector;
					}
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
						case 6:
						{
							// Wilds and RE9 type 6 is UV2, two half floats (REE-Lib MeshFile UV2).
							const int32 Channel = E.Type == 6 ? 2 : E.Type - 2;
							Vertex.UV[Channel] = FVector2f(Geometry.Half(A, TEXT("UV")), Geometry.Half(A + 2, TEXT("UV")));
							if (Vertex.UV[Channel].ContainsNaN())
							{
								if (!bThumbnail) return Geometry.Fail(TEXT("UV"), A, TEXT("non-finite UV"));
								Vertex.UV[Channel] = FVector2f::ZeroVector;
								++ReplacedUVs;
							}
							break;
						}
						case 4:
						{
							const bool bExtra = Buffer.ExtraWeightOffset >= 0;
							const uint64 Extra = bExtra ? VertexStart + Buffer.ExtraWeightOffset + V * 16 : 0;
							if (bThumbnail)
							{
								if (!Palette.IsEmpty() && Geometry.Read<uint64>(A + 8, TEXT("weight bytes")) == 0 && (!bExtra || Geometry.Read<uint32>(Extra + 8, TEXT("extra weights")) == 0)) ++UnweightedVertices;
								break;
							}
							// RE4 attachment meshes without a palette or bounds have no bone indices to remap.
							// The 19 weighted files use the sole implicit root. Four zero-weight files remain static.
							if (bLegacyRE4 && bRootBone && !Bounds && Palette.IsEmpty())
							{
								if (Geometry.Read<uint64>(A + 8, TEXT("rigid weight bytes")) != 0)
								{
									Vertex.Bones[0] = 0;
									Vertex.Weights[0] = 1.f;
									++Mesh.ImplicitRootVertices;
								}
								break;
							}
							if (bPackedBones && Palette.Num() > 1024)
							{
								// Wilds' three large rigid palettes use one wide index, repeated
								// in both words, with a 0xfff marker and one full-weight influence.
								const uint32 Word = Geometry.Read<uint32>(A, TEXT("wide rigid bone"));
								const uint32 Bone = Word & 0xfffff;
								if (Version != 240704828 || bExtra || (Word & 0xfff00000) != 0xfff00000 ||
								    Geometry.Read<uint32>(A + 4, TEXT("wide rigid bone copy")) != Word ||
								    Geometry.Read<uint64>(A + 8, TEXT("wide rigid weights")) != 255 || !Palette.IsValidIndex(Bone))
								{
									return Geometry.Fail(TEXT("wide rigid skin"), A, TEXT("unsupported wide-palette skin record"));
								}
								Vertex.Bones[0] = Palette[Bone];
								Vertex.Weights[0] = 1.f;
								break;
							}
							if (bPackedBones)
							{
								// Two 32-bit words each hold three 10-bit palette indices.
								// The extra record supplies indices 6..11, while weights 6..7
								// remain in the primary record and weights 8..11 use the extra one.
								for (uint32 Word = 0; Word < 2; ++Word)
								{
									if ((Geometry.Read<uint32>(A + Word * 4, TEXT("packed weight bones")) >> 30) != 3 ||
									    (bExtra && (Geometry.Read<uint32>(Extra + Word * 4, TEXT("extra weight bones")) >> 30) != 0))
									{
										return Geometry.Fail(TEXT("packed weight bones"), A, TEXT("invalid packed bone separators"));
									}
								}
								if (!bExtra && Geometry.Read<uint16>(A + 14, TEXT("unused weights")))
								{
									return Geometry.Fail(TEXT("weights"), A, TEXT("unsupported extra weight layout"));
								}
							}
							float Sum = 0;
							bool bUsedImplicitRoot = false;
							const int32 InfluenceCount = bExtra ? 12 : bPackedBones ? 6 : 8;
							for (int32 W = 0; W < InfluenceCount; ++W)
							{
								const uint8 Weight = Geometry.Read<uint8>(W < 8 ? A + 8 + W : Extra + W, TEXT("weight"));
								if (!Weight) continue;
								const uint64 BoneOffset = (W < 6 ? A : Extra) + ((W % 6) / 3) * 4;
								const uint16 Bone = bPackedBones ?
								    (Geometry.Read<uint32>(BoneOffset, TEXT("weight bone")) >> ((W % 3) * 10)) & 1023 :
								    Geometry.Read<uint8>(A + W, TEXT("weight bone"));
								if (Bone == Palette.Num() && (bTrailingRoot || (bRootBone && !Bounds && Palette.IsEmpty())))
								{
									Vertex.Bones[W] = 0;
									bUsedImplicitRoot = true;
								}
								else if (!Palette.IsValidIndex(Bone))
								{
									return Geometry.Fail(TEXT("weight bone"), A, TEXT("outside bone palette"));
								}
								else Vertex.Bones[W] = Palette[Bone];
								Vertex.Weights[W] = Weight / 255.f;
								Sum += Vertex.Weights[W];
							}
							// The zero-weight rigid record repeats the same trailing root index eight times.
							// Other zero sums remain invalid.
							if (Sum == 0 && bTrailingRoot && Palette.Num() <= 255 &&
							    Geometry.Read<uint64>(A, TEXT("rigid root indices")) == uint64(Palette.Num()) * 0x0101010101010101ull)
							{
								Vertex.Bones[0] = 0;
								Vertex.Weights[0] = Sum = 1.f;
								bUsedImplicitRoot = true;
							}
							if (bUsedImplicitRoot) ++Mesh.ImplicitRootVertices;
							if (Sum <= 0 && !Palette.IsEmpty())
							{
								return Geometry.Fail(TEXT("weights"), A + 8, TEXT("unweighted skeletal vertex"));
							}
							if (Sum > 0)
							{
								for (float& W : Vertex.Weights) W /= Sum;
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
				if ((uint64(IndexStart) + IndexCount) * Width > Buffer.IndexBytes)
				{
					return R.Fail(TEXT("indices"), P + GeometryFieldOffset + 4, TEXT("outside index buffer"));
				}
				for (uint32 I = 0; I < IndexCount; ++I)
				{
					uint64 A = Buffer.IndexData + (uint64(IndexStart) + I) * Width;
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
	if (Palette.IsEmpty() && !Mesh.ImplicitRootVertices)
	{
		Mesh.Bones.Reset();
	}
	if (Mode == EREMeshReadMode::SkeletonPreview) Mesh.LODs.Reset();
	if (ReplacedUVs || UnweightedVertices)
	{
		UE_LOG(LogRE2UE, Warning, TEXT("Static thumbnail %s: replaced %d non-finite UV pairs, ignored skinning on %d unweighted vertices"), *Source, ReplacedUVs, UnweightedVertices);
	}
	Out = MoveTemp(Mesh);
	return true;
}
