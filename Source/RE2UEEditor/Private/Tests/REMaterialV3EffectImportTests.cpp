#include "Misc/AutomationTest.h"
#include "HAL/PlatformMisc.h"
#include "Misc/Paths.h"
#include "Import/REAssetBuilder.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Engine/Texture2D.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialV3EffectImportTest, "RE2UE.Materials.V3EffectImport", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialV3EffectImportTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.Id = TEXT("V3Effects");
	Binding.LibraryId = Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Real DD2 source is configured"), Binding.Root.IsEmpty())) return false;
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/V3Effects_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	AddInfo(TEXT("V3 effect artifacts: ") + Request.FlatTarget);
	TSet<FString> Completed;
	struct FSample { const TCHAR* Mesh; const TCHAR* Material; const TCHAR* Feature; };
	const FSample Samples[] = {
	    {TEXT("character/_kit/_equipment/backpack/backpack_500/backpack_500_m.mesh"), TEXT("tentC_mat"), TEXT("UseDetail")},
	    {TEXT("environment/props/sm8x/sm81/sm81_177/sm81_177_01.mesh"), TEXT("_helm_601_m_turban_geoSG3"), TEXT("UseRecolor")},
	    {TEXT("environment/props/sm3x/sm31/sm31_065/sm31_065_00.mesh"), TEXT("tx_188"), TEXT("UseColorVariation")},
	    {TEXT("environment/props/sm3x/sm31/sm31_034/sm31_034_00.mesh"), TEXT("sm31_043_Mat"), TEXT("UseLayer")}};
	for (const auto& Sample : Samples)
	{
		FREAssetEntry Entry;
		Entry.Type = TEXT("mesh");
		Entry.Key = Entry.Path = Sample.Mesh;
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(TEXT("Real effect mesh prepares"), Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;
		const auto* Surface = Prepared.Materials.FindByPredicate([&](const FREPreparedMaterial& M) { return M.Data.Name == Sample.Material; });
		if (!TestNotNull(TEXT("Expected effect material resolved from real mesh"), Surface)) return false;
		TestEqual(FString(Sample.Material) + TEXT(": effect remains enabled after actual texture decoding"), Surface->Scalars.FindRef(Sample.Feature), 1.f);
		TestFalse(TEXT("Additional source textures decoded"), Surface->ExtraTextures.IsEmpty());
		FREItemResult Result = Prepared.Result;
		if (!TestTrue(TEXT("Import effect mesh"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
		const FString Logical = FPaths::GetPath(Entry.Path) / (FString(Sample.Material) + TEXT(".material"));
		auto* Instance = Cast<UMaterialInstanceConstant>(RE2UE::ExistingAsset(RE2UE::TargetPackage(Request, Logical, TEXT("MI_"))));
		if (!TestNotNull(TEXT("Effect MI exists"), Instance)) return false;
		TestTrue(TEXT("Effect MI inherits MR"), Instance->Parent->GetName().StartsWith(TEXT("MR_")));
		bool Enabled = false;
		FGuid Id;
		TestTrue(TEXT("Feature exists as a static parameter"), Instance->GetStaticSwitchParameterValue(FMaterialParameterInfo(Sample.Feature), Enabled, Id));
		TestTrue(TEXT("Feature enabled through MR inheritance"), Enabled);
		for (const auto& Extra : Surface->ExtraTextures)
		{
			UTexture* Texture = nullptr;
			TestTrue(TEXT("Extra texture parameter exists: ") + Extra.Key.ToString(), Instance->GetTextureParameterValue(FMaterialParameterInfo(Extra.Key), Texture));
			const bool bSRGB = Surface->ExtraSRGBTextures.Contains(Extra.Key);
			TestTrue(TEXT("Extra parameter references the imported source"), Texture == RE2UE::ExistingAsset(RE2UE::TextureTargetPackage(Request, Extra.Value, bSRGB)));
			if (auto* Texture2D = Cast<UTexture2D>(Texture)) TestEqual(TEXT("Extra input preserves its color/data space"), Texture2D->SRGB, bSRGB);
		}
	}
	return true;
}
