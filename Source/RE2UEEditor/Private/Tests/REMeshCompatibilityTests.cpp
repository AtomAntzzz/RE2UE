#include "Formats/REFormats.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECurrentMeshTest, "RE2UE.Formats.CurrentDD2Mesh", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECurrentMeshTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Current DD2 source root explicitly configured"), Root.IsEmpty()))
	{
		return false;
	}
	// Expected values were independently read from .260421070 sample bytes with Python struct.
	// Both external-LOD0 meshes are included; their embedded buffers contain lower detail geometry.
	struct FSample
	{
		const TCHAR* Path;
		int32 Vertices, Triangles, Subs, Materials, Bones, LODs, UVs;
		FVector3f FirstPosition;
		FVector2f FirstUV;
		uint16 FirstBone;
		uint8 FirstWeight;
	};
	const FSample Samples[] = {{TEXT("appdata/contents/nrd_07/env_2444/sm62_318_03_field_ori_color_8ff05fb4-d381-4b7a-a9ac-e59553495d0a"),
	                               121,
	                               200,
	                               1,
	                               1,
	                               0,
	                               1,
	                               1,
	                               FVector3f(-44.0344467f, 0, 44.0344467f),
	                               FVector2f(.3310546875f, .3454589844f),
	                               0,
	                               0},
	    {TEXT("character/ch/ch20_000/ch20_000"), 22459, 37612, 9, 4, 105, 5, 2, FVector3f(.200917616f, 1.08245289f, .148124874f), FVector2f(.294921875f, .112854004f), 63, 154},
	    {TEXT("character/ch/ch59_000/ch59_000"), 257092, 372398, 48, 38, 220, 5, 2, FVector3f(2.51269197f, 10.6567345f, 2.17855191f), FVector2f(.5322265625f, .1328125f), 207, 240},
	    {TEXT("character/ch/ch59_000/wp59_000_00/wp59_000_00"), 11173, 20820, 1, 2, 3, 5, 2, FVector3f(.591063738f, 21.5853977f, .0163650513f), FVector2f(.9638671875f, .650390625f), 2, 255},
	    {TEXT("character/ch/ch50_001/wp50_001_00/wp50_001_00"), 14160, 23416, 1, 2, 0, 5, 2, FVector3f(-.356144488f, .872325599f, .85897696f), FVector2f(.71337890625f, .1700439453f), 0, 0},
	    {TEXT("environment/props/sm8x/sm83/sm83_246/sm83_246_00"), 3, 1, 1, 1, 0, 1, 1, FVector3f::ZeroVector, FVector2f(.375f, .75f), 0, 0}};
	for (const FSample& Sample : Samples)
	{
		const FString Path = Root / TEXT("natives/stm") / (FString(Sample.Path) + TEXT(".mesh.260421070"));
		TArray<uint8> Data;
		if (!TestTrue(TEXT("Read current fixture: ") + Path, FFileHelper::LoadFileToArray(Data, *Path)))
		{
			return false;
		}
		FREMesh Mesh;
		FString Error;
		if (!TestTrue(TEXT("Parse current LOD0: ") + Path, RE2UE::ReadMesh(Data, Path, Mesh, Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("LOD0 vertices"), Mesh.LODs[0].Vertices.Num(), Sample.Vertices);
		TestEqual(TEXT("LOD0 submeshes"), Mesh.LODs[0].SubMeshes.Num(), Sample.Subs);
		TestEqual(TEXT("Materials"), Mesh.Materials.Num(), Sample.Materials);
		TestEqual(TEXT("Skin bones (attachment-only bones do not create skinning)"), Mesh.Bones.Num(), Sample.Bones);
		TestEqual(TEXT("Source LOD count"), Mesh.SourceLODCount, Sample.LODs);
		TestEqual(TEXT("UV channels"), Mesh.LODs[0].UVChannels, Sample.UVs);
		int32 Indices = 0;
		for (const FRESubMesh& Sub : Mesh.LODs[0].SubMeshes)
		{
			Indices += Sub.Indices.Num();
		}
		TestEqual(TEXT("LOD0 triangles"), Indices / 3, Sample.Triangles);
		if (!TestTrue(TEXT("Nonempty vertices"), !Mesh.LODs[0].Vertices.IsEmpty()))
		{
			return false;
		}
		const FREVertex& First = Mesh.LODs[0].Vertices[0];
		TestTrue(TEXT("Independent first position"), First.Position.Equals(Sample.FirstPosition, 1.e-6f));
		TestTrue(TEXT("Independent first UV"), First.UV[0].Equals(Sample.FirstUV, 1.e-6f));
		TestEqual(TEXT("Independent first bone"), First.Bones[0], Sample.FirstBone);
		TestTrue(TEXT("Independent first weight"), FMath::IsNearlyEqual(First.Weights[0], Sample.FirstWeight / 255.f, 1.e-6f));
		bool bValidWeights = true;
		for (const FREVertex& Vertex : Mesh.LODs[0].Vertices)
		{
			float Sum = 0;
			for (float Weight : Vertex.Weights)
			{
				Sum += Weight;
			}
			bValidWeights &= FMath::IsNearlyEqual(Sum, Sample.Bones ? 1.f : 0.f, 1.e-5f);
		}
		TestTrue(TEXT("All skin weights normalized, rigid objects unweighted"), bValidWeights);
		FREMesh Invalid;
		TestFalse(TEXT("Current truncated header rejected"), RE2UE::ReadMesh(MakeArrayView(Data).Left(160), Path, Invalid, Error));
		TArray<uint8> Corrupt = Data;
		FMemory::Memset(Corrupt.GetData() + 88, 0xff, 8);
		TestFalse(TEXT("Current invalid vertex header rejected"), RE2UE::ReadMesh(Corrupt, Path, Invalid, Error));
		TestTrue(TEXT("Boundary error identifies source"), Error.Contains(Path));
		if (FString(Sample.Path).Contains(TEXT("ch59_000")))
		{
			TestFalse(TEXT("External LOD0 requires resolvable source"), RE2UE::ReadMesh(Data, TEXT("memory.mesh.260421070"), Invalid, Error));
			TestTrue(TEXT("Missing companion diagnosed"), Error.Contains(TEXT("streaming companion")));
		}
		if (FString(Sample.Path) == TEXT("character/ch/ch20_000/ch20_000"))
		{
			uint64 VB, Elements, VertexStart;
			FMemory::Memcpy(&VB, Data.GetData() + 88, 8);
			FMemory::Memcpy(&Elements, Data.GetData() + VB, 8);
			FMemory::Memcpy(&VertexStart, Data.GetData() + VB + 8, 8);
			// This fixture has position, normal, UV0, UV1, weights, color declarations.
			uint32 WeightOffset;
			FMemory::Memcpy(&WeightOffset, Data.GetData() + Elements + 4 * 8 + 4, 4);
			Corrupt = Data;
			FMemory::Memzero(Corrupt.GetData() + VertexStart + WeightOffset + 8, 8);
			TestFalse(TEXT("Unweighted vertex in a real skin remains an error"), RE2UE::ReadMesh(Corrupt, Path, Invalid, Error));
			TestTrue(TEXT("Weight failure diagnosed"), Error.Contains(TEXT("unweighted skeletal vertex")));
		}
	}
	return true;
}
