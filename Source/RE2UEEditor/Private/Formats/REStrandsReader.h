#pragma once

#include "CoreMinimal.h"

struct FREStrandsData
{
	int32 Version = 0;
	int32 SourceLOD = INDEX_NONE;
	int32 NumSinglePointCurves = 0;
	TArray<int32> CurvePointCounts;
	TArray<int32> CurveGroupIds;
	TArray<FVector2f> CurveRootUVs;
	TArray<FVector3f> Positions; // RE model space, meters; consecutive points run from root to tip.
	TArray<float> PointWidths;   // Diameters in meters.
};

bool ReadREStrands(TConstArrayView<uint8> Bytes, const FString& Source, FREStrandsData& Out, FString& OutError);

bool ReadREStrandBinding(TConstArrayView<uint8> Bytes, const FString& Source, const FString& ExpectedMesh, FString& OutError);
