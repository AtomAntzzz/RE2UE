#include "Operations/REValidation.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainValidationSurveyTest, "RE2UE.Survey.ChainValidation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainValidationSurveyTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("ChainSurvey");
	Library.Game = TEXT("DD2");
	Library.Versions.Add(TEXT("CHAIN_VERSION"), TEXT("55"));
	Library.Versions.Add(TEXT("CHAIN2_VERSION"), TEXT("17"));
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Real DD2 source root configured"), Binding.Root.IsEmpty())) return false;
	const FString NativeRoot = Binding.Root / TEXT("natives/stm/");
	TArray<FString> Paths;
	IFileManager::Get().FindFilesRecursive(Paths, *NativeRoot, TEXT("*.chain.55"), true, false);
	TArray<FString> Chain2Paths;
	IFileManager::Get().FindFilesRecursive(Chain2Paths, *NativeRoot, TEXT("*.chain2.17"), true, false);
	Paths.Append(Chain2Paths);
	Paths.Sort();
	TestEqual(TEXT("Declared extracted DD2 chain collection"), Paths.Num(), 368);
	int32 Validated = 0, Blocked = 0, Warning = 0;
	TArray<TSharedPtr<FJsonValue>> Files;
	for (const FString& Path : Paths)
	{
		FREAssetEntry Entry;
		Entry.Path = Path;
		FPaths::MakePathRelativeTo(Entry.Path, *NativeRoot);
		Entry.Path = FPaths::ChangeExtension(Entry.Path, TEXT(""));
		Entry.Type = FPaths::GetExtension(Entry.Path);
		Entry.Key = Entry.Path;
		const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
		TestEqual(*Entry.Path, Prepared.Result.Source, ERESourceState::Available);
		const bool bValid = Prepared.Result.Outcome == EREItemOutcome::Validated;
		if (bValid) ++Validated; else ++Blocked;
		if (Prepared.Result.Check == ERECheckState::Warning) ++Warning;
		auto File = MakeShared<FJsonObject>();
		File->SetStringField(TEXT("path"), Entry.Path);
		File->SetBoolField(TEXT("validated"), bValid);
		File->SetNumberField(TEXT("groups"), Prepared.Chain.Groups.Num());
		File->SetNumberField(TEXT("collisions"), Prepared.Chain.Collisions.Num());
		TArray<TSharedPtr<FJsonValue>> Issues;
		for (const auto& Issue : Prepared.Result.Issues)
		{
			auto Detail = MakeShared<FJsonObject>();
			Detail->SetStringField(TEXT("code"), Issue.Code);
			Detail->SetStringField(TEXT("message"), Issue.Message);
			Issues.Add(MakeShared<FJsonValueObject>(Detail));
		}
		File->SetArrayField(TEXT("issues"), Issues);
		Files.Add(MakeShared<FJsonValueObject>(File));
	}

	auto Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("total"), Paths.Num());
	Report->SetNumberField(TEXT("validated"), Validated);
	Report->SetNumberField(TEXT("blocked"), Blocked);
	Report->SetNumberField(TEXT("with_warnings"), Warning);
	Report->SetArrayField(TEXT("files"), Files);
	FString Json;
	const FString Directory = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/chain-2026-11-12");
	IFileManager::Get().MakeDirectory(*Directory, true);
	TestTrue(TEXT("Write full source validation report"), FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json)) &&
		FFileHelper::SaveStringToFile(Json, *(Directory / TEXT("validation-survey.json"))));
	AddInfo(FString::Printf(TEXT("DD2 chain sources: %d validated (%d with warnings), %d blocked; target mesh compatibility is a separate import check."), Validated, Warning, Blocked));
	return true;
}
