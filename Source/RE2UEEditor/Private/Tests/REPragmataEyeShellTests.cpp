#include "Misc/AutomationTest.h"
#include "Operations/REMaterialSurface.h"
#include "Import/REMaterialRoute.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPragmataEyeShellRouteTest, "RE2UE.Materials.PragmataEyeShell.Route", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPragmataEyeShellRouteTest::RunTest(const FString&)
{
	FREPreparedMaterial Shell;
	Shell.Data.Master = TEXT("systems/materialShader/rendering/EyeShader/EyeshellShader_Master.mmtr");
	Shell.Data.Flags = 2149140496u;
	Shell.Data.Textures = {{TEXT("NormalMap"), TEXT("MasterMaterial/Textures/EyeTextures/Tearline_NRM.tex")}, {TEXT("FakeSpecular"), TEXT("MasterMaterial/Textures/EyeTextures/fake_specular.tex")}};
	Shell.Data.Parameters = {{TEXT("OcclusionStrength"), {.5f}}, {TEXT("TopOutlineArea"), {.7f}}, {TEXT("TopOutlineSmooth"), {1.38f}},
		{TEXT("TopFillArea"), {.97f}}, {TEXT("TopFillSmooth"), {.9f}}, {TEXT("NormalStrength"), {.2f}}, {TEXT("Specular"), {.5f}}, {TEXT("Roughness"), {.01f}}, {TEXT("FakeSpecularIntensity"), {0}}};
	RE2UE::DescribeSurface(Shell, 1);
	TestEqual(TEXT("Exact observed shell uses its own parent"), Shell.Parent, FString(TEXT("M_DD2SurfaceV3_EyeShell")));
	TestTrue(TEXT("Shell transmits the underlying eyeball"), Shell.bTranslucent);
	TestFalse(TEXT("Shell is not a cutout"), Shell.bMasked);
	TestTrue(TEXT("Shell has constant black attenuation color"), Shell.bConstantColor && Shell.Vectors.FindChecked(TEXT("BaseColor")).Equals(FLinearColor::Black));
	TestEqual(TEXT("Source top outline width retained"), Shell.Scalars.FindChecked(TEXT("EyeShellTopOutlineSmooth")), 1.38f);
	TestEqual(TEXT("Source top fill retained"), Shell.Scalars.FindChecked(TEXT("EyeShellTopFillArea")), .97f);
	TestEqual(TEXT("Source occlusion strength retained"), Shell.Scalars.FindChecked(TEXT("EyeShellOcclusionStrength")), .5f);
	TestEqual(TEXT("Source normal strength retained"), Shell.Scalars.FindChecked(TEXT("EyeShellNormalStrength")), .2f);
	TestEqual(TEXT("Source roughness retained"), Shell.Scalars.FindChecked(TEXT("Roughness")), .01f);
	TestEqual(TEXT("Source specular retained for native approximation"), Shell.Scalars.FindChecked(TEXT("EyeShellSpecular")), .5f);
	TestEqual(TEXT("MR owns translucent mode"), RE2UE::DescribeMaterialRoute(Shell).BlendMode, BLEND_Translucent);
	TestFalse(TEXT("Continuous occlusion stays on MI"), RE2UE::IsMaterialRouteScalar(TEXT("EyeShellOcclusionStrength")));
	TestTrue(TEXT("Approximation is explicitly reported"), !Shell.SurfaceWarnings.IsEmpty());
	FREItemResult Missing;
	RE2UE::FinalizeMaterialInputs(Shell, Missing);
	TestEqual(TEXT("Missing optional normal does not erase source attenuation"), Shell.Scalars.FindChecked(TEXT("EyeShellOcclusionStrength")), .5f);
	TestTrue(TEXT("Missing optional normal retains translucent route"), Shell.bTranslucent);

	FREPreparedMaterial Unknown;
	Unknown.Data = Shell.Data;
	Unknown.Data.Master = TEXT("EyeshellShader_Master_Unknown.mmtr");
	RE2UE::DescribeSurface(Unknown, 1);
	TestFalse(TEXT("Unproven master suffix does not inherit shell semantics"), Unknown.Parent == TEXT("M_DD2SurfaceV3_EyeShell"));
	FREPreparedMaterial Eye;
	Eye.Data.Master = TEXT("EyeballShader_Master.mmtr");
	Eye.Data.Textures = {{TEXT("IrisBaseMap"), TEXT("iris.tex")}, {TEXT("ScleraMap"), TEXT("sclera.tex")}};
	Eye.Data.Parameters = {{TEXT("IrisRadius"), {.62f}}};
	RE2UE::DescribeSurface(Eye, 2);
	TestEqual(TEXT("Underlying eyeball keeps its existing opaque family"), Eye.Parent, FString(TEXT("M_DD2SurfaceV3_Eye")));
	TestFalse(TEXT("Underlying eyeball remains opaque"), Eye.bTranslucent);
	return true;
}
