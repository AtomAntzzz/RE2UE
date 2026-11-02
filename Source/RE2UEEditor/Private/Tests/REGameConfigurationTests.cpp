#include "RE2UESubsystem.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGameConfigurationTest, "RE2UE.Operations.GameConfiguration", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGameConfigurationTest::RunTest(const FString&)
{
	URE2UESubsystem* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/Configuration") / FGuid::NewGuid().ToString());
	IFileManager::Get().MakeDirectory(*Root, true);
	const FString MachinePath = FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Bindings.ini");
	const FString ProjectPath = FPaths::ProjectSavedDir() / TEXT("RE2UE/Settings.ini");
	const FConfigFile MachineBefore = *GConfig->FindConfigFile(MachinePath);
	const FConfigFile ProjectBefore = *GConfig->FindConfigFile(ProjectPath);
	ON_SCOPE_EXIT
	{
		*GConfig->FindConfigFile(MachinePath) = MachineBefore;
		GConfig->FindConfigFile(MachinePath)->Write(MachinePath);
		*GConfig->FindConfigFile(ProjectPath) = ProjectBefore;
		GConfig->FindConfigFile(ProjectPath)->Write(ProjectPath);
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	FRESourceBinding Binding;
	Binding.Id = TEXT("ConfigurationFixture");
	Binding.LibraryId = TEXT("ConfigurationFixture");
	Binding.Game = TEXT("TEST");
	Binding.Platform = TEXT("stm");
	Binding.Root = Root / TEXT("extracted");
	Binding.ImportRoot = TEXT("/Game/RE2UEAcceptance");
	FString Error;
	TestTrue(TEXT("Already extracted files do not require EXE"), Service->SetBinding(Binding, Error));
	Binding.GameExecutable = Root / TEXT("missing.exe");
	TestFalse(TEXT("Missing configured EXE is rejected"), Service->SetBinding(Binding, Error));
	TestTrue(TEXT("Failed save preserves old configuration"), Service->GetBinding(Binding.Id).GameExecutable.IsEmpty());
	Binding.GameExecutable = Root / TEXT("fixture.exe");
	const TArray<uint8> Fixture{0x4d, 0x5a, 1, 2};
	TestTrue(TEXT("Create file metadata fixture"), FFileHelper::SaveArrayToFile(Fixture, *Binding.GameExecutable));
	TestTrue(TEXT("Save game configuration"), Service->SetBinding(Binding, Error));
	FRESourceBinding Loaded = Service->GetBinding(Binding.Id);
	TestEqual(TEXT("EXE persists"), Loaded.GameExecutable, Binding.GameExecutable);
	TestEqual(TEXT("EXE size is recorded"), Loaded.ExecutableSize, int64(Fixture.Num()));
	TestEqual(TEXT("EXE timestamp is recorded"), Loaded.ExecutableTimestamp, IFileManager::Get().GetTimeStamp(*Binding.GameExecutable).GetTicks());
	TestFalse(TEXT("Saving paths does not create or move extracted files"), IFileManager::Get().DirectoryExists(*Binding.Root));
	Binding.GameExecutable.Reset();
	TestTrue(TEXT("Remove optional EXE"), Service->SetBinding(Binding, Error));
	Loaded = Service->GetBinding(Binding.Id);
	TestEqual(TEXT("Clearing EXE also clears metadata"), Loaded.ExecutableSize, int64(0));
	return true;
}
