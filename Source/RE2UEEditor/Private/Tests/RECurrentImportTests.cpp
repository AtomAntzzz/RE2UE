#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Import/REAssetBuilder.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECurrentNativeImportTest, "RE2UE.Import.CurrentDD2Native", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECurrentNativeImportTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Current DD2 source root explicitly configured"), Root.IsEmpty()))
	{
		return false;
	}
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.Id = TEXT("DD2CurrentImport");
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = Root;
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString FixtureRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/CurrentImportFixtures") / Token);
	FREOperationRequest Request;
	Request.LibraryId = Library.Id;
	Request.BindingId = Binding.Id;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Current_") + Token;
	AddInfo(TEXT("Native import artifacts: ") + Request.FlatTarget);
	TSet<FString> Completed;
	const TCHAR* Samples[] = {TEXT("environment/props/sm5x/sm50/sm50_029/sm50_029_00.mesh"),
	    TEXT("environment/props/sm6x/sm62/sm62_772/sm62_772_00.mesh"),
	    TEXT("appdata/contents/nrd_07/env_2444/sm62_318_03_field_ori_color_8ff05fb4-d381-4b7a-a9ac-e59553495d0a.mesh")};
	const int32 VertexCounts[] = {208, 6599, 121};
	for (int32 Sample = 0; Sample < UE_ARRAY_COUNT(Samples); ++Sample)
	{
		FREAssetEntry Entry;
		Entry.Type = TEXT("mesh");
		Entry.Path = Samples[Sample];
		Entry.Key = Entry.Path;
		if (Sample > 0)
		{
			// Geometry-only fixtures still pass through real Prepare, using the
			// documented missing-MDF/default-material path for these two samples.
			Binding.Root = FixtureRoot;
			FString Source, Target, Error;
			if (!TestTrue(TEXT("Resolve original mesh"), Library.SourcePath(Entry, Root, Binding.Platform, Source, Error)) ||
			    !TestTrue(TEXT("Resolve isolated mesh"), Library.SourcePath(Entry, Binding.Root, Binding.Platform, Target, Error)))
			{
				AddError(Error);
				return false;
			}
			if (!TestTrue(TEXT("Create isolated fixture directory"), IFileManager::Get().MakeDirectory(*FPaths::GetPath(Target), true)) ||
			    !TestEqual(TEXT("Copy current mesh fixture"), IFileManager::Get().Copy(*Target, *Source), COPY_OK))
			{
				return false;
			}
		}
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(TEXT("Current fixture passes decoded Prepare: ") + Entry.Path, Prepared.Result.Outcome, EREItemOutcome::Validated))
		{
			for (const auto& Issue : Prepared.Result.Issues)
			{
				AddInfo(Issue.Message);
			}
			return false;
		}
		TestEqual(TEXT("Real source vertex count"), Prepared.Mesh.LODs[0].Vertices.Num(), VertexCounts[Sample]);
		if (Sample == 0)
		{
			TestEqual(TEXT("MPLY preparation retains three bones"), Prepared.Mesh.Bones.Num(), 3);
			TestTrue(TEXT("Actual MDF51 was read"), Prepared.Files.ContainsByPredicate([](const FREFileStamp& File) { return File.Path.EndsWith(TEXT(".mdf2.51")) && File.Size > 0; }));
			if (!TestEqual(TEXT("Actual material textures decoded"), Prepared.Textures.Num(), 2))
			{
				return false;
			}
			for (const FREPreparedTexture& Texture : Prepared.Textures)
			{
				TestTrue(TEXT("Current texture version selected"), Texture.UsedSource.EndsWith(TEXT(".tex.251211553")));
				TestTrue(TEXT("bDecode produced pixels"), !Texture.Image.RawData.IsEmpty());
			}
		}
		else
		{
			TestEqual(TEXT("Geometry-only fixture reports default-material warning"), Prepared.Result.Check, ERECheckState::Warning);
			TestTrue(TEXT("Geometry-only fixture has no texture dependencies"), Prepared.Textures.IsEmpty());
		}
		FREItemResult Result = Prepared.Result;
		if (!TestTrue(TEXT("ImportPrepared creates native asset: ") + Entry.Path, RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
		{
			for (const auto& Issue : Result.Issues)
			{
				AddInfo(Issue.Message);
			}
			return false;
		}
		TestEqual(TEXT("Current asset imported"), Result.Outcome, EREItemOutcome::Imported);
		TestTrue(TEXT("Asset saved under unique acceptance folder"), Result.MainAsset.StartsWith(Request.FlatTarget + TEXT("/")));
		if (Sample == 0)
		{
			auto* Asset = Cast<USkeletalMesh>(RE2UE::ExistingAsset(Result.MainAsset));
			if (!TestNotNull(TEXT("Native skeletal mesh exists"), Asset) || !TestNotNull(TEXT("Native skeleton exists"), Asset->GetSkeleton()))
			{
				return false;
			}
			TestEqual(TEXT("Native mesh reference bones"), Asset->GetRefSkeleton().GetNum(), 3);
			TestEqual(TEXT("Native skeleton bones"), Asset->GetSkeleton()->GetReferenceSkeleton().GetNum(), 3);
			const FSkeletalMeshRenderData* Render = Asset->GetResourceForRendering();
			if (!TestTrue(TEXT("Native skeletal LOD0 render data"), Render && !Render->LODRenderData.IsEmpty()))
			{
				return false;
			}
			TestTrue(TEXT("Native skeletal triangles built"), Render->LODRenderData[0].GetTotalFaces() > 0);
			FREOperationRequest SharedRequest = Request;
			SharedRequest.FlatTarget /= TEXT("Shared");
			SharedRequest.bReplaceExisting = true;
			SharedRequest.MeshSkeleton = Asset->GetSkeleton()->GetPathName();
			FREItemResult SharedResult = Prepared.Result;
			if (!TestTrue(TEXT("Import second mesh using the first Skeleton"), RE2UE::ImportPrepared(Prepared, SharedRequest, Completed, SharedResult)))
			{
				return false;
			}
			auto* SharedMesh = CastChecked<USkeletalMesh>(RE2UE::ExistingAsset(SharedResult.MainAsset));
			TestEqual(TEXT("Meshes share the same Skeleton asset"), SharedMesh->GetSkeleton(), Asset->GetSkeleton());
			TestNull(TEXT("No duplicate Skeleton generated"), RE2UE::ExistingAsset(RE2UE::TargetPackage(SharedRequest, Entry.Path, TEXT("SKEL_"))));
			Prepared.Mesh.Bones.Last().Name += TEXT("_Incompatible");
			SharedResult = Prepared.Result;
			TestFalse(TEXT("Incompatible Skeleton rejected before replacement"), RE2UE::ImportPrepared(Prepared, SharedRequest, Completed, SharedResult));
			TestTrue(TEXT("Skeleton mismatch is reported"), SharedResult.Issues.ContainsByPredicate([](const auto& Issue) { return Issue.Code == TEXT("InvalidMeshSkeleton"); }));

		}
		else
		{
			auto* Asset = Cast<UStaticMesh>(RE2UE::ExistingAsset(Result.MainAsset));
			if (!TestNotNull(TEXT("Native static mesh exists"), Asset))
			{
				return false;
			}
			const FStaticMeshRenderData* Render = Asset->GetRenderData();
			if (!TestTrue(TEXT("Native static LOD0 render data"), Render && !Render->LODResources.IsEmpty()))
			{
				return false;
			}
			const FStaticMeshLODResources& LOD = Render->LODResources[0];
			TestEqual(TEXT("Native static triangle count"), LOD.GetNumTriangles(), Sample == 1 ? 4498u : 200u);
			TestEqual(TEXT("Native UV channel count"), LOD.VertexBuffers.StaticMeshVertexBuffer.GetNumTexCoords(), Sample == 1 ? 3u : 1u);
		}
	}
	return true;
}
