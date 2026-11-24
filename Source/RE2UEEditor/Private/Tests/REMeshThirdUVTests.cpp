#include "Formats/REFormats.h"
#include "Import/REMeshBuilder.h"
#include "Import/RECoordinates.h"
#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "AssetCompilingManager.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "MeshDescription.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "UObject/StrongObjectPtr.h"

namespace REMeshThirdUVTest
{
template <typename T> void Put(TArray<uint8>& Bytes, int32 Offset, T Value)
{
	FMemory::Memcpy(Bytes.GetData() + Offset, &Value, sizeof(T));
}

TArray<uint8> UVFixture(bool bThird)
{
	// Independent minimal Wilds MESH: one triangle, UV0 and either UV1 or UV2.
	// UV2 intentionally has no UV1 declaration; that missing channel must be zero.
	TArray<uint8> B;
	B.SetNumZeroed(554);
	Put<uint32>(B, 0, 0x4853454d); Put<uint32>(B, 4, 240704828); Put<uint32>(B, 8, B.Num());
	Put<uint16>(B, 20, 1); Put<uint64>(B, 48, 176); Put<uint64>(B, 88, 320);
	Put<uint64>(B, 128, 424); Put<uint64>(B, 152, 432);
	B[176] = B[177] = 1; Put<uint64>(B, 240, 248);
	B[248] = 1; Put<uint64>(B, 256, 264); Put<uint64>(B, 264, 272);
	B[273] = 1; Put<uint32>(B, 280, 3); Put<uint32>(B, 296, 3);
	Put<uint64>(B, 320, 384); Put<uint64>(B, 328, 464);
	Put<uint32>(B, 344, 90); Put<uint32>(B, 348, 84); Put<uint16>(B, 352, 4);
	const uint16 Types[] = {0, 1, 2, uint16(bThird ? 6 : 3)};
	const uint16 Strides[] = {12, 8, 4, 4};
	const uint32 Offsets[] = {0, 36, 60, 72};
	for (int32 I = 0; I < 4; ++I)
	{
		Put<uint16>(B, 384 + I * 8, Types[I]); Put<uint16>(B, 386 + I * 8, Strides[I]);
		Put<uint32>(B, 388 + I * 8, Offsets[I]);
	}
	Put<uint64>(B, 432, 440);
	const ANSICHAR Name[] = "UVFixture";
	FMemory::Memcpy(B.GetData() + 440, Name, sizeof(Name));
	const FVector3f Positions[] = {FVector3f(0, 0, 0), FVector3f(1, 0, 0), FVector3f(0, 1, 0)};
	for (int32 V = 0; V < 3; ++V)
	{
		FMemory::Memcpy(B.GetData() + 464 + V * 12, &Positions[V], 12);
		B[464 + 36 + V * 8 + 2] = 127; B[464 + 36 + V * 8 + 4] = 127; B[464 + 36 + V * 8 + 7] = 127;
		Put<uint16>(B, 464 + 60 + V * 4, V == 1 ? 0x3c00 : 0); // UV0 U 0/1
		Put<uint16>(B, 464 + 62 + V * 4, V == 2 ? 0x3c00 : 0); // UV0 V 0/1
		Put<uint16>(B, 464 + 72 + V * 4, 0x3400 + V * 0x400); // 0.25, 0.5, 1
		Put<uint16>(B, 464 + 74 + V * 4, 0x3a00); // 0.75
		Put<uint16>(B, 464 + 84 + V * 2, V);
	}
	return B;
}

bool CheckUVs(FAutomationTestBase& Test, UObject* Object, const FREMesh& Source)
{
	auto* Static = Cast<UStaticMesh>(Object);
	auto* Skeletal = Cast<USkeletalMesh>(Object);
	const int32 Count = Static ? Static->GetRenderData()->LODResources.Num() : Skeletal->GetResourceForRendering()->LODRenderData.Num();
	if (!Test.TestEqual(TEXT("All source LODs built"), Count, Source.LODs.Num())) return false;
	for (int32 L = 0; L < Count; ++L)
	{
		const auto& LOD = Source.LODs[L];
		const FMeshDescription* Description = Static ? Static->GetMeshDescription(L) : Skeletal->GetMeshDescription(L);
		if (!Test.TestNotNull(TEXT("Native authored description"), Description)) return false;
		const FStaticMeshConstAttributes Attributes(*Description);
		const auto UVs = Attributes.GetVertexInstanceUVs();
		if (!Test.TestEqual(TEXT("Native source UV count"), UVs.GetNumChannels(), LOD.UVChannels)) return false;
		for (const FVertexInstanceID Instance : Description->VertexInstances().GetElementIDs())
		{
			const int32 Vertex = Description->GetVertexInstanceVertex(Instance).GetValue();
			for (int32 Channel = 0; Channel < LOD.UVChannels; ++Channel)
			{
				if (!UVs.Get(Instance, Channel).Equals(LOD.Vertices[Vertex].UV[Channel], 1.e-6f))
				{
					Test.AddError(FString::Printf(TEXT("Authored UV differs: LOD%d vertex%d channel%d"), L, Vertex, Channel));
					return false;
				}
			}
		}
		const auto& Buffer = Static ? Static->GetRenderData()->LODResources[L].VertexBuffers.StaticMeshVertexBuffer : Skeletal->GetResourceForRendering()->LODRenderData[L].StaticVertexBuffers.StaticMeshVertexBuffer;
		if (!Test.TestEqual(TEXT("Native rendered UV count"), Buffer.GetNumTexCoords(), uint32(LOD.UVChannels))) return false;
		const auto& Positions = Static ? Static->GetRenderData()->LODResources[L].VertexBuffers.PositionVertexBuffer : Skeletal->GetResourceForRendering()->LODRenderData[L].StaticVertexBuffers.PositionVertexBuffer;
		auto PositionKey = [](FVector3f Position)
		{
			// FVector hashing uses raw bits; the builder may canonicalize signed zero.
			for (int32 Axis = 0; Axis < 3; ++Axis) if (Position[Axis] == 0.f) Position[Axis] = 0.f;
			return Position;
		};
		TMap<FVector3f, TArray<int32>> SourceVertices;
		for (int32 V = 0; V < LOD.Vertices.Num(); ++V) SourceVertices.FindOrAdd(PositionKey(RE2UE::ConvertPositionToUE(LOD.Vertices[V].Position))).Add(V);
		for (uint32 V = 0; V < Buffer.GetNumVertices(); ++V)
		{
			const auto* Candidates = SourceVertices.Find(PositionKey(Positions.VertexPosition(V)));
			bool bMatch = false;
			if (Candidates) for (int32 Candidate : *Candidates)
			{
				bool bSame = true;
				for (int32 C = 0; C < LOD.UVChannels; ++C) bSame &= Buffer.GetVertexUV(V, C).Equals(LOD.Vertices[Candidate].UV[C], 1.e-6f);
				bMatch |= bSame;
			}
			if (!bMatch) { Test.AddError(FString::Printf(TEXT("Compiled UV values differ: LOD%d vertex%u"), L, V)); return false; }
		}
	}
	return true;
}
bool ReadOracle(FAutomationTestBase& Test, const FString& ManifestPath, FREMesh& Mesh, FString& Source)
{
	FString Text, Error;
	TSharedPtr<FJsonObject> Manifest;
	if (!Test.TestFalse(TEXT("Independent UV oracle configured"), ManifestPath.IsEmpty()) ||
		!Test.TestTrue(TEXT("Read UV oracle manifest"), FFileHelper::LoadFileToString(Text, *ManifestPath)) ||
		!Test.TestTrue(TEXT("Parse UV oracle manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest))) return false;
	TArray<uint8> Bytes, Streaming, Oracle;
	auto Load = [&](const TCHAR* FileField, const TCHAR* HashField, TArray<uint8>& Data)
	{
		if (!Test.TestTrue(TEXT("Read exact oracle input"), FFileHelper::LoadFileToArray(Data, *Manifest->GetStringField(FileField)))) return false;
		FSHAHash Hash; FSHA1::HashBuffer(Data.GetData(), Data.Num(), Hash.Hash);
		return Test.TestTrue(TEXT("Exact independently pinned input bytes"), Hash.ToString().Equals(Manifest->GetStringField(HashField), ESearchCase::IgnoreCase));
	};
	if (!Load(TEXT("source"), TEXT("sourceSha1"), Bytes) || !Load(TEXT("streaming"), TEXT("streamingSha1"), Streaming) || !Load(TEXT("oracle"), TEXT("oracleSha1"), Oracle)) return false;
	Source = Manifest->GetStringField(TEXT("source"));
	if (!Test.TestTrue(TEXT("Read actual current-PAK it8074"), RE2UE::ReadMesh(Bytes, Source, Mesh, Error))) { Test.AddError(Error); return false; }
	const auto& LODs = Manifest->GetArrayField(TEXT("lods"));
	if (!Test.TestEqual(TEXT("Independent all-LOD count"), Mesh.LODs.Num(), LODs.Num())) return false;
	int64 Compared = 0;
	for (int32 L = 0; L < LODs.Num(); ++L)
	{
		const auto Expected = LODs[L]->AsObject();
		const auto& LOD = Mesh.LODs[L];
		if (!Test.TestEqual(TEXT("Independent sourceUVCount"), LOD.UVChannels, int32(Expected->GetNumberField(TEXT("sourceUVCount")))) ||
			!Test.TestEqual(TEXT("Independent per-LOD vertex count"), LOD.Vertices.Num(), int32(Expected->GetNumberField(TEXT("vertexCount"))))) return false;
		const int64 Offset = int64(Expected->GetNumberField(TEXT("oracleByteOffset")));
		if (!Test.TestTrue(TEXT("Oracle range fits"), Offset >= 0 && Offset + int64(LOD.Vertices.Num()) * 24 <= Oracle.Num())) return false;
		for (int32 V = 0; V < LOD.Vertices.Num(); ++V)
		{
			float UVs[6]; FMemory::Memcpy(UVs, Oracle.GetData() + Offset + int64(V) * 24, 24);
			for (int32 C = 0; C < 3; ++C)
			{
				if (!LOD.Vertices[V].UV[C].Equals(FVector2f(UVs[C * 2], UVs[C * 2 + 1]), 0))
				{
					Test.AddError(FString::Printf(TEXT("Independent oracle differs: LOD%d vertex%d UV%d"), L, V, C)); return false;
				}
				++Compared;
			}
		}
	}
	Test.AddInfo(FString::Printf(TEXT("Compared %lld authored UV pairs across all LODs, including absent UV1 zeros"), Compared));
	if (!Test.TestTrue(TEXT("Real type6 sample is static; no synthetic source skeleton"), Mesh.Bones.IsEmpty())) return false;
	return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMeshThirdUVFixtureTest, "RE2UE.Formats.MeshThirdUV.BoundariesAndNativeLODs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMeshThirdUVFixtureTest::RunTest(const FString&)
{
	using namespace REMeshThirdUVTest;
	FREMesh Three, Two;
	FString Error;
	const TArray<uint8> Bytes = UVFixture(true);
	if (!TestTrue(TEXT("Read type6 third UV"), RE2UE::ReadMesh(Bytes, TEXT("third.mesh"), Three, Error)) ||
		!TestTrue(TEXT("Read existing two UV layout"), RE2UE::ReadMesh(UVFixture(false), TEXT("two.mesh"), Two, Error)))
	{
		AddError(Error); return false;
	}
	TestEqual(TEXT("Source third UV count"), Three.LODs[0].UVChannels, 3);
	TestEqual(TEXT("Existing two UV count unchanged"), Two.LODs[0].UVChannels, 2);
	const float U[] = {.25f, .5f, 1.f};
	for (int32 V = 0; V < 3; ++V)
	{
		TestTrue(TEXT("Absent second UV initialized"), Three.LODs[0].Vertices[V].UV[1].IsZero());
		TestTrue(TEXT("Independent third half2 decoded"), Three.LODs[0].Vertices[V].UV[2].Equals(FVector2f(U[V], .75f), 0));
		TestTrue(TEXT("Two UV values remain in channel1"), Two.LODs[0].Vertices[V].UV[1].Equals(FVector2f(U[V], .75f), 0));
	}
	for (int32 Case = 0; Case < 3; ++Case)
	{
		TArray<uint8> Invalid = Bytes;
		if (Case == 0) REMeshThirdUVTest::Put<uint16>(Invalid, 410, 8); // type6 stride must remain four bytes
		if (Case == 1) REMeshThirdUVTest::Put<uint32>(Invalid, 412, 80); // 80 + 3*4 crosses index region at 84
		if (Case == 2) REMeshThirdUVTest::Put<uint16>(Invalid, 536, 0x7c00); // infinity in actual UV2
		FREMesh Preserved = Three;
		TestFalse(TEXT("Bad UV2 stride/bounds/nonfinite rejected"), RE2UE::ReadMesh(Invalid, TEXT("bad-third.mesh"), Preserved, Error));
		TestTrue(TEXT("Boundary failure identifies source"), Error.Contains(TEXT("bad-third.mesh")));
		TestEqual(TEXT("Failed read preserves output"), Preserved.LODs[0].UVChannels, 3);
	}
	// Two explicitly authored fixture LODs verify both builder paths; this is not
	// a source-game bone repair. The synthetic skin has one intentional bone.
	Three.LODs.Add(Two.LODs[0]); Three.SourceLODCount = 2;
	const TArray<UMaterialInterface*> Materials = {UMaterial::GetDefaultMaterial(MD_Surface)};
	TStrongObjectPtr<UStaticMesh> Static(NewObject<UStaticMesh>());
	if (!TestTrue(TEXT("Build static 3UV/2UV LODs"), RE2UE::BuildStatic(Static.Get(), Three, Materials, TEXT("UVFixture.mesh"), Error)) || !CheckUVs(*this, Static.Get(), Three)) return false;
	FREBone Bone; Bone.Name = TEXT("FixtureRoot"); Bone.Parent = -1; Bone.Local = FMatrix44f::Identity;
	Three.Bones.Add(Bone);
	for (auto& LOD : Three.LODs) for (auto& Vertex : LOD.Vertices) { Vertex.Bones[0] = 0; Vertex.Weights[0] = 1.f; }
	TStrongObjectPtr<USkeletalMesh> Skeletal(NewObject<USkeletalMesh>());
	TStrongObjectPtr<USkeleton> Skeleton(NewObject<USkeleton>());
	if (!TestTrue(TEXT("Build skeletal 3UV/2UV LODs"), RE2UE::BuildSkeletal(Skeletal.Get(), Skeleton.Get(), Three, Materials, TEXT("UVFixture.mesh"), Error))) { AddError(Error); return false; }
	return CheckUVs(*this, Skeletal.Get(), Three) && !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMeshThirdUVRealTest, "RE2UE.Formats.MeshThirdUV.RealWilds", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMeshThirdUVRealTest::RunTest(const FString&)
{
	using namespace REMeshThirdUVTest;
	const FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MESH_UV2_ORACLE"));
	FREMesh Mesh;
	FString Source, Error;
	if (!ReadOracle(*this, ManifestPath, Mesh, Source)) return false;
	TArray<UMaterialInterface*> Materials; Materials.Init(UMaterial::GetDefaultMaterial(MD_Surface), Mesh.Materials.Num());
	TStrongObjectPtr<UStaticMesh> Asset(NewObject<UStaticMesh>());
	if (!TestTrue(TEXT("Build real third UV across all LODs"), RE2UE::BuildStatic(Asset.Get(), Mesh, Materials, Source, Error))) { AddError(Error); return false; }
	return CheckUVs(*this, Asset.Get(), Mesh) && !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMeshThirdUVReloadTest, "RE2UE.Formats.MeshThirdUV.ReloadWilds", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMeshThirdUVReloadTest::RunTest(const FString&)
{
	using namespace REMeshThirdUVTest;
	const FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_MESH_UV2_RELOAD_MANIFEST"));
	FString Text;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestFalse(TEXT("Saved service asset manifest configured"), ManifestPath.IsEmpty()) ||
		!TestTrue(TEXT("Read saved service asset manifest"), FFileHelper::LoadFileToString(Text, *ManifestPath)) ||
		!TestTrue(TEXT("Parse saved service asset manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest))) return false;
	const uint32 SourcePID = uint32(Manifest->GetNumberField(TEXT("sourcePID")));
	const uint32 ReloadPID = FPlatformProcess::GetCurrentProcessId();
	if (!TestTrue(TEXT("Saving process is recorded"), SourcePID > 0) ||
		!TestNotEqual(TEXT("Reload uses a different Editor process"), SourcePID, ReloadPID)) return false;
	FREMesh SourceMesh;
	FString SourcePath;
	if (!ReadOracle(*this, Manifest->GetStringField(TEXT("oracleManifest")), SourceMesh, SourcePath)) return false;
	const FString ObjectPath = Manifest->GetStringField(TEXT("savedAsset"));
	TStrongObjectPtr<UStaticMesh> Asset(LoadObject<UStaticMesh>(nullptr, *ObjectPath));
	if (!TestNotNull(TEXT("Load actual saved service StaticMesh"), Asset.Get()) ||
		!TestEqual(TEXT("Pinned saved object identity"), Asset->GetPathName(), ObjectPath)) return false;
	FAssetCompilingManager::Get().FinishCompilationForObjects({Asset.Get()});
	if (!CheckUVs(*this, Asset.Get(), SourceMesh)) return false;
	AddInfo(FString::Printf(TEXT("Third UV independent reload: saved PID %u, reload PID %u, asset %s; complete oracle and all authored/render LOD UVs matched"), SourcePID, ReloadPID, *ObjectPath));
	return !HasAnyErrors();
}
