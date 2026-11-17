#include "Operations/REMaterialSurface.h"
#include "Import/REMaterialRoute.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMultiGameSurfaceProfilesTest, "RE2UE.MultiGame.SurfaceProfiles",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMultiGameSurfaceProfilesTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SURFACE_MANIFEST"));
	FString Text;
	if (!TestTrue(TEXT("Read explicit material profile manifest"), FFileHelper::LoadFileToString(Text, *Manifest))) return false;
	TSharedPtr<FJsonObject> Input;
	if (!TestTrue(TEXT("Parse material profile manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Input))) return false;
	TArray<TSharedPtr<FJsonValue>> Results;
	for (const auto& Value : Input->GetArrayField(TEXT("samples")))
	{
		const auto& Sample = Value->AsObject();
		const FString Path = Sample->GetStringField(TEXT("path")), Name = Sample->GetStringField(TEXT("material"));
		TArray<uint8> Bytes;
		TArray<FREMaterial> Materials;
		FString Error;
		if (!TestTrue(TEXT("Read actual MDF: ") + Path, FFileHelper::LoadFileToArray(Bytes, *Path)) ||
		    !TestTrue(TEXT("Parse actual MDF: ") + Path, RE2UE::ReadMdf(Bytes, Path, Materials, Error))) return false;
		const FREMaterial* Source = Materials.FindByPredicate([&](const FREMaterial& Material) { return Material.Name == Name; });
		if (!TestNotNull(TEXT("Actual slot exists: ") + Name, Source)) return false;
		FREPreparedMaterial Prepared;
		Prepared.Data = *Source;
		RE2UE::DescribeSurface(Prepared, 2);
		const auto Route = RE2UE::DescribeMaterialRoute(Prepared);
		TestEqual(TEXT("Source evidence selects family: ") + Path + TEXT(" / ") + Name, Prepared.Parent, Sample->GetStringField(TEXT("parent")));
		for (const auto& Expected : Sample->GetObjectField(TEXT("scalars"))->Values)
		{
			const float* Actual = Prepared.Scalars.Find(FName(*FString(Expected.Key)));
			if (TestNotNull(TEXT("Mapped scalar exists: ") + FString(Expected.Key), Actual))
				TestEqual(TEXT("Actual source scalar: ") + FString(Expected.Key), *Actual, float(Expected.Value->AsNumber()));
		}
		for (const auto& Expected : Sample->GetObjectField(TEXT("extras"))->Values)
			TestEqual(TEXT("Actual source texture slot: ") + FString(Expected.Key), Prepared.ExtraTextureSlots.FindRef(FName(*FString(Expected.Key))), Expected.Value->AsString());
		auto Result = MakeShared<FJsonObject>();
		Result->SetStringField(TEXT("path"), Path);
		Result->SetStringField(TEXT("material"), Name);
		Result->SetStringField(TEXT("parent"), Prepared.Parent);
		Result->SetStringField(TEXT("route"), Route.Name());
		Result->SetStringField(TEXT("baseSlot"), Prepared.BaseSlot);
		Result->SetStringField(TEXT("normalSlot"), Prepared.NormalSlot);
		Result->SetStringField(TEXT("maskSlot"), Prepared.MaskSlot);
		Result->SetNumberField(TEXT("clipValue"), Route.ClipValue);
		TArray<TSharedPtr<FJsonValue>> Warnings;
		for (const FString& Warning : Prepared.SurfaceWarnings) Warnings.Add(MakeShared<FJsonValueString>(Warning));
		Result->SetArrayField(TEXT("warnings"), Warnings);
		Results.Add(MakeShared<FJsonValueObject>(Result));
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetArrayField(TEXT("results"), Results);
	FString Output;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Output));
	TestTrue(TEXT("Write actual material mapping evidence"), FFileHelper::SaveStringToFile(Output, *(Manifest + TEXT(".results.json"))));
	return true;
}
