#include "Library/RELibraryCreation.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMultiGameCreateLibrariesTest, "RE2UE.MultiGame.CreateLibraries",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMultiGameCreateLibrariesTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_LIBRARY_CREATION_MANIFEST"));
	FString Text;
	if (!TestTrue(TEXT("Read explicit library-creation manifest"), FFileHelper::LoadFileToString(Text, *Manifest))) return false;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Parse library-creation manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input))) return false;
	TArray<TSharedPtr<FJsonValue>> Results;
	for (const auto& Value : Input->GetArrayField(TEXT("libraries")))
	{
		const auto& Spec = Value->AsObject();
		FRELibraryCreationRequest Request;
		Request.Game = Spec->GetStringField(TEXT("game"));
		Request.Name = Spec->GetStringField(TEXT("name"));
		Request.SourcePath = Spec->GetStringField(TEXT("root"));
		Request.Source = ERELibraryCreationSource::NativesDirectory;
		const FString Output = Spec->GetStringField(TEXT("output"));
		auto Result = MakeShared<FJsonObject>();
		Result->SetStringField(TEXT("game"), Request.Game);
		Result->SetStringField(TEXT("root"), Request.SourcePath);
		Result->SetStringField(TEXT("output"), Output);
		FRELibraryCreationPreview Preview;
		FString Error;
		bool bOK = RE2UE::PreviewLibraryCreation(Request, Preview, Error);
		if (bOK && Spec->HasField(TEXT("declaredVersions")))
		{
			// Explicit acceptance metadata; source entry suffixes remain untouched.
			for (const auto& Version : Spec->GetObjectField(TEXT("declaredVersions"))->Values)
				Preview.Library.Versions.Add(FString(Version.Key), Version.Value->AsString());
		}
		const bool bExisted = IFileManager::Get().FileExists(*Output);
		Result->SetBoolField(TEXT("alreadyExisted"), bExisted);
		if (bOK && !bExisted)
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(Output), true);
			bOK = RE2UE::CreateLibraryPackage(Request, Preview, Output, Error);
		}
		FREAssetLibrary Library;
		if (bOK) bOK = Library.Load(Output, Request.Game, Error);
		if (bOK && (Library.Game != Preview.Library.Game || Library.Entries.Num() != Preview.Library.Entries.Num()
		    || Library.FileTypeWhiteList != Preview.Library.FileTypeWhiteList
		    || !Library.Versions.OrderIndependentCompareEqual(Preview.Library.Versions)))
		{
			bOK = false;
			Error = TEXT("Package game, entry count, declared versions or whitelist differs from the current directory preview");
		}
		auto Counts = MakeShared<FJsonObject>();
		int32 CheckedPaths = 0;
		if (bOK)
		{
			TSet<FString> OriginalSources;
			for (const auto& Entry : Preview.Library.Entries)
				OriginalSources.Add(Entry->Path + TEXT("|") + Entry->Platform + TEXT("|") + Entry->Language + TEXT("|") + Entry->Version);
			for (const auto& Entry : Library.Entries)
			{
				const FString Identity = Entry->Path + TEXT("|") + Entry->Platform + TEXT("|") + Entry->Language + TEXT("|") + Entry->Version;
				if (Entry->Version.IsEmpty() || !OriginalSources.Contains(Identity))
				{
					bOK = false;
					Error = TEXT("Package did not preserve the original source version: ") + Entry->Path;
					break;
				}
				FString Source;
				if (!Library.SourcePath(*Entry, Request.SourcePath, TEXT("stm"), Source, Error)
				    || !IFileManager::Get().FileExists(*Source))
				{
					bOK = false;
					if (Error.IsEmpty()) Error = TEXT("Resolved original source does not exist: ") + Source;
					break;
				}
				++CheckedPaths;
				const FString TypeVersion = Entry->Type + TEXT(".") + Entry->Version;
				double Count = 0;
				Counts->TryGetNumberField(TypeVersion, Count);
				Counts->SetNumberField(TypeVersion, Count + 1);
			}
		}
		auto Versions = MakeShared<FJsonObject>();
		for (const auto& Version : Library.Versions) Versions->SetStringField(Version.Key, Version.Value);
		TArray<TSharedPtr<FJsonValue>> WhiteList, Warnings;
		for (const FString& Type : Library.FileTypeWhiteList) WhiteList.Add(MakeShared<FJsonValueString>(Type));
		for (const FString& Warning : Preview.Warnings) Warnings.Add(MakeShared<FJsonValueString>(Warning));
		Result->SetBoolField(TEXT("success"), bOK);
		Result->SetStringField(TEXT("error"), Error);
		Result->SetNumberField(TEXT("entries"), Library.Entries.Num());
		Result->SetNumberField(TEXT("checkedSourcePaths"), CheckedPaths);
		Result->SetNumberField(TEXT("skippedFiles"), Preview.SkippedFiles);
		Result->SetNumberField(TEXT("duplicateFiles"), Preview.DuplicateFiles);
		Result->SetObjectField(TEXT("typeVersionCounts"), Counts);
		Result->SetObjectField(TEXT("declaredVersions"), Versions);
		Result->SetArrayField(TEXT("whitelist"), WhiteList);
		Result->SetArrayField(TEXT("warnings"), Warnings);
		Results.Add(MakeShared<FJsonValueObject>(Result));
		TestTrue(Request.Game + TEXT(" real-source library: ") + Error, bOK);
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetArrayField(TEXT("libraries"), Results);
	FString ReportText;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&ReportText));
	TestTrue(TEXT("Write library creation evidence"), FFileHelper::SaveStringToFile(ReportText, *(Manifest + TEXT(".results.json"))));
	return true;
}
