#include "Operations/REValidation.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistSourceValidationTest, "RE2UE.Animation.SourceValidation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistSourceValidationTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("AnimationFixture");
	Library.Game = TEXT("DD2");
	Library.Versions.Add(TEXT("MOTLIST_VERSION"), TEXT("1057"));
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/AbsentAnimationFixture");
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("animation/missing.motlist");
	Entry.Type = TEXT("motlist");
	const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
	TestEqual(TEXT("MOTLIST reaches source validation"), Prepared.Result.Source, ERESourceState::Missing);
	TestTrue(TEXT("Missing animation reports MissingSource"), Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("MissingSource"); }));
	TestFalse(TEXT("MOTLIST is no longer an unsupported resource type"), Prepared.Result.Check == ERECheckState::Unsupported);
	return true;
}
