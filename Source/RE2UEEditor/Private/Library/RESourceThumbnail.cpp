#include "RESourceThumbnail.h"
#include "Formats/REStrandsReader.h"
#include "Import/REAnimationBuilder.h"
#include "Import/RECoordinates.h"
#include "Library/RELibraryThumbnailScene.h"
#include "Library/REMovieThumbnail.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Operations/REScenePreparation.h"

namespace
{
constexpr int32 SourceThumbnailSize = FRELibraryThumbnailScene::Size;

bool DrawMotion(const FREMotionClip& Clip, bool bRequireMovement, TArray<FColor>& Pixels)
{
	if (Clip.Bones.Num() < 2 || Clip.Tracks.IsEmpty()) return false;
	TArray<FTransform> Pose;
	TArray<FVector2D> Positions;
	FBox2D Bounds(ForceInit);
	for (const float Phase : {0.15f, 0.5f, 0.85f})
	{
		RE2UE::SampleMotionPose(Clip, Phase * Clip.EndFrame, Pose);
		const FVector Origin = Pose[0].GetTranslation();
		for (const FTransform& Bone : Pose)
		{
			const FVector P = FRELibraryThumbnailScene::ProjectOrthographic(Bone.GetTranslation() - Origin);
			const FVector2D Point(P.X, P.Y);
			Positions.Add(Point);
			Bounds += Point;
		}
	}
	const FVector2D Span = Bounds.GetSize();
	if (Span.GetMax() < UE_SMALL_NUMBER) return false;
	const double Scale = FMath::Min((SourceThumbnailSize / 3.0 - 10) / FMath::Max(Span.X, UE_SMALL_NUMBER * 1.0), (SourceThumbnailSize - 20.0) / FMath::Max(Span.Y, UE_SMALL_NUMBER * 1.0));
	if (bRequireMovement)
	{
		// Many lists start with a default pose that has a nonzero duration.
		double Displacement = 0;
		for (int32 I = Clip.Bones.Num(); I < Positions.Num(); ++I)
		{
			Displacement = FMath::Max(Displacement, (Positions[I] - Positions[I % Clip.Bones.Num()]).Size());
		}
		if (Displacement * Scale < 2.) return false;
	}
	Pixels.Init(FColor::Transparent, SourceThumbnailSize * SourceThumbnailSize);
	bool bHasSegment = false;
	for (int32 Panel = 0; Panel < 3; ++Panel)
	{
		const FVector2D Offset((Panel + 0.5) * SourceThumbnailSize / 3., SourceThumbnailSize * 0.5);
		for (int32 I = 0; I < Clip.Bones.Num(); ++I)
		{
			const int32 Parent = Clip.Bones[I].ParentIndex;
			if (Parent == INDEX_NONE) continue;
			const FVector2D A = (Positions[Panel * Clip.Bones.Num() + Parent] - Bounds.GetCenter()) * Scale + Offset;
			const FVector2D B = (Positions[Panel * Clip.Bones.Num() + I] - Bounds.GetCenter()) * Scale + Offset;
			const int32 Steps = FMath::CeilToInt((A - B).GetAbsMax());
			if (Steps < 1) continue;
			bHasSegment = true;
			for (int32 J = 0; J <= Steps; ++J)
			{
				const FVector2D P = FMath::Lerp(A, B, double(J) / Steps);
				const int32 Index = FMath::RoundToInt(P.X) + SourceThumbnailSize * FMath::RoundToInt(P.Y);
				Pixels[Index] = Pixels[Index + 1] = FColor(133, 209, 235);
			}
		}
	}
	return bHasSegment;
}

bool DrawStrands(const FString& File, const FRELibraryWork& Work, TArray<FColor>& Pixels, FString& Error)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		Error = TEXT("Cannot read strands source: ") + File;
		return false;
	}
	FREStrandsData Hair;
	if (!ReadREStrands(Bytes, File, Hair, Error)) return false;
	TArray<FVector3f> Screen;
	Screen.Reserve(Hair.Positions.Num());
	FBox3f Bounds(ForceInit);
	for (const auto& Position : Hair.Positions)
	{
		const FVector3f P(FRELibraryThumbnailScene::ProjectOrthographic(FVector(RE2UE::ConvertPositionToUE(Position))));
		Screen.Add(P);
		Bounds += P;
	}
	const FVector3f Span = Bounds.GetSize();
	const float Extent = FMath::Max(Span.X, Span.Y);
	if (Extent <= UE_SMALL_NUMBER)
	{
		Error = TEXT("No drawable strands in ") + File;
		return false;
	}
	const float Scale = (SourceThumbnailSize - 12.f) / Extent;
	const FVector3f Center = Bounds.GetCenter();
	const FVector3f Offset(SourceThumbnailSize / 2.f, SourceThumbnailSize / 2.f, 0);
	for (auto& P : Screen) P = (P - Center) * Scale + Offset;

	Pixels.Init(FColor::Transparent, SourceThumbnailSize * SourceThumbnailSize);
	TArray<float> Depth;
	Depth.Init(-TNumericLimits<float>::Max(), Pixels.Num());
	int32 First = 0;
	for (const int32 Count : Hair.CurvePointCounts)
	{
		if (Work.CheckCancelled(Error)) return false;
		for (int32 I = First + 1; I < First + Count; ++I)
		{
			const auto& A = Screen[I - 1];
			const auto Delta = Screen[I] - A;
			const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Max(FMath::Abs(Delta.X), FMath::Abs(Delta.Y))));
			const float Light = FMath::Abs(FVector3f::DotProduct(Delta.GetSafeNormal(), FVector3f(-0.45f, -0.72f, 0.53f)));
			for (int32 J = 0; J <= Steps; ++J)
			{
				const auto P = A + Delta * (float(J) / Steps);
				const int32 Index = FMath::RoundToInt(P.X) + FMath::RoundToInt(P.Y) * SourceThumbnailSize;
				if (P.Z < Depth[Index]) continue;
				Depth[Index] = P.Z;
				const float Distance = Span.Z > UE_SMALL_NUMBER ? 0.5f + P.Z / (Scale * Span.Z) : 0.5f;
				const uint8 Shade = uint8(60 + 88 * Light + 82 * Distance);
				Pixels[Index] = FColor(Shade, Shade, Shade);
			}
		}
		First += Count;
	}
	return true;
}

struct FThumbnailGeometry
{
	TArray<FVector3f> Positions;
	TArray<uint32> Indices;
	TArray<FTransform> Instances;
};

bool DrawScene(const FREAssetLibrary& Library, const FREAssetEntry& Entry, const FRESourceBinding& Binding, const FString& File,
    const FRELibraryWork& Work, TArray<FColor>& Pixels, FString& Error)
{
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *File))
	{
		Error = TEXT("Cannot read scene source: ") + File;
		return false;
	}
	FREPreparedAsset Scene;
	Scene.LogicalPath = Entry.Path;
	if (!RE2UE::ReadScene(Bytes, File, Scene.Scene, Error, nullptr, Library.Game == TEXT("RE9"))) return false;
	RE2UE::ExpandNestedScenes(Scene, Library, Binding);
	if (!Scene.Result.Issues.IsEmpty())
	{
		const auto& Issue = Scene.Result.Issues[0];
		Error = Issue.Path + TEXT(": ") + Issue.Message;
		return false;
	}
	TMap<FString, FThumbnailGeometry> Geometry;
	const auto& Nodes = Scene.Scene.Nodes;
	for (int32 I = 0; I < Nodes.Num(); ++I)
	{
		if (Work.CheckCancelled(Error)) return false;
		const auto& Node = Nodes[I];
		if (Node.Meshes.IsEmpty() || !Node.bVisible) continue;
		TArray<int32, TInlineAllocator<16>> Parents;
		bool bVisible = true;
		for (int32 P = I; P != INDEX_NONE; P = Nodes[P].Parent)
		{
			Parents.Add(P);
			bVisible &= Nodes[P].bVisible;
		}
		if (!bVisible) continue;
		FTransform Transform = FTransform::Identity;
		for (int32 K = Parents.Num() - 1; K >= 0; --K)
		{
			const auto& Ancestor = Nodes[Parents[K]];
			Transform = Ancestor.LocalTransform * Transform;
			if (Ancestor.bAbsoluteScale) Transform.SetScale3D(Ancestor.LocalTransform.GetScale3D());
		}
		for (const auto& Ref : Node.Meshes)
		{
			if (Ref.bVisible && !Ref.Mesh.IsEmpty()) Geometry.FindOrAdd(Ref.Mesh).Instances.Add(Transform);
		}
	}

	FBox Projection(ForceInit);
	for (auto& Pair : Geometry)
	{
		if (Work.CheckCancelled(Error)) return false;
		FREAssetEntry Model;
		Model.Path = Pair.Key;
		Model.Type = FPaths::GetExtension(Model.Path);
		FString Source;
		if (!Library.SourcePath(Model, Binding.Root, Binding.Platform, Source, Error)) return false;
		if (!FFileHelper::LoadFileToArray(Bytes, *Source))
		{
			Error = TEXT("Missing visible scene mesh: ") + Source;
			return false;
		}
		FREMesh Mesh;
		constexpr auto Mode = EREMeshReadMode::StaticThumbnail;
		const bool bOK = Model.Type == TEXT("stmesh") ? RE2UE::ReadStmesh(Bytes, Source, Mesh, Error, Mode)
		    : Bytes.Num() >= 4 && FMemory::Memcmp(Bytes.GetData(), "MPLY", 4) == 0 ? RE2UE::ReadMply(Bytes, Source, Mesh, Error, Mode)
		    : RE2UE::ReadMesh(Bytes, Source, Mesh, Error, Mode);
		if (!bOK) return false;
		auto& Data = Pair.Value;
		const auto& LOD = Mesh.LODs[0];
		Data.Positions.Reserve(LOD.Vertices.Num());
		for (const auto& V : LOD.Vertices) Data.Positions.Add(RE2UE::ConvertPositionToUE(V.Position));
		for (const auto& Sub : LOD.SubMeshes) Data.Indices.Append(Sub.Indices);
		FBox LocalBox(ForceInit);
		for (uint32 Index : Data.Indices) LocalBox += FVector(Data.Positions[Index]);
		if (!LocalBox.IsValid) continue;
		for (const auto& Transform : Data.Instances)
		{
			for (int32 C = 0; C < 8; ++C)
			{
				const FVector Corner(C & 1 ? LocalBox.Max.X : LocalBox.Min.X, C & 2 ? LocalBox.Max.Y : LocalBox.Min.Y, C & 4 ? LocalBox.Max.Z : LocalBox.Min.Z);
				Projection += FRELibraryThumbnailScene::ProjectOrthographic(Transform.TransformPosition(Corner));
			}
		}
	}
	if (!Projection.IsValid || FMath::Max(Projection.GetSize().X, Projection.GetSize().Y) < UE_SMALL_NUMBER)
	{
		Error = TEXT("Scene has no visible mesh geometry.");
		return false;
	}
	const FVector Center = Projection.GetCenter();
	const double Scale = (SourceThumbnailSize - 12.0) / FMath::Max(Projection.GetSize().X, Projection.GetSize().Y);
	Pixels.Init(FColor::Transparent, SourceThumbnailSize * SourceThumbnailSize);
	TArray<double> Depth;
	Depth.Init(-TNumericLimits<double>::Max(), Pixels.Num());
	bool bVisible = false;
	for (const auto& Pair : Geometry)
	{
		const auto& Data = Pair.Value;
		for (const auto& Transform : Data.Instances)
		{
			if (Work.CheckCancelled(Error)) return false;
			TArray<FVector> Screen;
			Screen.Reserve(Data.Positions.Num());
			for (const auto& V : Data.Positions)
			{
				const FVector P = (FRELibraryThumbnailScene::ProjectOrthographic(Transform.TransformPosition(FVector(V))) - Center) * Scale;
				Screen.Emplace(P.X + SourceThumbnailSize / 2., P.Y + SourceThumbnailSize / 2., P.Z);
			}
			for (int32 I = 0; I < Data.Indices.Num(); I += 3)
			{
				const auto& A = Screen[Data.Indices[I]];
				const auto& B = Screen[Data.Indices[I + 1]];
				const auto& C = Screen[Data.Indices[I + 2]];
				const auto N = FVector::CrossProduct(B - A, C - A);
				if (FMath::Abs(N.Z) < UE_SMALL_NUMBER) continue;
				const auto Normal = N.GetSafeNormal();
				const uint8 Shade = uint8(65 + 150 * FMath::Abs(FVector::DotProduct(Normal, FVector(-0.36, -0.60, 0.71))));
				const FColor Color(Shade, Shade, Shade);
				const int32 X0 = FMath::Max(0, FMath::FloorToInt(FMath::Min3(A.X, B.X, C.X)));
				const int32 X1 = FMath::Min(SourceThumbnailSize - 1, FMath::CeilToInt(FMath::Max3(A.X, B.X, C.X)));
				const int32 Y0 = FMath::Max(0, FMath::FloorToInt(FMath::Min3(A.Y, B.Y, C.Y)));
				const int32 Y1 = FMath::Min(SourceThumbnailSize - 1, FMath::CeilToInt(FMath::Max3(A.Y, B.Y, C.Y)));
				for (int32 Y = Y0; Y <= Y1; ++Y)
				{
					for (int32 X = X0; X <= X1; ++X)
					{
						const double DX = X + 0.5 - A.X, DY = Y + 0.5 - A.Y;
						const double U = (DX * (C.Y - A.Y) - DY * (C.X - A.X)) / N.Z;
						const double V = ((B.X - A.X) * DY - (B.Y - A.Y) * DX) / N.Z;
						if (U < 0 || V < 0 || U + V > 1) continue;
						const int32 Pixel = Y * SourceThumbnailSize + X;
						const double Z = A.Z + U * (B.Z - A.Z) + V * (C.Z - A.Z);
						if (Z > Depth[Pixel])
						{
							Depth[Pixel] = Z;
							Pixels[Pixel] = Color;
							bVisible = true;
						}
					}
				}
			}
		}
	}
	if (!bVisible) Error = TEXT("Scene geometry has no visible triangles in the overview.");
	return bVisible;
}
} // namespace

bool RE2UE::RenderSourceThumbnail(const FREAssetLibrary& Library, const FREAssetEntry& Entry, const FRESourceBinding& Binding, const FString& NativeFile,
    const FRELibraryWork& Work, TArray<FColor>& Pixels, FString& Error)
{
	if (Entry.Type == TEXT("strands")) return DrawStrands(NativeFile, Work, Pixels, Error);
	if (Entry.Type == TEXT("mov")) return RenderMovieThumbnail(NativeFile, Pixels, Error);
	if (Entry.Type == TEXT("scn")) return DrawScene(Library, Entry, Binding, NativeFile, Work, Pixels, Error);

	auto Prepared = Prepare(Library, Entry, Binding, false);
	const auto* MissingReference = Prepared.Result.Issues.FindByPredicate([](const FREIssue& Issue)
	{
		return Issue.Code == TEXT("MissingSource") || Issue.Code == TEXT("SourcePath") || Issue.Code == TEXT("InvalidMotlist");
	});
	if (Prepared.Result.Outcome != EREItemOutcome::Validated)
	{
		Error = MissingReference ? MissingReference->Path + TEXT(": ") + MissingReference->Message : Prepared.Result.Issues.Last().Message;
		return false;
	}
	for (const bool bAnimatedOnly : {true, false})
	{
		for (const auto& Clip : Prepared.Motions.Clips)
		{
			if (bAnimatedOnly && Clip.EndFrame <= 0) continue;
			if (DrawMotion(Clip, bAnimatedOnly, Pixels)) return true;
		}
	}
	Error = FString::Printf(TEXT("No drawable source pose in %d slots (%d empty, %d unbound, %d external references)."),
	    Prepared.Motions.SlotCount, Prepared.Motions.EmptySlotCount, Prepared.Motions.UnboundActions.Num(), Prepared.Motions.ExternalActions.Num());
	if (MissingReference) Error += TEXT(" ") + MissingReference->Path + TEXT(": ") + MissingReference->Message;
	return false;
}
