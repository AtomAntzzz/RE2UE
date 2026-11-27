#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"
#include "Formats/REFormats.h"
#include "Import/RETextureDecoder.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ImageCore.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FREMeshReadTest, "RE2UE.Formats.MeshLOD0", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMeshReadTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Source root explicitly configured"), Root.IsEmpty()))
	{
		return false;
	}
	const FString Samples[] = {
	    TEXT("environment/props/sm8x/sm82/sm82_025/sm82_025_00"), TEXT("character/wp/wp05/009/wp05_009")};
	const int32 VertexCounts[] = {5744, 2730}, Triangles[] = {9199, 4352}, Subs[] = {6, 2}, Mats[] = {4, 2},
	            Bones[] = {0, 4};
	for (int32 I = 0; I < 2; ++I)
	{
		const FString Path = Root / TEXT("natives/stm") / (Samples[I] + TEXT(".mesh.240423143"));
		TArray<uint8> Data;
		if (!TestTrue(TEXT("Read fixture"), FFileHelper::LoadFileToArray(Data, *Path)))
		{
			return false;
		}
		FREMesh Mesh;
		FString Error;
		if (!TestTrue(TEXT("Parse LOD0: ") + Path, RE2UE::ReadMesh(Data, Path, Mesh, Error)))
		{
			AddInfo(Error);
			return false;
		}
		TestEqual(TEXT("Vertices"), Mesh.LODs[0].Vertices.Num(), VertexCounts[I]);
		int32 IndexCount = 0;
		for (const auto& S : Mesh.LODs[0].SubMeshes)
		{
			IndexCount += S.Indices.Num();
		}
		TestEqual(TEXT("Triangles"), IndexCount / 3, Triangles[I]);
		TestEqual(TEXT("Submeshes"), Mesh.LODs[0].SubMeshes.Num(), Subs[I]);
		TestEqual(TEXT("Materials"), Mesh.Materials.Num(), Mats[I]);
		TestEqual(TEXT("Bones"), Mesh.Bones.Num(), Bones[I]);
		FString ReferenceText;
		const FString ReferenceDir = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_REFERENCE"));
		if (!TestTrue(TEXT("Independent reference fixture"),
		        FFileHelper::LoadFileToString(
		            ReferenceText, *(ReferenceDir / FString::Printf(TEXT("mesh%d.json"), I)))))
		{
			return false;
		}
		TSharedPtr<FJsonObject> Reference;
		if (!TestTrue(TEXT("Reference JSON"),
		        FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ReferenceText), Reference)))
		{
			return false;
		}
		const auto& SubsRef = Reference->GetArrayField(TEXT("submeshes"));
		for (int32 S = 0; S < Mesh.LODs[0].SubMeshes.Num(); ++S)
		{
			const auto& Sub = Mesh.LODs[0].SubMeshes[S];
			const auto Ref = SubsRef[S]->AsObject();
			TestEqual(TEXT("Material binding"), Sub.Material, int32(Ref->GetNumberField(TEXT("material"))));
			const auto& Positions = Ref->GetArrayField(TEXT("vertices"));
			const auto& Normals = Ref->GetArrayField(TEXT("normals"));
			const auto& UVs = Ref->GetArrayField(TEXT("uv"));
			for (int32 V = 0; V < Sub.VertexCount; ++V)
			{
				const auto& Vertex = Mesh.LODs[0].Vertices[Sub.FirstVertex + V];
				for (int32 C = 0; C < 3; ++C)
				{
					if (!TestTrue(TEXT("Reference position"),
					        FMath::Abs(Vertex.Position[C] - Positions[V]->AsArray()[C]->AsNumber()) < 1e-6))
					{
						return false;
					}
					if (!TestTrue(TEXT("Reference normal"),
					        FMath::Abs(Vertex.Normal[C] - FMath::Max(-1., Normals[V]->AsArray()[C]->AsNumber())) <
					            1e-6))
					{
						return false;
					}
				}
				if (!TestTrue(TEXT("Reference UV (Blender flips V in float16)"),
				        FMath::Abs(Vertex.UV[0].X - UVs[V]->AsArray()[0]->AsNumber()) < .002 &&
				            FMath::Abs(1 - Vertex.UV[0].Y - UVs[V]->AsArray()[1]->AsNumber()) < .002))
				{
					return false;
				}
			}
			const auto& Faces = Ref->GetArrayField(TEXT("faces"));
			for (int32 F = 0; F < Faces.Num(); ++F)
			{
				for (int32 C = 0; C < 3; ++C)
				{
					if (!TestEqual(TEXT("Reference topology"),
					        Sub.Indices[F * 3 + C],
					        uint32(Faces[F]->AsArray()[C]->AsNumber()) + Sub.FirstVertex))
					{
						return false;
					}
				}
			}
		}
		const auto& BonesRef = Reference->GetArrayField(TEXT("bones"));
		for (int32 B = 0; B < Mesh.Bones.Num(); ++B)
		{
			auto Ref = BonesRef[B]->AsObject();
			TestEqual(TEXT("Reference bone name"), Mesh.Bones[B].Name, Ref->GetStringField(TEXT("name")));
			TestEqual(TEXT("Reference bone parent"), Mesh.Bones[B].Parent, int32(Ref->GetNumberField(TEXT("parent"))));
			for (int32 Row = 0; Row < 4; ++Row)
			{
				for (int32 Col = 0; Col < 4; ++Col)
				{
					TestTrue(TEXT("Reference local matrix"),
					    FMath::Abs(Mesh.Bones[B].Local.M[Row][Col] -
					               Ref->GetArrayField(TEXT("local"))[Row]->AsArray()[Col]->AsNumber()) < 1e-6);
				}
			}
		}
		if (I == 1)
		{
			TestEqual(TEXT("Root bone"), Mesh.Bones[0].Name, FString(TEXT("root")));
			TestEqual(TEXT("Last bone"), Mesh.Bones[3].Name, FString(TEXT("Eff")));
			for (const auto& V : Mesh.LODs[0].Vertices)
			{
				float Sum = 0;
				for (float W : V.Weights)
				{
					Sum += W;
				}
				if (!TestTrue(TEXT("Normalized weights"), FMath::Abs(Sum - 1) < 0.0001f))
				{
					break;
				}
			}
		}
		FREMesh Invalid;
		TestFalse(
		    TEXT("Truncated mesh rejected"), RE2UE::ReadMesh(MakeArrayView(Data).Left(100), Path, Invalid, Error));
		TArray<uint8> Corrupt = Data;
		FMemory::Memset(Corrupt.GetData() + 72, 0xff, 8);
		TestFalse(TEXT("Out of range vertex table rejected"), RE2UE::ReadMesh(Corrupt, Path, Invalid, Error));
		TestTrue(TEXT("Error includes source and field"), Error.Contains(Path) && Error.Contains(TEXT("offset")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPixelReferenceTest,
    "RE2UE.Formats.IndependentBC7",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPixelReferenceTest::RunTest(const FString&)
{
	TArray<uint8> Blocks, Reference;
	if (!TestTrue(TEXT("BC7 fixture"),
	        FFileHelper::LoadFileToArray(Blocks, *FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_BC7")))))
	{
		return false;
	}
	if (!TestTrue(TEXT("Independent BC7 pixels"),
	        FFileHelper::LoadFileToArray(
	            Reference, *(FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_REFERENCE")) / TEXT("bc7.bgra")))))
	{
		return false;
	}
	FImage Image;
	FString Error;
	if (!TestTrue(TEXT("Native decode"), RE2UE::DecodeBC(Blocks, 512, 1024, PF_BC7, false, Image, Error, false)))
	{
		return false;
	}
	TestEqual(TEXT("Pixel bytes"), Image.RawData.Num(), int64(Reference.Num()));
	int32 MaxDifference = 0;
	for (int32 I = 0; I < Reference.Num(); ++I)
	{
		MaxDifference = FMath::Max(MaxDifference, FMath::Abs(int32(Image.RawData[I]) - Reference[I]));
	}
	AddInfo(FString::Printf(TEXT("Maximum BGRA byte difference: %d"), MaxDifference));
	return TestTrue(TEXT("All channels within 1/255"), MaxDifference <= 1);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMdfVersionTest, "RE2UE.Formats.MdfVersion", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMdfVersionTest::RunTest(const FString&)
{
	TArray<uint8> Bytes;
	Bytes.SetNumZeroed(80); // 16-byte header and one 64-byte MDF10 material record.
	FMemory::Memcpy(Bytes.GetData(), "MDF", 3);
	Bytes[4] = Bytes[6] = 1;
	Bytes[16] = Bytes[72] = 78; // Empty UTF16 name and master path.
	TArray<FREMaterial> Materials;
	FString Error;
	TestTrue(TEXT("MDF10 layout with trailing platform and language"), RE2UE::ReadMdf(Bytes, TEXT("item.mdf2.10.x64.en"), Materials, Error));
	Bytes[6] = 0;
	TestFalse(TEXT("Reject unknown version even for an empty table"), RE2UE::ReadMdf(Bytes, TEXT("item.mdf2.23.stm"), Materials, Error));
	TestTrue(TEXT("Report unsupported source version"), Error.Contains(TEXT("23")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMdfTexTest,
    "RE2UE.Formats.MaterialAndTexture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMdfTexTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT")) / TEXT("natives/stm");
	const FString Path = Root / TEXT("character/wp/wp05/009/wp05_009.mdf2.40");
	TArray<uint8> Data;
	FFileHelper::LoadFileToArray(Data, *Path);
	TArray<FREMaterial> Materials;
	FString Error;
	if (!TestTrue(TEXT("MDF40 materials"), RE2UE::ReadMdf(Data, Path, Materials, Error)))
	{
		AddInfo(Error);
		return false;
	}
	TestEqual(TEXT("Two MDF materials"), Materials.Num(), 2);
	TestEqual(TEXT("MDF name"), Materials[0].Name, FString(TEXT("wp05_009_0_0_mat")));
	TestTrue(TEXT("Named base texture"), Materials[0].Textures.Contains(TEXT("BaseDielectricMap")));
	const FString Tex = Root / (Materials[0].Textures.FindChecked(TEXT("BaseDielectricMap")) + TEXT(".760230703"));
	FFileHelper::LoadFileToArray(Data, *Tex);
	FRETexture Texture;
	if (!TestTrue(TEXT("Read base TEX"), RE2UE::ReadTex(Data, Tex, Texture, Error)))
	{
		AddInfo(Error);
		return false;
	}
	TestEqual(TEXT("Base width"), Texture.Width, 256);
	TestEqual(TEXT("Base height"), Texture.Height, 512);
	const FString Streaming =
	    Root / TEXT("streaming") / (Materials[0].Textures.FindChecked(TEXT("BaseDielectricMap")) + TEXT(".760230703"));
	FFileHelper::LoadFileToArray(Data, *Streaming);
	if (!TestTrue(TEXT("Read streaming TEX"), RE2UE::ReadTex(Data, Streaming, Texture, Error)))
	{
		return false;
	}
	TestEqual(TEXT("Streaming width"), Texture.Width, 1024);
	TestEqual(TEXT("Streaming height"), Texture.Height, 2048);
	TestFalse(TEXT("Truncated TEX rejected"), RE2UE::ReadTex(MakeArrayView(Data).Left(64), Streaming, Texture, Error));
	return true;
}
