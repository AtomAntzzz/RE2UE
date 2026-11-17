#include "Misc/AutomationTest.h"
#include "Operations/REMaterialSurface.h"
#include "Import/REMaterialRoute.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
FREPreparedMaterial LymoFixture(bool bTwo)
{
    FREPreparedMaterial M;
    M.Parent = TEXT("M_DD2SurfaceV3");
    M.Data.Master = bTwo ? TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_2Layer_Common_Dirt.mmtr") : TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_1Layer_Dirt.mmtr");
    M.Data.Textures = {{TEXT("BaseDielectricMapBase"), TEXT("base_ALBD.tex")}, {TEXT("NormalRoughnessCavityMapBase"), TEXT("base_NRRC.tex")},
        {TEXT("LayerMaskOcclusionMap"), TEXT("mask_LYMO.tex")}, {TEXT("DirtWearMap"), TEXT("dirt_MSK.tex")}};
    if (bTwo)
    {
        M.Data.Textures.Add(TEXT("BaseAlphaMap"), TEXT("unique_ALBA.tex"));
        M.Data.Textures.Add(TEXT("NormalRoughnessCavityMap"), TEXT("unique_NRRC.tex"));
        M.Data.Textures.Add(TEXT("BaseDielectricMap1"), TEXT("layer_ALBD.tex"));
        M.Data.Textures.Add(TEXT("NormalRoughnessCavityMap1"), TEXT("layer_NRRC.tex"));
        M.Data.Textures.Add(TEXT("WearMap1"), TEXT("wear_MSK.tex"));
    }
    M.Data.Parameters = {{TEXT("Dirt_Roughness"), {2}}, {TEXT("Dirt_Enable"), {1}}, {TEXT("DirtMap_Use_SecondaryUV"), {1}},
        {TEXT("LayerMask_Use_SecondaryUV"), {1}}, {TEXT("Occlusion_Use_SecondaryUV"), {0}}, {TEXT("DirtWearMap_Tiling"), {6}},
        {TEXT("UV_Tiling"), {5}}, {TEXT("UV_Tiling_Offset"), {2,3,.4f,.6f}}, {TEXT("Use_AdvancedUVSetting"), {0}},
        {TEXT("UV_Switch"), {1}}, {TEXT("MaterialColor_Intensity"), {.7f}}, {TEXT("MaterialColor_Intensity1"), {.2f}}};
    return M;
}
void Bind(FREPreparedMaterial& M)
{
    M.BaseTexture = TEXT("base.tex"); M.NormalTexture = TEXT("normal.tex");
    for (const auto& Slot : M.ExtraTextureSlots) M.ExtraTextures.Add(Slot.Key, Slot.Value);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPragmataLymoTest, "RE2UE.Materials.PragmataLymo.SourceInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPragmataLymoTest::RunTest(const FString&)
{
    for (bool bTwo : {false,true})
    {
        auto M = LymoFixture(bTwo); RE2UE::DescribeSurface(M, 2);
        TestEqual(TEXT("Exact family enables source LYMO"), M.Scalars.FindRef(TEXT("UsePragLymo")), 1.f);
        TestEqual(TEXT("Layer count is structural"), M.Scalars.FindRef(TEXT("PragLymoTwoLayer")), bTwo ? 1.f : 0.f);
        TestTrue(TEXT("Exact source route switch is stored in MR"), RE2UE::DescribeMaterialRoute(M).Switches.FindRef(TEXT("UsePragLymo")));
        TestEqual(TEXT("Dirt multiplier is not clipped"), M.Scalars.FindRef(TEXT("PragDirt_Roughness")), 2.f);
        TestEqual(TEXT("Dirt selector does not use UV_Switch"), M.Scalars.FindRef(TEXT("PragDirtUV")), 1.f);
        TestEqual(TEXT("Mask source UV switch swaps channel"), M.Scalars.FindRef(TEXT("PragMaskUV")), 0.f);
        TestEqual(TEXT("AO has independent UV selector"), M.Scalars.FindRef(TEXT("PragOcclusionUV")), 1.f);
        TestEqual(TEXT("Uniform tiling ignores inactive advanced vector"), M.Vectors.FindChecked(TEXT("PragFoundationUVTilingOffset")), FLinearColor(5,5,0,0));
        TestFalse(TEXT("Dirt texture is linear"), M.ExtraSRGBTextures.Contains(TEXT("PragDirtMap")));
        Bind(M); M.ExtraTextures.Remove(TEXT("PragDirtMap"));
        FREItemResult Missing; RE2UE::FinalizeMaterialInputs(M, Missing);
        TestEqual(TEXT("Missing Dirt disables only its effect"), M.Scalars.FindRef(TEXT("PragDirtAvailable")), 0.f);
        TestEqual(TEXT("Available base remains source LYMO"), M.Scalars.FindRef(TEXT("UsePragLymo")), 1.f);
        TestTrue(TEXT("Missing Dirt is explicit"), Missing.Issues.ContainsByPredicate([](const FREIssue& I){return I.Code==TEXT("MissingPragmataDirtInput");}));
        if (bTwo)
        {
            M.ExtraTextures.Remove(TEXT("PragWearMap")); FREItemResult Wear; RE2UE::FinalizeMaterialInputs(M,Wear);
            TestEqual(TEXT("Missing Wear retains unmodified layer weight"), M.Scalars.FindRef(TEXT("PragWearMap_Blend1")), 0.f);
            TestEqual(TEXT("Missing Wear removes normal perturbation"), M.Scalars.FindRef(TEXT("PragWearMap_Normal_BlendMode1")), 0.f);
            TestEqual(TEXT("Layer remains available"), M.Scalars.FindRef(TEXT("UseLayer")), 1.f);
            M.BaseTexture.Reset(); FREItemResult Unique; RE2UE::FinalizeMaterialInputs(M,Unique);
            TestEqual(TEXT("Missing unique color keeps foundation instead of white overlay"),M.Scalars.FindRef(TEXT("PragMaterialColor_Intensity")),0.f);
            TestEqual(TEXT("Missing unique color removes layer-specific overlay intensity too"),M.Scalars.FindRef(TEXT("PragMaterialColor_Intensity1")),0.f);
        }
        M.ExtraTextures.Remove(TEXT("LayerMaskMap")); FREItemResult Mask; RE2UE::FinalizeMaterialInputs(M,Mask);
        TestEqual(TEXT("Missing LYMO disables only mask-driven terms"),M.Scalars.FindRef(TEXT("PragMaskAvailable")),0.f);
        TestEqual(TEXT("Available base still uses source path"),M.Scalars.FindRef(TEXT("UsePragLymo")),1.f);
    }
    auto Common=LymoFixture(true);
    Common.Data.Master=TEXT("MaterialShader/MasterMaterial/Master/Environment/Env_1Layer_Common_Dirt.mmtr");
    for (const TCHAR* Slot : {TEXT("BaseDielectricMap1"),TEXT("NormalRoughnessCavityMap1"),TEXT("WearMap1")}) Common.Data.Textures.Remove(Slot);
    Common.Data.Parameters.Add(TEXT("MaterialColor_Intensity"),{0});
    RE2UE::DescribeSurface(Common,2); Bind(Common);
    TestEqual(TEXT("Common-single has its own source path"),Common.Scalars.FindRef(TEXT("PragLymoCommonSingle")),1.f);
    TestEqual(TEXT("Common-single has no second surface"),Common.Scalars.FindRef(TEXT("PragLymoTwoLayer")),0.f);
    TestEqual(TEXT("No inferred extra layer"),Common.Scalars.FindRef(TEXT("UseLayer")),0.f);
    TestEqual(TEXT("Zero unique intensity is retained"),Common.Scalars.FindRef(TEXT("PragMaterialColor_Intensity")),0.f);
    TestEqual(TEXT("Unique normal has source oct encoding"),Common.Scalars.FindRef(TEXT("UseSourceOctNormal")),1.f);
    TestTrue(TEXT("Common-single identity includes its own static switch"),RE2UE::DescribeMaterialRoute(Common).Switches.FindRef(TEXT("PragLymoCommonSingle")));
    for (const FName Slot : {FName(TEXT("LayerFoundationBaseMap")),FName(TEXT("LayerFoundationPackedMap")),FName(TEXT("BaseMap")),FName(TEXT("PackedMap"))})
    {
        auto MissingCommon=Common;
        if (Slot==TEXT("BaseMap")) MissingCommon.BaseTexture.Reset();
        else if (Slot==TEXT("PackedMap")) MissingCommon.NormalTexture.Reset();
        else MissingCommon.ExtraTextures.Remove(Slot);
        FREItemResult Result;RE2UE::FinalizeMaterialInputs(MissingCommon,Result);
        TestEqual(TEXT("Partial common-single stays enabled"),MissingCommon.Scalars.FindRef(TEXT("UsePragLymo")),1.f);
        TestEqual(TEXT("Dirt survives missing unrelated input"),MissingCommon.Scalars.FindRef(TEXT("PragDirtAvailable")),1.f);
        TestEqual(TEXT("Only missing foundation color is neutral"),MissingCommon.Scalars.FindRef(TEXT("PragFoundationBaseAvailable")),Slot==TEXT("LayerFoundationBaseMap") ? 0.f : 1.f);
        TestEqual(TEXT("Only missing foundation packed input is neutral"),MissingCommon.Scalars.FindRef(TEXT("PragFoundationPackedAvailable")),Slot==TEXT("LayerFoundationPackedMap") ? 0.f : 1.f);
        TestEqual(TEXT("Only missing unique normal is neutral"),MissingCommon.Scalars.FindRef(TEXT("PragUniqueNormalAvailable")),Slot==TEXT("PackedMap") ? 0.f : 1.f);
        TestTrue(TEXT("Missing input is explicitly reported"),Result.Issues.ContainsByPredicate([](const FREIssue& I){return I.Code.StartsWith(TEXT("MissingPragmata"));}));
    }
    auto Advanced=LymoFixture(false); Advanced.Data.Parameters[TEXT("Use_AdvancedUVSetting")][0]=1;
    RE2UE::DescribeSurface(Advanced,2);
    TestEqual(TEXT("Advanced vector replaces rather than multiplies tile"),Advanced.Vectors.FindChecked(TEXT("PragFoundationUVTilingOffset")),FLinearColor(2,3,.4f,.6f));
    auto Other=LymoFixture(true); Other.Data.Master=TEXT("Other/Env_2Layer_Common_Dirt.mmtr"); RE2UE::DescribeSurface(Other,2);
    TestEqual(TEXT("Unverified path does not opt in"),Other.Scalars.FindRef(TEXT("UsePragLymo")),0.f);
    const FString Legacy=RE2UE::DescribeMaterialRoute(Other).Name(); Other.Scalars.Add(TEXT("UsePragLymo"),0);Other.Scalars.Add(TEXT("PragLymoTwoLayer"),0);Other.Scalars.Add(TEXT("PragLymoCommonSingle"),0);
    TestEqual(TEXT("Inactive source switches retain identity"),RE2UE::DescribeMaterialRoute(Other).Name(),Legacy);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPragmataLymoRealMissingTest, "RE2UE.Materials.PragmataLymo.RealMissingInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPragmataLymoRealMissingTest::RunTest(const FString&)
{
    const FString SourceRoot=FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PRAGMATA_SOURCE_ROOT"));
    if (!TestFalse(TEXT("Actual PRAG source root is configured"),SourceRoot.IsEmpty())) return false;
    struct FSample { const TCHAR* Relative; const TCHAR* Material; bool bTwo; };
    for (const FSample Sample : {
        FSample{TEXT("environment/sm/sm2x/sm23/sm23_016/sm23_016_01_mat.mdf2"),TEXT("sm23_021_A_Mat__Env_2Layer_Common_Dirt"),true},
        FSample{TEXT("environment/sm/sm2x/sm26/sm26_023/sm26_023_0005_mat.mdf2"),TEXT("sm23_016_M_Mat__Env_1Layer_Common_Dirt"),false}})
    {
    const FString Relative=Sample.Relative;
    const FString Source=SourceRoot/TEXT("natives/stm")/(Relative+TEXT(".51"));
    TArray<uint8> Bytes; TArray<FREMaterial> Materials; FString Error;
    if (!TestTrue(TEXT("Read real source MDF"),FFileHelper::LoadFileToArray(Bytes,*Source)) ||
        !TestTrue(TEXT("Decode real source MDF"),RE2UE::ReadMdf(Bytes,Source,Materials,Error))) return false;
    if (!Sample.bTwo)
    {
        int32 CommonCount=0;
        for (const auto& Data : Materials)
        {
            if (!Data.Master.EndsWith(TEXT("/Env_1Layer_Common_Dirt.mmtr"))) continue;
            FREPreparedMaterial Actual;Actual.Data=Data;Actual.Parent=TEXT("M_DD2SurfaceV3");RE2UE::DescribeSurface(Actual,2);
            TestEqual(TEXT("Actual common-single opts into the distinct source path"),Actual.Scalars.FindRef(TEXT("PragLymoCommonSingle")),1.f);
            TestEqual(TEXT("Real unique intensity is not replaced by a default"),Actual.Scalars.FindRef(TEXT("PragMaterialColor_Intensity")),Data.Parameters.FindChecked(TEXT("MaterialColor_Intensity"))[0]);
            if (Data.Name==TEXT("sm30_115_J_Mat__Env_1Layer_Common_Dirt"))
                TestEqual(TEXT("Real J counterexample disables unique color"),Actual.Scalars.FindRef(TEXT("PragMaterialColor_Intensity")),0.f);
            ++CommonCount;
        }
        TestEqual(TEXT("Three real common-single slots covered"),CommonCount,3);
    }
    const auto* Data=Materials.FindByPredicate([&](const FREMaterial& M){return M.Name==Sample.Material;});
    if (!TestNotNull(TEXT("Exact source slot exists"),Data)) return false;
    const FString TestRoot=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("RE2UE/PragLymoMissing")/FGuid::NewGuid().ToString(EGuidFormats::Digits));
    struct FCase { const TCHAR* Slot; const TCHAR* Available; const TCHAR* Issue; };
    const FCase Cases[]={
        {TEXT(""),TEXT(""),TEXT("")},
        {TEXT("BaseDielectricMapBase"),TEXT("PragFoundationBaseAvailable"),TEXT("MissingPragmataFoundationColorInput")},
        {TEXT("NormalRoughnessCavityMapBase"),TEXT("PragFoundationPackedAvailable"),TEXT("MissingPragmataFoundationNormalInput")},
        {TEXT("NormalRoughnessCavityMap"),TEXT("PragUniqueNormalAvailable"),TEXT("MissingPragmataUniqueNormalInput")},
        {TEXT("BaseAlphaMap"),TEXT("PragMaterialColor_Intensity"),TEXT("MissingPragmataUniqueColorInput")}};
    for (int32 Index=0;Index<UE_ARRAY_COUNT(Cases);++Index)
    {
        const auto& C=Cases[Index];
        FREAssetLibrary Library;Library.Id=Library.Game=TEXT("PRAGMATA");
        Library.Versions={{TEXT("MDF2_VERSION"),TEXT("51")},{TEXT("TEX_VERSION"),TEXT("251111100")}};
        FRESourceBinding Binding;Binding.LibraryId=Binding.Game=TEXT("PRAGMATA");Binding.Platform=TEXT("stm");Binding.Root=TestRoot/FString::FromInt(Index);
        const FString MdfTarget=Binding.Root/TEXT("natives/stm")/(Relative+TEXT(".51"));
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(MdfTarget),true);
        if (!TestTrue(TEXT("Copy unchanged real MDF to isolated case"),FFileHelper::SaveArrayToFile(Bytes,*MdfTarget))) return false;
        const FString MissingPath=*C.Slot ? Data->Textures.FindChecked(C.Slot) : FString();
        for (const auto& Texture:Data->Textures)
        {
            if (Texture.Value==MissingPath) continue; // Omit actual base and streaming bytes only in the isolated copy.
            for (bool Streaming:{false,true})
            {
                const FString Leaf=(Streaming ? TEXT("natives/stm/streaming/") : TEXT("natives/stm/"))+Texture.Value+TEXT(".251111100");
                const FString From=SourceRoot/Leaf,To=Binding.Root/Leaf;
                if (Streaming && !IFileManager::Get().FileExists(*From)) continue;
                IFileManager::Get().MakeDirectory(*FPaths::GetPath(To),true);
                if (!TestEqual(TEXT("Copy exact real source bytes: ")+Texture.Key,IFileManager::Get().Copy(*To,*From),COPY_OK)) return false;
            }
        }
        FREAssetEntry Entry;Entry.Type=TEXT("mdf2");Entry.Key=Entry.Path=Relative;
        const auto Prepared=RE2UE::Prepare(Library,Entry,Binding,true);
        if (!TestEqual(TEXT("Actual isolated MDF with partial inputs remains usable"),Prepared.Result.Outcome,EREItemOutcome::Validated)) return false;
        const auto* M=Prepared.Materials.FindByPredicate([&](const FREPreparedMaterial& P){return P.Data.Name==Data->Name;});
        if (!TestNotNull(TEXT("Selected source slot survives actual Prepare"),M)) return false;
        TestEqual(TEXT("All cases retain the source composition"),M->Scalars.FindRef(TEXT("UsePragLymo")),1.f);
        TestEqual(TEXT("Dirt stays available"),M->Scalars.FindRef(TEXT("PragDirtAvailable")),1.f);
        TestEqual(TEXT("Extra layer presence follows source schema"),M->Scalars.FindRef(TEXT("UseLayer")),Sample.bTwo ? 1.f : 0.f);
        TestEqual(TEXT("Common-single remains distinct from two-layer"),M->Scalars.FindRef(TEXT("PragLymoCommonSingle")),Sample.bTwo ? 0.f : 1.f);
        TestEqual(TEXT("Unique color is absent only in its missing-input case"),M->BaseTexture.IsEmpty(),FCString::Strcmp(C.Slot,TEXT("BaseAlphaMap"))==0);
        if (*C.Available) TestEqual(TEXT("Only requested missing input is neutralized"),M->Scalars.FindRef(C.Available),0.f);
        TestTrue(TEXT("Wear and Dirt are still decoded"),(!Sample.bTwo || M->ExtraTextures.Contains(TEXT("PragWearMap"))) && M->ExtraTextures.Contains(TEXT("PragDirtMap")));
        for (const TCHAR* Flag:{TEXT("PragFoundationBaseAvailable"),TEXT("PragFoundationPackedAvailable"),TEXT("PragUniqueNormalAvailable")})
            TestEqual(FString(TEXT("Only missing input changes availability: "))+Flag,M->Scalars.FindRef(Flag),FCString::Strcmp(Flag,C.Available)==0 ? 0.f : 1.f);
        if (*C.Issue) TestTrue(TEXT("The real missing file receives an explicit diagnostic"),Prepared.Result.Issues.ContainsByPredicate([&](const FREIssue& I){return I.Code==C.Issue;}));
    }
    AddInfo(TEXT("Actual-byte isolated cases: ")+TestRoot);
    }
    return true;
}
