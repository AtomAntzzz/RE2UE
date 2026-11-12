#include "Misc/AutomationTest.h"
#include "Formats/REDependencyReader.h"

namespace
{
	template <typename T> void PutDependencyValue(TArray<uint8>& Bytes, int32 Offset, T Value)
	{
		FMemory::Memcpy(Bytes.GetData() + Offset, &Value, sizeof(T));
	}

	TArray<uint8> MaterialMetadata(uint32 Magic, uint32 Version)
	{
		const bool bCurrent = Version == 251205828;
		TArray<uint8> Bytes;
		Bytes.AddZeroed(256);
		PutDependencyValue<uint32>(Bytes, 0, Magic);
		PutDependencyValue<uint32>(Bytes, 4, Version);
		PutDependencyValue<uint32>(Bytes, 20, 3);
		PutDependencyValue<uint64>(Bytes, bCurrent ? 128 : 112, 192);
		PutDependencyValue<uint64>(Bytes, bCurrent ? 152 : 136, 200);
		if (Magic == 0x594c504d)
		{
			PutDependencyValue<uint64>(Bytes, 120, 176);
			PutDependencyValue<uint32>(Bytes, 176, 1);
		}
		else
		{
			PutDependencyValue<uint64>(Bytes, bCurrent ? 48 : 32, 176);
			Bytes[177] = 2;
		}
		// No geometry exists. Material remapping must exclude the bone name.
		PutDependencyValue<uint16>(Bytes, 192, 2);
		PutDependencyValue<uint16>(Bytes, 194, 0);
		PutDependencyValue<uint64>(Bytes, 200, 224);
		PutDependencyValue<uint64>(Bytes, 208, 230);
		PutDependencyValue<uint64>(Bytes, 216, 235);
		FMemory::Memcpy(Bytes.GetData() + 224, "stone\0bone\0cloth\0", 17);
		PutDependencyValue<uint32>(Bytes, 8, Bytes.Num());
		return Bytes;
	}

	TArray<uint8> ResourceMetadata(bool bScene)
	{
		TArray<uint8> Bytes;
		Bytes.AddZeroed(96);
		PutDependencyValue<uint32>(Bytes, 0, bScene ? 0x004e4353 : 0x00424650);
		PutDependencyValue<uint32>(Bytes, 8, 4);
		PutDependencyValue<uint64>(Bytes, 32, 64);
		const TCHAR* Paths[] = {TEXT("environment/prop.mesh"), TEXT("materials/prop.mdf2"), TEXT("textures/色.tex"), TEXT("prefabs/child.pfb")};
		for (int32 I = 0; I < UE_ARRAY_COUNT(Paths); ++I)
		{
			PutDependencyValue<uint64>(Bytes, 64 + I * 8, Bytes.Num());
			for (const TCHAR* C = Paths[I]; *C; ++C)
			{
				const uint16 Value = uint16(*C);
				Bytes.Append(reinterpret_cast<const uint8*>(&Value), 2);
			}
			Bytes.AddZeroed(2);
		}
		PutDependencyValue<uint64>(Bytes, bScene ? 56 : 48, Bytes.Num());
		Bytes.AddZeroed(16); // RSZ is outside the resource string region.
		return Bytes;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDependencyMaterialNamesTest, "RE2UE.Formats.DependencyMaterialNames", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDependencyMaterialNamesTest::RunTest(const FString&)
{
	const uint32 Magics[] = {0x4853454d, 0x4853454d, 0x594c504d};
	const uint32 Versions[] = {230517984, 251205828, 251205828};
	for (int32 I = 0; I < UE_ARRAY_COUNT(Magics); ++I)
	{
		TArray<uint8> Bytes = MaterialMetadata(Magics[I], Versions[I]);
		TArray<FString> Names;
		FString Error;
		if (TestTrue(TEXT("Read names without geometry or streaming companion"), RE2UE::ReadMeshMaterialNames(Bytes, TEXT("fixture.mesh"), Names, Error)))
		{
			TestEqual(TEXT("All material slots returned"), Names.Num(), 2);
			TestTrue(TEXT("Name remapping preserves material order and excludes bone"), Names == TArray<FString>{TEXT("cloth"), TEXT("stone")});
			TestTrue(TEXT("Successful read clears error"), Error.IsEmpty());
		}
		Names = {TEXT("previous")};
		PutDependencyValue<uint16>(Bytes, 194, 3);
		TestFalse(TEXT("Invalid material index rejected"), RE2UE::ReadMeshMaterialNames(Bytes, TEXT("broken.mesh"), Names, Error));
		TestTrue(TEXT("Failure identifies source and name index"), Error.Contains(TEXT("broken.mesh")) && Error.Contains(TEXT("name index")));
		TestTrue(TEXT("Failed read preserves caller output"), Names == TArray<FString>{TEXT("previous")});
		Bytes = MaterialMetadata(Magics[I], Versions[I]);
		PutDependencyValue<uint64>(Bytes, 216, MAX_uint64);
		TestFalse(TEXT("Out of bounds string pointer rejected"), RE2UE::ReadMeshMaterialNames(Bytes, TEXT("broken.mesh"), Names, Error));
		Bytes.SetNum(16);
		TestFalse(TEXT("Truncated header rejected"), RE2UE::ReadMeshMaterialNames(Bytes, TEXT("broken.mesh"), Names, Error));
	}
	TArray<uint8> Bytes = MaterialMetadata(0x594c504d, 251205828);
	PutDependencyValue<uint32>(Bytes, 176, 4);
	TArray<FString> Names;
	FString Error;
	TestFalse(TEXT("MPLY bone count cannot exceed total names"), RE2UE::ReadMeshMaterialNames(Bytes, TEXT("broken.mesh"), Names, Error));
	Bytes = MaterialMetadata(0x4853454d, 251205828);
	PutDependencyValue<uint32>(Bytes, 4, 123);
	TestFalse(TEXT("Unknown layout rejected"), RE2UE::ReadMeshMaterialNames(Bytes, TEXT("broken.mesh"), Names, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDependencyResourcesTest, "RE2UE.Formats.DependencyResources", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDependencyResourcesTest::RunTest(const FString&)
{
	for (bool bScene : {false, true})
	{
		TArray<uint8> Bytes = ResourceMetadata(bScene);
		TArray<FString> References;
		FString Error;
		if (TestTrue(TEXT("Read resource metadata"), RE2UE::ReadResourceReferences(Bytes, TEXT("fixture"), References, Error)))
		{
			TestTrue(TEXT("All resource types and UTF16 paths preserved"),
			    References == TArray<FString>{TEXT("environment/prop.mesh"), TEXT("materials/prop.mdf2"), TEXT("textures/色.tex"), TEXT("prefabs/child.pfb")});
		}
		References = {TEXT("previous")};
		PutDependencyValue<uint64>(Bytes, 64, Bytes.Num() - 16);
		TestFalse(TEXT("Resource pointer cannot enter RSZ"), RE2UE::ReadResourceReferences(Bytes, TEXT("broken.resource"), References, Error));
		TestTrue(TEXT("Resource error identifies source and path"), Error.Contains(TEXT("broken.resource")) && Error.Contains(TEXT("resource path")));
		TestTrue(TEXT("Resource failure preserves caller output"), References == TArray<FString>{TEXT("previous")});
		Bytes = ResourceMetadata(bScene);
		PutDependencyValue<uint64>(Bytes, 32, MAX_uint64);
		TestFalse(TEXT("Overflowing table rejected"), RE2UE::ReadResourceReferences(Bytes, TEXT("broken.resource"), References, Error));
		Bytes = ResourceMetadata(bScene);
		PutDependencyValue<uint64>(Bytes, 64, 97);
		TestFalse(TEXT("Unaligned UTF16 rejected"), RE2UE::ReadResourceReferences(Bytes, TEXT("broken.resource"), References, Error));
		Bytes = ResourceMetadata(bScene);
		Bytes[Bytes.Num() - 18] = 1;
		TestFalse(TEXT("String must terminate before RSZ"), RE2UE::ReadResourceReferences(Bytes, TEXT("broken.resource"), References, Error));
		Bytes = ResourceMetadata(bScene);
		PutDependencyValue<uint32>(Bytes, 8, 0);
		PutDependencyValue<uint64>(Bytes, 32, 0);
		TestTrue(TEXT("Empty resource table supported"), RE2UE::ReadResourceReferences(Bytes, TEXT("empty.resource"), References, Error));
		TestEqual(TEXT("Empty resources replace earlier output"), References.Num(), 0);
	}
	return true;
}
