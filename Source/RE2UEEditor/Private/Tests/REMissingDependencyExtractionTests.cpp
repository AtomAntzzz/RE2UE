#include "Formats/REPakReader.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Operations/REExtractionDependencies.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMissingDependencyExtractionTest, "RE2UE.Pak.ExtractMissingDependencies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMissingDependencyExtractionTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DEPENDENCY_EXTRACT_LIST"));
	if (Manifest.IsEmpty())
	{
		AddInfo(TEXT("Set RE2UE_DEPENDENCY_EXTRACT_LIST, RE2UE_DEPENDENCY_GAME_ROOT and RE2UE_DEPENDENCY_OUTPUT_ROOT to extract a verified dependency manifest."));
		return true;
	}
	const FString GameRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DEPENDENCY_GAME_ROOT"));
	const FString OutputRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DEPENDENCY_OUTPUT_ROOT"));
	if (!TestFalse(TEXT("Explicit game root"), GameRoot.IsEmpty()) || !TestFalse(TEXT("Explicit output root"), OutputRoot.IsEmpty()))
	{
		return false;
	}
	TArray<FString> Resources, PakPaths;
	FString Error;
	if (!TestTrue(TEXT("Read dependency manifest"), FFileHelper::LoadFileToStringArray(Resources, *Manifest)) ||
	    !TestTrue(TEXT("Find native archives"), FREPakSet::ScanDirectory(GameRoot, PakPaths, Error)))
	{
		AddError(Error);
		return false;
	}
	FREPakSet Archives;
	FREPakExtractPlan Plan;
	if (!TestTrue(TEXT("Open native archives"), Archives.Open(PakPaths, Error)) || !TestTrue(TEXT("Resolve exact dependency paths"), Archives.MakePlan(Resources, Plan, Error)))
	{
		AddError(Error);
		return false;
	}
	// This base texture is absent from the published list but exists in the current PAK.
	// Derive it through a real MDF seed, using the same helper as the extraction preview.
	FREPakExtractPlan MaterialPlan;
	FREPakWorkState State;
	const FString Seed = TEXT("natives/stm/environment/props/sm8x/sm82/sm82_046/sm82_046_00.mdf2.51");
	const FString MissingBase = TEXT("natives/stm/environment/textures/sm82_032_albd.tex.251211553");
	const FString MissingStreaming = TEXT("natives/stm/streaming/environment/textures/sm82_032_albd.tex.251211553");
	if (!TestTrue(TEXT("Plan actual MDF seed"), Archives.MakePlan({Seed}, MaterialPlan, Error)) ||
	    !TestTrue(TEXT("Resolve native material texture dependencies"), RE2UE::AddDD2MaterialTextureDependencies(Archives, TEXT("251211553"), TEXT("stm"), MaterialPlan, State, Error)))
	{
		AddError(Error);
		return false;
	}
	TestTrue(TEXT("MDF restores missing list base texture"), MaterialPlan.Items.ContainsByPredicate([&](const FREPakExtractItem& Item) { return Item.ResourcePath == MissingBase; }));
	TestTrue(TEXT("MDF restores matching streaming texture"), MaterialPlan.Items.ContainsByPredicate([&](const FREPakExtractItem& Item) { return Item.ResourcePath == MissingStreaming; }));
	const int32 DependencyCount = MaterialPlan.Items.Num();
	const uint64 DependencyBytes = MaterialPlan.TotalBytes;
	TestTrue(TEXT("Repeated expansion succeeds"), RE2UE::AddDD2MaterialTextureDependencies(Archives, TEXT("251211553"), TEXT("stm"), MaterialPlan, State, Error));
	TestEqual(TEXT("Dependencies deduplicated"), MaterialPlan.Items.Num(), DependencyCount);
	TestEqual(TEXT("Dependency byte totals deduplicated"), MaterialPlan.TotalBytes, DependencyBytes);
	State.bCancel = true;
	TestFalse(TEXT("Material expansion observes cancellation"), RE2UE::AddDD2MaterialTextureDependencies(Archives, TEXT("251211553"), TEXT("stm"), MaterialPlan, State, Error));
	State.bCancel = false;
	Error.Reset();
	if (!TestEqual(TEXT("Every requested dependency exists in PAK"), Plan.Items.Num(), Resources.Num()) || !TestTrue(TEXT("No missing manifest entries"), Plan.MissingPaths.IsEmpty()) ||
	    !TestTrue(TEXT("No undecodable manifest entries"), Plan.Issues.IsEmpty()))
	{
		return false;
	}
	// Existing files are deliberately preserved. Source PAKs are opened read-only by FREPakSet.
	if (!TestTrue(TEXT("Native dependency extraction completes"), FREPakSet::Extract(Plan, OutputRoot, State, Error, false)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("No failed writes"), State.FailedFiles.load(), 0);
	TestEqual(TEXT("Every dependency written or already present"), State.CompletedFiles.load() + State.SkippedFiles.load(), Plan.Items.Num());
	for (const FREPakExtractItem& Item : Plan.Items)
	{
		if (!TestEqual(TEXT("Output byte length: ") + Item.ResourcePath, IFileManager::Get().FileSize(*(OutputRoot / Item.ResourcePath)), int64(Item.Entry.UncompressedSize)))
		{
			return false;
		}
	}
	AddInfo(FString::Printf(TEXT("Native dependency extraction: %d written, %d existing, %d failed, %llu bytes planned."),
	    State.CompletedFiles.load(),
	    State.SkippedFiles.load(),
	    State.FailedFiles.load(),
	    Plan.TotalBytes));
	return true;
}
