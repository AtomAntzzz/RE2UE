#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "HAL/PlatformMisc.h"
#include "Import/REAssetBuilder.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInstanceConstant.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureColorSpaceUsageTest,
    "RE2UE.Materials.TextureColorSpaceUsage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureColorSpaceUsageTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Current source root explicitly configured"), Root.IsEmpty())) return false;
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.Id = TEXT("TextureUsage");
	Binding.LibraryId = Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = Root;
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("environment/props/sm8x/sm82/sm82_046/sm82_046_00.mesh");
	Entry.Type = TEXT("mesh");
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Prepare actual dual-use material"), Prepared.Result.Outcome, EREItemOutcome::Validated))
	{
		for (const auto& Issue : Prepared.Result.Issues) AddInfo(Issue.Message);
		return false;
	}
	TestFalse(TEXT("Color and linear usage no longer discard a material input"),
	    Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("TextureUsageConflict"); }));
	const FString Logical = TEXT("environment/textures/sm82_032_albd.tex");
	const FREPreparedMaterial* Surface = Prepared.Materials.FindByPredicate(
	    [](const FREPreparedMaterial& M) { return M.Data.Name == TEXT("sm82_032_mat"); });
	if (!TestNotNull(TEXT("Actual gem material found"), Surface)) return false;
	TestEqual(TEXT("Base color retains the real source"), Surface->BaseTexture, Logical);
	TestEqual(TEXT("ATOC retains the same real source"), Surface->MaskTexture, Logical);
	const FREPreparedTexture* Color = Prepared.Textures.FindByPredicate(
	    [&](const FREPreparedTexture& T) { return T.LogicalPath == Logical && T.bSRGB; });
	const FREPreparedTexture* Linear = Prepared.Textures.FindByPredicate(
	    [&](const FREPreparedTexture& T) { return T.LogicalPath == Logical && !T.bSRGB; });
	if (!TestNotNull(TEXT("Color usage prepared"), Color) || !TestNotNull(TEXT("Linear usage prepared"), Linear)) return false;
	TestTrue(TEXT("Source identity includes color space"), Color->Identity != Linear->Identity);
	TestEqual(TEXT("Color decode metadata"), Color->Image.GammaSpace, EGammaSpace::sRGB);
	TestEqual(TEXT("Linear decode metadata"), Linear->Image.GammaSpace, EGammaSpace::Linear);
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/TextureUsage_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString ColorPackage = Request.FlatTarget / TEXT("T_sm82_032_albd");
	const FString LinearPackage = Request.FlatTarget / TEXT("T_Linear_sm82_032_albd");
	const auto Targets = RE2UE::Targets(Prepared, Request);
	TestTrue(TEXT("Color keeps its deterministic package name"), Targets.ContainsByPredicate([&](const FREAssetTarget& T) { return T.Package == ColorPackage; }));
	TestTrue(TEXT("Linear has a separate deterministic package name"), Targets.ContainsByPredicate([&](const FREAssetTarget& T) { return T.Package == LinearPackage; }));

	// Import the decoded color texture first as a separate asset. Importing the
	// mesh later must add the linear variant without changing this texture's SRGB.
	FREPreparedAsset ColorAsset;
	ColorAsset.Type = TEXT("tex");
	ColorAsset.LogicalPath = Logical;
	ColorAsset.Source = Color->UsedSource;
	ColorAsset.Result.Key = Logical;
	ColorAsset.Result.Outcome = EREItemOutcome::Validated;
	ColorAsset.Textures.Add(*Color);
	TSet<FString> Completed;
	FREItemResult ColorResult = ColorAsset.Result;
	if (!TestTrue(TEXT("Import standalone color texture"), RE2UE::ImportPrepared(ColorAsset, Request, Completed, ColorResult))) return false;
	auto* ColorTexture = Cast<UTexture2D>(RE2UE::ExistingAsset(ColorPackage));
	if (!TestNotNull(TEXT("Standalone color texture exists"), ColorTexture)) return false;
	TestTrue(TEXT("Standalone texture starts as color"), ColorTexture->SRGB);
	FREItemResult Result = Prepared.Result;
	if (!TestTrue(TEXT("Import mesh using the same source in both color spaces"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		for (const auto& Issue : Result.Issues) AddInfo(Issue.Message);
		return false;
	}
	auto* LinearTexture = Cast<UTexture2D>(RE2UE::ExistingAsset(LinearPackage));
	if (!TestNotNull(TEXT("Native linear texture exists separately"), LinearTexture)) return false;
	TestTrue(TEXT("Two native texture objects were created"), ColorTexture != LinearTexture);
	TestTrue(TEXT("Later linear use preserves the existing color texture"), ColorTexture->SRGB);
	TestFalse(TEXT("Linear mask texture disables SRGB"), LinearTexture->SRGB);
	const FString MaterialPackage = RE2UE::TargetPackage(Request,
	    FPaths::GetPath(Entry.Path) / TEXT("sm82_032_mat.material"), TEXT("MI_"));
	auto* Material = Cast<UMaterialInstanceConstant>(RE2UE::ExistingAsset(MaterialPackage));
	if (!TestNotNull(TEXT("Native material instance exists"), Material)) return false;
	UTexture* Base = nullptr;
	UTexture* Mask = nullptr;
	TestTrue(TEXT("BaseMap parameter is bound"), Material->GetTextureParameterValue(FMaterialParameterInfo(TEXT("BaseMap")), Base));
	TestTrue(TEXT("MaskMap parameter is bound"), Material->GetTextureParameterValue(FMaterialParameterInfo(TEXT("MaskMap")), Mask));
	TestTrue(TEXT("BaseMap uses the color texture"), Base == ColorTexture);
	TestTrue(TEXT("MaskMap uses the linear texture"), Mask == LinearTexture);

	RE2UE::FREPrepareReuse Reuse;
	Reuse.Request = Request;
	Reuse.Textures.Add(ColorPackage);
	auto PartiallyReused = RE2UE::Prepare(Library, Entry, Binding, true, &Reuse);
	const FREPreparedTexture* ReusedColor = PartiallyReused.Textures.FindByPredicate(
	    [&](const FREPreparedTexture& T) { return T.LogicalPath == Logical && T.bSRGB; });
	const FREPreparedTexture* DecodedLinear = PartiallyReused.Textures.FindByPredicate(
	    [&](const FREPreparedTexture& T) { return T.LogicalPath == Logical && !T.bSRGB; });
	if (!TestNotNull(TEXT("Reuse retains color entry"), ReusedColor) || !TestNotNull(TEXT("Reuse retains linear entry"), DecodedLinear)) return false;
	TestTrue(TEXT("Color package is reused without decoding"), ReusedColor->bReuseExisting && ReusedColor->Image.RawData.IsEmpty());
	TestTrue(TEXT("Color reuse does not hide linear source decoding"), !DecodedLinear->bReuseExisting && !DecodedLinear->Image.RawData.IsEmpty());
	Reuse.Textures.Add(LinearPackage);
	auto BothReused = RE2UE::Prepare(Library, Entry, Binding, true, &Reuse);
	int32 ReusedUsages = 0;
	for (const auto& Texture : BothReused.Textures)
	{
		ReusedUsages += Texture.LogicalPath == Logical && Texture.bReuseExisting;
	}
	TestEqual(TEXT("Both named variants can be reused independently"), ReusedUsages, 2);
	return true;
}
