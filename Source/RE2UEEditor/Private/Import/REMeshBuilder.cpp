#include "REMeshBuilder.h"
#include "REBoneNames.h"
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

static void FillDescription(FMeshDescription& Description, const FREMesh& Mesh, const FREMeshLOD& LOD)
{
	FStaticMeshAttributes Attributes(Description);
	Attributes.Register();
	auto Positions = Attributes.GetVertexPositions();
	auto Normals = Attributes.GetVertexInstanceNormals();
	auto Tangents = Attributes.GetVertexInstanceTangents();
	auto Signs = Attributes.GetVertexInstanceBinormalSigns();
	auto Colors = Attributes.GetVertexInstanceColors();
	auto UVs = Attributes.GetVertexInstanceUVs();
	UVs.SetNumChannels(LOD.UVChannels);
	auto Slots = Attributes.GetPolygonGroupMaterialSlotNames();
	TArray<FVertexID> Vertices;
	Vertices.Reserve(LOD.Vertices.Num());
	for (const auto& V : LOD.Vertices)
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
	for (const auto& Sub : LOD.SubMeshes)
	{
		for (int32 I = 0; I < Sub.Indices.Num(); I += 3)
		{
			TArray<FVertexInstanceID, TInlineAllocator<3>> Corners;
			// UE computes geometric normals from cross(edge2,edge1); source uses the opposite winding.
			for (int32 C : {0, 2, 1})
			{
				uint32 Index = Sub.Indices[I + C];
				const auto& V = LOD.Vertices[Index];
				auto Id = Description.CreateVertexInstance(Vertices[Index]);
				Corners.Add(Id);
				Normals[Id] = RE2UE::ConvertDirectionToUE(V.Normal).GetSafeNormal();
				Tangents[Id] = RE2UE::ConvertDirectionToUE(V.Tangent).GetSafeNormal();
				Signs[Id] = -V.TangentSign;
				Colors[Id] = FVector4f(V.Color.R / 255.f, V.Color.G / 255.f, V.Color.B / 255.f, V.Color.A / 255.f);
				for (int32 UV = 0; UV < LOD.UVChannels; ++UV)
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
		Skeletal.Register(/*bKeepExistingAttribute=*/true);
		auto Weights = Skeletal.GetVertexSkinWeights();
		for (int32 I = 0; I < LOD.Vertices.Num(); ++I)
		{
			TArray<UE::AnimationCore::FBoneWeight, TInlineAllocator<12>> Values;
			for (int32 B = 0; B < UE_ARRAY_COUNT(LOD.Vertices[I].Weights); ++B)
			{
				if (LOD.Vertices[I].Weights[B] > 0)
				{
					Values.Emplace(LOD.Vertices[I].Bones[B], LOD.Vertices[I].Weights[B]);
				}
			}
			Weights.Set(Vertices[I], MakeArrayView(Values));
		}
		for (const auto& Bone : Mesh.Bones)
		{
			auto Id = Skeletal.CreateBone();
			Skeletal.GetBoneNames()[Id] = RE2UE::BoneNameToUE(Bone.Name);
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
	Asset->SetNumSourceModels(0);
	Asset->SetNumSourceModels(Mesh.LODs.Num());
	Asset->SetAutoComputeLODScreenSize(false);
	Asset->GetSectionInfoMap().Clear();
	Asset->GetOriginalSectionInfoMap().Clear();
	Asset->GetStaticMaterials().Reset();
	for (int32 I = 0; I < Materials.Num(); ++I)
	{
		Asset->GetStaticMaterials().Emplace(Materials[I], FName(Mesh.Materials[I]), FName(Mesh.Materials[I]));
	}
	for (int32 LODIndex = 0; LODIndex < Mesh.LODs.Num(); ++LODIndex)
	{
		const auto& LOD = Mesh.LODs[LODIndex];
		FMeshDescription Description;
		FillDescription(Description, Mesh, LOD);
		Asset->CreateMeshDescription(LODIndex, MoveTemp(Description));
		Asset->CommitMeshDescription(LODIndex);
		auto& Model = Asset->GetSourceModel(LODIndex);
		// RE distances are not UE projected screen sizes. Keep each authored LOD
		// and use editable, decreasing screen coverage thresholds.
		Model.ScreenSize = FMath::Pow(0.5f, LODIndex);
		Model.ReductionSettings.PercentTriangles = 1.f;
		Model.ReductionSettings.PercentVertices = 1.f;
		Model.ReductionSettings.BaseLODModel = LODIndex;
		Model.BuildSettings.bRecomputeNormals = LOD.bRecomputeNormals;
		Model.BuildSettings.bRecomputeTangents = LOD.bRecomputeTangents;
		Model.BuildSettings.bGenerateLightmapUVs = false;
		Model.BuildSettings.bRemoveDegenerates = false;
		Model.BuildSettings.bUseFullPrecisionUVs = true;
	}
	Asset->Build(true);
	FAssetCompilingManager::Get().FinishCompilationForObjects({Asset});
	if (!Asset->GetRenderData() || Asset->GetRenderData()->LODResources.Num() != Mesh.LODs.Num())
	{
		Error = TEXT("StaticMesh build did not produce all source LODs");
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
	TSet<FName> BoneNames;
	for (const auto& Bone : Mesh.Bones)
	{
		const FName Name = BoneNameToUE(Bone.Name);
		if (Name.IsNone() || BoneNames.Contains(Name))
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "InvalidUEBoneName", "Bone '{0}' becomes an empty or duplicate Unreal Engine bone name."), FText::FromString(Bone.Name)).ToString();
			return false;
		}
		BoneNames.Add(Name);
	}
	if (!bUpdateSkeleton)
	{
		const auto& Ref = Skeleton->GetReferenceSkeleton();
		bool bCompatible = Ref.GetRawBoneNum() == Mesh.Bones.Num();
		for (int32 I = 0; bCompatible && I < Mesh.Bones.Num(); ++I)
		{
			bCompatible =
			    Ref.GetBoneName(I) == BoneNameToUE(Mesh.Bones[I].Name) && Ref.GetParentIndex(I) == Mesh.Bones[I].Parent;
		}
		if (!bCompatible)
		{
			Error = TEXT("Existing Skeleton hierarchy differs; enable Override to update it");
			return false;
		}
	}
	Asset->PreEditChange(nullptr);
	Asset->SetNumSourceModels(0);
	Asset->SetNumSourceModels(Mesh.LODs.Num());
	Asset->GetImportedModel()->LODModels.Empty();
	Asset->GetRefSkeleton().Empty();
	{
		FReferenceSkeletonModifier Modifier(Asset->GetRefSkeleton(), Skeleton);
		for (const auto& Bone : Mesh.Bones)
		{
			Modifier.Add(FMeshBoneInfo(BoneNameToUE(Bone.Name), Bone.Name, Bone.Parent), ConvertBoneTransformToUE(Bone.Local));
		}
	}
	Asset->SetSkeleton(Skeleton);
	Asset->GetMaterials().Reset();
	for (int32 I = 0; I < Materials.Num(); ++I)
	{
		Asset->GetMaterials().Emplace(Materials[I], false, false, FName(Mesh.Materials[I]), FName(Mesh.Materials[I]));
	}
	for (int32 LODIndex = 0; LODIndex < Mesh.LODs.Num(); ++LODIndex)
	{
		const auto& LOD = Mesh.LODs[LODIndex];
		Asset->GetImportedModel()->LODModels.Add(new FSkeletalMeshLODModel());
		FMeshDescription Description;
		FillDescription(Description, Mesh, LOD);
		Asset->CreateMeshDescription(LODIndex, MoveTemp(Description));
		Asset->CommitMeshDescription(LODIndex);
		auto* LODInfo = Asset->GetLODInfo(LODIndex);
		LODInfo->ScreenSize = FMath::Pow(0.5f, LODIndex);
		LODInfo->ReductionSettings.BaseLOD = LODIndex;
		LODInfo->ReductionSettings.NumOfTrianglesPercentage = 1.f;
		LODInfo->ReductionSettings.NumOfVertPercentage = 1.f;
		LODInfo->ReductionSettings.MaxBonesPerVertex = UE_ARRAY_COUNT(LOD.Vertices[0].Weights);
		LODInfo->BuildSettings.bRecomputeNormals = LOD.bRecomputeNormals;
		LODInfo->BuildSettings.bRecomputeTangents = LOD.bRecomputeTangents;
		LODInfo->BuildSettings.bRemoveDegenerates = false;
		LODInfo->BuildSettings.bUseFullPrecisionUVs = true;
	}
	FBox Box(ForceInit);
	for (const auto& V : Mesh.LODs[0].Vertices)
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
	if (!Asset->GetResourceForRendering() || Asset->GetResourceForRendering()->LODRenderData.Num() != Mesh.LODs.Num())
	{
		Error = TEXT("SkeletalMesh build did not produce all source LODs");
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
