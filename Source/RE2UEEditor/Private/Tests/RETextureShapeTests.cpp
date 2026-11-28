#include "Formats/REFormats.h"
#include "Import/RETextureDecoder.h"
#include "Misc/AutomationTest.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "Import/REAssetBuilder.h"
#include "Operations/REScenePreparation.h"
#include "Engine/Texture2DArray.h"
#include "Engine/TextureCube.h"
#include "Engine/VolumeTexture.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "AssetCompilingManager.h"
#include "TextureResource.h"
#include "RenderingThread.h"
#include "HAL/PlatformProcess.h"

namespace
{
	// Three padded rows per slice; second mip has one row and shrunk volume depth.
	TArray<uint8> ShapeFixture(uint16 Depth, uint8 Images, uint32 Marker)
	{
		const int32 TableEnd = 40 + Images * 32;
		const int32 TopSize = 36 * Depth, LowerSize = 4 * FMath::Max(int32(Depth) >> 1, 1);
		TArray<uint8> Bytes;
		Bytes.SetNumZeroed(TableEnd + Images * (TopSize + LowerSize));
		auto Write = [&Bytes](int32 Offset, auto Value) { FMemory::Memcpy(Bytes.GetData() + Offset, &Value, sizeof(Value)); };
		Write(0, uint32(0x00584554));
		Write(4, uint32(251111100));
		Write(8, uint16(3));
		Write(10, uint16(3));
		Write(12, Depth);
		Write(14, Images);
		Write(15, uint8(32));
		Write(16, uint32(49)); // RG8, six useful bytes and six padding bytes per row.
		Write(24, Marker);
		for (int32 I = 0; I < Images; ++I)
		{
			const int32 Start = TableEnd + I * (TopSize + LowerSize), H = 40 + I * 32;
			Write(H, uint64(Start));
			Write(H + 8, uint32(12));
			Write(H + 12, uint32(36));
			Write(H + 16, uint64(Start + TopSize));
			Write(H + 24, uint32(4));
			Write(H + 28, uint32(4));
			for (int32 Z = 0; Z < Depth; ++Z)
			{
				for (int32 Y = 0; Y < 3; ++Y)
				{
					for (int32 X = 0; X < 6; ++X)
					{
						Bytes[Start + Z * 36 + Y * 12 + X] = uint8((I * Depth + Z) * 19 + Y * 6 + X);
					}
				}
			}
		}
		return Bytes;
	}
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureShapeRowsTest, "RE2UE.Formats.TextureShapes.SlicesAndRows", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureShapeRowsTest::RunTest(const FString&)
{
	struct FCase
	{
		uint16 Depth;
		uint8 Images;
		uint32 Marker;
	};
	for (const FCase C : {FCase{3, 1, 0}, FCase{1, 3, 0}, FCase{1, 6, 4}, FCase{1, 6, 0}, FCase{33, 1, 0}})
	{
		FRETexture Texture;
		FString Error;
		if (!TestTrue(FString::Printf(TEXT("Read shape depth=%d images=%d marker=%d"), C.Depth, C.Images, C.Marker),
		        RE2UE::ReadTex(ShapeFixture(C.Depth, C.Images, C.Marker), TEXT("shape.tex"), Texture, Error)))
		{
			AddError(Error);
			continue;
		}
		if (TestEqual(TEXT("All tight top slices retained"), Texture.Blocks.Num(), C.Depth * C.Images * 18))
		{
			for (int32 S = 0; S < C.Depth * C.Images; ++S)
			{
				for (int32 B = 0; B < 18; ++B)
				{
					TestEqual(TEXT("Image-major, then depth-slice order; row padding stripped"), Texture.Blocks[S * 18 + B], uint8(S * 19 + B));
				}
			}
		}
		TestEqual(TEXT("Depth retained"), Texture.Depth, int32(C.Depth));
		TestEqual(TEXT("Image count retained"), Texture.Images, int32(C.Images));
		TestEqual(TEXT("Six images alone do not imply a cube"), Texture.Shape, C.Marker == 4 ? ERETextureShape::Cube : C.Depth > 1 ? ERETextureShape::Volume : ERETextureShape::Texture2DArray);
		FImage Image;
		if (TestTrue(TEXT("Decode every RG8 slice"), RE2UE::DecodeTexture(Texture, false, Image, Error)))
		{
			TestEqual(TEXT("Full decoded slice count"), Image.NumSlices, C.Depth * C.Images);
			for (int32 S = 0; S < Image.NumSlices; ++S)
			{
				for (int32 P = 0; P < 9; ++P)
				{
					TestEqual(TEXT("RG8 channel values and slice order"), Image.AsBGRA8()[S * 9 + P], FColor(uint8(S * 19 + P * 2), uint8(S * 19 + P * 2 + 1), 0, 255));
				}
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureShapeBoundsTest, "RE2UE.Formats.TextureShapes.RejectInvalidLayout", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureShapeBoundsTest::RunTest(const FString&)
{
	FRETexture Texture;
	FString Error;
	for (const auto& Bytes : {ShapeFixture(3, 1, 0), ShapeFixture(1, 3, 0), ShapeFixture(1, 6, 4)})
	{
		TestFalse(TEXT("Incomplete last mip/layer rejected"), RE2UE::ReadTex(MakeArrayView(Bytes).Left(Bytes.Num() - 1), TEXT("short.tex"), Texture, Error));
	}
	auto Bytes = ShapeFixture(3, 1, 0);
	Bytes[52] = 35;
	TestFalse(TEXT("Slice size cannot omit part of a padded row"), RE2UE::ReadTex(Bytes, TEXT("slice.tex"), Texture, Error));
	Bytes = ShapeFixture(3, 2, 0);
	TestFalse(TEXT("Unobserved volume arrays rejected"), RE2UE::ReadTex(Bytes, TEXT("mixed.tex"), Texture, Error));
	Bytes = ShapeFixture(1, 3, 4);
	TestFalse(TEXT("Cube must have six faces"), RE2UE::ReadTex(Bytes, TEXT("cube.tex"), Texture, Error));
	Bytes = ShapeFixture(1, 6, 4);
	Bytes[8] = 2;
	TestFalse(TEXT("Cube faces must be square"), RE2UE::ReadTex(Bytes, TEXT("cube.tex"), Texture, Error));
	for (uint32 Marker : {0u, 4u})
	{
		Bytes = ShapeFixture(1, 6, Marker);
		const uint32 LegacyVersion = 143221013;
		FMemory::Memcpy(Bytes.GetData() + 4, &LegacyVersion, sizeof(LegacyVersion));
		TestTrue(TEXT("Legacy raw array/cube remains valid"), RE2UE::ReadTex(Bytes, TEXT("legacy.tex"), Texture, Error));
		Bytes.InsertZeroed(232, 8);
		for (int32 Record = 0; Record < 12; ++Record)
		{
			uint64 Offset;
			FMemory::Memcpy(&Offset, Bytes.GetData() + 40 + Record * 16, sizeof(Offset));
			Offset += 8;
			FMemory::Memcpy(Bytes.GetData() + 40 + Record * 16, &Offset, sizeof(Offset));
		}
		TestTrue(TEXT("Raw payload alignment gap is preserved"), RE2UE::ReadTex(Bytes, TEXT("aligned.tex"), Texture, Error));
		FMemory::Memcpy(Bytes.GetData() + 72, Bytes.GetData() + 40, sizeof(uint64));
		TestFalse(TEXT("Raw layers cannot overlap another layer's data"), RE2UE::ReadTex(Bytes, TEXT("overlap.tex"), Texture, Error));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureShapeSourcesTest, "RE2UE.Formats.TextureShapes.RealSources", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureShapeSourcesTest::RunTest(const FString&)
{
	FString Text;
	if (!TestTrue(TEXT("Read explicit independent shape oracle"), FFileHelper::LoadFileToString(Text, *FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_TEXTURE_SHAPES")))))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Oracle;
	if (!TestTrue(TEXT("Parse shape oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Oracle)))
	{
		return false;
	}
	const auto& Samples = Oracle->GetArrayField(TEXT("samples"));
	TestTrue(TEXT("Real sample collection nonempty"), Samples.Num() > 0);
	for (const auto& Value : Samples)
	{
		const auto& Sample = Value->AsObject();
		const FString Path = Sample->GetStringField(TEXT("path"));
		TArray<uint8> Bytes;
		if (!TestTrue(TEXT("Load: ") + Path, FFileHelper::LoadFileToArray(Bytes, *Path)))
		{
			continue;
		}
		FRETexture Texture;
		FString Error;
		if (!TestTrue(TEXT("Read: ") + Path, RE2UE::ReadTex(Bytes, Path, Texture, Error)))
		{
			AddError(Error);
			continue;
		}
		FSHAHash Hash;
		FSHA1::HashBuffer(Texture.Blocks.GetData(), Texture.Blocks.Num(), Hash.Hash);
		TestEqual(TEXT("Every source slice after decompression and removal of row padding: ") + Path, Hash.ToString().ToLower(), Sample->GetStringField(TEXT("blocks_sha1")));
		FImage Image;
		if (!TestTrue(TEXT("Decode all real slices: ") + Path, RE2UE::DecodeTexture(Texture, Texture.bSRGB, Image, Error)))
		{
			AddError(Error);
			continue;
		}
		FSHA1::HashBuffer(Image.RawData.GetData(), Image.RawData.Num(), Hash.Hash);
		TestEqual(TEXT("Complete pixel oracle: ") + Path, Hash.ToString().ToLower(), Sample->GetStringField(TEXT("pixels_sha1")));
		const auto& SliceHashes = Sample->GetArrayField(TEXT("slice_pixels_sha1"));
		if (TestEqual(TEXT("Independent slice count"), Image.NumSlices, SliceHashes.Num()))
		{
			const int64 SliceSize = Image.RawData.Num() / Image.NumSlices;
			for (int32 S = 0; S < Image.NumSlices; ++S)
			{
				FSHA1::HashBuffer(Image.RawData.GetData() + S * SliceSize, SliceSize, Hash.Hash);
				TestEqual(TEXT("Independent pixels at slice ") + FString::FromInt(S) + TEXT(": ") + Path, Hash.ToString().ToLower(), SliceHashes[S]->AsString());
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureShapeImportTest, "RE2UE.Import.TextureShapes.NativeAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureShapeImportTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("PRAGMATA");
	Library.Versions.Add(TEXT("TEX_VERSION"), TEXT("251111100"));
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	const FString Run = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/TextureShapes") / Run);
	const FString Directory = Binding.Root / TEXT("natives/stm");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/TextureShapes_") + Run;
	struct FCase
	{
		const TCHAR* Name;
		uint16 Depth;
		uint8 Images;
		uint32 Marker;
		UClass* Class;
	};
	for (const FCase C : {FCase{TEXT("volume"), 3, 1, 0, UVolumeTexture::StaticClass()},
	         FCase{TEXT("array"), 1, 3, 0, UTexture2DArray::StaticClass()},
	         FCase{TEXT("cube"), 1, 6, 4, UTextureCube::StaticClass()},
	         FCase{TEXT("six_layer_array"), 1, 6, 0, UTexture2DArray::StaticClass()}})
	{
		FREAssetEntry Entry;
		Entry.Key = Entry.Path = FString(C.Name) + TEXT(".tex");
		Entry.Type = TEXT("tex");
		const FString File = Directory / (Entry.Path + TEXT(".251111100"));
		if (!TestTrue(TEXT("Write isolated shape source"), FFileHelper::SaveArrayToFile(ShapeFixture(C.Depth, C.Images, C.Marker), *File)))
		{
			return false;
		}
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestEqual(TEXT("Prepare native texture: ") + Entry.Path, Prepared.Result.Outcome, EREItemOutcome::Validated))
		{
			continue;
		}
		if (!TestEqual(TEXT("One prepared texture"), Prepared.Textures.Num(), 1))
		{
			continue;
		}
		TestEqual(TEXT("Decoded FImage contains every slice"), Prepared.Textures[0].Image.NumSlices, int32(C.Depth * C.Images));
		const auto Targets = RE2UE::Targets(Prepared, Request);
		if (!TestEqual(TEXT("One native target"), Targets.Num(), 1))
		{
			continue;
		}
		TestTrue(TEXT("Planning chooses exact native texture class"), Targets[0].Class == C.Class);
		TSet<FString> Completed;
		auto Result = Prepared.Result;
		if (!TestTrue(TEXT("Import shape"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
		{
			continue;
		}
		auto* Texture = Cast<UTexture>(RE2UE::ExistingAsset(Targets[0].Package));
		if (!TestNotNull(TEXT("Native texture exists"), Texture))
		{
			continue;
		}
		TestTrue(TEXT("Created class matches source shape"), Texture->GetClass() == C.Class);
		TestTrue(TEXT("Raw non-2D data is not lossily recompressed"), Texture->CompressionNone);
		TestEqual(TEXT("Source slice count"), Texture->Source.GetNumSlices(), int32(C.Depth * C.Images));
		FImage Image;
		if (TestTrue(TEXT("Read saved source pixels"), Texture->Source.GetMipImage(Image, 0)))
		{
			TestTrue(TEXT("All source pixels preserved"), Image.RawData == Prepared.Textures[0].Image.RawData);
		}
		Texture->SRGB = true;
		Completed.Reset();
		Result = Prepared.Result;
		TestTrue(TEXT("Keep existing shape"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
		TestEqual(TEXT("Keep is skipped"), Result.Outcome, EREItemOutcome::Skipped);
		TestTrue(TEXT("Keep preserves user value"), Texture->SRGB);
		Request.bReplaceExisting = true;
		Completed.Reset();
		Result = Prepared.Result;
		TestTrue(TEXT("Override shape"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
		TestFalse(TEXT("Override restores source value"), Texture->SRGB);
		TestTrue(TEXT("Override preserves object identity"), Texture == RE2UE::ExistingAsset(Targets[0].Package));
		Request.bReplaceExisting = false;
		// Same package, different native class: Override must not silently replace its type.
		const auto OriginalShape = Prepared.Textures[0].Shape;
		Prepared.Textures[0].Shape = ERETextureShape::Texture2D;
		Completed.Reset();
		Result = Prepared.Result;
		TestFalse(TEXT("Different existing native type rejected"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
		TestTrue(TEXT("Type conflict is explicit"), Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("TypeConflict"); }));
		Prepared.Textures[0].Shape = OriginalShape;
		const FString StreamingDir = Directory / TEXT("streaming");
		IFileManager::Get().MakeDirectory(*StreamingDir, true);
		const auto Mismatch = ShapeFixture(1, C.Images == 3 ? 6 : 3, 0);
		TestTrue(TEXT("Write incompatible streaming shape/layers"), FFileHelper::SaveArrayToFile(Mismatch, *(StreamingDir / (Entry.Path + TEXT(".251111100")))));
		auto WithStreaming = RE2UE::Prepare(Library, Entry, Binding, true);
		TestEqual(TEXT("Mismatched streaming preserves usable base"), WithStreaming.Result.Outcome, EREItemOutcome::Validated);
		TestTrue(TEXT("Streaming mismatch is reported"), WithStreaming.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("StreamingMismatch"); }));
		if (TestEqual(TEXT("One base texture retained"), WithStreaming.Textures.Num(), 1))
		{
			TestEqual(TEXT("Base source retained"), WithStreaming.Textures[0].UsedSource, File);
			TestEqual(TEXT("Base shape retained"), WithStreaming.Textures[0].Shape, OriginalShape);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESceneDeferredTextureTest, "RE2UE.Scene.DeferredTexture", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESceneDeferredTextureTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("SCN_VERSION"), TEXT("21")}, {TEXT("MESH_VERSION"), TEXT("260421070")}, {TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Type = TEXT("scn");
	Entry.Key = Entry.Path = TEXT("appdata/field/hlod/fieldhlod_52.scn");
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, false);
	if (!TestEqual(TEXT("One prepared mesh"), Prepared.SceneMeshes.Num(), 1))
	{
		return false;
	}
	auto& Child = *Prepared.SceneMeshes.CreateIterator().Value();
	if (!TestEqual(TEXT("Mesh can be imported"), Child.Result.Outcome, EREItemOutcome::Validated))
	{
		return false;
	}
	const FString File = FPaths::ProjectSavedDir() / TEXT("RE2UE/scene_array.tex.251111100");
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	if (!TestTrue(TEXT("Write deferred array texture"), FFileHelper::SaveArrayToFile(ShapeFixture(1, 3, 0), *File)))
	{
		return false;
	}
	const FString Logical = TEXT("scene_array.tex");
	auto& Texture = Child.Textures.AddDefaulted_GetRef();
	Texture.LogicalPath = Logical;
	Texture.BaseSource = Texture.UsedSource = Texture.Identity = File;
	Texture.Shape = ERETextureShape::Texture2DArray;
	Texture.bUncompressed = true;
	// Preparation already forwards every child issue to the scene.
	RE2UE::Issue(Child.Result, TEXT("PreparedChildWarning"), TEXT("ModelParts"), Child.Source, TEXT("Fixture"), FString(), false);
	Prepared.Result.Issues.Add(Child.Result.Issues.Last());
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SceneDeferredTexture");
	Request.bReplaceExisting = true;
	auto Result = Prepared.Result;
	TSet<FString> Completed;
	if (!TestTrue(TEXT("Import scene with a deferred array"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		return false;
	}
	const FString Package = RE2UE::TextureTargetPackage(RE2UE::SceneDependencyRequest(Request), Logical, false);
	TestTrue(TEXT("Array created during this import"), Completed.Contains(Package));
	auto* Array = Cast<UTexture2DArray>(RE2UE::ExistingAsset(Package));
	if (TestNotNull(TEXT("Native array texture"), Array))
	{
		TestEqual(TEXT("All array slices retained"), Array->Source.GetNumSlices(), 3);
	}
	TestEqual(TEXT("Preparation warning reported once"), Result.Issues.FilterByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("PreparedChildWarning"); }).Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureShapeMaterialTest, "RE2UE.Materials.TextureShapes.ReusedInput", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureShapeMaterialTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MDF2_VERSION"), TEXT("51")}, {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library.Game;
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Key = Entry.Path = TEXT("environment/props/sm8x/sm82/sm82_046/sm82_046_00.mdf2");
	Entry.Type = TEXT("mdf2");
	RE2UE::FREPrepareReuse Reuse;
	Reuse.Request.Mode = EREImportMode::Flat;
	Reuse.Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/TextureShapeReuse");
	const FString Logical = TEXT("environment/textures/sm82_032_albd.tex");
	Reuse.Textures.Add(RE2UE::TextureTargetPackage(Reuse.Request, Logical, true), ERETextureShape::Texture2DArray);
	const auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true, &Reuse);
	TestEqual(TEXT("An incompatible optional input does not discard the material"), Prepared.Result.Outcome, EREItemOutcome::Validated);
	if (!TestEqual(TEXT("One material"), Prepared.Materials.Num(), 1))
	{
		return false;
	}
	TestTrue(TEXT("Array cannot be bound to a 2D BaseMap"), Prepared.Materials[0].BaseTexture.IsEmpty());
	TestTrue(TEXT("Non-2D input diagnostic is explicit"), Prepared.Result.Issues.ContainsByPredicate([](const FREIssue& Issue) { return Issue.Code == TEXT("IncompatibleTextureShape"); }));
	TestEqual(TEXT("Other linear usage of the same source remains usable"), Prepared.Materials[0].MaskTexture, Logical);
	const auto* Kept = Prepared.Textures.FindByPredicate([&](const FREPreparedTexture& T) { return T.LogicalPath == Logical && T.bSRGB; });
	if (TestNotNull(TEXT("Existing texture retained independently"), Kept))
	{
		TestTrue(TEXT("Existing pixels are not decoded"), Kept->bReuseExisting && Kept->Image.RawData.IsEmpty());
		TestEqual(TEXT("Exact native shape survives reuse snapshot"), Kept->Shape, ERETextureShape::Texture2DArray);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureShapeStoredAssetsTest, "RE2UE.Acceptance.TextureShapes.StoredAssets", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureShapeStoredAssetsTest::RunTest(const FString&)
{
	const FString Manifest = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_TEXTURE_SHAPE_ASSETS"));
	FString Text;
	if (!TestTrue(TEXT("Read explicit stored-asset oracle"), FFileHelper::LoadFileToString(Text, *Manifest)))
	{
		return false;
	}
	TSharedPtr<FJsonObject> Oracle;
	if (!TestTrue(TEXT("Parse stored-asset oracle"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Oracle)))
	{
		return false;
	}
	if (!TestFalse(TEXT("Normal RHI required; NullRHI cannot prove GPU texture type"), GUsingNullRHI))
	{
		return false;
	}
	TArray<TSharedPtr<FJsonValue>> Rows;
	const auto& Samples = Oracle->GetArrayField(TEXT("samples"));
	TestTrue(TEXT("Nonempty acceptance collection"), Samples.Num() > 0);
	for (const auto& Value : Samples)
	{
		const auto& Sample = Value->AsObject();
		const FString Asset = Sample->GetStringField(TEXT("asset")), Shape = Sample->GetStringField(TEXT("shape"));
		auto* Texture = LoadObject<UTexture>(nullptr, *Asset);
		if (!TestNotNull(TEXT("Load stored native texture: ") + Asset, Texture))
		{
			continue;
		}
		const ERETextureShape ExpectedShape = Shape == TEXT("Texture2D") ? ERETextureShape::Texture2D : Shape == TEXT("Cube") ? ERETextureShape::Cube : Shape == TEXT("Volume") ? ERETextureShape::Volume : ERETextureShape::Texture2DArray;
		TestTrue(TEXT("Stored asset class: ") + Asset, Texture->GetClass() == RE2UE::TextureClass(ExpectedShape));
		const int32 Dxgi = Sample->GetNumberField(TEXT("dxgi"));
		TestEqual(TEXT("Stored raw-data compression policy"), bool(Texture->CompressionNone), ExpectedShape != ERETextureShape::Texture2D && (Dxgi == 28 || Dxgi == 29 || Dxgi == 49 || Dxgi == 61));
		FImage Image;
		if (!TestTrue(TEXT("Read stored source pixels: ") + Asset, Texture->Source.GetMipImage(Image, 0)))
		{
			continue;
		}
		FSHAHash Hash;
		FSHA1::HashBuffer(Image.RawData.GetData(), Image.RawData.Num(), Hash.Hash);
		const FString Pixels = Hash.ToString().ToLower();
		TestEqual(TEXT("Stored complete pixel hash: ") + Asset, Pixels, Sample->GetStringField(TEXT("pixels_sha1")));
		TestEqual(TEXT("Stored source width"), double(Image.SizeX), Sample->GetNumberField(TEXT("width")));
		TestEqual(TEXT("Stored source height"), double(Image.SizeY), Sample->GetNumberField(TEXT("height")));
		TestEqual(TEXT("Stored source slices"), double(Image.NumSlices), Sample->GetNumberField(TEXT("depth")) * Sample->GetNumberField(TEXT("images")));
		FAssetCompilingManager::Get().FinishAllCompilation();
		Texture->SetForceMipLevelsToBeResident(30.f);
		Texture->WaitForStreaming();
		FlushRenderingCommands();
		const auto* Resource = Texture->GetResource();
		if (!TestTrue(TEXT("GPU texture exists: ") + Asset, Resource && Resource->TextureRHI.IsValid()))
		{
			continue;
		}
		const auto& Desc = Resource->TextureRHI->GetDesc();
		const auto Dimension = ExpectedShape == ERETextureShape::Texture2D ? ETextureDimension::Texture2D
		                       : ExpectedShape == ERETextureShape::Cube     ? ETextureDimension::TextureCube
		                       : ExpectedShape == ERETextureShape::Volume ? ETextureDimension::Texture3D
		                                                                  : ETextureDimension::Texture2DArray;
		TestTrue(TEXT("Actual GPU dimension matches source: ") + Asset, Desc.Dimension == Dimension);
		TestEqual(TEXT("Actual GPU width"), double(Desc.Extent.X), Sample->GetNumberField(TEXT("width")));
		TestEqual(TEXT("Actual GPU height"), double(Desc.Extent.Y), Sample->GetNumberField(TEXT("height")));
		TestEqual(TEXT("Actual GPU depth"), double(Desc.Depth), Sample->GetNumberField(TEXT("depth")));
		TestEqual(TEXT("Actual GPU array layers"), double(Desc.ArraySize), ExpectedShape == ERETextureShape::Texture2DArray ? Sample->GetNumberField(TEXT("images")) : 1.0);
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("asset"), Asset);
		Row->SetStringField(TEXT("class"), Texture->GetClass()->GetName());
		Row->SetBoolField(TEXT("compression_none"), Texture->CompressionNone);
		Row->SetStringField(TEXT("pixels_sha1"), Pixels);
		Row->SetNumberField(TEXT("slices"), Image.NumSlices);
		Row->SetNumberField(TEXT("rhi_width"), Desc.Extent.X);
		Row->SetNumberField(TEXT("rhi_height"), Desc.Extent.Y);
		Row->SetNumberField(TEXT("rhi_depth"), Desc.Depth);
		Row->SetNumberField(TEXT("rhi_array_size"), Desc.ArraySize);
		Row->SetNumberField(TEXT("rhi_dimension"), int32(Desc.Dimension));
		Rows.Add(MakeShared<FJsonValueObject>(Row));
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetNumberField(TEXT("pid"), FPlatformProcess::GetCurrentProcessId());
	Report->SetArrayField(TEXT("assets"), Rows);
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Text));
	TestTrue(TEXT("Save stored/RHI texture evidence"), FFileHelper::SaveStringToFile(Text, *(Manifest + TEXT(".results.json"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRETextureOptionsTest, "RE2UE.ImportOptions.TexturePreparation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRETextureOptionsTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = Library.Game = TEXT("PRAGMATA");
	Library.Versions.Add(TEXT("TEX_VERSION"), TEXT("251111100"));
	FRESourceBinding Binding;
	Binding.LibraryId = Binding.Game = Library.Id;
	Binding.Platform = TEXT("stm");
	const FString Run = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Binding.Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("RE2UE/TextureOptions") / Run);
	const FString Directory = Binding.Root / TEXT("natives/stm");
	IFileManager::Get().MakeDirectory(*(Directory / TEXT("streaming")), true);
	FREAssetEntry Entry;
	Entry.Type = TEXT("tex");
	Entry.Path = Entry.Key = TEXT("test.tex");
	const FString File = Entry.Path + TEXT(".251111100");
	const auto Bytes = ShapeFixture(1, 1, 0);
	if (!FFileHelper::SaveArrayToFile(Bytes, *(Directory / File)) || !FFileHelper::SaveArrayToFile(Bytes, *(Directory / TEXT("streaming") / File))) return false;
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/TextureOptions_") + Run;
	Request.TextureOptions.bUseStreamingTextures = false;
	Request.TextureOptions.SRGBMode = ERESRGBMode::ForceSRGB;
	Request.TextureOptions.CompressionPreset = ERETextureCompressionPreset::Uncompressed;
	Request.TextureOptions.MipGenSettings = TMGS_NoMipmaps;
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true, nullptr, nullptr, FString(), false, EREMeshReadMode::Full, false, &Request);
	if (!TestEqual(TEXT("Prepared a single texture"), Prepared.Textures.Num(), 1)) return false;
	TestEqual(TEXT("Streaming disabled"), Prepared.Textures[0].UsedSource, Directory / File);
	TestTrue(TEXT("Forced color space reaches preparation"), Prepared.Textures[0].bSRGB);
	TSet<FString> Completed;
	auto Result = Prepared.Result;
	if (!TestTrue(TEXT("Write native texture with overrides"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result))) return false;
	auto* Texture = Cast<UTexture>(RE2UE::ExistingAsset(Result.MainAsset));
	if (!TestNotNull(TEXT("Color texture exists"), Texture)) return false;
	TestTrue(TEXT("Native sRGB"), Texture->SRGB);
	TestTrue(TEXT("Native uncompressed"), Texture->CompressionNone);
	TestTrue(TEXT("Native mip setting"), Texture->MipGenSettings == TMGS_NoMipmaps);
	TestEqual(TEXT("Color target naming"), Result.MainAsset, RE2UE::TextureTargetPackage(Request, Entry.Path, true));
	return true;
}
