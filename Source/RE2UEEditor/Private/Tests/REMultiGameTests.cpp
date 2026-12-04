#include "Formats/REFormats.h"
#include "Formats/REDependencyReader.h"
#include "Formats/REChainReader.h"
#include "Formats/REMotbankReader.h"
#include "Formats/REMotlistReader.h"
#include "Formats/REMotfsmReader.h"
#include "Formats/RESceneReader.h"
#include "Import/RETextureDecoder.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMultiGameReaderTest, "RE2UE.MultiGame.Readers", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMultiGameReaderTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MULTIGAME_MANIFEST"));
	FString Text;
	if (!TestTrue(TEXT("Read explicit real-sample manifest"), FFileHelper::LoadFileToString(Text, *Manifest))) return false;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Parse manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input))) return false;
	TArray<TSharedPtr<FJsonValue>> Results;
	int32 Passed = 0, Failed = 0;
	for (const auto& Value : Input->GetArrayField(TEXT("samples")))
	{
		const auto& Sample = Value->AsObject();
		const FString Path = Sample->GetStringField(TEXT("path"));
		const FString Type = Sample->GetStringField(TEXT("type"));
		FString Error;
		TArray<TSharedPtr<FJsonValue>> MeshStats;
		TArray<uint8> Bytes;
		bool bOK = FFileHelper::LoadFileToArray(Bytes, *Path);
		int32 Count = 0;
		if (!bOK) Error = TEXT("Cannot read source");
		else if (Type == TEXT("mesh") || Type == TEXT("stmesh") || Type == TEXT("shadow"))
		{
			FREMesh Mesh;
			uint32 Magic = 0;
			if (Bytes.Num() >= 4) FMemory::Memcpy(&Magic, Bytes.GetData(), 4);
			bOK = Magic == 0x384d5453 ? RE2UE::ReadStmesh(Bytes, Path, Mesh, Error) : Magic == 0x594c504d ? RE2UE::ReadMply(Bytes, Path, Mesh, Error) : RE2UE::ReadMesh(Bytes, Path, Mesh, Error, Type == TEXT("shadow") ? EREMeshReadMode::DedicatedShadow : EREMeshReadMode::Full);
			Count = Mesh.LODs.Num();
			bool bCheckAttributes = false;
			Sample->TryGetBoolField(TEXT("checkVertexAttributes"), bCheckAttributes);
			if (bOK)
			{
				TArray<FString> MaterialNames;
				FString DependencyError;
				if (TestTrue(TEXT("Read dependency material names: ") + Path, RE2UE::ReadMeshMaterialNames(Bytes, Path, MaterialNames, DependencyError)))
				{
					TestTrue(TEXT("Dependency names exactly match decoded mesh materials: ") + Path, MaterialNames == Mesh.Materials);
					if ((Type == TEXT("stmesh") || bCheckAttributes) && Sample->HasField(TEXT("materials")))
					{
						const auto& Expected = Sample->GetArrayField(TEXT("materials"));
						TestEqual(TEXT("Independent material count: ") + Path, Mesh.Materials.Num(), Expected.Num());
						for (int32 I = 0; I < FMath::Min(Mesh.Materials.Num(), Expected.Num()); ++I) TestEqual(TEXT("Independent material name/order: ") + Path, Mesh.Materials[I], Expected[I]->AsString());
					}
				}
			}
			int32 LODIndex = 0;
			for (const FREMeshLOD& LOD : Mesh.LODs)
			{
				auto Stats = MakeShared<FJsonObject>();
				int32 Triangles = 0, MaxInfluences = 0;
				double MaxWeightError = 0;
				FBox3f Bounds(ForceInit);
				FSHA1 SkinHash, PositionHash, UVHash, AllUVHash, BasisHash, ColorHash, IndexHash;
				TArray<TSharedPtr<FJsonValue>> SubMaterials;
				for (const auto& Sub : LOD.SubMeshes)
				{
					Triangles += Sub.Indices.Num() / 3;
					IndexHash.Update(reinterpret_cast<const uint8*>(Sub.Indices.GetData()), Sub.Indices.Num() * sizeof(uint32));
					SubMaterials.Add(MakeShared<FJsonValueNumber>(Sub.Material));
				}
				for (const auto& Vertex : LOD.Vertices)
				{
					Bounds += Vertex.Position;
					PositionHash.Update(reinterpret_cast<const uint8*>(&Vertex.Position), sizeof(FVector3f));
					UVHash.Update(reinterpret_cast<const uint8*>(&Vertex.UV[0]), sizeof(FVector2f));
					if (bCheckAttributes)
					{
						AllUVHash.Update(reinterpret_cast<const uint8*>(Vertex.UV), sizeof(Vertex.UV));
						BasisHash.Update(reinterpret_cast<const uint8*>(&Vertex.Normal), sizeof(FVector3f));
						BasisHash.Update(reinterpret_cast<const uint8*>(&Vertex.Tangent), sizeof(FVector3f));
						BasisHash.Update(reinterpret_cast<const uint8*>(&Vertex.TangentSign), sizeof(float));
					}
					const uint8 RGBA[] = {Vertex.Color.R, Vertex.Color.G, Vertex.Color.B, Vertex.Color.A};
					ColorHash.Update(RGBA, sizeof(RGBA));
					SkinHash.Update(reinterpret_cast<const uint8*>(Vertex.Bones), sizeof(Vertex.Bones));
					SkinHash.Update(reinterpret_cast<const uint8*>(Vertex.Weights), sizeof(Vertex.Weights));
					int32 Influences = 0;
					double Sum = 0;
					for (float Weight : Vertex.Weights) { Influences += Weight > 0; Sum += Weight; }
					MaxInfluences = FMath::Max(MaxInfluences, Influences);
					if (Influences) MaxWeightError = FMath::Max(MaxWeightError, FMath::Abs(Sum - 1.0));
				}
				SkinHash.Final();
				FSHAHash SkinDigest;
				SkinHash.GetHash(SkinDigest.Hash);
				const FString SkinSha1 = SkinDigest.ToString().ToLower();
				Stats->SetStringField(TEXT("skinSha1"), SkinSha1);
				if (Sample->HasField(TEXT("skinSha1")))
				{
					const auto& ExpectedHashes = Sample->GetArrayField(TEXT("skinSha1"));
					if (TestTrue(TEXT("Independent skin oracle covers this LOD"), ExpectedHashes.IsValidIndex(LODIndex)))
						TestEqual(TEXT("Independent complete vertex skin bytes: ") + Path, SkinSha1, ExpectedHashes[LODIndex]->AsString());
				}
				const TCHAR* HashNames[] = {TEXT("positionSha1"), TEXT("uvSha1"), TEXT("colorSha1"), TEXT("indexSha1")};
				FSHA1* Hashes[] = {&PositionHash, &UVHash, &ColorHash, &IndexHash};
				for (int32 I = 0; I < UE_ARRAY_COUNT(Hashes); ++I)
				{
					Hashes[I]->Final();
					FSHAHash Digest;
					Hashes[I]->GetHash(Digest.Hash);
					Stats->SetStringField(HashNames[I], Digest.ToString().ToLower());
				}
				Stats->SetArrayField(TEXT("subMaterials"), SubMaterials);
				if (Sample->HasField(TEXT("lods")))
				{
					const auto& ExpectedLODs = Sample->GetArrayField(TEXT("lods"));
					TestEqual(TEXT("Independent LOD count: ") + Path, Mesh.LODs.Num(), ExpectedLODs.Num());
					if (ExpectedLODs.IsValidIndex(LODIndex))
					{
						const auto& Expected = ExpectedLODs[LODIndex]->AsObject();
						TestEqual(TEXT("Independent vertex count: ") + Path, double(LOD.Vertices.Num()), Expected->GetNumberField(TEXT("vertices")));
						TestEqual(TEXT("Independent triangle count: ") + Path, double(Triangles), Expected->GetNumberField(TEXT("triangles")));
						TestEqual(TEXT("Independent submesh count: ") + Path, double(LOD.SubMeshes.Num()), Expected->GetNumberField(TEXT("submeshes")));
						for (const TCHAR* Key : HashNames) TestEqual(FString(TEXT("Independent complete geometry ")) + Key + TEXT(": ") + Path, Stats->GetStringField(Key), Expected->GetStringField(Key));
						if (bCheckAttributes)
						{
							AllUVHash.Final();
							FSHAHash Digest;
							BasisHash.Final();
							BasisHash.GetHash(Digest.Hash);
							TestEqual(TEXT("Normals and tangents: ") + Path, Digest.ToString().ToLower(), Expected->GetStringField(TEXT("basisSha1")));
							AllUVHash.GetHash(Digest.Hash);
							TestEqual(TEXT("All UV channels: ") + Path, Digest.ToString().ToLower(), Expected->GetStringField(TEXT("allUVSha1")));
						}
						const auto& ExpectedMaterials = Expected->GetArrayField(TEXT("subMaterials"));
						TestEqual(TEXT("Independent material assignments count"), SubMaterials.Num(), ExpectedMaterials.Num());
						for (int32 I = 0; I < FMath::Min(SubMaterials.Num(), ExpectedMaterials.Num()); ++I) TestEqual(TEXT("Independent material assignment"), SubMaterials[I]->AsNumber(), ExpectedMaterials[I]->AsNumber());
					}
				}
				++LODIndex;
				Stats->SetNumberField(TEXT("vertices"), LOD.Vertices.Num());
				Stats->SetNumberField(TEXT("triangles"), Triangles);
				Stats->SetNumberField(TEXT("submeshes"), LOD.SubMeshes.Num());
				Stats->SetNumberField(TEXT("materials"), Mesh.Materials.Num());
				Stats->SetNumberField(TEXT("bones"), Mesh.Bones.Num());
				Stats->SetNumberField(TEXT("maxInfluences"), MaxInfluences);
				Stats->SetNumberField(TEXT("maxWeightError"), MaxWeightError);
				TArray<TSharedPtr<FJsonValue>> Min, Max;
				for (int32 Axis = 0; Axis < 3; ++Axis) { Min.Add(MakeShared<FJsonValueNumber>(Bounds.Min[Axis])); Max.Add(MakeShared<FJsonValueNumber>(Bounds.Max[Axis])); }
				Stats->SetArrayField(TEXT("min"), Min);
				Stats->SetArrayField(TEXT("max"), Max);
				MeshStats.Add(MakeShared<FJsonValueObject>(Stats));
			}
		}
		else if (Type == TEXT("mdf2"))
		{
			TArray<FREMaterial> Materials;
			bOK = RE2UE::ReadMdf(Bytes, Path, Materials, Error);
			Count = Materials.Num();
			if (bOK)
			{
				const auto& Expected = Sample->GetArrayField(TEXT("materials"));
				TestEqual(TEXT("Independent material count"), Count, Expected.Num());
				for (int32 I = 0; I < FMath::Min(Count, Expected.Num()); ++I)
				{
					const auto& M = Materials[I];
					const auto& E = Expected[I]->AsObject();
					TestEqual(TEXT("Material name"), M.Name, E->GetStringField(TEXT("name")));
					TestEqual(TEXT("Material master"), M.Master, E->GetStringField(TEXT("master")));
					TestEqual(TEXT("Material flags"), double(M.Flags), E->GetNumberField(TEXT("flags")));
					const auto& Textures = E->GetObjectField(TEXT("textures"))->Values;
					TestEqual(TEXT("All texture slots"), M.Textures.Num(), Textures.Num());
					for (const auto& Texture : Textures)
					{
						const auto* Actual = M.Textures.Find(FString(Texture.Key));
						if (TestNotNull(TEXT("Texture slot present"), Actual)) TestEqual(TEXT("Texture reference"), *Actual, Texture.Value->AsString());
					}
					const auto& Parameters = E->GetObjectField(TEXT("parameters"))->Values;
					TestEqual(TEXT("All parameter names"), M.Parameters.Num(), Parameters.Num());
					for (const auto& Parameter : Parameters)
					{
						const auto* Actual = M.Parameters.Find(FString(Parameter.Key));
						if (!TestNotNull(TEXT("Parameter present"), Actual)) continue;
						const auto& Values = Parameter.Value->AsArray();
						TestEqual(TEXT("Parameter components"), Actual->Num(), Values.Num());
						for (int32 J = 0; J < FMath::Min(Actual->Num(), Values.Num()); ++J)
							TestEqual(TEXT("Independent parameter value"), double((*Actual)[J]), Values[J]->AsNumber());
					}
				}
			}
		}
		else if (Type == TEXT("tex"))
		{
			FRETexture Texture;
			bOK = RE2UE::ReadTex(Bytes, Path, Texture, Error);
			Count = Texture.Blocks.Num();
			if (bOK)
			{
				TestEqual(TEXT("Independent texture width"), double(Texture.Width), Sample->GetNumberField(TEXT("width")));
				TestEqual(TEXT("Independent texture height"), double(Texture.Height), Sample->GetNumberField(TEXT("height")));
				FSHAHash Hash;
				FSHA1::HashBuffer(Texture.Blocks.GetData(), Texture.Blocks.Num(), Hash.Hash);
				TestEqual(TEXT("Independent full decoded mip payload"), Hash.ToString().ToLower(), Sample->GetStringField(TEXT("blocks_sha1")));
				FImage Image;
				if (TestTrue(TEXT("Decode pixels: ") + Path, RE2UE::DecodeBC(Texture.Blocks, Texture.Width, Texture.Height, Texture.Format, Texture.bSRGB, Image, Error, Texture.bSignedBC6)))
				{
					FString Expected;
					if (Sample->TryGetStringField(TEXT("signed_pixels_sha1"), Expected))
					{
						FSHA1::HashBuffer(Image.RawData.GetData(), Image.RawData.Num(), Hash.Hash);
						TestEqual(TEXT("Signed BC6 pixels against independent Oodle decoder: ") + Path, Hash.ToString().ToLower(), Expected);
					}
				}
			}
		}
		else if (Type == TEXT("motlist")) { FREMotionList List; bOK = RE2UE::ReadMotlist(Bytes, Path, List, Error); Count = List.SlotCount; }
		else if (Type == TEXT("motbank")) { FREMotionBank Bank; bOK = RE2UE::ReadMotbank(Bytes, Path, Bank, Error); Count = Bank.Entries.Num(); }
		else if (Type == TEXT("chain2") || Type == TEXT("chain")) { FREChainFile Chain; bOK = RE2UE::ReadChain(Bytes, Path, Chain, Error); Count = Chain.Groups.Num(); }
		else if (Type == TEXT("motfsm2")) { FREMotionFsm Fsm; bOK = RE2UE::ReadMotfsm(Bytes, Path, Fsm, Error); Count = Fsm.Nodes.Num(); }
		else if (Type == TEXT("scn")) { FREScene Scene; bOK = RE2UE::ReadScene(Bytes, Path, Scene, Error); Count = Scene.Nodes.Num(); }
		else { bOK = false; Error = TEXT("Unknown survey type"); }
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("path"), Path);
		Row->SetStringField(TEXT("game"), Sample->GetStringField(TEXT("game")));
		Row->SetStringField(TEXT("type"), Type);
		Row->SetBoolField(TEXT("readable"), bOK);
		Row->SetNumberField(TEXT("count"), Count);
		Row->SetStringField(TEXT("error"), Error);
		Row->SetArrayField(TEXT("lods"), MeshStats);
		Results.Add(MakeShared<FJsonValueObject>(Row));
		if (bOK) ++Passed; else ++Failed;
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetArrayField(TEXT("results"), Results);
	Report->SetNumberField(TEXT("readable"), Passed);
	Report->SetNumberField(TEXT("failed"), Failed);
	FString Output;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Output));
	TestTrue(TEXT("Save per-source survey"), FFileHelper::SaveStringToFile(Output, *(Manifest + TEXT(".results.json"))));
	TestEqual(TEXT("All declared sample readers succeed (structural gate only)"), Failed, 0);
	TestTrue(TEXT("Manifest is nonempty"), Passed + Failed > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStmeshBoundaryTest, "RE2UE.MultiGame.StmeshBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStmeshBoundaryTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MULTIGAME_MANIFEST"));
	FString Text;
	if (!TestTrue(TEXT("Read explicit STMESH manifest"), FFileHelper::LoadFileToString(Text, *Manifest))) return false;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Parse manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input))) return false;
	TSet<FString> Games;
	for (const auto& Value : Input->GetArrayField(TEXT("samples")))
	{
		const auto& Sample = Value->AsObject();
		const FString Game = Sample->GetStringField(TEXT("game"));
		if (Sample->GetStringField(TEXT("type")) != TEXT("stmesh") || Games.Contains(Game)) continue;
		Games.Add(Game);
		const FString Path = Sample->GetStringField(TEXT("path"));
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Read boundary source: ") + Path, FFileHelper::LoadFileToArray(Bytes, *Path))) continue;
		auto Reject = [&](TConstArrayView<uint8> Data, const FString& Label)
		{
			FREMesh Mesh;
			Mesh.Materials.Add(TEXT("Unchanged"));
			FString Error;
			TestFalse(Game + TEXT(": reject ") + Label, RE2UE::ReadStmesh(Data, Path, Mesh, Error));
			TestFalse(Game + TEXT(": diagnostic for ") + Label, Error.IsEmpty());
			TestTrue(Game + TEXT(": no partial output for ") + Label, Mesh.LODs.IsEmpty() && Mesh.Materials == TArray<FString>{TEXT("Unchanged")});
		};
		Reject(MakeArrayView(Bytes.GetData(), 15), TEXT("truncated fixed header"));
		TArray<uint8> Corrupt = Bytes;
		Corrupt[0] = 0;
		Reject(Corrupt, TEXT("invalid magic"));
		Corrupt = Bytes;
		const uint32 BadOffset = MAX_uint32;
		FMemory::Memcpy(Corrupt.GetData() + 12, &BadOffset, sizeof(BadOffset));
		Reject(Corrupt, TEXT("buffer descriptor past file"));
	}
	TestEqual(TEXT("All three STMESH profiles have boundary coverage"), Games.Num(), 3);
	return true;
}
