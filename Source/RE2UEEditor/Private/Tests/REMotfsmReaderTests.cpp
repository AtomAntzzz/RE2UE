#include "Formats/REMotfsmReader.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmReaderTest, "RE2UE.MotionFsm.Reader", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmReaderTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT")) / TEXT("natives/stm/appsystem/ch/ch000/motionfsm");
	for (const bool bUpper : {false, true})
	{
		const FString Source = Root / (bUpper ? TEXT("ch000000_upperbody.motfsm2.45") : TEXT("ch000000.motfsm2.45"));
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Real DD2 MOTFSM source"), FFileHelper::LoadFileToArray(Bytes, *Source)))
		{
			return false;
		}
		FREMotionFsm Fsm;
		FString Error;
		if (!RE2UE::ReadMotfsm(Bytes, Source, Fsm, Error))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("Complete node population"), Fsm.Nodes.Num(), bUpper ? 555 : 1665);
		TestEqual(TEXT("Root path"), Fsm.Nodes[0].Path, FString(TEXT("root")));
		TestEqual(TEXT("Locomotion branch"), Fsm.Nodes[1].Path, FString(TEXT("root/Locomotion")));
		const auto Sections = Fsm.Metadata->GetObjectField(TEXT("sections"));
		const auto Actions = Sections->GetObjectField(TEXT("action"));
		TestEqual(TEXT("All action instances"), Actions->GetArrayField(TEXT("instances")).Num(), bUpper ? 2798 : 6640);
		TestEqual(TEXT("All action roots"), Actions->GetArrayField(TEXT("objects")).Num(), bUpper ? 1436 : 3688);
		const auto RawSections = Fsm.Metadata->GetObjectField(TEXT("uninterpretedSections"));
		for (const TCHAR* Name : {TEXT("variable"), TEXT("baseVariable"), TEXT("userdataPaths"), TEXT("referencePrefabGameObjects")})
		{
			const auto Section = RawSections->GetObjectField(Name);
			const int32 Offset = Section->GetIntegerField(TEXT("offset"));
			const int32 Size = Section->GetIntegerField(TEXT("size"));
			FString Expected;
			for (int32 I = 0; I < Size; ++I)
			{
				Expected += FString::Printf(TEXT("%02x"), Bytes[Offset + I]);
			}
			TestEqual(TEXT("Uninterpreted UVAR/reference bytes preserved exactly"), Section->GetStringField(TEXT("data")), Expected);
			TestFalse(TEXT("UVAR is not claimed as evaluated"), Section->GetBoolField(TEXT("evaluated")));
		}
		if (!bUpper)
		{
			TestEqual(TEXT("Default locomotion target"), Fsm.Nodes[66].Path, FString(TEXT("root/Locomotion/NormalLocomotion")));
			const auto Instance = Actions->GetArrayField(TEXT("instances"))[191]->AsObject();
			TestEqual(TEXT("Game code locomotion action"), Instance->GetStringField(TEXT("type")), FString(TEXT("app.HumanNormalLocomotionAction")));
			TestEqual(TEXT("Exact action ID"), uint32(Instance->GetObjectField(TEXT("fields"))->GetNumberField(TEXT("ID"))), 2179672462u);
		}
		TArray<uint8> Invalid = Bytes;
		Invalid.SetNum(Bytes.Num() - 1);
		TestFalse(TEXT("Reject truncated transition data"), RE2UE::ReadMotfsm(Invalid, Source, Fsm, Error));
		TestTrue(TEXT("Failure publishes no partial nodes"), Fsm.Nodes.IsEmpty());
		Invalid = Bytes;
		const uint64 Huge = MAX_uint64;
		FMemory::Memcpy(Invalid.GetData() + 0x5c, &Huge, sizeof(Huge));
		TestFalse(TEXT("Reject BHVT offset overflow"), RE2UE::ReadMotfsm(Invalid, Source, Fsm, Error));
		Invalid = Bytes;
		const uint32 UnknownVersion = 46;
		FMemory::Memcpy(Invalid.GetData(), &UnknownVersion, sizeof(UnknownVersion));
		TestFalse(TEXT("Reject unknown version"), RE2UE::ReadMotfsm(Invalid, Source, Fsm, Error));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmSurveyTest, "RE2UE.MotionFsm.Survey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmSurveyTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Real source root configured"), Root.IsEmpty()))
	{
		return false;
	}
	TArray<FString> Sources;
	IFileManager::Get().FindFilesRecursive(Sources, *Root, TEXT("*.motfsm2.45"), true, false);
	Sources.Sort();
	TestEqual(TEXT("Declared extracted MOTFSM45 population"), Sources.Num(), 280);
	TArray<TSharedPtr<FJsonValue>> Files;
	int32 Readable = 0, UnsupportedSchema = 0, OtherFailures = 0, Ch00Passed = 0, Nodes = 0;
	for (const FString& Source : Sources)
	{
		TArray<uint8> Bytes;
		FREMotionFsm Fsm;
		FString Error;
		const bool bLoaded = FFileHelper::LoadFileToArray(Bytes, *Source);
		const bool bReadable = bLoaded && RE2UE::ReadMotfsm(Bytes, Source, Fsm, Error);
		const bool bUnsupported = Error.Contains(TEXT("unknown DD2 MOTFSM type/CRC"));
		Readable += bReadable;
		UnsupportedSchema += !bReadable && bUnsupported;
		OtherFailures += !bReadable && !bUnsupported;
		Nodes += Fsm.Nodes.Num();
		FString Relative = Source;
		FPaths::MakePathRelativeTo(Relative, *(Root + TEXT("/")));
		FPaths::NormalizeFilename(Relative);
		if (Relative == TEXT("natives/stm/appsystem/ch/ch000/motionfsm/ch000000.motfsm2.45") || Relative == TEXT("natives/stm/appsystem/ch/ch000/motionfsm/ch000000_upperbody.motfsm2.45"))
		{
			TestTrue(*FString::Printf(TEXT("Declared ch00 profile remains readable: %s"), *Relative), bReadable);
			Ch00Passed += bReadable;
		}
		auto File = MakeShared<FJsonObject>();
		File->SetStringField(TEXT("path"), Relative);
		File->SetNumberField(TEXT("size"), Bytes.Num());
		File->SetBoolField(TEXT("readable"), bReadable);
		File->SetStringField(TEXT("status"), bReadable ? TEXT("structure_readable") : bUnsupported ? TEXT("unsupported_schema") : TEXT("read_or_structure_failure"));
		File->SetStringField(TEXT("error"), bLoaded ? Error : TEXT("Source could not be read"));
		File->SetNumberField(TEXT("nodes"), Fsm.Nodes.Num());
		Files.Add(MakeShared<FJsonValueObject>(File));
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("total"), Sources.Num());
	Report->SetNumberField(TEXT("readable"), Readable);
	Report->SetNumberField(TEXT("unsupported_schema"), UnsupportedSchema);
	Report->SetNumberField(TEXT("other_failures"), OtherFailures);
	Report->SetNumberField(TEXT("nodes"), Nodes);
	Report->SetArrayField(TEXT("files"), Files);
	const FString Directory = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motfsm-2026-11-13");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FString Json;
	TestTrue(TEXT("Serialize complete source survey"), FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json)));
	TestTrue(TEXT("Save source survey"), FFileHelper::SaveStringToFile(Json, *(Directory / TEXT("native-survey.json"))));
	TestEqual(TEXT("Every source has one result"), Files.Num(), Sources.Num());
	TestEqual(TEXT("Both ch00 profiles found and passed"), Ch00Passed, 2);
	AddInfo(
	    FString::Printf(TEXT("MOTFSM45 structure: %d/%d readable, %d unsupported schema, %d other failures; no runtime behavior claim"), Readable, Sources.Num(), UnsupportedSchema, OtherFailures));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmInlineStructTest, "RE2UE.MotionFsm.InlineStruct", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmInlineStructTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	const FString Source = Root / TEXT("natives/stm/appsystem/ch/ch255/motionfsm/ch255010_upperbody.motfsm2.45");
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Inline tuple source"), FFileHelper::LoadFileToArray(Bytes, *Source)))
	{
		return false;
	}
	FREMotionFsm Fsm;
	FString Error;
	if (!RE2UE::ReadMotfsm(Bytes, Source, Fsm, Error))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Inline structure preserves downstream node parse"), Fsm.Nodes.Num(), 44);
	const auto& Instances = Fsm.Metadata->GetObjectField(TEXT("sections"))->GetObjectField(TEXT("action"))->GetArrayField(TEXT("instances"));
	TestEqual(TEXT("Complete action section"), Instances.Num(), 99);
	const auto& Tuples = Instances[81]->AsObject()->GetObjectField(TEXT("fields"))->GetArrayField(TEXT("PrivateLayerAction"));
	if (!TestEqual(TEXT("Three inline tuples, not three bytes"), Tuples.Num(), 3))
	{
		return false;
	}
	TestEqual(TEXT("Start motion ID"), Tuples[0]->AsObject()->GetIntegerField(TEXT("Item1")), 500);
	TestEqual(TEXT("Loop motion ID"), Tuples[1]->AsObject()->GetIntegerField(TEXT("Item1")), 501);
	TestEqual(TEXT("End motion ID"), Tuples[2]->AsObject()->GetIntegerField(TEXT("Item1")), 509);
	TestEqual(TEXT("Inline UTF16 action name"), Tuples[2]->AsObject()->GetStringField(TEXT("Item2")), FString(TEXT("Ch255010PrivateClimbMagicEnd")));
	const FString DifferentCRC = Root / TEXT("natives/stm/appsystem/ch/ch300/motionfsm/humannpc.motfsm2.45");
	if (!TestTrue(TEXT("Observed different-CRC source"), FFileHelper::LoadFileToArray(Bytes, *DifferentCRC)))
	{
		return false;
	}
	TestFalse(TEXT("Different observed CRC is not accepted by type name"), RE2UE::ReadMotfsm(Bytes, DifferentCRC, Fsm, Error));
	TestTrue(TEXT("Different CRC has an explicit unsupported diagnostic"), Error.Contains(TEXT("unknown DD2 MOTFSM type/CRC")));
	TestTrue(TEXT("Unsupported profile publishes no partial graph"), Fsm.Nodes.IsEmpty());
	const FString StaticSource = Root / TEXT("natives/stm/appsystem/gimmick/gminteract/gmaiinteract/gmaiinteract_01_fsm.motfsm2.45");
	if (!TestTrue(TEXT("Static action source"), FFileHelper::LoadFileToArray(Bytes, *StaticSource)))
	{
		return false;
	}
	if (!RE2UE::ReadMotfsm(Bytes, StaticSource, Fsm, Error))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Complete static-action source graph"), Fsm.Nodes.Num(), 37);
	const auto Bound = Fsm.Nodes[8].Data->GetArrayField(TEXT("actionReferences"))[3]->AsObject();
	TestEqual(TEXT("Action reference selects the static section"), Bound->GetStringField(TEXT("section")), FString(TEXT("staticAction")));
	TestEqual(TEXT("Static action object index"), Bound->GetIntegerField(TEXT("objectIndex")), 0);
	TestEqual(TEXT("Static action instance index"), Bound->GetIntegerField(TEXT("instanceIndex")), 1);
	return true;
}
