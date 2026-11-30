#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMisc.h"
#include "Import/REAssetBuilder.h"
#include "Import/REMaterialRoute.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialSurfaceImportTest, "RE2UE.Materials.NativeSurfaceImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialSurfaceImportTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Current DD2 source root explicitly configured"), Root.IsEmpty()))
	{
		return false;
	}
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.Id = TEXT("NativeSurfaceImport");
	Binding.LibraryId = Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = Root;
	FREOperationRequest Request;
	Request.LibraryId = Library.Id;
	Request.BindingId = Binding.Id;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Surface_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	AddInfo(TEXT("Native surface artifacts: ") + Request.FlatTarget);
	TSet<FString> Completed;
	struct FSample
	{
		const TCHAR* Mesh;
		const TCHAR* Material;
		const TCHAR* Parent;
		const TCHAR* Mask;
	};
	// MDF-only import is deliberately rejected by ImportPrepared. Use the actual
	// associated meshes, including the small grass mesh, to cover render bindings.
	const FSample Samples[] = {
	    {TEXT("character/_kit/_equipment/helm/035/helm_035_m.mesh"), TEXT("hl_035_0_0_Feather_mat"), TEXT("M_DD2SurfaceV3"), TEXT("character/_kit/_equipment/helm/035/hl_035_0_0_m_atoc.tex")},
	    {TEXT("environment/props/sm8x/sm83/sm83_188/sm83_188_01.mesh"), TEXT("sm83_279_A_Mat"), TEXT("M_DD2SurfaceV3_Foliage"), TEXT("")},
	    {TEXT("character/_kit/beard/beard_004/beard_004.mesh"), TEXT("beard_mat"), TEXT("M_DD2SurfaceV3_Hair"), TEXT("character/_kit/beard/beard_004/beard_004_atoc.tex")},
	    {TEXT("character/ch/ch70_000/ch70_000.mesh"), TEXT("ch70_000_eye_mat"), TEXT("M_DD2SurfaceV3"), TEXT("character/ch/ch70_000/ch70_000_tentacle_atoc.tex")}};
	for (int32 SampleIndex = 0; SampleIndex < UE_ARRAY_COUNT(Samples); ++SampleIndex)
	{
		const FSample& Sample = Samples[SampleIndex];
		FREAssetEntry Entry;
		Entry.Type = TEXT("mesh");
		Entry.Key = Entry.Path = Sample.Mesh;
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(TEXT("Decode real native surface: ") + Entry.Path, Prepared.Result.Outcome, EREItemOutcome::Validated))
		{
			for (const auto& Issue : Prepared.Result.Issues)
			{
				AddInfo(Issue.Message);
			}
			return false;
		}
		const int32 MaterialIndex = Prepared.Materials.IndexOfByPredicate([&](const FREPreparedMaterial& Material) { return Material.Data.Name == Sample.Material; });
		if (!TestTrue(FString(TEXT("Selected source material is present: ")) + Sample.Material, MaterialIndex != INDEX_NONE))
		{
			return false;
		}
		const FREPreparedMaterial& Surface = Prepared.Materials[MaterialIndex];
		TestEqual(TEXT("Prepared parent matches the source surface"), Surface.Parent, FString(Sample.Parent));
		TestEqual(TEXT("Prepared mask is the actual ATOC source"), Surface.MaskTexture, FString(Sample.Mask));
		if (SampleIndex == 1)
		{
			TestEqual(TEXT("Grass selects BaseAlphaMap"), Surface.BaseSlot, FString(TEXT("BaseAlphaMap")));
			TestEqual(TEXT("Grass base texture"), Surface.BaseTexture, FString(TEXT("environment/props/sm2x/sm24/sm24_003/ms_uktifgrcw_albd.tex")));
			TestEqual(TEXT("Grass selects NRRT normals"), Surface.NormalSlot, FString(TEXT("NormalRoughnessTranslucencyMap")));
		}
		if (SampleIndex == 2)
		{
			TestEqual(TEXT("Beard AO honors Occlusion_UseSecondaryUV"), Surface.Scalars.FindChecked(TEXT("UseAOUV1")), Prepared.Mesh.LODs[0].UVChannels > 1 ? 1.f : 0.f);
			TestTrue(TEXT("Hair uses source Color_Base without inventing a base texture"), Surface.bConstantColor && Surface.BaseTexture.IsEmpty());
		}
		if (SampleIndex == 3)
		{
			const FREPreparedTexture* Mask = Prepared.Textures.FindByPredicate([&](const FREPreparedTexture& Texture) { return Texture.LogicalPath == Sample.Mask && !Texture.bSRGB; });
			if (!TestNotNull(TEXT("RGBA8 ATOC is decoded during real Prepare"), Mask))
			{
				return false;
			}
			TestFalse(TEXT("RGBA8 ATOC stays linear"), Mask->bSRGB);
			TestEqual(TEXT("RGBA8 streaming texture selected"), Mask->Image.SizeX, 1024);
			if (!TestEqual(TEXT("RGBA8 image storage"), Mask->Image.Format, ERawImageFormat::BGRA8) || !TestTrue(TEXT("RGBA8 image contains decoded pixels"), !Mask->Image.RawData.IsEmpty()))
			{
				return false;
			}
			TestEqual(TEXT("RGBA8 ATOC channels match independently read source bytes"), Mask->Image.AsBGRA8()[0], FColor(0, 255, 221, 147));
		}
		FREItemResult Result = Prepared.Result;
		if (!TestTrue(TEXT("Import native V2 surface: ") + Entry.Path, RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
		{
			for (const auto& Issue : Result.Issues)
			{
				AddInfo(Issue.Message);
			}
			return false;
		}
		TestEqual(TEXT("Import completed"), Result.Outcome, EREItemOutcome::Imported);
		TestTrue(TEXT("Import reports its native artifacts"), !Result.Assets.IsEmpty());
		for (const FString& Asset : Result.Assets)
		{
			TestTrue(TEXT("All artifacts stay in this run's unique acceptance folder"), Asset.StartsWith(Request.FlatTarget + TEXT("/")));
			TestTrue(TEXT("Native asset package was saved"), FPackageName::DoesPackageExist(Asset));
		}
		const FString MaterialPackage = RE2UE::TargetPackage(Request, FPaths::GetPath(Entry.Path) / (FString(Sample.Material) + TEXT(".material")), TEXT("MI_"));
		auto* Material = Cast<UMaterialInstanceConstant>(RE2UE::ExistingAsset(MaterialPackage));
		if (!TestNotNull(TEXT("Native material instance exists"), Material) || !TestNotNull(TEXT("Native material parent exists"), Material->Parent.Get()))
		{
			return false;
		}
		const FString ParentPath = TEXT("/RE2UE/Materials/") + FString(Sample.Parent) + TEXT(".") + Sample.Parent;
		if (!TestTrue(TEXT("New MI inherits a named MR route instance"), Material->Parent->IsA<UMaterialInstanceConstant>() && Material->Parent->GetName().StartsWith(TEXT("MR_"))))
		{
			return false;
		}
		auto* Route = CastChecked<UMaterialInstanceConstant>(Material->Parent.Get());
		TestEqual(TEXT("Route points to the actual family parent"), Route->Parent->GetPathName(), ParentPath);
		TestFalse(TEXT("MI has no static parameter overrides"), Material->HasStaticParameters());
		TestFalse(TEXT("MI inherits blend mode"), Material->BasePropertyOverrides.bOverride_BlendMode);
		TestFalse(TEXT("MI inherits two sided"), Material->BasePropertyOverrides.bOverride_TwoSided);
		TestFalse(TEXT("MI inherits mask threshold"), Material->BasePropertyOverrides.bOverride_OpacityMaskClipValue);
		TestEqual(TEXT("Route is saved at deterministic package"), Route->GetOutermost()->GetName(), RE2UE::MaterialRoutePackage(Request, RE2UE::DescribeMaterialRoute(Surface)));
		TestTrue(TEXT("Route does not own asset texture overrides"), Route->TextureParameterValues.IsEmpty());
		bool Switch = false;
		FGuid ExpressionGuid;

		TestTrue(TEXT("Opacity selector parameter exists"), Material->GetStaticSwitchParameterValue(FMaterialParameterInfo(TEXT("UseMaskOpacity")), Switch, ExpressionGuid));
		TestEqual(TEXT("ATOC uses mask opacity; grass uses base opacity"), Switch, SampleIndex != 1);
		if (SampleIndex != 1)
		{
			UTexture* Mask = nullptr;
			TestTrue(TEXT("Material MaskMap is bound"), Material->GetTextureParameterValue(FMaterialParameterInfo(TEXT("MaskMap")), Mask));
			const FString MaskPackage = RE2UE::TextureTargetPackage(Request, Sample.Mask, false);
			TestTrue(TEXT("MaskMap points to the imported ATOC texture"), Mask == RE2UE::ExistingAsset(MaskPackage));
			if (auto* Texture = Cast<UTexture2D>(Mask))
			{
				TestFalse(TEXT("Imported ATOC texture is linear"), Texture->SRGB);
			}
			TestTrue(TEXT("Static mask channel selector exists"), Material->GetStaticSwitchParameterValue(FMaterialParameterInfo(TEXT("MaskOpacityAlpha")), Switch, ExpressionGuid));
			TestFalse(TEXT("ATOC opacity reads R, not A"), Switch);
		}
		if (SampleIndex == 1)
		{
			UTexture* Base = nullptr;
			TestTrue(TEXT("Grass BaseMap is bound"), Material->GetTextureParameterValue(FMaterialParameterInfo(TEXT("BaseMap")), Base));
			TestTrue(TEXT("Grass BaseMap points to the imported BaseAlphaMap"), Base == RE2UE::ExistingAsset(RE2UE::TextureTargetPackage(Request, Surface.BaseTexture, true)));
			TestTrue(TEXT("Grass normal packing parameter exists"), Material->GetStaticSwitchParameterValue(FMaterialParameterInfo(TEXT("NormalPacking")), Switch, ExpressionGuid));
			TestEqual(TEXT("Grass NRRT normals use AG packing"), Switch, true);
			TestTrue(TEXT("Grass base opacity parameter exists"), Material->GetStaticSwitchParameterValue(FMaterialParameterInfo(TEXT("UseBaseOpacity")), Switch, ExpressionGuid));
			TestEqual(TEXT("Grass alpha comes from BaseAlphaMap"), Switch, true);
			TestTrue(TEXT("Grass is two sided"), Material->IsTwoSided());
		}
		if (SampleIndex == 2)
		{
			FLinearColor Color;
			TestTrue(TEXT("Hair constant base color parameter exists"), Material->GetVectorParameterValue(FMaterialParameterInfo(TEXT("BaseColor")), Color));
			TestTrue(TEXT("Hair Color_Base survives native material creation"), Color.Equals(FLinearColor(.301960796f, .2f, .152941182f, 1), 1.e-6f));
			TestTrue(TEXT("Hair base texture selector exists"), Material->GetStaticSwitchParameterValue(FMaterialParameterInfo(TEXT("UseBaseMap")), Switch, ExpressionGuid));
			TestEqual(TEXT("Hair uses constant color instead of a nonexistent base map"), Switch, false);
		}
		TestEqual(TEXT("Feather, grass and hair retain masked blending"), Material->GetBlendMode(), SampleIndex == 3 ? BLEND_Opaque : BLEND_Masked);
		if (SampleIndex == 0)
		{
			// Simulate a pre-route MI with its own structural overrides, then reimport.
			auto StaleParameters = Route->GetStaticParameters();
			TestFalse(TEXT("Route owns actual static switches"), StaleParameters.StaticSwitchParameters.IsEmpty());
			FMaterialInstanceBasePropertyOverrides StaleProperties;
			StaleProperties.bOverride_TwoSided = true;
			StaleProperties.TwoSided = !Surface.bTwoSided;
			Material->UpdateStaticPermutation(StaleParameters, StaleProperties);
			Request.bReplaceExisting = true;
			Completed.Reset();
			FREItemResult ReimportResult = Prepared.Result;
			if (!TestTrue(TEXT("Reimport through the route succeeds"), RE2UE::ImportPrepared(Prepared, Request, Completed, ReimportResult)))
			{
				return false;
			}
			Request.bReplaceExisting = false;
			TestTrue(TEXT("Same configuration reuses the existing MR"), Material->Parent == Route);
			TestFalse(TEXT("Reimport clears stale MI static overrides"), Material->HasStaticParameters());
			TestFalse(TEXT("Reimport clears stale MI base overrides"), Material->BasePropertyOverrides.bOverride_TwoSided);
			TestEqual(TEXT("Reimport inherits the route's two-sided setting"), Material->IsTwoSided(), Surface.bTwoSided);
		}
		UObject* MainAsset = RE2UE::ExistingAsset(Result.MainAsset);
		if (Prepared.Mesh.Bones.IsEmpty())
		{
			auto* Mesh = Cast<UStaticMesh>(MainAsset);
			if (!TestNotNull(TEXT("Native static mesh exists"), Mesh))
			{
				return false;
			}
			TestTrue(TEXT("Static renderer binds the selected V2 material"), Mesh->GetStaticMaterials()[MaterialIndex].MaterialInterface == Material);
			TestTrue(TEXT("Static mesh has renderable LOD0 triangles"),
			    Mesh->GetRenderData() && !Mesh->GetRenderData()->LODResources.IsEmpty() && Mesh->GetRenderData()->LODResources[0].GetNumTriangles() > 0);
		}
		else
		{
			auto* Mesh = Cast<USkeletalMesh>(MainAsset);
			if (!TestNotNull(TEXT("Native skeletal mesh exists"), Mesh))
			{
				return false;
			}
			TestTrue(TEXT("Skeletal renderer binds the selected V2 material"), Mesh->GetMaterials()[MaterialIndex].MaterialInterface == Material);
			const auto* Render = Mesh->GetResourceForRendering();
			TestTrue(TEXT("Skeletal mesh has renderable LOD0 triangles"), Render && !Render->LODRenderData.IsEmpty() && Render->LODRenderData[0].GetTotalFaces() > 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOnimushaNpcFaceImportTest, "RE2UE.Materials.OnimushaNpcFace.RealMeshImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOnimushaNpcFaceImportTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("ONIMUSHA");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260209350")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251111100")}};
	FRESourceBinding Binding;
	Binding.Id = Binding.Game = Binding.LibraryId = Library.Id;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_ONIMUSHA_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Onimusha source root is configured"), Binding.Root.IsEmpty())) return false;
	FREAssetEntry Entry;
	Entry.Type = TEXT("mesh");
	Entry.Key = Entry.Path = TEXT("art/model/character/ch0/ch004_00/10/ch004_00_10.mesh");
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Prepare the real NPC head"), Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;

	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/NpcFace_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TSet<FString> Completed;
	FREItemResult Result = Prepared.Result;
	if (!TestTrue(TEXT("Import NPC head"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	auto* Mesh = Cast<USkeletalMesh>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("Skeletal mesh created"), Mesh)) return false;
	const FString SkinName = TEXT("ch004_00_10_skin_Mat");
	const auto* Slot = Mesh->GetMaterials().FindByPredicate([&](const FSkeletalMaterial& M) { return M.MaterialSlotName == FName(*SkinName); });
	if (!TestNotNull(TEXT("Skin slot on the imported mesh"), Slot)) return false;
	const auto* MI = Cast<UMaterialInstanceConstant>(Slot->MaterialInterface);
	if (!TestNotNull(TEXT("Skin slot has an MI"), MI)) return false;
	const auto* MR = Cast<UMaterialInstanceConstant>(MI->Parent.Get());
	if (!TestNotNull(TEXT("MI inherits the route instance"), MR) || !TestNotNull(TEXT("Route has a parent"), MR->Parent.Get())) return false;
	TestEqual(TEXT("Bound mesh material inherits Skin"), MR->Parent->GetName(), FString(TEXT("M_DD2SurfaceV3_Skin")));
	bool bFace = false;
	FGuid Id;
	TestTrue(TEXT("Neutral face switch enabled on the bound MI"), MI->GetStaticSwitchParameterValue(FMaterialParameterInfo(TEXT("UseOnimushaFace")), bFace, Id) && bFace);
	const FString Textures = FPaths::GetPath(Entry.Path) / TEXT("textures");
	for (const auto& Pair : {TPair<FName, FString>(TEXT("BaseMap"), TEXT("ch004_00_10_skin_fw_01_alb.tex")),
	         TPair<FName, FString>(TEXT("PackedMap"), TEXT("ch004_00_10_skin_fw_01_nrm.tex")), TPair<FName, FString>(TEXT("MaskMap"), TEXT("ch004_00_10_skin_rcto.tex"))})
	{
		const bool bColor = Pair.Key == TEXT("BaseMap");
		UTexture* Texture = nullptr;
		if (!TestTrue(TEXT("Bound texture: ") + Pair.Key.ToString(), MI->GetTextureParameterValue(FMaterialParameterInfo(Pair.Key), Texture) && Texture)) return false;
		TestEqual(TEXT("Exact source texture on MI"), Texture->GetOutermost()->GetName(), RE2UE::TextureTargetPackage(Request, Textures / Pair.Value, bColor));
		TestEqual(TEXT("Correct texture color space"), bool(Texture->SRGB), bColor);
	}
	return true;
}
