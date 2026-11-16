#include "Animation/AnimSequence.h"
#include "AssetCompilingManager.h"
#include "Components/LightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Editor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/SkeletalMeshActor.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#include "RHI.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ShaderCompiler.h"
#include "TextureResource.h"
#include "UnrealClient.h"
#include "UObject/Package.h"

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FREMotlistRenderTest, "RE2UE.AnimationRender.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
void FREMotlistRenderTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names = {TEXT("Motlist"), TEXT("Motbank"), TEXT("Offline")};
	Commands = Names;
}

bool FREMotlistRenderTest::RunTest(const FString& Parameters)
{
	if (GUsingNullRHI)
	{
		AddWarning(TEXT("Skipped RE2UE.AnimationRender.Real: a real rendering device is required; NullRHI cannot provide visual acceptance."));
		return true;
	}
	const FString Acceptance =
	    IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / (Parameters == TEXT("Offline") ? TEXT("Saved/Acceptance/motion-offline-2026-11-17") : Parameters == TEXT("Motbank") ? TEXT("Saved/Acceptance/motbank-2026-11-13") : TEXT("Saved/Acceptance/motlist-2026-11-12"));
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read real import manifest"), FFileHelper::LoadFileToString(Json, *(Acceptance / TEXT("real-import-manifest.json")))) ||
	    !TestTrue(TEXT("Parse real import manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest)))
	{
		return false;
	}
	const auto& Animations = Manifest->GetArrayField(TEXT("animations"));
	if (!TestFalse(TEXT("Manifest contains a real imported animation"), Animations.IsEmpty())) return false;
	auto* Mesh = LoadObject<USkeletalMesh>(nullptr, *Manifest->GetStringField(TEXT("mesh")));
	auto* Animation = LoadObject<UAnimSequence>(nullptr, *Animations[0]->AsObject()->GetStringField(TEXT("object_path")));
	if (!TestNotNull(TEXT("Load original imported character mesh"), Mesh) || !TestNotNull(TEXT("Load first real imported animation"), Animation)) return false;
	Animation->WaitOnExistingCompression();
	if (!TestTrue(TEXT("Real animation has compiled playback data"), Animation->IsCompressedDataValid())) return false;
	UWorld* World = GEditor->GetEditorWorldContext().World();
	if (!TestNotNull(TEXT("Editor world exists"), World) ||
	    !TestEqual(TEXT("Render acceptance runs in the isolated engine Entry map"), World->GetOutermost()->GetName(), FString(TEXT("/Engine/Maps/Entry"))))
	{
		return false;
	}

	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags |= RF_Transient;
	TArray<AActor*> Actors;
	ON_SCOPE_EXIT
	{
		for (AActor* Actor : Actors) World->DestroyActor(Actor);
		World->SendAllEndOfFrameUpdates();
		FlushRenderingCommands();
	};
	auto* Character = World->SpawnActor<ASkeletalMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Spawn real character actor"), Character)) return false;
	Actors.Add(Character);
	USkeletalMeshComponent* Component = Character->GetSkeletalMeshComponent();
	Component->SetSkeletalMeshAsset(Mesh);
	Component->SetForcedLOD(1);
	Component->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Component->SetAnimationMode(EAnimationMode::AnimationSingleNode);
	Component->SetAnimation(Animation);
	Component->Stop();
	// A component-only override isolates pose/skin deformation from unverified source materials.
	for (int32 Material = 0; Material < Component->GetNumMaterials(); ++Material)
	{
		Component->SetMaterial(Material, UMaterial::GetDefaultMaterial(MD_Surface));
	}

	const double Duration = Animation->GetPlayLength();
	const TArray<double> Times = {0., Duration * 0.5, Duration, 0.};
	FBox FramingBounds(ForceInit);
	auto SetPose = [Component](double Time, bool bReferencePose)
	{
		Component->SetForceRefPose(bReferencePose);
		Component->SetPosition(static_cast<float>(Time), false);
		Component->TickAnimation(0.f, false);
		Component->RefreshBoneTransforms();
		Component->UpdateComponentToWorld();
		Component->UpdateBounds();
		Component->MarkRenderTransformDirty();
		Component->MarkRenderDynamicDataDirty();
	};
	// Include the neutral mesh pose to distinguish geometry seams from animation deformation.
	for (int32 Frame = 0; Frame < Times.Num(); ++Frame)
	{
		SetPose(Times[Frame], Frame == 3);
		FramingBounds += Component->Bounds.GetBox();
		for (int32 Bone = 0; Bone < Mesh->GetRefSkeleton().GetNum(); ++Bone)
		{
			FramingBounds += Component->GetBoneTransform(Bone).GetLocation();
		}
	}
	const FVector Center = FramingBounds.GetCenter();
	const double Radius = FramingBounds.GetExtent().Size();
	if (!TestTrue(TEXT("Real mesh has nonzero framing bounds"), Radius > 1.)) return false;
	const FVector CameraLocation = Center + FVector(0.5, 1., 0.2).GetSafeNormal() * Radius * 4.;
	const FRotator CameraRotation = (Center - CameraLocation).Rotation();

	const FRotator LightRotations[] = {FRotator(-35, -125, 0), FRotator(-20, 30, 0), FRotator(-55, 130, 0)};
	const float Intensities[] = {4.f, 1.5f, 2.f};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(LightRotations); ++Index)
	{
		auto* Light = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, LightRotations[Index], Spawn);
		if (!TestNotNull(TEXT("Spawn inspection light"), Light)) return false;
		Actors.Add(Light);
		Light->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Light->GetLightComponent()->SetIntensity(Intensities[Index]);
		Light->GetLightComponent()->SetLightColor(FLinearColor::White);
		Light->GetLightComponent()->SetCastShadows(Index == 0);
	}
	auto* CaptureActor = World->SpawnActor<ASceneCapture2D>(CameraLocation, CameraRotation, Spawn);
	if (!TestNotNull(TEXT("Spawn scene capture"), CaptureActor)) return false;
	Actors.Add(CaptureActor);
	USceneCaptureComponent2D* Capture = CaptureActor->GetCaptureComponent2D();
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->ProjectionType = ECameraProjectionMode::Orthographic;
	Capture->OrthoWidth = static_cast<float>(Radius * 2.8);
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->ShowOnlyActorComponents(Character);
	Capture->ShowFlags.SetAntiAliasing(false);
	Capture->ShowFlags.SetMotionBlur(false);
	Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
	Capture->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
	Capture->PostProcessSettings.AutoExposureBias = 0;
	Capture->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Capture->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
	Capture->PostProcessSettings.bOverride_BloomIntensity = true;
	Capture->PostProcessSettings.BloomIntensity = 0;
	auto* Target = NewObject<UTextureRenderTarget2D>(Capture);
	Target->ClearColor = FLinearColor(0.025f, 0.035f, 0.05f, 1.f);
	Target->InitCustomFormat(1280, 960, PF_B8G8R8A8, false);
	Target->UpdateResourceImmediate(true);
	Capture->TextureTarget = Target;
	FAssetCompilingManager::Get().FinishAllCompilation();
	GShaderCompilingManager->FinishAllCompilation();
	World->SendAllEndOfFrameUpdates();
	FlushRenderingCommands();

	const FString Directory = Acceptance / TEXT("render");
	if (!TestTrue(TEXT("Create render evidence directory"), IFileManager::Get().MakeDirectory(*Directory, true))) return false;
	TArray<TSharedPtr<FJsonValue>> Frames;
	for (int32 Frame = 0; Frame < Times.Num(); ++Frame)
	{
		SetPose(Times[Frame], Frame == 3);
		World->SendAllEndOfFrameUpdates();
		FlushRenderingCommands();
		Capture->CaptureScene();
		FlushRenderingCommands();
		TArray<FColor> Pixels;
		if (!TestTrue(TEXT("Read real RHI capture pixels"), Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels))) return false;
		if (!TestEqual(TEXT("Capture dimensions are complete"), Pixels.Num(), 1280 * 960)) return false;
		const FColor Background = Pixels[0];
		int32 VisiblePixels = 0;
		for (const FColor& Pixel : Pixels)
		{
			if (FMath::Abs(int32(Pixel.R) - int32(Background.R)) + FMath::Abs(int32(Pixel.G) - int32(Background.G)) + FMath::Abs(int32(Pixel.B) - int32(Background.B)) > 12)
			{
				++VisiblePixels;
			}
		}
		TestTrue(TEXT("Capture contains visible nonuniform geometry"), VisiblePixels > Pixels.Num() / 100);
		const FString Filename = Directory / FString::Printf(TEXT("%s_pose_%02d.png"), Parameters == TEXT("Offline") ? TEXT("ch53_001") : TEXT("ch20_000"), Frame);
		TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*Filename));
		if (!TestNotNull(TEXT("Open PNG output"), Output.Get())) return false;
		if (!TestTrue(TEXT("Export actual render target as PNG"), FImageUtils::ExportRenderTarget2DAsPNG(Target, *Output))) return false;
		Output->Close();
		TestFalse(TEXT("PNG file completed without a write error"), Output->IsError());
		AddInfo(Filename);
		auto FrameInfo = MakeShared<FJsonObject>();
		FrameInfo->SetStringField(TEXT("png"), Filename);
		FrameInfo->SetNumberField(TEXT("seconds"), Times[Frame]);
		FrameInfo->SetBoolField(TEXT("reference_pose"), Frame == 3);
		FrameInfo->SetNumberField(TEXT("visible_pixels"), VisiblePixels);
		Frames.Add(MakeShared<FJsonValueObject>(FrameInfo));
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("mesh"), Mesh->GetPathName());
	Report->SetStringField(TEXT("animation"), Animation->GetPathName());
	Report->SetStringField(TEXT("material"), TEXT("Component-only engine default surface override"));
	Report->SetStringField(TEXT("camera_location"), CameraLocation.ToString());
	Report->SetStringField(TEXT("camera_rotation"), CameraRotation.ToString());
	Report->SetNumberField(TEXT("orthographic_width_cm"), Capture->OrthoWidth);
	Report->SetArrayField(TEXT("frames"), Frames);
	FString ReportJson;
	TestTrue(TEXT("Save render provenance"), FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&ReportJson)) &&
	    FFileHelper::SaveStringToFile(ReportJson, *(Directory / TEXT("render-manifest.json"))));
	return true;
}
