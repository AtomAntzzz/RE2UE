#include "Formats/REFormats.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMplyMaterialNameIndexTest, "RE2UE.Mesh.MPLY.MaterialNameIndex",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FREMplyMaterialNameIndexTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_ONIMUSHA_SOURCE_ROOT"));
	const FString Path = Root / TEXT("natives/stm/art/model/stagemodel/sm43/sm43_1180/sm43_1180_00.mesh.260209350");
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Load the original ONIMUSHA display cabinet"), FFileHelper::LoadFileToArray(Bytes, *Path))) return false;

	// The source slot list is a four-cycle followed by a fixed point. The geometry
	// counts below were read independently from the packed cluster headers.
	const TCHAR* Names[] = {
	    TEXT("sm43_1180_00_A_00_Mat__P_Env_Base_ALP"),
	    TEXT("sm43_1180_00_A_01_Mat__P_Env_Base_Basic"),
	    TEXT("sm43_1180_00_A_02_Mat__P_Env_Base_Basic"),
	    TEXT("sm43_1180_00_A_03_Mat__P_Env_Base_Basic"),
	    TEXT("sm43_1180_00_A_04_Mat__P_Env_Decal_Basic")};
	const int32 NameBySlot[] = {2, 3, 1, 0, 4};
	const int32 TrianglesByName[][5] = {
	    {50, 4842, 3520, 3072, 692}, {38, 2279, 1688, 1552, 531},
	    {37, 1626, 613, 456, 312}, {21, 906, 216, 132, 247}};

	for (EREMeshReadMode Mode : {EREMeshReadMode::Full, EREMeshReadMode::StaticThumbnail})
	{
		FREMesh Mesh;
		FString Error;
		if (!RE2UE::ReadMply(Bytes, Path, Mesh, Error, Mode))
		{
			AddError(Error);
			return false;
		}
		if (!TestEqual(TEXT("Source material slots"), Mesh.Materials.Num(), 5)) return false;
		for (int32 Slot = 0; Slot < Mesh.Materials.Num(); ++Slot)
		{
			TestEqual(TEXT("Authored slot order is preserved"), Mesh.Materials[Slot], FString(Names[NameBySlot[Slot]]));
		}
		const int32 ExpectedLODs = Mode == EREMeshReadMode::Full ? 4 : 1;
		if (!TestEqual(TEXT("Decoded LOD count"), Mesh.LODs.Num(), ExpectedLODs)) return false;
		for (int32 LOD = 0; LOD < ExpectedLODs; ++LOD)
		{
			int32 TrianglesBySlot[5]{};
			for (const FRESubMesh& Section : Mesh.LODs[LOD].SubMeshes)
			{
				if (!TestTrue(TEXT("Section references an existing slot"), Mesh.Materials.IsValidIndex(Section.Material))) return false;
				TrianglesBySlot[Section.Material] += Section.Indices.Num() / 3;
			}
			for (int32 Slot = 0; Slot < Mesh.Materials.Num(); ++Slot)
			{
				TestEqual(FString::Printf(TEXT("LOD %d triangles bound to %s"), LOD, Names[NameBySlot[Slot]]),
				    TrianglesBySlot[Slot], TrianglesByName[LOD][NameBySlot[Slot]]);
			}
		}
	}
	return !HasAnyErrors();
}
