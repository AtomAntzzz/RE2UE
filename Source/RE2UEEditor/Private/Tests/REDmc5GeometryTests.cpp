#include "AssetCompilingManager.h"
#include "Components/PoseableMeshComponent.h"
#include "Editor.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Formats/REFormats.h"
#include "HAL/FileManager.h"
#include "Import/REAssetBuilder.h"
#include "MeshDescription.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Rendering/SkeletalMeshRenderData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5GeometryEvidenceTest, "RE2UE.DMC5.Geometry.SourceAndPose", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5GeometryEvidenceTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DMC5");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("1808282334")}, {TEXT("MDF2_VERSION"), TEXT("10")}, {TEXT("TEX_VERSION"), TEXT("11")}};
	FRESourceBinding Binding;
	Binding.Game = Binding.LibraryId = Library.Id;
	Binding.Platform = TEXT("x64");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_ROOT"));
	const bool bReload = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_GEOMETRY_RELOAD")) == TEXT("1");
	const FString Folder = TEXT("/Game/RE2UEAcceptance/DMC5/Geometry");
	auto Asset = [&](const TCHAR* Path, const TCHAR* Prefix, bool bShadow) -> UObject*
	{
		FREAssetEntry Entry;
		Entry.Path = Entry.Key = Path;
		Entry.Type = TEXT("mesh");
		FREOperationRequest Request;
		Request.Mode = EREImportMode::Flat;
		Request.FlatTarget = Folder / (bShadow ? TEXT("Shadow") : TEXT("Skin"));
		Request.bReplaceExisting = true;
		const FString Main = RE2UE::TargetPackage(Request, Entry.Path, Prefix);
		const FString Package = bShadow ? RE2UE::TargetPackage(Request, Entry.Path, TEXT("SH_")) : Main;
		if (!bReload)
		{
			auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
			if (!TestEqual(*Entry.Path, Prepared.Result.Outcome, EREItemOutcome::Validated)) return nullptr;
			auto Result = Prepared.Result;
			TSet<FString> Completed;
			if (!TestTrue(*Package, RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return nullptr;
			TestEqual(TEXT("Main asset remains the visible model"), Result.MainAsset, Main);
			if (bShadow) TestTrue(TEXT("Both mesh packages were returned"), Result.Assets.Contains(Main) && Result.Assets.Contains(Package));
		}
		auto* Object = RE2UE::ExistingAsset(Package);
		if (!TestNotNull(*Package, Object)) return nullptr;
		if (bShadow)
		{
			UObject* Visible = RE2UE::ExistingAsset(Main);
			if (!TestNotNull(*Main, Visible)) return nullptr;
			TestEqual(TEXT("Shadow and main use the same class"), Object->GetClass(), Visible->GetClass());
			if (auto* Skin = Cast<USkeletalMesh>(Object)) TestEqual(TEXT("Shadow shares main skeleton"), Skin->GetSkeleton(), CastChecked<USkeletalMesh>(Visible)->GetSkeleton());
		}
		FAssetCompilingManager::Get().FinishCompilationForObjects({Object});
		return Object;
	};

	// Positions are independently decoded from LOD0's source position and skin streams, in UE centimeters.
	struct FProbe { const TCHAR* Path; const TCHAR* Child; FVector3f RootPos, ChildPos; bool bChildInfluence; };
	const FProbe Probes[] = {
	    {TEXT("props/mesh/sm0195_servingcarta/sm0195_servingcarta.mesh"), TEXT("sm0195_servingcartA__p001"),
	        FVector3f(31.286618f, -41.301209f, .480647f), FVector3f(32.626718f, 8.002084f, 34.828833f), true},
	    {TEXT("character/enemy/em0500/em0500_01/em0500_01.mesh"), TEXT("Mask_Const"),
	        FVector3f(-15.606731f, -8.026500f, 4.991461f), FVector3f(2.199450f, 7.433365f, -10.802335f), true},
	    {TEXT("character/enemy/em5400/em5400_girugamesu_tail.mesh"), TEXT("Tail04"), FVector3f(.5f, .5f, .5f), FVector3f::ZeroVector, false},
	    {TEXT("props/mesh/sm1555_dummyposition_j20/sm1555_dummyposition_j20.mesh"), TEXT("joint1"), FVector3f(0, -.01f, -.01f), FVector3f::ZeroVector, false}};
	for (const FProbe& P : Probes)
	{
		USkeletalMesh* Mesh = Cast<USkeletalMesh>(Asset(P.Path, TEXT("SK_"), false));
		if (!Mesh) return false;
		const auto& Ref = Mesh->GetRefSkeleton();
		if (!TestTrue(TEXT("Source child bone exists"), Ref.FindBoneIndex(P.Child) != INDEX_NONE)) return false;
		UPoseableMeshComponent* Component = NewObject<UPoseableMeshComponent>();
		Component->SetSkinnedAssetAndUpdate(Mesh);
		Component->RegisterComponentWithWorld(GEditor->GetEditorWorldContext().World());
		Component->RefreshBoneTransforms();
		auto& LOD = Mesh->GetResourceForRendering()->LODRenderData[0];
		auto* Weights = LOD.GetSkinWeightVertexBuffer();
		auto Skinned = [&](int32 I) { return USkinnedMeshComponent::GetSkinnedVertexPosition(Component, I, LOD, *Weights); };
		int32 RootVertex = INDEX_NONE, ChildVertex = INDEX_NONE;
		for (uint32 V = 0; V < LOD.GetNumVertices(); ++V)
		{
			const FVector3f Pos = LOD.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(V);
			const bool bRootPos = Pos.Equals(P.RootPos, .0001f);
			if (!bRootPos && (!P.bChildInfluence || !Pos.Equals(P.ChildPos, .0001f))) continue;
			int32 Section, Local;
			LOD.GetSectionFromVertexIndex(V, Section, Local);
			const int32 Expected = bRootPos ? 0 : Ref.FindBoneIndex(P.Child);
			uint32 Sum = 0;
			for (uint32 W = 0; W < Weights->GetMaxBoneInfluences(); ++W)
			{
				const uint32 Weight = Weights->GetBoneWeight(V, W);
				if (Weight && LOD.RenderSections[Section].BoneMap[Weights->GetBoneIndex(V, W)] == Expected) Sum += Weight;
			}
			if (Sum >= 65534) (bRootPos ? RootVertex : ChildVertex) = V;
		}
		if (!TestTrue(TEXT("Independent root-weight source vertex survives render build"), RootVertex != INDEX_NONE) ||
		    !TestTrue(TEXT("Independent palette-weight source vertex survives render build"), !P.bChildInfluence || ChildVertex != INDEX_NONE))
		{
			AddError(P.Path);
			Component->DestroyComponent();
			return false;
		}
		const FVector3f RootRest = Skinned(RootVertex);
		const FVector3f ChildRest = P.bChildInfluence ? Skinned(ChildVertex) : FVector3f::ZeroVector;
		TestTrue(TEXT("Root bind pose matches source position"), RootRest.Equals(P.RootPos, .01f));
		if (P.bChildInfluence) TestTrue(TEXT("Child bind pose matches source position"), ChildRest.Equals(P.ChildPos, .01f));
		const FVector3f Shift(13, -7, 31);
		const FName Root = Ref.GetBoneName(0);
		const FTransform RootBind = Component->GetBoneTransformByName(Root, EBoneSpaces::ComponentSpace);
		const FTransform ChildBind = Component->GetBoneTransformByName(P.Child, EBoneSpaces::ComponentSpace);
		auto Translate = [&](FName Bone, FTransform Bind) {
			Bind.AddToTranslation(FVector(Shift));
			Component->SetBoneTransformByName(Bone, Bind, EBoneSpaces::ComponentSpace);
			Component->RefreshBoneTransforms();
		};
		Translate(P.Child, ChildBind);
		TestTrue(TEXT("Posing child leaves root-weight vertex fixed"), Skinned(RootVertex).Equals(RootRest, .01f));
		if (P.bChildInfluence) TestTrue(TEXT("Posing child moves palette-weight vertex"), Skinned(ChildVertex).Equals(ChildRest + Shift, .01f));
		Component->SetBoneTransformByName(P.Child, ChildBind, EBoneSpaces::ComponentSpace);
		Translate(Root, RootBind);
		TestTrue(TEXT("Root pose moves the implicit vertex"), Skinned(RootVertex).Equals(RootRest + Shift, .01f));
		Component->SetBoneTransformByName(Root, RootBind, EBoneSpaces::ComponentSpace);
		Component->RefreshBoneTransforms();
		TestTrue(TEXT("Restoring pose restores source vertex"), Skinned(RootVertex).Equals(RootRest, .01f));
		Component->DestroyComponent();
		AddInfo(FString::Printf(TEXT("%s: root render vertex %d, child render vertex %d, %d source bones"), P.Path, RootVertex, ChildVertex, Ref.GetNum()));
	}

	struct FShadow { const TCHAR* Path; const TCHAR* Prefix; TArray<int32> Vertices, Triangles; };
	for (const FShadow& S : {FShadow{TEXT("character/player/pl0000_nero/pl0000_01_head/pl0000_01.mesh"), TEXT("SK_"), {1256,1145,849,494}, {1541,1340,973,588}},
	         FShadow{TEXT("character/orb/orb000_low/orb000_0_low.mesh"), TEXT("SM_"), {28,13,10}, {26,12,6}}})
	{
		UObject* Object = Asset(S.Path, S.Prefix, true);
		if (!Object) return false;
		auto* Static = Cast<UStaticMesh>(Object);
		auto* Skeletal = Cast<USkeletalMesh>(Object);
		if (!TestEqual(TEXT("All dedicated shadow LODs"), Static ? Static->GetNumLODs() : Skeletal->GetLODNum(), S.Vertices.Num())) return false;
		for (int32 I = 0; I < S.Vertices.Num(); ++I)
		{
			const auto* Description = Static ? Static->GetMeshDescription(I) : Skeletal->GetMeshDescription(I);
			if (!TestNotNull(TEXT("Shadow description"), Description)) return false;
			TestEqual(TEXT("Dedicated shadow vertices"), Description->Vertices().Num(), S.Vertices[I]);
			TestEqual(TEXT("Dedicated shadow triangles"), Description->Triangles().Num(), S.Triangles[I]);
		}
		AddInfo(FString::Printf(TEXT("%s: %d dedicated shadow LODs"), S.Path, S.Vertices.Num()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5ShadowCorpusTest, "RE2UE.DMC5.Geometry.ShadowCorpus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5ShadowCorpusTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_ROOT")) / TEXT("natives/x64");
	TArray<FString> Paths;
	IFileManager::Get().FindFilesRecursive(Paths, *Root, TEXT("*.mesh.1808282334"), true, false);
	if (!TestEqual(TEXT("Complete build 24901913 model corpus"), Paths.Num(), 5065)) return false;
	int32 Dedicated = 0, LODs = 0;
	int64 Vertices = 0, Triangles = 0;
	for (const FString& Path : Paths)
	{
		TUniquePtr<FArchive> File(IFileManager::Get().CreateFileReader(*Path));
		if (!TestNotNull(*Path, File.Get())) return false;
		File->Seek(32);
		uint64 Header;
		*File << Header;
		if (!Header) continue;
		File->Seek(0);
		TArray<uint8> Bytes;
		Bytes.SetNumUninitialized(File->TotalSize());
		File->Serialize(Bytes.GetData(), Bytes.Num());
		FREMesh Mesh;
		FString Error;
		if (!RE2UE::ReadMesh(Bytes, Path, Mesh, Error, EREMeshReadMode::DedicatedShadow))
		{
			AddError(Error);
			continue;
		}
		++Dedicated;
		LODs += Mesh.LODs.Num();
		for (const FREMeshLOD& LOD : Mesh.LODs)
		{
			Vertices += LOD.Vertices.Num();
			for (const FRESubMesh& Sub : LOD.SubMeshes) Triangles += Sub.Indices.Num() / 3;
		}
	}
	TestEqual(TEXT("Decoded dedicated shadow sources"), Dedicated, 1453);
	TestEqual(TEXT("Shadow LODs"), LODs, 2153);
	TestEqual(TEXT("Shadow vertices"), Vertices, int64(15644385));
	TestEqual(TEXT("Shadow triangles"), Triangles, int64(14872824));
	const FString Invalid = Root / TEXT("props/mesh/sm1390_l08_royalisland/sm1390_l08_royalisland.mesh.1808282334");
	TArray<uint8> Bytes;
	FREMesh Mesh;
	FString Error;
	if (!TestTrue(*Invalid, FFileHelper::LoadFileToArray(Bytes, *Invalid))) return false;
	TestFalse(TEXT("Full import refuses source NaN UV"), RE2UE::ReadMesh(Bytes, Invalid, Mesh, Error));
	return TestTrue(TEXT("Source NaN UV location"), Error.Contains(TEXT("UV at offset 0x51728: non-finite UV")));
}
