#pragma once

#include "PreviewScene.h"
#include "UObject/StrongObjectPtr.h"

class USceneCaptureComponent2D;
class UMaterialInstanceConstant;
struct FREMeshLOD;

// The library dialog shares one isolated studio across the batch.
class FRELibraryThumbnailScene : public FPreviewScene
{
public:
	static constexpr int32 Size = 256;
	FRELibraryThumbnailScene();
	static FVector ProjectOrthographic(const FVector& P);
	bool Render(UStaticMesh* Mesh, const FREMeshLOD& LOD, const FString& Source, TArray<FColor>& Pixels);

private:
	bool CapturePixels(TArray<FColor>& Pixels);
	bool AimAtLargestFace(const FREMeshLOD& LOD);
	UStaticMeshComponent* Model;
	USceneCaptureComponent2D* Camera;
	TStrongObjectPtr<UMaterialInstanceConstant> NeutralMaterial;
};
