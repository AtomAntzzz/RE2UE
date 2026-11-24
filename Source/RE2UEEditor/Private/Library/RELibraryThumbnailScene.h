#pragma once

#include "PreviewScene.h"

class USceneCaptureComponent2D;

// The library dialog shares one isolated studio across the batch.
class FRELibraryThumbnailScene : public FPreviewScene
{
public:
	static constexpr int32 Size = 256;
	FRELibraryThumbnailScene();
	bool Render(UStaticMesh* Mesh, TArray<FColor>& Pixels);

private:
	UStaticMeshComponent* Model;
	USceneCaptureComponent2D* Camera;
};
