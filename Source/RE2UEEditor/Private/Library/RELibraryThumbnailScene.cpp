#include "RELibraryThumbnailScene.h"
#include "RE2UELog.h"
#include "Import/REMaterialRoute.h"
#include "Import/RECoordinates.h"
#include "Formats/REFormats.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/ScopeExit.h"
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

namespace
{
// NSACloud rotates the camera's local +Z offset by Blender Euler (55, 0, 45).
// RE (x,y,z) becomes Blender (x,-z,y), so Blender -> UE is (x,-y,z).
// The camera is on the +X,+Y side in UE, looking back toward the mesh.
const FRotator ReferenceView(-35, -135, 0);
}

FVector FRELibraryThumbnailScene::ProjectOrthographic(const FVector& P)
{
	static const FQuat CameraAxes = ReferenceView.Quaternion();
	const FVector Local = CameraAxes.UnrotateVector(P);
	// Image axes are right and down. Larger depth is closer to the camera.
	return FVector(Local.Y, -Local.Z, -Local.X);
}

FRELibraryThumbnailScene::FRELibraryThumbnailScene()
    : FPreviewScene(ConstructionValues().SetCreatePhysicsScene(false).SetTransactional(false)
                        .SetLightRotation(FRotator(-50, -60, 0)).SetLightBrightness(4.f).SetSkyBrightness(2.f))
{
	SetSkyCubemap(LoadObject<UTextureCube>(nullptr, TEXT("/Engine/EditorMaterials/AssetViewer/EpicQuadPanorama_CC+EV1.EpicQuadPanorama_CC+EV1")));
	auto* Fill = NewObject<UDirectionalLightComponent>();
	Fill->SetIntensity(1.5f);
	Fill->SetCastShadows(false);
	AddComponent(Fill, FTransform(FRotator(-25, 50, 0)));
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

bool FRELibraryThumbnailScene::Render(UStaticMesh* Mesh, const FREMeshLOD& LOD, const FString& Source, TArray<FColor>& Pixels)
{
	Model->SetStaticMesh(Mesh);
	ON_SCOPE_EXIT { Model->SetStaticMesh(nullptr); };
	const auto Bounds = Model->Bounds;
	const double Distance = 1.7 * 2.0 * Bounds.BoxExtent.GetMax();
	// Keep the reference's 1 cm near plane, shortened for centimetre-scale items.
	Camera->CustomNearClippingPlane = FMath::Min(1.0, Distance * 0.1);
	auto Aim = [&](const FRotator& View)
	{
		Camera->SetWorldLocationAndRotation(Bounds.Origin - View.Vector() * Distance, View);
	};
	auto IsVisible = [&Pixels] { return Pixels.ContainsByPredicate([](FColor Pixel) { return Pixel.A != 0; }); };
	Aim(ReferenceView);
	if (!CapturePixels(Pixels)) return false;
	if (IsVisible()) return true;

	// A single-sided surface can be entirely back-facing in the reference view.
	Aim(FRotator(-ReferenceView.Pitch, ReferenceView.Yaw + 180, 0));
	if (!CapturePixels(Pixels)) return false;
	if (IsVisible())
	{
		UE_LOG(LogRE2UE, Display, TEXT("Thumbnail used opposite view after transparent capture: %s"), *Source);
		return true;
	}

	// Decals and additive effects can remain invisible on an isolated mesh from either side.
	if (!NeutralMaterial.IsValid())
	{
		auto* Parent = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		if (!Parent) return false;
		NeutralMaterial.Reset(NewObject<UMaterialInstanceConstant>(GetTransientPackage(), NAME_None, RF_Transient));
		RE2UE::FREMaterialRoute Route;
		Route.bTwoSided = true;
		RE2UE::ApplyMaterialRoute(NeutralMaterial.Get(), Parent, Route);
	}
	ON_SCOPE_EXIT { Model->EmptyOverrideMaterials(); };
	auto ApplyNeutralMaterial = [&]()
	{
		for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			Model->SetMaterial(Slot, NeutralMaterial.Get());
		}
	};
	ApplyNeutralMaterial();
	Aim(ReferenceView);
	if (!CapturePixels(Pixels)) return false;
	if (IsVisible())
	{
		UE_LOG(LogRE2UE, Display, TEXT("Thumbnail used opaque two-sided material after both original-material views were transparent: %s"), *Source);
		return true;
	}

	// Opposing camera directions both see an edge-on plane as a line.
	if (!AimAtLargestFace(LOD)) return false;
	Model->EmptyOverrideMaterials();
	if (!CapturePixels(Pixels)) return false;
	if (IsVisible())
	{
		UE_LOG(LogRE2UE, Display, TEXT("Thumbnail used face-on view with original materials: %s"), *Source);
		return true;
	}
	ApplyNeutralMaterial();
	if (!CapturePixels(Pixels) || !IsVisible()) return false;
	UE_LOG(LogRE2UE, Display, TEXT("Thumbnail used face-on view with opaque two-sided material: %s"), *Source);
	return true;
}

bool FRELibraryThumbnailScene::AimAtLargestFace(const FREMeshLOD& LOD)
{
	auto Position = [&](uint32 Index) { return FVector(RE2UE::ConvertPositionToUE(LOD.Vertices[Index].Position)); };
	FVector Normal = FVector::ZeroVector;
	for (const FRESubMesh& Sub : LOD.SubMeshes)
	{
		for (int32 I = 0; I < Sub.Indices.Num(); I += 3)
		{
			const FVector A = Position(Sub.Indices[I]);
			const FVector Face = FVector::CrossProduct(Position(Sub.Indices[I + 2]) - A, Position(Sub.Indices[I + 1]) - A);
			if (Face.SizeSquared() > Normal.SizeSquared()) Normal = Face;
		}
	}
	if (Normal.IsZero()) return false;
	const FRotator View = (-Normal).Rotation();
	const FQuat Axes = View.Quaternion();
	const FVector Center = Model->Bounds.Origin;
	const double FrameSlope = 0.9 * FMath::Tan(FMath::DegreesToRadians(Camera->FOVAngle * 0.5));
	double Distance = 0.0;
	for (const FREVertex& Vertex : LOD.Vertices)
	{
		const FVector P = Axes.UnrotateVector(FVector(RE2UE::ConvertPositionToUE(Vertex.Position)) - Center);
		// At depth Distance + P.X, both image axes must fit in 90% of the square frame.
		Distance = FMath::Max(Distance, FMath::Max(FMath::Abs(P.Y), FMath::Abs(P.Z)) / FrameSlope - P.X);
	}
	Camera->CustomNearClippingPlane = FMath::Min(1.0, Distance * 0.1);
	Camera->SetWorldLocationAndRotation(Center - View.Vector() * Distance, View);
	return true;
}

bool FRELibraryThumbnailScene::CapturePixels(TArray<FColor>& Pixels)
{
	GetWorld()->SendAllEndOfFrameUpdates();
	// The editor defers material shaders. Submit them before taking this single frame.
	UMaterialInterface::SubmitRemainingJobsForWorld(GetWorld(), EMaterialShaderPrecompileMode::Synchronous);
	FAssetCompilingManager::Get().FinishAllCompilation();
	Camera->CaptureScene();
	TArray<FFloat16Color> Samples;
	const bool bRead = Camera->TextureTarget->GameThread_GetRenderTargetResource()->ReadFloat16Pixels(Samples, FReadSurfaceDataFlags(RCM_MinMax));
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
			Pixels[Y * Size + X] = Color.ToFColorSRGB();
		}
	}
	return true;
}
