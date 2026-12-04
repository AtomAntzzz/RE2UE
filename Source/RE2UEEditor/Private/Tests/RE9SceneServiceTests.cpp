#include "RE2UESubsystem.h"
#include "Library/REAssetLibrary.h"
#include "Editor.h"
#include "Operations/REValidation.h"
#include "Misc/AutomationTest.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

// The companion Editor capture script submits jobs to this process-local fixture.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9SceneServiceFixture, "RE2UE.RE9.Scene.ServiceFixture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9SceneServiceFixture::RunTest(const FString&)
{
	FString Text;
	TArray<TSharedPtr<FJsonValue>> Jobs;
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SCENES"));
	if (!TestTrue(TEXT("Read scene jobs"), FFileHelper::LoadFileToString(Text, *Manifest) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Jobs) && !Jobs.IsEmpty()))
	{
		return false;
	}
	auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = TEXT("RE9SceneAcceptance");
	Library->Game = TEXT("RE9");
	Library->Versions = {
	    {TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("PFB_VERSION"), TEXT("18")}, {TEXT("MESH_VERSION"), TEXT("250925211")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("250813143")}};
	for (const auto& Job : Jobs)
	{
		auto Entry = MakeShared<FREAssetEntry>();
		Entry->Key = Entry->Path = Job->AsObject()->GetStringField(TEXT("path"));
		Entry->Type = FPaths::GetExtension(Entry->Path);
		Library->Entries.Add(Entry);
		Library->ByKey.Add(Entry->Key, Entry);
	}
	auto* Service = GEditor->GetEditorSubsystem<URE2UESubsystem>();
	Service->RegisterLibrary(Library);
	auto Binding = MakeShared<FJsonObject>();
	Binding->SetStringField(TEXT("libraryId"), Library->Id);
	Binding->SetStringField(TEXT("game"), Library->Game);
	Binding->SetStringField(TEXT("platform"), TEXT("stm"));
	Binding->SetStringField(TEXT("root"), FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SOURCE")));
	FString Json;
	FJsonSerializer::Serialize(Binding, TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&Json));
	// This process-local binding exercises the service without changing the user's installed library.
	auto* Config = GConfig->FindConfigFile(FString(FPlatformProcess::UserSettingsDir()) / TEXT("RE2UE/Bindings.ini"));
	if (!TestNotNull(TEXT("Machine binding configuration"), Config))
	{
		return false;
	}
	Config->SetString(*Library->Id, TEXT("Binding"), *Json);
	for (const auto& Job : Jobs)
	{
		if (Job->AsObject()->GetStringField(TEXT("role")) != TEXT("Large")) continue;
		const auto& Entry = Library->ByKey.FindChecked(Job->AsObject()->GetStringField(TEXT("path")));
		const FREPreparedAsset Prepared = RE2UE::Prepare(*Library, *Entry, Service->GetBinding(Library->Id), true);
		TestEqual(TEXT("Expanded large scene"), Prepared.Scene.Nodes.Num(), 2239);
		TestEqual(TEXT("Shared renderer binding prepared once"), Prepared.SceneMeshes.Num(), 1);
		for (const auto& Pair : Prepared.SceneMeshes)
		{
			TestEqual(TEXT("Shared mesh validated"), Pair.Value->Result.Outcome, EREItemOutcome::Validated);
			TestTrue(TEXT("Temporary decoded LOD buffers released"), Pair.Value->Mesh.LODs.IsEmpty());
			for (const auto& Texture : Pair.Value->Textures)
				TestTrue(TEXT("Preparation retains no decoded texture pixels"), Texture.Image.RawData.IsEmpty());
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9SourceLightsTest, "RE2UE.RE9.Scene.LightFields", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9SourceLightsTest::RunTest(const FString&)
{
	// Values independently decoded from named Build 23634047 RSZ fields.
	struct FSample
	{
		const TCHAR* Path;
		int32 Node;
		const TCHAR* Actor;
		ERESceneLightType Type;
		float Intensity, Range, Cone, Length;
	};
	const FSample Samples[] = {
	    {TEXT("light/scene/chap4/stagelight/st40_140.scn.21"), 0, TEXT("st40_140_S_nameless_000"), ERESceneLightType::Spot, 700.f, 1000.f, 30.f, 0.f},
	    {TEXT("light/scene/chap4/stagelight/st40_228.scn.21"), 0, TEXT("st00_000_P_nameless_000"), ERESceneLightType::Point, 50.f, 20.0000003f, 0.f, 0.f},
	    {TEXT("light/scene/chap5/stagelight_pt/st50_000.scn.21"), 5, TEXT("st50_000_C_02_000"), ERESceneLightType::Spot, 3000000.f, 13500.f, 25.f, 0.f},
	    {TEXT("light/scene/chap4/stagelight_pt/st40_474.scn.21"), 2, TEXT("st00_000_PS_key_000"), ERESceneLightType::ProjectionSpot, 150000.f, 3000.f, 50.f, 0.f},
	    {TEXT("appsystem/light/scene/light.scn.21"), 0, TEXT("DirectionalLight"), ERESceneLightType::Directional, 1.f, 0.f, 0.f, 0.f},
	    {TEXT("event/cutscene/c342s000/c342s000_light.scn.21"), 13, TEXT("tps_S00_C01_A_Light_003"), ERESceneLightType::Area, 1500.f, 0.f, 0.f, 0.f},
	};
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SOURCE")) / TEXT("natives/stm");
	for (const auto& Sample : Samples)
	{
		TArray<uint8> Bytes;
		FREScene Scene;
		FString Error;
		if (!TestTrue(Sample.Path, FFileHelper::LoadFileToArray(Bytes, *(Root / Sample.Path)) && RE2UE::ReadScene(Bytes, Sample.Path, Scene, Error, nullptr, true)))
		{
			AddError(Error);
			continue;
		}
		if (!TestTrue(TEXT("Source node exists"), Scene.Nodes.IsValidIndex(Sample.Node)))
		{
			continue;
		}
		const auto& Node = Scene.Nodes[Sample.Node];
		TestEqual(TEXT("Source light owner"), Node.Name, FString(Sample.Actor));
		if (!TestEqual(TEXT("Light on selected node"), Node.Lights.Num(), 1))
		{
			continue;
		}
		const auto& Light = Node.Lights[0];
		TestEqual(TEXT("Light type"), Light.Type, Sample.Type);
		TestEqual(TEXT("Power"), Light.Intensity, Sample.Intensity);
		TestEqual(TEXT("Effective range in centimetres"), Light.Range, Sample.Range);
		TestEqual(TEXT("Full cone angle"), Light.Cone, Sample.Cone);
		TestEqual(TEXT("Source length in centimetres"), Light.SourceLength, Sample.Length);
	}
	return true;
}
