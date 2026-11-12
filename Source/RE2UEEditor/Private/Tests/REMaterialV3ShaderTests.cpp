#include "Misc/AutomationTest.h"
#include "Import/REMaterialRoute.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "MaterialShared.h"
#include "ShaderCompiler.h"
#include "RHI.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialV3ShaderTest, "RE2UE.Materials.V3CompiledRoutes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialV3ShaderTest::RunTest(const FString&)
{
	if (GUsingNullRHI)
	{
		AddWarning(TEXT("V3 shader compilation requires a rendering RHI; run this test with D3D12."));
		return true;
	}
	const FString Folder = TEXT("/Game/RE2UEAcceptance/V3ShaderRoutes_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	AddInfo(TEXT("Compiled route artifacts: ") + Folder);
	TArray<UMaterialInstanceConstant*> Routes;
	for (const FString& Family : {FString(), FString(TEXT("Layered")), FString(TEXT("Foliage")), FString(TEXT("Skin")), FString(TEXT("Hair")),
	         FString(TEXT("Eye")), FString(TEXT("Water")), FString(TEXT("Decal")), FString(TEXT("Unlit"))})
	{
		RE2UE::FREMaterialRoute Config;
		Config.Parent = TEXT("M_DD2SurfaceV3") + (Family.IsEmpty() ? FString() : TEXT("_") + Family);
		auto* Parent = LoadObject<UMaterial>(nullptr, *(TEXT("/RE2UE/Materials/") + Config.Parent + TEXT(".") + Config.Parent));
		if (!TestNotNull(TEXT("V3 family asset exists: ") + Family, Parent)) return false;
		Config.BlendMode = Family == TEXT("Water") || Family == TEXT("Decal") ? BLEND_Translucent : BLEND_Masked;
		Config.bTwoSided = Family == TEXT("Foliage") || Family == TEXT("Hair");
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Parent->GetAllStaticSwitchParameterInfo(Infos, Ids);
		// Exercise optional function branches, not just all-disabled parent defaults.
		for (const auto& Info : Infos) Config.Switches.Add(Info.Name, true);
		Config.Switches.Add(TEXT("NormalRG"), false); // AG and RG are alternative decoders.
		Config.Switches.Add(TEXT("UseBaseOpacity"), false);
		Config.Switches.Add(TEXT("UsePackedOpacity"), false); // Use the independent opacity mask.
		Config.Switches.Add(TEXT("UseLayerVertexColor"), false); // Compile the layer texture branch.
		const FString PackageName = Folder / Config.Name();
		auto* Route = NewObject<UMaterialInstanceConstant>(CreatePackage(*PackageName), FName(Config.Name()), RF_Public | RF_Standalone);
		FAssetRegistryModule::AssetCreated(Route);
		RE2UE::ApplyMaterialRoute(Route, Parent, Config);
		{
			FMaterialUpdateContext Update;
			Update.AddMaterialInstance(Route);
			Route->ForceRecompileForRendering(EMaterialShaderPrecompileMode::Default);
		}
		Routes.Add(Route);
	}
	GShaderCompilingManager->FinishAllCompilation();
	for (auto* Route : Routes)
	{
		const FMaterialResource* Resource = Route->GetMaterialResource(GMaxRHIShaderPlatform);
		if (!TestNotNull(TEXT("Material resource exists: ") + Route->GetName(), Resource)) return false;
		for (const FString& Error : Resource->GetCompileErrors()) AddError(Route->GetName() + TEXT(": ") + Error);
		TestTrue(TEXT("Shader map completed: ") + Route->GetName(), Resource->IsGameThreadShaderMapComplete());
		TestTrue(TEXT("Compiled shader map is available: ") + Route->GetName(), Resource->GetGameThreadShaderMap() != nullptr);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		TestTrue(TEXT("Compiled route is saved"), UPackage::SavePackage(Route->GetOutermost(), Route,
		    *FPackageName::LongPackageNameToFilename(Route->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()), Args));
	}
	return true;
}
