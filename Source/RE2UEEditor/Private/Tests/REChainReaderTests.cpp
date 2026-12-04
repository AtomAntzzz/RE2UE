#include "Formats/REChainReader.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/Base64.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonSerializer.h"

namespace ChainReaderTest
{
template <typename T> void Put(TArray<uint8>& Bytes, int32 At, T Value)
{
	FMemory::Memcpy(Bytes.GetData() + At, &Value, sizeof(Value));
}

TArray<uint8> Fixture(bool bChain2)
{
	TArray<uint8> B;
	B.SetNumZeroed(0x500);
	Put<uint32>(B, 0, bChain2 ? 17 : 55);
	Put<uint32>(B, 4, bChain2 ? 0x326e6863 : 0x6e616863);
	Put<uint64>(B, bChain2 ? 48 : 64, 112);
	Put<uint64>(B, bChain2 ? 24 : 40, 0x180);
	Put<uint8>(B, bChain2 ? 72 : 80, 2);
	Put<uint8>(B, bChain2 ? 73 : 81, 1);
	Put<uint32>(B, 112 + (bChain2 ? 8 : 24), 7);
	Put<float>(B, 112 + (bChain2 ? 20 : 36), -9.8f);
	Put<float>(B, 112 + (bChain2 ? 32 : 56), .125f);
	Put<float>(B, 112 + (bChain2 ? 64 : 88), .25f);
	Put<float>(B, 112 + (bChain2 ? 84 : 124), .75f);
	for (int32 I = 0; I < 2; ++I)
	{
		const int32 G = 0x180 + I * (bChain2 ? 104 : 120);
		Put<uint64>(B, G + (bChain2 ? 0 : 8), 0x300 + I * 96);
		Put<int32>(B, G + (bChain2 ? 8 : 16), 7);
		Put<uint8>(B, G + (bChain2 ? 12 : 20), 1);
		Put<uint32>(B, G + (bChain2 ? 88 : 24), 3125091400u);
		Put<float>(B, 0x300 + I * 96 + 12, 1.f);
		Put<float>(B, 0x300 + I * 96 + 16, .5f);
		Put<float>(B, 0x300 + I * 96 + 32, .02f);
		Put<uint8>(B, 0x300 + I * 96 + 60, 1);
		Put<uint8>(B, 0x300 + I * 96 + 61, 1);
		Put<float>(B, 0x300 + I * 96 + 72, 1.f);
		if (bChain2) Put<uint32>(B, 0x300 + I * 96 + 76, 1234);
	}
	return B;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainBoundaryTest, "RE2UE.Formats.ChainBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainBoundaryTest::RunTest(const FString&)
{
	using namespace ChainReaderTest;
	TestEqual(TEXT("Actual DD2 terminal hash, UTF16 Murmur3 seed ffffffff"), RE2UE::HashChainBoneName(TEXT("chain_02")), 3125091400u);
	TestNotEqual(TEXT("Bone hash preserves case"), RE2UE::HashChainBoneName(TEXT("Chain_02")), 3125091400u);
	for (bool bChain2 : {false, true})
	{
		TArray<uint8> B = Fixture(bChain2);
		FREChainFile File;
		FString Error;
		TestTrue(TEXT("Supported fixture"), RE2UE::ReadChain(B, TEXT("fixture"), File, Error));
		if (!TestEqual(TEXT("Both independent groups"), File.Groups.Num(), 2)) return false;
		TestEqual(TEXT("Source radians"), File.Groups[0].Nodes[0].AngleLimitRad, .5f);
		TestEqual(TEXT("Source meters"), File.Groups[0].Nodes[0].CollisionRadius, .02f);
		TestEqual(TEXT("Settings ID"), File.Settings[0].Id, 7u);
		TestEqual(TEXT("Source gravity axis"), File.Settings[0].Gravity.Y, -9.8f);
		TestEqual(TEXT("Damping layout"), File.Settings[0].Damping, .125f);
		TestEqual(TEXT("Spring layout"), File.Settings[0].SpringForce, .25f);
		TestEqual(TEXT("Friction layout"), File.Settings[0].Friction, .75f);
		TestEqual(TEXT("Joint hash available only in chain2"), File.Groups[0].Nodes[0].JointHash, bChain2 ? 1234u : 0u);
		TSharedPtr<FJsonObject> Metadata;
		TestTrue(TEXT("Source metadata parses"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(File.SourceMetadataJson), Metadata));
		TArray<uint8> Original;
		FBase64::Decode(Metadata->GetStringField(TEXT("sourceBytesBase64")), Original);
		TestTrue(TEXT("Unknown source fields are preserved losslessly"), Original == B);
		if (bChain2)
		{
			auto Invalid = B;
			Put<uint64>(Invalid, 64, Invalid.Num());
			TestFalse(TEXT("Reject out-of-file chain2 LOD path"), RE2UE::ReadChain(Invalid, TEXT("fixture"), File, Error));
			TestTrue(TEXT("LOD path failure publishes no groups"), File.Groups.IsEmpty());
			TestTrue(TEXT("Diagnose LOD path"), Error.Contains(TEXT("LOD path")));
		}
		const int32 Second = 0x180 + (bChain2 ? 104 : 120);
		Put<uint64>(B, Second + (bChain2 ? 0 : 8), MAX_uint64);
		TestTrue(TEXT("Damaged node pointer does not discard independent group"), RE2UE::ReadChain(B, TEXT("bad node pointer"), File, Error));
		TestEqual(TEXT("Only valid group published"), File.Groups.Num(), 1);
		TestEqual(TEXT("Bad group diagnosed"), File.Diagnostics.Num(), 1);
		TestEqual(TEXT("Diagnostic source group index"), File.Diagnostics[0].GroupIndex, 1);
		B = Fixture(bChain2);
		Put<uint32>(B, 0x300 + 32, 0x7fc00000); // NaN cannot enter the physics builder.
		TestTrue(TEXT("Nonfinite node isolated"), RE2UE::ReadChain(B, TEXT("NaN radius"), File, Error));
		TestEqual(TEXT("Sibling survives NaN"), File.Groups.Num(), 1);
		TestEqual(TEXT("Sibling index remains source index"), File.Groups[0].Index, 1);
		B = Fixture(bChain2);
		Put<uint64>(B, bChain2 ? 24 : 40, 0);
		TestFalse(TEXT("Null nonempty root table rejected"), RE2UE::ReadChain(B, TEXT("null groups"), File, Error));
		TestTrue(TEXT("Failed container publishes no groups"), File.Groups.IsEmpty());
		B = Fixture(bChain2);
		Put<uint32>(B, 0, 999);
		TestFalse(TEXT("Unknown version rejected"), RE2UE::ReadChain(B, TEXT("version"), File, Error));
		B = Fixture(bChain2);
		Put<uint32>(B, 4, 0);
		TestFalse(TEXT("Wrong magic rejected"), RE2UE::ReadChain(B, TEXT("magic"), File, Error));
		B.SetNum(40);
		TestFalse(TEXT("Truncated header rejected"), RE2UE::ReadChain(B, TEXT("truncated"), File, Error));
		B = Fixture(bChain2);
		Put<uint8>(B, 0x300 + 60, 255);
		TestTrue(TEXT("Unknown semantic is retained for explicit approximation"), RE2UE::ReadChain(B, TEXT("unknown angle mode"), File, Error));
		TestEqual(TEXT("Semantic limitation does not silently remove group"), File.Groups.Num(), 2);
		TestEqual(TEXT("Unknown semantic diagnosed"), File.Diagnostics.Num(), 1);
		B = Fixture(bChain2);
		Put<float>(B, 0x300 + 12, 0.f);
		TestTrue(TEXT("Zero constrained quaternion isolated"), RE2UE::ReadChain(B, TEXT("zero orientation"), File, Error));
		TestEqual(TEXT("Zero orientation does not reach native constraints"), File.Groups.Num(), 1);
		B = Fixture(bChain2);
		Put<int32>(B, 0x180 + (bChain2 ? 8 : 16), 999);
		TestTrue(TEXT("Missing setting isolated"), RE2UE::ReadChain(B, TEXT("missing setting"), File, Error));
		TestEqual(TEXT("Missing setting preserves sibling"), File.Groups.Num(), 1);
		B = Fixture(bChain2);
		Put<uint64>(B, bChain2 ? 16 : 24, 0x400);
		Put<uint8>(B, bChain2 ? 74 : 82, 2);
		Put<float>(B, 0x400 + 60, -1.f);
		Put<float>(B, 0x450 + 60, .25f);
		Put<uint8>(B, 0x450 + 72, 1);
		TestTrue(TEXT("Invalid collider preserves independent records"), RE2UE::ReadChain(B, TEXT("negative collider"), File, Error));
		TestEqual(TEXT("Independent groups remain"), File.Groups.Num(), 2);
		TestEqual(TEXT("Only valid collider published"), File.Collisions.Num(), 1);
		TestEqual(TEXT("Collider retains source index"), File.Collisions[0].Index, 1);
		TestEqual(TEXT("Collider source radius"), File.Collisions[0].Radius, .25f);
		B.SetNum(0x420);
		TestFalse(TEXT("Truncated top-level collider table fails container"), RE2UE::ReadChain(B, TEXT("truncated table"), File, Error));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChain53BoundaryTest, "RE2UE.Formats.Chain53Boundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChain53BoundaryTest::RunTest(const FString&)
{
	using namespace ChainReaderTest;
	TArray<uint8> Bytes = Fixture(false);
	Put<uint32>(Bytes, 0, 53);
	FREChainFile File;
	FString Error;
	if (!TestTrue(TEXT("CHAIN53 layout"), RE2UE::ReadChain(Bytes, TEXT("chain53"), File, Error)) ||
	    !TestEqual(TEXT("Both 120-byte group records decoded"), File.Groups.Num(), 2)) return false;
	TestEqual(TEXT("Second group's terminal hash"), File.Groups[1].TerminateBoneHash, 3125091400u);
	Bytes.SetNum(111);
	TestFalse(TEXT("Incomplete 112-byte header"), RE2UE::ReadChain(Bytes, TEXT("chain53"), File, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChain21BoundaryTest, "RE2UE.Formats.Chain21Boundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChain21BoundaryTest::RunTest(const FString&)
{
	using namespace ChainReaderTest;
	TArray<uint8> Bytes;
	Bytes.SetNumZeroed(104);
	Put<uint32>(Bytes, 0, 21);
	Put<uint32>(Bytes, 4, 0x6e616863);
	FREChainFile File;
	FString Error;
	TestTrue(TEXT("CHAIN21 metadata-only header is 104 bytes"), RE2UE::ReadChain(Bytes, TEXT("header"), File, Error));
	Bytes.SetNum(103);
	TestFalse(TEXT("Truncated CHAIN21 header"), RE2UE::ReadChain(Bytes, TEXT("header"), File, Error));

	constexpr int32 Settings = 104, Groups = Settings + 128, Nodes = Groups + 48;
	Bytes.SetNumZeroed(Nodes + 2 * 64);
	Put<uint64>(Bytes, 56, Settings);
	Put<uint64>(Bytes, 40, Groups);
	Put<uint8>(Bytes, 72, 1);
	Put<uint8>(Bytes, 73, 1);
	Put<uint64>(Bytes, Groups + 8, Nodes);
	Put<uint8>(Bytes, Groups + 20, 2);
	Put<float>(Bytes, Nodes + 64 + 32, .125f);
	if (!TestTrue(TEXT("Last CHAIN21 node ends at EOF"), RE2UE::ReadChain(Bytes, TEXT("nodes"), File, Error)) ||
	    !TestEqual(TEXT("Valid source group"), File.Groups.Num(), 1) ||
	    !TestEqual(TEXT("Two 64-byte nodes"), File.Groups[0].Nodes.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("Second node radius"), File.Groups[0].Nodes[1].CollisionRadius, .125f);
	TestEqual(TEXT("Settings gravity applies without a per-node multiplier field"), File.Groups[0].Nodes[1].GravityCoefficient, 1.f);
	Bytes.Pop();
	TestTrue(TEXT("Truncated group is isolated"), RE2UE::ReadChain(Bytes, TEXT("short nodes"), File, Error));
	TestEqual(TEXT("Incomplete node table rejected"), File.Groups.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREChainOracleTest, "RE2UE.Formats.ChainSourceOracle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREChainOracleTest::RunTest(const FString&)
{
	// Generated by Saved/Acceptance/chain-2026-11-12/oracle.py using an independent
	// source-format reader. No game files or third-party parser are bundled in the plugin.
	const FString OraclePath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_CHAIN_ORACLE"));
	if (OraclePath.IsEmpty()) { AddInfo(TEXT("Set RE2UE_CHAIN_ORACLE to the independent source oracle JSON for corpus verification.")); return true; }
	FString Json;
	if (!TestTrue(TEXT("Read source oracle"), FFileHelper::LoadFileToString(Json, *OraclePath))) return false;
	TSharedPtr<FJsonObject> Root;
	if (!TestTrue(TEXT("Decode source oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root))) return false;
	FString Game;
	Root->TryGetStringField(TEXT("game"), Game);
	struct FExpectedCounts { int32 Missing, Files, Settings, Groups, Nodes, Collisions, Links; };
	FExpectedCounts Counts{0, 368, 455, 1137, 3689, 54, 119}; // DD2
	if (Game == TEXT("DMC5")) Counts = {25, 199, 515, 1664, 6346, 457, 360};
	if (Game == TEXT("RE4")) Counts = {0, 177, 696, 2139, 6493, 567, 252};
	if (Game == TEXT("RE9")) Counts = {0, 159, 322, 1197, 4516, 135, 196};
	int32 MissingSettings = 0;
	int32 FileCount = 0, GroupCount = 0, NodeCount = 0, SettingCount = 0, CollisionCount = 0, LinkCount = 0;
	for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("files")))
	{
		const TSharedPtr<FJsonObject> Expected = Value->AsObject();
		const FString Path = Expected->GetStringField(TEXT("path"));
		TArray<uint8> Bytes;
		if (!TestTrue(*Path, FFileHelper::LoadFileToArray(Bytes, *Path))) return false;
		FREChainFile File;
		FString Error;
		if (!TestTrue(*Path, RE2UE::ReadChain(Bytes, Path, File, Error))) { AddError(Error); return false; }
		const auto& Settings = Expected->GetArrayField(TEXT("settings"));
		const auto& Groups = Expected->GetArrayField(TEXT("groups"));
		const auto& Collisions = Expected->GetArrayField(TEXT("collisions"));
		const auto& Links = Expected->GetArrayField(TEXT("links"));
		if (!TestEqual(*Path, File.Settings.Num(), Settings.Num()) || !TestEqual(*Path, File.GroupCount, Groups.Num()) ||
		    !TestEqual(*Path, File.Collisions.Num(), Collisions.Num()) || !TestEqual(*Path, File.Links.Num(), Links.Num())) return false;
		auto EqualNumber = [&](double Actual, const TSharedPtr<FJsonObject>& E, const TCHAR* Field)
		{
			return TestTrue(*FString::Printf(TEXT("%s: %s actual %.9g expected %.9g"), *Path, Field, Actual, E->GetNumberField(Field)), FMath::Abs(Actual - E->GetNumberField(Field)) <= 1.e-6);
		};
		for (int32 I = 0; I < Settings.Num(); ++I)
		{
			const auto E = Settings[I]->AsObject();
			const FREChainSettings& S = File.Settings[I];
			EqualNumber(S.Id, E, TEXT("id")); EqualNumber(S.Gravity.X, E, TEXT("gravityX")); EqualNumber(S.Gravity.Y, E, TEXT("gravityY")); EqualNumber(S.Gravity.Z, E, TEXT("gravityZ"));
			EqualNumber(S.Damping, E, TEXT("damping")); EqualNumber(S.SpringForce, E, TEXT("springForce")); EqualNumber(S.Friction, E, TEXT("friction"));
		}
		int32 ValidGroups = 0;
		for (int32 I = 0; I < Groups.Num(); ++I)
		{
			const auto E = Groups[I]->AsObject();
			const int32 SettingId = int32(E->GetNumberField(TEXT("settingID")));
			if (!File.Settings.ContainsByPredicate([&](const FREChainSettings& S) { return SettingId == int64(S.Id); }))
			{
				TestTrue(*Path, File.Diagnostics.ContainsByPredicate([&](const FREChainDiagnostic& D) {
					return D.GroupIndex == I && D.Message.Contains(TEXT("missing or invalid setting"));
				}));
				++MissingSettings;
				continue;
			}
			const auto* Decoded = File.Groups.FindByPredicate([&](const FREChainGroup& G) { return G.Index == I; });
			if (!TestNotNull(*Path, Decoded)) return false;
			++ValidGroups;
			const FREChainGroup& G = *Decoded;
			EqualNumber(G.SettingId, E, TEXT("settingID")); EqualNumber(G.TerminateBoneHash, E, TEXT("terminateNodeNameHash"));
			if (!File.bChain2) TestEqual(*Path, G.TerminateBoneName, E->GetStringField(TEXT("terminateNodeName")));
			const auto& Nodes = E->GetArrayField(TEXT("nodeList"));
			if (!TestEqual(*Path, G.Nodes.Num(), Nodes.Num())) return false;
			for (int32 J = 0; J < Nodes.Num(); ++J)
			{
				const auto N = Nodes[J]->AsObject();
				const FREChainNode& A = G.Nodes[J];
				EqualNumber(A.AngleLimitDirection.X, N, TEXT("angleLimitDirectionX")); EqualNumber(A.AngleLimitDirection.Y, N, TEXT("angleLimitDirectionY"));
				EqualNumber(A.AngleLimitDirection.Z, N, TEXT("angleLimitDirectionZ")); EqualNumber(A.AngleLimitDirection.W, N, TEXT("angleLimitDirectionW"));
				EqualNumber(A.AngleLimitRad, N, TEXT("angleLimitRad")); EqualNumber(A.CollisionRadius, N, TEXT("collisionRadius"));
				EqualNumber(A.GravityCoefficient, N, TEXT("gravityCoef")); EqualNumber(A.ConstraintJointHash, N, TEXT("constraintJntNameHash"));
				EqualNumber(A.AngleMode, N, TEXT("angleMode")); EqualNumber(A.CollisionShape, N, TEXT("collisionShape")); EqualNumber(A.AttrFlags, N, TEXT("attrFlags"));
				if (File.bChain2) EqualNumber(A.JointHash, N, TEXT("jointHash"));
			}
			NodeCount += G.Nodes.Num();
		}
		TestEqual(*Path, File.Groups.Num(), ValidGroups);
		for (int32 I = 0; I < Collisions.Num(); ++I)
		{
			const auto E = Collisions[I]->AsObject(); const FREChainCollision& C = File.Collisions[I];
			EqualNumber(C.JointHash, E, TEXT("jointNameHash")); EqualNumber(C.PairJointHash, E, TEXT("pairJointNameHash")); EqualNumber(C.Shape, E, TEXT("chainCollisionShape"));
			EqualNumber(C.Position.X, E, TEXT("posX")); EqualNumber(C.Position.Y, E, TEXT("posY")); EqualNumber(C.Position.Z, E, TEXT("posZ"));
			EqualNumber(C.PairPosition.X, E, TEXT("pairPosX")); EqualNumber(C.PairPosition.Y, E, TEXT("pairPosY")); EqualNumber(C.PairPosition.Z, E, TEXT("pairPosZ"));
			EqualNumber(C.Radius, E, TEXT("radius")); EqualNumber(C.EndRadius, E, File.Version == 21 ? TEXT("radius") : TEXT("endRadius"));
		}
		for (int32 I = 0; I < Links.Num(); ++I)
		{
			const auto E = Links[I]->AsObject(); const FREChainLink& L = File.Links[I];
			EqualNumber(L.GroupHashA, E, TEXT("terminateNodeNameHashA")); EqualNumber(L.GroupHashB, E, TEXT("terminateNodeNameHashB"));
			EqualNumber(L.NodeCount, E, TEXT("nodeCount")); EqualNumber(L.Mode, E, TEXT("linkMode")); EqualNumber(L.ShrinkLimit, E, TEXT("distanceShrinkLimitCoef")); EqualNumber(L.ExpandLimit, E, TEXT("distanceExpandLimitCoef"));
		}
		++FileCount; GroupCount += Groups.Num(); SettingCount += Settings.Num(); CollisionCount += Collisions.Num(); LinkCount += Links.Num();
	}
	TestEqual(TEXT("No independent oracle failures"), Root->GetArrayField(TEXT("failures")).Num(), 0);
	TestEqual(TEXT("Groups excluded with source setting IDs absent from the settings table"), MissingSettings, Counts.Missing);
	TestEqual(TEXT("Whole source corpus"), FileCount, Counts.Files);
	TestEqual(TEXT("Source settings"), SettingCount, Counts.Settings);
	TestEqual(TEXT("Source groups"), GroupCount, Counts.Groups);
	TestEqual(TEXT("Source nodes"), NodeCount, Counts.Nodes);
	TestEqual(TEXT("Source collisions"), CollisionCount, Counts.Collisions);
	TestEqual(TEXT("Source links"), LinkCount, Counts.Links);
	AddInfo(FString::Printf(TEXT("Compared %d files, %d settings, %d groups, %d nodes, %d collisions, %d links against independent source decoding."), FileCount, SettingCount, GroupCount, NodeCount, CollisionCount, LinkCount));
	return true;
}
