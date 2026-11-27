#include "Misc/AutomationTest.h"
#include "Operations/REValidationCache.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "HAL/FileManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREValidationCacheMigrationTest, "RE2UE.Operations.ValidationCacheMigration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREValidationCacheMigrationTest::RunTest(const FString&)
{
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("RE2UEAcceptance/ValidationCache") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString LegacyPath = Directory / TEXT("Validation.ini");
	FConfigFile Fixture;
	Fixture.SetString(TEXT("Oni|mesh"), TEXT("Signature"), TEXT("source-stamp"));
	Fixture.SetString(TEXT("Oni|mesh"), TEXT("Result"), TEXT("{\"check\":\"Passed\"}"));
	Fixture.SetArray(TEXT("Oni|mesh"), TEXT("Files"), {TEXT("10|20|first.mesh"), TEXT("30|40|second.tex")});
	Fixture.SetString(TEXT("Prag|mesh"), TEXT("Result"), TEXT("prag-result"));
	TestTrue(TEXT("Write legacy fixture"), Fixture.Write(LegacyPath));
	FString LegacyText;
	FFileHelper::LoadFileToString(LegacyText, *LegacyPath);
	const FString OniPath = RE2UE::ValidationConfig(TEXT("Oni"), Directory);
	const FString PragPath = RE2UE::ValidationConfig(TEXT("Prag"), Directory);
	TestNotEqual(TEXT("Separate bindings never share the serialized string"), OniPath, PragPath);
	TestNotEqual(TEXT("The original file is not a write target"), OniPath, LegacyPath);
	TestTrue(TEXT("Legacy registered read-only"), GConfig->FindConfigFile(LegacyPath)->NoSave);
	const FString LowerPath = RE2UE::ValidationConfig(TEXT("oni"), Directory);
	FString Value;
	TestEqual(TEXT("Case-equivalent INI binding retains one cache"), LowerPath, OniPath);
	TestTrue(TEXT("Migration retains signature"), GConfig->GetString(TEXT("Oni|mesh"), TEXT("Signature"), Value, OniPath));
	TestEqual(TEXT("Signature stays exact"), Value, FString(TEXT("source-stamp")));
	TestTrue(TEXT("Migration retains result JSON"), GConfig->GetString(TEXT("Oni|mesh"), TEXT("Result"), Value, OniPath));
	TestEqual(TEXT("Result stays exact"), Value, FString(TEXT("{\"check\":\"Passed\"}")));
	TArray<FString> Files;
	GConfig->GetArray(TEXT("Oni|mesh"), TEXT("Files"), Files, OniPath);
	TestTrue(TEXT("Repeated file stamps retain order"), Files == TArray<FString>({TEXT("10|20|first.mesh"), TEXT("30|40|second.tex")}));
	TestFalse(TEXT("Other binding is not copied"), GConfig->GetString(TEXT("Prag|mesh"), TEXT("Result"), Value, OniPath));
	TestTrue(TEXT("Other binding remains readable"), GConfig->GetString(TEXT("Prag|mesh"), TEXT("Result"), Value, PragPath));
	TestTrue(TEXT("Save migrated binding"), GConfig->FindConfigFile(OniPath)->Write(OniPath));
	TestTrue(TEXT("Save other binding"), GConfig->FindConfigFile(PragPath)->Write(PragPath));
	GConfig->Remove(OniPath);
	TestEqual(TEXT("Reload uses same path"), RE2UE::ValidationConfig(TEXT("Oni"), Directory), OniPath);
	TestTrue(TEXT("Independent disk reload retains result"), GConfig->GetString(TEXT("Oni|mesh"), TEXT("Result"), Value, OniPath));

	// Invalidation must persist an empty binding, so the legacy result cannot reappear on restart.
	FConfigFile* Oni = GConfig->FindConfigFile(OniPath);
	Oni->Remove(TEXT("Oni|mesh"));
	Oni->Dirty = true;
	TestTrue(TEXT("Save invalidation"), Oni->Write(OniPath));
	GConfig->Remove(OniPath);
	GConfig->Remove(LegacyPath);
	RE2UE::ValidationConfig(TEXT("Oni"), Directory);
	TestFalse(TEXT("Invalidated result is not resurrected"), GConfig->GetString(TEXT("Oni|mesh"), TEXT("Result"), Value, OniPath));
	TestTrue(TEXT("Other binding survives invalidation"), GConfig->GetString(TEXT("Prag|mesh"), TEXT("Result"), Value, PragPath));
	FString Unchanged;
	FFileHelper::LoadFileToString(Unchanged, *LegacyPath);
	TestEqual(TEXT("Legacy file is preserved exactly"), Unchanged, LegacyText);

	const FString UnicodePath = RE2UE::ValidationConfig(TEXT("鬼武者"), Directory);
	const FString OtherUnicodePath = RE2UE::ValidationConfig(TEXT("野蛮人"), Directory);
	TestNotEqual(TEXT("Unicode binding identities remain distinct"), UnicodePath, OtherUnicodePath);
	TestEqual(TEXT("No raw binding name in filename"), FPaths::GetBaseFilename(UnicodePath).Len(), 32);
	for (const FString& Path : {OniPath, PragPath, LowerPath, UnicodePath, OtherUnicodePath, LegacyPath})
	{
		GConfig->Remove(Path);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREValidationConcurrentSaveTest, "RE2UE.Operations.ValidationConcurrentSave", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREValidationConcurrentSaveTest::RunTest(const FString&)
{
	const FString Binding = TEXT("ConcurrentSave_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Path = RE2UE::ValidationConfig(Binding);
	const FString LocalSection = Binding + TEXT("|new");
	const FString OtherSection = Binding + TEXT("|other-editor");
	GConfig->SetString(*LocalSection, TEXT("Result"), TEXT("Local"), Path);

	FConfigFile OtherEditor;
	OtherEditor.SetString(*OtherSection, TEXT("Result"), TEXT("Other"));
	OtherEditor.NoSave = false;
	if (!TestTrue(TEXT("Second editor saves its checked entry"), OtherEditor.Write(Path)))
	{
		return false;
	}
	TestTrue(TEXT("Publish local changes to the current disk revision"), RE2UE::SaveValidation(Binding, {LocalSection}));

	FConfigFile Saved;
	Saved.Read(Path);
	FString Found;
	TestTrue(TEXT("Persisted the local entry"), Saved.GetString(*LocalSection, TEXT("Result"), Found) && Found == TEXT("Local"));
	TestTrue(TEXT("Retained the other editor entry"), Saved.GetString(*OtherSection, TEXT("Result"), Found) && Found == TEXT("Other"));
	GConfig->Remove(Path);
	IFileManager::Get().Delete(*Path);
	return true;
}
