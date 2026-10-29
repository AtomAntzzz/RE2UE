#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"
#include "Integration/REContentBrowserDrop.h"
#include "Import/RETextureDecoder.h"
#include "IContentBrowserDataModule.h"
#include "ContentBrowserDataSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDropTest, "RE2UE.Native.DropTargets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDropTest::RunTest(const FString&)
{
    auto Op = MakeShared<FREAssetDragDropOp>();
    auto* Data=IContentBrowserDataModule::Get().GetSubsystem();
    for (const auto& Pair : TArray<TPair<FString, bool>>{{TEXT("/Game/RE2UEAcceptance"), true}, {TEXT("/Engine/Materials"), false}, {TEXT("/Game/../Engine"), false}, {TEXT("/Unknown"), false}})
    {
        const TArray<FName> Paths{Data->ConvertInternalPathToVirtual(FName(Pair.Key))};
        TestEqual(*Pair.Key, FREContentBrowserDrop::CanAccept(Op, Paths), Pair.Value);
    }
    const FName Virtual=IContentBrowserDataModule::Get().GetSubsystem()->ConvertInternalPathToVirtual(FName(TEXT("/Game/RE2UEAcceptance")));
    TestTrue(TEXT("Actual Content Browser virtual path accepted"),FREContentBrowserDrop::CanAccept(Op,TArray<FName>{Virtual}));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREBC7Test, "RE2UE.Native.RealBC7", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREBC7Test::RunTest(const FString&)
{
    TArray<uint8> Bytes;
    if (!TestTrue(TEXT("Read fixed real BC7 fixture"), FFileHelper::LoadFileToArray(Bytes, *FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_BC7"))))) return false;
    FImage Image;
    FString Error;
    if (!TestTrue(TEXT("Decode source BC7 through Oodle"), RE2UE::DecodeBC(Bytes, 512, 1024, PF_BC7, false, Image, Error))) return false;
    TestEqual(TEXT("Decoded width"), Image.SizeX, 512);
    TestEqual(TEXT("Decoded height"), Image.SizeY, 1024);
    TestEqual(TEXT("BGRA8 buffer length"), Image.RawData.Num(), int64(512 * 1024 * 4));
    TestFalse(TEXT("Truncated BC7 rejected"), RE2UE::DecodeBC(MakeArrayView(Bytes).Left(16), 512, 1024, PF_BC7, false, Image, Error));
    return true;
}
