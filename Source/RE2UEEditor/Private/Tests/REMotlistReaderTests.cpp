#include "Formats/REMotlistReader.h"
#include "Misc/AutomationTest.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Framework/Application/SlateApplication.h"
#include "Library/REAssetLibrary.h"
#include "REMotbankFixture.h"
#include "UI/ImportOptions/SREMotionClipPicker.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "Engine/SkeletalMesh.h"
#include "ReferenceSkeleton.h"
#include "HAL/FileManager.h"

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
} // namespace MotlistReaderTest

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotionClipPickerTest, "RE2UE.UI.ImportOptions.MotionClipPicker",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotionClipPickerTest::RunTest(const FString&)
{
	const auto Library = MakeShared<FREAssetLibrary>();
	Library->Id = Library->Game = TEXT("DD2");
	Library->Versions = {{TEXT("MOTLIST_VERSION"), TEXT("1057")}, {TEXT("MOTBANK_VERSION"), TEXT("4")}};
	FRESourceBinding Binding;
	Binding.Root = FPaths::ProjectSavedDir() / TEXT("RE2UE/ClipPicker") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Binding.Platform = TEXT("stm");
	Binding.LibraryId = Library->Id;
	Binding.Game = Library->Game;
	const FString Native = Binding.Root / TEXT("natives/stm");
	IFileManager::Get().MakeDirectory(*Native, true);
	if (!TestTrue(TEXT("Write list fixture"), FFileHelper::SaveArrayToFile(MotlistReaderTest::MotionFixture(), *(Native / TEXT("clips.motlist.1057")))) ||
	    !TestTrue(TEXT("Write bank with duplicated list"), FFileHelper::SaveArrayToFile(REMotbankTest::Bank({TEXT("clips.motlist"), TEXT("clips.motlist")}), *(Native / TEXT("clips.motbank.4")))))
	{
		return false;
	}
	TArray<FString> Keys;
	for (const FString& Type : {FString(TEXT("motlist")), FString(TEXT("motbank"))})
	{
		const auto Entry = MakeShared<FREAssetEntry>();
		Entry->Type = Type;
		Entry->Key = Entry->Path = TEXT("clips.") + Type;
		Keys.Add(Entry->Key);
		Library->ByKey.Add(Entry->Key, Entry);
	}
	FREAnimationImportSettings Settings;
	const auto Picker = SNew(SREMotionClipPicker).Library(Library).Binding(Binding).AssetKeys(Keys).Settings(&Settings);
	const auto Window = SNew(SWindow).ClientSize(FVector2D(800, 300))[Picker];
	auto& Slate = FSlateApplication::Get();
	const double Deadline = FPlatformTime::Seconds() + 15;
	enum class EStage { Read, Incompatible, Compatible };
	EStage Stage = EStage::Read;
	const auto Handle = Slate.GetOnModalLoopTickEvent().AddLambda([&](float)
	{
		if (FPlatformTime::Seconds() >= Deadline)
		{
			AddError(FString::Printf(TEXT("Timed out in clip picker stage %d: %s"), int32(Stage), *Picker->GetValidationError().ToString()));
			Window->RequestDestroyWindow();
			return;
		}
		if (Stage == EStage::Incompatible)
		{
			const FText Expected = FText::Format(NSLOCTEXT("RE2UE", "ClipContainerIncompatible", "No selected clip in {0} can bind to the chosen skeleton."),
			    FText::FromString(TEXT("clips.motlist")));
			if (!Picker->GetValidationError().EqualTo(Expected)) return;
			auto* MatchingSkeleton = NewObject<USkeleton>();
			auto* MatchingMesh = NewObject<USkeletalMesh>();
			{
				FReferenceSkeletonModifier Modifier(MatchingMesh->GetRefSkeleton(), MatchingSkeleton);
				Modifier.Add(FMeshBoneInfo(TEXT("R"), TEXT("R"), INDEX_NONE), FTransform::Identity);
			}
			MatchingMesh->SetSkeleton(MatchingSkeleton);
			MatchingSkeleton->MergeAllBonesToBoneTree(MatchingMesh, false);
			Picker->SetTargetSkeleton(MatchingSkeleton);
			Stage = EStage::Compatible;
			return;
		}
		if (!Picker->GetValidationError().IsEmpty()) return;
		TArray<TSharedRef<SWidget>> Widgets = {Picker};
		TArray<TSharedRef<SCheckBox>> Checks;
		for (int32 I = 0; I < Widgets.Num(); ++I)
		{
			if (Widgets[I]->GetTag() == TEXT("RE2UE.MotionClip")) Checks.Add(StaticCastSharedRef<SCheckBox>(Widgets[I]));
			FChildren* Children = Widgets[I]->GetChildren();
			for (int32 J = 0; J < Children->Num(); ++J) Widgets.Add(Children->GetChildAt(J));
		}
		if (Checks.Num() != 3) return;
		const auto Summary = [&](int32 Count)
		{
			return FText::Format(NSLOCTEXT("RE2UE", "ClipSelectionCount", "{0} of {1} selected"), FText::AsNumber(Count), FText::AsNumber(3)).ToString();
		};
		if (Stage == EStage::Read)
		{
			TestTrue(TEXT("All playable rows selected by default"), Picker->HasSelectedPlayableClips());
			TestEqual(TEXT("Count covers every active source"), Picker->SelectionSummary().ToString(), Summary(3));
			Picker->SetTargetSkeleton(NewObject<USkeleton>());
			Stage = EStage::Incompatible;
			return;
		}
		int32 StatusRows = 0;
		for (const auto& Widget : Widgets)
		{
			if (Widget->GetTag() == TEXT("RE2UE.MotionClipCompatibility"))
			{
				++StatusRows;
				// Wait until Slate has evaluated the row's bound text after the target change.
				if (!StaticCastSharedRef<STextBlock>(Widget)->GetText().EqualTo(NSLOCTEXT("RE2UE", "ClipMatchesSkeleton", "Compatible"))) return;
			}
		}
		TestEqual(TEXT("One compatibility status for each action"), StatusRows, 3);
		for (const auto& Check : Checks) Check->ToggleCheckedState();
		TestFalse(TEXT("All three rows can be unchecked"), Picker->HasSelectedPlayableClips());
		Settings.bImportMotionSourceData = false;
		TestFalse(TEXT("No output with every clip and reference data disabled"), Picker->GetValidationError().IsEmpty());
		TestEqual(TEXT("Three distinct identities for the same source action"), Settings.ExcludedClips.Num(), 3);
		Checks.Last()->ToggleCheckedState();
		TestTrue(TEXT("One checkbox restores a playable motion"), Picker->HasSelectedPlayableClips());
		TestEqual(TEXT("Other two rows stay unchecked"), Settings.ExcludedClips.Num(), 2);
		TestEqual(TEXT("Summary updates on a single checkbox"), Picker->SelectionSummary().ToString(), Summary(1));
		TestFalse(TEXT("Every active container needs output even if a different source has selected clips"), Picker->GetValidationError().IsEmpty());
		Settings.ExcludedClips.Reset();
		Picker->RefreshSelection();
		TestEqual(TEXT("Dialog reset restores live count"), Picker->SelectionSummary().ToString(), Summary(3));
		TestTrue(TEXT("Dialog reset clears per-source validation"), Picker->GetValidationError().IsEmpty());
		Window->RequestDestroyWindow();
	});
	Slate.AddModalWindow(Window, nullptr);
	Slate.GetOnModalLoopTickEvent().Remove(Handle);
	return true;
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
	if (!TestEqual(TEXT("One decoded clip"), List.Clips.Num(), 1))
	{
		return false;
	}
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
	{
		TestTrue(TEXT("20-bit pair agrees with source pose"), List.Clips[0].Tracks[0].Translations[0].Value.Equals(FVector3f(1.f, 9.7923603f, 3.f), 2.e-6f));
	}
	// Real DD2 24-bit ZX pair: body_000_m_c13 has two maximum quantized values.
	PutMotion<uint32>(B, 0x110, 0x2670f2);
	const float Pair24[] = {19.57823181f, 9.765851974f, -24.66265106f, -.621473670f, 10.14340878f};
	FMemory::Memcpy(B.GetData() + 0x220, Pair24, sizeof(Pair24));
	FMemory::Memset(B.GetData() + 0x160, 0xff, 6);
	TestTrue(TEXT("24-bit ZX pair decoded"), RE2UE::ReadMotlist(B, TEXT("DD2 ZX24"), List, Error));
	if (TestEqual(TEXT("24-bit pair action retained"), List.Clips.Num(), 1))
	{
		TestTrue(TEXT("24-bit pair agrees with source pose"), List.Clips[0].Tracks[0].Translations[0].Value.Equals(FVector3f(-14.89679909f, -.621473670f, 29.72164154f), 3.e-6f));
	}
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistEmptyAliasTest, "RE2UE.Formats.MotlistEmptyActionsAndBoneAliases", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistEmptyAliasTest::RunTest(const FString&)
{
	using namespace MotlistReaderTest;
	TArray<uint8> B = MotionFixture();
	PutMotion<uint64>(B, 0x90, 0);
	PutMotion<uint64>(B, 0x98, 0);
	PutMotion<uint16>(B, 0xf0, 0);
	PutMotion<uint16>(B, 0xf2, 0);
	PutMotion<float>(B, 0xe0, 0.f);
	FREMotionList List;
	FString Error;
	TestTrue(TEXT("Named empty source action is valid metadata"), RE2UE::ReadMotlist(B, TEXT("empty action"), List, Error));
	TestTrue(TEXT("No placeholder animation is generated"), List.Clips.IsEmpty());
	TestEqual(TEXT("Only unsupported sibling is diagnosed"), List.Diagnostics.Num(), 1);
	if (TestEqual(TEXT("Empty action retained separately"), List.EmptyActions.Num(), 1))
	{
		TestEqual(TEXT("Empty source identity"), List.EmptyActions[0].MotionId, uint32(42));
		TestEqual(TEXT("Empty source path"), List.EmptyActions[0].MotlistSource, FString(TEXT("empty action")));
		TestEqual(TEXT("Standalone empty source has no bank entry"), List.EmptyActions[0].BankEntryIndex, INDEX_NONE);
		TestEqual(TEXT("Empty source name"), List.EmptyActions[0].Name, FString(TEXT("A")));
		TestEqual(TEXT("Empty source bone count"), List.EmptyActions[0].BoneCount, uint16(0));
		TestEqual(TEXT("Empty source timing"), List.EmptyActions[0].FrameRate, 60.f);
	}
	PutMotion<float>(B, 0xe0, -1.f);
	TestTrue(TEXT("Invalid timing still isolated"), RE2UE::ReadMotlist(B, TEXT("bad empty action"), List, Error));
	TestTrue(TEXT("Invalid header is not empty metadata"), List.EmptyActions.IsEmpty());
	TestEqual(TEXT("Invalid timing diagnosed"), List.Diagnostics.Num(), 2);

	B = MotionFixture();
	PutMotion<uint16>(B, 0xf0, 2);
	PutMotion<uint64>(B, 0x288, 2);
	FMemory::Memcpy(B.GetData() + 0x210, B.GetData() + 0x1c0, 80);
	PutMotion<uint32>(B, 0x250, 1);
	PutMotion<uint16>(B, 0x100, 1); // Track explicitly uses the duplicate source index.
	TestTrue(TEXT("Exact source bone alias accepted"), RE2UE::ReadMotlist(B, TEXT("bone alias"), List, Error));
	if (TestEqual(TEXT("Alias action retained"), List.Clips.Num(), 1))
	{
		TestEqual(TEXT("Canonical skeleton contains one bone"), List.Clips[0].Bones.Num(), 1);
		TestEqual(TEXT("Alias track maps to canonical bone"), List.Clips[0].Tracks[0].BoneIndex, 0);
	}
	TArray<uint8> Child = B;
	Child.SetNumZeroed(0x5d8);
	PutMotion<uint64>(Child, 0x18, 0x500);
	PutMotion<uint64>(Child, 0x68, 0x400);
	PutMotion<uint64>(Child, 0x90, 0x280);
	PutMotion<uint16>(Child, 0xf0, 3);
	PutMotion<uint64>(Child, 0x300, 0x140);
	PutMotion<uint64>(Child, 0x308, 3);
	FMemory::Memzero(Child.GetData() + 0x260, 80);
	PutMotion<uint64>(Child, 0x260, 0x250);
	PutMotion<uint64>(Child, 0x268, 0x190); // Parent points to the duplicate row.
	PutMotion<float>(Child, 0x29c, 1.f);
	PutMotion<uint32>(Child, 0x2a0, 2);
	PutMotion<uint32>(Child, 0x2a4, 5678);
	PutMotion<uint16>(Child, 0x2d0, 'C');
	TestTrue(TEXT("Alias parent source pointer accepted"), RE2UE::ReadMotlist(Child, TEXT("alias parent"), List, Error));
	if (TestEqual(TEXT("Child action retained"), List.Clips.Num(), 1) && TestEqual(TEXT("Child retained after canonicalization"), List.Clips[0].Bones.Num(), 2))
	{
		TestEqual(TEXT("Child points to canonical parent"), List.Clips[0].Bones[1].ParentIndex, 0);
	}
	PutMotion<float>(B, 0x230, 2.f);
	TestTrue(TEXT("Conflicting alias isolated"), RE2UE::ReadMotlist(B, TEXT("conflicting alias"), List, Error));
	TestTrue(TEXT("Conflicting pose is never silently merged"), List.Clips.IsEmpty());
	TestEqual(TEXT("Conflicting alias is diagnosed"), List.Diagnostics.Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistXY24Test, "RE2UE.Formats.MotlistXY24", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistXY24Test::RunTest(const FString&)
{
	using namespace MotlistReaderTest;
	TArray<uint8> B = MotionFixture();
	PutMotion<uint32>(B, 0x110, 0x2650f2);
	PutMotion<uint32>(B, 0x114, 2);
	PutMotion<uint32>(B, 0x118, 0x110);
	PutMotion<uint32>(B, 0x120, 0x1a0);
	// DD2 ch53_001_com_fall_loop_vertical last key. Its endpoint is independently
	// recovered from the next landing action's known 0x57000 first key.
	const float Coefficients[] = {.003545135259628296f, 10.92620849609375f, .1686973124742508f, -7.183787822723389f, 7.277522563934326f};
	const uint8 Payload[] = {0xff, 0xff, 0xff, 0x90, 0x4d, 0x93, 0, 0, 0, 0x90, 0x4d, 0x93};
	FMemory::Memcpy(B.GetData() + 0x220, Coefficients, sizeof(Coefficients));
	FMemory::Memcpy(B.GetData() + 0x160, Payload, sizeof(Payload));
	PutMotion<uint8>(B, 0x190, 0);
	PutMotion<uint8>(B, 0x191, 10);
	FREMotionList List;
	FString Error;
	TestTrue(TEXT("24-bit XY pair decoded"), RE2UE::ReadMotlist(B, TEXT("DD2 XY24"), List, Error));
	if (TestEqual(TEXT("24-bit XY action retained"), List.Clips.Num(), 1))
	{
		const TArray<FREMotionVectorKey>& Keys = List.Clips[0].Tracks[0].Translations;
		TestTrue(TEXT("First source key reconstructs maximum Y"), Keys[0].Value.Equals(FVector3f(.1706956475f, 3.7424206734f, 7.2775225639f), 1.e-6f));
		TestTrue(TEXT("Fall endpoint agrees with independent landing decoder"), Keys[1].Value.Equals(FVector3f(.1706956439f, -7.1837902069f, 7.2775225639f), 3.e-6f));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistZX28Test, "RE2UE.Formats.MotlistZX28", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistZX28Test::RunTest(const FString&)
{
	using namespace MotlistReaderTest;
	TArray<uint8> B = MotionFixture();
	PutMotion<uint16>(B, 0x102, 0xff01);
	PutMotion<uint32>(B, 0x110, 0x2770f2);
	PutMotion<uint32>(B, 0x114, 3);
	PutMotion<uint32>(B, 0x118, 0x110);
	PutMotion<uint32>(B, 0x120, 0x1a0);
	// Source c03 root keys 0/154/308. Independent layout reference: MIT
	// REE-Lib 9fe19019 MotFile.cs, ZXAxis28Bit reader and encoder coefficients.
	const float Coefficients[] = {398.96234130859375f, 169.6255340576172f, -203.86048889160156f, 13.310940742492676f, 78.43727111816406f};
	const uint8 Payload[] = {0, 0, 0, 0x0f, 0xff, 0xff, 0xff, 0x83, 0x2b, 0x2f, 0x07, 0x30, 0x32, 0x88, 0xff, 0xff, 0xff, 0xf0, 0, 0, 0};
	const FVector3f Expected[] = {
	    FVector3f(-203.8604888916f, 13.3109407425f, 477.3996124268f), FVector3f(-116.9481510692f, 13.3109407425f, 257.6778621826f), FVector3f(-34.2349548340f, 13.3109407425f, 78.4372711182f)};
	FMemory::Memcpy(B.GetData() + 0x220, Coefficients, sizeof(Coefficients));
	FMemory::Memcpy(B.GetData() + 0x160, Payload, sizeof(Payload));
	PutMotion<uint8>(B, 0x190, 0);
	PutMotion<uint8>(B, 0x191, 5);
	PutMotion<uint8>(B, 0x192, 10);
	FREMotionList List;
	FString Error;
	TestTrue(TEXT("28-bit ZX pair decoded"), RE2UE::ReadMotlist(B, TEXT("DD2 ZX28"), List, Error));
	if (TestEqual(TEXT("28-bit ZX fixture action retained"), List.Clips.Num(), 1))
	{
		for (int32 I = 0; I < 3; ++I)
		{
			TestTrue(TEXT("Source ZX28 first/middle/last value"), List.Clips[0].Tracks[0].Translations[I].Value.Equals(Expected[I], 4.e-5f));
		}
	}
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Current DD2 root configured"), Root.IsEmpty()))
	{
		return false;
	}
	const FString Source = Root / TEXT("natives/stm/event/cutscene/cs/cs6110/cs6110_s00/chara/ch253000_60_00/body_000_m.motlist.1057");
	if (!TestTrue(TEXT("Load real ZX28 source"), FFileHelper::LoadFileToArray(B, *Source)))
	{
		return false;
	}
	TestTrue(TEXT("Read real ZX28 source"), RE2UE::ReadMotlist(B, Source, List, Error));
	const FREMotionClip* Clip = List.UnboundActions.FindByPredicate([](const FREMotionClip& C) { return C.Name == TEXT("body_000_m_c03"); });
	if (TestNotNull(TEXT("Source is retained as unbound curves, not playable animation"), Clip))
	{
		const FREMotionTrack* Track = Clip->Tracks.FindByPredicate([](const FREMotionTrack& T) { return T.BoneHash == 0xaba7de3c; });
		if (TestNotNull(TEXT("Source root curve retained"), Track) && TestEqual(TEXT("All ZX28 keys retained"), Track->Translations.Num(), 309))
		{
			for (int32 I = 0; I < 3; ++I)
			{
				TestTrue(TEXT("Real source first/middle/last value"), Track->Translations[I * 154].Value.Equals(Expected[I], 4.e-5f));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistUnboundTest, "RE2UE.Formats.MotlistUnboundSourceCurves", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistUnboundTest::RunTest(const FString&)
{
	using namespace MotlistReaderTest;
	TArray<uint8> B = MotionFixture();
	PutMotion<uint64>(B, 0x90, 0);
	FREMotionList List;
	FString Error;
	TestTrue(TEXT("Unbound source curves are readable"), RE2UE::ReadMotlist(B, TEXT("unbound"), List, Error));
	TestTrue(TEXT("Unbound curves never become playable clips"), List.Clips.IsEmpty());
	TestEqual(TEXT("Missing default pose remains explicit diagnostic"), List.Diagnostics.Num(), 2);
	if (TestEqual(TEXT("Source curves retained separately"), List.UnboundActions.Num(), 1))
	{
		const FREMotionClip& Clip = List.UnboundActions[0];
		TestTrue(TEXT("No fabricated skeleton"), Clip.Bones.IsEmpty());
		TestEqual(TEXT("Source identity retained"), Clip.MotionId, uint32(42));
		if (TestEqual(TEXT("Source track retained"), Clip.Tracks.Num(), 1))
		{
			const FREMotionTrack& Track = Clip.Tracks[0];
			TestEqual(TEXT("No fabricated target bone"), Track.BoneIndex, INDEX_NONE);
			TestEqual(TEXT("Original track bone index"), Track.SourceBoneIndex, 0);
			TestEqual(TEXT("Original track bone hash"), Track.BoneHash, uint32(1234));
			TestTrue(TEXT("Source translation decoded without skeleton"), Track.Translations[0].Value.Equals(FVector3f(1, 2, 3)));
			TestTrue(TEXT("Source rotation decoded without skeleton"), Track.Rotations[0].Value.Equals(FQuat4f::Identity));
			TestTrue(TEXT("Source scale decoded without skeleton"), Track.Scales[0].Value.Equals(FVector3f(1, 1, 1)));
		}
	}
	PutMotion<uint32>(B, 0x110, 0x2900f2);
	TestTrue(TEXT("Unknown curve codec stays isolated"), RE2UE::ReadMotlist(B, TEXT("unbound unknown codec"), List, Error));
	TestTrue(TEXT("No partial curve record published as decoded"), List.UnboundActions.IsEmpty());
	TestEqual(TEXT("Unknown codec explicitly diagnosed"), List.Diagnostics.Num(), 2);
	TestTrue(TEXT("Codec diagnostic takes precedence over missing pose"), List.Diagnostics[0].Message.Contains(TEXT("codec")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistDD2GapTest, "RE2UE.Formats.MotlistDD2OfflineGaps", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistDD2GapTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Current DD2 root configured"), Root.IsEmpty()))
	{
		return false;
	}
	const FString Feather = Root / TEXT("natives/stm/event/cutscene/resource/character/feather/ch253000_00_cs_feather.motlist.1057");
	TArray<uint8> Bytes;
	FREMotionList List;
	FString Error;
	if (!TestTrue(TEXT("Load DD2 exact duplicate bone sample"), FFileHelper::LoadFileToArray(Bytes, *Feather)))
	{
		return false;
	}
	TestTrue(TEXT("Read feather source"), RE2UE::ReadMotlist(Bytes, Feather, List, Error));
	TestTrue(TEXT("Exact duplicates no longer rejected"), List.Diagnostics.IsEmpty());
	if (TestEqual(TEXT("Feather source clip retained"), List.Clips.Num(), 1))
	{
		TestEqual(TEXT("Four aliases canonicalized"), List.Clips[0].Bones.Num(), 239);
		TestEqual(TEXT("All source tracks retained"), List.Clips[0].Tracks.Num(), 223);
	}
	const FString Empty = Root / TEXT("natives/stm/animation/sm/sm50/sm50_007/motlist/sm50_007_00.motlist.1057");
	if (!TestTrue(TEXT("Load DD2 empty action source"), FFileHelper::LoadFileToArray(Bytes, *Empty)))
	{
		return false;
	}
	TestTrue(TEXT("Read named empty actions"), RE2UE::ReadMotlist(Bytes, Empty, List, Error));
	TestTrue(TEXT("Empty source has no skeletal clips"), List.Clips.IsEmpty());
	TestTrue(TEXT("Empty source metadata does not become a decoding failure"), List.Diagnostics.IsEmpty());
	TestEqual(TEXT("Each occupied empty source slot retains identity"), List.EmptyActions.Num(), List.SlotCount - List.EmptySlotCount);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotlistDD2Test, "RE2UE.Formats.MotlistDD2", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotlistDD2Test::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	if (!TestFalse(TEXT("Current DD2 root configured"), Root.IsEmpty()))
	{
		return false;
	}
	const FString Source = Root / TEXT("natives/stm/animation/ch/ch20/motlist/ch20_000_comlu.motlist.1057");
	TArray<uint8> Bytes;
	if (!TestTrue(TEXT("Load real two-action MOTLIST"), FFileHelper::LoadFileToArray(Bytes, *Source)))
	{
		return false;
	}
	FREMotionList List;
	FString Error;
	if (!TestTrue(TEXT("Decode real MOTLIST"), RE2UE::ReadMotlist(Bytes, Source, List, Error)))
	{
		AddError(Error);
		return false;
	}
	for (const FREMotionDiagnostic& D : List.Diagnostics)
	{
		AddError(D.Message);
	}
	if (!TestEqual(TEXT("Both source actions decode"), List.Clips.Num(), 2))
	{
		return false;
	}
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
		{
			TestTrue(TEXT("8-bit quaternion independent decoded value"), Hip->Rotations[1].Value.Equals(FQuat4f(-.207392491f, .106950755f, .701728217f, .673147384f), 1.e-6f));
		}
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
