#include "Formats/REChainReader.h"
#include "Formats/RESceneReader.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneChainProfilesTest, "RE2UE.MultiGame.SceneChainOracle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneChainProfilesTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SCENE_CHAIN_ORACLE"));
	FString Text;
	if (!TestTrue(TEXT("Read independent oracle manifest"), FFileHelper::LoadFileToString(Text, *Manifest))) return false;
	TSharedPtr<FJsonObject> Json;
	if (!TestTrue(TEXT("Parse independent oracle manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json))) return false;
	for (const auto& Value : Json->GetArrayField(TEXT("samples")))
	{
		const auto& Sample = Value->AsObject();
		const FString Path = Sample->GetStringField(TEXT("path"));
		TArray<uint8> Bytes;
		if (!TestTrue(*Path, FFileHelper::LoadFileToArray(Bytes, *Path))) continue;
		FString Error;
		if (Sample->GetStringField(TEXT("type")) == TEXT("chain2"))
		{
			FREChainFile Chain;
			if (!TestTrue(*Path, RE2UE::ReadChain(Bytes, Path, Chain, Error))) { AddError(Error); continue; }
			TestEqual(TEXT("Chain version"), double(Chain.Version), Sample->GetNumberField(TEXT("version")));
			const auto& Settings = Sample->GetArrayField(TEXT("settings"));
			TestEqual(TEXT("Independent settings count"), Chain.Settings.Num(), Settings.Num());
			for (int32 I = 0; I < FMath::Min(Chain.Settings.Num(), Settings.Num()); ++I)
			{
				const auto& Expected = Settings[I]->AsObject();
				TestEqual(TEXT("Setting ID"), double(Chain.Settings[I].Id), Expected->GetNumberField(TEXT("id")));
				const auto& Gravity = Expected->GetArrayField(TEXT("gravity"));
				for (int32 Axis = 0; Axis < 3; ++Axis) TestEqual(TEXT("Gravity component"), double(Chain.Settings[I].Gravity[Axis]), Gravity[Axis]->AsNumber());
			}
			const auto& Groups = Sample->GetArrayField(TEXT("groups"));
			TestEqual(*(Path + TEXT(": independent valid group count")), Chain.Groups.Num(), Groups.Num());
			for (int32 I = 0; I < FMath::Min(Chain.Groups.Num(), Groups.Num()); ++I)
			{
				const auto& Expected = Groups[I]->AsObject();
				const auto& Group = Chain.Groups[I];
				TestEqual(TEXT("Group source index"), double(Group.Index), Expected->GetNumberField(TEXT("index")));
				TestEqual(TEXT("Group setting"), double(Group.SettingId), Expected->GetNumberField(TEXT("setting")));
				TestEqual(TEXT("Terminal bone hash"), double(Group.TerminateBoneHash), Expected->GetNumberField(TEXT("hash")));
				const auto& Joints = Expected->GetArrayField(TEXT("joints"));
				TestEqual(TEXT("Independent node count"), Group.Nodes.Num(), Joints.Num());
				for (int32 J = 0; J < FMath::Min(Group.Nodes.Num(), Joints.Num()); ++J) TestEqual(TEXT("Node joint hash"), double(Group.Nodes[J].JointHash), Joints[J]->AsNumber());
			}
			const uint32 UnknownVersion = 0xffffffff;
			FMemory::Memcpy(Bytes.GetData(), &UnknownVersion, sizeof(UnknownVersion));
			TestFalse(TEXT("Unknown chain version rejected"), RE2UE::ReadChain(Bytes, Path, Chain, Error));
		}
		else
		{
			FREScene Scene;
			if (!TestTrue(*Path, RE2UE::ReadScene(Bytes, Path, Scene, Error))) { AddError(Error); continue; }
			TestEqual(*(Path + TEXT(": independent node count")), double(Scene.Nodes.Num()), Sample->GetNumberField(TEXT("nodes")));
			int32 Meshes = 0, Lights = 0;
			for (const auto& Node : Scene.Nodes) { Meshes += Node.Meshes.Num(); Lights += Node.Lights.Num(); }
			TestEqual(*(Path + TEXT(": independent mesh count")), double(Meshes), Sample->GetNumberField(TEXT("meshes")));
			TestEqual(*(Path + TEXT(": independent light count")), double(Lights), Sample->GetNumberField(TEXT("lights")));
			uint64 Base, RelativeInfo;
			FMemory::Memcpy(&Base, Bytes.GetData() + 56, sizeof(Base));
			FMemory::Memcpy(&RelativeInfo, Bytes.GetData() + Base + 24, sizeof(RelativeInfo));
			uint32 OwnerInstance;
			FMemory::Memcpy(&OwnerInstance, Bytes.GetData() + Base + 48, sizeof(OwnerInstance));
			const uint32 UnknownCRC = 0xffffffff;
			FString SpeedTreePath;
			if (Sample->TryGetStringField(TEXT("stmesh"), SpeedTreePath))
			{
				int32 Matches = 0;
				for (const auto& Node : Scene.Nodes) for (const auto& Mesh : Node.Meshes)
					if (Mesh.Mesh == SpeedTreePath)
					{
						++Matches;
						TestEqual(TEXT("SpeedTree exact source MDF"), Mesh.Material, Sample->GetStringField(TEXT("stmesh_mdf")));
					}
				TestEqual(TEXT("Exact SpeedTree component supplies one static mesh"), Matches, 1);
				TestTrue(TEXT("Unimplemented SpeedTree behavior remains diagnosed"), Scene.Diagnostics.ContainsByPredicate([](const FString& D) { return D.Contains(TEXT("SpeedTree")); }));
				const uint64 At = Base + RelativeInfo + uint64(Sample->GetNumberField(TEXT("stmesh_instance"))) * 8 + 4;
				uint32 OriginalCRC;
				FMemory::Memcpy(&OriginalCRC, Bytes.GetData() + At, sizeof(OriginalCRC));
				FMemory::Memcpy(Bytes.GetData() + At, &UnknownCRC, sizeof(UnknownCRC));
				TestFalse(TEXT("Unknown SpeedTree CRC rejected before interpreting fields"), RE2UE::ReadScene(Bytes, Path, Scene, Error));
				FMemory::Memcpy(Bytes.GetData() + At, &OriginalCRC, sizeof(OriginalCRC));
			}
			FMemory::Memcpy(Bytes.GetData() + Base + RelativeInfo + OwnerInstance * 8 + 4, &UnknownCRC, sizeof(UnknownCRC));
			TestFalse(TEXT("Unknown scene CRC rejected"), RE2UE::ReadScene(Bytes, Path, Scene, Error));
		}
	}
	return !HasAnyErrors();
}
