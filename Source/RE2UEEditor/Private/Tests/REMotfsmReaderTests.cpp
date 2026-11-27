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
		const bool bUnsupported = Error.Contains(TEXT("unknown MOTFSM type/CRC"));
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
	TestEqual(TEXT("Every DD2 MOTFSM schema variant reads"), Readable, 280);
	TestEqual(TEXT("No observed unsupported schema remains"), UnsupportedSchema, 0);
	TestEqual(TEXT("No structural failures"), OtherFailures, 0);
	TestEqual(TEXT("Full corpus node population"), Nodes, 81967);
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
	TestTrue(TEXT("Different observed CRC has its exact historical schema"), RE2UE::ReadMotfsm(Bytes, DifferentCRC, Fsm, Error));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmVariableSectionsTest, "RE2UE.MotionFsm.VariableSections", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmVariableSectionsTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	const FString Source = Root / TEXT("natives/stm/appsystem/ch/ch000/motionfsm/ch000000.motfsm2.45");
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Real FSM with base variables"), FFileHelper::LoadFileToArray(Bytes, *Source)))
	{
		return false;
	}
	FREMotionFsm Fsm;
	FString Error;
	if (!TestTrue(TEXT("Read all variable sections"), RE2UE::ReadMotfsm(Bytes, Source, Fsm, Error)))
	{
		AddError(Error);
		return false;
	}
	if (!TestTrue(TEXT("Variable sections are structurally decoded"), Fsm.Metadata->HasTypedField<EJson::Object>(TEXT("decodedSections"))))
	{
		return false;
	}
	const auto Decoded = Fsm.Metadata->GetObjectField(TEXT("decodedSections"));
	TestEqual(TEXT("Main variable block is empty"), Decoded->GetObjectField(TEXT("variable"))->GetArrayField(TEXT("variables")).Num(), 0);
	const auto& BaseVariables = Decoded->GetArrayField(TEXT("baseVariable"));
	if (!TestEqual(TEXT("All base-variable blocks preserved"), BaseVariables.Num(), 26))
	{
		return false;
	}
	const auto& Variables = BaseVariables[17]->AsObject()->GetArrayField(TEXT("variables"));
	if (!TestEqual(TEXT("Sit and four stand variables"), Variables.Num(), 5))
	{
		return false;
	}
	TestEqual(TEXT("First base variable name"), Variables[0]->AsObject()->GetStringField(TEXT("name")), FString(TEXT("SitMotion")));
	TestEqual(TEXT("Stand expression variable name"), Variables[1]->AsObject()->GetStringField(TEXT("name")), FString(TEXT("StandFront")));
	TestTrue(TEXT("Stand expression tree preserved"), Variables[1]->AsObject()->HasTypedField<EJson::Object>(TEXT("expression")));
	TestFalse(TEXT("Base variables remain unevaluated"), BaseVariables[17]->AsObject()->GetBoolField(TEXT("runtime_evaluated")));
	TestEqual(TEXT("No prefab references in main graph"), Decoded->GetArrayField(TEXT("referencePrefabGameObjects")).Num(), 0);
	const auto Raw = Fsm.Metadata->GetObjectField(TEXT("uninterpretedSections"));
	TestTrue(TEXT("Retained raw section explicitly marked decoded"), Raw->GetObjectField(TEXT("variable"))->GetBoolField(TEXT("decoded")));
	uint64 Tree = 0, Variable = 0, Base = 0;
	FMemory::Memcpy(&Tree, Bytes.GetData() + 16, 8);
	FMemory::Memcpy(&Variable, Bytes.GetData() + Tree + 12 + 15 * 8, 8);
	FMemory::Memcpy(&Base, Bytes.GetData() + Tree + 12 + 16 * 8, 8);
	TArray<uint8> Invalid = Bytes;
	const uint64 Huge = MAX_uint64;
	FMemory::Memcpy(Invalid.GetData() + Tree + Base + 4, &Huge, 8);
	TestFalse(TEXT("Reject base-variable offset outside section"), RE2UE::ReadMotfsm(Invalid, Source, Fsm, Error));
	TestTrue(TEXT("Invalid base-variable table publishes no graph"), Fsm.Nodes.IsEmpty());
	Invalid = Bytes;
	const uint32 UnknownVersion = 99;
	FMemory::Memcpy(Invalid.GetData() + Tree + Variable, &UnknownVersion, 4);
	TestFalse(TEXT("Reject unknown embedded UVAR version"), RE2UE::ReadMotfsm(Invalid, Source, Fsm, Error));
	Invalid = Bytes;
	const uint64 BeforeVariableBlock = 16;
	FMemory::Memcpy(Invalid.GetData() + Tree + Variable + 8, &BeforeVariableBlock, 8);
	TestFalse(TEXT("Reject UVAR name pointer into another BHVT section"), RE2UE::ReadMotfsm(Invalid, Source, Fsm, Error));
	const FString UserSource = Root / TEXT("natives/stm/appsystem/ch/ch250/motionfsm/ch250.motfsm2.45");
	if (!TestTrue(TEXT("Real userdata pool source"), FFileHelper::LoadFileToArray(Bytes, *UserSource)))
	{
		return false;
	}
	if (!RE2UE::ReadMotfsm(Bytes, UserSource, Fsm, Error))
	{
		AddError(Error);
		return false;
	}
	const auto& Userdata = Fsm.Metadata->GetObjectField(TEXT("decodedSections"))->GetArrayField(TEXT("userdataPaths"));
	if (!TestEqual(TEXT("One typed userdata path"), Userdata.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Userdata class name"), Userdata[0]->AsObject()->GetStringField(TEXT("type")), FString(TEXT("app.ThrowWeaponParameter")));
	TestEqual(TEXT("Userdata dependency path"), Userdata[0]->AsObject()->GetStringField(TEXT("path")), FString(TEXT("appsystem/ch/ch250/userdata/ch250throwweaponparam.user")));
	const FString PackedSource = Root / TEXT("natives/stm/appsystem/gimmick/gminteract/gmaiinteract/gmaiinteract_05_fsm.motfsm2.45");
	if (!TestTrue(TEXT("Real UVAR with a string immediately after a boolean"), FFileHelper::LoadFileToArray(Bytes, *PackedSource)))
	{
		return false;
	}
	if (!RE2UE::ReadMotfsm(Bytes, PackedSource, Fsm, Error))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Packed-variable FSM node population"), Fsm.Nodes.Num(), 10);
	const auto& PackedVariables = Fsm.Metadata->GetObjectField(TEXT("decodedSections"))->GetObjectField(TEXT("variable"))->GetArrayField(TEXT("variables"));
	if (!TestEqual(TEXT("One packed boolean variable"), PackedVariables.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Unaligned UTF16 variable name"), PackedVariables[0]->AsObject()->GetStringField(TEXT("name")), FString(TEXT("Female")));
	TestFalse(TEXT("Packed boolean value preserved"), PackedVariables[0]->AsObject()->GetBoolField(TEXT("value")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmSchemaVariantTest, "RE2UE.MotionFsm.SchemaVariant", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmSchemaVariantTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	const FString Source = Root / TEXT("natives/stm/appsystem/ch/ch300/motionfsm/humannpc.motfsm2.45");
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Exact historical schema-CRC source"), FFileHelper::LoadFileToArray(Bytes, *Source)))
	{
		return false;
	}
	FREMotionFsm Fsm;
	FString Error;
	if (!TestTrue(TEXT("Observed cc49e96b type uses its exact historical schema"), RE2UE::ReadMotfsm(Bytes, Source, Fsm, Error)))
	{
		AddInfo(Error);
		return false;
	}
	const auto& Instances = Fsm.Metadata->GetObjectField(TEXT("sections"))->GetObjectField(TEXT("action"))->GetArrayField(TEXT("instances"));
	const auto Instance = Instances[2829]->AsObject();
	TestEqual(TEXT("Historical source CRC preserved"), Instance->GetStringField(TEXT("crc")), FString(TEXT("cc49e96b")));
	const auto Fields = Instance->GetObjectField(TEXT("fields"));
	TestEqual(TEXT("Historical action ID"), uint32(Fields->GetNumberField(TEXT("ID"))), 1421861355u);
	const auto& Talks = Fields->GetArrayField(TEXT("TargetTalks"));
	if (!TestEqual(TEXT("Historical talk array count"), Talks.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("Historical first talk"), int32(Talks[0]->AsNumber()), 609);
	TestEqual(TEXT("Historical second talk"), int32(Talks[1]->AsNumber()), 622);
	TestEqual(TEXT("Historical emotion"), Fields->GetIntegerField(TEXT("Emotion")), 0);
	TestEqual(TEXT("Historical mouth type"), Fields->GetIntegerField(TEXT("Mouth")), 1);
	uint64 Tree = 0, Action = 0, Info = 0;
	FMemory::Memcpy(&Tree, Bytes.GetData() + 16, 8);
	FMemory::Memcpy(&Action, Bytes.GetData() + Tree + 20, 8);
	FMemory::Memcpy(&Info, Bytes.GetData() + Tree + Action + 24, 8);
	const uint32 UnknownCRC = 0x12345678;
	FMemory::Memcpy(Bytes.GetData() + Tree + Action + Info + 2829 * 8 + 4, &UnknownCRC, 4);
	TestFalse(TEXT("Unknown variant is not accepted by type name or matching fields"), RE2UE::ReadMotfsm(Bytes, Source, Fsm, Error));
	TestTrue(TEXT("Unknown CRC remains explicit"), Error.Contains(TEXT("unknown MOTFSM type/CRC")) && Error.Contains(TEXT("/12345678")));
	TestTrue(TEXT("Unknown schema publishes no graph"), Fsm.Nodes.IsEmpty());
	return true;
}
