#include "REMaterialRoute.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/SecureHash.h"
#include "StaticParameterSet.h"

namespace
{
	const TArray<FName> SwitchNames = {
	    TEXT("UseBaseMap"), TEXT("NormalPacking"), TEXT("NormalRG"), TEXT("UseNormalMap"),
	    TEXT("UsePackedRoughness"), TEXT("UseBaseOpacity"), TEXT("UsePackedOpacity"), TEXT("UseMaskOpacity"),
	    TEXT("UseMaskAO"), TEXT("UsePackedAO"), TEXT("UseEmissiveMap"), TEXT("UseUV1"), TEXT("UseBaseUV1"), TEXT("UseAOUV1"),
	    TEXT("UseMaskTranslucency"), TEXT("UsePackedTranslucency"), TEXT("UseDetail"), TEXT("UseDetailUV1"),
	    TEXT("UseDetailMask"), TEXT("UseDetailMaskUV1"), TEXT("UseRecolor"), TEXT("UseLayer"), TEXT("UseLayerUV1"),
	    TEXT("UseLayerMaskUV1"), TEXT("UseLayerVertexColor"), TEXT("UseColorVariation"),
	    TEXT("UseHairTipUV1"), TEXT("UseIrisColor"), TEXT("UseWaterDepth"), TEXT("UseWaterFlow")};
	const TArray<FName> AdditionalSwitchNames = {TEXT("UseDmc5MaterialBlend"), TEXT("UseLayerFoundation"), TEXT("UseLayerFoundationUV1"), TEXT("UseLayer2"), TEXT("UseLayer2UV1"), TEXT("UseLayerMaskOcclusion"), TEXT("UseMaskMSDF"), TEXT("UseSourceDetail"), TEXT("UseSourceDetailR"), TEXT("UseSourceDetailG"), TEXT("UseSourceDetailB"), TEXT("UseSourceDetailA"), TEXT("UseSourceDetailUV1"), TEXT("UseSourceDetailMaskUV1"), TEXT("UseSourceOctNormal"), TEXT("UseOnimushaFace"), TEXT("UseFaceRCTO"), TEXT("UsePragmataEye"), TEXT("UseOnimushaEye"), TEXT("UseOnimushaCornea"), TEXT("UseOnimushaEyeAO"), TEXT("UseOnimushaEyeAOSecond"), TEXT("UsePragLymo"), TEXT("PragLymoTwoLayer"), TEXT("PragLymoCommonSingle"), TEXT("UseEmissionOnly"), TEXT("UseWildsHairAlpha"), TEXT("UseWildsHairDefaultAlpha")};
}

bool RE2UE::IsMaterialRouteScalar(FName Name)
{
	return Name == TEXT("MetallicFromBase") || SwitchNames.Contains(Name) || AdditionalSwitchNames.Contains(Name);
}

bool RE2UE::IsMaterialRouteVector(FName Name)
{
	return Name == TEXT("MaskOpacityChannel") || Name == TEXT("MaskAOChannel") || Name == TEXT("MaskTranslucencyChannel");
}

RE2UE::FREMaterialRoute RE2UE::DescribeMaterialRoute(const FREPreparedMaterial& Material)
{
	FREMaterialRoute Route;
	Route.Parent = Material.Parent;
	Route.BlendMode = Material.bTranslucent ? BLEND_Translucent : (Material.bMasked ? BLEND_Masked : BLEND_Opaque);
	Route.bTwoSided = Material.bTwoSided;
	if (Material.bMasked)
	{
		for (const TCHAR* Name : {TEXT("AlphaTestRef"), TEXT("AlphaMask_Threshold"), TEXT("AlphaMaskThreshold"), TEXT("AlphaTest_Ref"), TEXT("AlphaTestThreshold")})
		{
			if (const auto* Value = Material.Data.Parameters.Find(Name); Value && Value->Num() == 1)
			{
				Route.ClipValue = (*Value)[0];
				break;
			}
		}
	}
	for (FName Name : SwitchNames)
	{
		Route.Switches.Add(Name, Material.Scalars.FindRef(Name) > .5f);
	}
	if (Material.Scalars.FindRef(TEXT("UseMaskMSDF")) > .5f) Route.ClipValue = .5f;
	// New graph inputs default false. Omit inactive added switches so existing
	// DD2 route names (and user-edited MR assets) keep their identity.
	for (FName Name : AdditionalSwitchNames)
		if (Material.Scalars.FindRef(Name) > .5f) Route.Switches.Add(Name, true);
	const float MetallicMode = Material.Scalars.FindRef(TEXT("MetallicFromBase"));
	Route.Switches.Add(TEXT("UseMetallicMap"), MetallicMode != 0);
	Route.Switches.Add(TEXT("InvertMetallic"), MetallicMode == 1);
	Route.Switches.Add(TEXT("MaskOpacityAlpha"), Material.Vectors.FindRef(TEXT("MaskOpacityChannel")).A > .5f);
	Route.Switches.Add(TEXT("MaskAORed"), Material.Vectors.FindRef(TEXT("MaskAOChannel")).R > .5f);
	Route.Switches.Add(TEXT("MaskTranslucencyAlpha"), Material.Vectors.FindRef(TEXT("MaskTranslucencyChannel")).A > .5f);
	// Mask channel choices do not create extra routes when their input is disabled.
	for (const auto& Pair : {TPair<FName, FName>(TEXT("MaskOpacityAlpha"), TEXT("UseMaskOpacity")),
	         TPair<FName, FName>(TEXT("MaskAORed"), TEXT("UseMaskAO")),
	         TPair<FName, FName>(TEXT("MaskTranslucencyAlpha"), TEXT("UseMaskTranslucency"))})
	{
		Route.Switches.FindChecked(Pair.Key) &= Route.Switches.FindChecked(Pair.Value);
	}
	return Route;
}

FString RE2UE::FREMaterialRoute::Name() const
{
	TArray<FName> Names;
	Switches.GetKeys(Names);
	Names.Sort(FNameLexicalLess());
	uint32 ClipBits;
	FMemory::Memcpy(&ClipBits, &ClipValue, sizeof(ClipBits));
	FString Identity = FString::Printf(TEXT("%s|%d|%d|%08x"), *Parent, int32(BlendMode), bTwoSided, ClipBits);
	for (FName Key : Names)
	{
		Identity += FString::Printf(TEXT("|%s=%d"), *Key.ToString(), Switches.FindChecked(Key));
	}
	FString Family = Parent;
	Family.RemoveFromStart(TEXT("M_"));
	const TCHAR* Blend = BlendMode == BLEND_Masked ? TEXT("Masked") : (BlendMode == BLEND_Translucent ? TEXT("Translucent") : TEXT("Opaque"));
	return FString::Printf(TEXT("MR_%s_%s_%s_%s"), *Family, Blend, bTwoSided ? TEXT("TwoSided") : TEXT("OneSided"), *FMD5::HashAnsiString(*Identity));
}

FString RE2UE::MaterialRoutePackage(const FREOperationRequest& Request, const FREMaterialRoute& Route)
{
	FREOperationRequest RouteRequest = Request;
	RouteRequest.Mode = EREImportMode::OriginalPath;
	RouteRequest.ImportRoot = Request.Mode == EREImportMode::Flat ? Request.FlatTarget : Request.ImportRoot;
	return TargetPackage(RouteRequest, TEXT("MaterialRoutes/") + Route.Name() + TEXT(".material"), TEXT(""));
}

void RE2UE::ApplyMaterialRoute(UMaterialInstanceConstant* Instance, UMaterialInterface* Parent, const FREMaterialRoute& Route)
{
	Instance->PreEditChange(nullptr);
	Instance->ClearParameterValuesEditorOnly();
	Instance->SetParentEditorOnly(Parent);
	TArray<FMaterialParameterInfo> Infos;
	TArray<FGuid> Ids;
	Parent->GetAllStaticSwitchParameterInfo(Infos, Ids);
	FStaticParameterSet Parameters;
	for (int32 Index = 0; Index < Infos.Num(); ++Index)
	{
		// Families expose only the switches their graph actually consumes.
		if (const bool* Value = Route.Switches.Find(Infos[Index].Name))
		{
			Parameters.StaticSwitchParameters.Add(FStaticSwitchParameter(Infos[Index], *Value, true, Ids[Index]));
		}
	}
	FMaterialInstanceBasePropertyOverrides Overrides;
	Overrides.bOverride_BlendMode = true;
	Overrides.BlendMode = Route.BlendMode;
	Overrides.bOverride_TwoSided = true;
	Overrides.TwoSided = Route.bTwoSided;
	Overrides.bOverride_OpacityMaskClipValue = Route.BlendMode == BLEND_Masked;
	Overrides.OpacityMaskClipValue = Route.ClipValue;
	Instance->UpdateStaticPermutation(Parameters, Overrides);
	Instance->PostEditChange();
	Instance->MarkPackageDirty();
}
