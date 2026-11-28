// Compare the two real localized sources with the independently decoded RSZ oracle.
#include "Formats/REMotfsmReader.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPragmataWakeupSchemaTest, "RE2UE.MotionFsm.PragmataWakeupSchema", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPragmataWakeupSchemaTest::RunTest(const FString&)
{
    const FString OraclePath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PRAG_WAKEUP_ORACLE"));
    FString Text;
    TSharedPtr<FJsonObject> Oracle;
    if (!TestTrue(TEXT("Required audited oracle"), FFileHelper::LoadFileToString(Text, *OraclePath) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Oracle))) return false;
    if (!TestEqual(TEXT("Both localized sources are required"), Oracle->GetArrayField(TEXT("files")).Num(), 2)) return false;
    int32 FieldCount = 0, UnknownCrcCases = 0, ResourceBoundaryCases = 0;
    for (const auto& FileValue : Oracle->GetArrayField(TEXT("files")))
    {
        const auto ExpectedFile = FileValue->AsObject();
        const FString Source = ExpectedFile->GetStringField(TEXT("path"));
        TArray<uint8> Bytes;
        if (!TestTrue(*Source, FFileHelper::LoadFileToArray(Bytes, *Source))) return false;
        if (!TestEqual(TEXT("Audited source size"), Bytes.Num(), ExpectedFile->GetIntegerField(TEXT("size")))) return false;
        FREMotionFsm Fsm;
        FString Error;
        if (!TestTrue(*Source, RE2UE::ReadFsmv2(Bytes, Source, 42, TEXT("PRAGMATA"), Fsm, Error))) { AddError(Error); return false; }
        const auto Sections = Fsm.Metadata->GetObjectField(TEXT("sections"));
        TArray<int32> UnknownCrcOffsets;
        TArray<FString> UnknownTypeIds;
        int32 FirstTextureOffset = INDEX_NONE;
        for (const auto& Pair : ExpectedFile->GetObjectField(TEXT("sections"))->Values)
        {
            const auto ExpectedSection = Pair.Value->AsObject();
            const auto Section = Sections->GetObjectField(Pair.Key);
            const auto& Instances = Section->GetArrayField(TEXT("instances"));
            const auto& ExpectedInstances = ExpectedSection->GetArrayField(TEXT("instances"));
            const FString Label = Source + TEXT("/") + Pair.Key;
            if (!TestEqual(*Label, Instances.Num(), ExpectedInstances.Num())) return false;
            TestEqual(*(Label + TEXT(" dataEnd")), Section->GetIntegerField(TEXT("dataEnd")), ExpectedSection->GetIntegerField(TEXT("dataEnd")));
            const auto& Objects = Section->GetArrayField(TEXT("objects"));
            const auto& ExpectedObjects = ExpectedSection->GetArrayField(TEXT("objects"));
            if (!TestEqual(*(Label + TEXT(" object count")), Objects.Num(), ExpectedObjects.Num())) return false;
            for (int32 I = 0; I < Objects.Num(); ++I) TestEqual(*(Label + TEXT(" object")), Objects[I]->AsNumber(), ExpectedObjects[I]->AsNumber());
            for (int32 I = 0; I < Instances.Num(); ++I)
            {
                const auto Instance = Instances[I]->AsObject(), Expected = ExpectedInstances[I]->AsObject();
                const FString ItemLabel = Label + FString::Printf(TEXT("/%d"), I);
                for (const TCHAR* Key : {TEXT("typeId"), TEXT("crc"), TEXT("type")})
                    TestEqual(*(ItemLabel + Key), Instance->GetStringField(Key), Expected->GetStringField(Key));
                for (const TCHAR* Key : {TEXT("index"), TEXT("offset"), TEXT("end")})
                    TestEqual(*(ItemLabel + Key), Instance->GetIntegerField(Key), Expected->GetIntegerField(Key));
                const auto Fields = Instance->GetObjectField(TEXT("fields"));
                TestEqual(*(ItemLabel + TEXT(" field count")), Fields->Values.Num(), Expected->GetObjectField(TEXT("fields"))->Values.Num());
                for (const auto& Value : Expected->GetArrayField(TEXT("fieldEvidence")))
                {
                    const auto Field = Value->AsObject();
                    const FString Name = Field->GetStringField(TEXT("name")), Kind = Field->GetStringField(TEXT("kind"));
                    const FString FieldLabel = ItemLabel + TEXT("/") + Name;
                    ++FieldCount;
                    if (Kind == TEXT("Bool")) TestEqual(*FieldLabel, Fields->GetBoolField(Name), Field->GetBoolField(TEXT("value")));
                    else if (Kind == TEXT("U32")) TestEqual(*FieldLabel, Fields->GetNumberField(Name), Field->GetNumberField(TEXT("value")));
                    else
                    {
                        if (!TestTrue(TEXT("Oracle only contains proven string/Guid fields"), Kind == TEXT("Resource") || Kind == TEXT("Guid"))) return false;
                        FString ExpectedValue = Field->GetStringField(TEXT("value"));
                        if (Kind == TEXT("Resource"))
                        {
                            // Oracle retains the exact raw UTF16 source; reader's existing resource contract normalizes it.
                            ExpectedValue.RemoveFromStart(TEXT("@"));
                            ExpectedValue = ExpectedValue.Replace(TEXT("\\"), TEXT("/")).ToLower();
                            if (FirstTextureOffset == INDEX_NONE) FirstTextureOffset = Field->GetIntegerField(TEXT("offset"));
                        }
                        TestEqual(*FieldLabel, Fields->GetStringField(Name), ExpectedValue);
                    }
                }
                const FString TypeId = Expected->GetStringField(TEXT("typeId"));
                if ((TypeId == TEXT("f72a1039") || TypeId == TEXT("19f20f4e")) && !UnknownTypeIds.Contains(TypeId))
                {
                    UnknownTypeIds.Add(TypeId);
                    UnknownCrcOffsets.Add(Expected->GetIntegerField(TEXT("infoOffset")) + 4);
                }
            }
        }
        if (!TestEqual(TEXT("Both newly supported action types must be mutated"), UnknownCrcOffsets.Num(), 2)) return false;
        for (int32 I = 0; I < UnknownCrcOffsets.Num(); ++I)
        {
            TArray<uint8> Mutated = Bytes;
            const uint32 UnknownCRC = 0x12345678;
            FMemory::Memcpy(Mutated.GetData() + UnknownCrcOffsets[I], &UnknownCRC, sizeof(UnknownCRC));
            TestFalse(TEXT("Unknown exact CRC remains rejected"), RE2UE::ReadFsmv2(Mutated, Source, 42, TEXT("PRAGMATA"), Fsm, Error));
            TestTrue(TEXT("Diagnostic names the rejected type/CRC"), Error.Contains(TEXT("unknown MOTFSM type/CRC ") + UnknownTypeIds[I] + TEXT("/12345678")));
            TestTrue(TEXT("Rejected CRC publishes no graph"), Fsm.Nodes.IsEmpty());
            ++UnknownCrcCases;
        }
        if (!TestTrue(TEXT("Slide action resource length was audited"), FirstTextureOffset != INDEX_NONE)) return false;
        TArray<uint8> Mutated = Bytes;
        const uint32 InvalidLength = 0xffffffff;
        FMemory::Memcpy(Mutated.GetData() + FirstTextureOffset, &InvalidLength, sizeof(InvalidLength));
        TestFalse(TEXT("Resource length cannot cross section bounds"), RE2UE::ReadFsmv2(Mutated, Source, 42, TEXT("PRAGMATA"), Fsm, Error));
        TestTrue(TEXT("Malformed resource reports bounded string data"), Error.Contains(TEXT("string data")));
        TestTrue(TEXT("Rejected resource publishes no graph"), Fsm.Nodes.IsEmpty());
        ++ResourceBoundaryCases;
    }
    TestEqual(TEXT("All independently decoded field values checked"), FieldCount, 67);
    TestEqual(TEXT("Both new CRC variants rejected in both sources"), UnknownCrcCases, 4);
    TestEqual(TEXT("Resource length rejected in both sources"), ResourceBoundaryCases, 2);
    return true;
}
