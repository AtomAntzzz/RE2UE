#include "Misc/AutomationTest.h"
#include "Import/REAssetBuilder.h"
#include "Materials/MaterialInstanceConstant.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStandaloneMdfImportTest, "RE2UE.Import.StandaloneMDF", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStandaloneMdfImportTest::RunTest(const FString&)
{
	FREPreparedAsset Prepared;
	Prepared.Type = TEXT("mdf2");
	Prepared.Source = TEXT("IndependentMaterials.mdf2.51");
	Prepared.LogicalPath = TEXT("acceptance/independent.mdf2");
	Prepared.Result.Outcome = EREItemOutcome::Validated;
	for (const TCHAR* Name : {TEXT("First"), TEXT("Last")})
	{
		auto& Material = Prepared.Materials.AddDefaulted_GetRef();
		Material.Data.Name = Name;
		Material.Scalars.Add(TEXT("RoughnessScale"), .2f);
	}
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/StandaloneMDF_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TSet<FString> Completed;
	auto Result = Prepared.Result;
	if (!TestTrue(TEXT("Independent MDF builds existing native material pipeline"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	TestEqual(TEXT("Last material is the main output"), Result.MainAsset, Request.FlatTarget / TEXT("MI_Last"));
	TestEqual(TEXT("Two MIs share one MR"), Result.Assets.Num(), 3);
	auto* First = Cast<UMaterialInstanceConstant>(RE2UE::ExistingAsset(Request.FlatTarget / TEXT("MI_First")));
	auto* Last = Cast<UMaterialInstanceConstant>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("First material exists"), First) || !TestNotNull(TEXT("Last material exists"), Last)) return false;
	TestTrue(TEXT("MI inherits shared MR instance"), First->Parent == Last->Parent && First->Parent->IsA<UMaterialInstanceConstant>());
	const FString FirstFile = FPackageName::LongPackageNameToFilename(Request.FlatTarget / TEXT("MI_First"), FPackageName::GetAssetPackageExtension());
	TestTrue(TEXT("First material saved"), IFileManager::Get().FileExists(*FirstFile));
	First->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("RoughnessScale")), .37f);
	Completed.Reset(); Result = Prepared.Result;
	TestTrue(TEXT("Existing complete MDF can be retained"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestEqual(TEXT("All outputs present means skipped"), Result.Outcome, EREItemOutcome::Skipped);
	TestEqual(TEXT("Retained output list includes every material and route"), Result.Assets.Num(), 3);
	TestTrue(TEXT("Remove this test's first output package"), IFileManager::Get().Delete(*FirstFile));
	Completed.Reset(); Result = Prepared.Result;
	TestTrue(TEXT("Missing earlier output is restored despite last MI existing"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestEqual(TEXT("Partial MDF output set is not silently skipped"), Result.Outcome, EREItemOutcome::Imported);
	TestTrue(TEXT("Missing package saved again"), IFileManager::Get().FileExists(*FirstFile));
	float Roughness = 0;
	First->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RoughnessScale")), Roughness);
	TestEqual(TEXT("Retained user material value is preserved"), Roughness, .37f);
	Request.bReplaceExisting = true;
	Completed.Reset(); Result = Prepared.Result;
	TestTrue(TEXT("Override refreshes independent materials"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	First->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RoughnessScale")), Roughness);
	TestEqual(TEXT("Override restores source parameter"), Roughness, .2f);
	TestTrue(TEXT("Override preserves existing material object identity"), RE2UE::ExistingAsset(Request.FlatTarget / TEXT("MI_First")) == First);
	Prepared.Materials.Reset(); Result = Prepared.Result;
	TestFalse(TEXT("Empty MDF is rejected before target indexing"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestTrue(TEXT("Empty MDF has explicit diagnostic"), Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("EmptyMaterialFile"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStandaloneMdfUVTest, "RE2UE.Operations.StandaloneMDFUV", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStandaloneMdfUVTest::RunTest(const FString&)
{
	// A material reference is not a one-UV mesh. Exercise Prepare, which used to
	// erase the source UV1 selection before the independent material was built.
	TArray<uint8> Bytes;
	Bytes.SetNumZeroed(144);
	auto Write = [&](int32 At, auto Value) { FMemory::Memcpy(Bytes.GetData() + At, &Value, sizeof(Value)); };
	auto String = [&](const TCHAR* Value) -> uint64
	{
		const uint64 At = Bytes.Num();
		Bytes.Append(reinterpret_cast<const uint8*>(Value), (FCString::Strlen(Value) + 1) * sizeof(TCHAR));
		return At;
	};
	const uint64 Name = String(TEXT("UVReference"));
	const uint64 Master = String(TEXT("Environment.mmtr"));
	const uint64 Property = String(TEXT("BaseDielectricMap_UseSecondaryUV"));
	Write(0, uint32(0x0046444d)); Write(4, uint16(1)); Write(6, uint16(1));
	Write(16, Name); Write(28, uint32(4)); Write(32, uint32(1));
	Write(68, uint64(116)); Write(76, uint64(116)); Write(92, uint64(140)); Write(100, Master);
	Write(116, Property); Write(136, uint16(1)); Write(140, 1.f);
	FREAssetLibrary Library;
	Library.Id = TEXT("MDFUV"); Library.Game = TEXT("DD2");
	Library.Versions.Add(TEXT("MDF2_VERSION"), TEXT("40"));
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id; Binding.Game = Library.Game; Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/StandaloneMDFUV") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	const FString Directory = Binding.Root / TEXT("natives/stm");
	IFileManager::Get().MakeDirectory(*Directory, true);
	if (!TestTrue(TEXT("Write isolated UV-reference MDF"), FFileHelper::SaveArrayToFile(Bytes, *(Directory / TEXT("uv_ref.mdf2.40"))))) return false;
	FREAssetEntry Entry;
	Entry.Path = Entry.Key = TEXT("uv_ref.mdf2"); Entry.Type = TEXT("mdf2");
	const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
	if (Prepared.Result.Outcome != EREItemOutcome::Validated)
		for (const auto& Issue : Prepared.Result.Issues) AddInfo(Issue.Code + TEXT(": ") + Issue.Message);
	TestEqual(TEXT("The standalone MDF is recorded once"), Prepared.Files.FilterByPredicate([&](const FREFileStamp& File) { return File.Path == Prepared.Source; }).Num(), 1);
	TestEqual(TEXT("Independent MDF preparation is valid"), Prepared.Result.Outcome, EREItemOutcome::Validated);
	if (!TestEqual(TEXT("One source material"), Prepared.Materials.Num(), 1)) return false;
	TestEqual(TEXT("UV1 source reference survives without inventing a mesh layout"), Prepared.Materials[0].Scalars.FindChecked(TEXT("UseBaseUV1")), 1.f);
	TestFalse(TEXT("No fabricated missing-mesh-UV warning"), Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("MissingSecondaryUV"); }));
	return true;
}
