#include "REMaterialSurface.h"
#include "Misc/Paths.h"

bool RE2UE::IsWildsItemSurface(const FREMaterial& Material)
{
	return Material.Master.Equals(TEXT("MaterialShader/Variation/Base_ATOS_FX_SecEmit_VEmit_Detail_ColLayer_VFXwe.mmtr"), ESearchCase::IgnoreCase);
}

bool RE2UE::DescribeSurface(FREPreparedMaterial& M, int32 UVChannels)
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
		return Value;
	};
	// Selectors may be overwritten by a more specific material family. Resolve the mesh layout
	// after the last assignment, including any UV swap applied by the source shader.
	TSet<FName> SecondarySelectors;
	auto SetUV = [&](FName Key, float Value, bool bUsed = true)
	{
		M.Scalars.Add(Key, UVChannels > 1 ? Value : 0.f);
		if (UVChannels > 1) return;
		if (Value == 1.f && bUsed) SecondarySelectors.Add(Key);
		else SecondarySelectors.Remove(Key);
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
	const bool bDmc5Blend = D.Master.Equals(TEXT("MasterMaterial/Master/Env_MaterialBlend.mmtr"), ESearchCase::IgnoreCase) &&
		D.Textures.Contains(TEXT("MatA_BaseMetalMap")) && D.Textures.Contains(TEXT("MatA_NormalRoughnessMap")) &&
		D.Textures.Contains(TEXT("MatB_BaseMetalMap")) && D.Textures.Contains(TEXT("MatB_NormalRoughnessMap")) && D.Textures.Contains(TEXT("BlendMaskMap"));
	const bool bDmc5Water = D.Master.Equals(TEXT("MasterMaterial/Master/Env_WaterfallTrans2.mmtr"), ESearchCase::IgnoreCase) &&
		D.Textures.Contains(TEXT("WaterBaseAlphaMap")) && D.Textures.Contains(TEXT("WaterNormalRoughnessMap"));
	const bool bDmc5Hair = D.Master.StartsWith(TEXT("MasterMaterial/Master/"), ESearchCase::IgnoreCase) &&
		(Family(TEXT("Character_Hair")) || Family(TEXT("Character_Enemy_Hair"))) && D.Textures.Contains(TEXT("BaseShiftMap"));
	const bool bDmc5Iris = D.Master.StartsWith(TEXT("MasterMaterial/Master/"), ESearchCase::IgnoreCase) &&
	    Family(TEXT("Character_EyeParallax")) && D.Textures.Contains(TEXT("BaseHightMap"));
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
	    TEXT("NormalRoughnessTranlucentMap"),
	    TEXT("NormalRoughnessAlphaMap_LM"),
	    TEXT("NRRA_PreBaked"),
	    TEXT("NRRA"),
	    TEXT("tiling_NRRA_tex"),
	    TEXT("NormalMap"),
	    TEXT("Stitch_NAM")});
	if (bDmc5Blend)
	{
		M.BaseSlot = TEXT("MatA_BaseMetalMap");
		M.NormalSlot = TEXT("MatA_NormalRoughnessMap");
	}
	if (bDmc5Water)
	{
		M.BaseSlot = TEXT("WaterBaseAlphaMap");
		M.NormalSlot = TEXT("WaterNormalRoughnessMap");
	}
	const bool bRe4Hair = D.Master.StartsWith(TEXT("_Chainsaw/MasterMaterial/Master/"), ESearchCase::IgnoreCase) &&
		(Family(TEXT("Character_Hair")) || Family(TEXT("Character_Enemy_Hair")) ||
		 Family(TEXT("Character_Enemy_Higante_Hair")) || Family(TEXT("Character_Enemy_Main_Hair"))) &&
		D.Textures.Contains(TEXT("BaseShiftMap"));
	const bool bRe9Hair = Family(TEXT("Ch_Hair")) && D.Textures.Contains(TEXT("BaseShiftMap")) &&
	    D.Textures.Contains(TEXT("AlphaCavityOcclusionTranslucentMap")) && D.Textures.Contains(TEXT("Specular_FlowMap"));
	if (bDmc5Hair || bRe4Hair || bRe9Hair) M.BaseSlot = TEXT("BaseShiftMap");
	if (bDmc5Iris) M.BaseSlot = TEXT("BaseHightMap");
	const bool bVolumeDecalNRRH = D.Master.Equals(TEXT("MaterialShader/Variation/VolumeDecal_Base.mmtr"), ESearchCase::IgnoreCase) && D.Textures.Contains(TEXT("NormalRoughnessHeightMap"));
	if (bVolumeDecalNRRH)
	{
		// VolumeDecalCustomMaterialPS samples G/A for the octahedral normal and R for roughness.
		M.NormalSlot = TEXT("NormalRoughnessHeightMap");
		M.Scalars.Add(TEXT("UseSourceOctNormal"), 1);
	}
	M.MaskSlot = FirstSlot({TEXT("AlphaTranslucentOcclusionCavityMap"),
	    TEXT("AlphaTranslucentOcclusionSSSMap"),
	    TEXT("ATOCorASOC"),
	    TEXT("Alpha_Translucent_Occlusion_Curvature_Map"),
	    TEXT("AlphaCavityOcclusionTranslucentMap"),
	    TEXT("AlphaMap"),
	    TEXT("MSDFMap"),
	    TEXT("EyelashMask"),
	    TEXT("Eyebrow_AlphaMask"),
	    TEXT("Stitch_NAM"),
	    TEXT("OcclusionCavityTranslucentDetailMap"),
	    TEXT("OcclusionCavitySSSDetailMap"),
	    TEXT("OcclusionCavityNormalMaskMap")});
	M.EmissiveSlot = FirstSlot({TEXT("EmissiveMap"), TEXT("EmissionMap")});
	if (D.Master.Equals(TEXT("VFX/Shader/Shader_Weapon/wp01_010_0000/shader_03_wp01_010_0000_00_00.mmtr"), ESearchCase::IgnoreCase) &&
		D.Textures.Contains(TEXT("AlbedoMaskMap")) && D.Textures.Contains(TEXT("InnerMaterial_ALBM")))
	{
		// PS 0x072a15 uses the sampled RGB in both diffuse and emissive outputs.
		M.BaseSlot = TEXT("AlbedoMaskMap");
		M.EmissiveSlot = M.BaseSlot;
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "Dmc5WeaponShellApproximation", "The weapon effect uses its outer albedo and emission. Inner depth, thin-film color and animated disappearance are approximated.").ToString());
	}
	const bool bLymo = D.Textures.Contains(TEXT("LayerMaskOcclusionMap")) && D.Textures.Contains(TEXT("BaseDielectricMapBase")) && D.Textures.Contains(TEXT("NormalRoughnessCavityMapBase"));
	const bool bLymoUniqueBase = bLymo && D.Textures.Contains(TEXT("BaseAlphaMap"));
	if (bLymo)
	{
		M.BaseSlot = bLymoUniqueBase ? TEXT("BaseAlphaMap") : TEXT("BaseDielectricMapBase");
		if (!bLymoUniqueBase) M.NormalSlot = TEXT("NormalRoughnessCavityMapBase");
	}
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
	const bool bPackedTranslucency = M.NormalSlot.Contains(TEXT("Translucen")) || M.NormalSlot == TEXT("NormalRoughnessTranlucentMap");
	const bool bAG = bVolumeDecalNRRH || M.NormalSlot.Contains(TEXT("Alpha")) || M.NormalSlot.Contains(TEXT("Cavity")) || M.NormalSlot.Contains(TEXT("Occlusion")) || bPackedTranslucency ||
	                 M.NormalSlot.Contains(TEXT("Mask")) || M.NormalSlot.Contains(TEXT("NRRA"));
	M.Scalars.Add(TEXT("NormalPacking"), bAG ? 1.f : 0.f);
	M.Scalars.Add(TEXT("NormalRG"), M.NormalSlot == TEXT("Stitch_NAM") ? 1.f : 0.f);
	M.Scalars.Add(TEXT("UseNormalMap"), M.NormalSlot.IsEmpty() ? 0.f : 1.f);
	M.Scalars.Add(TEXT("UseBaseMap"), M.BaseSlot.IsEmpty() ? 0.f : 1.f);
	const bool bPackedRoughness = !M.NormalSlot.IsEmpty() && M.NormalSlot != TEXT("NormalMap") && M.NormalSlot != TEXT("Stitch_NAM");
	M.Scalars.Add(TEXT("UsePackedRoughness"), bPackedRoughness ? 1.f : 0.f);
	const TCHAR* RoughnessParameter = D.Parameters.Contains(TEXT("Roughness")) ? TEXT("Roughness") :
	    D.Parameters.Contains(TEXT("RoughnessParam")) ? TEXT("RoughnessParam") : TEXT("RoughnessScale");
	M.Scalars.Add(TEXT("RoughnessScale"), Scalar(RoughnessParameter, 1));
	M.Scalars.Add(TEXT("Roughness"), Scalar(RoughnessParameter, .5f));
	const int32 MetalPacking = M.BaseSlot.Contains(TEXT("Dielectric")) || M.BaseSlot.Contains(TEXT("ALBD")) ? 1 : (M.BaseSlot == TEXT("BaseMetalMap") ? 2 : 0);
	M.Scalars.Add(TEXT("MetallicFromBase"), float(MetalPacking));
	M.Scalars.Add(TEXT("Metallic"), Scalar(TEXT("Metallic"), MetalPacking ? 1 : 0));

	constexpr uint32 ForcedTwoSideEnable = 1u << 8, TwoSideEnable = 1u << 9, ForcedAlphaTestEnable = 1u << 25, AlphaTestEnable = 1u << 26;
	M.bMasked = (D.Flags & ForcedAlphaTestEnable) ? (D.Flags & AlphaTestEnable) != 0 : (D.Flags & 2) != 0;
	M.bTwoSided = (D.Flags & ForcedTwoSideEnable) ? (D.Flags & TwoSideEnable) != 0 : (D.Flags & 1) != 0;
	const bool bATOC =
	    M.MaskSlot == TEXT("AlphaTranslucentOcclusionCavityMap") || M.MaskSlot == TEXT("AlphaCavityOcclusionTranslucentMap") || M.MaskSlot == TEXT("Alpha_Translucent_Occlusion_Curvature_Map");
	const bool bRe9Decal = D.Master.StartsWith(TEXT("MaterialShader/Master/vfx/efd/")) && Family(TEXT("vfx_customdecal_simple")) &&
	    D.Textures.Contains(TEXT("BaseMap")) && D.Textures.Contains(TEXT("MaskMap"));
	// The blood-footstep ALBA texture stores the sole silhouette in alpha.
	const bool bBaseAlpha = M.BaseSlot == TEXT("BaseAlphaMap") || (bRe9Decal && D.Textures.FindRef(TEXT("BaseMap")).EndsWith(TEXT("_ALBA.tex")));
	// Wilds/Pragmata ATOS uses R opacity, G transmission and B occlusion.
	// Pragmata's observed Use_STOC variant reuses R for scattering, not opacity.
	const bool bATOS = M.MaskSlot == TEXT("AlphaTranslucentOcclusionSSSMap") || M.MaskSlot == TEXT("ATOCorASOC");
	const bool bMSDFOpacity = Master.Contains(TEXT("SpeedTree")) && Scalar(TEXT("UseMSDF"), 0) > .5f && (M.MaskSlot == TEXT("MSDFMap") || M.MaskSlot == TEXT("AlphaMap"));
	const bool bMaskAlpha = bATOC || (bATOS && !bBaseAlpha && Scalar(TEXT("Use_STOC"), 0) == 0)
	    || M.MaskSlot == TEXT("AlphaMap") || M.MaskSlot == TEXT("MSDFMap") || M.MaskSlot == TEXT("EyelashMask") || M.MaskSlot == TEXT("Eyebrow_AlphaMask") || M.MaskSlot == TEXT("Stitch_NAM");
	const bool bPackedAlpha = M.NormalSlot.Contains(TEXT("Alpha")) || M.NormalSlot.Contains(TEXT("NRRA"));
	const bool bIgnoreAlpha = Scalar(TEXT("Ignore_AlphaMap"), 0) > .5f;
	M.Scalars.Add(TEXT("UseMaskOpacity"), bMaskAlpha && !bIgnoreAlpha ? 1.f : 0.f);
	M.Scalars.Add(TEXT("UseMaskMSDF"), bMSDFOpacity && !bIgnoreAlpha ? 1.f : 0.f);
	M.Scalars.Add(TEXT("UseBaseOpacity"), bBaseAlpha && !bMaskAlpha && !bIgnoreAlpha ? 1.f : 0.f);
	M.Scalars.Add(TEXT("UsePackedOpacity"), bPackedAlpha && !bMaskAlpha && !bBaseAlpha && !bIgnoreAlpha ? 1.f : 0.f);
	M.Scalars.Add(TEXT("Opacity"), Scalar(TEXT("Opacity"), 1));
	const bool bRe4Reflective = D.Master.Equals(TEXT("_Chainsaw/MasterMaterial/Master/Character_ReflectiveTransparent.mmtr"), ESearchCase::IgnoreCase) &&
	    D.Textures.Contains(TEXT("FakeGlassMap")) && D.Textures.Contains(TEXT("FakeSphereMap"));
	const bool bRe4Ao = D.Master.Equals(TEXT("_Chainsaw/MasterMaterial/Master/Character_AO.mmtr"), ESearchCase::IgnoreCase) && bBaseAlpha;
	if (bRe4Reflective || bRe4Ao)
	{
		M.Scalars.Add(TEXT("Opacity"), Scalar(TEXT("Alpha"), 1));
		if (bRe4Reflective)
		{
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "Re4ReflectiveTransparency", "The surface uses authored opacity and native translucent lighting. Fake glass, sphere reflections and oil-film blending are approximated.").ToString());
		}
	}
	const bool bDmc5EyeTint = D.Master.Equals(TEXT("MasterMaterial/Master/Character_EyeTransparent.mmtr"), ESearchCase::IgnoreCase) && bBaseAlpha;
	const bool bDmc5EyeReflection = D.Master.Equals(TEXT("MasterMaterial/Master/Character_EyeTransparentEX.mmtr"), ESearchCase::IgnoreCase) &&
		D.Textures.Contains(TEXT("FakeSpecularMap")) && D.Textures.Contains(TEXT("ReflectMask"));
	if (bDmc5EyeTint || bDmc5EyeReflection)
	{
		// DMC5 forward PS 0x07a33a / 0x09a6f3: both multiply authored alpha by the static transformation fade.
		const float Fade = 1.f - Scalar(TEXT("Vmode_UseTransformRate"), 0.f) * Scalar(TEXT("TransformRate"), 0.f);
		M.Scalars.Add(TEXT("Opacity"), Scalar(TEXT("Transparent"), 1.f) * Fade);
		M.Scalars.Add(TEXT("Metallic"), Scalar(TEXT("Metal"), 0.f));
		if (bDmc5EyeReflection)
		{
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "Dmc5EyeReflectionApproximation", "Eye reflection uses authored base opacity. View-dependent fake specular, reflection alpha and screen-space sampling are approximated.").ToString());
		}
	}
	const bool bWildsWater = Family(TEXT("VFX_River")) && D.Textures.Contains(TEXT("FlowMap")) &&
	    (D.Parameters.Contains(TEXT("ShallowWaterColor")) || (Family(TEXT("VFX_River_Standard")) && D.Parameters.Contains(TEXT("ColorParam"))));
	const bool bOnimushaWater = Family(TEXT("V_Env_WaterSurface")) && D.Textures.Contains(TEXT("WhiteWaterMaskMap_RG"));
	const bool bPragmataWater = Family(TEXT("Env_Beach_WaterSurface")) && D.Textures.Contains(TEXT("WaterWaveMap"));
	const bool bRe4Lake = (D.Master.Equals(TEXT("_Chainsaw/MasterMaterial/Master/Lake_Water.mmtr"), ESearchCase::IgnoreCase) ||
		D.Master.Equals(TEXT("_Chainsaw/MasterMaterial/Master/Lake_Water_New.mmtr"), ESearchCase::IgnoreCase)) && D.Textures.Contains(TEXT("wave_array")) && D.Textures.Contains(TEXT("Flowmap"));
	const bool bRe9ShallowWater = D.Master.StartsWith(TEXT("MaterialShader/Master/vfx/obj/")) && Family(TEXT("vfx_shallowwater")) &&
	    D.Parameters.Contains(TEXT("WaterColor")) && D.Parameters.Contains(TEXT("Water_Roughness")) && D.Textures.Contains(TEXT("Wave_Normal_Texture2DArray"));
	const bool bWater = bRe9ShallowWater || bRe4Lake || Family(TEXT("Env_DungeonWater")) || Family(TEXT("Env_River")) || Family(TEXT("Env_NRD_River")) || Family(TEXT("Env_Waterfall")) || Family(TEXT("Env_NRD_Waterfall"))
	    || bWildsWater || bOnimushaWater || bPragmataWater || bDmc5Water;
	const bool bEyeShell = (Master == TEXT("EyeshellShader_Master") || D.Master == TEXT("MaterialShader/Master/EyeShellShader_Title.mmtr")) && D.Parameters.Contains(TEXT("OcclusionStrength")) && D.Parameters.Contains(TEXT("TopOutlineArea"));
	const bool bOnimushaEyeAO = D.Master.Equals(TEXT("MaterialShader/Master/Character/Variation/V_Chara_Eye_AO.mmtr"), ESearchCase::IgnoreCase);
	const bool bOnimushaEye = D.Master.Equals(TEXT("MaterialShader/Master/Character/Variation/PL/V_Chara_PL_Eye.mmtr"), ESearchCase::IgnoreCase);
	const bool bOnimushaCornea = D.Master.Equals(TEXT("MaterialShader/Master/Character/Variation/V_Chara_Cornea.mmtr"), ESearchCase::IgnoreCase);
	const bool bRe9Glass = D.Master.StartsWith(TEXT("MaterialShader/Master/")) &&
	    (Family(TEXT("Glass_RoughTransparent")) || Family(TEXT("Glass_Transparent"))) && bATOS &&
	    D.Parameters.Contains(TEXT("Alpha_Fresnel")) && D.Parameters.Contains(TEXT("Alpha"));
	const bool bRe9CharacterGlass = (Family(TEXT("Ch_Glass_Transparent")) || Family(TEXT("Ch_Glass_RoughTransparent")) ||
	    Family(TEXT("ChWp_Glass_Transparent")) || Family(TEXT("ChWp_Glass_RoughTransparent"))) &&
	    bATOC && D.Textures.Contains(TEXT("GlassMaskMap")) && D.Parameters.Contains(TEXT("Alpha_FresnelParams"));
	if (bRe9Glass) M.Scalars.Add(TEXT("Opacity"), Scalar(TEXT("Alpha"), 1));
	M.bTranslucent = bRe9Glass || bRe9CharacterGlass || bRe4Reflective || bRe4Ao || bDmc5EyeTint || bDmc5EyeReflection || bWater || bEyeShell || bOnimushaEyeAO || bOnimushaCornea;
	if (M.bTranslucent)
	{
		M.bMasked = false;
	}
	M.Vectors.Add(TEXT("MaskOpacityChannel"), M.MaskSlot == TEXT("Stitch_NAM") ? FLinearColor(0, 0, 0, 1) : FLinearColor(1, 0, 0, 0));
	const bool bOcclusion = M.MaskSlot.StartsWith(TEXT("Occlusion"));
	M.Scalars.Add(TEXT("UseMaskAO"), bATOC || bATOS || bOcclusion ? 1.f : 0.f);
	M.Vectors.Add(TEXT("MaskAOChannel"), bOcclusion ? FLinearColor(1, 0, 0, 0) : FLinearColor(0, 0, 1, 0));
	M.Scalars.Add(TEXT("UsePackedAO"), M.NormalSlot.Contains(TEXT("Occlusion")) ? 1.f : 0.f);
	SetUV(TEXT("UseAOUV1"), UV(D.Parameters.Contains(TEXT("OcclusionMap_UseSecondaryUV")) ? TEXT("OcclusionMap_UseSecondaryUV") : TEXT("Occlusion_UseSecondaryUV")), M.Scalars.FindRef(TEXT("UseMaskAO")) > 0 || M.Scalars.FindRef(TEXT("UsePackedAO")) > 0);
	// Observed PRAG PS_GBuffer uses G/A signed-square octahedral normals in
	// both the primary NRRC and these families' NRRC foundation/extra layers.
	const bool bPragEnvironmentNormal =
	    D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_Default.mmtr"), ESearchCase::IgnoreCase) ||
	    D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_1Layer_Dirt.mmtr"), ESearchCase::IgnoreCase) ||
	    D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_1Layer_Common_Dirt.mmtr"), ESearchCase::IgnoreCase) ||
	    D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_2Layer_Common_Dirt.mmtr"), ESearchCase::IgnoreCase);
	if (bPragEnvironmentNormal && (M.NormalSlot == TEXT("NormalRoughnessCavityMap") || M.NormalSlot == TEXT("NormalRoughnessCavityMapBase")))
	{
		M.Scalars.Add(TEXT("UseSourceOctNormal"), 1);
	}
	const bool bWildsItem = IsWildsItemSurface(D);
	if (bWildsItem && M.NormalSlot == TEXT("NormalRoughnessOcclusionMap"))
	{
		M.Scalars.Add(TEXT("UseSourceOctNormal"), 1);
	}
	if (Master == TEXT("Base_simple") && M.NormalSlot == TEXT("NormalRoughnessOcclusionMap"))
	{
		// MHW PS_GBuffer: NRRO G/A signed-square octahedral normal; B AO
		// may use UV1 independently of the base/normal texture coordinates.
		M.Scalars.Add(TEXT("UseSourceOctNormal"), 1);
		SetUV(TEXT("UseAOUV1"), UV(TEXT("UseAOSecondaryUV")), M.Scalars.FindRef(TEXT("UseMaskAO")) > 0 || M.Scalars.FindRef(TEXT("UsePackedAO")) > 0);
	}

	// Subsurface and foliage are native approximations, not a claim of RE shader equivalence.
	// TreeAlphaTest also occurs on peeling bark. SpeedTree alone is not a leaf classification.
	const bool bWildsFoliage = Master.StartsWith(TEXT("Base_")) && Master.Contains(TEXT("SpeedTree")) && M.NormalSlot == TEXT("NormalRoughnessTranlucentMap");
	const bool bOnimushaFoliage = Master.StartsWith(TEXT("V_Env_")) && Master.Contains(TEXT("SpeedTree")) && M.NormalSlot == TEXT("NormalRoughnessTranslucentMap");
	const bool bPragmataFoliage = Family(TEXT("Env_SpeedTree_AlphaTest")) && M.NormalSlot == TEXT("NormalRoughnessTranslucencyMap");
	const bool bDmc5Foliage = D.Master.Equals(TEXT("MasterMaterial/Master/Env_Swing.mmtr"), ESearchCase::IgnoreCase) && bBaseAlpha && Scalar(TEXT("Translucency"), 0.f) > 0.f;
	const bool bDmc5RigLogicSkin = D.Master.StartsWith(TEXT("MasterMaterial/Master/"), ESearchCase::IgnoreCase) &&
	    Family(TEXT("BlendTexture_RigLogic")) && bATOS &&
	    (Scalar(TEXT("SSS_Channel"), 0.f) > 0.f || Scalar(TEXT("SSSChannel"), 0.f) > 0.f);
	const bool bDmc5Subsurface = bDmc5RigLogicSkin ||
	    (D.Master.Equals(TEXT("MasterMaterial/Master/Character_Default.mmtr"), ESearchCase::IgnoreCase) && bATOS && Scalar(TEXT("SSS_Channel"), 0.f) > 0.f);
	const bool bFoliage = bDmc5Foliage || bWildsFoliage || bOnimushaFoliage || bPragmataFoliage || Family(TEXT("Env_SwingGrass")) || Family(TEXT("Env_Grass")) || Family(TEXT("Env_GrassAlphaTest")) || Family(TEXT("Env_GrassWheet")) ||
	    Family(TEXT("Env_Foliage")) || Family(TEXT("Env_SpeedTree_Leaf")) ||
	    (Family(TEXT("V_Env_SpeedTree_Leaf")) && D.Textures.Contains(TEXT("NormalRoughnessTranslucentMap")));
	const bool bWildsSkin = bATOS && Scalar(TEXT("SSSProfile"), -1) == 1 && D.Parameters.Contains(TEXT("SSSParam"));
	const bool bOnimushaSkin = Master.StartsWith(TEXT("V_Chara_")) && Master.Contains(TEXT("_Skin")) &&
	    D.Textures.Contains(TEXT("SSSTranslucentCavityDetailMaskMap")) && D.Parameters.Contains(TEXT("SSSScale"));
	const bool bRe4RigLogicSkin = bATOC && Scalar(TEXT("SSS_Channel"), 0.f) > 0.f &&
	    ((D.Master.StartsWith(TEXT("_Chainsaw/MasterMaterial/Master/"), ESearchCase::IgnoreCase) && Family(TEXT("BlendTexture_RigLogic"))) ||
	        D.Master.Equals(TEXT("_Mercenaries/MasterMaterial/Master/MC_BlendTexture_RigLogic_Tier2.mmtr"), ESearchCase::IgnoreCase) ||
	        D.Master.Equals(TEXT("_AnotherOrder/MasterMaterial/Master/AO_BlendTexture_RigLogic_Tier2.mmtr"), ESearchCase::IgnoreCase));
	const bool bRe4Skin = D.Master.Equals(TEXT("_Chainsaw/MasterMaterial/Master/Character_Default.mmtr"), ESearchCase::IgnoreCase) && bATOC && Scalar(TEXT("SSS_Channel"), 0.f) > 0.f;
	const bool bPragmataRigLogicSkin = Family(TEXT("BlendTexture_RigLogic")) &&
	    D.Textures.Contains(TEXT("SSSSheenOcclusionCavityMap")) && Scalar(TEXT("SSS_Channel"), 0.f) > 0.f;
	const bool bRe9Skin = Family(TEXT("Ch_Skin")) && D.Textures.Contains(TEXT("SSSCavityOcclusionTranslucentMap")) && D.Parameters.Contains(TEXT("SSS_Profile"));
	const bool bSkin = bRe9Skin || bRe4Skin || bRe4RigLogicSkin || bDmc5Subsurface || bPragmataRigLogicSkin || Family(TEXT("Character_Skin")) || Family(TEXT("Event_Character_Skin")) || bWildsSkin || bOnimushaSkin;
	const bool bObservedHair = (Master.StartsWith(TEXT("Base_")) || Master.StartsWith(TEXT("V_Chara_"))) && Master.Contains(TEXT("Hair")) && D.Textures.Contains(TEXT("HairFlowMap"));
	const bool bDd2EnemyHair = D.Master.StartsWith(TEXT("MaterialShader/Master/Character_Enemy"), ESearchCase::IgnoreCase) &&
	    Master.Contains(TEXT("_Hair")) && M.BaseSlot == TEXT("BaseDielectricMap") && bATOC;
	const bool bWildsStandHair = D.Master.StartsWith(TEXT("MaterialShader/Variation/"), ESearchCase::IgnoreCase) &&
	    Master.Contains(TEXT("Hair")) && D.Textures.Contains(TEXT("Hair_Height_SpecMask_Shift_Map")) && D.Textures.Contains(TEXT("HairOverMap"));
	const bool bHair = Family(TEXT("Character_Hair")) || Family(TEXT("Character_HairCap")) || Family(TEXT("Event_Character_Hair")) || Family(TEXT("Event_Character_HairCap")) ||
	    bDmc5Hair || bRe4Hair || bRe9Hair || bDd2EnemyHair || bWildsStandHair || bObservedHair;
	const bool bObservedEye = (Family(TEXT("Base_eye")) && D.Textures.Contains(TEXT("NormalRoughnessOcclusionMap"))) ||
	    (Master.StartsWith(TEXT("V_Chara_")) && Master.Contains(TEXT("Eye")) && D.Parameters.Contains(TEXT("UseEyeRefraction")) && D.Textures.Contains(TEXT("BaseDielectricMap")));
	const bool bRe9TitleEye = Family(TEXT("EyeBallShader_Title")) || Family(TEXT("EyeBallShader_Lite_Title")) || Master == TEXT("EyeballShader_tapetum");
	const bool bIrisAndSclera = (bRe9TitleEye || Master == TEXT("EyeballShader_Master") || Master == TEXT("EyeballShader_Regolith_Master") || Master == TEXT("EyeballShader_Customizable")) &&
	    D.Textures.Contains(TEXT("IrisBaseMap")) && D.Textures.Contains(TEXT("ScleraMap")) && D.Parameters.Contains(TEXT("IrisRadius"));
	const bool bRe9CoatedEye = Family(TEXT("Ch_Eye")) && D.Textures.Contains(TEXT("ClearCoat_NormalRoughnessMap")) &&
	    D.Textures.Contains(TEXT("POM_HeightMap")) && M.BaseSlot == TEXT("BaseDielectricMap");
	const bool bEye = bRe9CoatedEye || bDmc5Iris || bOnimushaEye || bIrisAndSclera || Family(TEXT("Character_Eye")) || Family(TEXT("Character_Enemy_Eye")) || Family(TEXT("Event_Character_Eye")) || bObservedEye;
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
	else if (bEyeShell || bOnimushaEyeAO || bOnimushaCornea) M.Parent = TEXT("M_DD2SurfaceV3_EyeShell");
	else if (bEye) M.Parent = TEXT("M_DD2SurfaceV3_Eye");
	else if (bWater) M.Parent = TEXT("M_DD2SurfaceV3_Water");
	else if (bRe9Decal || Family(TEXT("Env_Decal")) || Family(TEXT("Env_VolumeDecal")) || Family(TEXT("Character_Decal")) ||
	    Family(TEXT("V_Env_Decal")) || Family(TEXT("V_Env_VolumeDecal")) || Family(TEXT("VolumeDecal_Base")) || Family(TEXT("Decal_BaseAlpha")))
	{
		// Multiplying receiver RGB by the stock white input and white tint is an identity.
		const bool bPreserveReceiverColor = bVolumeDecalNRRH && Scalar(TEXT("Use_Multiply_BaseColor"), 0) != 0 &&
		    Vector(TEXT("ColorParam"), FLinearColor::Transparent) == FLinearColor::White &&
		    D.Textures.FindRef(TEXT("BaseAlphaMap")).Equals(
		        TEXT("Art/Library/Light/LightPostLibrary/LP_Assets/Texture/Check/LP_NullWhite.tex"), ESearchCase::IgnoreCase);
		M.Parent = bPreserveReceiverColor ? TEXT("M_DD2SurfaceV3_DecalNormalRoughness") : TEXT("M_DD2SurfaceV3_Decal");
		M.bTranslucent = true;
		M.bMasked = false;
	}
	else if (Master.StartsWith(TEXT("VFX_")) || D.Master.StartsWith(TEXT("VFX/")) ||
	    ((Master == TEXT("M_LP_Unlit") || Master == TEXT("M_LP_Emissive")) && D.Textures.Contains(TEXT("EmissiveMap")))) M.Parent = TEXT("M_DD2SurfaceV3_Unlit");
	const float SSS = Scalar(TEXT("SSS_BlendRate"), Scalar(TEXT("SSSBlendRate"), Scalar(TEXT("Translucency"), 0)));
	M.Scalars.Add(TEXT("SubsurfaceStrength"), bSkin ? SSS * Scalar(TEXT("Translucency"), 0) : (bFoliage ? SSS : 0));
	if (bRe4Skin) M.Scalars.Add(TEXT("SubsurfaceStrength"), Scalar(TEXT("Translucency"), 0));
	if (bRe4RigLogicSkin) M.Scalars.Add(TEXT("SubsurfaceStrength"), Scalar(TEXT("Translucency"), 1.f));
	if (bPragmataRigLogicSkin || (bSkin && D.Textures.Contains(TEXT("SSSSheenOcclusionCavityMap"))))
	{
		M.Scalars.Add(TEXT("SubsurfaceStrength"), Scalar(TEXT("SSS_BlendRate"), 1.f));
	}
	if (bDmc5Subsurface)
	{
		// GBuffer o3.w stores a profile selector. ATOS alpha on Character_Default controls specular reflectance.
		M.Scalars.Add(TEXT("SubsurfaceStrength"), 1.f);
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "Dmc5SubsurfaceApproximation", "The authored scattering profile is approximated by UE subsurface shading.").ToString());
	}
	if (bWildsSkin) M.Scalars.Add(TEXT("SubsurfaceStrength"), Scalar(TEXT("SSSParam"), 0));
	if (bOnimushaSkin) M.Scalars.Add(TEXT("SubsurfaceStrength"), Scalar(TEXT("SSSScale"), 0));
	if (bFoliage && D.Parameters.Contains(TEXT("TranslucentScale")))
		M.Scalars.Add(TEXT("SubsurfaceStrength"), Scalar(TEXT("TranslucentScale"), 0));
	M.Scalars.Add(TEXT("UseMaskTranslucency"), (bATOC || bATOS) && !bDmc5Subsurface && (bFoliage || bSkin) ? 1.f : 0.f);
	M.Vectors.Add(TEXT("MaskTranslucencyChannel"), M.MaskSlot == TEXT("AlphaCavityOcclusionTranslucentMap") ? FLinearColor(0, 0, 0, 1) : FLinearColor(0, 1, 0, 0));
	if (bWildsSkin) M.Vectors.Add(TEXT("MaskTranslucencyChannel"), FLinearColor(0, 0, 0, 1));
	M.Scalars.Add(TEXT("UsePackedTranslucency"), bPackedTranslucency && bFoliage ? 1.f : 0.f);
	if (bWildsFoliage) M.Scalars.Add(TEXT("SubsurfaceStrength"), Scalar(TEXT("TranslucentParam"), 0));
	if (bPragmataFoliage)
	{
		M.Scalars.Add(TEXT("SubsurfaceStrength"), Scalar(TEXT("TLS_Intensity"), 0));
		M.Scalars.Add(TEXT("RoughnessScale"), Scalar(TEXT("Roughness_Multiply"), 1));
		M.Vectors.Add(TEXT("BaseColor"), Vector(TEXT("Basecolor_Multiply"), FLinearColor::White));
	}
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
	const float DefaultUV = UV(D.Parameters.Contains(TEXT("BaseLayer_UseSecondaryUV")) ? TEXT("BaseLayer_UseSecondaryUV") : TEXT("BaseDielectricMap_UseSecondaryUV"));
	SetUV(TEXT("UseUV1"), DefaultUV, !M.NormalSlot.IsEmpty() || !M.MaskSlot.IsEmpty() || !M.EmissiveSlot.IsEmpty());
	M.Vectors.Add(TEXT("BaseUVTilingOffset"), Tiling);
	SetUV(TEXT("UseBaseUV1"), DefaultUV, !M.BaseSlot.IsEmpty());
	if (M.BaseSlot == TEXT("BaseDielectricMap_LM"))
	{
		SetUV(TEXT("UseBaseUV1"), UV(TEXT("LayerMaterial_UseSecndaryUV")), !M.BaseSlot.IsEmpty());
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
	float Emissive = Scalar(TEXT("Emissive_Enable"), 1) * Scalar(TEXT("Emissive_Overall_Rate"), 1) * Scalar(TEXT("Emissive_Intensity"), Scalar(TEXT("EmissiveIntensity"), Scalar(TEXT("Emission_Rate"), 0)));
	if (bWildsItem && !M.EmissiveSlot.IsEmpty())
	{
		// PS_GBuffer multiplies EMI RGB by the source tint, intensity and exp2(power).
		M.Vectors.Add(TEXT("EmissiveColor"), Vector(TEXT("Emissive_Color"), FLinearColor::White));
		Emissive *= FMath::Exp2(Scalar(TEXT("Emissive_Power"), 0));
	}
	M.Scalars.Add(TEXT("EmissiveStrength"), M.Vectors.Contains(TEXT("EmissiveColor")) || !M.EmissiveSlot.IsEmpty() ? Emissive : 0);
	M.Scalars.Add(TEXT("UseEmissiveMap"), !M.EmissiveSlot.IsEmpty() && Emissive > 0 ? 1.f : 0.f);
	if ((Master == TEXT("VFX_Default_Simple") || Master == TEXT("M_LP_Emissive") || Master == TEXT("M_LP_Unlit")) && M.EmissiveSlot == TEXT("EmissiveMap"))
	{
		// Both games' PS_GBuffer multiply EmissiveMap.rgb by EmissiveIntensity;
		// the diffuse GBuffer output is zero, so no constant white base is added.
		M.Scalars.Add(TEXT("UseEmissionOnly"), 1);
		M.bConstantColor = true;
		if (Master == TEXT("M_LP_Emissive")) M.Vectors.Add(TEXT("UVTilingOffset"), Vector(TEXT("TilingUV"), FLinearColor(1, 1, 0, 0)));
		if (Master == TEXT("M_LP_Unlit")) M.Vectors.Add(TEXT("UVTilingOffset"), FLinearColor(Scalar(TEXT("Tiling_U"), 1), Scalar(TEXT("Tiling_V"), 1), 0, 0));
	}


	// Source PS_GBuffer profiles: RGBA detail masks, ALBD color/dielectric,
	// NRRH red roughness / blue height / signed-square octahedral G+A normal.
	const bool bWildsDetail = Master == TEXT("Base_Detail") && D.Parameters.Contains(TEXT("UseDetail"));
	const bool bOnimushaDetail = Master == TEXT("V_Env_Base_Detail2Layer") || Master == TEXT("V_Env_GB_Detail3Layer");
	if ((bWildsDetail || bOnimushaDetail) && D.Textures.Contains(TEXT("DetailMaskMap")) && M.Parent == TEXT("M_DD2SurfaceV3"))
	{
		bool bAnyDetail = false;
		for (const TCHAR* Channel : {TEXT("R"), TEXT("G"), TEXT("B"), TEXT("A")})
		{
			const FString C(Channel), Prefix = TEXT("SourceDetail") + C;
			const FString Base = TEXT("Detail_ALBD_") + C, Packed = TEXT("Detail_NRRH_") + C;
			const FString Use = bWildsDetail ? TEXT("Use_") + C : TEXT("Use_Detail_") + C;
			if (Scalar(*Use, 0) <= 0 || (bWildsDetail && Scalar(TEXT("UseDetail"), 0) <= 0) || !D.Textures.Contains(Base) || !D.Textures.Contains(Packed)) continue;
			bAnyDetail = true;
			M.Scalars.Add(FName(*(TEXT("Use") + Prefix)), 1);
			M.ExtraTextureSlots.Add(FName(*(Prefix + TEXT("BaseMap"))), Base);
			M.ExtraTextureSlots.Add(FName(*(Prefix + TEXT("PackedMap"))), Packed);
			M.ExtraSRGBTextures.Add(FName(*(Prefix + TEXT("BaseMap"))));
			const FString Source = TEXT("Detail_") + C + TEXT("_");
			M.Vectors.Add(FName(*(Prefix + TEXT("Color"))), Vector(*(bWildsDetail ? TEXT("Detail_Color_") + C : Source + TEXT("Color")), FLinearColor(.5f, .5f, .5f, 1)));
			auto Add = [&](const TCHAR* Target, const FString& Name, float Default)
			{ M.Scalars.Add(FName(*(Prefix + Target)), Scalar(*Name, Default)); };
			Add(TEXT("Roughness"), bWildsDetail ? TEXT("Detail_Roughness_") + C : Source + TEXT("Roughness_BlendRate"), .5f);
			Add(TEXT("RoughnessBlend"), bWildsDetail ? TEXT("Detail_Roughness_Blend_") + C : Source + TEXT("Roughness_Overwrite"), 1);
			Add(TEXT("Metallic"), bWildsDetail ? TEXT("Detail_Metal_") + C : Source + TEXT("Metal_BlendRate"), .5f);
			Add(TEXT("NormalStrength"), bWildsDetail ? TEXT("DetailNormal_") + C : Source + TEXT("Normal_BlendRate"), .5f);
			Add(TEXT("HeightThreshold"), bWildsDetail ? TEXT("DetailAlphaRef_") + C : Source + TEXT("BlendThreshold"), 1);
			Add(TEXT("HeightWidth"), bWildsDetail ? TEXT("DetailAlphaWidth_") + C : Source + TEXT("BlendControl"), 0);
			M.Scalars.Add(FName(*(Prefix + TEXT("UseHeight"))), bWildsDetail ? (Scalar(*(TEXT("UseOpacity_") + C), 0) > 0 ? 1.f : 0.f) : 1.f);
			M.Scalars.Add(FName(*(Prefix + TEXT("Flip"))), Scalar(*(bWildsDetail ? TEXT("UseFlip_") + C : Source + TEXT("UseFlip")), 0) > 0 ? 1.f : 0.f);
			M.Scalars.Add(FName(*(Prefix + TEXT("NormalYSign"))), bWildsDetail && Scalar(*(TEXT("DetailNormal_Format_") + C), 0) > 0 ? -1.f : 1.f);
			const float Tile = Scalar(*(bWildsDetail ? TEXT("DetailTile_") + C : Source + TEXT("Tiling")), 1);
			FLinearColor Transform(1, 1, 0, 0);
			if (bWildsDetail && Scalar(*(TEXT("UseUV_ScaleOffset_") + C), 0) > 0) Transform = Vector(*(TEXT("UV_ScaleOffset_") + C), Transform);
			Transform.R *= Tile; Transform.G *= Tile;
			if (bOnimushaDetail) { Transform.B = .5f - .5f * Tile; Transform.A = .5f - .5f * Tile; }
			M.Vectors.Add(FName(*(Prefix + TEXT("UVTilingOffset"))), Transform);
		}
		if (bAnyDetail)
		{
			M.Parent = TEXT("M_DD2SurfaceV3_Layered");
			M.ExtraTextureSlots.Add(TEXT("SourceDetailMaskMap"), TEXT("DetailMaskMap"));
			M.Scalars.Add(TEXT("UseSourceDetail"), 1);
			SetUV(TEXT("UseSourceDetailUV1"), bOnimushaDetail ? UV(TEXT("Use_DetailUVChange")) : 0);
			SetUV(TEXT("UseSourceDetailMaskUV1"), bOnimushaDetail ? UV(TEXT("Use_DetailUVChange")) : UV(TEXT("Use_SecodaryUV_DetailMask")));
			M.Vectors.Add(TEXT("SourceDetailMaskUVTilingOffset"), bOnimushaDetail ? FLinearColor(Scalar(TEXT("DetailMask_Tiling_x"), 1), Scalar(TEXT("DetailMask_Tiling_y"), 1), 0, 0) : FLinearColor(1, 1, 0, 0));
			M.Scalars.Add(TEXT("SourceDetailModulate"), bWildsDetail ? Scalar(TEXT("ModulateColor"), 0) : Scalar(TEXT("Detail_All_ColorOverlay"), 0));
			if (bWildsDetail) M.Scalars.Add(TEXT("UseSourceOctNormal"), 1);
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "SourceDetailStaticApproximation", "Source detail uses RGBA masks, ALBD color and dielectric, NRRH height/roughness and signed-square octahedral normals. UE reoriented normal blending and static modulation approximate the source composition; previous-layer height, per-layer overlay, ground blending and runtime wetness are not reproduced.").ToString());
		}
	}
	const bool bLayered = M.Parent == TEXT("M_DD2SurfaceV3") && D.Textures.Contains(TEXT("BaseDielectricMap")) &&
	    D.Textures.Contains(TEXT("BaseDielectricMap1")) && D.Textures.Contains(TEXT("NormalRoughnessAlphaMap1")) &&
	    (Family(TEXT("Env_Layer")) || Family(TEXT("Env_LayerMask")));
	M.Scalars.Add(TEXT("UseLayer"), bLayered ? 1.f : 0.f);
	if (bDmc5Blend)
	{
		M.Parent = TEXT("M_DD2SurfaceV3_Layered");
		M.ExtraTextureSlots.Add(TEXT("LayerBaseMap"), TEXT("MatB_BaseMetalMap"));
		M.ExtraTextureSlots.Add(TEXT("LayerPackedMap"), TEXT("MatB_NormalRoughnessMap"));
		M.ExtraTextureSlots.Add(TEXT("LayerMaskMap"), TEXT("BlendMaskMap"));
		M.ExtraSRGBTextures.Add(TEXT("LayerBaseMap"));
		M.Scalars.Add(TEXT("UseLayer"), 1.f);
		M.Scalars.Add(TEXT("UseDmc5MaterialBlend"), 1.f);
		M.Scalars.Add(TEXT("Dmc5UseDissolveAlpha"), Scalar(TEXT("UseDissolveAlpha"), 0.f));
		M.Scalars.Add(TEXT("MetallicFromBase"), 2.f);
		M.Scalars.Add(TEXT("Metallic"), Scalar(TEXT("Metallic"), 1.f) * Scalar(TEXT("MatA_Metalic"), 1.f));
		M.Scalars.Add(TEXT("LayerMetallic"), Scalar(TEXT("Metallic"), 1.f) * Scalar(TEXT("MatB_Metalic"), 1.f));
		M.Scalars.Add(TEXT("RoughnessScale"), Scalar(TEXT("Roughness"), 1.f) * Scalar(TEXT("MatA_Roughness"), 1.f));
		M.Scalars.Add(TEXT("LayerRoughness"), Scalar(TEXT("Roughness"), 1.f) * Scalar(TEXT("MatB_Roughness"), 1.f));
		M.Vectors.Add(TEXT("LayerBaseColor"), Color);
		const FLinearColor TileA = Vector(TEXT("MatA_UVTiling"), FLinearColor(1, 1, 0, 0));
		const FLinearColor TileB = Vector(TEXT("MatB_UVTiling"), FLinearColor(1, 1, 0, 0));
		M.Vectors.Add(TEXT("UVTilingOffset"), FLinearColor(TileA.R, TileA.G, 0, 0));
		M.Vectors.Add(TEXT("BaseUVTilingOffset"), FLinearColor(TileA.R, TileA.G, 0, 0));
		M.Vectors.Add(TEXT("LayerUVTilingOffset"), FLinearColor(TileB.R, TileB.G, 0, 0));
		SetUV(TEXT("UseUV1"), UV(TEXT("MatA_UseSecondaryUV")), !M.NormalSlot.IsEmpty() || !M.MaskSlot.IsEmpty() || !M.EmissiveSlot.IsEmpty());
		SetUV(TEXT("UseBaseUV1"), UV(TEXT("MatA_UseSecondaryUV")), !M.BaseSlot.IsEmpty());
		SetUV(TEXT("UseLayerUV1"), UV(TEXT("MatB_UseSecondaryUV")), M.Scalars.FindRef(TEXT("UseLayer")) > 0 || M.Scalars.FindRef(TEXT("UseLayerMaskOcclusion")) > 0);
		SetUV(TEXT("UseLayerMaskUV1"), UV(TEXT("Mask_UseSecondaryUV")), M.Scalars.FindRef(TEXT("UseLayer")) > 0 || M.Scalars.FindRef(TEXT("UseLayerMaskOcclusion")) > 0);
	}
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
		SetUV(TEXT("UseLayerUV1"), UV(TEXT("Layer1_UseSecondaryUV")), M.Scalars.FindRef(TEXT("UseLayer")) > 0 || M.Scalars.FindRef(TEXT("UseLayerMaskOcclusion")) > 0);
		SetUV(TEXT("UseLayerMaskUV1"), UV(TEXT("LDOAMap_UseSecondaryUV")), M.Scalars.FindRef(TEXT("UseLayer")) > 0 || M.Scalars.FindRef(TEXT("UseLayerMaskOcclusion")) > 0);
		FLinearColor LayerUV = Vector(TEXT("UV_Tiling_Offset1"), FLinearColor(1, 1, 0, 0));
		LayerUV.R *= Scalar(TEXT("UV_Tiling1"), 1);
		LayerUV.G *= Scalar(TEXT("UV_Tiling1"), 1);
		M.Vectors.Add(TEXT("LayerUVTilingOffset"), LayerUV);
		M.Vectors.Add(TEXT("LayerMaskUVTilingOffset"), FLinearColor(1, 1, 0, 0));
		M.Vectors.Add(TEXT("LayerBaseColor"), Vector(TEXT("BaseColor1"), FLinearColor::White));
		M.Scalars.Add(TEXT("LayerRoughness"), Scalar(TEXT("Roughness1"), 1));
		M.Scalars.Add(TEXT("LayerMetallic"), Scalar(TEXT("Metallic"), 1));
		M.Scalars.Add(TEXT("LayerBlend"), 1);
		if (Scalar(TEXT("LayerMask_HeightBlend1"), 0) != 0)
		{
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "SourceHeightBlendNotReproduced", "LayerMask_HeightBlend1 is active. V3 blends the two surfaces with LDOA/vertex red; source height blending is not reproduced.").ToString());
		}
	}
	if (M.Parent == TEXT("M_DD2SurfaceV3") && bLymo)
	{
		M.Parent = TEXT("M_DD2SurfaceV3_Layered");
		M.ExtraTextureSlots.Add(TEXT("LayerMaskMap"), TEXT("LayerMaskOcclusionMap"));
		SetUV(TEXT("UseLayerMaskUV1"), UV(TEXT("LayerMask_Use_SecondaryUV")));
		M.Scalars.Add(TEXT("UseLayerMaskOcclusion"), 1);
		M.Scalars.Add(TEXT("UseLayerVertexColor"), 0);
		M.Scalars.Add(TEXT("LayerBlend"), 1);
		M.Vectors.Add(TEXT("LayerMaskUVTilingOffset"), FLinearColor(1, 1, 0, 0));
		// Without a unique surface, the foundation is the opaque base, not a blue-mask blend over white.
		const float BaseUV = UV(bLymoUniqueBase ? TEXT("LayerMask_Use_SecondaryUV") : TEXT("BaseLayer_Use_SecondaryUV"));
		SetUV(TEXT("UseUV1"), BaseUV);
		SetUV(TEXT("UseBaseUV1"), BaseUV);
		const FLinearColor BaseTransform = bLymoUniqueBase ? FLinearColor(1, 1, 0, 0) : Tiling;
		M.Vectors.Add(TEXT("UVTilingOffset"), BaseTransform);
		M.Vectors.Add(TEXT("BaseUVTilingOffset"), BaseTransform);
		M.Scalars.Add(TEXT("UseLayerFoundation"), bLymoUniqueBase ? 1.f : 0.f);
		if (bLymoUniqueBase)
		{
			M.ExtraTextureSlots.Add(TEXT("LayerFoundationBaseMap"), TEXT("BaseDielectricMapBase"));
			M.ExtraSRGBTextures.Add(TEXT("LayerFoundationBaseMap"));
			M.ExtraTextureSlots.Add(TEXT("LayerFoundationPackedMap"), TEXT("NormalRoughnessCavityMapBase"));
			SetUV(TEXT("UseLayerFoundationUV1"), UV(TEXT("BaseLayer_Use_SecondaryUV")));
			M.Vectors.Add(TEXT("LayerFoundationUVTilingOffset"), Tiling);
			M.Vectors.Add(TEXT("LayerFoundationBaseColor"), Color);
			M.Scalars.Add(TEXT("LayerFoundationRoughness"), Scalar(TEXT("Roughness"), 1));
		}
		M.Scalars.Add(TEXT("LayerMetallic"), 1);
		for (int32 Layer = 1; Layer <= 2; ++Layer)
		{
			const FString Suffix = FString::FromInt(Layer);
			const FString Prefix = Layer == 1 ? TEXT("Layer") : TEXT("Layer2");
			const FString Base = TEXT("BaseDielectricMap") + Suffix, Packed = TEXT("NormalRoughnessCavityMap") + Suffix;
			const bool bPresent = D.Textures.Contains(Base) && D.Textures.Contains(Packed);
			M.Scalars.Add(FName(*(TEXT("Use") + Prefix)), bPresent ? 1.f : 0.f);
			if (!bPresent) continue;
			M.ExtraTextureSlots.Add(FName(*(Prefix + TEXT("BaseMap"))), Base);
			M.ExtraSRGBTextures.Add(FName(*(Prefix + TEXT("BaseMap"))));
			M.ExtraTextureSlots.Add(FName(*(Prefix + TEXT("PackedMap"))), Packed);
			SetUV(FName(*(TEXT("Use") + Prefix + TEXT("UV1"))), UV(TEXT("ExtraLayer_Use_SecondaryUV")));
			FLinearColor Transform = Vector(*(TEXT("UV_Tiling_Offset") + Suffix), FLinearColor(1, 1, 0, 0));
			Transform.R *= Scalar(*(TEXT("UV_Tiling") + Suffix), 1);
			Transform.G *= Scalar(*(TEXT("UV_Tiling") + Suffix), 1);
			M.Vectors.Add(FName(*(Prefix + TEXT("UVTilingOffset"))), Transform);
			M.Vectors.Add(FName(*(Prefix + TEXT("BaseColor"))), Vector(*(TEXT("BaseColor") + Suffix), FLinearColor::White));
			M.Scalars.Add(FName(*(Prefix + TEXT("Roughness"))), Scalar(*(TEXT("Roughness") + Suffix), 1));
		}
		if (!D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_1Layer_Dirt.mmtr"), ESearchCase::IgnoreCase) &&
			!D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_1Layer_Common_Dirt.mmtr"), ESearchCase::IgnoreCase) &&
			!D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_2Layer_Common_Dirt.mmtr"), ESearchCase::IgnoreCase))
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateLymoSurface", "LYMO uses red/green extra layers and alpha occlusion; blue mixes the foundation only when a unique base surface exists. DirtWearMap, wear, height/brightness masking and advanced UV transforms are not reproduced.").ToString());
	}
	const bool bPragTwoLayer = D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_2Layer_Common_Dirt.mmtr"), ESearchCase::IgnoreCase);
	const bool bPragCommonSingle = D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_1Layer_Common_Dirt.mmtr"), ESearchCase::IgnoreCase);
	if (bPragTwoLayer || bPragCommonSingle || D.Master.Equals(TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_1Layer_Dirt.mmtr"), ESearchCase::IgnoreCase))
	{
		M.Parent = TEXT("M_DD2SurfaceV3_Layered");
		// This graph replaces the generic layered UV selections.
		SecondarySelectors.Reset();
		M.Scalars.Add(TEXT("UsePragLymo"), 1);
		M.Scalars.Add(TEXT("PragLymoTwoLayer"), bPragTwoLayer ? 1 : 0);
		M.Scalars.Add(TEXT("PragLymoCommonSingle"), bPragCommonSingle ? 1 : 0);
		M.Scalars.Add(TEXT("PragDirtAvailable"), 1);
		M.Scalars.Add(TEXT("PragMaskAvailable"), 1);
		M.Scalars.Add(TEXT("PragFoundationBaseAvailable"), 1);
		M.Scalars.Add(TEXT("PragFoundationPackedAvailable"), 1);
		M.Scalars.Add(TEXT("PragUniqueNormalAvailable"), 1);
		const TPair<const TCHAR*, float> SourceScalars[] = {
			{TEXT("Dirt_Enable"),1}, {TEXT("DirtWearMap_Inverse"),0}, {TEXT("DirtMask_Brightness"),.44f}, {TEXT("DirtMask_Contrast"),0},
			{TEXT("DirtColorControl"),.5f}, {TEXT("DirtColor_AddBlend"),0}, {TEXT("DirtColor_Override"),1}, {TEXT("Dirt_Metallic"),0}, {TEXT("Dirt_Roughness"),2},
			{TEXT("Roughness"),1}, {TEXT("Roughness1"),1}, {TEXT("LayerMask_Brightness1"),.5f}, {TEXT("LayerMask_BrightnessMasking1"),0}, {TEXT("LayerMask_Contrast1"),0},
			{TEXT("WearMap_Inverse1"),0}, {TEXT("WearMap_Blend1"),1}, {TEXT("WearMap_NormalIntensity1"),.5f}, {TEXT("WearMap_Normal_BlendMode1"),0}, {TEXT("NormalBlend_Balance1"),1},
			{TEXT("MaterialColor_AddBlend"),0}, {TEXT("MaterialColor_AddBlend1"),0}, {TEXT("MaterialColor_Override"),0}, {TEXT("MaterialColor_Override1"),0},
			{TEXT("MaterialColor_Intensity"),1}, {TEXT("MaterialColor_Intensity1"),1}};
		for (const auto& P : SourceScalars) M.Scalars.Add(FName(*(FString(TEXT("Prag"))+P.Key)),Scalar(P.Key,P.Value));
		for (const TCHAR* Name : {TEXT("BaseColor"),TEXT("BaseColor1"),TEXT("DirtColor1"),TEXT("DirtColor2"),TEXT("DirtColor3")})
			M.Vectors.Add(FName(*(FString(TEXT("Prag"))+Name)),Vector(Name,FLinearColor::White));
		// These PS_GBuffer programs distinguish tile texture selectors from mask/color selectors.
		const float Swap = UV(TEXT("UV_Switch"));
		auto SwappedUV = [&](const TCHAR* Name) { const float S=UV(Name); return S+Swap*(1-2*S); };
		SetUV(TEXT("PragFoundationUV"), UV(TEXT("BaseLayer_Use_SecondaryUV")));
		SetUV(TEXT("PragLayerUV"), UV(TEXT("ExtraLayer_Use_SecondaryUV")), bPragTwoLayer);
		SetUV(TEXT("PragMaskUV"), SwappedUV(TEXT("LayerMask_Use_SecondaryUV")));
		SetUV(TEXT("PragOcclusionUV"), SwappedUV(TEXT("Occlusion_Use_SecondaryUV")));
		SetUV(TEXT("PragUniqueUV"), SwappedUV(TEXT("MaterialColor_Use_SecondaryUV")), (bPragCommonSingle || bPragTwoLayer) && !M.BaseSlot.IsEmpty());
		SetUV(TEXT("PragWearUV"), SwappedUV(TEXT("ExtraLayer_Use_SecondaryUV")), bPragTwoLayer && D.Textures.Contains(TEXT("WearMap1")));
		SetUV(TEXT("PragDirtUV"), UV(TEXT("DirtMap_Use_SecondaryUV")), D.Textures.Contains(TEXT("DirtWearMap")));
		auto SourceUV = [&](const TCHAR* Target,const TCHAR* Tile,const TCHAR* Transform,const TCHAR* Advanced,bool bTileTexture)
		{
			const float T=Scalar(Tile,1), A=Scalar(Advanced,0); const FLinearColor V=Vector(Transform,FLinearColor(1,1,0,0));
			const float X=FMath::Lerp(T,V.R,A), Y=FMath::Lerp(T,V.G,A);
			// Tile texture shader uses (uv + offset/scale)*effectiveScale; zero scale explicitly removes offset.
			const float OX=bTileTexture ? (V.R!=0 ? V.B/V.R*A*X : 0) : V.B*A;
			const float OY=bTileTexture ? (V.G!=0 ? V.A/V.G*A*Y : 0) : V.A*A;
			M.Vectors.Add(Target,FLinearColor(X,Y,OX,OY));
		};
		SourceUV(TEXT("PragFoundationUVTilingOffset"),TEXT("UV_Tiling"),TEXT("UV_Tiling_Offset"),TEXT("Use_AdvancedUVSetting"),true);
		SourceUV(TEXT("PragLayerUVTilingOffset"),TEXT("UV_Tiling1"),TEXT("UV_Tiling_Offset1"),TEXT("Use_AdvancedUVSetting1"),true);
		SourceUV(TEXT("PragWearUVTilingOffset"),TEXT("WearMap_Tiling1"),TEXT("WearMap_Tiling_Offset1"),TEXT("Use_AdvancedUVSetting_WearMap1"),false);
		SourceUV(TEXT("PragDirtUVTilingOffset"),TEXT("DirtWearMap_Tiling"),TEXT("DirtWearMap_Tiling_Offset"),TEXT("Use_AdvancedUVSetting_DirtWearMap"),false);
		FLinearColor Unique=Vector(TEXT("BaseAlphaMap_Tiling_Offset"),FLinearColor(1,1,0,0));
		if (Unique.R==0) Unique.B=0; if (Unique.G==0) Unique.A=0;
		M.Vectors.Add(TEXT("PragUniqueUVTilingOffset"),Unique);
		if (D.Textures.Contains(TEXT("DirtWearMap"))) M.ExtraTextureSlots.Add(TEXT("PragDirtMap"),TEXT("DirtWearMap"));
		if (bPragTwoLayer && D.Textures.Contains(TEXT("WearMap1"))) M.ExtraTextureSlots.Add(TEXT("PragWearMap"),TEXT("WearMap1"));
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE","PragLymoSourceScope","The three observed PRAG environment masters use source LYMO dirt, wear and unique-alpha color inputs. Source cavity and physical-material debug colors are not mapped to native AO; runtime state and native lighting remain approximations.").ToString());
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
		SetUV(TEXT("UseDetailUV1"), UV(TEXT("DetailMap_UseSecondaryUV")));
		FLinearColor DetailUV = Vector(TEXT("DetailMap_Tiling_Offset"), FLinearColor(1, 1, 0, 0));
		DetailUV.R *= Scalar(TEXT("BaseDetail_TilingScale"), 1);
		DetailUV.G *= Scalar(TEXT("BaseDetail_TilingScale"), 1);
		M.Vectors.Add(TEXT("DetailUVTilingOffset"), DetailUV);
		const bool bDetailMask = D.Textures.Contains(TEXT("MaskMap"));
		M.Scalars.Add(TEXT("UseDetailMask"), bDetailMask ? 1.f : 0.f);
		if (bDetailMask)
		{
			M.ExtraTextureSlots.Add(TEXT("DetailMaskMap"), TEXT("MaskMap"));
			SetUV(TEXT("UseDetailMaskUV1"), UV(TEXT("MaskMap_UseSecondaryUV")));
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
		SetUV(TEXT("UseHairTipUV1"), UV(TEXT("TipGradation_Use_SecondaryUV")));
		const bool bWildsHairAlpha = Family(TEXT("Base_ATOS_VFX_Hair_NoPDO"));
		M.Scalars.Add(TEXT("UseWildsHairAlpha"), bWildsHairAlpha ? 1.f : 0.f);
		if (bWildsHairAlpha)
		{
			// Observed source shadow shader: AlphaAdjust, AO coverage and smooth view-edge fade precede AlphaTest_Ref.
			M.Scalars.Add(TEXT("UseWildsHairDefaultAlpha"), Scalar(TEXT("Use_DefaultAlpha"), 0) > 0 ? 1.f : 0.f);
			SetUV(TEXT("UseAOUV1"), UV(TEXT("UseAOSecondaryUV")), M.Scalars.FindRef(TEXT("UseMaskAO")) > 0 || M.Scalars.FindRef(TEXT("UsePackedAO")) > 0);
			for (const auto& Pair : {TPair<const TCHAR*, const TCHAR*>(TEXT("AlphaAdjust"), TEXT("WildsHairAlphaAdjust")),
			         {TEXT("OcclusionParam"), TEXT("WildsHairOcclusion")}, {TEXT("AO_Fade_Alpha"), TEXT("WildsHairAOFadeAlpha")},
			         {TEXT("EdgeFade"), TEXT("WildsHairEdgeFade")}, {TEXT("EdgeWidth"), TEXT("WildsHairEdgeWidth")}})
			{
				M.Scalars.Add(Pair.Value, Scalar(Pair.Key, 1));
			}
			const FLinearColor HairColor = Vector(TEXT("ColorParam"), FLinearColor::White);
			M.Scalars.Add(TEXT("WildsHairColorAlpha"), HairColor.A);
			M.Vectors.Add(TEXT("HairRootColor"), HairColor);
			M.Vectors.Add(TEXT("HairTipColor"), HairColor);
		}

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
	if (bOnimushaEye)
	{
		// PS_GBuffer 0x1674e3: base alpha weights iris tint, not metallic.
		M.Scalars.Add(TEXT("UseOnimushaEye"), 1);
		M.Scalars.Add(TEXT("UseSourceOctNormal"), 1);
		M.Scalars.Add(TEXT("MetallicFromBase"), 0);
		M.Scalars.Add(TEXT("Metallic"), 0);
		M.Scalars.Add(TEXT("OnimushaEyeBaseBlendMode"), Scalar(TEXT("BaseColor_BlendMode"), 0));
		M.Scalars.Add(TEXT("OnimushaEyeSecondaryUVBlend"), Scalar(TEXT("Eye_SecondaryUVBlend"), 0));
		M.Vectors.Add(TEXT("OnimushaEyeColor"), Vector(TEXT("Eye_ColorChange"), FLinearColor(.5f, .5f, .5f, 1)));
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "OnimushaEyeNeutralApproximation", "PL_Eye retains neutral alpha-weighted iris color, UV blending, source octahedral normals and non-metallic response. UE clear coat approximates lighting; awakening textures, view-dependent refraction, caustics and runtime morphs are not reproduced. Non-zero awakening values remain in source metadata but render as neutral.").ToString());
	}
	if (bOnimushaCornea)
	{
		// PS_Forward 0x266e73: UV0 primary alpha times saturate(BaseColor.a + 0.1).
		M.bConstantColor = true;
		M.Scalars.Add(TEXT("UseOnimushaCornea"), 1);
		M.Scalars.Add(TEXT("UseSourceOctNormal"), 1);
		M.Scalars.Add(TEXT("MetallicFromBase"), 0);
		M.Scalars.Add(TEXT("Metallic"), 0);
		M.Scalars.Add(TEXT("OnimushaCorneaAlphaAdjust"), Scalar(TEXT("AlphaAdjust"), .5f));
		M.Scalars.Add(TEXT("OnimushaCorneaBaseAlpha"), Vector(TEXT("BaseColor"), FLinearColor::Black).A);
		M.Scalars.Add(TEXT("EyeShellSpecular"), .5f * Scalar(TEXT("SpecularScale"), 1));
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "OnimushaCorneaApproximation", "V_Chara_Cornea retains primary UV0 alpha, BaseColor alpha offset and source octahedral normals as native UE translucency. Secondary-alpha dithering, source fake highlights, SSRO, one-eye masks and runtime VFX are not reproduced; non-zero secondary-alpha settings remain in metadata but render with primary alpha only.").ToString());
	}
	if (bEyeShell)
	{
		M.bConstantColor = true;
		M.Vectors.Add(TEXT("BaseColor"), FLinearColor::Black);
		M.Scalars.Add(TEXT("EyeShellOcclusionStrength"), Scalar(TEXT("OcclusionStrength"), .5f));
		M.Scalars.Add(TEXT("EyeShellNormalStrength"), Scalar(TEXT("NormalStrength"), 1));
		M.Scalars.Add(TEXT("EyeShellSpecular"), Scalar(TEXT("Specular"), .5f));
		for (const TCHAR* Side : {TEXT("Top"), TEXT("Bottom"), TEXT("Inner"), TEXT("Outer")})
			for (const TCHAR* Part : {TEXT("OutlineArea"), TEXT("OutlineSmooth"), TEXT("FillArea"), TEXT("FillSmooth")})
			{
				const FString Name = FString(Side) + Part;
				M.Scalars.Add(FName(*(TEXT("EyeShell") + Name)), Scalar(*Name, FString(Part) == TEXT("OutlineArea") ? .5f : 1.f));
			}
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "PragmataEyeShellApproximation", "The observed eye shell uses its source UV0 outline/fill occlusion as translucent background attenuation with native UE surface highlights. Source HDR background blur, depth gating, fake specular, light-list response, SpecularClamp and debug views are not reproduced; normal strength uses a normalized native approximation.").ToString());
	}
	if (bOnimushaEyeAO)
	{
		M.bConstantColor = true;
		M.Scalars.Add(TEXT("UseOnimushaEyeAO"), 1);
		M.Scalars.Add(TEXT("OnimushaEyeAOAlphaAdjust"), Scalar(TEXT("AlphaAdjust"), .5f));
		M.Scalars.Add(TEXT("OnimushaEyeAOBaseAlpha"), Vector(TEXT("BaseColor"), FLinearColor::Black).A);
		M.Vectors.Add(TEXT("BaseColor"), Vector(TEXT("BaseColor"), FLinearColor::Black));
		M.MaskSlot = D.Textures.Contains(TEXT("AlphaMap")) ? TEXT("AlphaMap") : FString();
		M.Scalars.Add(TEXT("UseMaskOpacity"), M.MaskSlot.IsEmpty() ? 0.f : 1.f);
		const bool bSecond = D.Textures.Contains(TEXT("SecondAlphaMap"));
		M.Scalars.Add(TEXT("UseOnimushaEyeAOSecond"), bSecond ? 1.f : 0.f);
		if (bSecond) M.ExtraTextureSlots.Add(TEXT("OnimushaEyeAOSecondMap"), TEXT("SecondAlphaMap"));
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "OnimushaEyeAOApproximation", "V_Chara_Eye_AO retains source static alpha from AlphaMap UV0, SecondAlphaMap UV1, AlphaAdjust and BaseColor alpha. UE translucent attenuation approximates the source GBuffer-decal shadow; runtime dissolve, morph, one-eye masks and source blend/light response are not reproduced.").ToString());
	}
	if (bIrisAndSclera)
	{
		M.bConstantColor = true;
		M.Scalars.Add(TEXT("UsePragmataEye"), 1);
		M.ExtraTextureSlots.Add(TEXT("PragEyeIrisMap"), TEXT("IrisBaseMap"));
		M.ExtraSRGBTextures.Add(TEXT("PragEyeIrisMap"));
		M.ExtraTextureSlots.Add(TEXT("PragEyeScleraMap"), TEXT("ScleraMap"));
		for (const TCHAR* Name : {TEXT("ScleraColor"), TEXT("RednessColor"), TEXT("IrisColor"), TEXT("LimbusColor"), TEXT("Layer1Color"), TEXT("Layer2Color"), TEXT("Layer3Color")})
			M.Vectors.Add(FName(*(FString(TEXT("PragEye")) + Name)), Vector(Name, FLinearColor::White));
		for (const TCHAR* Name : {TEXT("RednessMask"), TEXT("RednessPower"), TEXT("ScleraStartUV"), TEXT("IrisRadius"), TEXT("IrisStartUV"), TEXT("IrisEndUV"), TEXT("BlendRadius"), TEXT("LimbusRadius"), TEXT("LimbusPower"), TEXT("OutsideLimbusRadius"), TEXT("Layer1Mask"), TEXT("Layer1Power"), TEXT("Layer2Mask"), TEXT("Layer2Power"), TEXT("Layer3Mask"), TEXT("Layer3Power")})
			M.Scalars.Add(FName(*(FString(TEXT("PragEye")) + Name)), Scalar(Name, 0));
		for (int32 Layer = 1; Layer <= 3; ++Layer)
		{
			const FString Name = FString::Printf(TEXT("Layer%dRotation"), Layer);
			M.Scalars.Add(FName(*(TEXT("PragEye") + Name)), Scalar(*Name, 0) / 360.f);
		}
		const float Angle = FMath::DegreesToRadians(Scalar(TEXT("IrisRotation"), 0));
		M.Vectors.Add(TEXT("PragEyeRotation"), FLinearColor(FMath::Cos(Angle), FMath::Sin(Angle), 0, 0));
		M.Scalars.Add(TEXT("EyeCoatRoughness"), Scalar(TEXT("Roughness"), .01f));
		if (bRe9TitleEye)
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "Re9TitleEyeApproximation", "The iris and sclera textures use the static V3 eye approximation. Lens depth, view-dependent reflections and the original UV projections are unverified.").ToString());
		else M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "PragmataEyeStaticApproximation", "The observed PRAGMATA eye shader supplies UV0 iris radius/rotation, UV1 RGB sclera veins, redness and sinusoidal limbus blending. This is a static front-view native approximation: view-dependent lens distortion, displacement, caustics, pupil deformation and layered cornea normals are not reproduced.").ToString());
	}
	if (bWater)
	{
		const TCHAR* ShallowColor = bRe9ShallowWater ? TEXT("WaterColor") : bWildsWater ? (D.Parameters.Contains(TEXT("ShallowWaterColor")) ? TEXT("ShallowWaterColor") : TEXT("ColorParam")) : bOnimushaWater ? TEXT("ShallowColor") : TEXT("WaterColor_Shallow");
		if ((bRe9ShallowWater || bWildsWater || bOnimushaWater || bPragmataWater) && D.Parameters.Contains(ShallowColor))
		{
			M.Vectors.Add(TEXT("BaseColor"), Vector(ShallowColor, FLinearColor::White));
			M.bConstantColor = true;
			if (bRe9ShallowWater) M.Scalars.Add(TEXT("Roughness"), Scalar(TEXT("Water_Roughness"), .5f));
			if (bOnimushaWater) M.Scalars.Add(TEXT("Opacity"), Scalar(TEXT("Uniform_Alpha"), 1));
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "StaticWaterColorApproximation", "This water profile uses its source water color as a constant surface approximation. Source depth blending, foam and wave inputs are not reproduced.").ToString());
		}
		M.Scalars.Add(TEXT("UseWaterDepth"), 0);
		M.Scalars.Add(TEXT("UseWaterFlow"), 0);
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "UnverifiedWaterDynamics", "Water retains source base color and opacity. Depth-color textures, normal sequences, foam, flow and runtime ripple textures are not reproduced; source depth units are unverified.").ToString());
	}
	if (bFoliage || Family(TEXT("Env_SpeedTree")))
	{
		if (bWildsFoliage || bOnimushaFoliage || bPragmataFoliage)
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateNRRTFoliage", "NRRT blue transmission and the source intensity use native foliage shading. Source scattering profiles, backface-normal adjustments and animated surface effects are not reproduced.").ToString());
		if (bMSDFOpacity)
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateMSDFCutout", "MSDF opacity uses median RGB with a static 0.5 cutout. Source derivative filtering and AlphaAdjust evaluation are not reproduced.").ToString());
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "UnverifiedFoliageDynamics", "Foliage/SpeedTree wind, interaction and billboard orientation require runtime inputs and are not reproduced.").ToString());
	}
	if (bSkin && !Master.Contains(TEXT("PreBaked")))
	{
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "UnverifiedSkinCustomization", "Skin uses native subsurface shading. Runtime face/body customization and baking inputs are not reproduced.").ToString());
		if (bOnimushaSkin)
			M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "UnverifiedOnimushaSkinMask", "The source SSSScale is retained as a uniform subsurface approximation. SSSTranslucentCavityDetailMaskMap, SSSChannel profiles and distance-dependent scattering are not reproduced.").ToString());
	}
	// NPC, event and enemy faces also store neutral color and RGB normal in the first wrinkle atlas.
	const bool bOnimushaWrinkleAtlas = D.Master.StartsWith(TEXT("MaterialShader/Master/Character/Variation/"), ESearchCase::IgnoreCase) &&
	    D.Textures.Contains(TEXT("Wrinkle_ALBMap01")) && D.Textures.Contains(TEXT("Wrinkle_NRMMap01")) &&
	    D.Textures.Contains(TEXT("RoughnessCavityTranslucentOcclusionMap"));
	if (bOnimushaWrinkleAtlas || D.Master.Equals(TEXT("MaterialShader/Master/Character/Variation/PL/V_Chara_PL_Face.mmtr"), ESearchCase::IgnoreCase))
	{
		M.Parent = TEXT("M_DD2SurfaceV3_Skin");
		M.BaseSlot = FirstSlot({TEXT("Wrinkle_ALBMap01")});
		M.NormalSlot = FirstSlot({TEXT("Wrinkle_NRMMap01")});
		M.MaskSlot = FirstSlot({TEXT("RoughnessCavityTranslucentOcclusionMap")});
		M.bMasked = false;
		M.Scalars.Add(TEXT("UseOnimushaFace"), 1);
		M.Scalars.Add(TEXT("UseFaceRCTO"), 1);
		M.Vectors.Add(TEXT("BaseUVTilingOffset"), FLinearColor(.5f, .5f, 0, 0));
		M.Vectors.Add(TEXT("UVTilingOffset"), FLinearColor(.5f, .5f, 0, 0));
		M.Scalars.Add(TEXT("UseBaseMap"), 1);
		M.Scalars.Add(TEXT("UseNormalMap"), 1);
		// The face graph samples RGB normals and RCTO independently. Cavity is
		// retained as source metadata, never silently substituted for native AO.
		M.Scalars.Add(TEXT("UsePackedRoughness"), 0);
		M.Scalars.Add(TEXT("UseMaskAO"), 0);
		M.Scalars.Add(TEXT("UseMaskOpacity"), 0);
		M.Scalars.Add(TEXT("UsePackedOpacity"), 0);
		M.Vectors.Add(TEXT("FaceBaseColor"), Vector(TEXT("BaseColor"), FLinearColor::White));
		M.Vectors.Add(TEXT("FaceMicroSkin_CavityColor"), Vector(TEXT("MicroSkin_CavityColor"), FLinearColor(.34117648f, .03529412f, .01176471f, 1)));
		const TPair<const TCHAR*, float> Parameters[] = {
			{TEXT("BaseColor_BlendMode"), 0}, {TEXT("MetalScale"), 1}, {TEXT("RoughnessScale"), 1}, {TEXT("OcclusionScale"), 1},
			{TEXT("UseAOSecondaryUV"), 0}, {TEXT("TranslucentScale"), .2f}, {TEXT("SSSScale"), .5f},
			{TEXT("MicroSkin_Tiling"), 65}, {TEXT("MicroSkin_BlendRate"), 1}, {TEXT("MicroSkin_NormalScale"), .4f},
			{TEXT("MicroSkin_CavityScale"), .3f}, {TEXT("MicroSkin_CavityColorScale"), .18f}, {TEXT("MicroSkin_RoughnessScale"), .1f},
			{TEXT("MicroSkin_FadeStart"), 1}, {TEXT("MicroSkin_FadeEnd"), 10}, {TEXT("MicroSkin_FadeMin"), 0},
			{TEXT("Sweat_Tiling"), 1}, {TEXT("Sweat_Volume"), 1}, {TEXT("Sweat_MaskAdjust"), 0}, {TEXT("Sweat_Use_OnMetal"), 0}, {TEXT("Sweat_Roughness"), .2f}};
		for (const auto& Parameter : Parameters)
			M.Scalars.Add(FName(*(FString(TEXT("Face")) + Parameter.Key)), Scalar(Parameter.Key, Parameter.Value));
		for (const auto& Slot : {TPair<FName, FString>(TEXT("FaceMicroMap"), TEXT("MicroSkin_NRRC")),
			TPair<FName, FString>(TEXT("FaceMicroMaskMap"), TEXT("MicroSkin_MaskTex")), TPair<FName, FString>(TEXT("FaceSweatMap"), TEXT("SweatMaskMap"))})
			if (D.Textures.Contains(Slot.Value)) M.ExtraTextureSlots.Add(Slot.Key, Slot.Value);
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "OnimushaNeutralFaceScope", "The face uses the neutral atlas, RGB normal, RCTO and available micro-skin and sweat inputs. Non-zero wrinkle weights are reported and retained but the imported face remains neutral. Native UE skin approximates source scattering; runtime expressions and variant-specific effects are not reproduced.").ToString());
	}
	if (M.Parent == TEXT("M_DD2SurfaceV3_Unlit"))
	{
		M.SurfaceWarnings.Add(NSLOCTEXT("RE2UE", "ApproximateVFXSurface", "VFX uses a native unlit surface approximation. Particle inputs, additive/distortion behavior and game-controlled animation are not reproduced.").ToString());
	}
	return !SecondarySelectors.IsEmpty();
}

void RE2UE::FinalizeMaterialInputs(FREPreparedMaterial& Material, FREItemResult& Result)
{
	if (Material.Scalars.FindRef(TEXT("UsePragLymo"))>0)
	{
		auto Missing = [&](const TCHAR* Code,const FText& Message)
		{
			Issue(Result,Code,TEXT("Material"),Material.Data.Name,Message.ToString(),NSLOCTEXT("RE2UE","RestorePragLymoInput","Provide the exact missing source texture to restore this effect.").ToString(),false);
		};
		if (!Material.ExtraTextures.Contains(TEXT("PragDirtMap")))
		{
			Material.Scalars.Add(TEXT("PragDirtAvailable"),0);
			Missing(TEXT("MissingPragmataDirtInput"),NSLOCTEXT("RE2UE","PragDirtInputMissing","DirtWearMap could not be decoded. Dirt modulation is disabled; the available base and layers are retained."));
		}
		if (Material.Scalars.FindRef(TEXT("PragLymoTwoLayer"))>0 && !Material.ExtraTextures.Contains(TEXT("PragWearMap")))
		{
			Material.Scalars.Add(TEXT("PragWearMap_Blend1"),0);Material.Scalars.Add(TEXT("PragWearMap_Normal_BlendMode1"),0);
			Missing(TEXT("MissingPragmataWearInput"),NSLOCTEXT("RE2UE","PragWearInputMissing","WearMap1 could not be decoded. Wear modification is disabled; the original layer mask and available layer textures are retained."));
		}
		if ((Material.Scalars.FindRef(TEXT("PragLymoTwoLayer"))>0 || Material.Scalars.FindRef(TEXT("PragLymoCommonSingle"))>0) && Material.BaseTexture.IsEmpty())
		{
			Material.Scalars.Add(TEXT("PragMaterialColor_Intensity"),0);Material.Scalars.Add(TEXT("PragMaterialColor_Intensity1"),0);
			Missing(TEXT("MissingPragmataUniqueColorInput"),NSLOCTEXT("RE2UE","PragUniqueColorInputMissing","BaseAlphaMap could not be decoded. Only its unique color overlay is disabled; the available foundation and layer are retained."));
		}
		if (!Material.ExtraTextures.Contains(TEXT("LayerMaskMap")))
		{
			Material.Scalars.Add(TEXT("PragMaskAvailable"),0);
			Missing(TEXT("MissingPragmataLymoInput"),NSLOCTEXT("RE2UE","PragLymoInputMissing","LYMO could not be decoded. Mask-driven layers and dirt are disabled and occlusion is neutral."));
		}
		const bool bUnique = Material.Scalars.FindRef(TEXT("PragLymoTwoLayer"))>0 || Material.Scalars.FindRef(TEXT("PragLymoCommonSingle"))>0;
		if (bUnique ? !Material.ExtraTextures.Contains(TEXT("LayerFoundationBaseMap")) : Material.BaseTexture.IsEmpty())
		{
			Material.Scalars.Add(TEXT("PragFoundationBaseAvailable"),0);
			Missing(TEXT("MissingPragmataFoundationColorInput"),NSLOCTEXT("RE2UE","PragFoundationColorInputMissing","Foundation ALBD could not be decoded. Only its sampled color and metallic are replaced by the source constant tint and dielectric value; available normal, roughness, layers, unique color and dirt are retained."));
		}
		if (bUnique ? !Material.ExtraTextures.Contains(TEXT("LayerFoundationPackedMap")) : Material.NormalTexture.IsEmpty())
		{
			Material.Scalars.Add(TEXT("PragFoundationPackedAvailable"),0);
			Missing(TEXT("MissingPragmataFoundationNormalInput"),NSLOCTEXT("RE2UE","PragFoundationNormalInputMissing","Foundation NRRC could not be decoded. Only its sampled normal and roughness are replaced by a flat normal and source roughness constant; available color, layers, unique color and dirt are retained."));
		}
		if (bUnique && Material.NormalTexture.IsEmpty())
		{
			Material.Scalars.Add(TEXT("PragUniqueNormalAvailable"),0);
			Missing(TEXT("MissingPragmataUniqueNormalInput"),NSLOCTEXT("RE2UE","PragUniqueNormalInputMissing","The unique NRRC could not be decoded. Only its normal contribution is replaced by an exact flat normal; available foundation, layer, color and dirt inputs are retained."));
		}
	}
	if (Material.Scalars.FindRef(TEXT("UseOnimushaFace")) > 0)
	{
		bool bNonNeutral = false;
		for (const auto& Parameter : Material.Data.Parameters)
			bNonNeutral |= Parameter.Key.StartsWith(TEXT("Wrinkle_Mask")) && Parameter.Value.ContainsByPredicate([](float V) { return V != 0; });
		if (bNonNeutral)
			Issue(Result, TEXT("UnsupportedOnimushaFaceExpression"), TEXT("Material"), Material.Data.Name,
				NSLOCTEXT("RE2UE", "OnimushaFaceNonNeutralWarning", "The face has non-zero wrinkle weights. They are retained in source metadata; the imported face uses the neutral atlas and does not reproduce that expression.").ToString(),
				NSLOCTEXT("RE2UE", "OnimushaFaceReviewNeutralAction", "Review the neutral approximation and retained source expression values.").ToString(), false);
		if (Material.BaseTexture.IsEmpty() || Material.NormalTexture.IsEmpty() || Material.MaskTexture.IsEmpty())
		{
			Material.Scalars.Add(TEXT("UseFaceRCTO"), Material.MaskTexture.IsEmpty() ? 0.f : 1.f);
			Issue(Result, TEXT("MissingOnimushaFaceInput"), TEXT("Material"), Material.Data.Name,
				NSLOCTEXT("RE2UE", "OnimushaFaceCoreMissingWarning", "A face core input could not be decoded. Available inputs retain their source mapping. Missing base uses the source color without alpha-derived metal; missing normal is flat; missing RCTO uses uniform roughness/translucency and unoccluded AO.").ToString(),
				NSLOCTEXT("RE2UE", "OnimushaFaceRestoreCoreAction", "Provide the exact missing source textures to restore the complete neutral face inputs.").ToString(), false);
		}
		if (!Material.ExtraTextures.Contains(TEXT("FaceMicroMap")) || !Material.ExtraTextures.Contains(TEXT("FaceMicroMaskMap")))
		{
			Material.Scalars.Add(TEXT("FaceMicroSkin_BlendRate"), 0);
			if (Material.ExtraTextureSlots.Contains(TEXT("FaceMicroMap")) || Material.ExtraTextureSlots.Contains(TEXT("FaceMicroMaskMap")))
			{
				Issue(Result, TEXT("MissingOnimushaFaceMicroInput"), TEXT("Material"), Material.Data.Name,
					NSLOCTEXT("RE2UE", "OnimushaFaceMicroMissingWarning", "A MicroSkin texture could not be decoded. Only the micro-skin layer is disabled; available face inputs are retained.").ToString(),
					NSLOCTEXT("RE2UE", "OnimushaFaceRestoreMicroAction", "Provide the exact micro-skin texture and mask to restore this layer.").ToString(), false);
			}
		}
		if (!Material.ExtraTextures.Contains(TEXT("FaceSweatMap")))
		{
			Material.Scalars.Add(TEXT("FaceSweat_Volume"), 0);
			if (Material.ExtraTextureSlots.Contains(TEXT("FaceSweatMap")))
			{
				Issue(Result, TEXT("MissingOnimushaFaceSweatInput"), TEXT("Material"), Material.Data.Name,
					NSLOCTEXT("RE2UE", "OnimushaFaceSweatMissingWarning", "The static sweat mask could not be decoded. Only sweat roughness modulation is disabled.").ToString(),
					NSLOCTEXT("RE2UE", "OnimushaFaceRestoreSweatAction", "Provide the exact sweat mask to restore this modulation.").ToString(), false);
			}
		}
	}
	auto Warn = [&](const FString& Code, const FString& Path, const FText& Message)
	{
		Issue(Result, Code, TEXT("Material"), Path, Message.ToString(), NSLOCTEXT("RE2UE", "ReviewImportedAppearance", "Review the imported appearance in the Material Editor.").ToString(), false);
	};
	if (Material.Scalars.FindRef(TEXT("UseOnimushaEyeAO")) > 0 && Material.MaskTexture.IsEmpty())
		Warn(TEXT("MissingOnimushaEyeAOInput"), Material.Data.Name,
		    NSLOCTEXT("RE2UE", "OnimushaEyeAOMissingAlpha", "The eye-shadow AlphaMap could not be decoded. Only this shadow layer becomes transparent; the underlying eyeball and other materials are retained."));
	const TMap<FName, FName> ExtraEffects = {
	    {TEXT("OnimushaEyeAOSecondMap"), TEXT("UseOnimushaEyeAOSecond")},
	    {TEXT("DetailMap"), TEXT("UseDetail")}, {TEXT("DetailMaskMap"), TEXT("UseDetail")},
	    {TEXT("RecolorMaskMap"), TEXT("UseRecolor")}, {TEXT("RecolorMaskMap2"), TEXT("UseRecolor")},
	    {TEXT("LayerBaseMap"), TEXT("UseLayer")}, {TEXT("LayerPackedMap"), TEXT("UseLayer")}, {TEXT("LayerMaskMap"), TEXT("UseLayer")},
	    {TEXT("LayerFoundationBaseMap"), TEXT("UseLayerFoundation")}, {TEXT("LayerFoundationPackedMap"), TEXT("UseLayerFoundation")},
	    {TEXT("Layer2BaseMap"), TEXT("UseLayer2")}, {TEXT("Layer2PackedMap"), TEXT("UseLayer2")},
	    {TEXT("VariationBaseMap"), TEXT("UseColorVariation")}, {TEXT("VariationMaskMap"), TEXT("UseColorVariation")},
	    {TEXT("IrisMaskMap"), TEXT("UseIrisColor")}};
	for (const auto& Extra : Material.ExtraTextureSlots)
	{
		if (Material.ExtraTextures.Contains(Extra.Key)) continue;
		// A missing source disables its complete effect, rather than sampling
		// a default texture that would silently change the source mask.
		const FString ExtraName = Extra.Key.ToString();
		if (ExtraName==TEXT("PragDirtMap") || ExtraName==TEXT("PragWearMap")) continue; // Specific effect and diagnostic above.
		if (ExtraName == TEXT("FaceMicroMap") || ExtraName == TEXT("FaceMicroMaskMap") || ExtraName == TEXT("FaceSweatMap")) continue; // Diagnosed above; only its layer is disabled.
		if (ExtraName.StartsWith(TEXT("SourceDetail"))) Material.Scalars.Add(TEXT("UseSourceDetail"), 0);
		else if (ExtraName.StartsWith(TEXT("PragEye"))) Material.Scalars.Add(TEXT("UsePragmataEye"), 0);
		else Material.Scalars.Add(ExtraEffects.FindChecked(Extra.Key), 0);
		if (Extra.Key == TEXT("LayerMaskMap"))
		{
			Material.Scalars.Add(TEXT("UseLayerFoundation"), 0);
			Material.Scalars.Add(TEXT("UseLayer2"), 0);
			Material.Scalars.Add(TEXT("UseLayerMaskOcclusion"), 0);
		}
		Warn(TEXT("MissingSurfaceEffect"), Material.Data.Name,
		    FText::Format(NSLOCTEXT("RE2UE", "MissingExtraSurfaceInput", "The {0} input could not be read or decoded. Its surface effect is disabled; the material can still be imported."), FText::FromString(Extra.Value)));
	}
	if (Material.Scalars.FindRef(TEXT("UseWildsHairAlpha")) > 0 && (Material.BaseTexture.IsEmpty() || Material.NormalTexture.IsEmpty() || Material.MaskTexture.IsEmpty()))
	{
		Material.Scalars.Add(TEXT("UseWildsHairAlpha"), 0);
		Warn(TEXT("MissingSurfaceEffect"), Material.Data.Name, NSLOCTEXT("RE2UE", "MissingWildsHairAlphaInput", "Hair alpha shaping requires the base, packed normal and mask textures. The incomplete effect was disabled."));
	}
	if (Material.BaseTexture.IsEmpty())
	{
		Material.Scalars.Add(TEXT("UseBaseMap"), 0);
		Material.Scalars.Add(TEXT("UseBaseOpacity"), 0);
		if (Material.Scalars.FindRef(TEXT("MetallicFromBase")) > 0)
		{
			Material.Scalars.Add(TEXT("MetallicFromBase"), 0);
			Material.Scalars.Add(TEXT("Metallic"), 0);
		}
	}
	if (Material.NormalTexture.IsEmpty())
	{
		if (Material.Scalars.FindRef(TEXT("UseOnimushaFace")) > 0) Material.Scalars.Add(TEXT("FaceMicroSkin_NormalScale"), 0);
		Material.Scalars.Add(TEXT("UseNormalMap"), 0);
		Material.Scalars.Add(TEXT("UsePackedRoughness"), 0);
		Material.Scalars.Add(TEXT("UsePackedOpacity"), 0);
		Material.Scalars.Add(TEXT("UsePackedAO"), 0);
		Material.Scalars.Add(TEXT("UsePackedTranslucency"), 0);
	}
	if (Material.MaskTexture.IsEmpty())
	{
		Material.Scalars.Add(TEXT("UseMaskOpacity"), 0);
		Material.Scalars.Add(TEXT("UseMaskMSDF"), 0);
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
