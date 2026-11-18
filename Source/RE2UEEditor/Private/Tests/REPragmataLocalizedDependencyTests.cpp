#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Operations/REExtractionDependencies.h"
#include "Operations/REValidation.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPragmataLocalizedDependencyTest, "RE2UE.MotionFsm.PragmataLocalizedTextureDependencies", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPragmataLocalizedDependencyTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	FRESourceBinding Binding;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PRAG_SOURCE_ROOT"));
	Binding.LibraryId = TEXT("PRAGMATA");
	Binding.Game = TEXT("PRAGMATA");
	FString Error;
	if (!TestTrue(TEXT("Load real PRAGMATA catalog"), Library.Load(FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PRAG_LIBRARY")), Binding.LibraryId, Error)))
	{
		AddError(Error);
		return false;
	}
	TArray<FString> PakPaths;
	FREPakSet Archives;
	if (!FREPakSet::ScanDirectory(FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PRAG_GAME_ROOT")), PakPaths, Error) || !Archives.Open(PakPaths, Error))
	{
		AddError(Error);
		return false;
	}
	const FString Texture = TEXT("natives/stm/ui/asset/ui1200/texture/ui1220_70.tex.251111100");
	const FString Graph = TEXT("leveldesign/scene/persistent/wakeuplogoflow_fsm.fsmv2");
	const TArray<FString> Languages = {TEXT("ar"), TEXT("de"), TEXT("en"), TEXT("es"), TEXT("es419"), TEXT("fr"), TEXT("it"), TEXT("ja"), TEXT("ko"), TEXT("pl"), TEXT("ptbr"), TEXT("ru"), TEXT("zhcn"), TEXT("zhtw")};
	for (const FString& Language : {FString(), FString(TEXT("ja"))})
	{
		FREAssetEntry Entry;
		Entry.Path = Graph;
		Entry.Type = TEXT("fsmv2");
		Entry.Language = Language;
		const FREPreparedAsset Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
		TestTrue(TEXT("Source graph validates"), Prepared.Result.Outcome == EREItemOutcome::Validated);
		TestFalse(TEXT("Localized texture is not a missing resource"), Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("MotionFsmReferenceMissing"); }));
		const FString Resource = TEXT("natives/stm/") + Graph + TEXT(".42") + (Language.IsEmpty() ? FString() : TEXT(".") + Language);
		FREPakExtractPlan Plan;
		FREPakWorkState State;
		FREExtractionDependencyReport Report;
		if (!Archives.MakePlan({Resource}, Plan, Error) || !RE2UE::AddExtractionDependencies(Archives, Library, Binding, {}, Plan, State, Report, Error))
		{
			AddError(Error);
			return false;
		}
		TestTrue(TEXT("Both graph versions can expand without missing files or parser errors"), Plan.MissingPaths.IsEmpty() && Plan.Issues.IsEmpty());
		for (const FString& Locale : Languages)
		{
			const FString Relative = Texture + TEXT(".") + Locale;
			const FString File = Binding.Root / Relative;
			TestTrue(TEXT("Validate identifies available variant ") + Locale, Prepared.Result.Dependencies.ContainsByPredicate([&](const FREDependencyInfo& Info) { return Info.bAvailable && Info.Path == File; }));
			const bool bPlanned = Plan.Items.ContainsByPredicate([&](const FREPakExtractItem& Item) { return Item.ResourcePath == Relative; });
			TestTrue(TEXT("Extraction includes ") + Relative, bPlanned);
			if (bPlanned)
			{
				TArray<uint8> Packed, Local;
				TestTrue(TEXT("Archive matches extracted file ") + Locale, Archives.Read(Relative, Packed, Error) && FFileHelper::LoadFileToArray(Local, *File) && Packed == Local);
			}
		}
	}
	// If a catalog declares the plain texture, a translated file on disk cannot replace it.
	FREAssetLibrary WithNeutral;
	WithNeutral.Id = Binding.LibraryId;
	WithNeutral.Game = Binding.Game;
	WithNeutral.Versions = Library.Versions;
	const FString Header = TEXT("File Path\tDisplay Name\tCategory\tTags\tPlatform\tLanguage\tVersion\n");
	const FString Logical = TEXT("ui/asset/ui1200/texture/ui1220_70.tex");
	if (!TestTrue(TEXT("Read catalog with both identities"), WithNeutral.ParseCatalog(Header + Logical + TEXT("\tPlain\tTEX\t\t\t\t251111100\n") + Logical + TEXT("\tJapanese\tTEX\t\t\tja\t251111100\n"), Error))) return false;
	FREAssetEntry GraphEntry;
	GraphEntry.Path = Graph;
	GraphEntry.Type = TEXT("fsmv2");
	const auto MissingNeutral = RE2UE::Prepare(WithNeutral, GraphEntry, Binding, false);
	TestTrue(TEXT("Missing declared neutral texture remains visible"), MissingNeutral.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("MotionFsmReferenceMissing"); }));
	return true;
}
