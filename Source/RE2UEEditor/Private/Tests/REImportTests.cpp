#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "HAL/PlatformMisc.h"
#include "Import/REMeshBuilder.h"
#include "Import/REAssetBuilder.h"
#include "Import/RECoordinates.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/Skeleton.h"
#include "Materials/Material.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "StaticMeshResources.h"
#include "EditorFramework/AssetImportData.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Engine/Texture2D.h"
#include "Misc/PackageName.h"
#include "HAL/FileManager.h"
#include "Components/PoseableMeshComponent.h"
#include "Editor.h"
#include "HAL/PlatformFileManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREGeometryBuildTest,
    "RE2UE.Import.Geometry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREGeometryBuildTest::RunTest(const FString&)
{
	const FString Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT")) / TEXT("natives/stm");
	const FString Samples[] = {
	    TEXT("environment/props/sm8x/sm82/sm82_025/sm82_025_00"), TEXT("character/wp/wp05/009/wp05_009")};
	for (int32 I = 0; I < 2; ++I)
	{
		const FString Path = Root / (Samples[I] + TEXT(".mesh.240423143"));
		TArray<uint8> Bytes;
		FFileHelper::LoadFileToArray(Bytes, *Path);
		FREMesh Mesh;
		FString Error;
		if (!RE2UE::ReadMesh(Bytes, Path, Mesh, Error))
		{
			AddError(Error);
			return false;
		}
		TArray<UMaterialInterface*> Materials;
		Materials.Init(UMaterial::GetDefaultMaterial(MD_Surface), Mesh.Materials.Num());
		FBox3f Expected(ForceInit);
		for (const auto& V : Mesh.LODs[0].Vertices)
		{
			Expected += FVector3f(V.Position.X * 100.f, V.Position.Z * 100.f, V.Position.Y * 100.f);
		}
		if (I == 0)
		{
			UStaticMesh* Asset = NewObject<UStaticMesh>();
			if (!TestTrue(TEXT("Build real StaticMesh"), RE2UE::BuildStatic(Asset, Mesh, Materials, Path, Error)))
			{
				AddInfo(Error);
				return false;
			}
			TestTrue(
			    TEXT("Static render triangles"), Asset->GetRenderData()->LODResources[0].GetNumTriangles() == 9199);
			TestTrue(TEXT("Static bounds center uses source lateral position"),
			    FVector3f(Asset->GetBounds().Origin).Equals(Expected.GetCenter(), .01f));
			TestTrue(TEXT("Bounds calibrated in centimetres"),
			    FVector3f(Asset->GetBounds().BoxExtent).Equals(Expected.GetExtent(), .01f));
			TestEqual(TEXT("Four material slots"), Asset->GetStaticMaterials().Num(), 4);
			TestTrue(TEXT("Native import source"),
			    Asset->GetAssetImportData()->GetFirstFilename().EndsWith(TEXT("sm82_025_00.mesh.240423143")));
		}
		else
		{
			USkeletalMesh* Asset = NewObject<USkeletalMesh>();
			USkeleton* Skeleton = NewObject<USkeleton>();
			if (!TestTrue(TEXT("Build real SkeletalMesh"),
			        RE2UE::BuildSkeletal(Asset, Skeleton, Mesh, Materials, Path, Error)))
			{
				AddInfo(Error);
				return false;
			}
			TestEqual(TEXT("Skeleton retained"), Skeleton->GetReferenceSkeleton().GetNum(), 4);
			const auto* Render = Asset->GetResourceForRendering();
			if (!TestTrue(TEXT("All skeletal source LODs"), Render && Render->LODRenderData.Num() == Mesh.SourceLODCount))
			{
				return false;
			}
			TestEqual(TEXT("Skeletal render triangles"), Render->LODRenderData[0].GetTotalFaces(), 4352u);
			TestTrue(TEXT("Skeletal bounds center uses source lateral position"),
			    FVector3f(Asset->GetImportedBounds().Origin).Equals(Expected.GetCenter(), .01f));
			TestTrue(TEXT("Skeletal calibrated bounds"),
			    FVector3f(Asset->GetImportedBounds().BoxExtent).Equals(Expected.GetExtent(), .01f));
			TestTrue(TEXT("Native skeletal source"),
			    Asset->GetAssetImportData()->GetFirstFilename().EndsWith(TEXT("wp05_009.mesh.240423143")));
			Mesh.Bones[0].Local.M[3][0] += 1.f;
			if (!TestTrue(TEXT("Rebuild changed reference pose"),
			        RE2UE::BuildSkeletal(Asset, Skeleton, Mesh, Materials, Path, Error)))
			{
				return false;
			}
			TestTrue(TEXT("Same bone count refreshes inverse bind matrices"),
			    Asset->GetRefBasesInvMatrix()[0].Equals(
			        FMatrix44f(RE2UE::ConvertBoneTransformToUE(Mesh.Bones[0].Local).ToMatrixWithScale().Inverse()),
			        1.e-4f));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRESaveAssetsTest,
    "RE2UE.Import.SaveAssets",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESaveAssetsTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("240423143")},
	    {TEXT("MDF2_VERSION"), TEXT("40")},
	    {TEXT("TEX_VERSION"), TEXT("760230703")}};
	FRESourceBinding Binding;
	Binding.Id = TEXT("DD2");
	Binding.LibraryId = TEXT("DD2");
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	FREOperationRequest Request;
	Request.LibraryId = TEXT("DD2");
	Request.BindingId = TEXT("DD2");
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Automated");
	Request.bReplaceExisting = true;
	TSet<FString> Completed;
	const FString Samples[] = {
	    TEXT("environment/props/sm8x/sm82/sm82_025/sm82_025_00.mesh"), TEXT("character/wp/wp05/009/wp05_009.mesh")};
	for (const auto& Path : Samples)
	{
		FREAssetEntry Entry;
		Entry.Path = Path;
		Entry.Key = Path;
		Entry.Type = TEXT("mesh");
		auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
		if (!TestTrue(TEXT("Prepare decoded dependencies"), Prepared.Result.Outcome == EREItemOutcome::Validated))
		{
			for (const auto& I : Prepared.Result.Issues)
			{
				AddInfo(I.Message);
			}
			return false;
		}
		FREItemResult Result = Prepared.Result;
		if (!TestTrue(TEXT("Create and save actual asset graph"),
		        RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
		{
			for (const auto& I : Result.Issues)
			{
				AddInfo(I.Message);
			}
			return false;
		}
		TestEqual(TEXT("Imported result"), Result.Outcome, EREItemOutcome::Imported);
		TestTrue(TEXT("Has main and dependencies"), Result.Assets.Num() > 5);
		for (const auto& Asset : Result.Assets)
		{
			TestTrue(TEXT("Flat placement"), Asset.StartsWith(Request.FlatTarget + TEXT("/")));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREOverwriteTest,
    "RE2UE.Import.OverwriteAndConflicts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREOverwriteTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("240423143")},
	    {TEXT("MDF2_VERSION"), TEXT("40")},
	    {TEXT("TEX_VERSION"), TEXT("760230703")}};
	FRESourceBinding Binding;
	Binding.Id = TEXT("DD2");
	Binding.LibraryId = TEXT("DD2");
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Path = TEXT("character/wp/wp05/009/wp05_009.mesh");
	Entry.Key = Entry.Path;
	Entry.Type = TEXT("mesh");
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Automated");
	Request.bReplaceExisting = true;
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	TSet<FString> Completed;
	auto Result = Prepared.Result;
	if (!TestTrue(TEXT("Preparation"), Result.Outcome == EREItemOutcome::Validated))
	{
		return false;
	}
	if (!TestTrue(TEXT("First save"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		return false;
	}
	auto* Original = CastChecked<USkeletalMesh>(RE2UE::ExistingAsset(Result.MainAsset));
	auto* OriginalSkeleton = Original->GetSkeleton();
	auto* OriginalMaterial = Original->GetMaterials()[0].MaterialInterface.Get();
	auto* Material = CastChecked<UMaterialInstanceConstant>(OriginalMaterial);
	Material->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("RoughnessScale")), .123f);
	Request.bReplaceExisting = false;
	Completed.Reset();
	Result = Prepared.Result;
	TestTrue(TEXT("Skip existing"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestEqual(TEXT("Skip reported"), Result.Outcome, EREItemOutcome::Skipped);
	float Scalar = 0;
	Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RoughnessScale")), Scalar);
	TestEqual(TEXT("Skip preserves manual material parameter"), Scalar, .123f);
	Request.bReplaceExisting = true;
	Completed.Reset();
	Result = Prepared.Result;
	if (!TestTrue(TEXT("Overwrite saved"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		return false;
	}
	TestTrue(TEXT("Skeletal object retained"), RE2UE::ExistingAsset(Result.MainAsset) == Original);
	TestTrue(TEXT("Skeleton reference retained"), Original->GetSkeleton() == OriginalSkeleton);
	TestTrue(TEXT("Material reference retained"), Original->GetMaterials()[0].MaterialInterface == OriginalMaterial);
	Material->GetScalarParameterValue(FMaterialParameterInfo(TEXT("RoughnessScale")), Scalar);
	TestTrue(TEXT("Owned parameter updated"), !FMath::IsNearlyEqual(Scalar, .123f));
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Conflict_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString WrongPath = RE2UE::TargetPackage(Request, Entry.Path, TEXT("SK_"));
	auto* Wrong = NewObject<UTexture2D>(
	    CreatePackage(*WrongPath), FName(FPackageName::GetShortName(WrongPath)), RF_Public | RF_Standalone);
	Completed.Reset();
	Result = Prepared.Result;
	TestFalse(TEXT("Wrong class blocked before writes"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestTrue(TEXT("Precise type error"),
	    Result.Issues.ContainsByPredicate([](const auto& I) { return I.Code == TEXT("TypeConflict"); }));
	TestTrue(TEXT("Wrong class not deleted"), RE2UE::ExistingAsset(WrongPath) == Wrong);
	Wrong->ClearFlags(RF_Public | RF_Standalone);
	Wrong->MarkAsGarbage();
	// Point only MESH and MDF at an isolated source root: existing materials must
	// retain their own texture references without requiring the missing TEX files.
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Automated");
	Request.bReplaceExisting = false;
	const FString CopyRoot = FPaths::ProjectSavedDir() / TEXT("RE2UE/ReuseSource");
	const FString MdfSource =
	    Prepared.Files.FindByPredicate([](const auto& File) { return File.Path.EndsWith(TEXT(".mdf2.40")); })->Path;
	for (const FString& Source : {Prepared.Source, MdfSource})
	{
		FString Relative = Source;
		FPaths::MakePathRelativeTo(Relative, *(Binding.Root + TEXT("/")));
		const FString Dest = CopyRoot / Relative;
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Dest), true);
		TestEqual(TEXT("Copy isolated fixture"), IFileManager::Get().Copy(*Dest, *Source, true), COPY_OK);
	}
	RE2UE::FREPrepareReuse Reuse;
	Reuse.Request = Request;
	for (const auto& Target : RE2UE::Targets(Prepared, Request))
	{
		if (Target.Class == UMaterialInstanceConstant::StaticClass())
		{
			Reuse.Materials.Add(Target.Package);
		}
	}
	Binding.Root = FPaths::ConvertRelativePathToFull(CopyRoot);
	auto Kept = RE2UE::Prepare(Library, Entry, Binding, true, &Reuse);
	TestEqual(
	    TEXT("Existing materials do not need missing texture sources"), Kept.Result.Outcome, EREItemOutcome::Validated);
	TestEqual(TEXT("Reused materials create no texture work"), Kept.Textures.Num(), 0);
	TestEqual(TEXT("Explicit validation still checks missing textures"),
	    RE2UE::Prepare(Library, Entry, Binding, false).Result.Outcome,
	    EREItemOutcome::Failed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FRESkinPoseTest, "RE2UE.Import.SkinPose", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRESkinPoseTest::RunTest(const FString&)
{
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/RE2UEAcceptance/Automated/SK_wp05_009.SK_wp05_009"));
	if (!TestNotNull(TEXT("Saved skeletal mesh reopened"), Mesh))
	{
		return false;
	}
	auto* Component = NewObject<UPoseableMeshComponent>();
	Component->SetSkinnedAssetAndUpdate(Mesh);
	Component->RegisterComponentWithWorld(GEditor->GetEditorWorldContext().World());
	Component->RefreshBoneTransforms();
	auto& LOD = Mesh->GetResourceForRendering()->LODRenderData[0];
	auto* Weights = LOD.GetSkinWeightVertexBuffer();
	TArray<FVector3f> Rest;
	for (uint32 I = 0; I < LOD.GetNumVertices(); ++I)
	{
		uint32 Total = 0;
		for (uint32 J = 0; J < Weights->GetMaxBoneInfluences(); ++J)
		{
			Total += Weights->GetBoneWeight(I, J);
		}
		TestTrue(TEXT("Render skin weights normalized"), FMath::Abs(double(Total) / 65535. - 1.) <= 1.e-4);
		Rest.Add(USkinnedMeshComponent::GetSkinnedVertexPosition(Component, I, LOD, *Weights));
		TestTrue(TEXT("Reference pose preserves mesh position"),
		    Rest.Last().Equals(LOD.StaticVertexBuffers.PositionVertexBuffer.VertexPosition(I), .01f));
	}
	const FTransform Original = Component->GetBoneTransformByName(TEXT("Main"), EBoneSpaces::ComponentSpace);
	FTransform Moved = Original;
	const FVector Shift(10, 20, 30);
	Moved.AddToTranslation(Shift);
	Component->SetBoneTransformByName(TEXT("Main"), Moved, EBoneSpaces::ComponentSpace);
	Component->RefreshBoneTransforms();
	int32 MovedVertices = 0;
	for (int32 I = 0; I < Rest.Num(); ++I)
	{
		const FVector3f Position = USkinnedMeshComponent::GetSkinnedVertexPosition(Component, I, LOD, *Weights);
		if (!Position.Equals(Rest[I], .01f))
		{
			++MovedVertices;
			TestTrue(TEXT("Pose follows translated hierarchy"), Position.Equals(Rest[I] + FVector3f(Shift), .01f));
		}
	}
	TestTrue(TEXT("Actual skinned vertices respond to bone pose"), MovedVertices > Rest.Num() / 2);
	Component->SetBoneTransformByName(TEXT("Main"), Original, EBoneSpaces::ComponentSpace);
	Component->RefreshBoneTransforms();
	for (int32 I = 0; I < Rest.Num(); ++I)
	{
		TestTrue(TEXT("Pose restores exactly"),
		    USkinnedMeshComponent::GetSkinnedVertexPosition(Component, I, LOD, *Weights).Equals(Rest[I], .01f));
	}
	Component->DestroyComponent();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRECleanupTest,
    "RE2UE.Import.FailedBuildCleanup",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FRECleanupTest::RunTest(const FString&)
{
	FREAssetLibrary Library;
	Library.Id = TEXT("DD2");
	Library.Game = TEXT("DD2");
	Library.Versions = {{TEXT("MESH_VERSION"), TEXT("260421070")},
	    {TEXT("MDF2_VERSION"), TEXT("51")},
	    {TEXT("TEX_VERSION"), TEXT("251211553")}};
	FRESourceBinding Binding;
	Binding.Id = TEXT("DD2");
	Binding.LibraryId = TEXT("DD2");
	Binding.Game = TEXT("DD2");
	Binding.Platform = TEXT("stm");
	Binding.Root = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_CURRENT_SOURCE_ROOT"));
	FREAssetEntry Entry;
	Entry.Path = TEXT("character/wp/wp05/009/wp05_009.mesh");
	Entry.Key = Entry.Path;
	Entry.Type = TEXT("mesh");
	FREOperationRequest Request;
	Request.Mode = EREImportMode::Flat;
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/Cleanup_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	auto Prepared = RE2UE::Prepare(Library, Entry, Binding, true);
	auto Result = Prepared.Result;
	if (!TestEqual(TEXT("Source prepared"), Result.Outcome, EREItemOutcome::Validated))
	{
		return false;
	}
	const FString SkeletonPath = RE2UE::TargetPackage(Request, Entry.Path, TEXT("SKEL_"));
	auto* ExistingSkeleton = NewObject<USkeleton>(
	    CreatePackage(*SkeletonPath), FName(FPackageName::GetShortName(SkeletonPath)), RF_Public | RF_Standalone);
	TSet<FString> Completed;
	TestFalse(TEXT("Incompatible reused skeleton rejects build"),
	    RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestEqual(TEXT("Failure reported"), Result.Outcome, EREItemOutcome::Failed);
	TestTrue(TEXT("Existing skeleton preserved"), RE2UE::ExistingAsset(SkeletonPath) == ExistingSkeleton);
	for (const auto& Target : RE2UE::Targets(Prepared, Request))
	{
		if (Target.Package != SkeletonPath)
		{
			TestTrue(
			    TEXT("Incomplete new object deleted through editor"), RE2UE::ExistingAsset(Target.Package) == nullptr);
			TestFalse(TEXT("No incomplete package saved"), FPackageName::DoesPackageExist(Target.Package));
		}
	}
	TestTrue(TEXT("Failure adds no completed identities"), Completed.IsEmpty());
	ExistingSkeleton->ClearFlags(RF_Public | RF_Standalone);
	ExistingSkeleton->MarkAsGarbage();
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/SaveBlocked_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Blocker = FPackageName::LongPackageNameToFilename(Request.FlatTarget);
	if (!TestTrue(TEXT("Create isolated save obstruction"),
	        FFileHelper::SaveStringToFile(TEXT("intentional file in place of output directory"), *Blocker)))
	{
		return false;
	}
	AddExpectedError(
	    TEXT("Error (moving|deleting) file .*T_wp05_009_0_0_albd"), EAutomationExpectedErrorFlags::Contains, 0);
	Result = Prepared.Result;
	TestFalse(TEXT("Save failure reported"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	TestEqual(TEXT("Save failure is not success"), Result.Outcome, EREItemOutcome::Failed);
	IFileManager::Get().Delete(*Blocker);
	for (const auto& Target : RE2UE::Targets(Prepared, Request))
	{
		TestTrue(TEXT("New objects removed after save failure"), RE2UE::ExistingAsset(Target.Package) == nullptr);
		TestFalse(TEXT("No failed save mapped as asset"), FPackageName::DoesPackageExist(Target.Package));
	}
	Request.FlatTarget = TEXT("/Game/RE2UEAcceptance/LockedOverwrite_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	Request.bReplaceExisting = true;
	Result = Prepared.Result;
	Completed.Reset();
	if (!TestTrue(TEXT("Create isolated existing output for overwrite failure"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result)))
	{
		return false;
	}
	Completed.Reset();
	const FString LockedPackage = RE2UE::TextureTargetPackage(Request, Prepared.Textures[0].LogicalPath, Prepared.Textures[0].bSRGB);
	const FString LockedFilename =
	    FPackageName::LongPackageNameToFilename(LockedPackage, FPackageName::GetAssetPackageExtension());
	TUniquePtr<IFileHandle> Lock(FPlatformFileManager::Get().GetPlatformFile().OpenRead(*LockedFilename, false));
	if (!TestTrue(TEXT("Lock existing output against writes"), Lock.IsValid()))
	{
		return false;
	}
	Result = Prepared.Result;
	TestFalse(TEXT("Failed overwrite reported"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
	Lock.Reset();
	TestTrue(TEXT("Failed overwrite retains existing object"), RE2UE::ExistingAsset(LockedPackage) != nullptr);
	TestTrue(TEXT("Partial modifications explicitly reported"),
	    Result.Issues.ContainsByPredicate(
	        [](const auto& Issue) { return Issue.Code == TEXT("ModifiedNotRolledBack"); }));
	for (bool bExistingMaterial : {false, true})
	{
		Request.FlatTarget =
		    TEXT("/Game/RE2UEAcceptance/MixedFailure_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const FString ExistingPath =
		    bExistingMaterial
		        ? RE2UE::TargetPackage(Request,
		              FPaths::GetPath(Prepared.LogicalPath) / (Prepared.Materials[0].Data.Name + TEXT(".material")),
		              TEXT("MI_"))
		        : RE2UE::TextureTargetPackage(Request, Prepared.Textures[0].LogicalPath, Prepared.Textures[0].bSRGB);
		UObject* Existing = NewObject<UObject>(CreatePackage(*ExistingPath),
		    bExistingMaterial ? UMaterialInstanceConstant::StaticClass() : UTexture2D::StaticClass(),
		    FName(FPackageName::GetShortName(ExistingPath)),
		    RF_Public | RF_Standalone);
		const FString MixedBlocker = FPackageName::LongPackageNameToFilename(Request.FlatTarget);
		if (!TestTrue(TEXT("Mixed graph save obstruction"), FFileHelper::SaveStringToFile(TEXT("test"), *MixedBlocker)))
		{
			return false;
		}
		Completed.Reset();
		Result = Prepared.Result;
		TestFalse(TEXT("Mixed graph failure reported"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
		IFileManager::Get().Delete(*MixedBlocker);
		TestTrue(TEXT("Modified existing object retained"), RE2UE::ExistingAsset(ExistingPath) == Existing);
		TestNull(TEXT("Failed new main cannot be skipped on retry"),
		    RE2UE::ExistingAsset(RE2UE::TargetPackage(Request, Entry.Path, TEXT("SK_"))));
		for (const auto& Texture : Prepared.Textures)
		{
			const FString Target = RE2UE::TextureTargetPackage(Request, Texture.LogicalPath, Texture.bSRGB);
			const auto& Material = Prepared.Materials[0];
			bool bExtraNeeded = false;
			for (const auto& Extra : Material.ExtraTextures)
			{
				bExtraNeeded |= Extra.Value == Texture.LogicalPath && Material.ExtraSRGBTextures.Contains(Extra.Key) == Texture.bSRGB;
			}
			const bool bNeeded = bExistingMaterial &&
			    ((Texture.bSRGB ? (Texture.LogicalPath == Material.BaseTexture || Texture.LogicalPath == Material.EmissiveTexture)
			                   : (Texture.LogicalPath == Material.NormalTexture || Texture.LogicalPath == Material.MaskTexture)) ||
			        bExtraNeeded);
			TestEqual(TEXT("Only existing or actually referenced textures survive"),
			    RE2UE::ExistingAsset(Target) != nullptr,
			    Target == ExistingPath || bNeeded);
		}
		Result = Prepared.Result;
		TestTrue(TEXT("Retry after removing the save obstruction succeeds"), RE2UE::ImportPrepared(Prepared, Request, Completed, Result));
		for (const FString& Asset : Result.Assets)
		{
			TestTrue(TEXT("Retry saves retained dependencies, including MR parents"), FPackageName::DoesPackageExist(Asset));
		}
	}
	return true;
}
