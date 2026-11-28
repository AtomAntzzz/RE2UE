#include "Animation/Skeleton.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "StaticMeshAttributes.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Import/REAssetBuilder.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Misc/PackageName.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREModelOptionsTest, "RE2UE.ImportOptions.MeshPreparation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREModelOptionsTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Type = TEXT("mesh");
	Entry.Key = Entry.Path = TEXT("environment/props/sm5x/sm50/sm50_029/sm50_029_00.mesh");
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/ModelOptions_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Request.MeshOptions.bImportAsStaticMesh = true;
	Request.MeshOptions.NormalImportMethod = ERENormalImportMethod::RecomputeNormalsAndTangents;
	Request.MeshOptions.VertexColorOption = EREVertexColorOption::Ignore;
	Request.MeshOptions.bUseFullPrecisionUVs = false;
	Request.MeshOptions.bGenerateLightmapUVs = true;
	Request.MeshOptions.bImportMeshLODs = false;
	Request.MeshOptions.bImportMaterials = false;
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &Request);
	if (!TestEqual(TEXT("Prepare current skinned MPLY"), Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;
	TestTrue(TEXT("Force-static removes the skeleton"), Prepared.Mesh.Bones.IsEmpty());
	TestEqual(TEXT("Only LOD0 retained"), Prepared.Mesh.LODs.Num(), 1);
	TestEqual(TEXT("Preserve material-slot order"), Prepared.Materials.Num(), Prepared.Mesh.Materials.Num());
	TestFalse(TEXT("Skip MDF source"), Prepared.Files.ContainsByPredicate([](const auto& File) { return File.Path.Contains(TEXT(".mdf2.")); }));
	TestTrue(TEXT("Skip texture decode"), Prepared.Textures.IsEmpty());
	const auto Targets = RE2UE::Targets(Prepared, Request);
	if (!TestEqual(TEXT("Only the main model planned"), Targets.Num(), 1)) return false;
	TestTrue(TEXT("Static mesh package"), Targets[0].Class == UStaticMesh::StaticClass());
	auto Result = Prepared.Result;
	TSet<FString> Completed;
	if (!TestTrue(TEXT("Import a real static mesh from the rigged source"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	auto* Static = Cast<UStaticMesh>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("Native static mesh"), Static)) return false;
	const auto& Build = Static->GetSourceModel(0).BuildSettings;
	TestTrue(TEXT("Lightmap channel generation enabled"), Build.bGenerateLightmapUVs);
	TestTrue(TEXT("Recomputed normals and tangents"), Build.bRecomputeNormals && Build.bRecomputeTangents);
	TestFalse(TEXT("Half precision UVs"), Build.bUseFullPrecisionUVs);
	const auto& Description = *Static->GetMeshDescription(0);
	const auto Colors = FStaticMeshConstAttributes(Description).GetVertexInstanceColors();
	for (const FVertexInstanceID Id : Description.VertexInstances().GetElementIDs())
	{
		if (!TestTrue(TEXT("Ignoring colors writes opaque white"), Colors[Id] == FVector4f(1.f, 1.f, 1.f, 1.f))) return false;
	}
	FString Error;
	FREMesh Source;
	if (!TestTrue(TEXT("Read separate source skeleton preview"), RE2UE::ReadMeshSkeletonPreview(Prepared.Source, Source, Error))) return false;
	TestEqual(TEXT("Source still reports three bones"), Source.Bones.Num(), 3);
	TestTrue(TEXT("MPLY preview skips geometry"), Source.LODs.IsEmpty());
	Request.MeshOptions.bImportMaterials = true;
	Request.MeshOptions.bImportTextures = false;
	Prepared = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &Request);
	TestTrue(TEXT("Material-only import reads MDF"), Prepared.Files.ContainsByPredicate([](const auto& File) { return File.Path.Contains(TEXT(".mdf2.")); }));
	TestTrue(TEXT("Material-only import skips texture IO"), Prepared.Textures.IsEmpty());

	// This model ships with two sibling definitions sharing the tx_072 material.
	// Import its real base color texture directly, then preserve it on model reimport.
	FREAssetEntry Tex;
	Tex.Type = TEXT("tex");
	Tex.Key = Tex.Path = TEXT("environment/textures/tx_072_albd.tex");
	Request.bReplaceExisting = true;
	Request.DependencyOverwritePolicy = EREDependencyOverwritePolicy::KeepExisting;
	Request.TextureOptions.bUseStreamingTextures = false;
	Request.TextureOptions.SRGBMode = ERESRGBMode::ForceSRGB;
	Request.TextureOptions.CompressionPreset = ERETextureCompressionPreset::Uncompressed;
	auto Direct = RE2UE::Prepare(Library, Tex, Binding, true, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &Request);
	if (!TestEqual(TEXT("Decode actual DD2 color TEX"), Direct.Textures.Num(), 1)) return false;
	Completed.Reset();
	Result = Direct.Result;
	if (!TestTrue(TEXT("Save standalone DD2 TEX"), RE2UE::ImportPrepared(Direct, Request, Completed, Result))) return false;
	auto* Texture = Cast<UTexture2D>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("Native DD2 color target"), Texture)) return false;
	TestTrue(TEXT("Initially uncompressed"), Texture->CompressionNone);

	RE2UE::FREPrepareReuse Reuse;
	const FString TexturePackage = Result.MainAsset;
	Reuse.Request = Request;
	Reuse.Textures.Add(TexturePackage, ERETextureShape::Texture2D);
	Request.TextureOptions.CompressionPreset = ERETextureCompressionPreset::DefaultDXT;
	Direct = RE2UE::Prepare(Library, Tex, Binding, true, &Reuse, nullptr, FString(), false, EREMeshReadMode::Full, false, &Request);
	if (!TestEqual(TEXT("Direct override still prepares one TEX"), Direct.Textures.Num(), 1)) return false;
	TestFalse(TEXT("Direct TEX is a primary output"), Direct.Textures[0].bReuseExisting);
	Completed.Reset();
	Result = Direct.Result;
	if (!TestTrue(TEXT("Overwrite primary TEX under keep-dependencies policy"), RE2UE::ImportPrepared(Direct, Request, Completed, Result))) return false;
	TestFalse(TEXT("Direct override updated compression"), Texture->CompressionNone);
	TestTrue(TEXT("Direct override chose DXT"), Texture->CompressionSettings == TC_Default);

	Request.MeshOptions.bImportTextures = true;
	Request.MeshOptions.bUseStreamingTextures = false;
	const FString Variant = FPaths::GetPath(Entry.Path) / TEXT("sm50_029_01.mdf2");
	Prepared = RE2UE::Prepare(Library, Entry, Binding, true, &Reuse, nullptr, Variant, false, EREMeshReadMode::Full, false, &Request);
	TestTrue(TEXT("Explicit sibling MDF read"), Prepared.Files.ContainsByPredicate([](const auto& File) { return File.Path.EndsWith(TEXT("sm50_029_01.mdf2.51")); }));
	TestFalse(TEXT("Default MDF is bypassed"), Prepared.Files.ContainsByPredicate([](const auto& File) { return File.Path.EndsWith(TEXT("sm50_029_00.mdf2.51")); }));
	FREAssetEntry Mdf;
	Mdf.Type = TEXT("mdf2");
	Mdf.Path = Mdf.Key = Variant;
	const auto Sibling = RE2UE::Prepare(Library, Mdf, Binding, false);
	Mdf.Path = Mdf.Key = FPaths::ChangeExtension(Entry.Path, TEXT("mdf2"));
	const auto Original = RE2UE::Prepare(Library, Mdf, Binding, false);
	const auto MeshTargets = RE2UE::Targets(Prepared, Request);
	const auto SiblingTargets = RE2UE::Targets(Sibling, Request);
	const auto OriginalTargets = RE2UE::Targets(Original, Request);
	const FString SlotPackage = RE2UE::MaterialTargetPackage(Request, Entry.Path, TEXT("tx_072"));
	auto IsSlot = [&](const FREAssetTarget& Target) { return Target.Package == SlotPackage; };
	const auto* MeshRecord = MeshTargets.FindByPredicate(IsSlot);
	const auto* SiblingRecord = SiblingTargets.FindByPredicate(IsSlot);
	const auto* OriginalRecord = OriginalTargets.FindByPredicate(IsSlot);
	if (!TestTrue(TEXT("All three import routes target the named native MI"), MeshRecord && SiblingRecord && OriginalRecord)) return false;
	TestEqual(TEXT("Direct MDF and bound mesh share only the same authored record"), MeshRecord->Identity, SiblingRecord->Identity);
	TestNotEqual(TEXT("A different source MDF record still conflicts"), MeshRecord->Identity, OriginalRecord->Identity);
	const auto* Kept = Prepared.Textures.FindByPredicate([&](const auto& T) { return T.LogicalPath == Tex.Path; });
	if (!TestNotNull(TEXT("Model binds the existing color TEX"), Kept)) return false;
	TestTrue(TEXT("Existing dependency skipped pixel decode"), Kept->bReuseExisting && Kept->Image.RawData.IsEmpty());
	Completed.Reset();
	Result = Prepared.Result;
	if (!TestTrue(TEXT("Reimport actual model and variant with kept texture"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	TestTrue(TEXT("Kept texture retains direct-import compression"), Texture->CompressionSettings == TC_Default);

	Request.DependencyOverwritePolicy = EREDependencyOverwritePolicy::FollowMain;
	Prepared = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, Variant, false, EREMeshReadMode::Full, false, &Request);
	Completed.Reset();
	Result = Prepared.Result;
	if (!TestTrue(TEXT("Model writes its texture dependency first"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	TestTrue(TEXT("Written dependency uses mesh defaults"), Completed.Contains(TexturePackage) && Texture->CompressionSettings == TC_BC7);
	Result = Direct.Result;
	if (!TestTrue(TEXT("Direct TEX after dependency in the same batch"), RE2UE::ImportPrepared(Direct, Request, Completed, Result))) return false;
	TestTrue(TEXT("Selected TEX wins over earlier mesh dependency"), Texture->CompressionSettings == TC_Default);
	Result = Prepared.Result;
	if (!TestTrue(TEXT("Model after direct TEX in the same batch"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	TestTrue(TEXT("Later mesh keeps explicit TEX settings"), Texture->CompressionSettings == TC_Default);

	Request.TextureOptions.SRGBMode = ERESRGBMode::ForceLinear;
	Direct = RE2UE::Prepare(Library, Tex, Binding, true, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &Request);
	Result = Direct.Result;
	if (!TestTrue(TEXT("Write a separate linear usage of the same source"), RE2UE::ImportPrepared(Direct, Request, Completed, Result))) return false;
	TestEqual(TEXT("Forced linear uses its own package"), Result.MainAsset, RE2UE::TextureTargetPackage(Request, Tex.Path, false));
	TestTrue(TEXT("Material color dependency remains bound to its original usage"), Texture == RE2UE::ExistingAsset(TexturePackage) && Texture->SRGB);

	Mdf.Path = Mdf.Key = TEXT("environment/props/sm5x/sm50/sm50_001/sm50_001_01.mdf2");
	Request.AssetKeys = {Mdf.Key};
	Request.MaterialOptions.bImportTextures = false;
	Request.MaterialOptions.ExcludedSlots = {TEXT("sm00_975_A_mat")};
	auto Selected = RE2UE::Prepare(Library, Mdf, Binding, true, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &Request);
	if (!TestEqual(TEXT("One chosen record from two actual MDF records"), Selected.Materials.Num(), 1)) return false;
	TestEqual(TEXT("Chosen MDF record"), Selected.Materials[0].Data.Name, FString(TEXT("tx_024")));
	Completed.Reset();
	Result = Selected.Result;
	if (!TestTrue(TEXT("Save chosen MDF record"), RE2UE::ImportPrepared(Selected, Request, Completed, Result))) return false;
	const FString SelectedPackage = RE2UE::MaterialTargetPackage(Request, Mdf.Path, TEXT("tx_024"));
	const FString ExcludedPackage = RE2UE::MaterialTargetPackage(Request, Mdf.Path, TEXT("sm00_975_A_mat"));
	TestTrue(TEXT("Selected material package exists on disk"), FPackageName::DoesPackageExist(SelectedPackage));
	TestFalse(TEXT("Unchecked material package was not created"), FPackageName::DoesPackageExist(ExcludedPackage));
	return true;
}
