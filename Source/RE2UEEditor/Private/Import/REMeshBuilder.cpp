#include "REMeshBuilder.h"
#include "REBoneNames.h"
#include "RECoordinates.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "ReferenceSkeleton.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshOperations.h"
#include "SkeletalMeshAttributes.h"
#include "BoneWeights.h"
#include "AssetCompilingManager.h"
#include "EditorFramework/AssetImportData.h"
#include "Rendering/SkeletalMeshModel.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"

static uint64 PartMaterialKey(const FRESubMesh& Sub)
{
	return (uint64(uint32(Sub.PartId)) << 32) | uint32(Sub.Material);
}

static void FillDescription(FMeshDescription& Description,
    const FREMesh& Mesh,
    const FREMeshLOD& LOD,
    const TArray<FString>& SlotNames,
    const TMap<uint64, int32>* PartSlots = nullptr,
    EREVertexColorOption VertexColors = EREVertexColorOption::Import)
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
	for (const auto& Name : SlotNames)
	{
		const auto Id = Description.CreatePolygonGroup();
		Slots[Id] = FName(Name);
		Groups.Add(Id);
	}
	for (const auto& Sub : LOD.SubMeshes)
	{
		const int32 Slot = PartSlots ? PartSlots->FindChecked(PartMaterialKey(Sub)) : Sub.Material;
		const FPolygonGroupID Group = Groups[Slot];
		for (int32 I = 0; I < Sub.Indices.Num(); I += 3)
		{
			TArray<FVertexInstanceID, TInlineAllocator<3>> Corners;
			// The reflected basis makes source order front-facing in UE.
			for (int32 C = 0; C < 3; ++C)
			{
				uint32 Index = Sub.Indices[I + C];
				const auto& V = LOD.Vertices[Index];
				auto Id = Description.CreateVertexInstance(Vertices[Index]);
				Corners.Add(Id);
				Normals[Id] = RE2UE::ConvertDirectionToUE(V.Normal).GetSafeNormal();
				Tangents[Id] = RE2UE::ConvertDirectionToUE(V.Tangent).GetSafeNormal();
				// RE encodes the opposite UV-V direction. The basis reflection cancels that sign change.
				Signs[Id] = V.TangentSign;
				Colors[Id] = VertexColors == EREVertexColorOption::Import ? FVector4f(V.Color.R / 255.f, V.Color.G / 255.f, V.Color.B / 255.f, V.Color.A / 255.f) : FVector4f(1.f, 1.f, 1.f, 1.f);
				for (int32 UV = 0; UV < LOD.UVChannels; ++UV)
				{
					UVs.Set(Id, UV, V.UV[UV]);
				}
			}
			Description.CreatePolygon(Group, Corners);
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

static void AddStaticMeshMaterials(UStaticMesh* Asset, const TArray<FString>& SlotNames, const TArray<UMaterialInterface*>& Materials)
{
	for (int32 I = 0; I < Materials.Num(); ++I)
	{
		const FName Slot(SlotNames[I]);
		Asset->GetStaticMaterials().Emplace(Materials[I], Slot, Slot);
	}
}

void RE2UE::BuildThumbnailMesh(UStaticMesh* Asset, const FREMesh& Mesh, const TArray<UMaterialInterface*>& Materials)
{
	const auto& LOD = Mesh.LODs[0];
	FMeshDescription Description;
	FillDescription(Description, Mesh, LOD, Mesh.Materials);
	if (LOD.bRecomputeNormals || LOD.bRecomputeTangents)
	{
		FStaticMeshOperations::ComputeTriangleTangentsAndNormals(Description);
		const auto Flags = LOD.bRecomputeNormals ? EComputeNTBsFlags::Normals : EComputeNTBsFlags::Tangents;
		FStaticMeshOperations::ComputeTangentsAndNormals(Description, Flags | EComputeNTBsFlags::UseMikkTSpace);
	}
	AddStaticMeshMaterials(Asset, Mesh.Materials, Materials);
	// Only render buffers are needed for a one-frame transient mesh.
	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bFastBuild = true;
	Params.bCommitMeshDescription = false;
	Params.bMarkPackageDirty = false;
	Asset->BuildFromMeshDescriptions({&Description}, Params);
}

bool RE2UE::BuildStatic(UStaticMesh* Asset,
    const FREMesh& Mesh,
    const TArray<UMaterialInterface*>& Materials,
    const FString& Source,
    FString& Error,
    const FREMeshImportSettings& Settings)
{
	Asset->PreEditChange(nullptr);
	Asset->SetNumSourceModels(0);
	Asset->SetNumSourceModels(Mesh.LODs.Num());
	Asset->SetAutoComputeLODScreenSize(Settings.bAutoComputeLODScreenSize);
	Asset->GetSectionInfoMap().Clear();
	Asset->GetOriginalSectionInfoMap().Clear();
	Asset->GetStaticMaterials().Reset();
	AddStaticMeshMaterials(Asset, Mesh.Materials, Materials);
	for (int32 LODIndex = 0; LODIndex < Mesh.LODs.Num(); ++LODIndex)
	{
		const auto& LOD = Mesh.LODs[LODIndex];
		FMeshDescription Description;
		FillDescription(Description, Mesh, LOD, Mesh.Materials, nullptr, Settings.VertexColorOption);
		Asset->CreateMeshDescription(LODIndex, MoveTemp(Description));
		Asset->CommitMeshDescription(LODIndex);
		auto& Model = Asset->GetSourceModel(LODIndex);
		// RE distances are not UE projected screen sizes. Keep each authored LOD
		// and use editable, decreasing screen coverage thresholds.
		Model.ScreenSize = FMath::Pow(0.5f, LODIndex);
		Model.ReductionSettings.PercentTriangles = 1.f;
		Model.ReductionSettings.PercentVertices = 1.f;
		Model.ReductionSettings.BaseLODModel = LODIndex;
		Model.BuildSettings.bRecomputeNormals = LOD.bRecomputeNormals || Settings.NormalImportMethod != ERENormalImportMethod::PreserveSource;
		Model.BuildSettings.bRecomputeTangents = LOD.bRecomputeTangents || Settings.NormalImportMethod == ERENormalImportMethod::RecomputeNormalsAndTangents;
		Model.BuildSettings.bGenerateLightmapUVs = Settings.bGenerateLightmapUVs;
		Model.BuildSettings.bRemoveDegenerates = Settings.bRemoveDegenerates;
		Model.BuildSettings.bUseFullPrecisionUVs = Settings.bUseFullPrecisionUVs;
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

bool RE2UE::CheckMeshSkeleton(const FREMesh& Mesh, const USkeleton& Skeleton, FString& Error)
{
	const FReferenceSkeleton& Ref = Skeleton.GetReferenceSkeleton();
	for (const auto& Bone : Mesh.Bones)
	{
		const int32 Index = Ref.FindRawBoneIndex(BoneNameToUE(Bone.Name));
		const int32 Parent = Index == INDEX_NONE ? INDEX_NONE : Ref.GetRawParentIndex(Index);
		const FName Expected = Bone.Parent == INDEX_NONE ? NAME_None : BoneNameToUE(Mesh.Bones[Bone.Parent].Name);
		if (Index == INDEX_NONE || (Parent == INDEX_NONE ? NAME_None : Ref.GetBoneName(Parent)) != Expected)
		{
			Error = FText::Format(NSLOCTEXT("RE2UE", "MeshBoneMismatch", "Bone '{0}' is missing or has a different parent in the selected Skeleton."), FText::FromString(Bone.Name)).ToString();
			return false;
		}
	}
	return true;
}

bool RE2UE::BuildSkeletal(USkeletalMesh* Asset,
    USkeleton* Skeleton,
    const FREMesh& Mesh,
    const TArray<UMaterialInterface*>& Materials,
    const FString& Source,
    FString& Error,
    bool bUpdateSkeleton,
    const FREMeshImportSettings& Settings)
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
	if (!bUpdateSkeleton && !CheckMeshSkeleton(Mesh, *Skeleton, Error))
	{
		return false;
	}
	// A source part and material identify a section independently. UE otherwise
	// merges the visible eyelashes and the hidden shell because both use material0.
	TArray<FString> BuildSlots = Mesh.Materials;
	TArray<int32> SlotMaterials, SlotParts;
	for (int32 I = 0; I < Mesh.Materials.Num(); ++I)
	{
		SlotMaterials.Add(I);
		SlotParts.Add(INDEX_NONE);
	}
	TMap<uint64, int32> PartSlots;
	if (!Mesh.DefaultPartVisibility.IsEmpty())
	{
		TSet<int32> Claimed;
		for (const auto& LOD : Mesh.LODs)
		{
			for (const auto& Sub : LOD.SubMeshes)
			{
				const uint64 Key = PartMaterialKey(Sub);
				if (PartSlots.Contains(Key))
				{
					continue;
				}
				int32 Slot = Sub.Material;
				if (Claimed.Contains(Sub.Material))
				{
					Slot = BuildSlots.Add(Mesh.Materials[Sub.Material] + FString::Printf(TEXT("__REPart_%d"), Sub.PartId));
					SlotMaterials.Add(Sub.Material);
					SlotParts.Add(Sub.PartId);
				}
				else
				{
					Claimed.Add(Sub.Material);
					SlotParts[Slot] = Sub.PartId;
				}
				PartSlots.Add(Key, Slot);
			}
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
	for (int32 I = 0; I < BuildSlots.Num(); ++I)
	{
		Asset->GetMaterials().Emplace(Materials[SlotMaterials[I]], false, false, FName(BuildSlots[I]), FName(BuildSlots[I]));
	}
	for (int32 LODIndex = 0; LODIndex < Mesh.LODs.Num(); ++LODIndex)
	{
		const auto& LOD = Mesh.LODs[LODIndex];
		Asset->GetImportedModel()->LODModels.Add(new FSkeletalMeshLODModel());
		FMeshDescription Description;
		FillDescription(Description, Mesh, LOD, BuildSlots, PartSlots.IsEmpty() ? nullptr : &PartSlots, Settings.VertexColorOption);
		Asset->CreateMeshDescription(LODIndex, MoveTemp(Description));
		Asset->CommitMeshDescription(LODIndex);
		auto* LODInfo = Asset->GetLODInfo(LODIndex);
		LODInfo->ScreenSize = FMath::Pow(0.5f, LODIndex);
		LODInfo->ReductionSettings.BaseLOD = LODIndex;
		LODInfo->ReductionSettings.NumOfTrianglesPercentage = 1.f;
		LODInfo->ReductionSettings.NumOfVertPercentage = 1.f;
		LODInfo->ReductionSettings.MaxBonesPerVertex = UE_ARRAY_COUNT(LOD.Vertices[0].Weights);
		LODInfo->BuildSettings.bRecomputeNormals = LOD.bRecomputeNormals || Settings.NormalImportMethod != ERENormalImportMethod::PreserveSource;
		LODInfo->BuildSettings.bRecomputeTangents = LOD.bRecomputeTangents || Settings.NormalImportMethod == ERENormalImportMethod::RecomputeNormalsAndTangents;
		LODInfo->BuildSettings.bRemoveDegenerates = Settings.bRemoveDegenerates;
		LODInfo->BuildSettings.bUseFullPrecisionUVs = Settings.bUseFullPrecisionUVs;
	}
	FBox Box(ForceInit);
	for (const auto& V : Mesh.LODs[0].Vertices)
	{
		Box += FVector(ConvertPositionToUE(V.Position));
	}
	Asset->SetImportedBounds(FBoxSphereBounds(Box));
	Asset->SetHasVertexColors(Settings.VertexColorOption == EREVertexColorOption::Import);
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
	FString PartsMetadata;
	if (!Mesh.DefaultPartVisibility.IsEmpty())
	{
		for (int32 L = 0; L < Asset->GetImportedModel()->LODModels.Num(); ++L)
		{
			auto& Model = Asset->GetImportedModel()->LODModels[L];
			for (auto& Section : Model.Sections)
			{
				if (!SlotParts.IsValidIndex(Section.MaterialIndex))
				{
					Error = TEXT("Model-parts build produced an unmapped section");
					return false;
				}
				const int32 Part = SlotParts[Section.MaterialIndex];
				const bool* Visible = Mesh.DefaultPartVisibility.Find(Part);
				Section.bDisabled = Visible && !*Visible;
				Model.UserSectionsData.FindChecked(Section.OriginalDataSectionIndex).bDisabled = Section.bDisabled;
			}
		}
		Asset->InvalidateDeriveDataCacheGUID();
		Asset->Build();
		FAssetCompilingManager::Get().FinishCompilationForObjects({Asset});
		for (int32 L = 0; L < Asset->GetImportedModel()->LODModels.Num(); ++L)
		{
			const auto& Model = Asset->GetImportedModel()->LODModels[L];
			const auto& Render = Asset->GetResourceForRendering()->LODRenderData[L];
			for (int32 S = 0; S < Model.Sections.Num(); ++S)
			{
				const auto& Section = Model.Sections[S];
				const int32 Part = SlotParts[Section.MaterialIndex];
				const bool* Visible = Mesh.DefaultPartVisibility.Find(Part);
				if (Section.bDisabled != (Visible && !*Visible) || !Render.RenderSections.IsValidIndex(S) || Render.RenderSections[S].bDisabled != Section.bDisabled)
				{
					Error = TEXT("Model-parts default visibility did not survive native mesh build");
					return false;
				}
				const FString Key = FString::Printf(TEXT("RE2UE.Part.LOD%d.Section%d"), L, S);
				const FString Value = FString::Printf(TEXT("Part=%d;Material=%d;DefaultVisible=%d"), Part, SlotMaterials[Section.MaterialIndex], !Section.bDisabled);
				PartsMetadata += Key + TEXT("=") + Value + TEXT("\n");
			}
		}
	}

	Asset->GetOutermost()->GetMetaData().SetValue(Asset, TEXT("RE2UE.ModelParts"), *PartsMetadata);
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
