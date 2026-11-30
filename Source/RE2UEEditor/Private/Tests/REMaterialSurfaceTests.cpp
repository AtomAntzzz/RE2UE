#include "Misc/AutomationTest.h"
#include "Operations/REMaterialSurface.h"
#include "Import/REMaterialRoute.h"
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

	FREPreparedMaterial ConstantMetal;
	ConstantMetal.Data.Parameters.Add(TEXT("Metallic"), {.8f});
	ConstantMetal.Data.Parameters.Add(TEXT("OcclusionMap_UseSecondaryUV"), {1});
	TestFalse(TEXT("An unused AO selector does not report a missing channel"), RE2UE::DescribeSurface(ConstantMetal, 1));
	FREItemResult ConstantResult;
	RE2UE::FinalizeMaterialInputs(ConstantMetal, ConstantResult);
	TestEqual(TEXT("A textureless material retains its authored metallic value"), ConstantMetal.Scalars.FindChecked(TEXT("Metallic")), .8f);
	TestFalse(TEXT("An ordinary material requires no hair alpha override"), ConstantMetal.Scalars.Contains(TEXT("UseWildsHairAlpha")));

	FREPreparedMaterial Swapped;
	Swapped.Data.Master = TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_1Layer_Dirt.mmtr");
	Swapped.Data.Textures.Add(TEXT("LayerMaskOcclusionMap"), TEXT("mask.tex"));
	Swapped.Data.Parameters = {{TEXT("UV_Switch"), {1}}, {TEXT("LayerMask_Use_SecondaryUV"), {1}}, {TEXT("Occlusion_Use_SecondaryUV"), {1}}};
	TestFalse(TEXT("A swapped UV1 selector resolves to UV0"), RE2UE::DescribeSurface(Swapped, 1));
	Swapped.Data.Parameters[TEXT("LayerMask_Use_SecondaryUV")] = {0};
	TestTrue(TEXT("A swapped UV0 selector requires UV1"), RE2UE::DescribeSurface(Swapped, 1));
	TestEqual(TEXT("The fallback UV is UV0"), Swapped.Scalars.FindChecked(TEXT("PragMaskUV")), 0.f);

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
	FREPreparedMaterial Wilds;
	Wilds.Data.Master = TEXT("MaterialShader/Variation/Base_ATOS.mmtr");
	Wilds.Data.Flags = 3;
	Wilds.Data.Textures.Add(TEXT("AlphaTranslucentOcclusionSSSMap"), TEXT("surface_ATOS.tex"));
	RE2UE::DescribeSurface(Wilds, 1);
	TestEqual(TEXT("Observed ATOS slot is retained"), Wilds.MaskSlot, FString(TEXT("AlphaTranslucentOcclusionSSSMap")));
	TestEqual(TEXT("ATOS opacity is active"), Wilds.Scalars.FindChecked(TEXT("UseMaskOpacity")), 1.f);
	TestEqual(TEXT("ATOS opacity reads red"), Wilds.Vectors.FindChecked(TEXT("MaskOpacityChannel")), FLinearColor(1, 0, 0, 0));
	TestEqual(TEXT("ATOS occlusion is active"), Wilds.Scalars.FindChecked(TEXT("UseMaskAO")), 1.f);
	TestEqual(TEXT("ATOS occlusion reads blue"), Wilds.Vectors.FindChecked(TEXT("MaskAOChannel")), FLinearColor(0, 0, 1, 0));
	FREPreparedMaterial Pragmata;
	Pragmata.Data.Master = TEXT("MaterialShader/MasterMaterial/Master/Character/Character_Detail_DirtDamage_12weight.mmtr");
	Pragmata.Data.Textures.Add(TEXT("ATOCorASOC"), TEXT("ch0000_00_Fabric_STOC.tex"));
	Pragmata.Data.Parameters.Add(TEXT("Use_STOC"), {1});
	RE2UE::DescribeSurface(Pragmata, 1);
	TestEqual(TEXT("STOC scattering red is not interpreted as opacity"), Pragmata.Scalars.FindChecked(TEXT("UseMaskOpacity")), 0.f);
	TestEqual(TEXT("STOC retains blue occlusion"), Pragmata.Scalars.FindChecked(TEXT("UseMaskAO")), 1.f);
	Wilds.Data.Textures.Add(TEXT("BaseAlphaMap"), TEXT("surface_ALBA.tex"));
	RE2UE::DescribeSurface(Wilds, 1);
	TestEqual(TEXT("Explicit base alpha keeps opacity ownership when ATOS is also present"), Wilds.Scalars.FindChecked(TEXT("UseBaseOpacity")), 1.f);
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
	FREPreparedMaterial WildsSkin;
	WildsSkin.Data.Master = TEXT("MaterialShader/Variation/Base_ATOS_SkinEdit_VFX.mmtr");
	WildsSkin.Data.Textures.Add(TEXT("AlphaTranslucentOcclusionSSSMap"), TEXT("skin_ATOS.tex"));
	WildsSkin.Data.Parameters = {{TEXT("SSSProfile"), {1}}, {TEXT("SSSParam"), {.5f}}, {TEXT("RoughnessParam"), {.7f}}};
	RE2UE::DescribeSurface(WildsSkin, 1);
	TestEqual(TEXT("Wilds profile one selects skin"), WildsSkin.Parent, FString(TEXT("M_DD2SurfaceV3_Skin")));
	TestEqual(TEXT("Wilds source SSS factor retained"), WildsSkin.Scalars.FindChecked(TEXT("SubsurfaceStrength")), .5f);
	TestEqual(TEXT("Wilds SSS factor multiplies ATOS alpha"), WildsSkin.Vectors.FindChecked(TEXT("MaskTranslucencyChannel")), FLinearColor(0, 0, 0, 1));
	TestEqual(TEXT("Wilds packed roughness scale retained"), WildsSkin.Scalars.FindChecked(TEXT("RoughnessScale")), .7f);
	FREPreparedMaterial OnimushaLeaf;
	OnimushaLeaf.Data.Master = TEXT("MaterialShader/Master/Environment/Variation/V_Env_SpeedTree_Leaf.mmtr");
	OnimushaLeaf.Data.Textures = {{TEXT("NormalRoughnessTranslucentMap"), TEXT("leaf_NRRT.tex")}, {TEXT("AlphaMap"), TEXT("leaf_alpha.tex")}};
	OnimushaLeaf.Data.Parameters = {{TEXT("TranslucentScale"), {.6f}}, {TEXT("RoughnessScale"), {.8f}}};
	RE2UE::DescribeSurface(OnimushaLeaf, 1);
	TestEqual(TEXT("Observed Onimusha leaf inputs select foliage"), OnimushaLeaf.Parent, FString(TEXT("M_DD2SurfaceV3_Foliage")));
	TestEqual(TEXT("Onimusha leaf source transmission scale retained"), OnimushaLeaf.Scalars.FindChecked(TEXT("SubsurfaceStrength")), .6f);
	TestEqual(TEXT("Onimusha source roughness scale retained"), OnimushaLeaf.Scalars.FindChecked(TEXT("RoughnessScale")), .8f);
	FREPreparedMaterial WildsRiver;
	WildsRiver.Data.Master = TEXT("MaterialShader/Variation/VFX_River_RoughTransparent.mmtr");
	WildsRiver.Data.Textures.Add(TEXT("FlowMap"), TEXT("river_flow.tex"));
	WildsRiver.Data.Parameters.Add(TEXT("ShallowWaterColor"), {.3f, .2f, .1f, 1});
	RE2UE::DescribeSurface(WildsRiver, 1);
	TestEqual(TEXT("Observed VFX River is water rather than an unlit effect"), WildsRiver.Parent, FString(TEXT("M_DD2SurfaceV3_Water")));
	TestTrue(TEXT("Water retains translucent family"), WildsRiver.bTranslucent);
	TestEqual(TEXT("Static water approximation retains source shallow color"), WildsRiver.Vectors.FindChecked(TEXT("BaseColor")), FLinearColor(.3f, .2f, .1f, 1));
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
	FREPreparedMaterial Lymo;
	Lymo.Data.Master = TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_2Layer_Common_Dirt.mmtr");
	Lymo.Data.Textures = {{TEXT("BaseAlphaMap"), TEXT("unique_ALBA.tex")}, {TEXT("NormalRoughnessCavityMap"), TEXT("unique_NRRC.tex")},
	    {TEXT("BaseDielectricMapBase"), TEXT("foundation_ALBD.tex")}, {TEXT("NormalRoughnessCavityMapBase"), TEXT("foundation_NRRC.tex")},
	    {TEXT("BaseDielectricMap1"), TEXT("layer_ALBD.tex")}, {TEXT("NormalRoughnessCavityMap1"), TEXT("layer_NRRC.tex")},
	    {TEXT("LayerMaskOcclusionMap"), TEXT("surface_LYMO.tex")}};
	Lymo.Data.Parameters = {{TEXT("UV_Tiling"), {5}}, {TEXT("UV_Tiling1"), {4}}, {TEXT("LayerMask_Use_SecondaryUV"), {1}}};
	RE2UE::DescribeSurface(Lymo, 2);
	TestEqual(TEXT("LYMO has a layered family"), Lymo.Parent, FString(TEXT("M_DD2SurfaceV3_Layered")));
	TestEqual(TEXT("LYMO retains the unique base rather than replacing it with layer one"), Lymo.BaseSlot, FString(TEXT("BaseAlphaMap")));
	TestEqual(TEXT("LYMO blue foundation is present"), Lymo.ExtraTextureSlots.FindRef(TEXT("LayerFoundationBaseMap")), FString(TEXT("BaseDielectricMapBase")));
	TestEqual(TEXT("LYMO red layer is present"), Lymo.ExtraTextureSlots.FindRef(TEXT("LayerBaseMap")), FString(TEXT("BaseDielectricMap1")));
	TestEqual(TEXT("Unobserved green layer is disabled"), Lymo.Scalars.FindRef(TEXT("UseLayer2")), 0.f);
	TestEqual(TEXT("Foundation has its own tiling"), Lymo.Vectors.FindRef(TEXT("LayerFoundationUVTilingOffset")), FLinearColor(5, 5, 0, 0));
	TestEqual(TEXT("Red layer has its own tiling"), Lymo.Vectors.FindRef(TEXT("LayerUVTilingOffset")), FLinearColor(4, 4, 0, 0));
	TestEqual(TEXT("Unique surface UV is unscaled"), Lymo.Vectors.FindRef(TEXT("UVTilingOffset")), FLinearColor(1, 1, 0, 0));
	TestEqual(TEXT("LYMO alpha provides occlusion"), Lymo.Scalars.FindRef(TEXT("UseLayerMaskOcclusion")), 1.f);
	FREPreparedMaterial TiledOnly;
	TiledOnly.Data = Lymo.Data;
	TiledOnly.Data.Master = TEXT("Env_2Layer_Dirt.mmtr");
	TiledOnly.Data.Textures.Remove(TEXT("BaseAlphaMap"));
	TiledOnly.Data.Textures.Remove(TEXT("NormalRoughnessCavityMap"));
	RE2UE::DescribeSurface(TiledOnly, 2);
	TestEqual(TEXT("No unique surface: foundation is the base"), TiledOnly.BaseSlot, FString(TEXT("BaseDielectricMapBase")));
	TestEqual(TEXT("No unique surface: foundation normal is the base"), TiledOnly.NormalSlot, FString(TEXT("NormalRoughnessCavityMapBase")));
	TestEqual(TEXT("No unique surface: no foundation blend over white"), TiledOnly.Scalars.FindChecked(TEXT("UseLayerFoundation")), 0.f);
	TestFalse(TEXT("No duplicated foundation texture"), TiledOnly.ExtraTextureSlots.Contains(TEXT("LayerFoundationBaseMap")));
	TestEqual(TEXT("Foundation retains tiling as the primary surface"), TiledOnly.Vectors.FindChecked(TEXT("BaseUVTilingOffset")), FLinearColor(5, 5, 0, 0));
	TestEqual(TEXT("Foundation UV selection is independent of mask UV"), TiledOnly.Scalars.FindChecked(TEXT("UseBaseUV1")), 0.f);
	TestEqual(TEXT("Extra layer remains enabled"), TiledOnly.Scalars.FindChecked(TEXT("UseLayer")), 1.f);
	for (const auto& Extra : Lymo.ExtraTextureSlots)
		if (Extra.Key != TEXT("LayerMaskMap")) Lymo.ExtraTextures.Add(Extra.Key, TEXT("PreparedTexture"));
	FREItemResult Result;
	RE2UE::FinalizeMaterialInputs(Lymo, Result);
	TestEqual(TEXT("Missing shared mask disables foundation"), Lymo.Scalars.FindRef(TEXT("UseLayerFoundation")), 0.f);
	TestEqual(TEXT("Missing shared mask disables red layer"), Lymo.Scalars.FindRef(TEXT("UseLayer")), 0.f);
	TestEqual(TEXT("Missing shared mask disables mask occlusion"), Lymo.Scalars.FindRef(TEXT("UseLayerMaskOcclusion")), 0.f);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREObservedFoliageProfilesTest, "RE2UE.Operations.ObservedFoliageProfiles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREObservedFoliageProfilesTest::RunTest(const FString&)
{
	struct FProfile { const TCHAR* Master; const TCHAR* Normal; const TCHAR* Strength; };
	const FProfile Profiles[] = {
		{TEXT("Base_UniqueAlpha_NRRT_SpeedTree"), TEXT("NormalRoughnessTranlucentMap"), TEXT("TranslucentParam")},
		{TEXT("V_Env_Snow_SpeedTree_Leaf"), TEXT("NormalRoughnessTranslucentMap"), TEXT("TranslucentScale")},
		{TEXT("Env_SpeedTree_AlphaTest_Swing"), TEXT("NormalRoughnessTranslucencyMap"), TEXT("TLS_Intensity")}};
	for (const auto& Profile : Profiles)
	{
		FREPreparedMaterial Material;
		Material.Data.Master = FString(Profile.Master) + TEXT(".mmtr");
		Material.Data.Textures.Add(Profile.Normal, TEXT("actual_NRRT.tex"));
		Material.Data.Parameters.Add(Profile.Strength, {.7f});
		RE2UE::DescribeSurface(Material, 1);
		TestEqual(TEXT("Observed transmissive SpeedTree routes to foliage"), Material.Parent, FString(TEXT("M_DD2SurfaceV3_Foliage")));
		TestEqual(TEXT("NRRT alias retains packed normal channel convention"), Material.Scalars.FindChecked(TEXT("NormalPacking")), 1.f);
		TestEqual(TEXT("NRRT blue transmission is consumed"), Material.Scalars.FindChecked(TEXT("UsePackedTranslucency")), 1.f);
		TestEqual(TEXT("Source transmission intensity retained"), Material.Scalars.FindChecked(TEXT("SubsurfaceStrength")), .7f);
		FREPreparedMaterial Bark;
		Bark.Data.Master = Material.Data.Master;
		Bark.Data.Textures.Add(TEXT("NormalRoughnessOcclusionMap"), TEXT("bark_NRRO.tex"));
		RE2UE::DescribeSurface(Bark, 1);
		TestEqual(TEXT("SpeedTree without transmission evidence stays ordinary"), Bark.Parent, FString(TEXT("M_DD2SurfaceV3")));
	}
	FREPreparedMaterial MSDF;
	MSDF.Data.Master = TEXT("V_Env_SpeedTree_MSDF.mmtr");
	MSDF.Data.Textures = {{TEXT("MSDFMap"), TEXT("leaf_MSDF.tex")}, {TEXT("NormalRoughnessTranslucentMap"), TEXT("leaf_NRRT.tex")}};
	MSDF.Data.Parameters.Add(TEXT("UseMSDF"), {1});
	RE2UE::DescribeSurface(MSDF, 1);
	TestEqual(TEXT("Actual MSDF slot supplies opacity"), MSDF.MaskSlot, FString(TEXT("MSDFMap")));
	TestEqual(TEXT("Median MSDF decoder is active"), MSDF.Scalars.FindChecked(TEXT("UseMaskMSDF")), 1.f);
	TestEqual(TEXT("MSDF opacity sampling is active"), MSDF.Scalars.FindChecked(TEXT("UseMaskOpacity")), 1.f);
	FREPreparedMaterial Disabled;
	Disabled.Data = MSDF.Data;
	Disabled.Data.Parameters[TEXT("UseMSDF")][0] = 0;
	RE2UE::DescribeSurface(Disabled, 1);
	TestEqual(TEXT("Source switch wins over filename spelling"), Disabled.Scalars.FindChecked(TEXT("UseMaskMSDF")), 0.f);
	FREItemResult MissingMask;
	RE2UE::FinalizeMaterialInputs(MSDF, MissingMask);
	TestEqual(TEXT("Missing MSDF mask disables the whole opacity decoder"), MSDF.Scalars.FindChecked(TEXT("UseMaskMSDF")), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREObservedShaderProfilesTest, "RE2UE.Operations.ObservedShaderProfiles", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREObservedShaderProfilesTest::RunTest(const FString&)
{
	FREPreparedMaterial Detail;
	Detail.Data.Master = TEXT("V_Env_Base_Detail2Layer.mmtr");
	Detail.Data.Textures = {{TEXT("DetailMaskMap"), TEXT("mask.tex")}, {TEXT("Detail_ALBD_R"), TEXT("color.tex")}, {TEXT("Detail_NRRH_R"), TEXT("normal.tex")}};
	Detail.Data.Parameters = {{TEXT("Use_Detail_R"), {1}}, {TEXT("Detail_R_Tiling"), {7}}, {TEXT("Detail_R_Color"), {.2f, .3f, .4f, .8f}}, {TEXT("Use_DetailUVChange"), {1}}};
	RE2UE::DescribeSurface(Detail, 2);
	TestEqual(TEXT("Observed Detail2Layer selects native layered family"), Detail.Parent, FString(TEXT("M_DD2SurfaceV3_Layered")));
	TestEqual(TEXT("Centered source UV tiling retained"), Detail.Vectors.FindChecked(TEXT("SourceDetailRUVTilingOffset")), FLinearColor(7, 7, -3, -3));
	TestEqual(TEXT("Detail mask selects observed secondary UV"), Detail.Scalars.FindChecked(TEXT("UseSourceDetailMaskUV1")), 1.f);
	TestEqual(TEXT("Detail tint alpha is retained as blend strength"), Detail.Vectors.FindChecked(TEXT("SourceDetailRColor")).A, .8f);
	FREPreparedMaterial Disabled;
	Disabled.Data = Detail.Data;
	Disabled.Data.Parameters[TEXT("Use_Detail_R")][0] = 0;
	RE2UE::DescribeSurface(Disabled, 2);
	TestEqual(TEXT("Disabled source layer leaves ordinary surface"), Disabled.Parent, FString(TEXT("M_DD2SurfaceV3")));
	FREItemResult MissingDetail;
	RE2UE::FinalizeMaterialInputs(Detail, MissingDetail);
	TestEqual(TEXT("Missing detail texture disables the complete source effect"), Detail.Scalars.FindChecked(TEXT("UseSourceDetail")), 0.f);

	FREPreparedMaterial Eye;
	Eye.Data.Master = TEXT("EyeballShader_Master.mmtr");
	Eye.Data.Textures = {{TEXT("IrisBaseMap"), TEXT("iris.tex")}, {TEXT("ScleraMap"), TEXT("veins.tex")}};
	Eye.Data.Parameters = {{TEXT("IrisRadius"), {.62f}}, {TEXT("IrisRotation"), {90}}, {TEXT("Layer1Rotation"), {180}}, {TEXT("Roughness"), {.01f}}};
	RE2UE::DescribeSurface(Eye, 2);
	TestEqual(TEXT("Observed split iris/sclera source routes to eye"), Eye.Parent, FString(TEXT("M_DD2SurfaceV3_Eye")));
	TestTrue(TEXT("Iris degrees become a rotation matrix"), Eye.Vectors.FindChecked(TEXT("PragEyeRotation")).Equals(FLinearColor(0, 1, 0, 0), .00001f));
	TestEqual(TEXT("Vein rotation uses UV cycles"), Eye.Scalars.FindChecked(TEXT("PragEyeLayer1Rotation")), .5f);
	FREItemResult MissingEye;
	RE2UE::FinalizeMaterialInputs(Eye, MissingEye);
	TestEqual(TEXT("Missing eye source disables composition"), Eye.Scalars.FindChecked(TEXT("UsePragmataEye")), 0.f);

	FREPreparedMaterial Unlit;
	Unlit.Data.Master = TEXT("VFX_Default_Simple.mmtr");
	Unlit.Data.Textures.Add(TEXT("EmissiveMap"), TEXT("weakness.tex"));
	Unlit.Data.Parameters.Add(TEXT("EmissiveIntensity"), {300});
	RE2UE::DescribeSurface(Unlit, 1);
	TestEqual(TEXT("Source emission intensity is not silently zeroed"), Unlit.Scalars.FindChecked(TEXT("EmissiveStrength")), 300.f);
	TestEqual(TEXT("Emission-only shader adds no constant white diffuse term"), Unlit.Scalars.FindChecked(TEXT("UseEmissionOnly")), 1.f);
	FREPreparedMaterial WildsUnlit;
	WildsUnlit.Data.Master = TEXT("M_LP_Unlit.mmtr");
	WildsUnlit.Data.Textures.Add(TEXT("EmissiveMap"), TEXT("screen.tex"));
	WildsUnlit.Data.Parameters = {{TEXT("Emissive_Intensity"), {1}}, {TEXT("Tiling_U"), {2}}, {TEXT("Tiling_V"), {3}}};
	RE2UE::DescribeSurface(WildsUnlit, 1);
	TestEqual(TEXT("MHW light shader is also emission-only"), WildsUnlit.Scalars.FindChecked(TEXT("UseEmissionOnly")), 1.f);
	TestEqual(TEXT("MHW light UV scales retain their exact source names"), WildsUnlit.Vectors.FindChecked(TEXT("UVTilingOffset")), FLinearColor(2, 3, 0, 0));
	FREPreparedMaterial WildsSurface;
	WildsSurface.Data.Master = TEXT("Base_simple.mmtr");
	WildsSurface.Data.Textures.Add(TEXT("NormalRoughnessOcclusionMap"), TEXT("surface_NRRO.tex"));
	WildsSurface.Data.Parameters.Add(TEXT("UseAOSecondaryUV"), {1});
	RE2UE::DescribeSurface(WildsSurface, 2);
	TestEqual(TEXT("Observed MHW Base_simple NRRO uses source octahedral normal"), WildsSurface.Scalars.FindChecked(TEXT("UseSourceOctNormal")), 1.f);
	TestEqual(TEXT("Observed MHW NRRO AO uses its independent UV1 selector"), WildsSurface.Scalars.FindChecked(TEXT("UseAOUV1")), 1.f);
	TestTrue(TEXT("An active Wilds AO UV1 request reports a missing channel"), RE2UE::DescribeSurface(WildsSurface, 1));
	TestEqual(TEXT("Actual one-UV mesh still constrains its material selection"), WildsSurface.Scalars.FindChecked(TEXT("UseAOUV1")), 0.f);

	FREPreparedMaterial VolumeDecal;
	VolumeDecal.Data.Master = TEXT("MaterialShader/Variation/VolumeDecal_Base.mmtr");
	VolumeDecal.Data.Textures.Add(TEXT("NormalRoughnessHeightMap"), TEXT("decal_nrrh.tex"));
	RE2UE::DescribeSurface(VolumeDecal, 1);
	TestEqual(TEXT("Wilds volume decal binds its packed source"), VolumeDecal.NormalSlot, FString(TEXT("NormalRoughnessHeightMap")));
	TestEqual(TEXT("Volume decal uses the G/A octahedral normal"), VolumeDecal.Scalars.FindRef(TEXT("UseSourceOctNormal")), 1.f);
	TestEqual(TEXT("Volume decal takes roughness from R"), VolumeDecal.Scalars.FindRef(TEXT("NormalPacking")), 1.f);
	TestEqual(TEXT("Volume decal enables packed roughness"), VolumeDecal.Scalars.FindRef(TEXT("UsePackedRoughness")), 1.f);
	VolumeDecal.Data.Textures.Add(TEXT("BaseAlphaMap"), TEXT("Art/Library/Light/LightPostLibrary/LP_Assets/Texture/Check/LP_NullWhite.tex"));
	VolumeDecal.Data.Parameters.Add(TEXT("Use_Multiply_BaseColor"), {1});
	VolumeDecal.Data.Parameters.Add(TEXT("ColorParam"), {1, 1, 1, 1});
	RE2UE::DescribeSurface(VolumeDecal, 1);
	TestEqual(TEXT("Neutral multiplication preserves receiver color"), VolumeDecal.Parent, FString(TEXT("M_DD2SurfaceV3_DecalNormalRoughness")));
	VolumeDecal.Data.Parameters[TEXT("ColorParam")][0] = .5f;
	RE2UE::DescribeSurface(VolumeDecal, 1);
	TestEqual(TEXT("Tinted decal keeps its color output"), VolumeDecal.Parent, FString(TEXT("M_DD2SurfaceV3_Decal")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREWildsItemSurfaceTest, "RE2UE.Operations.WildsItemSurface", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREWildsItemSurfaceTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT")) / TEXT("natives/stm/art/model/item");
	struct FSample { const TCHAR* File; const TCHAR* Slot; FLinearColor Color; float Strength; };
	const FSample Samples[] = {
	    {TEXT("it01/00/0025/it0100_0025_0"), TEXT("lambert"), FLinearColor(161/255.f, 165/255.f, 219/255.f, 1), 6},
	    {TEXT("it01/00/0025/it0100_0025_0"), TEXT("lambert2"), FLinearColor::White, 4},
	    {TEXT("it01/00/0025/it0100_0025_1"), TEXT("lambert"), FLinearColor(195/255.f, 230/255.f, 254/255.f, 1), 6},
	    {TEXT("it01/00/0025/it0100_0025_1"), TEXT("lambert3"), FLinearColor(187/255.f, 190/255.f, 159/255.f, 1), 4},
	    {TEXT("it48/00/0037/it4800_0037_0"), TEXT("lambert3"), FLinearColor::White, 60},
	    {TEXT("it00/00/0000/it0000_0000_0"), TEXT("lambert3"), FLinearColor::White, 1}};
	for (const FSample& Sample : Samples)
	{
		const FString Path = (Root / Sample.File) + TEXT(".mdf2.45");
		TArray<uint8> Bytes;
		TArray<FREMaterial> Materials;
		FString Error;
		if (!TestTrue(Path, FFileHelper::LoadFileToArray(Bytes, *Path)) ||
		    !TestTrue(Path, RE2UE::ReadMdf(Bytes, Path, Materials, Error))) return false;
		const auto* Slot = Materials.FindByPredicate([&](const FREMaterial& M) { return M.Name == Sample.Slot; });
		if (!TestNotNull(Path + TEXT(" ") + Sample.Slot, Slot)) return false;
		FREPreparedMaterial M;
		M.Data = *Slot;
		RE2UE::DescribeSurface(M, 2);
		TestTrue(TEXT("MDF emission tint"), M.Vectors.FindRef(TEXT("EmissiveColor")).Equals(Sample.Color));
		TestEqual(TEXT("Static emission gain"), M.Scalars.FindRef(TEXT("EmissiveStrength")), Sample.Strength);
		TestEqual(TEXT("NRRO octahedral decoding"), M.Scalars.FindRef(TEXT("UseSourceOctNormal")), 1.f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPragmataEnvironmentNormalsTest, "RE2UE.Operations.PragmataEnvironmentNormals", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPragmataEnvironmentNormalsTest::RunTest(const FString&)
{
	const FString Prefix = TEXT("MaterialShader/MasterMaterial/Master/Environment/");
	for (const TCHAR* Name : {TEXT("Env_Default"), TEXT("Env_1Layer_Dirt"), TEXT("Env_2Layer_Common_Dirt")})
	{
		FREPreparedMaterial Material;
		Material.Data.Master = Prefix + Name + TEXT(".mmtr");
		Material.Data.Textures = {{TEXT("BaseDielectricMap"), TEXT("surface_ALBD.tex")}, {TEXT("NormalRoughnessCavityMap"), TEXT("surface_NRRC.tex")}};
		if (FCString::Strcmp(Name, TEXT("Env_Default")) != 0)
		{
			Material.Data.Textures.Remove(TEXT("BaseDielectricMap"));
			Material.Data.Textures.Add(TEXT("BaseDielectricMapBase"), TEXT("metal_ALBD.tex"));
			Material.Data.Textures.Add(TEXT("NormalRoughnessCavityMapBase"), TEXT("metal_NRRC.tex"));
			Material.Data.Textures.Add(TEXT("LayerMaskOcclusionMap"), TEXT("surface_LYMO.tex"));
			Material.Data.Parameters = {{TEXT("BaseLayer_Use_SecondaryUV"), {0}}, {TEXT("LayerMask_Use_SecondaryUV"), {1}}};
			if (FCString::Strcmp(Name, TEXT("Env_2Layer_Common_Dirt")) == 0)
			{
				Material.Data.Textures.Add(TEXT("BaseAlphaMap"), TEXT("surface_ALBA.tex"));
				Material.Data.Textures.Add(TEXT("BaseDielectricMap1"), TEXT("paint_ALBD.tex"));
				Material.Data.Textures.Add(TEXT("NormalRoughnessCavityMap1"), TEXT("paint_NRRC.tex"));
			}
		}
		RE2UE::DescribeSurface(Material, 2);
		TestEqual(FString(Name) + TEXT(" uses observed NRRC signed-square octahedral normals"), Material.Scalars.FindRef(TEXT("UseSourceOctNormal")), 1.f);
		if (FCString::Strcmp(Name, TEXT("Env_Default")) != 0)
		{
			TestEqual(TEXT("Normal correction retains the independent LYMO UV1 selection"), Material.Scalars.FindRef(TEXT("UseLayerMaskUV1")), 1.f);
		}
	}
	for (const FString& Master : {FString(TEXT("Env_Default.mmtr")), Prefix + TEXT("Env_1Layer_Common_Dirt_Variant.mmtr"), Prefix + TEXT("Env_Default_Variant.mmtr")})
	{
		FREPreparedMaterial Unknown;
		Unknown.Data.Master = Master;
		Unknown.Data.Textures.Add(TEXT("NormalRoughnessCavityMap"), TEXT("surface_NRRC.tex"));
		RE2UE::DescribeSurface(Unknown, 2);
		TestEqual(TEXT("Similar names and unobserved families retain their existing decoder"), Unknown.Scalars.FindRef(TEXT("UseSourceOctNormal")), 0.f);
	}
	FREPreparedMaterial CommonDirt;
	CommonDirt.Data.Master = Prefix + TEXT("Env_1Layer_Common_Dirt.mmtr");
	CommonDirt.Data.Textures.Add(TEXT("NormalRoughnessCavityMap"), TEXT("surface_NRRC.tex"));
	RE2UE::DescribeSurface(CommonDirt, 2);
	TestEqual(TEXT("Confirmed common dirt master uses the source normal decoder"), CommonDirt.Scalars.FindRef(TEXT("UseSourceOctNormal")), 1.f);
	FREPreparedMaterial OtherPacking;
	OtherPacking.Data.Master = Prefix + TEXT("Env_Default.mmtr");
	OtherPacking.Data.Textures.Add(TEXT("NormalRoughnessOcclusionMap"), TEXT("different.tex"));
	RE2UE::DescribeSurface(OtherPacking, 2);
	TestEqual(TEXT("Master alone does not reinterpret a different normal slot"), OtherPacking.Scalars.FindRef(TEXT("UseSourceOctNormal")), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREObservedHairCoverageTest, "RE2UE.Operations.ObservedHairCoverage", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREObservedHairCoverageTest::RunTest(const FString&)
{
	FREPreparedMaterial Hair;
	Hair.Data.Master = TEXT("Base_ATOS_VFX_Hair_NoPDO.mmtr");
	Hair.Data.Textures = {{TEXT("BaseAlphaMap"), TEXT("hair_alba.tex")}, {TEXT("NormalRoughnessOcclusionMap"), TEXT("hair_nrro.tex")},
	    {TEXT("AlphaTranslucentOcclusionSSSMap"), TEXT("nullwhite.tex")}, {TEXT("HairFlowMap"), TEXT("hair_flow.tex")}};
	Hair.Data.Parameters = {{TEXT("AlphaAdjust"), {.5f}}, {TEXT("ColorParam"), {.86f, .84f, .79f, .9f}}, {TEXT("OcclusionParam"), {.8f}},
	    {TEXT("AO_Fade_Alpha"), {1}}, {TEXT("EdgeFade"), {.7f}}, {TEXT("EdgeWidth"), {1}}, {TEXT("Use_DefaultAlpha"), {0}}, {TEXT("UseAOSecondaryUV"), {1}}};
	RE2UE::DescribeSurface(Hair, 2);
	TestEqual(TEXT("Observed source enables alpha shaping before native clipping"), Hair.Scalars.FindChecked(TEXT("UseWildsHairAlpha")), 1.f);
	TestEqual(TEXT("AO samples retain their own UV1"), Hair.Scalars.FindChecked(TEXT("UseAOUV1")), 1.f);
	TestEqual(TEXT("Source color alpha is independent from RGB"), Hair.Scalars.FindChecked(TEXT("WildsHairColorAlpha")), .9f);
	TestEqual(TEXT("Source ColorParam is not silently white"), Hair.Vectors.FindChecked(TEXT("HairRootColor")), FLinearColor(.86f, .84f, .79f, .9f));
	TestEqual(TEXT("Source edge fade retained"), Hair.Scalars.FindChecked(TEXT("WildsHairEdgeFade")), .7f);
	TestEqual(TEXT("Source default alpha switch stays off"), Hair.Scalars.FindChecked(TEXT("UseWildsHairDefaultAlpha")), 0.f);
	Hair.Data.Master = TEXT("Base_ATOS_VFX_Hair_Other.mmtr");
	RE2UE::DescribeSurface(Hair, 2);
	TestEqual(TEXT("Unobserved hair variant does not borrow this equation"), Hair.Scalars.FindChecked(TEXT("UseWildsHairAlpha")), 0.f);
	Hair.Data.Master = TEXT("Base_ATOS_VFX_Hair_NoPDO.mmtr");
	RE2UE::DescribeSurface(Hair, 1);
	TestEqual(TEXT("One-UV mesh constrains coverage AO sampling"), Hair.Scalars.FindChecked(TEXT("UseAOUV1")), 0.f);
	FREItemResult Missing;
	RE2UE::FinalizeMaterialInputs(Hair, Missing);
	TestTrue(TEXT("Missing active coverage inputs report the disabled effect"), Missing.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("MissingSurfaceEffect"); }));
	TestEqual(TEXT("Missing alpha inputs disable complete coverage equation"), Hair.Scalars.FindChecked(TEXT("UseWildsHairAlpha")), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECharacterAutoRoutingTest, "RE2UE.Materials.CharacterAutoRouting", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECharacterAutoRoutingTest::RunTest(const FString&)
{
	FREPreparedMaterial Npc;
	Npc.Data.Master = TEXT("MaterialShader/Master/Character/Variation/NPC/V_Chara_HNPC_Face.mmtr");
	Npc.Data.Textures = {{TEXT("Wrinkle_ALBMap01"), TEXT("ch004_00_10_skin_FW_01_ALB.tex")},
	    {TEXT("Wrinkle_NRMMap01"), TEXT("ch004_00_10_skin_FW_01_NRM.tex")},
	    {TEXT("RoughnessCavityTranslucentOcclusionMap"), TEXT("ch004_00_10_skin_RCTO.tex")}};
	Npc.Data.Parameters = {{TEXT("BaseColor"), {1, 1, 1, 1}}, {TEXT("SSSScale"), {.4f}}, {TEXT("MicroSkin_Tiling"), {80.f}}};
	RE2UE::DescribeSurface(Npc, 2);
	const auto FaceRoute = RE2UE::DescribeMaterialRoute(Npc);
	TestEqual(TEXT("HNPC face routes to Skin"), FaceRoute.Parent, FString(TEXT("M_DD2SurfaceV3_Skin")));
	TestTrue(TEXT("HNPC enables neutral face graph"), FaceRoute.Switches.FindRef(TEXT("UseOnimushaFace")));
	TestTrue(TEXT("White MDF tint retains authored base texture"), FaceRoute.Switches.FindRef(TEXT("UseBaseMap")));
	TestEqual(TEXT("HNPC neutral color"), Npc.BaseSlot, FString(TEXT("Wrinkle_ALBMap01")));
	TestEqual(TEXT("HNPC neutral normal"), Npc.NormalSlot, FString(TEXT("Wrinkle_NRMMap01")));
	TestEqual(TEXT("HNPC packed mask"), Npc.MaskSlot, FString(TEXT("RoughnessCavityTranslucentOcclusionMap")));
	TestEqual(TEXT("HNPC source scattering"), Npc.Scalars.FindRef(TEXT("FaceSSSScale")), .4f);
	TestEqual(TEXT("HNPC micro tiling"), Npc.Scalars.FindRef(TEXT("FaceMicroSkin_Tiling")), 80.f);

	FREPreparedMaterial Iris;
	Iris.Data.Master = TEXT("MasterMaterial/Master/Character_EyeParallax_Emissive.mmtr");
	Iris.Data.Textures.Add(TEXT("BaseHightMap"), TEXT("wp01_004_00_ALBM.tex"));
	RE2UE::DescribeSurface(Iris, 2);
	TestEqual(TEXT("DMC5 emissive iris routes to Eye"), Iris.Parent, FString(TEXT("M_DD2SurfaceV3_Eye")));
	TestEqual(TEXT("DMC5 emissive iris binds its color"), Iris.BaseSlot, FString(TEXT("BaseHightMap")));

	FREPreparedMaterial Fur;
	Fur.Data.Master = TEXT("MaterialShader/Master/Character_EnemyLarge_Hair_RDL.mmtr");
	Fur.Data.Textures = {{TEXT("BaseDielectricMap"), TEXT("fur_ALBD.tex")}, {TEXT("AlphaTranslucentOcclusionCavityMap"), TEXT("fur_ATOC.tex")}};
	RE2UE::DescribeSurface(Fur, 2);
	TestEqual(TEXT("DD2 enemy fur routes to Hair"), Fur.Parent, FString(TEXT("M_DD2SurfaceV3_Hair")));

	FREPreparedMaterial WildsHair;
	WildsHair.Data.Master = TEXT("MaterialShader/Variation/Dynamic_ch90_150_0000_Hair_Low.mmtr");
	WildsHair.Data.Textures = {{TEXT("BaseDielectricMap"), TEXT("ch90_150_0000_hair_ALBD.tex")},
	    {TEXT("Hair_Height_SpecMask_Shift_Map"), TEXT("hair_HSSM.tex")}, {TEXT("HairOverMap"), TEXT("hair_over.tex")}};
	RE2UE::DescribeSurface(WildsHair, 2);
	TestEqual(TEXT("Wilds low-detail hair routes to Hair"), WildsHair.Parent, FString(TEXT("M_DD2SurfaceV3_Hair")));

	for (const TCHAR* EyeMaster : {
	         TEXT("MaterialShader/MasterMaterial/Master/Character/EyeballShader_Regolith_Master.mmtr"),
	         TEXT("MaterialShader/MasterMaterial/Master/Character/EyeballShader_Customizable.mmtr")})
	{
		FREPreparedMaterial Eye;
		Eye.Data.Master = EyeMaster;
		Eye.Data.Textures = {{TEXT("IrisBaseMap"), TEXT("iris.tex")}, {TEXT("ScleraMap"), TEXT("sclera.tex")}};
		Eye.Data.Parameters = {{TEXT("IrisRadius"), {.56f}}, {TEXT("IrisEndUV"), {.83f}}, {TEXT("Roughness"), {.01f}}};
		RE2UE::DescribeSurface(Eye, 2);
		TestEqual(FString(EyeMaster) + TEXT(" routes to Eye"), Eye.Parent, FString(TEXT("M_DD2SurfaceV3_Eye")));
		TestEqual(TEXT("PRAGMATA eye branch active"), Eye.Scalars.FindChecked(TEXT("UsePragmataEye")), 1.f);
		TestEqual(TEXT("Iris map bound"), Eye.ExtraTextureSlots.FindRef(TEXT("PragEyeIrisMap")), FString(TEXT("IrisBaseMap")));
	}

	FREPreparedMaterial PragFace;
	PragFace.Data.Master = TEXT("MaterialShader/MasterMaterial/Master/Character/BlendTexture_RigLogic_Tier2_12weight.mmtr");
	PragFace.Data.Textures = {
	    {TEXT("BaseDielectricMap"), TEXT("face_ALBD.tex")}, {TEXT("NormalRoughnessMap"), TEXT("face_NRMR.tex")}, {TEXT("SSSSheenOcclusionCavityMap"), TEXT("face_SSOC.tex")}};
	PragFace.Data.Parameters = {{TEXT("SSS_Channel"), {3.f}}, {TEXT("SSS_BlendRate"), {1.f}}, {TEXT("Translucency"), {0.f}}};
	RE2UE::DescribeSurface(PragFace, 2);
	TestEqual(TEXT("PRAGMATA RigLogic face routes to Skin"), PragFace.Parent, FString(TEXT("M_DD2SurfaceV3_Skin")));
	TestEqual(TEXT("PRAGMATA face retains SSS_BlendRate when Translucency is zero"), PragFace.Scalars.FindChecked(TEXT("SubsurfaceStrength")), 1.f);
	PragFace.Data.Parameters[TEXT("SSS_Channel")] = {0.f};
	PragFace.Parent = TEXT("M_DD2SurfaceV3");
	RE2UE::DescribeSurface(PragFace, 2);
	TestEqual(TEXT("PRAGMATA RigLogic without SSS stays ordinary surface"), PragFace.Parent, FString(TEXT("M_DD2SurfaceV3")));

	FREPreparedMaterial Re4Face;
	Re4Face.Data.Master = TEXT("_Chainsaw/MasterMaterial/Master/BlendTexture_RigLogic_Tier2.mmtr");
	Re4Face.Data.Textures = {
	    {TEXT("BaseDielectricMap"), TEXT("face_ALBD.tex")}, {TEXT("NormalRoughnessMap"), TEXT("face_NRMR.tex")}, {TEXT("AlphaTranslucentOcclusionCavityMap"), TEXT("face_ATOC.tex")}};
	Re4Face.Data.Parameters = {{TEXT("SSS_Channel"), {3.f}}};
	RE2UE::DescribeSurface(Re4Face, 2);
	TestEqual(TEXT("RE4 RigLogic face routes to Skin"), Re4Face.Parent, FString(TEXT("M_DD2SurfaceV3_Skin")));
	TestEqual(TEXT("RE4 RigLogic face defaults subsurface strength when Translucency is omitted"), Re4Face.Scalars.FindChecked(TEXT("SubsurfaceStrength")), 1.f);
	for (const TCHAR* Master : {TEXT("_Mercenaries/MasterMaterial/Master/MC_BlendTexture_RigLogic_Tier2.mmtr"),
	         TEXT("_AnotherOrder/MasterMaterial/Master/AO_BlendTexture_RigLogic_Tier2.mmtr")})
	{
		FREPreparedMaterial DlcFace;
		DlcFace.Data = Re4Face.Data;
		DlcFace.Data.Master = Master;
		RE2UE::DescribeSurface(DlcFace, 2);
		TestEqual(FString(Master) + TEXT(" routes to Skin"), DlcFace.Parent, FString(TEXT("M_DD2SurfaceV3_Skin")));
	}
	Re4Face.Data.Parameters[TEXT("SSS_Channel")] = {0.f};
	Re4Face.Parent = TEXT("M_DD2SurfaceV3");
	RE2UE::DescribeSurface(Re4Face, 2);
	TestEqual(TEXT("RE4 RigLogic without SSS stays ordinary surface"), Re4Face.Parent, FString(TEXT("M_DD2SurfaceV3")));

	FREPreparedMaterial Dmc5Face;
	Dmc5Face.Data.Master = TEXT("MasterMaterial/Master/BlendTexture_RigLogic_People.mmtr");
	Dmc5Face.Data.Textures = {
	    {TEXT("BaseMetalMap"), TEXT("head_ALBM.tex")}, {TEXT("NormalRoughnessMap"), TEXT("head_NRMR.tex")}, {TEXT("AlphaTranslucentOcclusionSSSMap"), TEXT("head_ATOS.tex")}};
	Dmc5Face.Data.Parameters = {{TEXT("SSSChannel"), {1.f}}};
	RE2UE::DescribeSurface(Dmc5Face, 2);
	TestEqual(TEXT("DMC5 RigLogic People head routes to Skin"), Dmc5Face.Parent, FString(TEXT("M_DD2SurfaceV3_Skin")));
	TestEqual(TEXT("DMC5 RigLogic head uses uniform subsurface approximation"), Dmc5Face.Scalars.FindChecked(TEXT("SubsurfaceStrength")), 1.f);
	TestEqual(TEXT("DMC5 ATOS alpha is not misread as translucency"), Dmc5Face.Scalars.FindChecked(TEXT("UseMaskTranslucency")), 0.f);
	Dmc5Face.Data.Master = TEXT("MasterMaterial/Master/BlendTexture_RigLogic_Astral.mmtr");
	Dmc5Face.Data.Parameters[TEXT("SSSChannel")] = {0.f};
	Dmc5Face.Parent = TEXT("M_DD2SurfaceV3");
	RE2UE::DescribeSurface(Dmc5Face, 2);
	TestEqual(TEXT("DMC5 Astral RigLogic without SSS stays ordinary surface"), Dmc5Face.Parent, FString(TEXT("M_DD2SurfaceV3")));

	for (const TCHAR* HairMaster : {
	         TEXT("MasterMaterial/Master/Character_Hair_Wet.mmtr"),
	         TEXT("MasterMaterial/Master/Character_Enemy_Hair_Todome.mmtr"),
	         TEXT("_Chainsaw/MasterMaterial/Master/Character_Hair_NonDither.mmtr"),
	         TEXT("_Chainsaw/MasterMaterial/Master/Character_Enemy_Hair.mmtr")})
	{
		FREPreparedMaterial VariantHair;
		VariantHair.Data.Master = HairMaster;
		VariantHair.Data.Textures = {{TEXT("BaseShiftMap"), TEXT("hair_ALBS.tex")}, {TEXT("NormalRoughnessMap"), TEXT("hair_NRMR.tex")}};
		RE2UE::DescribeSurface(VariantHair, 2);
		TestEqual(FString(HairMaster) + TEXT(" routes to Hair"), VariantHair.Parent, FString(TEXT("M_DD2SurfaceV3_Hair")));
		TestEqual(TEXT("Hair variant binds BaseShiftMap"), VariantHair.BaseSlot, FString(TEXT("BaseShiftMap")));
		TestEqual(TEXT("Hair variant enables base texture"), VariantHair.Scalars.FindChecked(TEXT("UseBaseMap")), 1.f);
	}
	return true;
}
