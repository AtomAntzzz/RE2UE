#pragma once
#include "CoreMinimal.h"
#include "Formats/REGroomPhysics.h"

struct FRESceneMesh
{
	FString Mesh, Material;
	bool bVisible = true, bSharedSkeleton = false;
	FString Strands, GroomMaterial;
	TMap<FName, float> GroomShading;
	FREGroomPhysics GroomPhysics;
};

enum class ERESceneLightType : uint8
{
	Point,
	Spot,
	ProjectionSpot,
	Directional,
	Area
};
struct FRESceneLight
{
	ERESceneLightType Type = ERESceneLightType::Point;
	FLinearColor Color = FLinearColor::White;
	// UE coordinates and centimeters. DD2 v26 is interpreted as a world-space sun direction (approximation).
	FVector Direction = FVector::DownVector;
	float Intensity = 0, Temperature = 6500, BounceIntensity = 1, SpecularScale = 1;
	float Range = 0, SourceRadius = 0, SourceLength = 0, Cone = 0, Spread = 0, SourceAngle = 0;
	int32 Unit = 2; // DD2 LightPowerUnitType: Lumen=0, Candela=1, None=2 (not UE enum order).
	bool bEnabled = true, bTemperature = false, bShadow = false;
};

struct FRESceneNode
{
	FString Name, Guid, NestedScene;
	int32 Parent = INDEX_NONE;
	FTransform LocalTransform;
	bool bFolder = false, bVisible = true, bAbsoluteScale = false;
	TArray<FRESceneMesh> Meshes;
	TArray<FString> EnabledChains;
	bool bExternalChainTarget = false;
	TArray<FRESceneLight> Lights;
};

struct FREScene
{
	TArray<FRESceneNode> Nodes;
	TMap<FString, int32> UnsupportedComponents;
	TArray<FString> PreservedRecords; // Source, instance ID, type, CRC, exact serialized bytes (tab-separated).
	TArray<FString> Diagnostics;
};

namespace RE2UE
{
	bool ReadScene(TConstArrayView<uint8> Bytes, const FString& Source, FREScene& Out, FString& Error, const TAtomic<bool>* Cancel = nullptr, bool bRE9 = false);
}
