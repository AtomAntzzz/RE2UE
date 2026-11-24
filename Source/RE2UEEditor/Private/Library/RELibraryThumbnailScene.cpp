#include "RELibraryThumbnailScene.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureCube.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "UnrealClient.h"
#include "Materials/MaterialInterface.h"
#include "Components/DirectionalLightComponent.h"
#include "AssetCompilingManager.h"

FRELibraryThumbnailScene::FRELibraryThumbnailScene()
    : FPreviewScene(ConstructionValues().SetCreatePhysicsScene(false).SetTransactional(false)
                        .SetLightRotation(FRotator(-50, -120, 0)).SetLightBrightness(4.f).SetSkyBrightness(2.f))
{
	SetSkyCubemap(LoadObject<UTextureCube>(nullptr, TEXT("/Engine/EditorMaterials/AssetViewer/EpicQuadPanorama_CC+EV1.EpicQuadPanorama_CC+EV1")));
	auto* Fill = NewObject<UDirectionalLightComponent>();
	Fill->SetIntensity(1.5f);
	Fill->SetCastShadows(false);
	AddComponent(Fill, FTransform(FRotator(-25, 130, 0)));
	UpdateCaptureContents();
	Model = NewObject<UStaticMeshComponent>();
	Model->SetMobility(EComponentMobility::Movable);
	Model->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AddComponent(Model, FTransform::Identity);
	Camera = NewObject<USceneCaptureComponent2D>();
	Camera->bCaptureEveryFrame = false;
	Camera->bCaptureOnMovement = false;
	// NSACloud uses a 50 mm perspective lens on a 36 mm sensor.
	Camera->ProjectionType = ECameraProjectionMode::Perspective;
	Camera->FOVAngle = FMath::RadiansToDegrees(2.f * FMath::Atan(18.f / 50.f));
	Camera->bOverride_CustomNearClippingPlane = true;
	Camera->CaptureSource = SCS_SceneColorHDR; // alpha holds inverse opacity
	Camera->ShowFlags.SetFog(false);
	Camera->ShowFlags.SetAtmosphere(false);
	Camera->ShowFlags.SetMotionBlur(false);
	auto* Target = NewObject<UTextureRenderTarget2D>(Camera);
	Target->ClearColor = FLinearColor(0, 0, 0, 1);
	Target->InitCustomFormat(Size * 2, Size * 2, PF_FloatRGBA, true);
	Target->UpdateResourceImmediate();
	Camera->TextureTarget = Target;
	AddComponent(Camera, FTransform::Identity);
}

bool FRELibraryThumbnailScene::Render(UStaticMesh* Mesh, TArray<FColor>& Pixels)
{
	Model->SetStaticMesh(Mesh);
	const auto Bounds = Model->Bounds;
	// Convert Blender's camera helper (55, 0, 45) through the mesh import coordinate basis.
	const FRotator Rotation(-35, -45, 0);
	const double Distance = 1.7 * 2.0 * Bounds.BoxExtent.GetMax();
	// Keep the reference's 1 cm near plane, shortened for centimetre-scale items.
	Camera->CustomNearClippingPlane = FMath::Min(1.0, Distance * 0.1);
	Camera->SetWorldLocationAndRotation(Bounds.Origin - Rotation.Vector() * Distance, Rotation);
	GetWorld()->SendAllEndOfFrameUpdates();
	// The editor defers material shaders. Submit them before taking this single frame.
	UMaterialInterface::SubmitRemainingJobsForWorld(GetWorld(), EMaterialShaderPrecompileMode::Synchronous);
	FAssetCompilingManager::Get().FinishAllCompilation();
	Camera->CaptureScene();
	TArray<FFloat16Color> Samples;
	const bool bRead = Camera->TextureTarget->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Samples, FReadSurfaceDataFlags(RCM_MinMax));
	Model->SetStaticMesh(nullptr);
	if (!bRead) return false;

	// Average premultiplied HDR samples before converting to straight alpha for JP2.
	Pixels.SetNumUninitialized(Size * Size);
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const int32 I = (Y * Size * 2 + X) * 2;
			FLinearColor Color = (FLinearColor(Samples[I]) + FLinearColor(Samples[I + 1]) +
			    FLinearColor(Samples[I + Size * 2]) + FLinearColor(Samples[I + Size * 2 + 1])) * .25f;
			const float Opacity = FMath::Clamp(1.f - Color.A, 0.f, 1.f);
			if (Opacity > 0.f)
			{
				Color /= Opacity;
				// Approximate the reference's medium-high contrast in luminance before highlight roll-off.
				const float Luminance = FMath::Max(0.f, Color.GetLuminance());
				const float Contrast = FMath::Pow(Luminance / 0.30f, 0.25f);
				Color *= Contrast / (1.f + Luminance * Contrast);
			}
			Color.A = Opacity;
			// With the corresponding viewing direction, UE's screen right is Blender's screen left.
			Pixels[Y * Size + (Size - 1 - X)] = Color.ToFColorSRGB();
		}
	}
	return true;
}
