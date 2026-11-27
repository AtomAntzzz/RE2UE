#include "Formats/REDependencyReader.h"
#include "Library/REAssetLibrary.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Operations/REMaterialResolver.h"
#include "Operations/REValidation.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5RendererMaterialsTest, "RE2UE.DMC5.Materials.RendererOwners", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5RendererMaterialsTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Game = TEXT("DMC5");
	Library.Versions = {{TEXT("MDF2_VERSION"), TEXT("10")}, {TEXT("MESH_VERSION"), TEXT("1808282334")}, {TEXT("TEX_VERSION"), TEXT("11")}};
	FRESourceBinding Binding;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("x64");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_ROOT"));
	const FString Root = Binding.Root / TEXT("natives/x64");
	FREMaterialResolver Resolver(Root, Library);
	struct FSample
	{
		const TCHAR* Mesh;
		const TCHAR* Source;
		const TCHAR* Ambiguous;
	};
	for (const FSample& Sample : {
		FSample{TEXT("vfx/mesh/mesh_weapon/wp00_013_0000/mesh_03_wp00_013_0000_01"), TEXT("mesh_03_wp00_013_0000_01_01.mdf2.10"), nullptr},
		FSample{TEXT("environments/location/location59/l59_03_demontree/l59_03_demontree"), TEXT("l59_03_demontree_mat.mdf2.10"), nullptr},
		FSample{TEXT("props/mesh/sm1385_infiniteloopmakaijukon/sm1385_infiniteloopmakaijukon"), nullptr, TEXT("m00_01_A_mat")},
		FSample{TEXT("ui/mesh/ui1016/glass_v"), nullptr, nullptr}})
	{
		const FString Model = (Root / Sample.Mesh) + TEXT(".mesh.1808282334");
		TArray<uint8> Bytes;
		TArray<FString> Names, Chosen, Ambiguous;
		TMap<FString, FREMaterial> Resolved;
		FString Error;
		if (!FFileHelper::LoadFileToArray(Bytes, *Model) || !RE2UE::ReadMeshMaterialNames(Bytes, Model, Names, Error))
		{
			AddError(Model + TEXT(" ") + Error);
			return false;
		}
		Resolver.Resolve(Model, Names, Resolved, Chosen, Ambiguous);
		if (Sample.Source)
		{
			TestEqual(TEXT("Complete renderer material slots"), Resolved.Num(), Names.Num());
			TestTrue(TEXT("Unique material explicitly assigned to this renderer"), Chosen.Num() == 1 && Chosen[0].EndsWith(Sample.Source));
		}
		else if (Sample.Ambiguous)
		{
			TestTrue(TEXT("Different materials assigned by real owners"), Ambiguous.Contains(Sample.Ambiguous) && !Resolved.Contains(Sample.Ambiguous));
		}
		else
		{
			TestTrue(TEXT("No owner assigns the unreferenced UI mesh"), Chosen.IsEmpty() && Resolved.IsEmpty());
		}
		FREAssetEntry Entry;
		Entry.Type = TEXT("mesh");
		Entry.Key = Entry.Path = FString(Sample.Mesh) + TEXT(".mesh");
		const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false, nullptr, &Resolver);
		const bool bReportsMissingMdf = Prepared.Result.Issues.ContainsByPredicate([](const auto& Issue)
		    { return Issue.Code == TEXT("MissingSource") && Issue.Path.EndsWith(TEXT(".mdf2.10")); });
		TestEqual(TEXT("Only an unresolved model reports the missing sibling candidate"), bReportsMissingMdf, Sample.Source == nullptr);
	}
	TestTrue(TEXT("All owner records parsed"), Resolver.GetDiagnostics().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5RenderTargetTest, "RE2UE.DMC5.Materials.RuntimeTargets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5RenderTargetTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Game = TEXT("DMC5");
	Library.Versions = {{TEXT("MDF2_VERSION"), TEXT("10")}, {TEXT("TEX_VERSION"), TEXT("11")}, {TEXT("RTEX_VERSION"), TEXT("4")}};
	FRESourceBinding Binding;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("x64");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_DMC5_ROOT"));
	FREAssetEntry Entry;
	Entry.Type = TEXT("mdf2");
	Entry.Key = Entry.Path = TEXT("props/mesh/sm0071_electronicbillboard00/sm0071_electronicbillboard00_mat.mdf2");
	const auto Result = RE2UE::Prepare(Library, Entry, Binding, false);
	TestEqual(TEXT("Material with a movie input can be validated"), Result.Result.Outcome, EREItemOutcome::Validated);
	TestTrue(TEXT("Real render-target descriptor identified"), Result.Result.Issues.ContainsByPredicate([](const auto& Issue)
	    { return Issue.Code == TEXT("RuntimeRenderTarget") && Issue.Path.EndsWith(TEXT("sm0071_electronicbillboard00_moviea.rtex.4")); }));
	TestFalse(TEXT("No missing or misversioned render-target dependency"), Result.Result.Issues.ContainsByPredicate([](const auto& Issue)
	    { return Issue.Path.EndsWith(TEXT(".rtex.11")) || (Issue.Code == TEXT("MissingSource") && Issue.Path.EndsWith(TEXT(".rtex.4"))); }));
	return true;
}
