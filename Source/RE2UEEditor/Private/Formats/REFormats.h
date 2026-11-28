#pragma once
#include "CoreMinimal.h"
#include "PixelFormat.h"

struct FREVertex
{
	FVector3f Position, Normal, Tangent;
	float TangentSign = 1;
	FVector2f UV[3];
	FColor Color = FColor::White;
	uint16 Bones[12] = {};
	float Weights[12] = {};
};

struct FRESubMesh
{
	int32 Material = 0, FirstVertex = 0, VertexCount = 0;
	int32 PartId = INDEX_NONE; // Actual ordinary-MESH group byte; never inferred from material.
	TArray<uint32> Indices;
};

struct FREBone
{
	FString Name;
	int32 Parent = -1;
	FMatrix44f Local;
};

struct FREMeshLOD
{
	TArray<FREVertex> Vertices;
	TArray<FRESubMesh> SubMeshes;
	int32 UVChannels = 1;
	bool bRecomputeTangents = false;
	bool bRecomputeNormals = false;
};

struct FREMesh
{
	TArray<FREMeshLOD> LODs;
	TArray<FString> Materials;
	TArray<FREBone> Bones;
	int32 SourceLODCount = 0;
	int32 ImplicitRootVertices = 0;
	bool bHasDedicatedShadow = false;
	// Prepared source default visibility. Raw readers leave this empty and retain every triangle.
	TMap<int32, bool> DefaultPartVisibility;
};

struct FREMaterial
{
	FString Name, Master;
	uint32 Flags = 0;
	TMap<FString, FString> Textures;
	TMap<FString, TArray<float>> Parameters;
	FString DefinitionSource;
};

enum class ERETextureShape : uint8
{
	Texture2D,
	Texture2DArray,
	Cube,
	Volume
};

struct FRETexture
{
	int32 Width = 0, Height = 0;
	int32 Depth = 1, Images = 1;
	ERETextureShape Shape = ERETextureShape::Texture2D;
	EPixelFormat Format = PF_Unknown;
	bool bSRGB = false;
	bool bSignedBC6 = false;
	TArray<uint8> Blocks;
};

enum class EREMeshReadMode : uint8
{
	Full,
	StaticThumbnail,
	DedicatedShadow,
	SkeletonPreview
};

namespace RE2UE
{
	// Reads the source hierarchy without loading material or texture dependencies. Call on a worker.
	bool ReadMeshSkeletonPreview(const FString& Source, FREMesh& Out, FString& Error);
	bool ReadMesh(TConstArrayView<uint8> Bytes, const FString& Source, FREMesh& Out, FString& Error, EREMeshReadMode Mode = EREMeshReadMode::Full, int32 MaxLODs = MAX_int32);
	bool ReadMply(TConstArrayView<uint8> Bytes, const FString& Source, FREMesh& Out, FString& Error, EREMeshReadMode Mode = EREMeshReadMode::Full, int32 MaxLODs = MAX_int32);
	bool ReadStmesh(TConstArrayView<uint8> Bytes, const FString& Source, FREMesh& Out, FString& Error, EREMeshReadMode Mode = EREMeshReadMode::Full, int32 MaxLODs = MAX_int32);
	bool ReadMdf(TConstArrayView<uint8> Bytes, const FString& Source, TArray<FREMaterial>& Out, FString& Error);
	bool ReadTex(TConstArrayView<uint8> Bytes, const FString& Source, FRETexture& Out, FString& Error, int32 PreviewSize = 0);
} // namespace RE2UE
