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
	Camera->ProjectionType = ECameraProjectionMode::Orthographic;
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
	const FRotator Rotation(-35, -135, 0);
	const FRotationMatrix Axes(Rotation);
	const double HalfWidth = FVector::DotProduct(Bounds.BoxExtent, Axes.GetUnitAxis(EAxis::Y).GetAbs());
	const double HalfHeight = FVector::DotProduct(Bounds.BoxExtent, Axes.GetUnitAxis(EAxis::Z).GetAbs());
	Camera->OrthoWidth = 2.2 * FMath::Max(HalfWidth, HalfHeight);
	Camera->SetWorldLocationAndRotation(Bounds.Origin - Rotation.Vector() * (2 * Bounds.SphereRadius + 10), Rotation);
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
				Color /= 1.f + Color.GetLuminance();
			}
			Color.A = Opacity;
			Pixels[Y * Size + X] = Color.ToFColorSRGB();
		}
	}
	return true;
}
