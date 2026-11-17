#include "Misc/AutomationTest.h"
#include "Operations/REMaterialSurface.h"
#include "Import/REMaterialRoute.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOnimushaCorneaInputsTest, "RE2UE.Materials.OnimushaCornea.SourceInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOnimushaCorneaInputsTest::RunTest(const FString&)
{
	FREPreparedMaterial Source;
	Source.Parent = TEXT("M_DD2SurfaceV3");
	Source.Data.Master = TEXT("MaterialShader/Master/Character/Variation/V_Chara_Cornea.mmtr");
	Source.Data.Textures = {{TEXT("AlphaMap"), TEXT("primary.tex")}, {TEXT("NormalRoughnessOcclusionMap"), TEXT("cornea_NRRO.tex")}};
	Source.Data.Parameters = {{TEXT("BaseColor"), {0, 0, 0, 0}}, {TEXT("AlphaAdjust"), {0}}, {TEXT("SpecularScale"), {.7f}}};
	Source.Data.Flags = (1u << 25) | (1u << 26);
	RE2UE::DescribeSurface(Source, 2);
	TestEqual(TEXT("Existing shell family is reused"), Source.Parent, FString(TEXT("M_DD2SurfaceV3_EyeShell")));
	TestTrue(TEXT("Source forward alpha uses a translucent approximation"), Source.bTranslucent);
	TestFalse(TEXT("Cornea is not a binary UE cutout"), Source.bMasked);
	TestEqual(TEXT("Zero source alpha is retained before shader offset"), Source.Scalars.FindRef(TEXT("OnimushaCorneaBaseAlpha")), 0.f);
	TestEqual(TEXT("Zero adjustment survives defaults"), Source.Scalars.FindRef(TEXT("OnimushaCorneaAlphaAdjust")), 0.f);
	TestEqual(TEXT("Primary map is exact"), Source.MaskSlot, FString(TEXT("AlphaMap")));
	TestEqual(TEXT("Source normal slot is retained"), Source.NormalSlot, FString(TEXT("NormalRoughnessOcclusionMap")));
	TestEqual(TEXT("Native F0 approximation uses source scale"), Source.Scalars.FindRef(TEXT("EyeShellSpecular")), .35f);
	const auto Route = RE2UE::DescribeMaterialRoute(Source);
	TestTrue(TEXT("Source branch belongs to MR"), Route.Switches.FindRef(TEXT("UseOnimushaCornea")));
	TestTrue(TEXT("Source normal decoder belongs to MR"), Route.Switches.FindRef(TEXT("UseSourceOctNormal")));
	FREPreparedMaterial Other;
	Other.Parent = TEXT("M_DD2SurfaceV3");
	Other.Data = Source.Data;
	Other.Data.Master = TEXT("Other/V_Chara_Cornea.mmtr");
	RE2UE::DescribeSurface(Other, 2);
	TestFalse(TEXT("Same leaf from an unverified path does not opt in"), Other.bTranslucent);
	const FString Identity = RE2UE::DescribeMaterialRoute(Other).Name();
	Other.Scalars.Add(TEXT("UseOnimushaCornea"), 0);
	TestEqual(TEXT("Inactive switch preserves route identity"), RE2UE::DescribeMaterialRoute(Other).Name(), Identity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOnimushaCorneaRealMissingTest, "RE2UE.Materials.OnimushaCornea.RealMissingInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOnimushaCorneaRealMissingTest::RunTest(const FString&)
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
	const FREMaterial* Eye = Materials.FindByPredicate([](const FREMaterial& M) { return M.Name == TEXT("human_cornea_Mat"); });
	if (!TestNotNull(TEXT("Actual eye exists"), Eye)) return false;
	const FString TestRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/OnimushaCorneaMissing") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	for (const FString Missing : {FString(), FString(TEXT("AlphaMap")), FString(TEXT("NormalRoughnessOcclusionMap"))})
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
		const auto* M = Prepared.Materials.FindByPredicate([](const FREPreparedMaterial& P) { return P.Data.Name == TEXT("human_cornea_Mat"); });
		if (!TestNotNull(TEXT("Eye survives actual Prepare"), M)) return false;
		TestTrue(TEXT("Cornea remains translucent with either input absent"), M->bTranslucent);
		TestEqual(TEXT("Actual zero BaseColor alpha retained"), M->Scalars.FindRef(TEXT("OnimushaCorneaBaseAlpha")), 0.f);
		TestEqual(TEXT("Exact source eye branch retained"), M->Scalars.FindRef(TEXT("UseOnimushaCornea")), 1.f);
		TestEqual(TEXT("Source oct decode retained"), M->Scalars.FindRef(TEXT("UseSourceOctNormal")), 1.f);
		TestEqual(TEXT("Non-metallic with either input absent"), M->Scalars.FindRef(TEXT("Metallic")), 0.f);
		TestEqual(TEXT("Only absent alpha makes this shell transparent"), M->Scalars.FindRef(TEXT("UseMaskOpacity")), Missing == TEXT("AlphaMap") ? 0.f : 1.f);
		TestEqual(TEXT("Only absent normal flattens normal"), M->Scalars.FindRef(TEXT("UseNormalMap")), Missing == TEXT("NormalRoughnessOcclusionMap") ? 0.f : 1.f);
		TestEqual(TEXT("Only absent normal removes packed roughness"), M->Scalars.FindRef(TEXT("UsePackedRoughness")), Missing == TEXT("NormalRoughnessOcclusionMap") ? 0.f : 1.f);
		TestEqual(TEXT("Only absent normal removes packed AO"), M->Scalars.FindRef(TEXT("UsePackedAO")), Missing == TEXT("NormalRoughnessOcclusionMap") ? 0.f : 1.f);
		if (!Missing.IsEmpty()) TestTrue(TEXT("Exact missing texture is reported"), Prepared.Result.Issues.ContainsByPredicate([&](const FREIssue& I) { return I.Code == TEXT("MissingSource") && I.Path.Contains(MissingPath, ESearchCase::IgnoreCase); }));
	}
	AddInfo(TEXT("Actual-byte isolated cases: ") + TestRoot);
	return true;
}
