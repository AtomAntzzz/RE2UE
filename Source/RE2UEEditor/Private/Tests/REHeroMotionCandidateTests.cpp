#include "Formats/REMotlistReader.h"
#include "Import/REAnimationBuilder.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetCompilingManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/LightComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Animation/SkeletalMeshActor.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "ImageUtils.h"
#include "Materials/Material.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "RenderingThread.h"
#include "RHI.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ShaderCompiler.h"
#include "Tests/AutomationCommon.h"
#include "TextureResource.h"
#include "UnrealClient.h"
#include "UObject/SavePackage.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREHeroMotionCandidatesTest, "RE2UE.ThreeGameMotion.HeroCandidates", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREHeroMotionCandidatesTest::RunTest(const FString&)
{
	if (!TestFalse(TEXT("Real RHI required for candidate observation"), GUsingNullRHI))
	{
		return false;
	}
	const FString Path = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_HERO_CANDIDATES"));
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read explicit hero candidate manifest"), FFileHelper::LoadFileToString(Json, *Path)) ||
	    !TestTrue(TEXT("Parse explicit hero candidate manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest)))
	{
		return false;
	}
	const FString Directory = FPaths::GetPath(Path) / TEXT("candidate-render");
	IFileManager::Get().MakeDirectory(*Directory, true);
	TArray<TSharedPtr<FJsonValue>> Results;
	for (const auto& GameValue : Manifest->GetArrayField(TEXT("games")))
	{
		const auto Game = GameValue->AsObject();
		const FString Name = Game->GetStringField(TEXT("game"));
		TStrongObjectPtr<USkeletalMesh> Mesh(LoadObject<USkeletalMesh>(nullptr, *Game->GetStringField(TEXT("mesh"))));
		if (!TestNotNull(TEXT("Load actual imported hero mesh"), Mesh.Get()))
		{
			return false;
		}
		FREMotionList List;
		FString Error;
		TArray<TSharedPtr<FJsonValue>> Stamps;
		auto Read = [&](const FString& Source, FREMotionList& Out)
		{
			TArray<uint8> Bytes;
			if (!TestTrue(*Source, FFileHelper::LoadFileToArray(Bytes, *Source)))
			{
				return false;
			}
			if (!RE2UE::ReadMotlist(Bytes, Source, Out, Error))
			{
				AddError(Error);
				return false;
			}
			auto Stamp = MakeShared<FJsonObject>();
			Stamp->SetStringField(TEXT("path"), Source);
			Stamp->SetNumberField(TEXT("size"), Bytes.Num());
			Stamp->SetStringField(TEXT("modified"), IFileManager::Get().GetTimeStamp(*Source).ToIso8601());
			Stamps.Add(MakeShared<FJsonValueObject>(Stamp));
			return true;
		};
		if (!Read(Game->GetStringField(TEXT("motlist")), List))
		{
			return false;
		}
		TArray<FREMotionClip> Carriers;
		for (const auto& Carrier : Game->GetArrayField(TEXT("carriers")))
		{
			FREMotionList Other;
			if (!Read(Carrier->AsString(), Other))
			{
				return false;
			}
			const auto* Pose = Other.Clips.FindByPredicate([](const FREMotionClip& C) { return C.SlotIndex == 0; });
			if (!TestNotNull(TEXT("Explicit carrier has real default pose"), Pose))
			{
				return false;
			}
			Carriers.Add(*Pose);
		}
		FAssetCompilingManager::Get().FinishAllCompilation();
		FTestWorldWrapper Runtime;
		if (!TestTrue(TEXT("Create isolated observation world"), Runtime.CreateTestWorld(EWorldType::Game)))
		{
			return false;
		}
		UWorld* World = Runtime.GetTestWorld();
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags |= RF_Transient;
		auto* Actor = World->SpawnActor<ASkeletalMeshActor>(FVector::ZeroVector, FRotator(0, -90, 0), Spawn);
		if (!TestNotNull(TEXT("Spawn candidate mesh"), Actor))
		{
			return false;
		}
		auto* Component = Actor->GetSkeletalMeshComponent();
		Component->SetSkeletalMesh(Mesh.Get());
		Component->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		Component->SetComponentTickEnabled(false);
		Component->bEnableUpdateRateOptimizations = false;
		Component->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Component->SetForcedLOD(1);
		for (int32 I = 0; I < Component->GetNumMaterials(); ++I)
		{
			Component->SetMaterial(I, UMaterial::GetDefaultMaterial(MD_Surface));
		}
		if (!TestTrue(TEXT("Begin candidate observation world"), Runtime.BeginPlayInTestWorld()))
		{
			return false;
		}
		const FRotator LightRotations[] = {FRotator(-35, -125, 0), FRotator(-20, 30, 0), FRotator(-55, 130, 0), FRotator(30, -135, 0)};
		const float Intensities[] = {4, 1.5, 2, 2};
		for (int32 I = 0; I < 4; ++I)
		{
			auto* Light = World->SpawnActor<ADirectionalLight>(FVector::ZeroVector, LightRotations[I], Spawn);
			Light->GetLightComponent()->SetMobility(EComponentMobility::Movable);
			Light->GetLightComponent()->SetIntensity(Intensities[I]);
			Light->GetLightComponent()->SetCastShadows(I == 0);
		}
		auto* Camera = World->SpawnActor<ASceneCapture2D>();
		auto* Capture = Camera->GetCaptureComponent2D();
		Capture->bCaptureEveryFrame = false;
		Capture->bCaptureOnMovement = false;
		Capture->ProjectionType = ECameraProjectionMode::Orthographic;
		Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
		Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		Capture->ShowOnlyActorComponents(Actor);
		Capture->ShowFlags.SetAntiAliasing(false);
		Capture->ShowFlags.SetMotionBlur(false);
		Capture->PostProcessSettings.bOverride_AutoExposureMethod = true;
		Capture->PostProcessSettings.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
		Capture->PostProcessSettings.bOverride_AutoExposureBias = true;
		Capture->PostProcessSettings.AutoExposureBias = 0;
		Capture->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Capture->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
		auto* Target = NewObject<UTextureRenderTarget2D>(Capture);
		Target->ClearColor = FLinearColor(.025, .035, .05, 1);
		Target->InitCustomFormat(640, 640, PF_B8G8R8A8, false);
		Target->UpdateResourceImmediate(true);
		Capture->TextureTarget = Target;
		FAssetCompilingManager::Get().FinishAllCompilation();
		GShaderCompilingManager->FinishAllCompilation();
		for (const auto& IdValue : Game->GetArrayField(TEXT("motion_ids")))
		{
			const uint32 ID = uint32(IdValue->AsNumber());
			const auto* Found = List.Clips.FindByPredicate([ID](const FREMotionClip& C) { return C.MotionId == ID; });
			if (!Found)
			{
				Found = List.UnboundActions.FindByPredicate([ID](const FREMotionClip& C) { return C.MotionId == ID; });
			}
			if (!TestNotNull(TEXT("Candidate retains actual source motion ID"), Found))
			{
				return false;
			}
			FREMotionClip Clip = *Found;
			if (Clip.Bones.IsEmpty())
			{
				const auto* Default = List.Clips.FindByPredicate([](const FREMotionClip& C) { return C.SlotIndex == 0; });
				if (!TestNotNull(TEXT("Actual same-list default pose"), Default))
				{
					return false;
				}
				if (!RE2UE::BindMotionSourceRig(Clip, *Default, Carriers, Error))
				{
					AddError(Error);
					return false;
				}
			}
			TArray<FString> Warnings;
			if (!RE2UE::CheckAnimationSkeleton(Clip, Mesh->GetSkeleton(), Error, Warnings))
			{
				AddError(Error);
				return false;
			}
			const FString Package = Game->GetStringField(TEXT("target_folder")) / FString::Printf(TEXT("A_candidate_%u"), ID);
			if (!TestFalse(TEXT("Candidate output folder is unused"), FPackageName::DoesPackageExist(Package)))
			{
				return false;
			}
			TStrongObjectPtr<UAnimSequence> Sequence(NewObject<UAnimSequence>(CreatePackage(*Package), FName(FPackageName::GetShortName(Package)), RF_Public | RF_Standalone));
			if (!RE2UE::BuildAnimation(Sequence.Get(), Mesh->GetSkeleton(), Clip, Clip.MotlistSource, Error))
			{
				AddError(Error);
				return false;
			}
			Sequence->bForceRootLock = true;
			Sequence->RootMotionRootLock = ERootMotionRootLock::AnimFirstFrame;
			Sequence->WaitOnExistingCompression();
			FAssetRegistryModule::AssetCreated(Sequence.Get());
			Sequence->MarkPackageDirty();
			FSavePackageArgs Save;
			Save.TopLevelFlags = RF_Public | RF_Standalone;
			Save.SaveFlags = SAVE_NoError;
			if (!TestTrue(TEXT("Save actual candidate animation"),
			        UPackage::SavePackage(Sequence->GetOutermost(), Sequence.Get(), *FPackageName::LongPackageNameToFilename(Package, FPackageName::GetAssetPackageExtension()), Save)))
			{
				return false;
			}
			Component->SetAnimation(Sequence.Get());
			Component->Play(false);
			Component->Stop();
			Component->SetPosition(0, false);
			Component->TickAnimation(0, false);
			Component->RefreshBoneTransforms();
			Component->UpdateBounds();
			const FVector Center = Component->Bounds.Origin;
			const double Radius = FMath::Max(100., Component->Bounds.BoxExtent.Size());
			Camera->SetActorLocation(Center + FVector(1, 1, .2).GetSafeNormal() * Radius * 4.);
			Camera->SetActorRotation((Center - Camera->GetActorLocation()).Rotation());
			Capture->OrthoWidth = float(Radius * 3.2);
			auto Row = MakeShared<FJsonObject>();
			Row->SetStringField(TEXT("game"), Name);
			Row->SetStringField(TEXT("animation"), Sequence->GetPathName());
			Row->SetStringField(TEXT("source"), Clip.MotlistSource);
			Row->SetNumberField(TEXT("slot"), Clip.SlotIndex);
			Row->SetNumberField(TEXT("motion_id"), ID);
			Row->SetStringField(TEXT("name"), Clip.Name);
			Row->SetArrayField(TEXT("source_files"), Stamps);
			TArray<TSharedPtr<FJsonValue>> CarrierValues, WarningValues, Frames;
			for (const auto& C : Clip.SourceRigCarriers)
			{
				CarrierValues.Add(MakeShared<FJsonValueString>(C));
			}
			for (const auto& W : Warnings)
			{
				WarningValues.Add(MakeShared<FJsonValueString>(W));
			}
			Row->SetArrayField(TEXT("source_carriers"), CarrierValues);
			Row->SetArrayField(TEXT("binding_warnings"), WarningValues);
			for (int32 Phase = 0; Phase < 5; ++Phase)
			{
				const float Time = Sequence->GetPlayLength() * Phase / 4.f;
				Component->SetPosition(Time, false);
				Component->TickAnimation(0, false);
				Component->RefreshBoneTransforms();
				Component->UpdateComponentToWorld();
				Component->UpdateBounds();
				Component->MarkRenderTransformDirty();
				Component->MarkRenderDynamicDataDirty();
				const auto& Pose = Component->GetComponentSpaceTransforms();
				TestTrue(TEXT("Candidate evaluated pose is nonempty and finite"), !Pose.IsEmpty() && !Pose.ContainsByPredicate([](const FTransform& T) { return T.ContainsNaN(); }));
				World->SendAllEndOfFrameUpdates();
				FlushRenderingCommands();
				Capture->CaptureScene();
				FlushRenderingCommands();
				const FString Filename = Directory / FString::Printf(TEXT("%s_%u_%d.png"), *Name, ID, Phase);
				TUniquePtr<FArchive> Output(IFileManager::Get().CreateFileWriter(*Filename));
				if (!TestNotNull(TEXT("Open candidate PNG"), Output.Get()) || !TestTrue(TEXT("Export actual candidate RHI image"), FImageUtils::ExportRenderTarget2DAsPNG(Target, *Output)))
				{
					return false;
				}
				Output->Close();
				auto Frame = MakeShared<FJsonObject>();
				Frame->SetNumberField(TEXT("time"), Time);
				Frame->SetStringField(TEXT("png"), Filename);
				Frames.Add(MakeShared<FJsonValueObject>(Frame));
			}
			Row->SetArrayField(TEXT("frames"), Frames);
			Results.Add(MakeShared<FJsonValueObject>(Row));
		}
		Runtime.ForwardErrorMessages(this);
		World->SendAllEndOfFrameUpdates();
		FlushRenderingCommands();
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetStringField(TEXT("scope"),
	    TEXT(
	        "Actual source candidate motions bound to imported target meshes using explicit source carriers. Root translation locked and diagnostic material used for five-phase pose observation; no game action semantic equivalence claim."));
	Report->SetArrayField(TEXT("candidates"), Results);
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	TestTrue(TEXT("Save candidate identities, source stamps, warnings and frame provenance"), FFileHelper::SaveStringToFile(Json, *(Path + TEXT(".results.json"))));
	return !HasAnyErrors();
}
