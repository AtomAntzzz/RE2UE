#include "AssetCompilingManager.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Formats/REFormats.h"
#include "MeshDescription.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"
#include "Library/REAssetLibrary.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5ModelTest, "RE2UE.Formats.DMC5.Model", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5ModelTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_ROOT"));
	if (Root.IsEmpty())
	{
		AddError(TEXT("Set RE2UE_TEST_DMC5_ROOT to the extracted fixture root."));
		return false;
	}
	FREAssetLibrary Library;
	Library.Game = TEXT("DMC5");
	TestEqual(TEXT("Native PC resource directory"), Library.NativePlatform(), FString(TEXT("x64")));
	const FString PlatformRoot = Root / TEXT("natives") / Library.NativePlatform();
	const FString Stem = PlatformRoot / TEXT("character/player/pl0000_nero/pl0000_01_head/pl0000_01");
	const FString Source = Stem + TEXT(".mesh.1808282334");
	FString Error;
	TArray<uint8> Bytes;
	FREMesh Mesh;
	if (!FFileHelper::LoadFileToArray(Bytes, *Source) || !RE2UE::ReadMesh(Bytes, Source, Mesh, Error))
	{
		AddError(Source + TEXT(" ") + Error);
		return false;
	}
	// Independent upstream parser counts cover each primary LOD, including face and eyelash slots.
	const int32 Vertices[] = {28307, 11369, 1856, 625}, Triangles[] = {41989, 17896, 2754, 794};
	if (!TestEqual(TEXT("Primary LOD count"), Mesh.LODs.Num(), 4)) return false;
	TestEqual(TEXT("Reference bones"), Mesh.Bones.Num(), 80);
	for (int32 I = 0; I < Mesh.LODs.Num(); ++I)
	{
		TestEqual(TEXT("LOD vertices"), Mesh.LODs[I].Vertices.Num(), Vertices[I]);
		int32 Indices = 0;
		for (const FRESubMesh& Sub : Mesh.LODs[I].SubMeshes) Indices += Sub.Indices.Num();
		TestEqual(TEXT("LOD triangles"), Indices / 3, Triangles[I]);
	}
	uint64 VB;
	FMemory::Memcpy(&VB, Bytes.GetData() + 80, sizeof(VB));
	FMemory::Memset(Bytes.GetData() + VB + 16, 0xff, sizeof(uint64));
	TestFalse(TEXT("Invalid absolute index pointer rejected"), RE2UE::ReadMesh(Bytes, Source, Mesh, Error));
	const FString Cart = PlatformRoot / TEXT("props/mesh/sm0195_servingcarta/sm0195_servingcarta.mesh.1808282334");
	FREMesh Rigid;
	if (!FFileHelper::LoadFileToArray(Bytes, *Cart) || !RE2UE::ReadMesh(Bytes, Cart, Rigid, Error))
	{
		AddError(Cart + TEXT(" ") + Error);
		return false;
	}
	TestEqual(TEXT("Exactly the 64 source root records"), Rigid.ImplicitRootVertices, 64);
	const FString Occlusion = PlatformRoot / TEXT("props/mesh/sm7000_trailer_event/sm7000_trailer_mstart_occ.mesh.1808282334");
	FREMesh Proxy;
	if (!FFileHelper::LoadFileToArray(Bytes, *Occlusion) || !RE2UE::ReadMesh(Bytes, Occlusion, Proxy, Error))
	{
		AddError(Occlusion + TEXT(" ") + Error);
		return false;
	}
	if (!TestEqual(TEXT("Single occlusion LOD"), Proxy.LODs.Num(), 1)) return false;
	TestEqual(TEXT("Position-only geometry"), Proxy.LODs[0].Vertices.Num(), 286);
	const FString Mdf = Stem + TEXT(".mdf2.10");
	TArray<FREMaterial> Materials;
	if (!FFileHelper::LoadFileToArray(Bytes, *Mdf) || !RE2UE::ReadMdf(Bytes, Mdf, Materials, Error) ||
	    !TestEqual(TEXT("Head material count"), Materials.Num(), 10))
	{
		AddError(Mdf + TEXT(" ") + Error);
		return false;
	}
	for (const FREMaterial& Material : Materials) TestTrue(Material.Name, Mesh.Materials.Contains(Material.Name));
	TestEqual(TEXT("Eye master"), Materials[0].Master, FString(TEXT("MasterMaterial/Master/Character_EmissiveSpreadAnim2.mmtr")));
	const FString Tex = PlatformRoot / TEXT("alphatest/character/player/pl9999pub/nullwhite.tex.11");
	FRETexture Texture;
	if (!FFileHelper::LoadFileToArray(Bytes, *Tex) || !RE2UE::ReadTex(Bytes, Tex, Texture, Error))
	{
		AddError(Tex + TEXT(" ") + Error);
		return false;
	}
	TestEqual(TEXT("BC1 width"), Texture.Width, 8);
	if (!TestEqual(TEXT("TEX11 payload bytes"), Texture.Blocks.Num(), 32)) return false;
	TestTrue(TEXT("TEX11 exact BC1 blocks"), FMemory::Memcmp(Texture.Blocks.GetData(), Bytes.GetData() + 48, 32) == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5SavedLodTest, "RE2UE.Import.DMC5.SavedLODs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5SavedLodTest::RunTest(const FString&)
{
	// Each fixture row gives the asset path, primary LOD and upstream triangle counts in source slot order.
	// A source/render pair excludes coincident-position triangles only from the static GPU count.
	TArray<FString> Rows;
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_SAVED_LODS"));
	if (!FFileHelper::LoadFileToStringArray(Rows, *Manifest) || Rows.IsEmpty())
	{
		AddError(TEXT("Set RE2UE_TEST_DMC5_SAVED_LODS to the reference LOD table."));
		return false;
	}
	for (const FString& Row : Rows)
	{
		TArray<FString> Fields, Counts;
		Row.ParseIntoArray(Fields, TEXT("\t"));
		if (!TestEqual(TEXT("LOD fixture columns"), Fields.Num(), 3)) return false;
		Fields[2].ParseIntoArray(Counts, TEXT(","));
		const int32 LOD = FCString::Atoi(*Fields[1]);
		UObject* Object = LoadObject<UObject>(nullptr, *Fields[0]);
		UStaticMesh* Static = Cast<UStaticMesh>(Object);
		USkeletalMesh* Skeletal = Cast<USkeletalMesh>(Object);
		if (!TestTrue(*Fields[0], Static || Skeletal)) return false;
		FAssetCompilingManager::Get().FinishCompilationForObjects({Object});
		const int32 Levels = Static ? Static->GetNumLODs() : Skeletal->GetLODNum();
		if (!TestTrue(TEXT("Reference LOD exists"), LOD >= 0 && LOD < Levels)) return false;
		const FMeshDescription* Description = Static ? Static->GetMeshDescription(LOD) : Skeletal->GetMeshDescription(LOD);
		if (!TestNotNull(TEXT("Saved mesh description"), Description)) return false;
		TArray<uint32> Rendered;
		Rendered.Init(0, Static ? Static->GetStaticMaterials().Num() : Skeletal->GetMaterials().Num());
		if (!TestEqual(TEXT("Declared slots"), Rendered.Num(), Counts.Num())) return false;
		if (Static)
		{
			for (const auto& Section : Static->GetRenderData()->LODResources[LOD].Sections)
				Rendered[Section.MaterialIndex] += Section.NumTriangles;
		}
		else
		{
			for (const auto& Section : Skeletal->GetResourceForRendering()->LODRenderData[LOD].RenderSections)
				Rendered[Section.MaterialIndex] += Section.NumTriangles;
		}
		for (int32 Slot = 0; Slot < Counts.Num(); ++Slot)
		{
			FString SourceCount, RenderCount;
			if (!Counts[Slot].Split(TEXT("/"), &SourceCount, &RenderCount)) SourceCount = RenderCount = Counts[Slot];
			const int32 Expected = FCString::Atoi(*SourceCount);
			const FString Label = FString::Printf(TEXT("%s LOD %d slot %d"), *Fields[0], LOD, Slot);
			const FPolygonGroupID Group(Slot);
			const int32 Authored = Description->PolygonGroups().IsValid(Group) ? Description->GetNumPolygonGroupTriangles(Group) : 0;
			TestEqual(*(Label + TEXT(" authored triangles")), Authored, Expected);
			TestEqual(*(Label + TEXT(" render triangles")), Rendered[Slot], uint32(FCString::Atoi(*RenderCount)));
		}
	}
	return true;
}
