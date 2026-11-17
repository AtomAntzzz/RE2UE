#include "Misc/AutomationTest.h"
#include "Operations/REMaterialSurface.h"
#include "Import/REMaterialRoute.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOnimushaEyeAOInputsTest, "RE2UE.Materials.OnimushaEyeAO.SourceInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOnimushaEyeAOInputsTest::RunTest(const FString&)
{
	FREPreparedMaterial Source;
	Source.Parent = TEXT("M_DD2SurfaceV3");
	Source.Data.Master = TEXT("MaterialShader/Master/Character/Variation/V_Chara_Eye_AO.mmtr");
	Source.Data.Textures = {{TEXT("AlphaMap"), TEXT("eye_ALP.tex")}, {TEXT("SecondAlphaMap"), TEXT("secondary.tex")}};
	Source.Data.Parameters = {{TEXT("BaseColor"), {0, 0, 0, 0}}, {TEXT("AlphaAdjust"), {0}}};
	Source.Data.Flags = (1u << 25) | (1u << 26);
	RE2UE::DescribeSurface(Source, 2);
	TestEqual(TEXT("Existing shell family is reused"), Source.Parent, FString(TEXT("M_DD2SurfaceV3_EyeShell")));
	TestTrue(TEXT("Soft alpha remains translucent even with source alpha-test flags"), Source.bTranslucent);
	TestFalse(TEXT("Source static alpha is not a binary UE cutout"), Source.bMasked);
	TestEqual(TEXT("Zero alpha survives defaults"), Source.Scalars.FindRef(TEXT("OnimushaEyeAOBaseAlpha")), 0.f);
	TestEqual(TEXT("Zero alpha adjustment survives defaults"), Source.Scalars.FindRef(TEXT("OnimushaEyeAOAlphaAdjust")), 0.f);
	TestEqual(TEXT("Primary mask is exact"), Source.MaskSlot, FString(TEXT("AlphaMap")));
	TestEqual(TEXT("Secondary mask is exact"), Source.ExtraTextureSlots.FindRef(TEXT("OnimushaEyeAOSecondMap")), FString(TEXT("SecondAlphaMap")));
	TestFalse(TEXT("Secondary alpha is linear"), Source.ExtraSRGBTextures.Contains(TEXT("OnimushaEyeAOSecondMap")));
	TestTrue(TEXT("Source graph switch belongs to MR"), RE2UE::DescribeMaterialRoute(Source).Switches.FindRef(TEXT("UseOnimushaEyeAO")));
	TestTrue(TEXT("Secondary source presence belongs to MR"), RE2UE::DescribeMaterialRoute(Source).Switches.FindRef(TEXT("UseOnimushaEyeAOSecond")));

	FREPreparedMaterial Other;
	Other.Parent = TEXT("M_DD2SurfaceV3");
	Other.Data = Source.Data;
	Other.Data.Master = TEXT("Other/V_Chara_Eye_AO.mmtr");
	RE2UE::DescribeSurface(Other, 2);
	TestFalse(TEXT("Same leaf in an unverified path does not opt in"), Other.bTranslucent);
	const FString Identity = RE2UE::DescribeMaterialRoute(Other).Name();
	Other.Scalars.Add(TEXT("UseOnimushaEyeAO"), 0);
	Other.Scalars.Add(TEXT("UseOnimushaEyeAOSecond"), 0);
	TestEqual(TEXT("Inactive new switches retain existing route identity"), RE2UE::DescribeMaterialRoute(Other).Name(), Identity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOnimushaEyeAORealMissingTest, "RE2UE.Materials.OnimushaEyeAO.RealMissingInputs", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOnimushaEyeAORealMissingTest::RunTest(const FString&)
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
	const FREMaterial* Shadow = Materials.FindByPredicate([](const FREMaterial& M) { return M.Name == TEXT("human_eye_shadow_Mat"); });
	if (!TestNotNull(TEXT("Actual shadow exists"), Shadow)) return false;
	const FString TestRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/OnimushaEyeAOMissing") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	for (const FString Missing : {FString(), FString(TEXT("AlphaMap")), FString(TEXT("SecondAlphaMap"))})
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
		const FString MissingPath = Missing.IsEmpty() ? FString() : Shadow->Textures.FindChecked(Missing);
		for (const auto& Texture : Shadow->Textures)
		{
			if (Texture.Value == MissingPath) continue;
			for (bool Streaming : {false, true})
			{
				const FString Leaf = (Streaming ? TEXT("natives/stm/streaming/") : TEXT("natives/stm/")) + Texture.Value + TEXT(".251111100");
				const FString From = Root / Leaf, To = Binding.Root / Leaf;
				if (Streaming && !IFileManager::Get().FileExists(*From)) continue;
				IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), true);
				if (!TestEqual(TEXT("Copy exact shadow texture: ") + Texture.Key, IFileManager::Get().Copy(*To, *From), COPY_OK)) return false;
			}
		}
		FREAssetEntry Entry;
		Entry.Type = TEXT("mdf2");
		Entry.Key = Entry.Path = Relative;
		const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(TEXT("Partial MDF remains usable"), Prepared.Result.Outcome, EREItemOutcome::Validated)) return false;
		const auto* M = Prepared.Materials.FindByPredicate([](const FREPreparedMaterial& P) { return P.Data.Name == TEXT("human_eye_shadow_Mat"); });
		if (!TestNotNull(TEXT("Shadow survives actual Prepare"), M)) return false;
		TestTrue(TEXT("Missing input never turns shadow opaque"), M->bTranslucent);
		TestEqual(TEXT("Actual source alpha"), M->Scalars.FindRef(TEXT("OnimushaEyeAOBaseAlpha")), 1.f);
		TestEqual(TEXT("Actual source adjustment"), M->Scalars.FindRef(TEXT("OnimushaEyeAOAlphaAdjust")), .5f);
		TestEqual(TEXT("Only absent primary removes shadow"), M->Scalars.FindRef(TEXT("UseMaskOpacity")), Missing == TEXT("AlphaMap") ? 0.f : 1.f);
		TestEqual(TEXT("Only absent secondary removes its multiplication"), M->Scalars.FindRef(TEXT("UseOnimushaEyeAOSecond")), Missing == TEXT("SecondAlphaMap") ? 0.f : 1.f);
		if (!Missing.IsEmpty())
			TestTrue(TEXT("Missing input has an explicit diagnostic"), Prepared.Result.Issues.ContainsByPredicate([&](const FREIssue& I)
			{ return I.Code == (Missing == TEXT("AlphaMap") ? TEXT("MissingOnimushaEyeAOInput") : TEXT("MissingSurfaceEffect")); }));
	}
	AddInfo(TEXT("Actual-byte isolated cases: ") + TestRoot);
	return true;
}
