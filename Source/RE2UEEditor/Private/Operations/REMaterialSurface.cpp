#include "REMaterialSurface.h"
#include "Misc/Paths.h"

void RE2UE::DescribeSurface(FREPreparedMaterial& M, int32 UVChannels)
{
	const FREMaterial& D = M.Data;
	const FString Master = FPaths::GetBaseFilename(D.Master);
	auto Family = [&](const TCHAR* Name) { return Master == Name || Master.StartsWith(FString(Name) + TEXT("_")); };
	auto Scalar = [&](const TCHAR* Name, float Default)
	{
		const auto* Value = D.Parameters.Find(Name);
		return Value && Value->Num() == 1 ? (*Value)[0] : Default;
	};
	auto Vector = [&](const TCHAR* Name, FLinearColor Default)
	{
		const auto* Value = D.Parameters.Find(Name);
		return Value && Value->Num() == 4 ? FLinearColor((*Value)[0], (*Value)[1], (*Value)[2], (*Value)[3]) : Default;
	};
	auto UV = [&](const TCHAR* Name, float Default = 0.f)
	{
		const float Value = Scalar(Name, Default);
		if (Value != 0 && Value != 1)
		{
			M.SurfaceWarnings.Add(FText::Format(NSLOCTEXT("RE2UE", "UnsupportedSurfaceUVSelection", "{0} = {1} is not a UV0/UV1 selection. V3 uses UV0; the original value is retained in source metadata."), FText::FromString(Name), FText::AsNumber(Value)).ToString());
			return 0.f;
		}
		return UVChannels > 1 ? Value : 0.f;
	};
	auto FirstSlot = [&](std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* Name : Names)
		{
			if (D.Textures.Contains(Name))
			{
				return FString(Name);
			}
		}
		return FString();
	};
	M.BaseSlot = FirstSlot({TEXT("BaseDielectricMap"),
	    TEXT("BaseDielectricMap1"),
	    TEXT("BaseDielectricMap_LM"),
	    TEXT("ALBD_PreBaked"),
	    TEXT("Face_BaseDielectricMap"),
	    TEXT("BaseMetalMap"),
	    TEXT("BaseAlphaMap"),
	    TEXT("BaseEmissiveMap"),
	    TEXT("tiling_ALBD_tex"),
	    TEXT("AlbedoMap"),
	    TEXT("BaseMap")});
	M.NormalSlot = FirstSlot({TEXT("NormalRoughnessMap"),
	    TEXT("NormalRoughnessAlphaMap"),
	    TEXT("NormalRoughnessMap1"),
	    TEXT("NormalRoughnessAlphaMap1"),
	    TEXT("NormalRoughnessCavityMap"),
	    TEXT("NormalRoughnessOcclusionMap"),
	    TEXT("NormalRoughnessTranslucencyMap"),
	    TEXT("NormalRoughnessTranslucentMap"),
	    TEXT("NormalRoughnessAlphaMap_LM"),
	    TEXT("NRRA_PreBaked"),
	    TEXT("NRRA"),
	    TEXT("tiling_NRRA_tex"),
	    TEXT("NormalMap"),
	    TEXT("Stitch_NAM")});
	M.MaskSlot = FirstSlot({TEXT("AlphaTranslucentOcclusionCavityMap"),
	    TEXT("Alpha_Translucent_Occlusion_Curvature_Map"),
	    TEXT("AlphaCavityOcclusionTranslucentMap"),
	    TEXT("AlphaMap"),
	    TEXT("EyelashMask"),
	    TEXT("Eyebrow_AlphaMask"),
	    TEXT("Stitch_NAM"),
	    TEXT("OcclusionCavityTranslucentDetailMap"),
	    TEXT("OcclusionCavitySSSDetailMap"),
	    TEXT("OcclusionCavityNormalMaskMap")});
	M.EmissiveSlot = FirstSlot({TEXT("EmissiveMap"), TEXT("EmissionMap")});
	FLinearColor Color = FLinearColor::White;
	for (const TCHAR* Name : {TEXT("BaseColor"), TEXT("BaseColorMultiply"), TEXT("Color_Base"), TEXT("Eyebrow_Color"), TEXT("Stitch_Color")})
	{
		if (const auto* V = D.Parameters.Find(Name); V && V->Num() == 4)
		{
			Color = FLinearColor((*V)[0], (*V)[1], (*V)[2], (*V)[3]);
			M.bConstantColor = true;
			break;
		}
	}
	M.Vectors.Add(TEXT("BaseColor"), Color);
	const bool bAG = M.NormalSlot.Contains(TEXT("Alpha")) || M.NormalSlot.Contains(TEXT("Cavity")) || M.NormalSlot.Contains(TEXT("Occlusion")) || M.NormalSlot.Contains(TEXT("Translucen")) ||
	                 M.NormalSlot.Contains(TEXT("Mask")) || M.NormalSlot.Contains(TEXT("NRRA"));
	M.Scalars.Add(TEXT("NormalPacking"), bAG ? 1.f : 0.f);
	M.Scalars.Add(TEXT("NormalRG"), M.NormalSlot == TEXT("Stitch_NAM") ? 1.f : 0.f);
	M.Scalars.Add(TEXT("UseNormalMap"), M.NormalSlot.IsEmpty() ? 0.f : 1.f);
	M.Scalars.Add(TEXT("UseBaseMap"), M.BaseSlot.IsEmpty() ? 0.f : 1.f);
	const bool bPackedRoughness = !M.NormalSlot.IsEmpty() && M.NormalSlot != TEXT("NormalMap") && M.NormalSlot != TEXT("Stitch_NAM");
	M.Scalars.Add(TEXT("UsePackedRoughness"), bPackedRoughness ? 1.f : 0.f);
	M.Scalars.Add(TEXT("RoughnessScale"), Scalar(TEXT("Roughness"), 1));
	M.Scalars.Add(TEXT("Roughness"), Scalar(TEXT("Roughness"), .5f));
	const int32 MetalPacking = M.BaseSlot.Contains(TEXT("Dielectric")) || M.BaseSlot.Contains(TEXT("ALBD")) ? 1 : (M.BaseSlot == TEXT("BaseMetalMap") ? 2 : 0);
	M.Scalars.Add(TEXT("MetallicFromBase"), float(MetalPacking));
	M.Scalars.Add(TEXT("Metallic"), Scalar(TEXT("Metallic"), MetalPacking ? 1 : 0));

	constexpr uint32 ForcedTwoSideEnable = 1u << 8, TwoSideEnable = 1u << 9, ForcedAlphaTestEnable = 1u << 25, AlphaTestEnable = 1u << 26;
	M.bMasked = (D.Flags & ForcedAlphaTestEnable) ? (D.Flags & AlphaTestEnable) != 0 : (D.Flags & 2) != 0;
	M.bTwoSided = (D.Flags & ForcedTwoSideEnable) ? (D.Flags & TwoSideEnable) != 0 : (D.Flags & 1) != 0;
	const bool bATOC =
	    M.MaskSlot == TEXT("AlphaTranslucentOcclusionCavityMap") || M.MaskSlot == TEXT("AlphaCavityOcclusionTranslucentMap") || M.MaskSlot == TEXT("Alpha_Translucent_Occlusion_Curvature_Map");
	const bool bMaskAlpha = bATOC || M.MaskSlot == TEXT("AlphaMap") || M.MaskSlot == TEXT("EyelashMask") || M.MaskSlot == TEXT("Eyebrow_AlphaMask") || M.MaskSlot == TEXT("Stitch_NAM");
	const bool bBaseAlpha = M.BaseSlot == TEXT("BaseAlphaMap");
	const bool bPackedAlpha = M.NormalSlot.Contains(TEXT("Alpha")) || M.NormalSlot.Contains(TEXT("NRRA"));
	const bool bIgnoreAlpha = Scalar(TEXT("Ignore_AlphaMap"), 0) > .5f;
	M.Scalars.Add(TEXT("UseMaskOpacity"), bMaskAlpha && !bIgnoreAlpha ? 1.f : 0.f);
	M.Scalars.Add(TEXT("UseBaseOpacity"), bBaseAlpha && !bMaskAlpha && !bIgnoreAlpha ? 1.f : 0.f);
	M.Scalars.Add(TEXT("UsePackedOpacity"), bPackedAlpha && !bMaskAlpha && !bBaseAlpha && !bIgnoreAlpha ? 1.f : 0.f);
	M.Scalars.Add(TEXT("Opacity"), Scalar(TEXT("Opacity"), 1));
	const bool bWater = Family(TEXT("Env_DungeonWater")) || Family(TEXT("Env_River")) || Family(TEXT("Env_NRD_River")) || Family(TEXT("Env_Waterfall")) || Family(TEXT("Env_NRD_Waterfall"));
	M.bTranslucent = bWater;
	if (M.bTranslucent)
	{
		M.bMasked = false;
	}
	M.Vectors.Add(TEXT("MaskOpacityChannel"), M.MaskSlot == TEXT("Stitch_NAM") ? FLinearColor(0, 0, 0, 1) : FLinearColor(1, 0, 0, 0));
	const bool bOcclusion = M.MaskSlot.StartsWith(TEXT("Occlusion"));
	M.Scalars.Add(TEXT("UseMaskAO"), bATOC || bOcclusion ? 1.f : 0.f);
	M.Vectors.Add(TEXT("MaskAOChannel"), bOcclusion ? FLinearColor(1, 0, 0, 0) : FLinearColor(0, 0, 1, 0));
	M.Scalars.Add(TEXT("UsePackedAO"), M.NormalSlot.Contains(TEXT("Occlusion")) ? 1.f : 0.f);
	M.Scalars.Add(TEXT("UseAOUV1"), UV(D.Parameters.Contains(TEXT("OcclusionMap_UseSecondaryUV")) ? TEXT("OcclusionMap_UseSecondaryUV") : TEXT("Occlusion_UseSecondaryUV")));

	// Subsurface and foliage are native approximations, not a claim of RE shader equivalence.
	// TreeAlphaTest also occurs on peeling bark. SpeedTree alone is not a leaf classification.
	const bool bFoliage = Family(TEXT("Env_SwingGrass")) || Family(TEXT("Env_Grass")) || Family(TEXT("Env_GrassAlphaTest")) || Family(TEXT("Env_GrassWheet")) ||
	    Family(TEXT("Env_Foliage")) || Family(TEXT("Env_SpeedTree_Leaf"));
	const bool bSkin = Family(TEXT("Character_Skin")) || Family(TEXT("Event_Character_Skin"));
	const bool bHair = Family(TEXT("Character_Hair")) || Family(TEXT("Character_HairCap")) || Family(TEXT("Event_Character_Hair")) || Family(TEXT("Event_Character_HairCap"));
	const bool bEye = Family(TEXT("Character_Eye")) || Family(TEXT("Character_Enemy_Eye")) || Family(TEXT("Event_Character_Eye"));
	if (bFoliage)
	{
		M.Parent = TEXT("M_DD2SurfaceV3_Foliage");
		M.bTwoSided = true;
	}
	else if (bSkin)
	{
		M.Parent = TEXT("M_DD2SurfaceV3_Skin");
	}
	else if (bHair) M.Parent = TEXT("M_DD2SurfaceV3_Hair");
	else if (bEye) M.Parent = TEXT("M_DD2SurfaceV3_Eye");
	else if (bWater) M.Parent = TEXT("M_DD2SurfaceV3_Water");
	else if (Family(TEXT("Env_Decal")) || Family(TEXT("Env_VolumeDecal")) || Family(TEXT("Character_Decal")))
	{
		M.Parent = TEXT("M_DD2SurfaceV3_Decal");
		M.bTranslucent = true;
		M.bMasked = false;
	}
	else if (Master.StartsWith(TEXT("VFX_")) || D.Master.StartsWith(TEXT("VFX/"))) M.Parent = TEXT("M_DD2SurfaceV3_Unlit");
	const float SSS = Scalar(TEXT("SSS_BlendRate"), Scalar(TEXT("SSSBlendRate"), Scalar(TEXT("Translucency"), 0)));
	M.Scalars.Add(TEXT("SubsurfaceStrength"), bSkin ? SSS * Scalar(TEXT("Translucency"), 0) : (bFoliage ? SSS : 0));
	M.Scalars.Add(TEXT("UseMaskTranslucency"), bATOC && (bFoliage || bSkin) ? 1.f : 0.f);
	M.Vectors.Add(TEXT("MaskTranslucencyChannel"), M.MaskSlot == TEXT("AlphaCavityOcclusionTranslucentMap") ? FLinearColor(0, 0, 0, 1) : FLinearColor(0, 1, 0, 0));
	M.Scalars.Add(TEXT("UsePackedTranslucency"), M.NormalSlot.Contains(TEXT("Translucen")) && bFoliage ? 1.f : 0.f);
	for (const TCHAR* Name : {TEXT("SSS_Color"), TEXT("SSSColor"), TEXT("SubsurfaceColor")})
	{
		if (const auto* V = D.Parameters.Find(Name); V && V->Num() == 4)
		{
			M.Vectors.Add(TEXT("SubsurfaceColor"), FLinearColor((*V)[0], (*V)[1], (*V)[2], (*V)[3]));
			break;
		}
	}
	FLinearColor Tiling(1, 1, 0, 0);
	if (const auto* V = D.Parameters.Find(TEXT("UV_Tiling_Offset")); V && V->Num() == 4)
	{
		Tiling = FLinearColor((*V)[0], (*V)[1], (*V)[2], (*V)[3]);
	}
	Tiling.R *= Scalar(TEXT("UV_Tiling"), 1);
	Tiling.G *= Scalar(TEXT("UV_Tiling"), 1);
	if (M.NormalSlot == TEXT("Stitch_NAM"))
	{
		Tiling.R = Tiling.G = Scalar(TEXT("Stitch_Scale"), 1);
		Tiling.B = Scalar(TEXT("Stitch_U_offset"), 0);
		Tiling.A = Scalar(TEXT("Stitch_V_offset"), 0);
	}
	M.Vectors.Add(TEXT("UVTilingOffset"), Tiling);
	M.Scalars.Add(TEXT("UseUV1"), UV(D.Parameters.Contains(TEXT("BaseLayer_UseSecondaryUV")) ? TEXT("BaseLayer_UseSecondaryUV") : TEXT("BaseDielectricMap_UseSecondaryUV")));
	M.Vectors.Add(TEXT("BaseUVTilingOffset"), Tiling);
	M.Scalars.Add(TEXT("UseBaseUV1"), M.Scalars.FindChecked(TEXT("UseUV1")));
	if (M.BaseSlot == TEXT("BaseDielectricMap_LM"))
	{
		M.Scalars.Add(TEXT("UseBaseUV1"), UV(TEXT("LayerMaterial_UseSecndaryUV")));
		if (const auto* V = D.Parameters.Find(TEXT("LayerMaterial_Tiling_Offset")); V && V->Num() == 4)
		{
			M.Vectors.Add(TEXT("BaseUVTilingOffset"), FLinearColor((*V)[0], (*V)[1], (*V)[2], (*V)[3]));
		}
	}
	for (const TCHAR* Name : {TEXT("EmissiveColor"), TEXT("EmissionColor")})
	{
		if (const auto* V = D.Parameters.Find(Name); V && V->Num() == 4)
		{
			M.Vectors.Add(TEXT("EmissiveColor"), FLinearColor((*V)[0], (*V)[1], (*V)[2], (*V)[3]));
			break;
		}
	}
	const float Emissive = Scalar(TEXT("Emissive_Enable"), 1) * Scalar(TEXT("Emissive_Overall_Rate"), 1) * Scalar(TEXT("Emissive_Intensity"), Scalar(TEXT("Emission_Rate"), 0));
	M.Scalars.Add(TEXT("EmissiveStrength"), M.Vectors.Contains(TEXT("EmissiveColor")) || !M.EmissiveSlot.IsEmpty() ? Emissive : 0);
	M.Scalars.Add(TEXT("UseEmissiveMap"), !M.EmissiveSlot.IsEmpty() && Emissive > 0 ? 1.f : 0.f);

	const bool bLayered = M.Parent == TEXT("M_DD2SurfaceV3") && D.Textures.Contains(TEXT("BaseDielectricMap")) &&
	    D.Textures.Contains(TEXT("BaseDielectricMap1")) && D.Textures.Contains(TEXT("NormalRoughnessAlphaMap1")) &&
	    (Family(TEXT("Env_Layer")) || Family(TEXT("Env_LayerMask")));
	M.Scalars.Add(TEXT("UseLayer"), bLayered ? 1.f : 0.f);
	if (bLayered)
	{
		M.Parent = TEXT("M_DD2SurfaceV3_Layered");
		M.ExtraTextureSlots.Add(TEXT("LayerBaseMap"), TEXT("BaseDielectricMap1"));
		M.ExtraSRGBTextures.Add(TEXT("LayerBaseMap"));
		M.ExtraTextureSlots.Add(TEXT("LayerPackedMap"), TEXT("NormalRoughnessAlphaMap1"));
		const bool bVertexMask = Scalar(TEXT("LDOA_UseVertexColor"), 0) == 1;
		M.Scalars.Add(TEXT("UseLayerVertexColor"), bVertexMask ? 1.f : 0.f);
		if (!bVertexMask && D.Textures.Contains(TEXT("LayerDirtOcclusionAlphaMap")))
		{
			M.ExtraTextureSlots.Add(TEXT("LayerMaskMap"), TEXT("LayerDirtOcclusionAlphaMap"));
		}
		else if (!bVertexMask)
		{
			M.Scalars.Add(TEXT("UseLayer"), 0);
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "MissingLayerBlendInput", "The second layer has neither the selected vertex-color mask nor a supported LDOA texture. Layer blending is disabled.").ToString());
		}
		M.Scalars.Add(TEXT("UseLayerUV1"), UV(TEXT("Layer1_UseSecondaryUV")));
		M.Scalars.Add(TEXT("UseLayerMaskUV1"), UV(TEXT("LDOAMap_UseSecondaryUV")));
		FLinearColor LayerUV = Vector(TEXT("UV_Tiling_Offset1"), FLinearColor(1, 1, 0, 0));
		LayerUV.R *= Scalar(TEXT("UV_Tiling1"), 1);
		LayerUV.G *= Scalar(TEXT("UV_Tiling1"), 1);
		M.Vectors.Add(TEXT("LayerUVTilingOffset"), LayerUV);
		M.Vectors.Add(TEXT("LayerMaskUVTilingOffset"), FLinearColor(1, 1, 0, 0));
		M.Vectors.Add(TEXT("LayerBaseColor"), Vector(TEXT("BaseColor1"), FLinearColor::White));
		M.Scalars.Add(TEXT("LayerRoughness"), Scalar(TEXT("Roughness1"), 1));
		M.Scalars.Add(TEXT("LayerBlend"), 1);
		if (Scalar(TEXT("LayerMask_HeightBlend1"), 0) != 0)
		{
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "SourceHeightBlendNotReproduced", "LayerMask_HeightBlend1 is active. V3 blends the two surfaces with LDOA/vertex red; source height blending is not reproduced.").ToString());
		}
	}

	const bool bSupportsExtras = M.Parent == TEXT("M_DD2SurfaceV3") || bSkin;
	const float DetailNormal = Scalar(TEXT("Detail_NormalBlend"), 0);
	const float DetailRoughness = Scalar(TEXT("Detail_RoughnessBlend"), 0);
	const bool bDetail = bSupportsExtras && D.Textures.Contains(TEXT("DetailMap")) && (DetailNormal != 0 || DetailRoughness != 0);
	M.Scalars.Add(TEXT("UseDetail"), bDetail ? 1.f : 0.f);
	if (bDetail)
	{
		// The DD2 non-legacy DTAL path in RE-Mesh-Editor decodes RG normals
		// and uses MaskMap.R. Alpha roughness remains an explicitly reported approximation.
		M.ExtraTextureSlots.Add(TEXT("DetailMap"), TEXT("DetailMap"));
		M.Scalars.Add(TEXT("DetailNormalStrength"), DetailNormal);
		M.Scalars.Add(TEXT("DetailRoughnessStrength"), DetailRoughness);
		M.Scalars.Add(TEXT("UseDetailUV1"), UV(TEXT("DetailMap_UseSecondaryUV")));
		FLinearColor DetailUV = Vector(TEXT("DetailMap_Tiling_Offset"), FLinearColor(1, 1, 0, 0));
		DetailUV.R *= Scalar(TEXT("BaseDetail_TilingScale"), 1);
		DetailUV.G *= Scalar(TEXT("BaseDetail_TilingScale"), 1);
		M.Vectors.Add(TEXT("DetailUVTilingOffset"), DetailUV);
		const bool bDetailMask = D.Textures.Contains(TEXT("MaskMap"));
		M.Scalars.Add(TEXT("UseDetailMask"), bDetailMask ? 1.f : 0.f);
		if (bDetailMask)
		{
			M.ExtraTextureSlots.Add(TEXT("DetailMaskMap"), TEXT("MaskMap"));
			M.Scalars.Add(TEXT("UseDetailMaskUV1"), UV(TEXT("MaskMap_UseSecondaryUV")));
			M.Vectors.Add(TEXT("DetailMaskUVTilingOffset"), FLinearColor(1, 1, 0, 0));
		}
		if (Scalar(TEXT("DetailMap_Rotation"), 0) != 0)
		{
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "UnverifiedDetailRotation", "DetailMap_Rotation is nonzero; its source rotation units are unverified, so detail UV rotation is not reproduced.").ToString());
		}
		if (DetailRoughness != 0)
		{
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateDetailRoughness", "Detail alpha roughness uses a native approximation. Its response has not been matched to the game shader.").ToString());
		}
	}
	const bool bRecolor = bSupportsExtras && (Family(TEXT("Character_Recolor")) || Family(TEXT("Event_Character_Recolor"))) && D.Textures.Contains(TEXT("ColorMaskDieletricMap_1"));
	M.Scalars.Add(TEXT("UseRecolor"), bRecolor ? 1.f : 0.f);
	if (bRecolor)
	{
		M.ExtraTextureSlots.Add(TEXT("RecolorMaskMap"), TEXT("ColorMaskDieletricMap_1"));
		if (D.Textures.Contains(TEXT("ColorMaskMap_2"))) M.ExtraTextureSlots.Add(TEXT("RecolorMaskMap2"), TEXT("ColorMaskMap_2"));
		for (int32 Index = 0; Index < 7; ++Index)
		{
			M.Vectors.Add(FName(*FString::Printf(TEXT("RecolorColor%d"), Index)), Vector(*FString::Printf(TEXT("Color%d"), Index), FLinearColor::White));
		}
		M.bConstantColor = true;
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateRecolorRegions", "Recolor uses the two RGB masks and Color0-6 as a native region-color approximation. Source Roughness0-6 and dielectric-mask alpha behavior are not yet reproduced.").ToString());
	}
	const bool bColorVariation = M.Parent == TEXT("M_DD2SurfaceV3") && Family(TEXT("Env_ColorVariation")) &&
	    D.Textures.Contains(TEXT("SecondaryBaseMap")) && D.Textures.Contains(TEXT("ColorVariationMaskMap"));
	M.Scalars.Add(TEXT("UseColorVariation"), bColorVariation ? 1.f : 0.f);
	if (bColorVariation)
	{
		M.ExtraTextureSlots.Add(TEXT("VariationBaseMap"), TEXT("SecondaryBaseMap"));
		M.ExtraSRGBTextures.Add(TEXT("VariationBaseMap"));
		M.ExtraTextureSlots.Add(TEXT("VariationMaskMap"), TEXT("ColorVariationMaskMap"));
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateLocalColorVariation", "Color variation blends SecondaryBaseMap with local ColorVariationMaskMap red. WorldColorMaskMap, world-space levels and HSBC adjustments are not reproduced; local mixing is a native approximation.").ToString());
	}
	if (bHair)
	{
		M.Vectors.Add(TEXT("HairRootColor"), Vector(TEXT("Color_Base"), Color));
		M.Vectors.Add(TEXT("HairTipColor"), Vector(TEXT("Color_Tip"), Color));
		M.Scalars.Add(TEXT("HairTipOpacity"), Scalar(TEXT("Color_Tip_Opacity"), 0));
		M.Scalars.Add(TEXT("UseHairTipUV1"), UV(TEXT("TipGradation_Use_SecondaryUV")));
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateHairSurface", "Hair uses UE hair shading and a UV root/tip color gradient. HairMap channels, source tip-range response and directional highlights are not reproduced.").ToString());
	}
	if (bEye)
	{
		M.Scalars.Add(TEXT("EyeCoatRoughness"), Scalar(TEXT("ClearCoat_Roughness"), .2f));
		const bool bIris = D.Textures.Contains(TEXT("IrisColorMaskMap"));
		M.Scalars.Add(TEXT("UseIrisColor"), bIris ? 1.f : 0.f);
		if (bIris) M.ExtraTextureSlots.Add(TEXT("IrisMaskMap"), TEXT("IrisColorMaskMap"));
		for (int32 Index = 1; Index <= 4; ++Index)
		{
			const FString Name = FString::Printf(TEXT("IrisColor%d"), Index);
			M.Vectors.Add(FName(*Name), Vector(*Name, FLinearColor::White));
		}
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateEyeSurface", "Eyes use a native clear-coat and iris-color approximation. Cornea normals, parallax, pupil deformation and eye occlusion are not reproduced.").ToString());
	}
	if (bWater)
	{
		M.Scalars.Add(TEXT("UseWaterDepth"), 0);
		M.Scalars.Add(TEXT("UseWaterFlow"), 0);
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "UnverifiedWaterDynamics", "Water retains source base color and opacity. Depth-color textures, normal sequences, foam, flow and runtime ripple textures are not reproduced; source depth units are unverified.").ToString());
	}
	if (bFoliage || Family(TEXT("Env_SpeedTree")))
	{
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "UnverifiedFoliageDynamics", "Foliage/SpeedTree wind, interaction and billboard orientation require runtime inputs and are not reproduced.").ToString());
	}
	if (bSkin && !Master.Contains(TEXT("PreBaked")))
	{
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "UnverifiedSkinCustomization", "Skin uses native subsurface shading. Runtime face/body customization and baking inputs are not reproduced.").ToString());
	}
	if (M.Parent == TEXT("M_DD2SurfaceV3_Unlit"))
	{
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateVFXSurface", "VFX uses a native unlit surface approximation. Particle inputs, additive/distortion behavior and game-controlled animation are not reproduced.").ToString());
	}
}

void RE2UE::FinalizeMaterialInputs(FREPreparedMaterial& Material, FREItemResult& Result)
{
	auto Warn = [&](const FString& Code, const FString& Path, const FText& Message)
	{
		Issue(Result, Code, TEXT("Material"), Path, Message.ToString(), NSLOCTEXT("RE2UE", "ReviewImportedAppearance", "Review the imported appearance in the Material Editor.").ToString(), false);
	};
	const TMap<FName, FName> ExtraEffects = {
	    {TEXT("DetailMap"), TEXT("UseDetail")}, {TEXT("DetailMaskMap"), TEXT("UseDetail")},
	    {TEXT("RecolorMaskMap"), TEXT("UseRecolor")}, {TEXT("RecolorMaskMap2"), TEXT("UseRecolor")},
	    {TEXT("LayerBaseMap"), TEXT("UseLayer")}, {TEXT("LayerPackedMap"), TEXT("UseLayer")}, {TEXT("LayerMaskMap"), TEXT("UseLayer")},
	    {TEXT("VariationBaseMap"), TEXT("UseColorVariation")}, {TEXT("VariationMaskMap"), TEXT("UseColorVariation")},
	    {TEXT("IrisMaskMap"), TEXT("UseIrisColor")}};
	for (const auto& Extra : Material.ExtraTextureSlots)
	{
		if (Material.ExtraTextures.Contains(Extra.Key)) continue;
		// A missing source disables its complete effect, rather than sampling
		// a default texture that would silently change the source mask.
		Material.Scalars.Add(ExtraEffects.FindChecked(Extra.Key), 0);
		Warn(TEXT("MissingSurfaceEffect"), Material.Data.Name,
		    FText::Format(NSLOCTEXT("RE2UE", "MissingExtraSurfaceInput", "The {0} input could not be read or decoded. Its surface effect is disabled; the material can still be imported."), FText::FromString(Extra.Value)));
	}
	if (Material.BaseTexture.IsEmpty())
	{
		Material.Scalars.Add(TEXT("UseBaseMap"), 0);
		Material.Scalars.Add(TEXT("UseBaseOpacity"), 0);
		Material.Scalars.Add(TEXT("MetallicFromBase"), 0);
		Material.Scalars.Add(TEXT("Metallic"), 0);
	}
	if (Material.NormalTexture.IsEmpty())
	{
		Material.Scalars.Add(TEXT("UseNormalMap"), 0);
		Material.Scalars.Add(TEXT("UsePackedRoughness"), 0);
		Material.Scalars.Add(TEXT("UsePackedOpacity"), 0);
		Material.Scalars.Add(TEXT("UsePackedAO"), 0);
		Material.Scalars.Add(TEXT("UsePackedTranslucency"), 0);
	}
	if (Material.MaskTexture.IsEmpty())
	{
		Material.Scalars.Add(TEXT("UseMaskOpacity"), 0);
		Material.Scalars.Add(TEXT("UseMaskAO"), 0);
		Material.Scalars.Add(TEXT("UseMaskTranslucency"), 0);
	}
	if (Material.EmissiveTexture.IsEmpty() && !Material.EmissiveSlot.IsEmpty())
	{
		Material.Scalars.Add(TEXT("UseEmissiveMap"), 0);
		Material.Scalars.Add(TEXT("EmissiveStrength"), 0);
	}
	if ((Material.BaseTexture.IsEmpty() && !Material.bConstantColor) || (!Material.NormalSlot.IsEmpty() && Material.NormalTexture.IsEmpty()))
	{
		Warn(TEXT("DefaultMaterialSlot"),
		    Material.Data.Name,
		    NSLOCTEXT("RE2UE", "UnavailableSurfaceInput", "A surface input is unavailable. The material will use a constant color or a flat normal for that input."));
	}
	if (Material.bMasked && Material.Scalars.FindChecked(TEXT("UseBaseOpacity")) == 0 && Material.Scalars.FindChecked(TEXT("UsePackedOpacity")) == 0 &&
	    Material.Scalars.FindChecked(TEXT("UseMaskOpacity")) == 0)
	{
		Material.bMasked = false;
		Warn(TEXT("DefaultOpacity"), Material.Data.Name, NSLOCTEXT("RE2UE", "MissingAlphaUseOpaque", "No supported opacity mask is available. The material will be imported as opaque."));
	}
}
