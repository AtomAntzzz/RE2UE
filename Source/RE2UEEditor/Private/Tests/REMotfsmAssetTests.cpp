#include "Import/REAssetBuilder.h"
#include "REMotionFsmSource.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmSourceAssetTest, "RE2UE.MotionFSM.SourceAsset", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmSourceAssetTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions.Add(TEXT("MOTFSM2_VERSION"), TEXT("45"));
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("appsystem/ch/ch000/motionfsm/ch000000_upperbody.motfsm2");
	Entry.Type = TEXT("motfsm2");
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	if (!TestEqual(TEXT("Generic FSM validates without a runtime profile"), Prepared.Result.Outcome, EREItemOutcome::Validated))
	{
		return false;
	}
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/FsmSource_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TSet<FString> Completed;
	FREItemResult Result = Prepared.Result;
	if (!TestTrue(TEXT("Import source data without requiring mesh or Skeleton"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		return false;
	}
	TestEqual(TEXT("Generic source creates one asset"), Result.Assets.Num(), 1);
	auto* Asset = Cast<UREMotionFsmSource>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("Source data has its editor reference type"), Asset))
	{
		return false;
	}
	TestTrue(TEXT("Source reference data excluded from cooked runtime"), Asset->IsEditorOnly());
	TestTrue(TEXT("Source asset saved"), FPackageName::DoesPackageExist(Result.MainAsset));
	TSharedPtr<FJsonObject> Json;
	if (!TestTrue(TEXT("Source graph remains valid JSON"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Asset->GraphJson), Json)))
	{
		return false;
	}
	TestEqual(TEXT("Every upper-body source node preserved"), Json->GetArrayField(TEXT("nodes")).Num(), 555);
	TestTrue(TEXT("Unevaluated variable bytes preserved"), Json->HasTypedField<EJson::Object>(TEXT("uninterpretedSections")));
	TestTrue(TEXT("Decoded variable and reference sections survive asset serialization"), Json->HasTypedField<EJson::Object>(TEXT("decodedSections")));
	Request.FlatTarget += TEXT("_ChangedSource");
	Prepared.Files[0].Size += 1; // Simulate a source changing after asynchronous preparation.
	Result = Prepared.Result;
	TestFalse(TEXT("Changed source prevents publication"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestTrue(TEXT("Changed source explained"), Result.Issues.ContainsByPredicate([](const FREIssue& I) { return I.Code == TEXT("MotionFsmSourceChanged"); }));
	TestNull(TEXT("No source asset created on failed preflight"), RE2UE::ExistingAsset(RE2UE::Targets(Prepared, Request)[0].Package));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmReferenceStampTest, "RE2UE.MotionFSM.ReferenceStamps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmReferenceStampTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MOTFSM2_VERSION"), TEXT("45")}, {TEXT("USER_VERSION"), TEXT("3")}};
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("appsystem/ch/ch250/motionfsm/ch250.motfsm2");
	Entry.Type = TEXT("motfsm2");
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FRESourceBinding Binding;
	Binding.LibraryId = Library.Id;
	Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/FsmStampFixture") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString FsmPath = Binding.Root / TEXT("natives/stm") / (Entry.Path + TEXT(".45"));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(FsmPath), true);
	if (!TestEqual(TEXT("Copy real FSM to isolated missing-dependency fixture"), IFileManager::Get().Copy(*FsmPath, *(Root / TEXT("natives/stm") / (Entry.Path + TEXT(".45")))), COPY_OK))
	{
		return false;
	}
	const FString Reference = Binding.Root / TEXT("natives/stm/appsystem/ch/ch250/userdata/ch250throwweaponparam.user.3");
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
	const FREFileStamp* Missing = Prepared.Files.FindByPredicate([&](const FREFileStamp& File) { return File.Path == Reference; });
	if (!TestNotNull(TEXT("Missing referenced user file participates in cache freshness"), Missing))
	{
		return false;
	}
	TestEqual(TEXT("Missing reference has absent size"), Missing->Size, int64(-1));
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Reference), true);
	if (!TestEqual(
	        TEXT("Supply the actual referenced user file"), IFileManager::Get().Copy(*Reference, *(Root / TEXT("natives/stm/appsystem/ch/ch250/userdata/ch250throwweaponparam.user.3"))), COPY_OK))
	{
		return false;
	}
	Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
	const FREFileStamp* Present = Prepared.Files.FindByPredicate([&](const FREFileStamp& File) { return File.Path == Reference; });
	if (!TestNotNull(TEXT("Present reference participates in cache freshness"), Present))
	{
		return false;
	}
	TestEqual(TEXT("Reference stamp records actual size"), Present->Size, IFileManager::Get().FileSize(*Reference));
	TestEqual(TEXT("Reference stamp records actual time"), Present->Modified, IFileManager::Get().GetTimeStamp(*Reference));
	return true;
}
