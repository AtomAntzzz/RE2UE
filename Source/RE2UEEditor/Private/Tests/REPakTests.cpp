#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Formats/REPakReader.h"
#include "REPakFixtures.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Windows/WindowsHWrapper.h"

namespace
{
	const FString FixtureResource = TEXT("natives/stm/test/fixture.bin");

	bool SaveFixture(const FString& Path, TConstArrayView<uint8> Bytes)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
		return FFileHelper::SaveArrayToFile(Bytes, *Path);
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakDecodeTest, "RE2UE.Pak.DecodeAndHash", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakDecodeTest::RunTest(const FString&)
{
	TestEqual(TEXT("Independent UTF16 Murmur3 hash"), FREPakArchive::HashPath(FixtureResource), REPakFixtures::PathHash);
	TestEqual(TEXT("Slash and ASCII case normalization"), FREPakArchive::HashPath(TEXT("NATIVES\\STM\\Test\\Fixture.BIN")), REPakFixtures::PathHash);
	const TConstArrayView<uint8> Fixtures[] = {REPakFixtures::RawV2, REPakFixtures::RawV4, REPakFixtures::DeflateV4, REPakFixtures::EncryptedZstdV4, REPakFixtures::ChunkedV4};
	const TCHAR* Names[] = {TEXT("RawV2"), TEXT("RawV4"), TEXT("DeflateV4"), TEXT("EncryptedZstdV4"), TEXT("ChunkedV4")};
	const FString Path = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PakDecode.pak");
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Fixtures); ++Index)
	{
		if (!TestTrue(TEXT("Save independent PAK fixture"), SaveFixture(Path, Fixtures[Index])))
		{
			return false;
		}
		FREPakArchive Archive;
		FString Error;
		if (!TestTrue(FString(TEXT("Open fixture: ")) + Names[Index], Archive.Open(Path, Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("Single directory entry"), Archive.GetEntries().Num(), 1);
		TArray<uint8> Data;
		if (!TestTrue(FString(TEXT("Decode fixture: ")) + Names[Index], Archive.Read(FixtureResource, Data, Error)))
		{
			AddError(Error);
			return false;
		}
		TestTrue(FString(TEXT("Decoded bytes match independent input: ")) + Names[Index], Data == TArray<uint8>(MakeArrayView(REPakFixtures::Expected)));
		TestFalse(TEXT("Unknown resource returns failure"), Archive.Read(TEXT("missing.bin"), Data, Error));
		TestTrue(TEXT("Failed read does not retain previous payload"), Data.IsEmpty());
	}
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakDD2LayoutTest, "RE2UE.Pak.DD2ExtraTable", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakDD2LayoutTest::RunTest(const FString&)
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PakDD2.pak");
	for (uint32 ExtraCount : {0u, 1u})
	{
		// DD2 0x68 places count/reserved + 16-byte records before the existing RSA key.
		TArray<uint8> Bytes(MakeArrayView(REPakFixtures::ChunkedV4));
		const int32 ExtraSize = 8 + int32(ExtraCount) * 16;
		Bytes[6] = 0x68;
		Bytes.InsertZeroed(64, ExtraSize);
		FMemory::Memcpy(Bytes.GetData() + 64, &ExtraCount, sizeof(ExtraCount));
		for (int32 Index = 0; Index < 2; ++Index)
		{
			uint64 PackedChunk;
			uint8* Chunk = Bytes.GetData() + 200 + ExtraSize + Index * 8;
			FMemory::Memcpy(&PackedChunk, Chunk, sizeof(PackedChunk));
			PackedChunk += ExtraSize;
			FMemory::Memcpy(Chunk, &PackedChunk, sizeof(PackedChunk));
		}
		TestTrue(TEXT("Save DD2 extra-table fixture"), SaveFixture(Path, Bytes));
		FREPakArchive Archive;
		FString Error;
		if (!TestTrue(TEXT("Open DD2 extra table before RSA key"), Archive.Open(Path, Error)))
		{
			AddError(Error);
			IFileManager::Get().Delete(*Path);
			return false;
		}
		TArray<uint8> Data;
		TestTrue(TEXT("Read DD2 chunked resource"), Archive.Read(FixtureResource, Data, Error));
		TestTrue(TEXT("DD2 table shift preserves decompressed bytes"), Data == TArray<uint8>(MakeArrayView(REPakFixtures::Expected)));
		FMemory::Memset(Bytes.GetData() + 64, 0xff, 4);
		TestTrue(TEXT("Save truncated extra table"), SaveFixture(Path, Bytes));
		TestFalse(TEXT("Reject extra table outside archive"), Archive.Open(Path, Error));
		TestTrue(TEXT("Invalid table clears entries"), Archive.GetEntries().IsEmpty());
	}
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakBoundaryTest, "RE2UE.Pak.InputBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakBoundaryTest::RunTest(const FString&)
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PakBoundary.pak");
	FREPakArchive Archive;
	FString Error;
	TArray<uint8> Data;
	for (int32 Case = 0; Case < 7; ++Case)
	{
		TArray<uint8> Bytes(MakeArrayView(REPakFixtures::RawV4));
		switch (Case)
		{
		case 0:
			Bytes.SetNum(15);
			break;
		case 1:
			Bytes[0] = 0;
			break;
		case 2:
			Bytes[6] = 0x68;
			break;
		case 3:
			Bytes[8] = 2;
			break; // Directory claims another entry but has only payload bytes.
		case 4:
			FMemory::Memset(Bytes.GetData() + 24, 0xff, 8);
			break;
		case 5:
			FMemory::Memzero(Bytes.GetData() + 16, 4);
			break;
		case 6:
			Bytes.SetNum(Bytes.Num() - 1);
			break;
		}
		TestTrue(TEXT("Save malformed fixture"), SaveFixture(Path, Bytes));
		TestFalse(*FString::Printf(TEXT("Reject malformed directory %d"), Case), Archive.Open(Path, Error));
		TestFalse(TEXT("Failure reports a reason"), Error.IsEmpty());
		TestTrue(TEXT("Failed open leaves no entries"), Archive.GetEntries().IsEmpty());
	}
	for (int32 Case = 0; Case < 4; ++Case)
	{
		TArray<uint8> Bytes(Case == 0 ? TConstArrayView<uint8>(REPakFixtures::DeflateV4) : TConstArrayView<uint8>(REPakFixtures::RawV4));
		if (Case == 0)
		{
			FMemory::Memzero(Bytes.GetData() + 64, Bytes.Num() - 64);
		}
		else if (Case == 1)
		{
			Bytes[48] = 2; // Raw payload falsely tagged as Zstd.
		}
		else if (Case == 2)
		{
			Bytes[50] = 1; // Resource encryption is explicitly unsupported.
		}
		else
		{
			Bytes[40] += 1; // Decompressed size disagrees with stored bytes.
		}
		TestTrue(TEXT("Save invalid payload"), SaveFixture(Path, Bytes));
		TestTrue(TEXT("Directory remains parseable"), Archive.Open(Path, Error));
		TestFalse(TEXT("Bad codec/encryption/size fails read"), Archive.Read(FixtureResource, Data, Error));
		TestTrue(TEXT("Bad payload returns no bytes"), Data.IsEmpty());
	}
	TArray<uint8> BadChunks(MakeArrayView(REPakFixtures::ChunkedV4));
	// The plain chunk header follows encrypted TOC + RSA key; this count exceeds the file boundary.
	FMemory::Memset(BadChunks.GetData() + 196, 0xff, 4);
	TestTrue(TEXT("Save truncated chunk table"), SaveFixture(Path, BadChunks));
	TestFalse(TEXT("Reject invalid chunk count before allocation"), Archive.Open(Path, Error));
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakExtractionTest, "RE2UE.Pak.PrioritySelectionAndExtraction", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakExtractionTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PakWorkflow") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Base = Root / TEXT("re_chunk_000.pak");
	const FString Patch2 = Root / TEXT("re_chunk_000.pak.patch_2.pak");
	const FString Patch10 = Root / TEXT("re_chunk_000.pak.patch_10.pak");
	TestTrue(TEXT("Save base"), SaveFixture(Base, REPakFixtures::RawV2));
	TestTrue(TEXT("Save patch 2"), SaveFixture(Patch2, REPakFixtures::RawV4));
	TArray<uint8> Patched(MakeArrayView(REPakFixtures::RawV4));
	Patched.Last() = 0xab;
	TestTrue(TEXT("Save patch 10"), SaveFixture(Patch10, Patched));
	TArray<FString> Paths;
	FString Error;
	FREPakSet Set;
	if (!TestTrue(TEXT("Discover package priority"), FREPakSet::ScanDirectory(Root, Paths, Error)) || !TestTrue(TEXT("Open package set"), Set.Open(Paths, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("Numeric patch 10 overrides patch 2"), Paths.Last(), Patch10);
	TArray<uint8> Data;
	TestTrue(TEXT("Read patched resource"), Set.Read(FixtureResource, Data, Error));
	TestEqual(TEXT("Latest patch supplies bytes"), Data.Last(), uint8(0xab));
	FREPakExtractPlan Plan;
	TestTrue(TEXT("Plan selection"), Set.MakePlan({FixtureResource, FixtureResource.ToUpper(), TEXT("natives/stm/missing.bin")}, Plan, Error));
	TestEqual(TEXT("Deduplicate case-equivalent selection"), Plan.Items.Num(), 1);
	TestEqual(TEXT("Missing names are reported"), Plan.MissingPaths.Num(), 1);
	TestEqual(TEXT("Plan byte size"), Plan.TotalBytes, uint64(UE_ARRAY_COUNT(REPakFixtures::Expected)));
	const FString Output = Root / TEXT("Extracted");
	const FString Destination = Output / FixtureResource;
	FREPakWorkState State;
	TestTrue(TEXT("Extract selected resource"), FREPakSet::Extract(Plan, Output, State, Error));
	TestEqual(TEXT("Progress records completion"), State.CompletedFiles.load(), 1);
	TArray<uint8> Written;
	TestTrue(TEXT("Read extracted output"), FFileHelper::LoadFileToArray(Written, *Destination));
	TestTrue(TEXT("Output equals latest patch"), Written == Data);
	const uint8 Sentinel[] = {0x42};
	TestTrue(TEXT("Create existing user file"), SaveFixture(Destination, Sentinel));
	TestTrue(TEXT("Default extraction skips existing file"), FREPakSet::Extract(Plan, Output, State, Error));
	TestEqual(TEXT("Skip is counted"), State.SkippedFiles.load(), 1);
	TestEqual(TEXT("Skipped file is not counted as written"), State.CompletedFiles.load(), 0);
	FFileHelper::LoadFileToArray(Written, *Destination);
	TestTrue(TEXT("Existing content preserved"), Written == TArray<uint8>(MakeArrayView(Sentinel)));
	TestTrue(TEXT("Explicit overwrite replaces existing file"), FREPakSet::Extract(Plan, Output, State, Error, true));
	FFileHelper::LoadFileToArray(Written, *Destination);
	TestTrue(TEXT("Overwritten content matches PAK"), Written == Data);
	TestTrue(TEXT("Restore existing user content"), SaveFixture(Destination, Sentinel));
	HANDLE Locked = CreateFileW(*Destination, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
	if (TestTrue(TEXT("Hold destination without delete sharing"), Locked != INVALID_HANDLE_VALUE))
	{
		TestFalse(TEXT("Locked destination fails atomic overwrite"), FREPakSet::Extract(Plan, Output, State, Error, true));
		CloseHandle(Locked);
		FFileHelper::LoadFileToArray(Written, *Destination);
		TestTrue(TEXT("Failed overwrite retains existing bytes"), Written == TArray<uint8>(MakeArrayView(Sentinel)));
		TestTrue(TEXT("Replacement failure contains Windows error"), Error.Contains(TEXT("Windows error")));
	}
	State.bCancel = true;
	TestFalse(TEXT("Cancelled extraction fails"), FREPakSet::Extract(Plan, Root / TEXT("Cancelled"), State, Error));
	TestFalse(TEXT("Cancellation publishes no output"), IFileManager::Get().DirectoryExists(*(Root / TEXT("Cancelled"))));
	State.bCancel = false;
	const FString UnsafePaths[] = {
	    TEXT("../escape.bin"), TEXT("/absolute.bin"), TEXT("C:/escape.bin"), TEXT("natives/../escape.bin"), TEXT("natives/file:stream"), TEXT("natives/NUL.bin"), TEXT("natives/trailing. ")};
	for (const FString& Unsafe : UnsafePaths)
	{
		FREPakExtractPlan Rejected;
		TestFalse(TEXT("Reject unsafe selected path: ") + Unsafe, Set.MakePlan({Unsafe}, Rejected, Error));
		TestTrue(TEXT("Rejected plan stays empty"), Rejected.Items.IsEmpty());
	}
	Plan.Items[0].ResourcePath = TEXT("../escape.bin");
	TestFalse(TEXT("Extraction validates externally supplied plan path"), FREPakSet::Extract(Plan, Output, State, Error));
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakRealArchiveTest, "RE2UE.Pak.RealArchives", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakRealArchiveTest::RunTest(const FString&)
{
	const FString ReferenceRoot = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_PAK_REFERENCE_DIR"));
	if (ReferenceRoot.IsEmpty())
	{
		AddInfo(TEXT("Real PAK checks not configured; set RE2UE_TEST_PAK_REFERENCE_DIR to the independent reference directory."));
		return true;
	}
	TArray<FString> Names;
	IFileManager::Get().FindFiles(Names, *(ReferenceRoot / TEXT("*.json")), true, false);
	if (!TestFalse(TEXT("Independent reference descriptors exist"), Names.IsEmpty()))
	{
		return false;
	}
	for (const FString& Name : Names)
	{
		FString Text;
		TSharedPtr<FJsonObject> Reference;
		if (!TestTrue(TEXT("Read reference descriptor"), FFileHelper::LoadFileToString(Text, *(ReferenceRoot / Name))) ||
		    !TestTrue(TEXT("Parse reference descriptor"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Reference)))
		{
			return false;
		}
		FREPakArchive Archive;
		FString Error;
		if (!TestTrue(TEXT("Open real PAK: ") + Name, Archive.Open(Reference->GetStringField(TEXT("pak")), Error)))
		{
			AddError(Error);
			return false;
		}
		TestEqual(TEXT("Real entry count"), Archive.GetEntries().Num(), int32(Reference->GetNumberField(TEXT("entry_count"))));
		TArray<uint8> Actual, Expected;
		if (!TestTrue(TEXT("Read real resource: ") + Name, Archive.Read(Reference->GetStringField(TEXT("resource")), Actual, Error)) ||
		    !TestTrue(TEXT("Load independent decompressed reference"), FFileHelper::LoadFileToArray(Expected, *(ReferenceRoot / FPaths::GetBaseFilename(Name) + TEXT(".bin")))))
		{
			AddError(Error);
			return false;
		}
		TestTrue(TEXT("Every decompressed byte matches independent decoder: ") + Name, Actual == Expected);
	}
	return true;
}
