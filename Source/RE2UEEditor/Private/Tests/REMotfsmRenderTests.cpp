#include "Animation/AnimInstance.h"
#include "Animation/AnimNode_StateMachine.h"
#include "AssetCompilingManager.h"
#include "Components/LightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Blueprint.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "ImageUtils.h"
#include "Interfaces/IPluginManager.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "RHI.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ShaderCompiler.h"
#include "Tests/AutomationCommon.h"
#include "TextureResource.h"
#include "UnrealClient.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmRenderTest, "RE2UE.MotionFSMRender.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmRenderTest::RunTest(const FString&)
{
	if (GUsingNullRHI)
	{
		AddWarning(TEXT("Skipped RE2UE.MotionFSMRender.Real: a real rendering device is required; NullRHI is not visual acceptance."));
		return true;
	}
	FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_LOCOMOTION_MANIFEST"));
	if (ManifestPath.IsEmpty())
	{
		ManifestPath = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motfsm-2026-11-13/real-import-manifest.json");
	}
	const FString Acceptance = FPaths::GetPath(ManifestPath);
	FString CaptureMode;
	FParse::Value(FCommandLine::Get(), TEXT("RE2UECapture="), CaptureMode);
	const bool bRefPose = FParse::Param(FCommandLine::Get(), TEXT("RE2UERefPose"));
	if (!TestTrue(TEXT("Known diagnostic capture mode"), CaptureMode.IsEmpty() || CaptureMode == TEXT("BaseColor") || CaptureMode == TEXT("Normal")))
	{
		return false;
	}
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read saved locomotion manifest"), FFileHelper::LoadFileToString(Json, *ManifestPath)) ||
	    !TestTrue(TEXT("Parse saved locomotion manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest)))
	{
		return false;
	}
	auto* Blueprint = LoadObject<UBlueprint>(nullptr, *Manifest->GetStringField(TEXT("character_blueprint")));
	if (!TestNotNull(TEXT("Load saved locomotion character"), Blueprint) || !TestNotNull(TEXT("Load saved generated class"), Blueprint->GeneratedClass.Get()))
	{
		return false;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	FTestWorldWrapper Runtime;
	if (!TestTrue(TEXT("Create isolated rendering world"), Runtime.CreateTestWorld(EWorldType::Game)))
	{
		return false;
	}
	UWorld* World = Runtime.GetTestWorld();
	FActorSpawnParameters Spawn;
	Spawn.ObjectFlags |= RF_Transient;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Character = World->SpawnActor<ACharacter>(Blueprint->GeneratedClass, FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Spawn saved generated character class"), Character))
	{
		return false;
	}
	if (!TestTrue(TEXT("Begin isolated graph playback"), Runtime.BeginPlayInTestWorld()))
	{
		return false;
	}
	USkeletalMeshComponent* Component = Character->GetMesh();
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
	Movement->SetComponentTickEnabled(false);
	Component->SetComponentTickEnabled(false);
	Component->SetForcedLOD(1);
	Component->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Component->bEnableUpdateRateOptimizations = false;
	Component->SetForceRefPose(bRefPose);
	// Only the transient component uses the engine diagnostic grid material; saved materials stay intact.
	for (int32 Material = 0; Material < Component->GetNumMaterials(); ++Material)
	{
		Component->SetMaterial(Material, UMaterial::GetDefaultMaterial(MD_Surface));
	}
	UAnimInstance* Instance = Component->GetAnimInstance();
	if (!TestNotNull(TEXT("Saved ABP executes on character"), Instance))
	{
		return false;
	}
	auto* Weapon = FindFProperty<FBoolProperty>(Instance->GetClass(), TEXT("WeaponMode"));
	if (!TestNotNull(TEXT("Runtime weapon mode parameter"), Weapon))
	{
		return false;
	}
	const int32 Machine = Instance->GetStateMachineIndex(TEXT("Locomotion"));
	if (!TestTrue(TEXT("Find saved locomotion state machine"), Machine != INDEX_NONE))
	{
		return false;
	}
	auto Advance = [&](FVector Velocity, EMovementMode Mode, bool bWeapon, int32 Frames)
	{
		Movement->SetMovementMode(Mode);
		Weapon->SetPropertyValue_InContainer(Instance, bWeapon);
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Movement->Velocity = Velocity;
			Runtime.TickTestWorld(1.f / 60.f);
			Component->TickAnimation(1.f / 60.f, false);
			Component->RefreshBoneTransforms();
		}
		Component->UpdateComponentToWorld();
		Component->UpdateBounds();
		Component->MarkRenderTransformDirty();
		Component->MarkRenderDynamicDataDirty();
	};
	Advance(FVector::ZeroVector, MOVE_Walking, false, 30);
	const FVector Center = Component->Bounds.Origin;
	const double Radius = Component->Bounds.BoxExtent.Size();
	if (!TestTrue(TEXT("Body has nonzero framing bounds"), Radius > 1.))
	{
		return false;
	}
	const FVector CameraLocation = Center + FVector(1., 1., .2).GetSafeNormal() * Radius * 4.;
	const FRotator CameraRotation = (Center - CameraLocation).Rotation();
	// All three original lights were above the subject. A lower frontal studio
	// fill provides a controlled test of the dark downward-facing surfaces.
	const FRotator LightRotations[] = {FRotator(-35, -125, 0), FRotator(-20, 30, 0), FRotator(-55, 130, 0), FRotator(30, -135, 0)};
	const float Intensities[] = {4.f, 1.5f, 2.f, 2.f};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(LightRotations); ++Index)
	{
		auto* Light = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, LightRotations[Index], Spawn);
		if (!TestNotNull(TEXT("Spawn inspection light"), Light))
		{
			return false;
		}
		Light->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Light->GetLightComponent()->SetIntensity(Intensities[Index]);
		Light->GetLightComponent()->SetLightColor(FLinearColor::White);
		Light->GetLightComponent()->SetCastShadows(Index == 0);
	}
	auto* CaptureActor = World->SpawnActor<ASceneCapture2D>(CameraLocation, CameraRotation, Spawn);
	if (!TestNotNull(TEXT("Spawn RHI scene capture"), CaptureActor))
	{
		return false;
	}
	USceneCaptureComponent2D* Capture = CaptureActor->GetCaptureComponent2D();
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->ProjectionType = ECameraProjectionMode::Orthographic;
	Capture->OrthoWidth = static_cast<float>(Radius * 2.8);
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	if (CaptureMode == TEXT("BaseColor"))
	{
		Capture->CaptureSource = ESceneCaptureSource::SCS_BaseColor;
	}
	else if (CaptureMode == TEXT("Normal"))
	{
		Capture->CaptureSource = ESceneCaptureSource::SCS_Normal;
	}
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
	Target->ClearColor = FLinearColor(.025f, .035f, .05f, 1.f);
	Target->InitCustomFormat(1280, 960, PF_B8G8R8A8, false);
	Target->UpdateResourceImmediate(true);
	Capture->TextureTarget = Target;
	FAssetCompilingManager::Get().FinishAllCompilation();
	GShaderCompilingManager->FinishAllCompilation();
	const FString Directory = Acceptance / (TEXT("render") + (CaptureMode.IsEmpty() ? FString() : TEXT("-") + CaptureMode.ToLower()) + (bRefPose ? TEXT("-refpose") : TEXT("")));
	if (!TestTrue(TEXT("Create render evidence directory"), IFileManager::Get().MakeDirectory(*Directory, true)))
	{
		return false;
	}
	// Finish the actual source Start clip before capturing Move. Its duration differs by game.
	Advance(FVector(150, 0, 0), MOVE_Walking, false, 12);
	if (!TestEqual(TEXT("Render playback enters source Start"), Instance->GetCurrentStateName(Machine), FName(TEXT("Start")))) return false;
	const int32 StartIndex = Instance->GetStateMachineInstance(Machine)->GetStateIndex(TEXT("Start"));
	const float StartLength = Instance->GetRelevantAnimLength(Machine, StartIndex);
	const float StartRemaining = Instance->GetRelevantAnimTimeRemaining(Machine, StartIndex);
	if (!TestTrue(TEXT("Render Start exposes its actual source duration"), FMath::IsFinite(StartLength) && StartLength > 0 &&
	    FMath::IsFinite(StartRemaining) && StartRemaining > .12f && StartRemaining <= StartLength)) return false;
	const int32 BeforeThresholdFrames = FMath::Max(0, FMath::FloorToInt((StartRemaining - .12f) * 60.f) - 1);
	Advance(FVector(150, 0, 0), MOVE_Walking, false, BeforeThresholdFrames);
	if (!TestEqual(TEXT("Render Start remains active before its ending threshold"), Instance->GetCurrentStateName(Machine), FName(TEXT("Start"))) ||
	    !TestTrue(TEXT("Render source Start has not reached the threshold"), Instance->GetRelevantAnimTimeRemaining(Machine, StartIndex) > .12f)) return false;
	Advance(FVector(150, 0, 0), MOVE_Walking, false, 4);
	if (!TestEqual(TEXT("Render reaches Move after the source ending threshold"), Instance->GetCurrentStateName(Machine), FName(TEXT("Move")))) return false;
	AddInfo(FString::Printf(TEXT("Rendered Start duration %.6f seconds; transition threshold 0.12 seconds remaining"), StartLength));
	struct FFrame
	{
		const TCHAR* Name;
		FVector Velocity;
		EMovementMode Mode;
		bool bWeapon;
		int32 Steps;
		FName ExpectedState;
	};
	const TArray<FFrame> Frames{{TEXT("normal_move"), FVector(150, 0, 0), MOVE_Walking, false, 45, TEXT("Move")},
	    {TEXT("weapon_move"), FVector(150, 0, 0), MOVE_Walking, true, 45, TEXT("Move")},
	    {TEXT("jump"), FVector(150, 0, 300), MOVE_Falling, false, 20, TEXT("Jump")},
	    {TEXT("fall"), FVector(150, 0, -300), MOVE_Falling, false, 20, TEXT("Fall")}};
	TArray<TSharedPtr<FJsonValue>> Captures;
	for (const FFrame& Frame : Frames)
	{
		Advance(Frame.Velocity, Frame.Mode, Frame.bWeapon, Frame.Steps);
		TestEqual(FString(TEXT("Rendered native state: ")) + Frame.Name, Instance->GetCurrentStateName(Machine), Frame.ExpectedState);
		World->SendAllEndOfFrameUpdates();
		FlushRenderingCommands();
		Capture->CaptureScene();
		FlushRenderingCommands();
		TArray<FColor> Pixels;
		if (!TestTrue(TEXT("Read actual RHI pixels"), Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels)) || !TestEqual(TEXT("Full capture dimensions"), Pixels.Num(), 1280 * 960))
		{
			return false;
		}
		int32 BrightPixels = 0;
		for (const FColor& Pixel : Pixels)
		{
			if (int32(Pixel.R) + int32(Pixel.G) + int32(Pixel.B) > 3 * 64)
			{
				++BrightPixels;
			}
		}
		TestTrue(TEXT("Capture contains nonempty bright image content; this is not visual acceptance"), BrightPixels > Pixels.Num() / 100);
		const FString Filename = Directory / (FString(TEXT("ch00_")) + Frame.Name + TEXT(".png"));
		TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*Filename));
		if (!TestNotNull(TEXT("Open screenshot PNG"), Output.Get()) || !TestTrue(TEXT("Export RHI capture PNG"), FImageUtils::ExportRenderTarget2DAsPNG(Target, *Output)))
		{
			return false;
		}
		Output->Close();
		TestFalse(TEXT("PNG completes without errors"), Output->IsError());
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("png"), Filename);
		Row->SetStringField(TEXT("state"), Instance->GetCurrentStateName(Machine).ToString());
		Row->SetStringField(TEXT("velocity"), Frame.Velocity.ToString());
		Row->SetBoolField(TEXT("weapon_mode"), Frame.bWeapon);
		Row->SetNumberField(TEXT("bright_pixels"), BrightPixels);
		Captures.Add(MakeShared<FJsonValueObject>(Row));
		AddInfo(Filename);
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("character_blueprint"), Blueprint->GetPathName());
	Report->SetStringField(TEXT("mesh"), Component->GetSkeletalMeshAsset()->GetPathName());
	Report->SetStringField(TEXT("animation_class"), Instance->GetClass()->GetPathName());
	Report->SetStringField(TEXT("material"), UMaterial::GetDefaultMaterial(MD_Surface)->GetPathName());
	Report->SetStringField(TEXT("bright_pixel_definition"), TEXT("Arithmetic mean of RGB exceeds 64/255. This detects nonempty bright content, not geometry coverage or visual correctness."));
	TArray<TSharedPtr<FJsonValue>> Lights;
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(LightRotations); ++Index)
	{
		auto Light = MakeShared<FJsonObject>();
		Light->SetStringField(TEXT("rotation"), LightRotations[Index].ToString());
		Light->SetNumberField(TEXT("intensity"), Intensities[Index]);
		Light->SetBoolField(TEXT("casts_shadows"), Index == 0);
		Lights.Add(MakeShared<FJsonValueObject>(Light));
	}
	Report->SetArrayField(TEXT("directional_lights"), Lights);
	Report->SetStringField(TEXT("capture_mode"), CaptureMode.IsEmpty() ? TEXT("FinalColorLDR") : CaptureMode);
	Report->SetBoolField(TEXT("force_reference_pose"), bRefPose);
	Report->SetStringField(
	    TEXT("scope"), TEXT("Saved native character/animation graphs with controlled movement inputs. Does not verify full movement physics, source materials or game equivalence."));
	Report->SetStringField(TEXT("camera_location"), CameraLocation.ToString());
	Report->SetStringField(TEXT("camera_rotation"), CameraRotation.ToString());
	Report->SetNumberField(TEXT("orthographic_width_cm"), Capture->OrthoWidth);
	Report->SetNumberField(TEXT("source_start_length_seconds"), StartLength);
	Report->SetNumberField(TEXT("source_start_transition_remaining_seconds"), .12);
	Report->SetNumberField(TEXT("source_start_advance_frames"), 12 + BeforeThresholdFrames + 4);
	Report->SetArrayField(TEXT("frames"), Captures);
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	TestTrue(TEXT("Save four-frame render provenance"), FFileHelper::SaveStringToFile(Json, *(Directory / TEXT("render-manifest.json"))));
	Runtime.ForwardErrorMessages(this);
	World->SendAllEndOfFrameUpdates();
	FlushRenderingCommands();
	return true;
}
