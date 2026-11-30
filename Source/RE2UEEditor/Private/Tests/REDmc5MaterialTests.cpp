#include "Formats/REFormats.h"
#include "Operations/REMaterialSurface.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5MaterialMissingSlotsTest, "RE2UE.DMC5.Materials.IncompleteTemplate", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5MaterialMissingSlotsTest::RunTest(const FString&)
{
	FREPreparedMaterial Layer;
	Layer.Data.Master = TEXT("MasterMaterial/Master/Env_MaterialBlend.mmtr");
	for (const TCHAR* Name : {TEXT("MatA_BaseMetalMap"), TEXT("MatA_NormalRoughnessMap"), TEXT("MatB_BaseMetalMap"), TEXT("BlendMaskMap")})
	{
		Layer.Data.Textures.Add(Name, TEXT("sample.tex"));
	}
	RE2UE::DescribeSurface(Layer, 1);
	TestFalse(TEXT("Unprovided second normal is never requested"), Layer.ExtraTextureSlots.Contains(TEXT("LayerPackedMap")));
	FREPreparedMaterial Water;
	Water.Data.Master = TEXT("MasterMaterial/Master/Env_WaterfallTrans2.mmtr");
	Water.Data.Textures.Add(TEXT("WaterBaseAlphaMap"), TEXT("sample.tex"));
	RE2UE::DescribeSurface(Water, 1);
	return TestTrue(TEXT("Unprovided water normal is never requested"), Water.NormalSlot.IsEmpty());
}

static bool SurveySourceRoutes(FAutomationTestBase& Test, bool bRe4)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(bRe4 ? TEXT("RE2UE_RE4_MATERIAL_ROOT") : TEXT("RE2UE_DMC5_MATERIAL_ROOT"));
	const FString Report = FPlatformMisc::GetEnvironmentVariable(bRe4 ? TEXT("RE2UE_RE4_MATERIAL_SURVEY") : TEXT("RE2UE_DMC5_MATERIAL_SURVEY"));
	if (!Test.TestFalse(TEXT("Material inputs configured"), Root.IsEmpty() || Report.IsEmpty())) return false;
	TArray<FString> Paths;
	IFileManager::Get().FindFilesRecursive(Paths, *Root, bRe4 ? TEXT("*.mdf2.32") : TEXT("*.mdf2.10"), true, false);
	if (!Test.TestEqual(TEXT("Original build MDF count"), Paths.Num(), bRe4 ? 7539 : 6031)) return false;
	Paths.Sort();
	TArray<TSharedPtr<FJsonValue>> Records;
	TMap<FString, int32> FamilyCounts;
	for (const FString& Path : Paths)
	{
		TArray<uint8> Bytes;
		TArray<FREMaterial> Materials;
		FString Error;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path) || !RE2UE::ReadMdf(Bytes, Path, Materials, Error))
		{
			Test.AddError(Path + TEXT(" ") + Error);
			return false;
		}
		FString Relative = Path;
		FPaths::MakePathRelativeTo(Relative, *(Root / TEXT("")));
		for (auto& Material : Materials)
		{
			FREPreparedMaterial Prepared;
			Prepared.Data = MoveTemp(Material);
			RE2UE::DescribeSurface(Prepared, 2);
			++FamilyCounts.FindOrAdd(Prepared.Parent);
			auto Row = MakeShared<FJsonObject>();
			Row->SetStringField(TEXT("path"), Relative);
			Row->SetStringField(TEXT("material"), Prepared.Data.Name);
			Row->SetStringField(TEXT("master"), Prepared.Data.Master);
			Row->SetStringField(TEXT("parent"), Prepared.Parent);
			Row->SetBoolField(TEXT("masked"), Prepared.bMasked);
			Row->SetBoolField(TEXT("two_sided"), Prepared.bTwoSided);
			Row->SetBoolField(TEXT("translucent"), Prepared.bTranslucent);
			if (Relative.EndsWith(TEXT("pl0000_01_head/pl0000_01.mdf2.10")) &&
				(Prepared.Data.Name == TEXT("m_eyeouter") || Prepared.Data.Name == TEXT("m_eyeshadow")))
			{
				Test.TestTrue(TEXT("Nero eye layer uses translucency"), Prepared.bTranslucent && !Prepared.bMasked);
				Test.TestEqual(TEXT("Nero authored alpha"), Prepared.Scalars.FindChecked(TEXT("Opacity")), Prepared.Data.Name == TEXT("m_eyeouter") ? .09f : 1.f);
			}
			Records.Add(MakeShared<FJsonValueObject>(Row));
		}
	}
	struct FFamilyCount { const TCHAR* Parent; int32 Dmc5; int32 Re4; };
	const FFamilyCount ExpectedFamilies[] = {
		{TEXT("M_DD2SurfaceV3"), 20501, 20492}, {TEXT("M_DD2SurfaceV3_Unlit"), 280, 2},
		{TEXT("M_DD2SurfaceV3_Hair"), 264, 379}, {TEXT("M_DD2SurfaceV3_Decal"), 191, 916},
		{TEXT("M_DD2SurfaceV3_Skin"), 337, 206}, {TEXT("M_DD2SurfaceV3_Layered"), 72, 5608},
		{TEXT("M_DD2SurfaceV3_Eye"), 48, 327}, {TEXT("M_DD2SurfaceV3_Water"), 6, 3},
		{TEXT("M_DD2SurfaceV3_Foliage"), 1, 139}
	};
	for (const FFamilyCount& Family : ExpectedFamilies)
	{
		Test.TestEqual(Family.Parent, FamilyCounts.FindRef(Family.Parent), bRe4 ? Family.Re4 : Family.Dmc5);
	}
	Test.TestEqual(TEXT("Source material record count"), Records.Num(), bRe4 ? 28072 : 21700);
	FString Json;
	return Test.TestTrue(TEXT("Write whole-source family survey"), FJsonSerializer::Serialize(Records, TJsonWriterFactory<>::Create(&Json)) && FFileHelper::SaveStringToFile(Json, *Report));
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5MaterialSurveyTest, "RE2UE.DMC5.Materials.SourceRoutes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5MaterialSurveyTest::RunTest(const FString&)
{
	return SurveySourceRoutes(*this, false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE4MaterialSurveyTest, "RE2UE.RE4.Materials.SourceRoutes", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE4MaterialSurveyTest::RunTest(const FString&)
{
	return SurveySourceRoutes(*this, true);
}
