#include "Formats/REStrandsReader.h"
#include "Formats/REGroomPhysics.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/SecureHash.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStrandsBoundaryTest, "RE2UE.Groom.Reader.Boundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStrandsBoundaryTest::RunTest(const FString&)
{
	// Two points and one segment in LOD 2. Root table, map, UV and positions start at zero.
	TArray<uint8> Bytes;
	Bytes.SetNumZeroed(188 + 32 + 4 + 4 + 8 + 8);
	const auto Put = [&Bytes](int32 At, uint32 Value) { FMemory::Memcpy(Bytes.GetData() + At, &Value, 4); };
	Put(0, 0x44525453);
	Put(12, 1);
	Put(28, 32);
	Put(44, 4);
	Put(60, 4);
	Put(76, 8);
	Put(100, 8);
	Put(220, 0x30000000);
	FREStrandsData Data;
	FString Error;
	const FString Source = TEXT("test.strands.20");
	if (!TestTrue(TEXT("Valid two-point curve"), ReadREStrands(Bytes, Source, Data, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Two point curve preserved"), Data.CurvePointCounts[0], 2);
	TestFalse(TEXT("Unknown version"), ReadREStrands(Bytes, TEXT("test.strands.34"), Data, Error));
	Put(220, 0x30000001);
	TestFalse(TEXT("Segment crosses tip"), ReadREStrands(Bytes, Source, Data, Error));
	Put(220, 0x30000000);
	Put(224, 2);
	TestFalse(TEXT("Invalid first root"), ReadREStrands(Bytes, Source, Data, Error));
	Put(224, 0);
	Put(188, 0x7fc00000);
	TestFalse(TEXT("Nonfinite position"), ReadREStrands(Bytes, Source, Data, Error));
	Bytes.Pop();
	TestFalse(TEXT("Truncated UV table"), ReadREStrands(Bytes, Source, Data, Error));

	Bytes.Reset();
	Bytes.SetNumZeroed(12 + 20);
	Put(0, 0x44424453);
	Put(8, 20);
	const FString Binding = TEXT("test.sbd.7");
	TestTrue(TEXT("Valid v7 triangle"), ReadREStrandBinding(Bytes, Binding, TEXT(""), Error));
	Put(12, 1);
	TestFalse(TEXT("Unaligned triangle vertex"), ReadREStrandBinding(Bytes, Binding, TEXT(""), Error));
	Put(12, 0);
	Put(24, 0x7fc00000);
	TestFalse(TEXT("Nonfinite binding weight"), ReadREStrandBinding(Bytes, Binding, TEXT(""), Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStrandsActualTest, "RE2UE.Groom.Reader.RetailSources", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStrandsActualTest::RunTest(const FString&)
{
	FString Samples, PragNative;
	if (!FParse::Value(FCommandLine::Get(), TEXT("RE2UEStrandSamples="), Samples) || !FParse::Value(FCommandLine::Get(), TEXT("RE2UEPragmataNative="), PragNative))
	{
		AddWarning(TEXT("Retail source check skipped. Supply -RE2UEStrandSamples and -RE2UEPragmataNative."));
		return true;
	}
	struct FExpected
	{
		int32 LOD, Curves, Points, Singletons, Groups;
	};
	// Independently decoded using REasy 3fe0ad9b; counts below exclude the one-point curves.
	const TMap<FString, FExpected> Expected = {
	    {TEXT("cha000_21_strand.strands.20"), {2, 23115, 290052, 0, 1}},
	    {TEXT("cha005_21_strand.strands.20"), {2, 34356, 405197, 1848, 1}},
	    {TEXT("cha006_21_strand.strands.20"), {2, 40780, 510905, 0, 1}},
	    {TEXT("cha007_21_strand.strands.20"), {2, 47591, 546810, 80, 1}},
	    {TEXT("cha100_21_strand.strands.20"), {2, 21291, 289904, 0, 1}},
	    {TEXT("cha102_21_strand.strands.20"), {2, 42450, 511853, 5, 1}},
	    {TEXT("cha103_21_strand.strands.20"), {2, 21291, 289904, 0, 1}},
	    {TEXT("cha200_21_strand.strands.20"), {2, 38751, 465355, 0, 1}},
	    {TEXT("cha300_21_strand.strands.20"), {2, 25978, 316252, 0, 1}},
	    {TEXT("cha300_22_strand.strands.20"), {2, 9762, 59333, 0, 1}},
	    {TEXT("cha800_21_strand.strands.20"), {2, 38751, 465355, 0, 1}},
	    {TEXT("chj000_21_strand.strands.20"), {0, 18456, 916440, 0, 1}},
	    {TEXT("ch0100_22.strands.31"), {0, 17500, 436975, 0, 30}},
	    {TEXT("ch0103_22.strands.31"), {0, 16691, 997897, 0, 3}},
	    {TEXT("ch0106_22.strands.31"), {0, 16596, 548382, 0, 30}},
	    {TEXT("ch0110_22.strands.31"), {0, 16816, 528900, 0, 30}},
	    {TEXT("ch0900_22_strand.strands.31"), {0, 16816, 503875, 0, 15}},
	    {TEXT("ch0950_22_strand.strands.31"), {0, 16805, 503705, 0, 30}},
	};
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *(Samples / TEXT("RE4/natives/stm")), TEXT("*.strands.20"), true, false);
	IFileManager::Get().FindFilesRecursive(Files, *PragNative, TEXT("*.strands.31"), true, false, false);
	TSet<FString> Tested;
	for (const FString& File : Files)
	{
		const FString Name = FPaths::GetCleanFilename(File);
		const FExpected* Reference = Expected.Find(Name);
		if (!TestNotNull(Name, Reference))
		{
			continue;
		}
		TArray<uint8> Bytes;
		FREStrandsData Data;
		FString Error;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !ReadREStrands(Bytes, File, Data, Error))
		{
			AddError(File + TEXT(" ") + Error);
			continue;
		}
		Tested.Add(Name);
		TestEqual(Name + TEXT(" LOD"), Data.SourceLOD, Reference->LOD);
		TestEqual(Name + TEXT(" curves"), Data.CurvePointCounts.Num(), Reference->Curves);
		TestEqual(Name + TEXT(" points"), Data.Positions.Num(), Reference->Points);
		TestEqual(Name + TEXT(" point-only records"), Data.NumSinglePointCurves, Reference->Singletons);
		TestEqual(Name + TEXT(" groups"), TSet<int32>(Data.CurveGroupIds).Num(), Reference->Groups);
		TestEqual(Name + TEXT(" UVs"), Data.CurveRootUVs.Num(), Reference->Curves);
		TestEqual(Name + TEXT(" widths"), Data.PointWidths.Num(), Reference->Points);
		if (Name == TEXT("ch0100_22.strands.31"))
		{
			TestTrue(TEXT("First root position, meters"), Data.Positions[0].Equals(FVector3f(.020661943f, 1.0024338f, .07222531f), 1.e-6f));
			TestTrue(TEXT("First root source UV"), Data.CurveRootUVs[0].Equals(FVector2f(.58478129f, .62344468f), 1.e-6f));
			TestEqual(TEXT("First point diameter, meters"), Data.PointWidths[0], 14.f / 65535.f);
		}
	}
	TestEqual(TEXT("Every expected source decoded"), Tested.Num(), Expected.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREStrandBindingActualTest, "RE2UE.Groom.Reader.RetailBindings", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREStrandBindingActualTest::RunTest(const FString&)
{
	FString Samples, PragNative;
	if (!FParse::Value(FCommandLine::Get(), TEXT("RE2UEStrandSamples="), Samples) || !FParse::Value(FCommandLine::Get(), TEXT("RE2UEPragmataNative="), PragNative))
	{
		AddWarning(TEXT("Retail binding check skipped. Supply -RE2UEStrandSamples and -RE2UEPragmataNative."));
		return true;
	}

	for (const bool bModern : {false, true})
	{
		const FString Root = bModern ? PragNative : Samples / TEXT("RE4/natives/stm");
		TArray<FString> Files;
		IFileManager::Get().FindFilesRecursive(Files, *Root, bModern ? TEXT("*.sbd.251121870") : TEXT("*.sbd.7"), true, false);
		TestEqual(Root, Files.Num(), bModern ? 6 : 12);
		for (const FString& File : Files)
		{
			FString Mesh;
			if (bModern)
			{
				// Four ch01 variants target ch0100. Both ch09 characters target their own mesh.
				const FString Part = FPaths::GetCleanFilename(File).Left(6);
				const FString Target = Part.StartsWith(TEXT("ch01")) ? TEXT("ch0100") : Part;
				Mesh = FString::Printf(TEXT("character/ch/%s/%s/10/%s_10.mesh"), *Target.Left(4), *Target, *Target);
			}
			TArray<uint8> Bytes;
			FString Error;
			if (!FFileHelper::LoadFileToArray(Bytes, *File) || !ReadREStrandBinding(Bytes, File, Mesh, Error))
			{
				AddError(File + TEXT(" ") + Error);
				continue;
			}
			if (bModern)
			{
				TestFalse(TEXT("Wrong target for modern binding"), ReadREStrandBinding(Bytes, File, TEXT("character/other.mesh"), Error));
			}
			Bytes.Pop();
			TestFalse(TEXT("Truncated triangle weights"), ReadREStrandBinding(Bytes, File, Mesh, Error));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRE9GroomSourceTest, "RE2UE.Groom.RE9.SourceOracle", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRE9GroomSourceTest::RunTest(const FString&)
{
	const FString Oracle = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_RE9_GROOM_ORACLE"));
	if (Oracle.IsEmpty())
	{
		AddInfo(TEXT("Set RE2UE_RE9_GROOM_ORACLE to compare retail sources."));
		return true;
	}
	FString Json;
	TSharedPtr<FJsonObject> Root;
	if (!TestTrue(TEXT("Read oracle"), FFileHelper::LoadFileToString(Json, *Oracle) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root))) return false;
	const FString Source = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_RE9_SOURCE"));
	int32 Hair = 0, Bindings = 0, Presets = 0;
	for (const auto& Pair : Root->Values)
	{
		const FString Path = Source / FString(Pair.Key);
		const auto& Expected = Pair.Value->AsObject();
		TArray<uint8> Bytes;
		FString Error;
		if (!TestTrue(Path, FFileHelper::LoadFileToArray(Bytes, *Path))) return false;
		if (Path.EndsWith(TEXT(".strands.33")))
		{
			FREStrandsData Data;
			if (!ReadREStrands(Bytes, Path, Data, Error)) { AddError(Error); continue; }
			const auto Check = [&](const TCHAR* Field, const auto& Values)
			{
				const FString Hash = FMD5::HashBytes(reinterpret_cast<const uint8*>(Values.GetData()), uint64(Values.Num()) * sizeof(Values[0]));
				TestEqual(Path + TEXT(" ") + Field, Hash.ToLower(), Expected->GetStringField(Field));
			};
			Check(TEXT("positions"), Data.Positions);
			Check(TEXT("widths"), Data.PointWidths);
			Check(TEXT("rootUV"), Data.CurveRootUVs);
			Check(TEXT("counts"), Data.CurvePointCounts);
			Check(TEXT("groupIds"), Data.CurveGroupIds);
			++Hair;
		}
		else if (Path.EndsWith(TEXT(".sbd.250925255")))
		{
			if (!ReadREStrandBinding(Bytes, Path, Expected->GetStringField(TEXT("mesh")), Error)) AddError(Error);
			++Bindings;
		}
		else
		{
			FREGroomPhysics Data;
			if (!RE2UE::ReadGroomPhysicsPreset(Bytes, Path, Data, Error)) { AddError(Error); continue; }
			TestEqual(Path, Data.Radius, float(Expected->GetNumberField(TEXT("radius"))));
			TestEqual(Path, Data.Density, float(Expected->GetNumberField(TEXT("density"))));
			TestEqual(Path, Data.Bend, float(Expected->GetNumberField(TEXT("bend"))));
			TestEqual(Path, Data.Stretch, float(Expected->GetNumberField(TEXT("stretch"))));
			TestEqual(Path, Data.LinearDamping, float(Expected->GetNumberField(TEXT("linearDamping"))));
			TestEqual(Path, Data.AngularDamping, float(Expected->GetNumberField(TEXT("angularDamping"))));
			TestEqual(Path, Data.StaticFriction, float(Expected->GetNumberField(TEXT("staticFriction"))));
			TestEqual(Path, Data.KineticFriction, float(Expected->GetNumberField(TEXT("kineticFriction"))));
			++Presets;
		}
	}
	TestEqual(TEXT("STRANDS"), Hair, 32);
	TestEqual(TEXT("SBD"), Bindings, 26);
	TestEqual(TEXT("GPUS"), Presets, 7);
	return true;
}
