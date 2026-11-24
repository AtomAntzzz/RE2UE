#pragma once

#include "PreviewScene.h"
#include "UObject/StrongObjectPtr.h"

class USceneCaptureComponent2D;
class UMaterialInstanceConstant;

// The library dialog shares one isolated studio across the batch.
class FRELibraryThumbnailScene : public FPreviewScene
{
public:
	static constexpr int32 Size = 256;
	FRELibraryThumbnailScene();
	bool Render(UStaticMesh* Mesh, const FString& Source, TArray<FColor>& Pixels);

private:
	bool CapturePixels(TArray<FColor>& Pixels);
	UStaticMeshComponent* Model;
	USceneCaptureComponent2D* Camera;
	TStrongObjectPtr<UMaterialInstanceConstant> NeutralMaterial;
};
