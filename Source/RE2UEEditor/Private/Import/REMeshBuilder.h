#pragma once
#include "Formats/REFormats.h"
#include "REModelImportSettings.h"
class UStaticMesh;
class USkeletalMesh;
class USkeleton;
class UMaterialInterface;

namespace RE2UE
{
	void BuildThumbnailMesh(UStaticMesh* Asset, const FREMesh& Mesh, const TArray<UMaterialInterface*>& Materials);
	bool BuildStatic(UStaticMesh* Asset,
	    const FREMesh& Mesh,
	    const TArray<UMaterialInterface*>& Materials,
	    const FString& Source,
	    FString& Error,
	    const FREMeshImportSettings& Settings = {});
	bool CheckMeshSkeleton(const FREMesh& Mesh, const USkeleton& Skeleton, FString& Error);
	bool BuildSkeletal(USkeletalMesh* Asset,
	    USkeleton* Skeleton,
	    const FREMesh& Mesh,
	    const TArray<UMaterialInterface*>& Materials,
	    const FString& Source,
	    FString& Error,
	    bool bUpdateSkeleton = true,
	    const FREMeshImportSettings& Settings = {});
} // namespace RE2UE
