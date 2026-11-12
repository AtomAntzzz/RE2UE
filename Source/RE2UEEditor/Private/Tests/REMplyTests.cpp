#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"
#include "Formats/REFormats.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMplyLOD0Test, "RE2UE.Formats.MplyLOD0",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMplyLOD0Test::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Source root explicitly configured"), Root.IsEmpty()))
	{
		return false;
	}
	const TCHAR* Samples[] = {
	    TEXT("appdata/contents/twn01_03/env_6343/sm64_017_00_environment_color_f715393b-e0b1-4a84-b590-ccbe65c41201"),
	    TEXT("environment/props/sm5x/sm50/sm50_029/sm50_029_00"),
	    TEXT("environment/props/sm6x/sm62/sm62_772/sm62_772_00"),
	    TEXT("environment/props/sm0x/sm05/sm05_065/sm05_065_00"),
	    TEXT("appdata/contents/_hlod/out_instanced_merged_dng_015_mul_1_0")};
	const int32 Vertices[] = {3715, 208, 6599, 20908, 55356};
	const int32 Triangles[] = {4638, 240, 4498, 15938, 36545};
	const int32 Clusters[] = {40, 3, 55, 166, 435};
	const int32 Materials[] = {4, 1, 3, 4, 1};
	const int32 Bones[] = {0, 3, 0, 0, 0};
	for (int32 Sample = 0; Sample < UE_ARRAY_COUNT(Samples); ++Sample)
	{
		const FString Path = Root / TEXT("natives/stm") / (FString(Samples[Sample]) + TEXT(".mesh.260421070"));
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Load MPLY fixture"), FFileHelper::LoadFileToArray(Bytes, *Path)))
		{
			return false;
		}
		FREMesh Mesh;
		FString Error;
		if (!TestTrue(TEXT("Parse MPLY LOD0: ") + Path, RE2UE::ReadMply(Bytes, Path, Mesh, Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("LOD0 vertices"), Mesh.LODs[0].Vertices.Num(), Vertices[Sample]);
		TestEqual(TEXT("LOD0 clusters"), Mesh.LODs[0].SubMeshes.Num(), Clusters[Sample]);
		TestEqual(TEXT("Material names exclude bones"), Mesh.Materials.Num(), Materials[Sample]);
		TestEqual(TEXT("Deforming bones"), Mesh.Bones.Num(), Bones[Sample]);
		int32 IndexCount = 0;
		for (const FRESubMesh& Sub : Mesh.LODs[0].SubMeshes)
		{
			IndexCount += Sub.Indices.Num();
			for (uint32 Index : Sub.Indices)
			{
				if (!TestTrue(TEXT("Cluster-local triangle bounds"),
				        Index >= uint32(Sub.FirstVertex) && Index < uint32(Sub.FirstVertex + Sub.VertexCount)))
				{
					return false;
				}
			}
		}
		TestEqual(TEXT("LOD0 triangles"), IndexCount / 3, Triangles[Sample]);
		if (Sample == 0)
		{
			// Independently decoded by the external Noesis profile parser. The
			// fixture covers all three quantization widths, not only float bounds.
			const int32 AnchorIndices[] = {0, 98, 2672};
			const FVector3f Expected[] = {
			    FVector3f(-24.242317191325f, 4.109396487639f, 8.942812324136f),
			    FVector3f(-23.559690236023f, 4.142599754260f, 9.506298162809f),
			    FVector3f(-23.126089221538f, 4.427760720491f, 10.225058452159f)};
			for (int32 I = 0; I < UE_ARRAY_COUNT(AnchorIndices); ++I)
			{
				TestTrue(TEXT("10/16/8-bit position reference"),
				    Mesh.LODs[0].Vertices[AnchorIndices[I]].Position.Equals(Expected[I], 0.00001f));
			}
			TestEqual(TEXT("Material remap"), Mesh.Materials[0], FString(TEXT("tx_002")));
			TestEqual(TEXT("Material remap end"), Mesh.Materials[3], FString(TEXT("tx_284")));
			TestTrue(TEXT("First normal"),
			    Mesh.LODs[0].Vertices[0].Normal.Equals(FVector3f(-14.f / 127, -126.f / 127, -13.f / 127), 1e-6f));

			// Failure must not replace the caller's previously parsed mesh.
			TArray<uint8> Broken = Bytes;
			Broken.SetNum(100);
			TestFalse(TEXT("Truncated header rejected"), RE2UE::ReadMply(Broken, Path, Mesh, Error));
			TestEqual(TEXT("Failure preserves output"), Mesh.LODs[0].Vertices.Num(), Vertices[Sample]);
			Broken = Bytes;
			uint64 GPU = 0, Layout = 0;
			FMemory::Memcpy(&GPU, Broken.GetData() + 40, 8);
			FMemory::Memcpy(&Layout, Broken.GetData() + 56, 8);
			uint32 TableRelative = 0, EntryRelative = 0;
			FMemory::Memcpy(&TableRelative, Broken.GetData() + Layout + 40, 4);
			FMemory::Memcpy(&EntryRelative, Broken.GetData() + GPU + TableRelative + 4, 4);
			const uint64 Entry = GPU + EntryRelative;
			Broken[Entry + 32] = 255;
			TestFalse(TEXT("Invalid triangle rejected"), RE2UE::ReadMply(Broken, Path, Mesh, Error));
			TestTrue(TEXT("Triangle failure identifies field"), Error.Contains(TEXT("triangle index")));
			Broken = Bytes;
			Broken[Entry + 29] |= 8;
			TestFalse(TEXT("Unknown encoding rejected"), RE2UE::ReadMply(Broken, Path, Mesh, Error));
			TestTrue(TEXT("Encoding failure identifies field"), Error.Contains(TEXT("cluster flags")));
			Broken = Bytes;
			FMemory::Memset(Broken.GetData() + 40, 255, 8);
			TestFalse(TEXT("Overflowing buffer pointer rejected"), RE2UE::ReadMply(Broken, Path, Mesh, Error));
		}
		if (Sample == 1)
		{
			TestEqual(TEXT("Bone name remap"), Mesh.Bones[2].Name, FString(TEXT("_01")));
			TestEqual(TEXT("First vertex palette mapping"), Mesh.LODs[0].Vertices[0].Bones[0], uint16(2));
			TestEqual(TEXT("First vertex weight"), Mesh.LODs[0].Vertices[0].Weights[0], 1.f);
			for (const FREVertex& V : Mesh.LODs[0].Vertices)
			{
				float Sum = 0;
				for (float W : V.Weights)
				{
					Sum += W;
				}
				if (!TestTrue(TEXT("Skin weights normalize"), FMath::IsNearlyEqual(Sum, 1.f)))
				{
					return false;
				}
			}
			// The last cluster has no following offset to expose a missing skin
			// block through the attribute-length check.
			TArray<uint8> Broken = Bytes;
			uint64 GPU = 0, Layout = 0;
			FMemory::Memcpy(&GPU, Bytes.GetData() + 40, 8);
			FMemory::Memcpy(&Layout, Bytes.GetData() + 56, 8);
			uint32 TableRelative = 0, ClusterCount = 0, LastRelative = 0;
			FMemory::Memcpy(&TableRelative, Bytes.GetData() + Layout + 40, 4);
			FMemory::Memcpy(&ClusterCount, Bytes.GetData() + GPU + TableRelative, 4);
			FMemory::Memcpy(&LastRelative, Bytes.GetData() + GPU + TableRelative + ClusterCount * 4, 4);
			const uint64 LastEntry = GPU + LastRelative;
			TestEqual(TEXT("Regression fixture last cluster"), LastEntry, uint64(6244));
			Broken[LastEntry + 28] &= 0xbf;
			TestFalse(TEXT("Last deforming cluster without skin rejected"),
			    RE2UE::ReadMply(Broken, Path, Mesh, Error));
			TestTrue(TEXT("Missing skin identifies field"), Error.Contains(TEXT("cluster skin")));
			TestEqual(TEXT("Missing skin failure preserves output"), Mesh.LODs[0].Vertices.Num(), Vertices[Sample]);
		}
		if (Sample == 2)
		{
			TestEqual(TEXT("Third UV channel retained"), Mesh.LODs[0].UVChannels, 3);
		}
		if (Sample == 4)
		{
			TestTrue(TEXT("Missing tangents request native reconstruction"), Mesh.LODs[0].bRecomputeTangents);
			TestTrue(TEXT("Missing tangent initialized"), Mesh.LODs[0].Vertices[0].Tangent.IsZero());
			TestTrue(TEXT("Absent UV2 initialized"), Mesh.LODs[0].Vertices[0].UV[1].IsZero());
		}
	}
	return true;
}
