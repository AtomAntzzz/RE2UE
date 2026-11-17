#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformFileManager.h"
#include "Formats/REPakReader.h"
#include "REPakFixtures.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Windows/WindowsHWrapper.h"

THIRD_PARTY_INCLUDES_START
#include <zlib.h>
THIRD_PARTY_INCLUDES_END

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
		if (Case < 3)
		{
			TestFalse(*FString::Printf(TEXT("Reject unreadable directory %d"), Case), Archive.Open(Path, Error));
			TestFalse(TEXT("Archive failure reports a reason"), Error.IsEmpty());
			TestTrue(TEXT("Failed open leaves no entries"), Archive.GetEntries().IsEmpty());
		}
		else
		{
			TestTrue(TEXT("Bad entry does not discard readable directory"), Archive.Open(Path, Error));
			TestFalse(TEXT("Bad entry produces a diagnostic"), Archive.GetIssues().IsEmpty());
			TestFalse(TEXT("Bad entry cannot publish data"), Archive.Read(FixtureResource, Data, Error));
		}
	}
	for (int32 Case = 0; Case < 4; ++Case)
	{
		TArray<uint8> Bytes(Case == 0 || Case == 3 ? TConstArrayView<uint8>(REPakFixtures::DeflateV4) : TConstArrayView<uint8>(REPakFixtures::RawV4));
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
			Bytes[50] = 1; // Cipher flag without a valid encrypted payload.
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
		TestTrue(TEXT("Locked destination is an individual failure"), FREPakSet::Extract(Plan, Output, State, Error, true));
		TestEqual(TEXT("Locked file failure is counted"), State.FailedFiles.load(), 1);
		CloseHandle(Locked);
		FFileHelper::LoadFileToArray(Written, *Destination);
		TestTrue(TEXT("Failed overwrite retains existing bytes"), Written == TArray<uint8>(MakeArrayView(Sentinel)));
		TestTrue(TEXT("Replacement failure contains Windows error"), State.Issues.ContainsByPredicate([](const FREPakIssue& Issue) { return Issue.Message.Contains(TEXT("Windows error")); }));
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
		TestTrue(TEXT("Record unsafe selected path: ") + Unsafe, Set.MakePlan({Unsafe}, Rejected, Error));
		TestEqual(TEXT("Unsafe selected path reported"), Rejected.Issues.Num(), 1);
		TestTrue(TEXT("Rejected plan stays empty"), Rejected.Items.IsEmpty());
	}
	Plan.Items[0].ResourcePath = TEXT("../escape.bin");
	TestTrue(TEXT("Extraction completes with invalid externally supplied path"), FREPakSet::Extract(Plan, Output, State, Error));
	TestEqual(TEXT("Unsafe extraction path is counted as failure"), State.FailedFiles.load(), 1);
	TestFalse(TEXT("Unsafe path never writes outside output root"), IFileManager::Get().FileExists(*(Root / TEXT("escape.bin"))));
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakRawStorageTest, "RE2UE.Pak.RawStorageSize", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakRawStorageTest::RunTest(const FString&)
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PakRawStorage.pak");
	// Actual Wilds raw sub-package records have compressedSize both above and below
	// decompressedSize. The stored compressedSize describes the delivered resource.
	for (uint64 StoredMetadata : {uint64(1), uint64(UE_ARRAY_COUNT(REPakFixtures::Expected) + 8)})
	{
		TArray<uint8> Bytes(MakeArrayView(REPakFixtures::RawV4));
		FMemory::Memcpy(Bytes.GetData() + 40, &StoredMetadata, sizeof(StoredMetadata));
		TestTrue(TEXT("Save raw size metadata fixture"), SaveFixture(Path, Bytes));
		FREPakArchive Archive;
		FString Error;
		TArray<uint8> Actual;
		TestTrue(TEXT("Open raw record using stored length"), Archive.Open(Path, Error));
		TestTrue(TEXT("Read raw bytes despite unrelated decompressed metadata"), Archive.Read(FixtureResource, Actual, Error));
		TestEqual(TEXT("Normalized preview size matches stored resource"), Archive.Find(FixtureResource)->UncompressedSize, uint64(UE_ARRAY_COUNT(REPakFixtures::Expected)));
		TestTrue(TEXT("Raw storage matches declared resource bytes"), Actual == TArray<uint8>(MakeArrayView(REPakFixtures::Expected)));
	}
	IFileManager::Get().Delete(*Path);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakResourceCipherTest, "RE2UE.Pak.ResourceCipher", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakResourceCipherTest::RunTest(const FString&)
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/ResourceCipher.pak");
	for (uint8 Encryption = 1; Encryption <= 5; ++Encryption)
	{
		TArray<uint8> Bytes(MakeArrayView(REPakFixtures::ResourceEncryptedDeflateV4));
		Bytes[50] = Encryption;
		TestTrue(TEXT("Save encrypted payload"), SaveFixture(Path, Bytes));
		FREPakArchive Archive;
		FString Error;
		TestTrue(TEXT("Open encrypted resource directory"), Archive.Open(Path, Error));
		TArray<uint8> Decoded;
		TestTrue(TEXT("Decrypt resource before raw Deflate"), Archive.Read(FixtureResource, Decoded, Error));
		TestTrue(TEXT("Resource cipher preserves every output byte"), Decoded == TArray<uint8>(MakeArrayView(REPakFixtures::Expected)));
	}
	for (int32 Case = 0; Case < 3; ++Case)
	{
		TArray<uint8> Bytes(MakeArrayView(REPakFixtures::ResourceEncryptedDeflateV4));
		if (Case == 0)
		{
			FMemory::Memzero(Bytes.GetData() + 72, 64); // Zero divisor.
		}
		if (Case == 1)
		{
			FMemory::Memzero(Bytes.GetData() + 64, 8); // Length disagrees with block count.
		}
		if (Case == 2)
		{
			Bytes[50] = 6; // No reference decoder for this cipher.
		}
		TestTrue(TEXT("Save malformed cipher payload"), SaveFixture(Path, Bytes));
		FREPakArchive Archive;
		FString Error;
		TestTrue(TEXT("Malformed cipher leaves directory usable"), Archive.Open(Path, Error));
		TArray<uint8> Decoded;
		TestFalse(TEXT("Malformed or unknown cipher fails only this read"), Archive.Read(FixtureResource, Decoded, Error));
		TestTrue(TEXT("Bad cipher publishes no bytes"), Decoded.IsEmpty());
		TestFalse(TEXT("Cipher failure reports reason"), Error.IsEmpty());
	}
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakContinueTest, "RE2UE.Pak.ContinueAfterFileErrors", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakContinueTest::RunTest(const FString&)
{
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PakContinue") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Valid = Root / TEXT("valid.pak");
	const FString Broken = Root / TEXT("broken.pak");
	TestTrue(TEXT("Save valid PAK"), SaveFixture(Valid, REPakFixtures::RawV4));
	const uint8 Truncated[] = {0x4b};
	TestTrue(TEXT("Save unreadable PAK"), SaveFixture(Broken, Truncated));
	FREPakSet Set;
	FString Error;
	TestTrue(TEXT("Bad archive does not discard valid archives"), Set.Open({Broken, Valid, Broken}, Error));
	TestEqual(TEXT("Valid archive retained"), Set.GetArchiveCount(), 1);
	TestEqual(TEXT("Unreadable archives have individual diagnostics"), Set.GetIssues().Num(), 2);
	FREPakExtractPlan Plan;
	TestTrue(TEXT("Valid selection after unsafe path is retained"), Set.MakePlan({TEXT("../escape.bin"), FixtureResource, TEXT("missing.bin")}, Plan, Error));
	// Build directly from a valid archive so both continuation failures are independently visible.
	FREPakArchive Archive;
	TestTrue(TEXT("Open test payload"), Archive.Open(Valid, Error));
	if (const FREPakEntry* Entry = Archive.Find(FixtureResource))
	{
		Plan.Items.Reset();
		FREPakEntry Unsupported = *Entry;
		Unsupported.Compression = 12;
		FREPakEntry Corrupt = *Entry;
		Corrupt.Compression = 1;
		Plan.Items.Add({TEXT("unsupported.bin"), Valid, Unsupported});
		Plan.Items.Add({TEXT("corrupt.bin"), Valid, Corrupt});
		Plan.Items.Add({TEXT("unreadable.bin"), Broken, *Entry});
		Plan.Items.Add({FixtureResource, Valid, *Entry});
		FREPakWorkState State;
		const FString Output = Root / TEXT("Extracted");
		TestTrue(TEXT("Extraction completes after individual failures"), FREPakSet::Extract(Plan, Output, State, Error));
		TestEqual(TEXT("Later valid file is written"), State.CompletedFiles.load(), 1);
		TestEqual(TEXT("Only attempted file failures count toward progress"), State.FailedFiles.load(), 3);
		TestEqual(TEXT("Missing selection counted"), State.MissingFiles.load(), 1);
		TestEqual(TEXT("Archive, plan, file and missing diagnostics are retained"), State.Issues.Num(), 7);
		TestTrue(TEXT("Completed batch has no fatal error"), Error.IsEmpty());
		TArray<uint8> Written;
		TestTrue(TEXT("Read surviving output"), FFileHelper::LoadFileToArray(Written, *(Output / FixtureResource)));
		TestTrue(TEXT("Surviving file is correct"), Written == TArray<uint8>(MakeArrayView(REPakFixtures::Expected)));
		TestFalse(TEXT("Unsupported output is not published"), IFileManager::Get().FileExists(*(Output / TEXT("unsupported.bin"))));
	}
	FREPakSet FailedSet;
	TestFalse(TEXT("No readable archives is an overall failure"), FailedSet.Open({Broken}, Error));
	TestEqual(TEXT("All-archive failure preserves diagnostic"), FailedSet.GetIssues().Num(), 1);
	TestFalse(TEXT("All-archive failure explains the failure"), Error.IsEmpty());
	TArray<uint8> EmptyHeader(MakeArrayView(REPakFixtures::RawV4));
	EmptyHeader.SetNum(16);
	FMemory::Memzero(EmptyHeader.GetData() + 8, 4);
	const FString Empty = Root / TEXT("empty.pak");
	TestTrue(TEXT("Save valid zero-entry archive"), SaveFixture(Empty, EmptyHeader));
	TestTrue(TEXT("Zero-entry archive is still a readable archive"), FailedSet.Open({Empty}, Error));
	FREPakExtractPlan EmptyPlan;
	TestTrue(TEXT("Missing resource in empty archive is recorded"), FailedSet.MakePlan({FixtureResource}, EmptyPlan, Error));
	FREPakWorkState EmptyState;
	TestTrue(TEXT("All-missing batch completes with diagnostics"), FREPakSet::Extract(EmptyPlan, Root / TEXT("Missing"), EmptyState, Error));
	TestEqual(TEXT("All-missing batch has no successful writes"), EmptyState.CompletedFiles.load(), 0);
	TestEqual(TEXT("All-missing batch reports missing file"), EmptyState.MissingFiles.load(), 1);
	TestEqual(TEXT("All-missing batch retains diagnostic"), EmptyState.Issues.Num(), 1);
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakLargeResourceTest, "RE2UE.Pak.LargeResourceExtraction", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakLargeResourceTest::RunTest(const FString&)
{
	if (FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_LARGE_PAK")) != TEXT("1"))
	{
		AddInfo(TEXT("Set RE2UE_TEST_LARGE_PAK=1 to exercise extraction above 2 GiB."));
		return true;
	}
	const FString Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PakLarge") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Path = Root / TEXT("large.pak");
	TArray<uint8> Header(MakeArrayView(REPakFixtures::RawV4));
	Header.SetNum(64);
	const uint64 Size = uint64(MAX_int32) + 17;
	FMemory::Memcpy(Header.GetData() + 32, &Size, 8);
	FMemory::Memcpy(Header.GetData() + 40, &Size, 8);
	TestTrue(TEXT("Save large PAK header"), SaveFixture(Path, Header));
	IPlatformFile& Platform = FPlatformFileManager::Get().GetPlatformFile();
	TUniquePtr<IFileHandle> Input(Platform.OpenWrite(*Path, true));
	const uint8 Sentinel = 0xa7;
	if (!TestTrue(TEXT("Open large fixture"), Input.IsValid()))
	{
		return false;
	}
	TestTrue(TEXT("Sparse seek beyond 2 GiB"), Input->Seek(int64(64 + Size - 1)));
	TestTrue(TEXT("Write final input byte"), Input->Write(&Sentinel, 1));
	Input.Reset();
	FREPakSet Set;
	FString Error;
	TestTrue(TEXT("Open large PAK"), Set.Open({Path}, Error));
	FREPakExtractPlan Plan;
	TestTrue(TEXT("Plan large resource"), Set.MakePlan({FixtureResource}, Plan, Error));
	FREPakWorkState State;
	const FString OutputRoot = Root / TEXT("Output");
	TestTrue(TEXT("Extract resource larger than TArray capacity"), FREPakSet::Extract(Plan, OutputRoot, State, Error));
	TestEqual(TEXT("Full resource byte count"), State.CompletedBytes.load(), Size);
	TUniquePtr<IFileHandle> Output(Platform.OpenRead(*(OutputRoot / FixtureResource)));
	if (TestTrue(TEXT("Large output exists"), Output.IsValid()))
	{
		TestEqual(TEXT("Large output size"), Output->Size(), int64(Size));
		uint8 Byte = 255;
		TestTrue(TEXT("Read first byte"), Output->Read(&Byte, 1));
		TestEqual(TEXT("First byte remains zero"), Byte, uint8(0));
		TestTrue(TEXT("Seek last byte"), Output->Seek(int64(Size - 1)));
		TestTrue(TEXT("Read last byte"), Output->Read(&Byte, 1));
		TestEqual(TEXT("Last byte survives"), Byte, Sentinel);
	}
	Output.Reset();
	IFileManager::Get().DeleteDirectory(*Root, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakRecordRecoveryTest, "RE2UE.Pak.RecordRecoveryAndOverrides", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakRecordRecoveryTest::RunTest(const FString&)
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PakRecords.pak");
	for (int32 Case = 0; Case < 3; ++Case)
	{
		TArray<uint8> Bytes(MakeArrayView(REPakFixtures::RawV4));
		Bytes.Insert(REPakFixtures::RawV4 + 16, 48, 64);
		Bytes[8] = 2;
		const uint64 PayloadOffset = 112;
		FMemory::Memcpy(Bytes.GetData() + 24, &PayloadOffset, 8);
		FMemory::Memcpy(Bytes.GetData() + 72, &PayloadOffset, 8);
		if (Case == 0)
		{
			Bytes[16] ^= 1; // A different resource has a bad range, followed by the valid fixture.
			FMemory::Memset(Bytes.GetData() + 24, 0xff, 8);
		}
		else if (Case == 1)
		{
			FMemory::Memzero(Bytes.GetData() + 16, 4); // Mod-manager invalidated hash.
		}
		else
		{
			const uint64 LaterOffset = Bytes.Num();
			FMemory::Memcpy(Bytes.GetData() + 72, &LaterOffset, 8);
			Bytes.Append(REPakFixtures::Expected, UE_ARRAY_COUNT(REPakFixtures::Expected));
			Bytes.Last() = 0xa7;
		}
		TestTrue(TEXT("Save mixed records"), SaveFixture(Path, Bytes));
		FREPakArchive Archive;
		FString Error;
		TestTrue(TEXT("Valid later record keeps archive usable"), Archive.Open(Path, Error));
		TArray<uint8> Read;
		TestTrue(TEXT("Read valid resource after problematic record"), Archive.Read(FixtureResource, Read, Error));
		TArray<uint8> Expected(MakeArrayView(REPakFixtures::Expected));
		if (Case == 2)
		{
			Expected.Last() = 0xa7;
		}
		TestTrue(TEXT("Later record supplies expected bytes"), Read == Expected);
		TestEqual(TEXT("Only damaged records are reported"), Archive.GetIssues().Num(), Case == 2 ? 0 : 1);
	}
	IFileManager::Get().Delete(*Path);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREPakStreamingCodecsTest, "RE2UE.Pak.StreamingCodecBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREPakStreamingCodecsTest::RunTest(const FString&)
{
	const FString Path = FPaths::ProjectSavedDir() / TEXT("RE2UE/Tests/PakStreaming.pak");
	for (uint8 Codec : {uint8(1), uint8(2)})
	{
		TArray<uint8> Expected, Payload;
		if (Codec == 1)
		{
			// Incompressible data crosses both the compressed-input and decoded-output buffers.
			uint32 Random = 12345;
			for (int32 I = 0; I < 2 * 1024 * 1024 + 7; ++I)
			{
				Random = Random * 1664525 + 1013904223;
				Expected.Add(uint8(Random >> 24));
			}
			z_stream Stream{};
			if (!TestEqual(TEXT("Initialize independent Deflate encoder"), deflateInit2(&Stream, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY), Z_OK))
			{
				return false;
			}
			Payload.SetNumUninitialized(int32(deflateBound(&Stream, Expected.Num())));
			Stream.next_in = Expected.GetData();
			Stream.avail_in = uint32(Expected.Num());
			Stream.next_out = Payload.GetData();
			Stream.avail_out = uint32(Payload.Num());
			TestEqual(TEXT("Encode raw Deflate stream"), deflate(&Stream, Z_FINISH), Z_STREAM_END);
			Payload.SetNum(int32(Stream.total_out));
			deflateEnd(&Stream);
		}
		else
		{
			// Concatenated valid frames also cross the input boundary in the middle of a frame.
			for (int32 I = 0; I < 2000; ++I)
			{
				Payload.Append(REPakFixtures::EncryptedZstdV4 + 192, UE_ARRAY_COUNT(REPakFixtures::EncryptedZstdV4) - 192);
				Expected.Append(REPakFixtures::Expected, UE_ARRAY_COUNT(REPakFixtures::Expected));
			}
		}
		TArray<uint8> Bytes(MakeArrayView(REPakFixtures::RawV4));
		Bytes.SetNum(64);
		Bytes[48] = Codec;
		const uint64 CompressedSize = Payload.Num(), Size = Expected.Num();
		FMemory::Memcpy(Bytes.GetData() + 32, &CompressedSize, 8);
		FMemory::Memcpy(Bytes.GetData() + 40, &Size, 8);
		Bytes.Append(Payload);
		TestTrue(TEXT("Save multi-buffer compressed payload"), SaveFixture(Path, Bytes));
		FREPakArchive Archive;
		FString Error;
		TestTrue(TEXT("Open multi-buffer payload"), Archive.Open(Path, Error));
		TArray<uint8> Read;
		TestTrue(TEXT("Decode across codec boundaries"), Archive.Read(FixtureResource, Read, Error));
		TestTrue(TEXT("All decoded bytes match across boundaries"), Read == Expected);
	}
	IFileManager::Get().Delete(*Path);
	return true;
}
