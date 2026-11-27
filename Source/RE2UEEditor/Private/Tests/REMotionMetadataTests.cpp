#include "Formats/REMotionMetadataReader.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

namespace
{
	bool CompareMetadata(FAutomationTestBase& Test, const TSharedPtr<FJsonValue>& Actual, const TSharedPtr<FJsonValue>& Expected, const FString& Path)
	{
		if (!Test.TestEqual(*Path, int32(Actual->Type), int32(Expected->Type)))
		{
			return false;
		}
		if (Expected->Type == EJson::Object)
		{
			const auto A = Actual->AsObject();
			const auto E = Expected->AsObject();
			bool bOk = Test.TestEqual(*(Path + TEXT(".fields")), A->Values.Num(), E->Values.Num());
			for (const auto& Pair : E->Values)
			{
				const auto* Value = A->Values.Find(Pair.Key);
				bOk &= Test.TestTrue(*(Path + TEXT(".") + Pair.Key), Value != nullptr);
				if (Value)
				{
					bOk &= CompareMetadata(Test, *Value, Pair.Value, Path + TEXT(".") + Pair.Key);
				}
			}
			return bOk;
		}
		if (Expected->Type == EJson::Array)
		{
			const auto& A = Actual->AsArray();
			const auto& E = Expected->AsArray();
			bool bOk = Test.TestEqual(*(Path + TEXT(".count")), A.Num(), E.Num());
			for (int32 I = 0; I < FMath::Min(A.Num(), E.Num()); ++I)
			{
				bOk &= CompareMetadata(Test, A[I], E[I], Path + FString::Printf(TEXT("[%d]"), I));
			}
			return bOk;
		}
		if (Expected->Type == EJson::String)
		{
			return Test.TestEqual(*Path, Actual->AsString(), Expected->AsString());
		}
		if (Expected->Type == EJson::Number)
		{
			return Test.TestEqual(*Path, Actual->AsNumber(), Expected->AsNumber());
		}
		if (Expected->Type == EJson::Boolean)
		{
			return Test.TestEqual(*Path, Actual->AsBool(), Expected->AsBool());
		}
		return true;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionMetadataSurveyTest, "RE2UE.MotionMetadata.DD2Survey", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionMetadataSurveyTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	const FString Oracle = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motion-offline-2026-11-17/metadata-oracle.json");
	FString Text, Error;
	TArray<TSharedPtr<FJsonValue>> Rows;
	if (!TestTrue(TEXT("Load independent oracle"), FFileHelper::LoadFileToString(Text, *Oracle)) ||
	    !TestTrue(TEXT("Parse oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Rows)))
	{
		return false;
	}
	int32 Uvars = 0, Jmaps = 0;
	for (const auto& Row : Rows)
	{
		const FString Path = Row->AsObject()->GetStringField(TEXT("path"));
		const auto Expected = Row->AsObject()->GetObjectField(TEXT("data"));
		TArray<uint8> Bytes;
		if (!TestTrue(*Path, FFileHelper::LoadFileToArray(Bytes, *(Root / Path))))
		{
			continue;
		}
		TSharedPtr<FJsonObject> Actual;
		const bool bUvar = Path.EndsWith(TEXT(".uvar.3"));
		bUvar ? ++Uvars : ++Jmaps;
		const bool bRead = bUvar ? RE2UE::ReadMotionUserVariables(Bytes, Path, Actual, Error) : RE2UE::ReadMotionJointMap(Bytes, Path, Actual, Error);
		if (!TestTrue(*(Path + TEXT(": ") + Error), bRead))
		{
			continue;
		}
		CompareMetadata(*this, MakeShared<FJsonValueObject>(Actual), MakeShared<FJsonValueObject>(Expected), Path);
	}
	TestEqual(TEXT("All standalone UVAR files"), Uvars, 11);
	TestEqual(TEXT("All standalone JMAP files"), Jmaps, 84);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREJmap26SectionsTest, "RE2UE.MotionMetadata.Jmap26Sections", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREJmap26SectionsTest::RunTest(const FString&)
{
	TArray<uint8> Bytes;
	Bytes.SetNumZeroed(148);
	Bytes[0] = 26;
	FMemory::Memcpy(Bytes.GetData() + 4, "jmap", 4);
	Bytes[24] = 112; // Empty 32-byte expression table.
	Bytes[40] = 144; // Extension occupies the last four bytes.
	Bytes[72] = 146; // Reserved header data happens to point into the extension.
	FMemory::Memcpy(Bytes.GetData() + 144, "\x10\x20\x30\x40", 4);
	TSharedPtr<FJsonObject> Out;
	FString Error;
	if (!TestTrue(TEXT("Read JMAP26 extension"), RE2UE::ReadMotionJointMap(Bytes, TEXT("fixture.jmap.26"), Out, Error))) return false;
	const auto& Sections = Out->GetArrayField(TEXT("uninterpreted_sections"));
	if (!TestEqual(TEXT("One extension"), Sections.Num(), 1)) return false;
	TestEqual(TEXT("Reserved data does not truncate the section"), Sections[0]->AsObject()->GetStringField(TEXT("data")), FString(TEXT("10203040")));
	TestFalse(TEXT("Reject truncated fixed header"), RE2UE::ReadMotionJointMap(MakeArrayView(Bytes).Left(111), TEXT("fixture.jmap.26"), Out, Error));
	TestTrue(TEXT("Report the header boundary"), Error.Contains(TEXT("JMAP header")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionMetadataBoundaryTest, "RE2UE.MotionMetadata.Boundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionMetadataBoundaryTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	const TArray<FString> Paths = {
	    TEXT("natives/stm/appsystem/ch/common/human/uservariables/humanmotionvariables.uvar.3"), TEXT("natives/stm/appsystem/ch/common/human/jointmap/humanjointmap.jmap.29")};
	for (int32 I = 0; I < Paths.Num(); ++I)
	{
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Load boundary source"), FFileHelper::LoadFileToArray(Bytes, *(Root / Paths[I]))))
		{
			return false;
		}
		TSharedPtr<FJsonObject> Out;
		FString Error;
		auto Read = [&](TConstArrayView<uint8> Data) { return I == 0 ? RE2UE::ReadMotionUserVariables(Data, Paths[I], Out, Error) : RE2UE::ReadMotionJointMap(Data, Paths[I], Out, Error); };
		TestTrue(TEXT("Valid source"), Read(Bytes));
		TestFalse(TEXT("Truncated header"), Read(MakeArrayView(Bytes).Left(20)));
		TestFalse(TEXT("Failure publishes no partial JSON"), Out.IsValid());
		Bytes[0] = 99;
		TestFalse(TEXT("Reject unknown version"), Read(Bytes));
		Bytes[0] = I == 0 ? 3 : 29;
		const uint64 Outside = MAX_uint64;
		FMemory::Memcpy(Bytes.GetData() + 16, &Outside, 8);
		TestFalse(TEXT("Reject out of bounds table"), Read(Bytes));
		TestTrue(TEXT("Boundary failure is diagnosed"), !Error.IsEmpty());
	}
	TArray<uint8> ExpressionBytes;
	const FString ExpressionPath = Root / TEXT("natives/stm/vfx/uservariables/artists/13_globalparam_gm_00_000.uvar.3");
	if (!TestTrue(TEXT("Load real expression"), FFileHelper::LoadFileToArray(ExpressionBytes, *ExpressionPath)))
	{
		return false;
	}
	uint64 Variables, Expression, HashInfo, GuidIndices;
	FMemory::Memcpy(&Variables, ExpressionBytes.GetData() + 16, 8);
	FMemory::Memcpy(&Expression, ExpressionBytes.GetData() + Variables + 32, 8);
	FMemory::Memcpy(&HashInfo, ExpressionBytes.GetData() + 32, 8);
	FMemory::Memcpy(&GuidIndices, ExpressionBytes.GetData() + HashInfo + 8, 8);
	TSharedPtr<FJsonObject> Out;
	FString Error;
	TestTrue(TEXT("Read source expression"), RE2UE::ReadMotionUserVariables(ExpressionBytes, ExpressionPath, Out, Error));
	auto Damaged = ExpressionBytes;
	const int16 UnknownNode = 30000;
	FMemory::Memcpy(Damaged.GetData() + Expression + 20, &UnknownNode, 2);
	TestFalse(TEXT("Reject nonexistent output node"), RE2UE::ReadMotionUserVariables(Damaged, ExpressionPath, Out, Error));
	Damaged = ExpressionBytes;
	const int16 NegativeCount = -1;
	FMemory::Memcpy(Damaged.GetData() + Expression + 16, &NegativeCount, 2);
	TestFalse(TEXT("Reject negative node count"), RE2UE::ReadMotionUserVariables(Damaged, ExpressionPath, Out, Error));
	Damaged = ExpressionBytes;
	const uint32 InvalidIndex = MAX_uint32;
	FMemory::Memcpy(Damaged.GetData() + GuidIndices, &InvalidIndex, 4);
	TestFalse(TEXT("Reject invalid variable hash index"), RE2UE::ReadMotionUserVariables(Damaged, ExpressionPath, Out, Error));
	Damaged = ExpressionBytes;
	const uint32 UnknownType = 99;
	FMemory::Memcpy(Damaged.GetData() + Variables + 40, &UnknownType, 4);
	TestFalse(TEXT("Reject unvalidated value encoding"), RE2UE::ReadMotionUserVariables(Damaged, ExpressionPath, Out, Error));
	TestFalse(TEXT("Never publish partially read metadata"), Out.IsValid());
	TArray<uint8> Embedded;
	Embedded.SetNumZeroed(112);
	const uint32 Version = 3, Magic = 0x72617675;
	FMemory::Memcpy(Embedded.GetData() + 64, &Version, 4);
	FMemory::Memcpy(Embedded.GetData() + 68, &Magic, 4);
	TestTrue(TEXT("MOTFSM offset origin differs from header location"), RE2UE::ReadMotionUserVariables(Embedded, TEXT("BHVT fixture"), Out, Error, 64));
	const uint64 BeforeSection = 32;
	FMemory::Memcpy(Embedded.GetData() + 72, &BeforeSection, 8);
	TestFalse(TEXT("Embedded metadata cannot read preceding BHVT data"), RE2UE::ReadMotionUserVariables(Embedded, TEXT("BHVT fixture"), Out, Error, 64));
	return true;
}
