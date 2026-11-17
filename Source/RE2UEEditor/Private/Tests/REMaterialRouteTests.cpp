#include "Misc/AutomationTest.h"
#include "Import/REMaterialRoute.h"
#include "Import/REAssetBuilder.h"
#include "Operations/REMaterialSurface.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMaterialRouteIdentityTest, "RE2UE.Materials.RouteIdentity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMaterialRouteIdentityTest::RunTest(const FString&)
{
	FREPreparedMaterial A;
	A.Data.Textures = {{TEXT("BaseDielectricMap"), TEXT("first.tex")}, {TEXT("NormalRoughnessMap"), TEXT("normal.tex")}};
	RE2UE::DescribeSurface(A, 2);
	const auto Original = RE2UE::DescribeMaterialRoute(A);
	TestTrue(TEXT("Route name uses the requested prefix"), Original.Name().StartsWith(TEXT("MR_")));
	FREPreparedMaterial B = A;
	B.Data.Name = TEXT("DifferentAsset");
	B.BaseTexture = TEXT("another.tex");
	B.Vectors.Add(TEXT("BaseColor"), FLinearColor::Red);
	B.Scalars.Add(TEXT("Roughness"), .17f);
	TestEqual(TEXT("Texture, color and continuous values share a route"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	auto Reordered = Original;
	Reordered.Switches.Empty();
	TArray<FName> Keys;
	Original.Switches.GetKeys(Keys);
	for (int32 Index = Keys.Num() - 1; Index >= 0; --Index)
	{
		Reordered.Switches.Add(Keys[Index], Original.Switches.FindChecked(Keys[Index]));
	}
	TestEqual(TEXT("Map insertion order never changes route identity"), Reordered.Name(), Original.Name());
	B = A;
	B.bTwoSided = !A.bTwoSided;
	TestNotEqual(TEXT("Two sided is a different route"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B = A;
	B.bMasked = true;
	B.Data.Parameters.Add(TEXT("AlphaTestRef"), {.36f});
	const FString Masked = RE2UE::DescribeMaterialRoute(B).Name();
	TestNotEqual(TEXT("Masked is a different route"), Masked, Original.Name());
	B.Data.Parameters.Add(TEXT("AlphaTestRef"), {.360001f});
	TestNotEqual(TEXT("Distinct mask thresholds are not rounded into one route"), RE2UE::DescribeMaterialRoute(B).Name(), Masked);
	B.Data.Parameters.Remove(TEXT("AlphaTestRef"));
	B.Data.Parameters.Add(TEXT("AlphaMaskThreshold"), {.25f});
	TestEqual(TEXT("SpeedTree threshold spelling is retained"), RE2UE::DescribeMaterialRoute(B).ClipValue, .25f);
	B.Data.Parameters.Remove(TEXT("AlphaMaskThreshold"));
	B.Data.Parameters.Add(TEXT("AlphaTest_Ref"), {.1f});
	TestEqual(TEXT("Wilds threshold spelling is retained"), RE2UE::DescribeMaterialRoute(B).ClipValue, .1f);
	B.Data.Parameters.Remove(TEXT("AlphaTest_Ref"));
	B.Data.Parameters.Add(TEXT("AlphaTestThreshold"), {.2f});
	TestEqual(TEXT("Onimusha threshold spelling is retained"), RE2UE::DescribeMaterialRoute(B).ClipValue, .2f);
	B = A;
	B.Scalars.Add(TEXT("UseLayerFoundation"), 0);
	TestEqual(TEXT("Inactive LYMO extension preserves existing route identities"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B.Scalars.Add(TEXT("UseLayerFoundation"), 1);
	TestNotEqual(TEXT("Active LYMO foundation has a distinct route"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B = A;
	B.Scalars.Add(TEXT("UseMaskMSDF"), 0);
	TestEqual(TEXT("Inactive MSDF extension preserves old route identity"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B.Scalars.Add(TEXT("UseMaskMSDF"), 1);
	B.bMasked = true;
	B.Data.Parameters.Add(TEXT("AlphaTestRef"), {.2f});
	TestEqual(TEXT("Static MSDF preview uses distance zero as the cutout"), RE2UE::DescribeMaterialRoute(B).ClipValue, .5f);
	TestTrue(TEXT("MSDF channel decoder belongs to the MR"), RE2UE::DescribeMaterialRoute(B).Switches.FindRef(TEXT("UseMaskMSDF")));
	B = A;
	B.Scalars.Add(TEXT("UseSourceOctNormal"), 0);
	TestEqual(TEXT("Inactive source octahedral decode preserves old DD2 route identity"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B.Scalars.Add(TEXT("UseSourceOctNormal"), 1);
	TestTrue(TEXT("Observed source normal decode belongs to the MR"), RE2UE::DescribeMaterialRoute(B).Switches.FindRef(TEXT("UseSourceOctNormal")));
	TestNotEqual(TEXT("Source octahedral normals select a different route"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B = A;
	B.Scalars.Add(TEXT("UseWildsHairAlpha"), 0);
	TestEqual(TEXT("Inactive source hair alpha preserves existing routes"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B.Scalars.Add(TEXT("UseWildsHairAlpha"), 1);
	TestTrue(TEXT("Source hair alpha belongs to MR"), RE2UE::DescribeMaterialRoute(B).Switches.FindRef(TEXT("UseWildsHairAlpha")));
	TestNotEqual(TEXT("Active coverage equation selects its own route"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B = A;
	B.Scalars.Add(TEXT("UseBaseMap"), 0);
	TestNotEqual(TEXT("Static switch changes select a different route"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B = A;
	B.Parent += TEXT("_Skin");
	TestNotEqual(TEXT("Different parents never share a route"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	B = A;
	B.Data.Parameters.Add(TEXT("AlphaTestRef"), {.1f});
	TestEqual(TEXT("Opaque routes ignore an unused alpha threshold"), RE2UE::DescribeMaterialRoute(B).Name(), Original.Name());
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/RouteIdentity");
	TestEqual(TEXT("Flat imports still organize routes in their shared folder"), RE2UE::MaterialRoutePackage(Request, Original), Request.FlatTarget / TEXT("MaterialRoutes") / Original.Name());
	Request.Mode = EREImportMode::OriginalPath;
	Request.ImportRoot = TEXT("/Game/RE2UEAcceptance/RouteIdentityOriginal");
	TestEqual(TEXT("Original-path imports share routes at the import root"), RE2UE::MaterialRoutePackage(Request, Original), Request.ImportRoot / TEXT("MaterialRoutes") / Original.Name());
	FREPreparedAsset Prepared;
	Prepared.Type = TEXT("mesh");
	Prepared.LogicalPath = TEXT("test.mesh");
	Prepared.Materials = {A, A};
	Prepared.Materials[0].Data.Name = TEXT("A");
	Prepared.Materials[1].Data.Name = TEXT("B");
	int32 Routes = 0;
	for (const auto& Target : RE2UE::Targets(Prepared, Request))
	{
		Routes += Target.Identity.StartsWith(TEXT("MR_"));
	}
	TestEqual(TEXT("Plan deduplicates shared route assets"), Routes, 1);
	return true;
}
