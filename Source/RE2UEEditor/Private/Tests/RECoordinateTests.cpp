#include "Misc/AutomationTest.h"
#include "Import/RECoordinates.h"
#include "Import/REMeshBuilder.h"
#include "Library/RELibraryThumbnailScene.h"
#include "RHI.h"
#include "Animation/Skeleton.h"
#include "Components/PoseableMeshComponent.h"
#include "Editor.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECoordinateAxesTest,
    "RE2UE.Import.Coordinates.Axes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECoordinateAxesTest::RunTest(const FString&)
{
	TestEqual(TEXT("Source forward becomes UE +Y"),
	    RE2UE::ConvertDirectionToUE(FVector3f(0, 0, 1)), FVector3f(0, 1, 0));
	TestEqual(TEXT("Source up remains UE +Z"),
	    RE2UE::ConvertDirectionToUE(FVector3f(0, 1, 0)), FVector3f(0, 0, 1));
	TestEqual(TEXT("Source +X remains UE +X"),
	    RE2UE::ConvertDirectionToUE(FVector3f(1, 0, 0)), FVector3f(1, 0, 0));
	TestEqual(TEXT("Asymmetric position is converted to centimetres"),
	    RE2UE::ConvertPositionToUE(FVector3f(1, 2, 3)), FVector3f(100, 300, 200));
	TestEqual(TEXT("Directions are not scaled"),
	    RE2UE::ConvertDirectionToUE(FVector3f(2, -3, 4)), FVector3f(2, 4, -3));
	const FVector3f X = RE2UE::ConvertDirectionToUE(FVector3f(1, 0, 0));
	const FVector3f Y = RE2UE::ConvertDirectionToUE(FVector3f(0, 1, 0));
	const FVector3f Z = RE2UE::ConvertDirectionToUE(FVector3f(0, 0, 1));
	TestEqual(TEXT("Basis changes handedness"),
	    FVector3f::DotProduct(FVector3f::CrossProduct(X, Y), Z), -1.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECoordinateBoneTransformTest,
    "RE2UE.Import.Coordinates.BoneTransform",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECoordinateBoneTransformTest::RunTest(const FString&)
{
	// Source: rotate around +Y, scale the local axes by 2/3/4, translate by (1,2,3) metres.
	const FMatrix44f Source(FPlane4f(0, 0, -2, 0), FPlane4f(0, 3, 0, 0),
	    FPlane4f(4, 0, 0, 0), FPlane4f(1, 2, 3, 1));
	const FTransform Bone = RE2UE::ConvertBoneTransformToUE(Source);
	TestTrue(TEXT("Bone translation uses the vertex basis and centimetres"),
	    Bone.GetTranslation().Equals(FVector(100, 300, 200), 1.e-4));
	TestTrue(TEXT("UE X rotates to -Y with source X scale"),
	    Bone.TransformVector(FVector(1, 0, 0)).Equals(FVector(0, -2, 0), 1.e-4));
	TestTrue(TEXT("UE Y rotates to +X with source Z scale"),
	    Bone.TransformVector(FVector(0, 1, 0)).Equals(FVector(4, 0, 0), 1.e-4));
	TestTrue(TEXT("UE Z keeps source Y scale"),
	    Bone.TransformVector(FVector(0, 0, 1)).Equals(FVector(0, 0, 3), 1.e-4));
	const FQuat4f Rotation(FVector3f(1, 2, 3).GetSafeNormal(), 0.8f);
	const FVector3f Probe(3, -2, 5);
	TestTrue(TEXT("Converted quaternion rotates vectors like the source transform"),
	    RE2UE::ConvertRotationToUE(Rotation).RotateVector(RE2UE::ConvertDirectionToUE(Probe))
	        .Equals(RE2UE::ConvertDirectionToUE(Rotation.RotateVector(Probe)), 1.e-4f));
	// Source point (2,3,4) becomes (17,11,-1) after the source bone transform.
	TestTrue(TEXT("Bone rotates, scales and translates a vertex in the corrected basis"),
	    Bone.TransformPosition(FVector(200, 400, 300)).Equals(FVector(1700, -100, 1100), 1.e-3));
	TestTrue(TEXT("Inverse bind recovers the original converted vertex"),
	    Bone.InverseTransformPosition(FVector(1700, -100, 1100)).Equals(FVector(200, 400, 300), 1.e-3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECoordinateMeshSkinningTest,
    "RE2UE.Import.Coordinates.MeshAndSkinning",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECoordinateMeshSkinningTest::RunTest(const FString&)
{
	FREMesh Source;
	Source.LODs.AddDefaulted();
	Source.SourceLODCount = 1;
	Source.Materials.Add(TEXT("Orientation"));
	Source.LODs[0].Vertices.SetNum(3);
	const FVector3f SourcePositions[] = {FVector3f(1, 2, 5), FVector3f(2, 2, 5), FVector3f(1, 3, 5)};
	const FVector3f ExpectedPositions[] = {FVector3f(100, 500, 200), FVector3f(200, 500, 200), FVector3f(100, 500, 300)};
	const FVector3f ExpectedPosed[] = {FVector3f(100, 500, 200), FVector3f(100, 400, 200), FVector3f(100, 500, 300)};
	for (int32 I = 0; I < 3; ++I)
	{
		auto& Vertex = Source.LODs[0].Vertices[I];
		Vertex.Position = SourcePositions[I];
		Vertex.Normal = FVector3f(0, 0, 1);
		Vertex.Tangent = FVector3f(1, 0, 0);
		for (FVector2f& UV : Vertex.UV)
		{
			UV = FVector2f::ZeroVector;
		}
		Vertex.UV[0] = FVector2f(I == 1 ? 1.f : 0.f, I == 2 ? -1.f : 0.f);
		Vertex.Bones[0] = 1;
		Vertex.Weights[0] = 1.f;
	}
	FRESubMesh SubMesh;
	SubMesh.VertexCount = 3;
	SubMesh.Indices = {0, 1, 2};
	Source.LODs[0].SubMeshes.Add(SubMesh);
	const TArray<UMaterialInterface*> Materials = {UMaterial::GetDefaultMaterial(MD_Surface)};
	FString Error;
	auto* StaticMesh = NewObject<UStaticMesh>();
	if (!TestTrue(TEXT("Build transient static orientation fixture"),
	        RE2UE::BuildStatic(StaticMesh, Source, Materials, TEXT("Orientation.mesh"), Error)))
	{
		AddError(Error);
		return false;
	}
	FMeshDescription& Description = *StaticMesh->GetMeshDescription(0);
	FStaticMeshAttributes Attributes(Description);
	const auto Positions = Attributes.GetVertexPositions();
	const auto Normals = Attributes.GetVertexInstanceNormals();
	const auto Tangents = Attributes.GetVertexInstanceTangents();
	const auto Signs = Attributes.GetVertexInstanceBinormalSigns();
	for (int32 I = 0; I < 3; ++I)
	{
		TestEqual(TEXT("Static mesh stores the independently expected position"), Positions[FVertexID(I)], ExpectedPositions[I]);
	}
	for (FVertexInstanceID Id : Description.VertexInstances().GetElementIDs())
	{
		TestEqual(TEXT("Static normal faces +Y"), Normals[Id], FVector3f(0, 1, 0));
		TestEqual(TEXT("Static tangent follows source +X"), Tangents[Id], FVector3f(1, 0, 0));
		TestEqual(TEXT("RE tangent sign matches the reflected UE basis"), Signs[Id], 1.f);
		TestEqual(TEXT("Increasing UV V points down the fixture"),
		    FVector3f::CrossProduct(Normals[Id], Tangents[Id]) * Signs[Id], FVector3f(0, 0, -1));
	}
	const auto Corners = Description.GetTriangleVertexInstances(FTriangleID(0));
	const FVector3f A = Positions[Description.GetVertexInstanceVertex(Corners[0])];
	const FVector3f B = Positions[Description.GetVertexInstanceVertex(Corners[1])];
	const FVector3f C = Positions[Description.GetVertexInstanceVertex(Corners[2])];
	TestTrue(TEXT("UE geometric normal from source vertex order faces +Y"),
	    FVector3f::CrossProduct(C - A, B - A).GetSafeNormal().Equals(FVector3f(0, 1, 0)));
	TestTrue(TEXT("Static bounds follow the corrected position basis"),
	    StaticMesh->GetBounds().Origin.Equals(FVector(150, 500, 250), 1.e-3));

	FMatrix44f Root = FMatrix44f::Identity;
	Root.SetOrigin(FVector3f(1, 2, 3));
	FMatrix44f Child = FMatrix44f::Identity;
	Child.SetOrigin(FVector3f(0, 0, 2));
	Source.Bones = {{TEXT("Root"), INDEX_NONE, Root}, {TEXT("Child"), 0, Child}};
	auto* SkeletalMesh = NewObject<USkeletalMesh>();
	auto* Skeleton = NewObject<USkeleton>();
	if (!TestTrue(TEXT("Build transient skeletal orientation fixture"),
	        RE2UE::BuildSkeletal(SkeletalMesh, Skeleton, Source, Materials, TEXT("Orientation.mesh"), Error)))
	{
		AddError(Error);
		return false;
	}
	const auto& Reference = SkeletalMesh->GetRefSkeleton().GetRefBonePose();
	TestTrue(TEXT("Root reference translation matches the corrected basis"),
	    Reference[0].GetTranslation().Equals(FVector(100, 300, 200), 1.e-4));
	TestTrue(TEXT("Child reference translation faces +Y"),
	    Reference[1].GetTranslation().Equals(FVector(0, 200, 0), 1.e-4));
	TestTrue(TEXT("Skeletal bounds match static bounds"),
	    SkeletalMesh->GetImportedBounds().Origin.Equals(FVector(150, 500, 250), 1.e-3));

	auto* Component = NewObject<UPoseableMeshComponent>();
	Component->SetSkinnedAssetAndUpdate(SkeletalMesh);
	Component->RegisterComponentWithWorld(GEditor->GetEditorWorldContext().World());
	Component->RefreshBoneTransforms();
	auto& LOD = SkeletalMesh->GetResourceForRendering()->LODRenderData[0];
	auto* Weights = LOD.GetSkinWeightVertexBuffer();
	TestEqual(TEXT("Skeletal render triangle retains three vertices"), LOD.GetNumVertices(), 3u);
	TArray<int32> SourceIndices;
	for (uint32 I = 0; I < LOD.GetNumVertices(); ++I)
	{
		const FVector3f Position = LOD.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(I);
		int32 SourceIndex = INDEX_NONE;
		for (int32 J = 0; J < 3; ++J)
		{
			if (Position.Equals(ExpectedPositions[J], 1.e-3f))
			{
				SourceIndex = J;
				break;
			}
		}
		SourceIndices.Add(SourceIndex);
		TestTrue(TEXT("Skeletal render position matches an independent expected vertex"), SourceIndex != INDEX_NONE);
		TestTrue(TEXT("Reference pose skinning preserves the corrected position"),
		    USkinnedMeshComponent::GetSkinnedVertexPosition(Component, I, LOD, *Weights).Equals(Position, 1.e-3f));
		TestTrue(TEXT("Skeletal render normal faces +Y"),
		    FVector3f(LOD.StaticVertexBuffers.StaticMeshVertexBuffer.VertexTangentZ(I)).Equals(FVector3f(0, 1, 0), .01f));
	}
	// Rotate the child around source +Y: its local +X vertex moves toward source -Z.
	const FMatrix44f PosedChild(FPlane4f(0, 0, -1, 0), FPlane4f(0, 1, 0, 0),
	    FPlane4f(1, 0, 0, 0), FPlane4f(0, 0, 2, 1));
	Component->SetBoneTransformByName(TEXT("Child"),
	    RE2UE::ConvertBoneTransformToUE(PosedChild) * Reference[0], EBoneSpaces::ComponentSpace);
	Component->RefreshBoneTransforms();
	for (int32 I = 0; I < SourceIndices.Num(); ++I)
	{
		if (SourceIndices[I] != INDEX_NONE)
		{
			TestTrue(TEXT("Rotated child skins to the independent +Y-facing pose"),
			    USkinnedMeshComponent::GetSkinnedVertexPosition(Component, I, LOD, *Weights)
			        .Equals(ExpectedPosed[SourceIndices[I]], 1.e-3f));
		}
	}
	Component->DestroyComponent();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREThumbnailProjectionTest,
    "RE2UE.Import.Coordinates.ThumbnailProjection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREThumbnailProjectionTest::RunTest(const FString&)
{
	// Blender's camera local X, -Y and +Z are screen right, down and toward the viewer.
	// Transform those axes by its Euler (55, 0, 45) and the mesh import's +90 degree X rotation.
	const auto Project = [](const FVector& Source)
	{
		return FRELibraryThumbnailScene::ProjectOrthographic(RE2UE::ConvertDirectionToUE(Source));
	};
	TestTrue(TEXT("Source lateral direction is right, down and nearer in the overview"),
	    Project(FVector(1, 0, 0)).Equals(FVector(.70710678, .40557979, .57922797), 1.e-6));
	TestTrue(TEXT("Source up is up and nearer"),
	    Project(FVector(0, 1, 0)).Equals(FVector(0, -.81915204, .57357644), 1.e-6));
	TestTrue(TEXT("Source forward is left, down and nearer"),
	    Project(FVector(0, 0, 1)).Equals(FVector(-.70710678, .40557979, .57922797), 1.e-6));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREThumbnailCaptureOrientationTest,
    "RE2UE.ThumbnailRender.Orientation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREThumbnailCaptureOrientationTest::RunTest(const FString&)
{
	if (GUsingNullRHI)
	{
		AddWarning(TEXT("Thumbnail capture requires a rendering RHI."));
		return true;
	}
	FREMesh Source;
	Source.Materials.Add(TEXT("Triangle"));
	auto& LOD = Source.LODs.AddDefaulted_GetRef();
	for (const FVector3f P : {FVector3f(-1, 0, 0), FVector3f(1, 0, 0), FVector3f(1, 1.5f, 0)})
	{
		auto& Vertex = LOD.Vertices.AddDefaulted_GetRef();
		Vertex.Position = P;
		Vertex.Normal = FVector3f(0, 0, 1);
		Vertex.Tangent = FVector3f(1, 0, 0);
		Vertex.UV[0] = FVector2f(P.X, -P.Y);
	}
	auto& Sub = LOD.SubMeshes.AddDefaulted_GetRef();
	Sub.VertexCount = 3;
	Sub.Indices = {0, 1, 2};
	TStrongObjectPtr<UStaticMesh> Mesh(NewObject<UStaticMesh>());
	RE2UE::BuildThumbnailMesh(Mesh.Get(), Source, {UMaterial::GetDefaultMaterial(MD_Surface)});
	FRELibraryThumbnailScene Studio;
	TArray<FColor> Pixels;
	if (!TestTrue(TEXT("Capture asymmetric triangle through the thumbnail studio"),
	        Studio.Render(Mesh.Get(), LOD, TEXT("Triangle"), Pixels))) return false;
	// Independent 50 mm Blender projection gives corners (71,145), (205,240), (233,97).
	for (const FIntPoint Point : {FIntPoint(107, 150), FIntPoint(195, 204), FIntPoint(207, 126)})
	{
		TestTrue(TEXT("Reference triangle interior is opaque"), Pixels[Point.Y * Studio.Size + Point.X].A > 128);
	}
	for (const FIntPoint Point : {FIntPoint(65, 180), FIntPoint(100, 105)})
	{
		TestTrue(TEXT("Reference triangle exterior stays clear"), Pixels[Point.Y * Studio.Size + Point.X].A < 128);
	}
	return true;
}
