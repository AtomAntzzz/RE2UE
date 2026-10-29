#include "REFormats.h"
#include "REBinaryReader.h"

bool RE2UE::ReadMesh(TConstArrayView<uint8> Bytes, const FString& Source, FREMesh& Out, FString& Error)
{
    FREBinaryReader R(Bytes, Source, Error);
    if (!R.Range(0, 144, 1, TEXT("MESH header"))) return false;
    if (R.Read<uint32>(0, TEXT("magic")) != 0x4853454d || R.Read<uint32>(4, TEXT("version")) != 230517984)
        return R.Fail(TEXT("MESH header"), 0, TEXT("unsupported DD2 MESH version"));
    if (R.Read<uint32>(8, TEXT("file size")) != uint32(Bytes.Num()))
        return R.Fail(TEXT("file size"), 8, TEXT("declared length differs from input"));
    FREMesh Mesh;
    const uint32 NameCount = R.Read<uint32>(20, TEXT("name count"));
    const uint64 Main = R.Read<uint64>(32, TEXT("LOD header"));
    const uint64 VB = R.Read<uint64>(72, TEXT("vertex header"));
    const uint64 BoneHeader = R.Read<uint64>(104, TEXT("bone header"));
    const uint64 MaterialIndices = R.Read<uint64>(112, TEXT("material names"));
    const uint64 BoneIndices = R.Read<uint64>(120, TEXT("bone names"));
    const uint64 Names = R.Read<uint64>(136, TEXT("name table"));
    if (!R.Range(Main, 72, 1, TEXT("LOD header")) || !R.Range(VB, 48, 1, TEXT("vertex header")) || !R.Range(Names, NameCount, 8, TEXT("name table"))) return false;
    Mesh.SourceLODCount = R.Read<uint8>(Main, TEXT("LOD count"));
    const uint8 MaterialCount = R.Read<uint8>(Main + 1, TEXT("material count"));
    const bool bIndex32 = R.Read<uint8>(Main + 6, TEXT("index width")) != 0;
    if (!Mesh.SourceLODCount || !MaterialCount) return R.Fail(TEXT("LOD header"), Main, TEXT("empty geometry"));
    auto ReadName = [&](uint64 IndexOffset) -> FString
    {
        uint16 Index = R.Read<uint16>(IndexOffset, TEXT("name index"));
        if (Index >= NameCount) { R.Fail(TEXT("name index"), IndexOffset, TEXT("outside name table")); return {}; }
        return R.String(R.Read<uint64>(Names + Index * 8, TEXT("name pointer")), false, TEXT("name"));
    };
    if (!R.Range(MaterialIndices, MaterialCount, 2, TEXT("material name indices"))) return false;
    for (uint32 I = 0; I < MaterialCount; ++I) Mesh.Materials.Add(ReadName(MaterialIndices + I * 2));
    TArray<uint16> Palette;
    if (BoneHeader)
    {
        if (!R.Range(BoneHeader, 48, 1, TEXT("bone header"))) return false;
        uint32 Count = R.Read<uint32>(BoneHeader, TEXT("bone count"));
        uint32 PaletteCount = R.Read<uint32>(BoneHeader + 4, TEXT("bone palette count"));
        uint64 Hierarchy = R.Read<uint64>(BoneHeader + 16, TEXT("hierarchy"));
        uint64 Local = R.Read<uint64>(BoneHeader + 24, TEXT("local transforms"));
        if (!R.Range(Hierarchy, Count, 16, TEXT("hierarchy")) || !R.Range(Local, Count, 64, TEXT("local transforms")) || !R.Range(BoneIndices, Count, 2, TEXT("bone names")) || !R.Range(BoneHeader + 48, PaletteCount, 2, TEXT("bone palette"))) return false;
        for (uint32 I = 0; I < Count; ++I)
        {
            FREBone Bone; Bone.Name = ReadName(BoneIndices + I * 2);
            Bone.Parent = R.Read<int16>(Hierarchy + I * 16 + 2, TEXT("bone parent"));
            if (Bone.Parent < -1 || Bone.Parent >= int32(I)) return R.Fail(TEXT("bone parent"), Hierarchy + I * 16 + 2, TEXT("parent must precede child"));
            for (int32 Row = 0; Row < 4; ++Row) for (int32 Col = 0; Col < 4; ++Col)
            {
                float V = R.Read<float>(Local + I * 64 + (Row * 4 + Col) * 4, TEXT("bone matrix"));
                if (!FMath::IsFinite(V)) return R.Fail(TEXT("bone matrix"), Local + I * 64, TEXT("non-finite transform"));
                Bone.Local.M[Row][Col] = V;
            }
            Mesh.Bones.Add(MoveTemp(Bone));
        }
        for (uint32 I = 0; I < PaletteCount; ++I)
        {
            uint16 Index = R.Read<uint16>(BoneHeader + 48 + I * 2, TEXT("bone palette"));
            if (Index >= Count) return R.Fail(TEXT("bone palette"), BoneHeader + 48 + I * 2, TEXT("invalid bone index"));
            Palette.Add(Index);
        }
    }
    struct FElement { uint16 Type, Stride; uint32 Offset; };
    TArray<FElement> Elements;
    const uint64 ElementTable = R.Read<uint64>(VB, TEXT("vertex elements"));
    const uint64 VertexStart = R.Read<uint64>(VB + 8, TEXT("vertex buffer"));
    const uint32 BufferSize = R.Read<uint32>(VB + 24, TEXT("buffer length"));
    const uint32 IndexRelative = R.Read<uint32>(VB + 28, TEXT("index offset"));
    const uint16 ElementCount = R.Read<uint16>(VB + 32, TEXT("element count"));
    if (!R.Range(ElementTable, ElementCount, 8, TEXT("vertex elements")) || !R.Range(VertexStart, BufferSize, 1, TEXT("vertex buffer"))) return false;
    if (IndexRelative > BufferSize) return R.Fail(TEXT("index offset"), VB + 28, TEXT("outside buffer"));
    const uint16 ExpectedStrides[] = {12, 8, 4, 4, 16, 4};
    uint32 Types = 0;
    for (uint32 I = 0; I < ElementCount; ++I)
    {
        uint64 P = ElementTable + I * 8;
        FElement E{R.Read<uint16>(P, TEXT("element type")), R.Read<uint16>(P + 2, TEXT("element stride")), R.Read<uint32>(P + 4, TEXT("element offset"))};
        if (E.Type > 5 || E.Stride != ExpectedStrides[E.Type] || (Types & (1 << E.Type))) return R.Fail(TEXT("vertex declaration"), P, TEXT("unsupported or duplicate element"));
        Types |= 1 << E.Type; Elements.Add(E);
    }
    if ((Types & 7) != 7 || (!Mesh.Bones.IsEmpty() && !(Types & (1 << 4)))) return R.Fail(TEXT("vertex declaration"), ElementTable, TEXT("missing required attribute"));
    Mesh.UVChannels=(Types & (1 << 3)) ? 2 : 1;
    const uint64 LOD = R.Read<uint64>(Main + 64, TEXT("LOD0"));
    if (!R.Range(LOD, 16, 1, TEXT("LOD0"))) return false;
    const uint8 GroupCount = R.Read<uint8>(LOD, TEXT("group count"));
    const uint64 Groups = R.Read<uint64>(LOD + 8, TEXT("group table"));
    if (!R.Range(Groups, GroupCount, 8, TEXT("group table"))) return false;
    uint32 GroupVertexStart = 0;
    for (uint32 G = 0; G < GroupCount; ++G)
    {
        const uint64 Group = R.Read<uint64>(Groups + G * 8, TEXT("group"));
        if (!R.Range(Group, 16, 1, TEXT("group"))) return false;
        const uint8 SubCount = R.Read<uint8>(Group + 1, TEXT("submesh count"));
        const uint32 GroupVertices = R.Read<uint32>(Group + 8, TEXT("group vertices"));
        // DD2 .240423143 uses 28-byte records; .231011879 has a different layout.
        if (!R.Range(Group + 16, SubCount, 28, TEXT("submeshes"))) return false;
        const uint64 GroupEnd = uint64(GroupVertexStart) + GroupVertices;
        for (uint32 S = 0; S < SubCount; ++S)
        {
            const uint64 P = Group + 16 + S * 28;
            FRESubMesh Sub; Sub.Material = R.Read<uint16>(P, TEXT("submesh material"));
            const uint32 IndexCount = R.Read<uint32>(P + 4, TEXT("index count"));
            const uint32 IndexStart = R.Read<uint32>(P + 8, TEXT("first index"));
            const uint32 First = R.Read<uint32>(P + 12, TEXT("first vertex"));
            const uint64 End = S + 1 < SubCount ? R.Read<uint32>(P + 28 + 12, TEXT("next vertex")) : GroupEnd;
            if (Sub.Material >= MaterialCount || First < GroupVertexStart || End < First || End > GroupEnd || IndexCount % 3)
                return R.Fail(TEXT("submesh"), P, TEXT("invalid material or geometry range"));
            Sub.FirstVertex = Mesh.Vertices.Num(); Sub.VertexCount = int32(End - First);
            for (const auto& E : Elements)
                if (uint64(E.Offset) + End * E.Stride > IndexRelative) return R.Fail(TEXT("vertex attribute"), VertexStart + E.Offset, TEXT("outside vertex region"));
            for (uint64 V = First; V < End; ++V)
            {
                FREVertex Vertex{};
                for (const auto& E : Elements)
                {
                    const uint64 A = VertexStart + E.Offset + V * E.Stride;
                    switch (E.Type)
                    {
                    case 0:
                        Vertex.Position = FVector3f(R.Read<float>(A, TEXT("position")), R.Read<float>(A+4, TEXT("position")), R.Read<float>(A+8, TEXT("position")));
                        if (Vertex.Position.ContainsNaN()) return R.Fail(TEXT("position"), A, TEXT("non-finite position"));
                        break;
                    case 1:
                        for (int32 C = 0; C < 3; ++C)
                        {
                            Vertex.Normal[C] = FMath::Max(-1.f, R.Read<int8>(A+C, TEXT("normal")) / 127.f);
                            Vertex.Tangent[C] = FMath::Max(-1.f, R.Read<int8>(A+4+C, TEXT("tangent")) / 127.f);
                        }
                        Vertex.TangentSign = R.Read<int8>(A+7, TEXT("tangent sign")) < 0 ? -1.f : 1.f;
                        break;
                    case 2: case 3:
                        Vertex.UV[E.Type-2] = FVector2f(R.Half(A, TEXT("UV")), R.Half(A+2, TEXT("UV")));
                        if (Vertex.UV[E.Type-2].ContainsNaN()) return R.Fail(TEXT("UV"), A, TEXT("non-finite UV"));
                        break;
                    case 4:
                    {
                        float Sum = 0;
                        for (int32 W = 0; W < 8; ++W)
                        {
                            const uint8 Weight = R.Read<uint8>(A+8+W, TEXT("weight"));
                            if (!Weight) continue;
                            const uint8 Bone = R.Read<uint8>(A+W, TEXT("weight bone"));
                            if (!Palette.IsValidIndex(Bone)) return R.Fail(TEXT("weight bone"), A+W, TEXT("outside bone palette"));
                            Vertex.Bones[W] = Palette[Bone]; Vertex.Weights[W] = Weight / 255.f; Sum += Vertex.Weights[W];
                        }
                        if (Sum <= 0) return R.Fail(TEXT("weights"), A+8, TEXT("unweighted skeletal vertex"));
                        for (float& W : Vertex.Weights) W /= Sum;
                        break;
                    }
                    case 5: Vertex.Color = FColor(R.Read<uint8>(A, TEXT("color")), R.Read<uint8>(A+1, TEXT("color")), R.Read<uint8>(A+2, TEXT("color")), R.Read<uint8>(A+3, TEXT("color"))); break;
                    }
                }
                Mesh.Vertices.Add(Vertex);
            }
            uint32 Width = bIndex32 ? 4 : 2;
            if ((uint64(IndexStart) + IndexCount) * Width > BufferSize - IndexRelative) return R.Fail(TEXT("indices"), P+8, TEXT("outside index buffer"));
            for (uint32 I = 0; I < IndexCount; ++I)
            {
                uint64 A = VertexStart + IndexRelative + (uint64(IndexStart) + I) * Width;
                uint32 Index = bIndex32 ? R.Read<uint32>(A, TEXT("index")) : R.Read<uint16>(A, TEXT("index"));
                if (Index >= uint32(Sub.VertexCount)) return R.Fail(TEXT("index"), A, TEXT("outside submesh vertices"));
                Sub.Indices.Add(Sub.FirstVertex + Index);
            }
            Mesh.SubMeshes.Add(MoveTemp(Sub));
        }
        GroupVertexStart = uint32(GroupEnd);
    }
    if (!R.Ok()) return false;
    Out = MoveTemp(Mesh); return true;
}
