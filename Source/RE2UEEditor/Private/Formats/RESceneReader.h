#pragma once
#include "CoreMinimal.h"

struct FRESceneMesh
{
	FString Mesh, Material;
	bool bVisible = true;
};

struct FRESceneNode
{
	FString Name, Guid, NestedScene;
	int32 Parent = INDEX_NONE;
	FTransform LocalTransform;
	bool bFolder = false, bVisible = true, bAbsoluteScale = false;
	TArray<FRESceneMesh> Meshes;
};

struct FREScene
{
	TArray<FRESceneNode> Nodes;
	TMap<FString, int32> UnsupportedComponents;
	TArray<FString> Diagnostics;
};

namespace RE2UE
{
	bool ReadScene(TConstArrayView<uint8> Bytes, const FString& Source, FREScene& Out, FString& Error);
}
