#include "REGroomBuilder.h"
#include "RECoordinates.h"
#include "Operations/REValidation.h"
#include "GroomAsset.h"
#include "EditorFramework/AssetImportData.h"
#include "HairDescription.h"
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

bool RE2UE::BuildGroom(UGroomAsset& Groom, const FREPreparedAsset& Prepared)
{
	const auto& Data = Prepared.Strands;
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
		Counts[FStrandID(Curve)] = Data.CurvePointCounts[Curve];
		GroupIds[FStrandID(Curve)] = Data.CurveGroupIds[Curve];
		UVs[FStrandID(Curve)] = Data.CurveRootUVs[Curve];
		Groups.Add(Data.CurveGroupIds[Curve]);
	}
	for (int32 Point = 0; Point < Data.Positions.Num(); ++Point)
	{
		Widths[FVertexID(Point)] = Data.PointWidths[Point] * 100.f;
		Positions[FVertexID(Point)] = ConvertPositionToUE(Data.Positions[Point]);
	}

	Groom.SetNumGroup(Groups.Num());
	Groom.CommitHairDescription(MoveTemp(Description), EHairDescriptionType::Source);
	Groom.AssetImportData->Update(Prepared.Source);
	Groom.GetOutermost()->GetMetaData().SetValue(&Groom, TEXT("RE2UE.Strands.Source"), *Prepared.LogicalPath);
	return Groom.CacheDerivedDatas();
}
