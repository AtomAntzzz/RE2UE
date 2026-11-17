#include "Misc/AutomationTest.h"
#include "Operations/REMaterialSurface.h"
#include "Import/REMaterialRoute.h"

namespace
{
FREPreparedMaterial FaceFixture()
{
    FREPreparedMaterial M;
    M.Data.Name = TEXT("ch001_00_10_skin_Mat");
    M.Data.Master = TEXT("MaterialShader/Master/Character/Variation/PL/V_Chara_PL_Face.mmtr");
    M.Data.Textures = {{TEXT("Wrinkle_ALBMap01"), TEXT("face_ALBD.tex")}, {TEXT("Wrinkle_NRMMap01"), TEXT("face_NRM.tex")},
        {TEXT("RoughnessCavityTranslucentOcclusionMap"), TEXT("face_RCTO.tex")}, {TEXT("MicroSkin_NRRC"), TEXT("micro_NRRC.tex")},
        {TEXT("MicroSkin_MaskTex"), TEXT("NullWhite.tex")}, {TEXT("SweatMaskMap"), TEXT("sweat_MSK1.tex")}};
    M.Data.Parameters = {{TEXT("BaseColor"), {1, 1, 1, 1}}, {TEXT("MicroSkin_Tiling"), {65}}, {TEXT("MicroSkin_NormalScale"), {.4f}},
        {TEXT("MicroSkin_BlendRate"), {1}}, {TEXT("MicroSkin_RoughnessScale"), {.1f}}, {TEXT("Sweat_Volume"), {1}},
        {TEXT("SSSScale"), {.5f}}, {TEXT("Wrinkle_Mask01_04"), {0, 0, 0, 0}}};
    return M;
}
void BindFaceFixture(FREPreparedMaterial& M)
{
    M.BaseTexture = TEXT("face_ALBD.tex"); M.NormalTexture = TEXT("face_NRM.tex"); M.MaskTexture = TEXT("face_RCTO.tex");
    M.ExtraTextures = {{TEXT("FaceMicroMap"), TEXT("micro_NRRC.tex")}, {TEXT("FaceMicroMaskMap"), TEXT("NullWhite.tex")},
        {TEXT("FaceSweatMap"), TEXT("sweat_MSK1.tex")}};
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOnimushaFaceTest, "RE2UE.Materials.OnimushaFace.SourceInputs",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOnimushaFaceTest::RunTest(const FString&)
{
    auto M = FaceFixture();
    RE2UE::DescribeSurface(M, 1);
    TestEqual(TEXT("Exact PL face routes to native Skin"), M.Parent, FString(TEXT("M_DD2SurfaceV3_Skin")));
    TestEqual(TEXT("Neutral atlas base slot"), M.BaseSlot, FString(TEXT("Wrinkle_ALBMap01")));
    TestEqual(TEXT("Full RGB neutral normal slot"), M.NormalSlot, FString(TEXT("Wrinkle_NRMMap01")));
    TestEqual(TEXT("RCTO remains independent from normal"), M.MaskSlot, FString(TEXT("RoughnessCavityTranslucentOcclusionMap")));
    TestEqual(TEXT("Specialized source path enabled"), M.Scalars.FindRef(TEXT("UseOnimushaFace")), 1.f);
    TestEqual(TEXT("Micro tiling retained"), M.Scalars.FindRef(TEXT("FaceMicroSkin_Tiling")), 65.f);
    TestEqual(TEXT("Micro normal strength retained"), M.Scalars.FindRef(TEXT("FaceMicroSkin_NormalScale")), .4f);
    TestEqual(TEXT("Static sweat is active"), M.Scalars.FindRef(TEXT("FaceSweat_Volume")), 1.f);
    TestEqual(TEXT("Micro map exact source slot"), M.ExtraTextureSlots.FindRef(TEXT("FaceMicroMap")), FString(TEXT("MicroSkin_NRRC")));
    TestFalse(TEXT("Micro data is not sRGB"), M.ExtraSRGBTextures.Contains(TEXT("FaceMicroMap")));
    TestFalse(TEXT("Source cavity is not silently wired as AO"), M.Scalars.FindRef(TEXT("UseMaskAO")) > 0);
    TestTrue(TEXT("Face switch is routed to the real MR"), RE2UE::DescribeMaterialRoute(M).Switches.FindRef(TEXT("UseOnimushaFace")));
    auto Inactive = M; Inactive.Scalars.Remove(TEXT("UseOnimushaFace"));
    const FString LegacyRoute = RE2UE::DescribeMaterialRoute(Inactive).Name();
    Inactive.Scalars.Add(TEXT("UseOnimushaFace"), 0);
    TestEqual(TEXT("Inactive switch preserves existing route identity"), RE2UE::DescribeMaterialRoute(Inactive).Name(), LegacyRoute);
    BindFaceFixture(M);
    FREItemResult Ready; RE2UE::FinalizeMaterialInputs(M, Ready);
    TestFalse(TEXT("Complete neutral source is not blocked"), Ready.Check == ERECheckState::Blocked);
    auto Other = FaceFixture(); Other.Data.Master = TEXT("Other/V_Chara_PL_Face_Custom.mmtr");
    RE2UE::DescribeSurface(Other, 1);
    TestEqual(TEXT("Unverified face variant is not opted in"), Other.Scalars.FindRef(TEXT("UseOnimushaFace")), 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOnimushaFaceBoundaryTest, "RE2UE.Materials.OnimushaFace.Boundaries",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOnimushaFaceBoundaryTest::RunTest(const FString&)
{
    auto Expression = FaceFixture(); Expression.Data.Parameters[TEXT("Wrinkle_Mask01_04")][2] = .4f;
    RE2UE::DescribeSurface(Expression, 1); BindFaceFixture(Expression);
    FREItemResult Unsupported; RE2UE::FinalizeMaterialInputs(Expression, Unsupported);
    TestFalse(TEXT("Expression approximation does not discard available mesh/material content"), Unsupported.Outcome == EREItemOutcome::Failed);
    TestEqual(TEXT("Neutral face remains explicitly available"), Expression.Scalars.FindRef(TEXT("UseOnimushaFace")), 1.f);
    TestTrue(TEXT("Expression cause is explicit"), Unsupported.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("UnsupportedOnimushaFaceExpression"); }));
    auto Missing = FaceFixture(); RE2UE::DescribeSurface(Missing, 1); BindFaceFixture(Missing);
    Missing.ExtraTextures.Remove(TEXT("FaceMicroMap"));
    FREItemResult MissingResult; RE2UE::FinalizeMaterialInputs(Missing, MissingResult);
    TestFalse(TEXT("Missing optional micro layer does not discard the material"), MissingResult.Outcome == EREItemOutcome::Failed);
    TestEqual(TEXT("Missing micro disables only its blend"), Missing.Scalars.FindRef(TEXT("FaceMicroSkin_BlendRate")), 0.f);
    TestEqual(TEXT("Available face core retained"), Missing.Scalars.FindRef(TEXT("UseOnimushaFace")), 1.f);
    TestTrue(TEXT("Missing input cause is explicit"), MissingResult.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("MissingOnimushaFaceMicroInput"); }));
    Missing.BaseTexture.Reset();
    FREItemResult CoreMissing; RE2UE::FinalizeMaterialInputs(Missing, CoreMissing);
    TestFalse(TEXT("Missing core follows existing optional material policy"), CoreMissing.Outcome == EREItemOutcome::Failed);
    TestEqual(TEXT("Available Face channels retain source graph"), Missing.Scalars.FindRef(TEXT("UseOnimushaFace")), 1.f);
    TestEqual(TEXT("Missing base stops source metal-alpha inference"), Missing.Scalars.FindRef(TEXT("UseBaseMap")), 0.f);
    TestEqual(TEXT("Present source RGB normal remains enabled"), Missing.Scalars.FindRef(TEXT("UseNormalMap")), 1.f);
    Missing.MaskTexture.Reset();
    FREItemResult MaskMissing; RE2UE::FinalizeMaterialInputs(Missing, MaskMissing);
    TestEqual(TEXT("Missing RCTO has explicit uniform approximation"), Missing.Scalars.FindRef(TEXT("UseFaceRCTO")), 0.f);
    TestEqual(TEXT("Missing RCTO does not lose RGB normal"), Missing.Scalars.FindRef(TEXT("UseNormalMap")), 1.f);
    Missing.NormalTexture.Reset();
    FREItemResult NormalMissing; RE2UE::FinalizeMaterialInputs(Missing, NormalMissing);
    TestEqual(TEXT("Missing normal disables source normal"), Missing.Scalars.FindRef(TEXT("UseNormalMap")), 0.f);
    TestEqual(TEXT("Missing normal also disables micro normal perturbation"), Missing.Scalars.FindRef(TEXT("FaceMicroSkin_NormalScale")), 0.f);
    TestEqual(TEXT("Remaining atlas normals retain half UV"), Missing.Vectors.FindChecked(TEXT("UVTilingOffset")), FLinearColor(.5f, .5f, 0, 0));
    return true;
}
