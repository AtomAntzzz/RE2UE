#include "Misc/AutomationTest.h"
#include "Operations/REMaterialSurface.h"
#include "Import/REMaterialRoute.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOnimushaEyeInputsTest, "RE2UE.Materials.OnimushaEye.SourceInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOnimushaEyeInputsTest::RunTest(const FString&)
{
	FREPreparedMaterial M;
	M.Parent = TEXT("M_DD2SurfaceV3");
	M.Data.Master = TEXT("MaterialShader/Master/Character/Variation/PL/V_Chara_PL_Eye.mmtr");
	M.Data.Textures = {{TEXT("BaseDielectricMap"), TEXT("eye_ALBD.tex")}, {TEXT("NormalRoughnessOcclusionMap"), TEXT("eye_NRRO.tex")}};
	M.Data.Parameters = {{TEXT("Eye_ColorChange"), {.2f, .3f, .4f, 1}}, {TEXT("BaseColor_BlendMode"), {0}}, {TEXT("Eye_SecondaryUVBlend"), {.25f}}, {TEXT("EyeAwake_Eyes_BlendRate"), {0}}};
	RE2UE::DescribeSurface(M, 2);
	TestEqual(TEXT("Reuse eye family"), M.Parent, FString(TEXT("M_DD2SurfaceV3_Eye")));
	TestEqual(TEXT("Alpha is not metal"), M.Scalars.FindRef(TEXT("MetallicFromBase")), 0.f);
	TestEqual(TEXT("Source dielectric"), M.Scalars.FindRef(TEXT("Metallic")), 0.f);
	TestEqual(TEXT("Continuous UV blend"), M.Scalars.FindRef(TEXT("OnimushaEyeSecondaryUVBlend")), .25f);
	TestEqual(TEXT("Zero base blend survives"), M.Scalars.FindRef(TEXT("OnimushaEyeBaseBlendMode")), 0.f);
	TestEqual(TEXT("Source iris color"), M.Vectors.FindRef(TEXT("OnimushaEyeColor")), FLinearColor(.2f, .3f, .4f, 1));
	const auto Route = RE2UE::DescribeMaterialRoute(M);
	TestTrue(TEXT("Source color is structural"), Route.Switches.FindRef(TEXT("UseOnimushaEye")));
	TestTrue(TEXT("Source normal is structural"), Route.Switches.FindRef(TEXT("UseSourceOctNormal")));
	TestFalse(TEXT("No inverse-alpha metallic map"), Route.Switches.FindRef(TEXT("UseMetallicMap")));
	FREPreparedMaterial Other;
	Other.Parent = TEXT("M_DD2SurfaceV3"); Other.Data = M.Data;
	Other.Data.Master = TEXT("Other/V_Chara_PL_Eye.mmtr");
	RE2UE::DescribeSurface(Other, 2);
	TestEqual(TEXT("Unverified path keeps existing alpha mapping"), Other.Scalars.FindRef(TEXT("MetallicFromBase")), 1.f);
	const FString Identity = RE2UE::DescribeMaterialRoute(Other).Name();
	Other.Scalars.Add(TEXT("UseOnimushaEye"), 0);
	TestEqual(TEXT("Inactive switch retains existing MR identity"), RE2UE::DescribeMaterialRoute(Other).Name(), Identity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOnimushaEyeRealMissingTest, "RE2UE.Materials.OnimushaEye.RealMissingInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOnimushaEyeRealMissingTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_ONIMUSHA_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Actual source root is configured"), Root.IsEmpty())) return false;
	const FString Relative = TEXT("art/model/character/ch0/ch001_00/10/ch001_00_10.mdf2");
	const FString Source = Root / TEXT("natives/stm") / (Relative + TEXT(".51"));
	TArray<uint8> Bytes;
	TArray<FREMaterial> Materials;
	FString Error;
	if (!TestTrue(TEXT("Read actual head MDF"), FFileHelper::LoadFileToArray(Bytes, *Source)) ||
	    !TestTrue(TEXT("Parse actual head MDF"), RE2UE::ReadMdf(Bytes, Source, Materials, Error))) return false;
	const FREMaterial* Eye = Materials.FindByPredicate([](const FREMaterial& M) { return M.Name == TEXT("human_eyeball_01_Mat"); });
	if (!TestNotNull(TEXT("Actual eye exists"), Eye)) return false;
	const FString TestRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/OnimushaEyeMissing") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	for (const FString Missing : {FString(), FString(TEXT("BaseDielectricMap")), FString(TEXT("NormalRoughnessOcclusionMap"))})
	{
		FREAssetLibrary Library;
		Library.Id = Library.Game = TEXT("ONIMUSHA");
		Library.Versions = {{TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251111100")}};
		FRESourceBinding Binding;
		Binding.LibraryId = Binding.Game = TEXT("ONIMUSHA");
		Binding.Platform = TEXT("stm");
		Binding.Root = TestRoot / (Missing.IsEmpty() ? TEXT("Complete") : Missing);
		const FString Target = Binding.Root / TEXT("natives/stm") / (Relative + TEXT(".51"));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Target), true);
		if (!TestTrue(TEXT("Copy unchanged MDF"), FFileHelper::SaveArrayToFile(Bytes, *Target))) return false;
		const FString MissingPath = Missing.IsEmpty() ? FString() : Eye->Textures.FindChecked(Missing);
		for (const auto& Texture : Eye->Textures)
		{
			if (Texture.Value == MissingPath) continue;
			for (bool Streaming : {false, true})
			{
				const FString Leaf = (Streaming ? TEXT("natives/stm/streaming/") : TEXT("natives/stm/")) + Texture.Value + TEXT(".251111100");
				const FString From = Root / Leaf, To = Binding.Root / Leaf;
				if (Streaming && !IFileManager::Get().FileExists(*From)) continue;
				IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
				if (!TestEqual(TEXT("Copy exact eye texture: ") + Texture.Key, IFileManager::Get().Copy(*To, *From), COPY_OK)) return false;
			}
		}
		FREAssetEntry Entry;
		Entry.Type = TEXT("mdf2");
		Entry.Key = Entry.Path = Relative;
		const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(TEXT("Partial MDF remains usable"), Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;
		const auto* M = Prepared.Materials.FindByPredicate([](const FREPreparedMaterial& P) { return P.Data.Name == TEXT("human_eyeball_01_Mat"); });
		if (!TestNotNull(TEXT("Eye survives actual Prepare"), M)) return false;
		TestEqual(TEXT("Exact source eye branch retained"), M->Scalars.FindRef(TEXT("UseOnimushaEye")), 1.f);
		TestEqual(TEXT("Source oct decode retained"), M->Scalars.FindRef(TEXT("UseSourceOctNormal")), 1.f);
		TestEqual(TEXT("Non-metallic with either input absent"), M->Scalars.FindRef(TEXT("Metallic")), 0.f);
		TestEqual(TEXT("Only absent base removes source color"), M->Scalars.FindRef(TEXT("UseBaseMap")), Missing == TEXT("BaseDielectricMap") ? 0.f : 1.f);
		TestEqual(TEXT("Only absent normal flattens normal"), M->Scalars.FindRef(TEXT("UseNormalMap")), Missing == TEXT("NormalRoughnessOcclusionMap") ? 0.f : 1.f);
		TestEqual(TEXT("Only absent normal removes packed roughness"), M->Scalars.FindRef(TEXT("UsePackedRoughness")), Missing == TEXT("NormalRoughnessOcclusionMap") ? 0.f : 1.f);
		TestEqual(TEXT("Only absent normal removes packed AO"), M->Scalars.FindRef(TEXT("UsePackedAO")), Missing == TEXT("NormalRoughnessOcclusionMap") ? 0.f : 1.f);
		if (!Missing.IsEmpty()) TestTrue(TEXT("Exact missing texture is reported"), Prepared.Result.Issues.ContainsByPredicate([&](const FREIssue& I) { return I.Code == TEXT("MissingSource") && I.Path.Contains(MissingPath, ESearchCase::IgnoreCase); }));
	}
	AddInfo(TEXT("Actual-byte isolated cases: ") + TestRoot);
	return true;
}
