#include "Formats/RESceneReader.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneReaderTest, "RE2UE.Scene.Reader", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneReaderTest::RunTest(const FString&)
{
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT")) / TEXT("natives/stm/appdata/field/hlod/fieldhlod_52.scn.21");
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Real SCN source"), FFileHelper::LoadFileToArray(Bytes, *Source)))
	{
		return false;
	}
	FREScene Scene;
	FString Error;
	TAtomic<bool> Stop(true);
	TestFalse(TEXT("Cancelled scene preview aborts the parse"), RE2UE::ReadScene(Bytes, Source, Scene, Error, &Stop));
	TestTrue(TEXT("Cancelled parse publishes no partial hierarchy"), Scene.Nodes.IsEmpty());
	if (!TestTrue(*Error, RE2UE::ReadScene(Bytes, Source, Scene, Error)))
	{
		AddError(Error);
		return false;
	}
	if (!TestEqual(TEXT("One object"), Scene.Nodes.Num(), 1))
	{
		return false;
	}
	const auto& Node = Scene.Nodes[0];
	TestEqual(TEXT("Source name"), Node.Name, FString(TEXT("FieldHLOD_52")));
	TestEqual(TEXT("Root"), Node.Parent, INDEX_NONE);
	TestTrue(TEXT("Identity placement"), Node.LocalTransform.Equals(FTransform::Identity));
	if (!TestEqual(TEXT("One render mesh"), Node.Meshes.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("Normalize resource marker"), Node.Meshes[0].Mesh, FString(TEXT("appdata/field/_hlod/out_instanced_merged_52_mul_0_4.mesh")));
	TestEqual(TEXT("Explicit MDF"), Node.Meshes[0].Material, FString(TEXT("appdata/field/_hlod/fieldhlod_52.mdf2")));
	// The source transform begins at absolute 544. Modify the input, not the parsed result.
	TArray<uint8> Moved = Bytes;
	const float Position[4] = {1, 2, 3, 0}, Scale[4] = {2, 3, 4, 0};
	FMemory::Memcpy(Moved.GetData() + 544, Position, sizeof(Position));
	const FQuat4f Rotation(FVector3f::YAxisVector, UE_PI / 2);
	FMemory::Memcpy(Moved.GetData() + 560, &Rotation, sizeof(Rotation));
	FMemory::Memcpy(Moved.GetData() + 576, Scale, sizeof(Scale));
	TestTrue(TEXT("Changed transform"), RE2UE::ReadScene(Moved, Source, Scene, Error));
	if (!Scene.Nodes.IsEmpty())
	{
		TestTrue(TEXT("Meters and coordinate basis"), Scene.Nodes[0].LocalTransform.GetTranslation().Equals(FVector(100, 300, 200)));
		TestTrue(TEXT("Source +Y rotation turns UE +X toward -Y"), Scene.Nodes[0].LocalTransform.GetRotation().RotateVector(FVector::XAxisVector).Equals(-FVector::YAxisVector, .0001));
		TestTrue(TEXT("Scale axes"), Scene.Nodes[0].LocalTransform.GetScale3D().Equals(FVector(2, 4, 3)));
	}
	TArray<uint8> Invalid = Bytes;
	const int32 SelfParent = 0;
	FMemory::Memcpy(Invalid.GetData() + 84, &SelfParent, 4);
	TestFalse(TEXT("Reject hierarchy cycle"), RE2UE::ReadScene(Invalid, Source, Scene, Error));
	TestTrue(TEXT("Failure publishes no nodes"), Scene.Nodes.IsEmpty());
	Invalid = Bytes;
	Invalid.SetNum(Bytes.Num() - 8);
	TestFalse(TEXT("Reject truncated instance"), RE2UE::ReadScene(Invalid, Source, Scene, Error));
	Invalid = Bytes;
	uint64 RszOffset;
	FMemory::Memcpy(&RszOffset, Bytes.GetData() + 56, sizeof(RszOffset));
	FMemory::Memzero(Invalid.GetData() + RszOffset + 12, sizeof(uint32));
	TestFalse(TEXT("Reject empty RSZ instance table"), RE2UE::ReadScene(Invalid, Source, Scene, Error));
	TestTrue(TEXT("Diagnose the instance count"), Error.Contains(TEXT("instance count")));
	Invalid = Bytes;
	const uint64 Huge = MAX_uint64;
	FMemory::Memcpy(Invalid.GetData() + 56, &Huge, 8);
	TestFalse(TEXT("Reject out of range RSZ offset"), RE2UE::ReadScene(Invalid, Source, Scene, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneSurveyTest, "RE2UE.Survey.SceneReader", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneSurveyTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT")) / TEXT("natives/stm");
	TArray<FString> Paths;
	IFileManager::Get().FindFilesRecursive(Paths, *Root, TEXT("*.scn.21"), true, false);
	TestTrue(TEXT("Source scenes found"), !Paths.IsEmpty());
	int32 Passed = 0, Nodes = 0, Meshes = 0, Nested = 0, Lights = 0, SkippedLights = 0;
	TArray<TSharedPtr<FJsonValue>> Failures;
	for (const auto& Path : Paths)
	{
		TArray<uint8> Bytes;
		FREScene Scene;
		FString Error;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path) || !RE2UE::ReadScene(Bytes, Path, Scene, Error))
		{
			auto Detail = MakeShared<FJsonObject>();
			Detail->SetStringField(TEXT("path"), Path);
			Detail->SetStringField(TEXT("error"), Error);
			Failures.Add(MakeShared<FJsonValueObject>(Detail));
			continue;
		}
		++Passed;
		for (const auto& Diagnostic : Scene.Diagnostics) SkippedLights += Diagnostic.Contains(TEXT("a light has invalid parameters"));
		Nodes += Scene.Nodes.Num();
		for (const auto& Node : Scene.Nodes)
		{
			Meshes += Node.Meshes.Num();
			Nested += !Node.NestedScene.IsEmpty();
			Lights += Node.Lights.Num();
		}
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("total"), Paths.Num());
	Report->SetNumberField(TEXT("readable"), Passed);
	Report->SetNumberField(TEXT("nodes"), Nodes);
	Report->SetNumberField(TEXT("meshes"), Meshes);
	Report->SetNumberField(TEXT("nested_scenes"), Nested);
	Report->SetNumberField(TEXT("lights"), Lights);
	Report->SetNumberField(TEXT("skipped_lights"), SkippedLights);
	Report->SetArrayField(TEXT("failures"), Failures);
	FString Json;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	const FString Output = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/scn-2026-11-12/native-survey.json");
	TestTrue(TEXT("Write survey"), FFileHelper::SaveStringToFile(Json, *Output));
	AddInfo(FString::Printf(TEXT("SCN: %d/%d readable, %d nodes, %d mesh components, %d nested references, %d lights, %d skipped lights"), Passed, Paths.Num(), Nodes, Meshes, Nested, Lights, SkippedLights));
	TestEqual(TEXT("Declared corpus readable"), Passed, Paths.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9SceneCorpusTest, "RE2UE.RE9.Scene.Corpus", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9SceneCorpusTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SOURCE")) / TEXT("natives/stm");
	for (const bool bPrefab : {false, true})
	{
		TArray<FString> Paths;
		IFileManager::Get().FindFilesRecursive(Paths, *Root, bPrefab ? TEXT("*.pfb.18") : TEXT("*.scn.21"), true, false);
		if (bPrefab) IFileManager::Get().FindFilesRecursive(Paths, *Root, TEXT("*.pfb.18.x64"), true, false, false);
		TestEqual(TEXT("Winning files found"), Paths.Num(), bPrefab ? 8848 : 5974);
		int32 Passed = 0, Nodes = 0, Meshes = 0, Nested = 0, Lights = 0, Historical = 0;
		for (const FString& Path : Paths)
		{
			FREScene Scene;
			TArray<uint8> Bytes;
			FString Error;
			if (!FFileHelper::LoadFileToArray(Bytes, *Path) || !RE2UE::ReadScene(Bytes, Path, Scene, Error, nullptr, true))
			{
				AddError(Path + TEXT(" ") + Error);
				continue;
			}
			++Passed;
			Nodes += Scene.Nodes.Num();
			Historical += Scene.PreservedRecords.Num();
			for (const auto& Node : Scene.Nodes)
			{
				Meshes += Node.Meshes.Num();
				Nested += !Node.NestedScene.IsEmpty();
				Lights += Node.Lights.Num();
			}
		}
		AddInfo(FString::Printf(TEXT("%s: %d/%d readable, %d nodes, %d meshes, %d nested, %d lights, %d historical records"),
		    bPrefab ? TEXT("PFB") : TEXT("SCN"), Passed, Paths.Num(), Nodes, Meshes, Nested, Lights, Historical));
	}
	return true;
}
