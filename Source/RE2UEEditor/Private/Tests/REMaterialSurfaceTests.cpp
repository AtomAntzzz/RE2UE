#include "Misc/AutomationTest.h"
#include "Operations/REMaterialSurface.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialSurfaceTest, "RE2UE.Materials.SurfaceSemantics", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialSurfaceTest::RunTest(const FString&)
{
	FREPreparedMaterial Feather;
	Feather.Data.Master = TEXT("MaterialShader/Master/Character_Detail.mmtr");
	Feather.Data.Flags = 134228123;
	Feather.Data.Textures = {
	    {TEXT("BaseDielectricMap"), TEXT("feather_ALBD.tex")}, {TEXT("NormalRoughnessMap"), TEXT("feather_NRMR.tex")}, {TEXT("AlphaTranslucentOcclusionCavityMap"), TEXT("feather_ATOC.tex")}};
	Feather.Data.Parameters = {{TEXT("BaseColor"), {1, 1, 1, 1}}, {TEXT("OcclusionMap_UseSecondaryUV"), {1}}, {TEXT("AlphaTestRef"), {.36f}}};
	RE2UE::DescribeSurface(Feather, 2);
	TestTrue(TEXT("ATOC feather retains masked blend"), Feather.bMasked);
	TestEqual(TEXT("ATOC selected"), Feather.MaskSlot, FString(TEXT("AlphaTranslucentOcclusionCavityMap")));
	TestEqual(TEXT("ATOC opacity uses R"), Feather.Vectors.FindChecked(TEXT("MaskOpacityChannel")), FLinearColor(1, 0, 0, 0));
	TestEqual(TEXT("ATOC AO uses B"), Feather.Vectors.FindChecked(TEXT("MaskAOChannel")), FLinearColor(0, 0, 1, 0));
	TestEqual(TEXT("AO selects secondary UV independently"), Feather.Scalars.FindChecked(TEXT("UseAOUV1")), 1.f);

	FREPreparedMaterial Grass;
	Grass.Data.Master = TEXT("MaterialShader/Master/Env_SwingGrass.mmtr");
	Grass.Data.Flags = 3;
	Grass.Data.Textures = {{TEXT("BaseAlphaMap"), TEXT("grass_ALBA.tex")}, {TEXT("NormalRoughnessTranslucencyMap"), TEXT("grass_NRRT.tex")}};
	RE2UE::DescribeSurface(Grass, 1);
	TestEqual(TEXT("Grass uses alpha from base"), Grass.Scalars.FindChecked(TEXT("UseBaseOpacity")), 1.f);
	TestEqual(TEXT("NRRT uses AG normals and R roughness"), Grass.Scalars.FindChecked(TEXT("NormalPacking")), 1.f);
	TestEqual(TEXT("Grass uses native foliage parent"), Grass.Parent, FString(TEXT("M_DD2SurfaceV3_Foliage")));

	FREPreparedMaterial Hair;
	Hair.Data.Master = TEXT("MaterialShader/Master/Character_Hair.mmtr");
	Hair.Data.Parameters = {{TEXT("Color_Base"), {.3f, .2f, .15f, 1}}, {TEXT("Roughness"), {.6f}}};
	RE2UE::DescribeSurface(Hair, 1);
	TestTrue(TEXT("Hair constant color is a valid input"), Hair.bConstantColor);
	TestEqual(TEXT("Constant color retained"), Hair.Vectors.FindChecked(TEXT("BaseColor")), FLinearColor(.3f, .2f, .15f, 1));
	TestTrue(TEXT("No invented base texture"), Hair.BaseSlot.IsEmpty());

	FREPreparedMaterial Eye;
	Eye.Data.Textures = {{TEXT("BaseMap"), TEXT("eye.tex")}, {TEXT("NormalMap"), TEXT("eye_normal.tex")}};
	RE2UE::DescribeSurface(Eye, 1);
	TestEqual(TEXT("Plain normal maps use RGB"), Eye.Scalars.FindChecked(TEXT("NormalPacking")), 0.f);
	TestEqual(TEXT("Plain normal alpha is not roughness"), Eye.Scalars.FindChecked(TEXT("UsePackedRoughness")), 0.f);
	TestEqual(TEXT("Plain base alpha is not metalness"), Eye.Scalars.FindChecked(TEXT("MetallicFromBase")), 0.f);
	FREPreparedMaterial ACOT;
	FREPreparedMaterial Layer;
	Layer.Data.Textures = {{TEXT("BaseDielectricMap_LM"), TEXT("base.tex")}, {TEXT("NormalRoughnessMap"), TEXT("normal.tex")}};
	Layer.Data.Parameters = {{TEXT("LayerMaterial_UseSecndaryUV"), {1}}, {TEXT("LayerMaterial_Tiling_Offset"), {15, 15, 0, 0}}};
	RE2UE::DescribeSurface(Layer, 2);
	TestEqual(TEXT("Layer base independently selects UV1"), Layer.Scalars.FindChecked(TEXT("UseBaseUV1")), 1.f);
	TestEqual(TEXT("Layer base independently repeats 15 times"), Layer.Vectors.FindChecked(TEXT("BaseUVTilingOffset")), FLinearColor(15, 15, 0, 0));
	TestEqual(TEXT("Main normal keeps UV0"), Layer.Scalars.FindChecked(TEXT("UseUV1")), 0.f);
	TestEqual(TEXT("Main normal keeps original tiling"), Layer.Vectors.FindChecked(TEXT("UVTilingOffset")), FLinearColor(1, 1, 0, 0));
	ACOT.Data.Master = TEXT("Env_Foliage.mmtr");
	ACOT.Data.Textures.Add(TEXT("AlphaCavityOcclusionTranslucentMap"), TEXT("leaf_ACOT.tex"));
	RE2UE::DescribeSurface(ACOT, 1);
	TestEqual(TEXT("ACOT translucency uses alpha, not cavity green"), ACOT.Vectors.FindChecked(TEXT("MaskTranslucencyChannel")), FLinearColor(0, 0, 0, 1));
	FREPreparedMaterial Damage;
	Damage.Data.Textures.Add(TEXT("Alpha_Translucent_Occlusion_Curvature_Map"), TEXT("ch50_001_body3_ATOC.tex"));
	RE2UE::DescribeSurface(Damage, 1);
	TestEqual(TEXT("Observed damage-material ATOC alias uses red opacity"), Damage.Scalars.FindChecked(TEXT("UseMaskOpacity")), 1.f);
	FREPreparedMaterial Wing;
	Wing.Data.Textures.Add(TEXT("NRRA"), TEXT("ch53_010_Tentacle_NRRA.tex"));
	RE2UE::DescribeSurface(Wing, 1);
	TestEqual(TEXT("Observed wing NRRA alias uses packed opacity"), Wing.Scalars.FindChecked(TEXT("UsePackedOpacity")), 1.f);
	TestEqual(TEXT("Observed wing NRRA alias uses AG normal"), Wing.Scalars.FindChecked(TEXT("NormalPacking")), 1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialV3RoutingTest, "RE2UE.Materials.V3FamilyAndUV", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialV3RoutingTest::RunTest(const FString&)
{
	FREPreparedMaterial Bark;
	Bark.Data.Master = TEXT("MaterialShader/Master/Env_SpeedTree_TreeAlphaTest_2.mmtr");
	Bark.Data.Name = TEXT("M_Peeling_Bark_01_Mat");
	RE2UE::DescribeSurface(Bark, 2);
	TestEqual(TEXT("SpeedTree bark is not inferred to be a leaf"), Bark.Parent, FString(TEXT("M_DD2SurfaceV3")));
	FREPreparedMaterial Hair;
	Hair.Data.Master = TEXT("MaterialShader/Master/Character_Hair.mmtr");
	Hair.Data.Parameters.Add(TEXT("BaseDielectricMap_UseSecondaryUV"), {.25f});
	RE2UE::DescribeSurface(Hair, 2);
	TestEqual(TEXT("Hair chooses the hair shading family"), Hair.Parent, FString(TEXT("M_DD2SurfaceV3_Hair")));
	TestEqual(TEXT("Unsupported fractional UV uses an explicit first-UV approximation"), Hair.Scalars.FindRef(TEXT("UseUV1")), 0.f);
	TestTrue(TEXT("Fractional UV loss is reported"), !Hair.SurfaceWarnings.IsEmpty());
	TestEqual(TEXT("Original fractional input remains available"), Hair.Data.Parameters.FindChecked(TEXT("BaseDielectricMap_UseSecondaryUV"))[0], .25f);
	FREPreparedMaterial Decal;
	Decal.Data.Master = TEXT("MaterialShader/Master/Env_Decal.mmtr");
	Decal.Data.Flags = 3;
	RE2UE::DescribeSurface(Decal, 1);
	TestEqual(TEXT("Decal selects the deferred-decal family"), Decal.Parent, FString(TEXT("M_DD2SurfaceV3_Decal")));
	TestTrue(TEXT("Decal preserves the translucent blend required by its domain"), Decal.bTranslucent);
	TestFalse(TEXT("Source mask flags cannot override the decal domain with masked blend"), Decal.bMasked);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialV3LayerTest, "RE2UE.Materials.V3LayerInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialV3LayerTest::RunTest(const FString&)
{
	FREPreparedMaterial M;
	M.Data.Master = TEXT("MaterialShader/Master/Env_Layer_Common_Dirt.mmtr");
	M.Data.Textures = {{TEXT("BaseDielectricMap"), TEXT("base.tex")}, {TEXT("BaseDielectricMap1"), TEXT("second.tex")},
	    {TEXT("NormalRoughnessAlphaMap1"), TEXT("second_nrra.tex")}, {TEXT("LayerDirtOcclusionAlphaMap"), TEXT("layer_ldoa.tex")}};
	M.Data.Parameters = {{TEXT("UV_Tiling1"), {6}}, {TEXT("Layer1_UseSecondaryUV"), {1}}, {TEXT("LDOAMap_UseSecondaryUV"), {0}},
	    {TEXT("LDOA_UseVertexColor"), {1}}, {TEXT("LayerMask_HeightBlend1"), {.25f}}};
	RE2UE::DescribeSurface(M, 2);
	TestEqual(TEXT("First base remains the first layer"), M.BaseSlot, FString(TEXT("BaseDielectricMap")));
	TestEqual(TEXT("Second layer is sampled separately"), M.ExtraTextureSlots.FindRef(TEXT("LayerBaseMap")), FString(TEXT("BaseDielectricMap1")));
	TestEqual(TEXT("Second layer uses its own UV scale"), M.Vectors.FindRef(TEXT("LayerUVTilingOffset")), FLinearColor(6, 6, 0, 0));
	TestEqual(TEXT("Layer UV selects UV1"), M.Scalars.FindRef(TEXT("UseLayerUV1")), 1.f);
	TestEqual(TEXT("Layer mask keeps UV0"), M.Scalars.FindRef(TEXT("UseLayerMaskUV1")), 0.f);
	TestEqual(TEXT("Vertex color replaces texture mask"), M.Scalars.FindRef(TEXT("UseLayerVertexColor")), 1.f);
	TestEqual(TEXT("Height blending is not misread as whole-layer opacity"), M.Scalars.FindRef(TEXT("LayerBlend")), 1.f);
	TestTrue(TEXT("Unimplemented height blend is reported"), !M.SurfaceWarnings.IsEmpty());
	FREPreparedMaterial Variation;
	Variation.Data.Master = TEXT("MaterialShader/Master/Env_ColorVariation.mmtr");
	Variation.Data.Textures = {{TEXT("BaseDielectricMap"), TEXT("base.tex")}, {TEXT("SecondaryBaseMap"), TEXT("variation.tex")},
	    {TEXT("ColorVariationMaskMap"), TEXT("variation_mask.tex")}, {TEXT("WorldColorMaskMap"), TEXT("world_mask.tex")}};
	RE2UE::DescribeSurface(Variation, 1);
	TestEqual(TEXT("Local color variation is enabled"), Variation.Scalars.FindRef(TEXT("UseColorVariation")), 1.f);
	TestEqual(TEXT("Local color mask is not confused with world mask"), Variation.ExtraTextureSlots.FindRef(TEXT("VariationMaskMap")), FString(TEXT("ColorVariationMaskMap")));
	TestTrue(TEXT("Secondary base is sampled in color space"), Variation.ExtraSRGBTextures.Contains(TEXT("VariationBaseMap")));
	TestFalse(TEXT("Mask is linear"), Variation.ExtraSRGBTextures.Contains(TEXT("VariationMaskMap")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialV3SourceTest, "RE2UE.Materials.V3RealSourceAndMissingExtras", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialV3SourceTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Real DD2 source is configured"), Root.IsEmpty())) return false;
	const FString Relative = TEXT("character/_kit/_equipment/backpack/backpack_500/backpack_500_m_00.mdf2.51");
	TArray<uint8> Bytes;
	TArray<FREMaterial> Materials;
	FString Error;
	const FString Source = Root / TEXT("natives/stm") / Relative;
	if (!TestTrue(TEXT("Read representative recolor MDF"), FFileHelper::LoadFileToArray(Bytes, *Source)) ||
	    !TestTrue(TEXT("Parse representative recolor MDF"), RE2UE::ReadMdf(Bytes, Source, Materials, Error))) return false;
	const FREMaterial* Found = Materials.FindByPredicate([](const FREMaterial& M) { return M.Name == TEXT("tentC_mat"); });
	if (!TestNotNull(TEXT("Representative recolor slot exists"), Found)) return false;
	FREPreparedMaterial M;
	M.Data = *Found;
	RE2UE::DescribeSurface(M, 2);
	TestEqual(TEXT("Actual recolor mask selected"), M.ExtraTextureSlots.FindRef(TEXT("RecolorMaskMap")), FString(TEXT("ColorMaskDieletricMap_1")));
	TestEqual(TEXT("Actual detail input enabled"), M.Scalars.FindRef(TEXT("UseDetail")), 1.f);
	TestEqual(TEXT("Actual detail tiling retained"), M.Vectors.FindRef(TEXT("DetailUVTilingOffset")), FLinearColor(5, 5, 0, 0));
	TestEqual(TEXT("Actual color zero retained"), M.Vectors.FindRef(TEXT("RecolorColor0")), FLinearColor(.1019607857f, .0784313753f, .0313725509f, 1));
	struct FSample { const TCHAR* Path; const TCHAR* Material; const TCHAR* Parent; const TCHAR* Extra; };
	const FSample Samples[] = {
	    {TEXT("appdata/extracontents/contents_0014/nrddata/field/env_262/event_105_262_lod1.mdf2.51"), TEXT("262_sm33_002_Mat"), TEXT("M_DD2SurfaceV3_Layered"), TEXT("LayerBaseMap")},
	    {TEXT("environment/props/sm3x/sm31/sm31_065/sm31_065_00.mdf2.51"), TEXT("tx_188"), TEXT("M_DD2SurfaceV3"), TEXT("VariationBaseMap")},
	    {TEXT("character/_kit/_equipment/helm/056/helm_056_f.mdf2.51"), TEXT("hair_mat"), TEXT("M_DD2SurfaceV3_Hair"), TEXT("")},
	    {TEXT("appsystem/charaedit/ch000/material/runtime/head_runtime_beastman.mdf2.51"), TEXT("l_eye_mat"), TEXT("M_DD2SurfaceV3_Eye"), TEXT("IrisMaskMap")}};
	for (const auto& Sample : Samples)
	{
		const FString Path = Root / TEXT("natives/stm") / Sample.Path;
		TArray<uint8> SampleBytes;
		TArray<FREMaterial> SampleMaterials;
		if (!TestTrue(TEXT("Read actual MDF: ") + Path, FFileHelper::LoadFileToArray(SampleBytes, *Path)) ||
		    !TestTrue(TEXT("Parse actual MDF: ") + Path, RE2UE::ReadMdf(SampleBytes, Path, SampleMaterials, Error))) return false;
		const auto* SampleSource = SampleMaterials.FindByPredicate([&](const FREMaterial& Value) { return Value.Name == Sample.Material; });
		if (!TestNotNull(TEXT("Actual material slot exists"), SampleSource)) return false;
		FREPreparedMaterial SamplePrepared;
		SamplePrepared.Data = *SampleSource;
		RE2UE::DescribeSurface(SamplePrepared, 2);
		TestEqual(TEXT("Actual source routes to its surface family"), SamplePrepared.Parent, FString(Sample.Parent));
		if (*Sample.Extra) TestTrue(TEXT("Actual extra input is consumed"), SamplePrepared.ExtraTextureSlots.Contains(FName(Sample.Extra)));
	}
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/V3MissingExtras") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const FString Target = Binding.Root / TEXT("natives/stm") / Relative;
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Target), true);
	if (!TestTrue(TEXT("Copy isolated MDF without textures"), FFileHelper::SaveArrayToFile(Bytes, *Target))) return false;
	FREAssetEntry Entry;
	Entry.Type = TEXT("mdf2");
	Entry.Key = Entry.Path = Relative.LeftChop(3);
	const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
	TestEqual(TEXT("Missing extra inputs do not reject material preparation"), Prepared.Result.Outcome, EREItemOutcome::Validated);
	const auto* PreparedM = Prepared.Materials.FindByPredicate([](const FREPreparedMaterial& Value) { return Value.Data.Name == TEXT("tentC_mat"); });
	if (!TestNotNull(TEXT("Material survives missing extra textures"), PreparedM)) return false;
	TestEqual(TEXT("Missing detail disables detail branch"), PreparedM->Scalars.FindRef(TEXT("UseDetail")), 0.f);
	TestEqual(TEXT("Missing recolor mask disables recolor branch"), PreparedM->Scalars.FindRef(TEXT("UseRecolor")), 0.f);
	TestTrue(TEXT("Missing sources reported"), Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("MissingSurfaceEffect"); }));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const auto& Sample = Samples[Index];
		const FString SampleTarget = Binding.Root / TEXT("natives/stm") / Sample.Path;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(SampleTarget), true);
		if (!TestEqual(TEXT("Copy layered/variation MDF without textures"), IFileManager::Get().Copy(*SampleTarget, *(Root / TEXT("natives/stm") / Sample.Path)), COPY_OK)) return false;
		Entry.Key = Entry.Path = FString(Sample.Path).LeftChop(3);
		const auto Missing = RE2UE::Prepare(Library, Entry, Binding, false);
		TestEqual(TEXT("Missing effect textures preserve preparation"), Missing.Result.Outcome, EREItemOutcome::Validated);
		const auto* Value = Missing.Materials.FindByPredicate([&](const FREPreparedMaterial& Material) { return Material.Data.Name == Sample.Material; });
		if (!TestNotNull(TEXT("Layered/variation material survives"), Value)) return false;
		TestEqual(TEXT("Missing texture disables complete effect"), Value->Scalars.FindRef(Index == 0 ? TEXT("UseLayer") : TEXT("UseColorVariation")), 0.f);
	}
	return true;
}
