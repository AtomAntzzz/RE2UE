#include "AssetCompilingManager.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "HAL/PlatformMisc.h"
#include "ImageCore.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/SecureHash.h"
#include "RenderingThread.h"
#include "RHIGPUReadback.h"
#include "Serialization/JsonSerializer.h"
#include "TextureResource.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREDmc5FloatTextureTest, "RE2UE.DMC5.Textures.StoredFloat32", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREDmc5FloatTextureTest::RunTest(const FString&)
{
	const FString File = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_DMC5_FLOAT_TEXTURES"));
	FString Text;
	TArray<TSharedPtr<FJsonValue>> Samples;
	if (!TestTrue(TEXT("Read the independent source pixel manifest"), FFileHelper::LoadFileToString(Text, *File) &&
	    FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Samples)) ||
	    !TestEqual(TEXT("All original build 24901913 RGBA32F files"), Samples.Num(), 4) ||
	    !TestFalse(TEXT("Real RHI required"), GUsingNullRHI))
	{
		return false;
	}
	for (const auto& Value : Samples)
	{
		const auto& Row = Value->AsObject();
		const FString Asset = Row->GetStringField(TEXT("asset"));
		auto* Texture = LoadObject<UTexture2D>(nullptr, *Asset);
		if (!TestNotNull(Asset, Texture)) continue;
		FImage Image;
		if (!TestTrue(TEXT("Read stored source mip"), Texture->Source.GetMipImage(Image, 0))) continue;
		TestTrue(TEXT("Native RGBA32F source"), Image.Format == ERawImageFormat::RGBA32F);
		TestFalse(TEXT("Stored as linear data"), bool(Texture->SRGB));
		TestTrue(TEXT("Full precision HDR setting"), Texture->CompressionSettings == TC_HDR_F32);
		const auto Expected = Row->GetStringField(TEXT("pixels_sha1"));
		FSHAHash Hash;
		FSHA1::HashBuffer(Image.RawData.GetData(), Image.RawData.Num(), Hash.Hash);
		TestEqual(Asset + TEXT(" stored pixel hash"), Hash.ToString().ToLower(), Expected);

		FAssetCompilingManager::Get().FinishAllCompilation();
		Texture->SetForceMipLevelsToBeResident(30.f);
		Texture->WaitForStreaming();
		FlushRenderingCommands();
		const auto* Resource = Texture->GetResource();
		if (!TestTrue(TEXT("GPU texture is resident"), Resource && Resource->TextureRHI.IsValid())) continue;
		const FTextureRHIRef RHI = Resource->TextureRHI;
		const auto& Desc = RHI->GetDesc();
		if (!TestTrue(TEXT("GPU holds the full floating-point image"), Desc.Format == PF_A32B32G32R32F &&
		    Desc.Extent.X == Row->GetIntegerField(TEXT("width")) && Desc.Extent.Y == Row->GetIntegerField(TEXT("height"))))
		{
			continue;
		}
		const FIntPoint Size = Desc.Extent;
		FSHAHash GPUHash;
		ENQUEUE_RENDER_COMMAND(ReadDmc5FloatTexture)([RHI, Size, &GPUHash](FRHICommandListImmediate& Cmd)
		{
			FRHIGPUTextureReadback Readback(TEXT("Dmc5FloatTexture"));
			Readback.EnqueueCopy(Cmd, RHI, FResolveRect(0, 0, Size.X, Size.Y));
			// This synchronous acceptance test must submit the copy before the CPU reads it.
			Cmd.SubmitAndBlockUntilGPUIdle();
			int32 PitchPixels = 0;
			auto* Pixels = static_cast<const uint8*>(Readback.Lock(PitchPixels));
			FSHA1 Digest;
			for (int32 Y = 0; Y < Size.Y; ++Y)
			{
				Digest.Update(Pixels + int64(Y) * PitchPixels * sizeof(FLinearColor), Size.X * sizeof(FLinearColor));
			}
			Digest.Final();
			Digest.GetHash(GPUHash.Hash);
			Readback.Unlock();
		});
		FlushRenderingCommands();
		TestEqual(Asset + TEXT(" exact D3D12 readback"), GPUHash.ToString().ToLower(), Expected);
		AddInfo(FString::Printf(TEXT("%s %dx%d source=%s gpu=%s"), *Asset, Size.X, Size.Y, *Hash.ToString(), *GPUHash.ToString()));
	}
	return true;
}
