#include "REMeshBuilder.h"
#include "RECoordinates.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "ReferenceSkeleton.h"
#include "StaticMeshAttributes.h"
#include "SkeletalMeshAttributes.h"
#include "BoneWeights.h"
#include "AssetCompilingManager.h"
#include "EditorFramework/AssetImportData.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"

static void FillDescription(FMeshDescription& Description, const FREMesh& Mesh)
{
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	auto Positions = Attributes.GetVertexPositions();
	auto Normals = Attributes.GetVertexInstanceNormals();
	auto Tangents = Attributes.GetVertexInstanceTangents();
	auto Signs = Attributes.GetVertexInstanceBinormalSigns();
	auto Colors = Attributes.GetVertexInstanceColors();
	auto UVs = Attributes.GetVertexInstanceUVs();
	UVs.SetNumChannels(Mesh.UVChannels);
	auto Slots = Attributes.GetPolygonGroupMaterialSlotNames();
	TArray<FVertexID> Vertices;
	Vertices.Reserve(Mesh.Vertices.Num());
	for (const auto& V : Mesh.Vertices)
	{
		const auto Id = Description.CreateVertex();
		Positions[Id] = RE2UE::ConvertPositionToUE(V.Position);
		Vertices.Add(Id);
	}
	TArray<FPolygonGroupID> Groups;
	for (const auto& Name : Mesh.Materials)
	{
		const auto Id = Description.CreatePolygonGroup();
		Slots[Id] = FName(Name);
		Groups.Add(Id);
	}
	for (const auto& Sub : Mesh.SubMeshes)
	{
		for (int32 I = 0; I < Sub.Indices.Num(); I += 3)
		{
			TArray<FVertexInstanceID, TInlineAllocator<3>> Corners;
			// UE computes geometric normals from cross(edge2,edge1); source uses the opposite winding.
			for (int32 C : {0, 2, 1})
			{
				uint32 Index = Sub.Indices[I + C];
				const auto& V = Mesh.Vertices[Index];
				auto Id = Description.CreateVertexInstance(Vertices[Index]);
				Corners.Add(Id);
				Normals[Id] = RE2UE::ConvertDirectionToUE(V.Normal).GetSafeNormal();
				Tangents[Id] = RE2UE::ConvertDirectionToUE(V.Tangent).GetSafeNormal();
				Signs[Id] = -V.TangentSign;
				Colors[Id] = FVector4f(V.Color.R / 255.f, V.Color.G / 255.f, V.Color.B / 255.f, V.Color.A / 255.f);
				for (int32 UV = 0; UV < Mesh.UVChannels; ++UV)
				{
					UVs.Set(Id, UV, V.UV[UV]);
				}
			}
			Description.CreatePolygon(Groups[Sub.Material], Corners);
		}
	}
	if (!Mesh.Bones.IsEmpty())
	{
		FSkeletalMeshAttributes Skeletal(Description);
		Skeletal.Register();
		auto Weights = Skeletal.GetVertexSkinWeights();
		for (int32 I = 0; I < Mesh.Vertices.Num(); ++I)
		{
			TArray<UE::AnimationCore::FBoneWeight, TInlineAllocator<8>> Values;
			for (int32 B = 0; B < 8; ++B)
			{
				if (Mesh.Vertices[I].Weights[B] > 0)
				{
					Values.Emplace(Mesh.Vertices[I].Bones[B], Mesh.Vertices[I].Weights[B]);
				}
			}
			Weights.Set(Vertices[I], MakeArrayView(Values));
		}
		for (const auto& Bone : Mesh.Bones)
		{
			auto Id = Skeletal.CreateBone();
			Skeletal.GetBoneNames()[Id] = FName(Bone.Name);
			Skeletal.GetBoneParentIndices()[Id] = Bone.Parent;
			Skeletal.GetBonePoses()[Id] = RE2UE::ConvertBoneTransformToUE(Bone.Local);
		}
	}
}

bool RE2UE::BuildStatic(UStaticMesh* Asset,
    const FREMesh& Mesh,
    const TArray<UMaterialInterface*>& Materials,
    const FString& Source,
    FString& Error)
{
	Asset->PreEditChange(nullptr);
	Asset->SetNumSourceModels(1);
	FMeshDescription Description;
	FillDescription(Description, Mesh);
	Asset->CreateMeshDescription(0, MoveTemp(Description));
	Asset->CommitMeshDescription(0);
	Asset->GetStaticMaterials().Reset();
	for (int32 I = 0; I < Materials.Num(); ++I)
	{
		Asset->GetStaticMaterials().Emplace(Materials[I], FName(Mesh.Materials[I]), FName(Mesh.Materials[I]));
	}
	auto& Settings = Asset->GetSourceModel(0).BuildSettings;
	Settings.bRecomputeNormals = false;
	Settings.bRecomputeTangents = Mesh.bRecomputeTangents;
	Settings.bGenerateLightmapUVs = false;
	Settings.bRemoveDegenerates = false;
	Settings.bUseFullPrecisionUVs = true;
	Asset->Build(true);
	FAssetCompilingManager::Get().FinishCompilationForObjects({Asset});
	if (!Asset->GetRenderData() || Asset->GetRenderData()->LODResources.IsEmpty())
	{
		Error = TEXT("StaticMesh build produced no render data");
		return false;
	}
	if (!Asset->GetAssetImportData())
	{
		Asset->SetAssetImportData(NewObject<UAssetImportData>(Asset));
	}
	Asset->GetAssetImportData()->Update(Source);
	Asset->MarkPackageDirty();
	return true;
}

bool RE2UE::BuildSkeletal(USkeletalMesh* Asset,
    USkeleton* Skeleton,
    const FREMesh& Mesh,
    const TArray<UMaterialInterface*>& Materials,
    const FString& Source,
    FString& Error,
    bool bUpdateSkeleton)
{
	if (!bUpdateSkeleton)
	{
		const auto& Ref = Skeleton->GetReferenceSkeleton();
		bool bCompatible = Ref.GetRawBoneNum() == Mesh.Bones.Num();
		for (int32 I = 0; bCompatible && I < Mesh.Bones.Num(); ++I)
		{
			bCompatible =
			    Ref.GetBoneName(I) == FName(Mesh.Bones[I].Name) && Ref.GetParentIndex(I) == Mesh.Bones[I].Parent;
		}
		if (!bCompatible)
		{
			Error = TEXT("Existing Skeleton hierarchy differs; enable Override to update it");
			return false;
		}
	}
	Asset->PreEditChange(nullptr);
	Asset->SetNumSourceModels(1);
	Asset->GetImportedModel()->LODModels.Empty();
	Asset->GetImportedModel()->LODModels.Add(new FSkeletalMeshLODModel());
	Asset->GetRefSkeleton().Empty();
	{
		FReferenceSkeletonModifier Modifier(Asset->GetRefSkeleton(), Skeleton);
		for (const auto& Bone : Mesh.Bones)
		{
			Modifier.Add(FMeshBoneInfo(FName(Bone.Name), Bone.Name, Bone.Parent), ConvertBoneTransformToUE(Bone.Local));
		}
	}
	Asset->SetSkeleton(Skeleton);
	Asset->GetMaterials().Reset();
	for (int32 I = 0; I < Materials.Num(); ++I)
	{
		Asset->GetMaterials().Emplace(Materials[I], false, false, FName(Mesh.Materials[I]), FName(Mesh.Materials[I]));
	}
	FMeshDescription Description;
	FillDescription(Description, Mesh);
	Asset->CreateMeshDescription(0, MoveTemp(Description));
	Asset->CommitMeshDescription(0);
	auto* LODInfo = Asset->GetLODInfo(0);
	LODInfo->ReductionSettings.NumOfTrianglesPercentage = 1.f;
	LODInfo->ReductionSettings.NumOfVertPercentage = 1.f;
	LODInfo->ReductionSettings.MaxBonesPerVertex = 8;
	LODInfo->BuildSettings.bRecomputeNormals = false;
	LODInfo->BuildSettings.bRecomputeTangents = Mesh.bRecomputeTangents;
	LODInfo->BuildSettings.bRemoveDegenerates = false;
	LODInfo->BuildSettings.bUseFullPrecisionUVs = true;
	FBox Box(ForceInit);
	for (const auto& V : Mesh.Vertices)
	{
		Box += FVector(ConvertPositionToUE(V.Position));
	}
	Asset->SetImportedBounds(FBoxSphereBounds(Box));
	Asset->SetHasVertexColors(true);
	Asset->GetRefBasesInvMatrix().Reset();
	Asset->CalculateInvRefMatrices();
	Asset->InvalidateDeriveDataCacheGUID();
	Asset->Build();
	FAssetCompilingManager::Get().FinishCompilationForObjects({Asset});
	if (!Asset->GetResourceForRendering() || Asset->GetResourceForRendering()->LODRenderData.IsEmpty())
	{
		Error = TEXT("SkeletalMesh build produced no render data");
		return false;
	}
	if (bUpdateSkeleton && !Skeleton->RecreateBoneTree(Asset))
	{
		Error = TEXT("Skeleton rejected bone hierarchy");
		return false;
	}
	if (!Asset->GetAssetImportData())
	{
		Asset->SetAssetImportData(NewObject<UAssetImportData>(Asset));
	}
	Asset->GetAssetImportData()->Update(Source);
	Asset->MarkPackageDirty();
	if (bUpdateSkeleton)
	{
		Skeleton->MarkPackageDirty();
	}
	return true;
}
