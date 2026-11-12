#include "Formats/REMotlistReader.h"
#include "Misc/AutomationTest.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"

namespace MotlistReaderTest
{
template <typename T> void PutMotion(TArray<uint8>& Bytes, int32 At, T Value)
{
	FMemory::Memcpy(Bytes.GetData() + At, &Value, sizeof(Value));
}

TArray<uint8> MotionFixture()
{
	TArray<uint8> B;
	B.SetNumZeroed(0x3d8);
	PutMotion<uint32>(B, 0, 1057);
	PutMotion<uint32>(B, 4, 0x74736c6d);
	PutMotion<uint64>(B, 0x10, 0x60);
	PutMotion<uint64>(B, 0x18, 0x300);
	PutMotion<uint64>(B, 0x20, 0x40);
	PutMotion<uint16>(B, 0x40, 'L');
	PutMotion<uint32>(B, 0x38, 3);
	PutMotion<uint64>(B, 0x60, 0x80);
	PutMotion<uint64>(B, 0x68, 0x2a0); // A separate unsupported action must not discard slot 0.
	PutMotion<uint32>(B, 0x80, 993);
	PutMotion<uint32>(B, 0x84, 0x20746f6d);
	PutMotion<uint64>(B, 0x90, 0x200);
	PutMotion<uint64>(B, 0x98, 0x80);
	PutMotion<uint64>(B, 0xd8, 0x120);
	PutMotion<float>(B, 0xe0, 10.f);
	PutMotion<uint16>(B, 0xf0, 1);
	PutMotion<uint16>(B, 0xf2, 1);
	PutMotion<uint16>(B, 0xf8, 60);
	PutMotion<uint16>(B, 0x102, 0xff07);
	PutMotion<uint32>(B, 0x104, 1234);
	PutMotion<uint32>(B, 0x108, 0x90);
	for (int32 I = 0; I < 3; ++I)
	{
		const int32 D = 0x110 + I * 20;
		PutMotion<uint32>(B, D, I == 1 ? 0x2c0112 : 0x2000f2);
		PutMotion<uint32>(B, D + 4, 1);
		PutMotion<uint32>(B, D + 12, 0xe0 + I * 16);
	}
	PutMotion<float>(B, 0x160, 1.f);
	PutMotion<float>(B, 0x164, 2.f);
	PutMotion<float>(B, 0x168, 3.f);
	PutMotion<float>(B, 0x180, 1.f);
	PutMotion<float>(B, 0x184, 1.f);
	PutMotion<float>(B, 0x188, 1.f);
	PutMotion<uint16>(B, 0x1a0, 'A');
	PutMotion<uint16>(B, 0x1b0, 'R');
	PutMotion<uint64>(B, 0x1c0, 0x130);
	PutMotion<float>(B, 0x1fc, 1.f); // Bind quaternion W.
	PutMotion<uint32>(B, 0x204, 1234);
	PutMotion<uint64>(B, 0x280, 0x140);
	PutMotion<uint64>(B, 0x288, 1);
	PutMotion<uint32>(B, 0x308, 42);
	return B;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistBoundaryTest, "RE2UE.Formats.MotlistBoundaries", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistBoundaryTest::RunTest(const FString&)
{
	using namespace MotlistReaderTest;
	TArray<uint8> B = MotionFixture();
	FREMotionList List;
	FString Error;
	TestTrue(TEXT("Valid clip survives unsupported sibling and null slot"), RE2UE::ReadMotlist(B, TEXT("fixture"), List, Error));
	TestEqual(TEXT("Slot count"), List.SlotCount, 3);
	TestEqual(TEXT("Null slot count"), List.EmptySlotCount, 1);
	TestEqual(TEXT("One rejected sibling"), List.Diagnostics.Num(), 1);
	if (!TestEqual(TEXT("One decoded clip"), List.Clips.Num(), 1)) return false;
	const FREMotionClip& Clip = List.Clips[0];
	TestEqual(TEXT("Motion id"), Clip.MotionId, uint32(42));
	TestEqual(TEXT("Source frame rate"), Clip.FrameRate, 60.f);
	TestEqual(TEXT("Source end frame"), Clip.EndFrame, 10.f);
	TestEqual(TEXT("One source bone"), Clip.Bones.Num(), 1);
	TestEqual(TEXT("One source track"), Clip.Tracks.Num(), 1);
	TestTrue(TEXT("Translation retains source units and axes"), Clip.Tracks[0].Translations[0].Value.Equals(FVector3f(1, 2, 3)));
	TestTrue(TEXT("Reconstructed identity rotation"), Clip.Tracks[0].Rotations[0].Value.Equals(FQuat4f::Identity));
	TestTrue(TEXT("Unscaled unit scale"), Clip.Tracks[0].Scales[0].Value.Equals(FVector3f(1, 1, 1)));
	PutMotion<float>(B, 0xe0, 3.e9f);
	TestTrue(TEXT("Unrepresentable frame count is isolated to its clip"), RE2UE::ReadMotlist(B, TEXT("frame overflow"), List, Error));
	TestTrue(TEXT("Frame overflow does not publish a clip"), List.Clips.IsEmpty());
	TestEqual(TEXT("Both invalid siblings diagnosed"), List.Diagnostics.Num(), 2);
	PutMotion<float>(B, 0xe0, 10.f);
	// Real DD2 20-bit XY pair: ch55_010_comBM_idle_loop. The source bone
	// table independently gives its initial local translation (1, 9.7923603, 3).
	PutMotion<uint32>(B, 0x110, 0x2550f2);
	PutMotion<uint32>(B, 0x120, 0x1a0);
	const float Pair20[] = {.3488795161f, .7386665344f, .9637008309f, 9.771680832f, 3.f};
	const uint8 Pair20Bytes[] = {7, 42, 177, 170, 42};
	FMemory::Memcpy(B.GetData() + 0x220, Pair20, sizeof(Pair20));
	FMemory::Memcpy(B.GetData() + 0x160, Pair20Bytes, sizeof(Pair20Bytes));
	TestTrue(TEXT("20-bit XY pair decoded"), RE2UE::ReadMotlist(B, TEXT("DD2 XY20"), List, Error));
	if (TestEqual(TEXT("20-bit pair action retained"), List.Clips.Num(), 1))
		TestTrue(TEXT("20-bit pair agrees with source pose"), List.Clips[0].Tracks[0].Translations[0].Value.Equals(FVector3f(1.f, 9.7923603f, 3.f), 2.e-6f));
	// Real DD2 24-bit ZX pair: body_000_m_c13 has two maximum quantized values.
	PutMotion<uint32>(B, 0x110, 0x2670f2);
	const float Pair24[] = {19.57823181f, 9.765851974f, -24.66265106f, -.621473670f, 10.14340878f};
	FMemory::Memcpy(B.GetData() + 0x220, Pair24, sizeof(Pair24));
	FMemory::Memset(B.GetData() + 0x160, 0xff, 6);
	TestTrue(TEXT("24-bit ZX pair decoded"), RE2UE::ReadMotlist(B, TEXT("DD2 ZX24"), List, Error));
	if (TestEqual(TEXT("24-bit pair action retained"), List.Clips.Num(), 1))
		TestTrue(TEXT("24-bit pair agrees with source pose"), List.Clips[0].Tracks[0].Translations[0].Value.Equals(FVector3f(-14.89679909f, -.621473670f, 29.72164154f), 3.e-6f));
	B = MotionFixture();
	PutMotion<uint64>(B, 0x68, 0x80);
	TestTrue(TEXT("Aliased pointer remains legal"), RE2UE::ReadMotlist(B, TEXT("alias"), List, Error));
	TestEqual(TEXT("Each occupied alias slot preserves its identity"), List.Clips.Num(), 2);
	PutMotion<uint32>(B, 0x38, 0);
	TestTrue(TEXT("Empty list is valid"), RE2UE::ReadMotlist(B, TEXT("empty"), List, Error));
	TestTrue(TEXT("Empty list has no clips"), List.Clips.IsEmpty());
	PutMotion<uint32>(B, 0x38, 0xffffffff);
	TestFalse(TEXT("Out of bounds pointer table fails container"), RE2UE::ReadMotlist(B, TEXT("corrupt"), List, Error));
	TestTrue(TEXT("Failure names its source"), Error.Contains(TEXT("corrupt")));
	TestFalse(TEXT("Truncated header fails container"), RE2UE::ReadMotlist(MakeArrayView(B).Left(20), TEXT("truncated"), List, Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistDD2Test, "RE2UE.Formats.MotlistDD2", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistDD2Test::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Current DD2 root configured"), Root.IsEmpty())) return false;
	const FString Source = Root / TEXT("natives/stm/animation/ch/ch20/motlist/ch20_000_comlu.motlist.1057");
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Load real two-action MOTLIST"), FFileHelper::LoadFileToArray(Bytes, *Source))) return false;
	FREMotionList List;
	FString Error;
	if (!TestTrue(TEXT("Decode real MOTLIST"), RE2UE::ReadMotlist(Bytes, Source, List, Error))) { AddError(Error); return false; }
	for (const FREMotionDiagnostic& D : List.Diagnostics) AddError(D.Message);
	if (!TestEqual(TEXT("Both source actions decode"), List.Clips.Num(), 2)) return false;
	TestEqual(TEXT("Source list name"), List.Name, FString(TEXT("ch20_000_comLU")));
	// Cross-checked against an out-of-process Noesis pure-data decoder; values are
	// facts from source a0fa14c0ed878c0fb1fbcd9feadb2956802df5bfb3f420c757229e3359789acd.
	for (const FREMotionClip& Clip : List.Clips)
	{
		TestEqual(TEXT("Shared source skeleton"), Clip.Bones.Num(), 81);
		TestEqual(TEXT("End frame"), Clip.EndFrame, 400.f);
		TestEqual(TEXT("FPS"), Clip.FrameRate, 60.f);
		if (Clip.Bones.Num() == 81)
		{
			TestEqual(TEXT("Hip name"), Clip.Bones[1].Name, FString(TEXT("Hip")));
			TestEqual(TEXT("Hip parent"), Clip.Bones[1].ParentIndex, 0);
			TestTrue(TEXT("Hip source bind position"), Clip.Bones[1].Translation.Equals(FVector3f(-2.4761775e-8f, .659999847f, -.04f), 1.e-6f));
		}
	}
	TestEqual(TEXT("Aliased identity not lost"), List.Clips[1].MotionId, uint32(20));
	const FREMotionTrack* Hip = List.Clips[0].Tracks.FindByPredicate([](const FREMotionTrack& T) { return T.BoneIndex == 1; });
	if (TestNotNull(TEXT("Hip animation track"), Hip))
	{
		if (TestEqual(TEXT("10-bit translation key count"), Hip->Translations.Num(), 13))
		{
			TestEqual(TEXT("Second sparse key frame"), Hip->Translations[1].Frame, 23.f);
			TestTrue(TEXT("10-bit translation independent decoded value"), Hip->Translations[1].Value.Equals(FVector3f(.0012953693f, .65798358f, -.038270142f), 1.e-6f));
		}
		if (TestEqual(TEXT("8-bit rotation key count"), Hip->Rotations.Num(), 31))
			TestTrue(TEXT("8-bit quaternion independent decoded value"), Hip->Rotations[1].Value.Equals(FQuat4f(-.207392491f, .106950755f, .701728217f, .673147384f), 1.e-6f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistQuantizationTest, "RE2UE.Formats.MotlistQuantizationAndSharedBones", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistQuantizationTest::RunTest(const FString&)
{
	using namespace MotlistReaderTest;
	TArray<uint8> B = MotionFixture();
	// Real ch21_006_atk slot 33, bone 111, key 17: a 5-bit quaternion
	// quantizes outside the unit sphere. One quantization step contains a unit
	// vector, while a fixed 0.001 norm threshold incorrectly rejects the clip.
	PutMotion<uint32>(B, 0x124, 0x220112);
	PutMotion<uint32>(B, 0x134, 0x1a0);
	PutMotion<uint16>(B, 0x170, 0x7c32);
	const float U[] = {1.236521006f, 1.759359837f, .879136443f, .604874492f, -.444314510f, -.950204968f, -.445652366f};
	FMemory::Memcpy(B.GetData() + 0x220, U, sizeof(U));
	FREMotionList List;
	FString Error;
	TestTrue(TEXT("Quantization overshoot is a valid container"), RE2UE::ReadMotlist(B, TEXT("quantized"), List, Error));
	if (TestEqual(TEXT("Quantized action retained"), List.Clips.Num(), 1))
	{
		FQuat4f Expected(.273665429f, -.893451425f, .433484077f, 0.f);
		Expected.Normalize();
		TestTrue(TEXT("Clamped W and normalized source quaternion"), List.Clips[0].Tracks[0].Rotations[0].Value.Equals(Expected, 1.e-6f));
	}
	B = MotionFixture();
	B.SetNumZeroed(0x6d8);
	PutMotion<uint64>(B, 0x18, 0x600);
	PutMotion<uint64>(B, 0x68, 0x300);
	PutMotion<uint16>(B, 0xf0, 2);
	PutMotion<uint64>(B, 0x288, 2);
	PutMotion<uint64>(B, 0x210, 0x1f0);
	PutMotion<uint64>(B, 0x218, 0x140);
	PutMotion<float>(B, 0x24c, 1.f);
	PutMotion<uint32>(B, 0x250, 1);
	PutMotion<uint32>(B, 0x254, 5678);
	PutMotion<uint16>(B, 0x270, 'C');
	FMemory::Memcpy(B.GetData() + 0x300, B.GetData() + 0x80, 0x220);
	PutMotion<uint64>(B, 0x310, 0); // Shared skeleton; the source count is smaller.
	PutMotion<uint16>(B, 0x370, 1);
	TestTrue(TEXT("Shared subset skeleton container"), RE2UE::ReadMotlist(B, TEXT("subset"), List, Error));
	if (TestEqual(TEXT("Both differently counted actions retained"), List.Clips.Num(), 2))
	{
		TestEqual(TEXT("Whole source carrier preserves parent chain"), List.Clips[1].Bones.Num(), 2);
		TestEqual(TEXT("Track maps through its hash"), List.Clips[1].Tracks[0].BoneIndex, 0);
	}
	return true;
}
