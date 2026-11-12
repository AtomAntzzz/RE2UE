#include "Misc/AutomationTest.h"
#include "Formats/REFormats.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECurrentDD2MaterialTest, "RE2UE.Formats.CurrentDD2Materials", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECurrentDD2MaterialTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT")) / TEXT("natives/stm");
	const FString Mdf = Root / TEXT("environment/props/sm8x/sm82/sm82_046/sm82_046_00.mdf2.51");
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Real MDF51 source exists"), FFileHelper::LoadFileToArray(Bytes, *Mdf)))
	{
		return false;
	}
	FString Error;
	TArray<FREMaterial> Materials;
	if (TestTrue(TEXT("Read current DD2 material records"), RE2UE::ReadMdf(Bytes, Mdf, Materials, Error)))
	{
		TestEqual(TEXT("Material count"), Materials.Num(), 1);
		TestTrue(TEXT("Actual texture slot"), Materials[0].Textures.Contains(TEXT("NormalRoughnessMap")));
		TestTrue(TEXT("Actual master shader"), Materials[0].Master.EndsWith(TEXT("Character_Weapon_Gem.mmtr")));
	}
	else
	{
		AddInfo(Error);
	}
	const FString Tex = Root / TEXT("environment/textures/sm82_032_nrmr.tex.251211553");
	if (!TestTrue(TEXT("Real texture exists"), FFileHelper::LoadFileToArray(Bytes, *Tex)))
	{
		return false;
	}
	FRETexture Texture;
	TestTrue(TEXT("Read current DD2 TEX"), RE2UE::ReadTex(Bytes, Tex, Texture, Error));
	TestEqual(TEXT("Texture width"), Texture.Width, 512);
	TestEqual(TEXT("Texture format"), Texture.Format, PF_BC7);
	Bytes.SetNum(50);
	TestFalse(TEXT("Truncated mip table rejected"), RE2UE::ReadTex(Bytes, Tex, Texture, Error));
	return true;
}
