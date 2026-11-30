#include "REGroomBuilder.h"
#include "REGroomPhysicsBuilder.h"
#include "RECoordinates.h"
#include "Operations/REValidation.h"
#include "GroomAsset.h"
#include "Materials/MaterialInterface.h"
#include "EditorFramework/AssetImportData.h"
#include "HairDescription.h"
#include "Misc/PackageName.h"
#include "Misc/SecureHash.h"
#include "UObject/MetaData.h"

FString RE2UE::GroomPackage(const FREOperationRequest& Request, const FString& LogicalPath)
{
	FString Package = TargetPackage(Request, LogicalPath, TEXT("GR_"));
	if (Request.Mode == EREImportMode::Flat) Package += TEXT("_") + FMD5::HashAnsiString(*LogicalPath.ToLower()).Left(12);
	return Package;
}

FString RE2UE::GroomBindingPackage(const FREOperationRequest& Request, const FString& MeshLogicalPath, const FString& StrandsLogicalPath)
{
	return TargetPackage(Request, MeshLogicalPath, TEXT("GB_")) + TEXT("_") + FMD5::HashAnsiString(*(MeshLogicalPath + TEXT("|") + StrandsLogicalPath).ToLower()).Left(12);
}

FString RE2UE::StandaloneGroomBindingPackage(const FREOperationRequest& Request, const FString& StrandsLogicalPath, const FString& TargetMeshPath)
{
	const FString MeshPackage = FPackageName::ObjectPathToPackageName(TargetMeshPath);
	return TargetPackage(Request, StrandsLogicalPath, TEXT("GB_")) + TEXT("_") + FMD5::HashAnsiString(*(MeshPackage + TEXT("|") + StrandsLogicalPath).ToLower()).Left(12);
}

bool RE2UE::BuildGroom(UGroomAsset& Groom, const FREPreparedAsset& Prepared, UMaterialInterface* Material, const FREGroomImportSettings& Settings)
{
	const auto& Data = Prepared.Strands;
	const float WidthScale = FMath::Clamp(Settings.WidthScale, 0.01f, 10.0f);
	const float CurveDecimation = FMath::Clamp(Settings.CurveDecimation, 0.01f, 1.0f);
	const float VertexDecimation = FMath::Clamp(Settings.VertexDecimation, 0.01f, 1.0f);
	FHairDescription Description;
	Description.InitializeVertices(Data.Positions.Num());
	Description.InitializeStrands(Data.CurvePointCounts.Num());
	Description.StrandAttributes().RegisterAttribute<int32>(HairAttribute::Strand::GroupID);
	Description.StrandAttributes().RegisterAttribute<FVector2f>(HairAttribute::Strand::RootUV);
	Description.VertexAttributes().RegisterAttribute<float>(HairAttribute::Vertex::Width);
	auto UVs = Description.StrandAttributes().GetAttributesRef<FVector2f>(HairAttribute::Strand::RootUV);
	auto Widths = Description.VertexAttributes().GetAttributesRef<float>(HairAttribute::Vertex::Width);
	auto Counts = Description.StrandAttributes().GetAttributesRef<int32>(HairAttribute::Strand::VertexCount);
	auto GroupIds = Description.StrandAttributes().GetAttributesRef<int32>(HairAttribute::Strand::GroupID);
	auto Positions = Description.VertexAttributes().GetAttributesRef<FVector3f>(HairAttribute::Vertex::Position);

	TSet<int32> Groups;
	for (int32 Curve = 0; Curve < Data.CurvePointCounts.Num(); ++Curve)
	{
		const int32 GroupId = Settings.bMergeGroups ? 0 : Data.CurveGroupIds[Curve];
		Counts[FStrandID(Curve)] = Data.CurvePointCounts[Curve];
		GroupIds[FStrandID(Curve)] = GroupId;
		UVs[FStrandID(Curve)] = Data.CurveRootUVs[Curve];
		Groups.Add(GroupId);
	}
	for (int32 Point = 0; Point < Data.Positions.Num(); ++Point)
	{
		Widths[FVertexID(Point)] = Data.PointWidths[Point] * 100.f * WidthScale;
		Positions[FVertexID(Point)] = ConvertPositionToUE(Data.Positions[Point]);
	}

	Groom.SetNumGroup(Groups.Num());
	for (FHairGroupsInterpolation& Interpolation : Groom.GetHairGroupsInterpolation())
	{
		Interpolation.DecimationSettings.CurveDecimation = CurveDecimation;
		Interpolation.DecimationSettings.VertexDecimation = VertexDecimation;
	}
	ApplyGroomPhysics(Groom, Prepared.GroomPhysics);
	Groom.GetHairGroupsMaterials().Reset();
	const FName Slot = Material ? FName(*Prepared.Materials[0].Data.Name) : NAME_None;
	if (Material)
	{
		auto& Assignment = Groom.GetHairGroupsMaterials().AddDefaulted_GetRef();
		Assignment.Material = Material;
		Assignment.SlotName = Slot;
	}
	for (auto& Group : Groom.GetHairGroupsRendering())
	{
		Group.MaterialSlotName = Slot;
		const float* SourceWidthScale = Prepared.GroomShading.Find(TEXT("HairWidthScale"));
		Group.GeometrySettings.HairRootScale = Group.GeometrySettings.HairTipScale = SourceWidthScale ? *SourceWidthScale : 1.f;
	}
	Groom.CommitHairDescription(MoveTemp(Description), EHairDescriptionType::Source);
	Groom.AssetImportData->Update(Prepared.Source);
	Groom.GetOutermost()->GetMetaData().SetValue(&Groom, TEXT("RE2UE.Strands.Source"), *Prepared.LogicalPath);
	return Groom.CacheDerivedDatas();
}
