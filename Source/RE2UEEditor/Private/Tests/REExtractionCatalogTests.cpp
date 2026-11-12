#include "Operations/REExtractionCatalog.h"
#include "Library/REAssetLibrary.h"
#include "RE2UETypes.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Windows/WindowsHWrapper.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREExtractionCatalogTest, "RE2UE.Pak.ExtractionCatalog", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREExtractionCatalogTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/ExtractionCatalog") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	ON_SCOPE_EXIT
	{
		IFileManager::Get().DeleteDirectory(*Root, false, true);
	};
	const FString Path = Root / TEXT("catalog.json");
	FREAssetLibrary Library;
	Library.Id = TEXT("fixture");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("230517984")}, {TEXT("MDF_VERSION"), TEXT("40")}};
	FRESourceBinding Binding;
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	FString Error;
	TArray<FString> Paths{TEXT("old")};
	TestTrue(TEXT("Absent supplement is an empty successful load"), RE2UE::LoadExtractionCatalog(Path, Library, Binding, Paths, Error));
	TestTrue(TEXT("Absent supplement clears previous paths"), Paths.IsEmpty());
	const TArray<FString> Discovered{TEXT("natives/stm/test/hero.mdf2.40"), TEXT("NATIVES\\STM\\TEST\\HERO.MDF2.40"), TEXT("natives/stm/test/face.mdf2.40")};
	TestTrue(TEXT("Save discovered paths"), RE2UE::SaveExtractionCatalog(Path, Library, Binding, Discovered, Error));
	TestTrue(TEXT("Reload matching metadata"), RE2UE::LoadExtractionCatalog(Path, Library, Binding, Paths, Error));
	TestTrue(TEXT("Paths are normalized, sorted and deduplicated"), Paths == TArray<FString>({TEXT("natives/stm/test/face.mdf2.40"), TEXT("natives/stm/test/hero.mdf2.40")}));
	FString Original;
	TestTrue(TEXT("Read persisted catalog"), FFileHelper::LoadFileToString(Original, *Path));
	{
		const FString AbsolutePath = FPaths::ConvertRelativePathToFull(Path);
		HANDLE Locked = CreateFileW(*AbsolutePath, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (!TestTrue(TEXT("Lock catalog against replacement"), Locked != INVALID_HANDLE_VALUE))
		{
			return false;
		}
		ON_SCOPE_EXIT
		{
			CloseHandle(Locked);
		};
		TestFalse(TEXT("Replacing a locked catalog fails"), RE2UE::SaveExtractionCatalog(Path, Library, Binding, {TEXT("natives/stm/test/new.mdf2.40")}, Error));
		FString Actual;
		TestTrue(TEXT("A failed replacement leaves the previous catalog readable"), FFileHelper::LoadFileToString(Actual, *Path));
		TestEqual(TEXT("A failed replacement preserves the previous catalog contents"), Actual, Original);
	}
	for (const FString& Invalid :
	    {FString(TEXT("../outside.mdf2.40")), FString(TEXT("C:/outside.mdf2.40")), FString(TEXT("natives/stm/../outside.mdf2.40")), FString(TEXT("natives/x64/test/hero.mdf2.40"))})
	{
		TestFalse(TEXT("Reject unsafe or wrong-platform resource: ") + Invalid, RE2UE::SaveExtractionCatalog(Path, Library, Binding, {Invalid}, Error));
		FString Actual;
		FFileHelper::LoadFileToString(Actual, *Path);
		TestEqual(TEXT("Failed save preserves previous catalog"), Actual, Original);
	}
	const FString OriginalVersionKey = RE2UE::ExtractionCatalogPath(Library, Binding);
	Library.Versions[TEXT("MDF_VERSION")] = TEXT("51");
	TestTrue(TEXT("Format version changes use a separate supplemental catalog"), OriginalVersionKey != RE2UE::ExtractionCatalogPath(Library, Binding));
	TestFalse(TEXT("Version changes invalidate supplemental paths"), RE2UE::LoadExtractionCatalog(Path, Library, Binding, Paths, Error));
	TestTrue(TEXT("Metadata mismatch does not publish paths"), Paths.IsEmpty());
	TestFalse(TEXT("Mismatch supplies a useful error"), Error.IsEmpty());
	Library.Versions[TEXT("MDF_VERSION")] = TEXT("40");
	Library.Versions = {{TEXT("MDF_VERSION"), TEXT("40")}, {TEXT("MESH_VERSION"), TEXT("230517984")}};
	TestEqual(TEXT("Version map insertion order does not change catalog location"), RE2UE::ExtractionCatalogPath(Library, Binding), OriginalVersionKey);
	const FString CatalogKey = RE2UE::ExtractionCatalogPath(Library, Binding);
	Library.Id = TEXT("another");
	TestTrue(TEXT("Different libraries use separate supplemental files"), CatalogKey != RE2UE::ExtractionCatalogPath(Library, Binding));
	TestFalse(TEXT("Different library metadata is rejected"), RE2UE::LoadExtractionCatalog(Path, Library, Binding, Paths, Error));
	Library.Id = TEXT("fixture");
	Binding.Game = TEXT("RE4");
	TestFalse(TEXT("Different game metadata is rejected"), RE2UE::LoadExtractionCatalog(Path, Library, Binding, Paths, Error));
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("x64");
	TestFalse(TEXT("Different platform metadata is rejected"), RE2UE::LoadExtractionCatalog(Path, Library, Binding, Paths, Error));
	Binding.Platform = TEXT("stm");
	TSharedPtr<FJsonObject> Json;
	if (!TestTrue(TEXT("Parse catalog for schema change"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Original), Json)))
	{
		return false;
	}
	Json->SetNumberField(TEXT("Schema"), 2);
	FString WrongSchema;
	FJsonSerializer::Serialize(Json.ToSharedRef(), TJsonWriterFactory<>::Create(&WrongSchema));
	TestTrue(TEXT("Write unknown schema"), FFileHelper::SaveStringToFile(WrongSchema, *Path));
	TestFalse(TEXT("Unknown schema cannot supply supplemental paths"), RE2UE::LoadExtractionCatalog(Path, Library, Binding, Paths, Error));
	const FString Malformed = Original.Replace(TEXT("natives/stm/test/hero.mdf2.40"), TEXT("natives/stm/../outside.mdf2.40"));
	TestTrue(TEXT("Write a malformed external catalog"), FFileHelper::SaveStringToFile(Malformed, *Path));
	TestFalse(TEXT("Load rejects unsafe external paths"), RE2UE::LoadExtractionCatalog(Path, Library, Binding, Paths, Error));
	TestTrue(TEXT("Bad final path does not publish earlier valid paths"), Paths.IsEmpty());
	return true;
}
