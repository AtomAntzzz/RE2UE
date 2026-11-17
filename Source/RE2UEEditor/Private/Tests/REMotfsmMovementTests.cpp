#include "Animation/AnimInstance.h"
#include "AssetCompilingManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Tests/AutomationCommon.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FREMotfsmMovementTest, "RE2UE.MotionFSMMovement.Real", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FREMotfsmMovementTest::RunTest(const FString&)
{
	FString ManifestPath = FPlatformMisc::GetEnvironmentVariable(TEXT("RE2UE_TEST_LOCOMOTION_MANIFEST"));
	if (ManifestPath.IsEmpty())
	{
		ManifestPath = IPluginManager::Get().FindPlugin(TEXT("RE2UE"))->GetBaseDir() / TEXT("Saved/Acceptance/motfsm-2026-11-13/real-import-manifest.json");
	}
	const FString Directory = FPaths::GetPath(ManifestPath);
	FString Json;
	TSharedPtr<FJsonObject> Manifest;
	if (!TestTrue(TEXT("Read saved locomotion manifest"), FFileHelper::LoadFileToString(Json, *ManifestPath)) ||
	    !TestTrue(TEXT("Parse saved locomotion manifest"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Manifest)))
	{
		return false;
	}
	auto* Blueprint = LoadObject<UBlueprint>(nullptr, *Manifest->GetStringField(TEXT("character_blueprint")));
	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("Load saved generated character"), Blueprint) || !TestNotNull(TEXT("Load real collision floor mesh"), Cube) ||
	    !TestNotNull(TEXT("Saved character has compiled class"), Blueprint->GeneratedClass.Get()))
	{
		return false;
	}
	FAssetCompilingManager::Get().FinishAllCompilation();
	FTestWorldWrapper Runtime;
	if (!TestTrue(TEXT("Create isolated movement world"), Runtime.CreateTestWorld(EWorldType::Game)))
	{
		return false;
	}
	UWorld* World = Runtime.GetTestWorld();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0, 0, -50), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Spawn floor with top surface at Z zero"), Floor))
	{
		return false;
	}
	auto* FloorComponent = Floor->GetStaticMeshComponent();
	FloorComponent->SetMobility(EComponentMobility::Movable);
	FloorComponent->SetStaticMesh(Cube);
	FloorComponent->SetWorldScale3D(FVector(100, 100, 1));
	FloorComponent->SetCollisionProfileName(TEXT("BlockAll"));
	FloorComponent->SetMobility(EComponentMobility::Static);
	auto* Character = World->SpawnActor<ACharacter>(Blueprint->GeneratedClass, FVector(0, 0, 100), FRotator::ZeroRotator, Spawn);
	auto* Controller = World->SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("Spawn saved playable character"), Character) || !TestNotNull(TEXT("Spawn local player controller"), Controller))
	{
		return false;
	}
	Controller->SetAsLocalPlayerController();
	Controller->Possess(Character);
	if (!TestTrue(TEXT("Begin movement world play"), Runtime.BeginPlayInTestWorld()))
	{
		return false;
	}
	Character->PawnClientRestart();
	Character->EnableInput(Controller);
	auto* Movement = Character->GetCharacterMovement();
	auto* Component = Character->GetMesh();
	Component->bEnableUpdateRateOptimizations = false;
	Component->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	if (!TestTrue(TEXT("Real CharacterMovement tick remains enabled"), Movement->IsComponentTickEnabled()) || !TestNotNull(TEXT("Generated key bindings installed"), Character->InputComponent.Get()))
	{
		return false;
	}
	auto* Instance = Component->GetAnimInstance();
	if (!TestNotNull(TEXT("Saved animation graph runs on moving character"), Instance))
	{
		return false;
	}
	auto* Speed = FindFProperty<FDoubleProperty>(Instance->GetClass(), TEXT("Speed"));
	auto* Direction = FindFProperty<FDoubleProperty>(Instance->GetClass(), TEXT("Direction"));
	auto* Falling = FindFProperty<FBoolProperty>(Instance->GetClass(), TEXT("IsFalling"));
	auto* Weapon = FindFProperty<FBoolProperty>(Instance->GetClass(), TEXT("WeaponMode"));
	if (!TestNotNull(TEXT("Animation speed input"), Speed) || !TestNotNull(TEXT("Animation direction input"), Direction) || !TestNotNull(TEXT("Animation airborne input"), Falling) ||
	    !TestNotNull(TEXT("Animation weapon input"), Weapon))
	{
		return false;
	}
	const int32 Machine = Instance->GetStateMachineIndex(TEXT("Locomotion"));
	if (!TestTrue(TEXT("Saved locomotion state machine exists"), Machine != INDEX_NONE))
	{
		return false;
	}
	TSet<FName> ObservedStates;
	bool bFinitePose = true;
	int32 ChangedPoseFrames = 0;
	TArray<FTransform> PreviousPose;
	auto Key = [&](FKey KeyName, EInputEvent Event)
	{
		FInputKeyBinding* Binding =
		    Character->InputComponent->KeyBindings.FindByPredicate([&](const FInputKeyBinding& Candidate) { return Candidate.Chord.Key == KeyName && Candidate.KeyEvent == Event; });
		if (!TestNotNull(FString(TEXT("Generated input binding: ")) + KeyName.ToString(), Binding))
		{
			return false;
		}
		Binding->KeyDelegate.Execute(KeyName);
		return true;
	};
	auto Tick = [&](int32 Frames)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Runtime.TickTestWorld(1.f / 60.f);
			ObservedStates.Add(Instance->GetCurrentStateName(Machine));
			const auto& Pose = Component->GetComponentSpaceTransforms();
			bFinitePose &= !Pose.IsEmpty() && !Pose.ContainsByPredicate([](const FTransform& Bone) { return Bone.ContainsNaN(); });
			if (PreviousPose.Num() == Pose.Num())
			{
				for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
				{
					if (!Pose[Bone].Equals(PreviousPose[Bone], .001))
					{
						++ChangedPoseFrames;
						break;
					}
				}
			}
			PreviousPose = Pose;
		}
	};
	TArray<TSharedPtr<FJsonValue>> Samples;
	auto Record = [&](const TCHAR* Phase)
	{
		auto Row = MakeShared<FJsonObject>();
		Row->SetStringField(TEXT("phase"), Phase);
		Row->SetStringField(TEXT("animation_state"), Instance->GetCurrentStateName(Machine).ToString());
		Row->SetStringField(TEXT("position"), Character->GetActorLocation().ToString());
		Row->SetNumberField(TEXT("physical_speed"), Movement->Velocity.Size2D());
		Row->SetNumberField(TEXT("animation_speed"), Speed->GetPropertyValue_InContainer(Instance));
		Row->SetNumberField(TEXT("direction"), Direction->GetPropertyValue_InContainer(Instance));
		Row->SetNumberField(TEXT("max_walk_speed"), Movement->MaxWalkSpeed);
		Row->SetBoolField(TEXT("falling"), Movement->IsFalling());
		Row->SetBoolField(TEXT("weapon"), Weapon->GetPropertyValue_InContainer(Instance));
		Samples.Add(MakeShared<FJsonValueObject>(Row));
	};
	// No velocity, movement-mode or actor-transform writes after this point.
	// Input delegates drive the generated BP, CharacterMovement and animation graph together.
	Tick(120);
	if (!TestTrue(TEXT("Character settles on real floor collision"), Movement->IsMovingOnGround()))
	{
		return false;
	}
	const double FloorZ = Character->GetActorLocation().Z;
	TestTrue(TEXT("Capsule stands above floor"), FMath::Abs(FloorZ - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()) < 5.);
	const FVector Initial = Character->GetActorLocation();
	Record(TEXT("settled"));
	if (!Key(EKeys::W, IE_Pressed))
	{
		return false;
	}
	Tick(90);
	const FVector Moved = Character->GetActorLocation();
	TestTrue(TEXT("W input moves the physical character forward"), Moved.X - Initial.X > 150.);
	TestTrue(TEXT("Forward movement stays on intended axis"), FMath::Abs(Moved.Y - Initial.Y) < 5.);
	TestTrue(TEXT("W input produces real velocity"), Movement->Velocity.Size2D() > 100.);
	TestTrue(TEXT("Animation speed follows physical movement"), Speed->GetPropertyValue_InContainer(Instance) > 100.);
	Record(TEXT("running_forward"));
	if (!Key(EKeys::W, IE_Released))
	{
		return false;
	}
	Tick(90);
	TestTrue(TEXT("W release brakes physical movement"), Movement->Velocity.Size2D() < 1.);
	TestTrue(TEXT("W release clears animation movement speed"), Speed->GetPropertyValue_InContainer(Instance) < 1.);
	const FVector Stopped = Character->GetActorLocation();
	Tick(30);
	TestTrue(TEXT("Released character remains stopped"), FVector::Dist2D(Stopped, Character->GetActorLocation()) < 1.);
	Record(TEXT("stopped"));
	const double BeforeLeft = Character->GetActorLocation().Y;
	if (!Key(EKeys::A, IE_Pressed))
	{
		return false;
	}
	Tick(60);
	TestTrue(TEXT("A input physically strafes left"), Character->GetActorLocation().Y < BeforeLeft - 100.);
	TestTrue(TEXT("Animation receives actual leftward direction"), FMath::IsNearlyEqual(Direction->GetPropertyValue_InContainer(Instance), -90., 2.));
	Record(TEXT("strafe_left"));
	if (!Key(EKeys::A, IE_Released))
	{
		return false;
	}
	Tick(60);
	const double BeforeBack = Character->GetActorLocation().X;
	if (!Key(EKeys::S, IE_Pressed))
	{
		return false;
	}
	Tick(60);
	TestTrue(TEXT("S input physically moves backward"), Character->GetActorLocation().X < BeforeBack - 100.);
	TestTrue(TEXT("Animation receives actual backward direction"), FMath::IsNearlyEqual(FMath::Abs(Direction->GetPropertyValue_InContainer(Instance)), 180., 2.));
	Record(TEXT("backward"));
	if (!Key(EKeys::S, IE_Released))
	{
		return false;
	}
	Tick(60);
	const double BeforeRight = Character->GetActorLocation().Y;
	if (!Key(EKeys::D, IE_Pressed))
	{
		return false;
	}
	Tick(60);
	TestTrue(TEXT("D input physically strafes right"), Character->GetActorLocation().Y > BeforeRight + 100.);
	TestTrue(TEXT("Animation receives actual rightward direction"), FMath::IsNearlyEqual(Direction->GetPropertyValue_InContainer(Instance), 90., 2.));
	Record(TEXT("strafe_right"));
	if (!Key(EKeys::D, IE_Released))
	{
		return false;
	}
	Tick(60);
	if (!Key(EKeys::LeftControl, IE_Pressed) || !Key(EKeys::W, IE_Pressed))
	{
		return false;
	}
	Tick(60);
	TestEqual(TEXT("Ctrl selects walking limit through generated input"), Movement->MaxWalkSpeed, 150.f);
	TestTrue(TEXT("Walking reaches bounded real speed"), Movement->Velocity.Size2D() > 100. && Movement->Velocity.Size2D() <= 151.);
	Record(TEXT("ctrl_walk"));
	if (!Key(EKeys::LeftControl, IE_Released) || !Key(EKeys::LeftShift, IE_Pressed))
	{
		return false;
	}
	Tick(60);
	TestEqual(TEXT("Shift with forward input selects dash limit"), Movement->MaxWalkSpeed, 600.f);
	TestTrue(TEXT("Dash input increases actual physical speed"), Movement->Velocity.Size2D() > 400.);
	Record(TEXT("shift_dash"));
	if (!Key(EKeys::D, IE_Pressed))
	{
		return false;
	}
	Tick(30);
	TestEqual(TEXT("Diagonal input limits dash to supported run speed"), Movement->MaxWalkSpeed, 350.f);
	Record(TEXT("diagonal_run"));
	if (!Key(EKeys::D, IE_Released) || !Key(EKeys::LeftShift, IE_Released) || !Key(EKeys::W, IE_Released))
	{
		return false;
	}
	Tick(90);
	if (!TestTrue(TEXT("Jump begins from actual ground contact"), Movement->IsMovingOnGround()) || !Key(EKeys::SpaceBar, IE_Pressed))
	{
		return false;
	}
	bool bLeftGround = false, bAnimationFell = false;
	double PeakZ = Character->GetActorLocation().Z;
	for (int32 Frame = 0; Frame < 180; ++Frame)
	{
		Tick(1);
		bLeftGround |= Movement->IsFalling();
		bAnimationFell |= Falling->GetPropertyValue_InContainer(Instance);
		PeakZ = FMath::Max(PeakZ, Character->GetActorLocation().Z);
		if (Frame == 10 && !Key(EKeys::SpaceBar, IE_Released))
		{
			return false;
		}
		if (Frame == 20)
		{
			Record(TEXT("jump_airborne"));
		}
	}
	TestTrue(TEXT("Space input launches real CharacterMovement"), bLeftGround && PeakZ - FloorZ > 30.);
	TestTrue(TEXT("Animation sees physics-driven airborne state"), bAnimationFell);
	TestTrue(TEXT("Gravity returns character to collision floor"), Movement->IsMovingOnGround());
	TestTrue(TEXT("Landing restores capsule floor height"), FMath::Abs(Character->GetActorLocation().Z - FloorZ) < 5.);
	TestFalse(TEXT("Landing clears animation airborne state"), Falling->GetPropertyValue_InContainer(Instance));
	Record(TEXT("landed"));
	if (!Key(EKeys::Q, IE_Pressed))
	{
		return false;
	}
	Tick(30);
	TestTrue(TEXT("Generated Q input enables weapon mode"), Weapon->GetPropertyValue_InContainer(Instance));
	Record(TEXT("weapon_on"));
	if (!Key(EKeys::Q, IE_Pressed))
	{
		return false;
	}
	Tick(30);
	TestFalse(TEXT("Generated Q input disables weapon mode"), Weapon->GetPropertyValue_InContainer(Instance));
	Record(TEXT("weapon_off"));
	TestTrue(TEXT("Input-driven animation produces finite evaluated bone poses throughout"), bFinitePose);
	TestTrue(TEXT("Saved source animation changes evaluated bone poses"), ChangedPoseFrames > 30);
	TArray<TSharedPtr<FJsonValue>> StateNames;
	for (const FName State : ObservedStates)
	{
		StateNames.Add(MakeShared<FJsonValueString>(State.ToString()));
	}
	for (const TCHAR* State : {TEXT("Idle"), TEXT("Move"), TEXT("Jump"), TEXT("Fall"), TEXT("Land")})
	{
		TestTrue(FString(TEXT("Real input and physics evaluate animation state: ")) + State, ObservedStates.Contains(FName(State)));
	}
	auto Report = MakeShared<FJsonObject>();
	Report->SetArrayField(TEXT("observed_animation_states"), StateNames);
	Report->SetNumberField(TEXT("changed_pose_frames"), ChangedPoseFrames);
	Report->SetBoolField(TEXT("all_evaluated_poses_finite"), bFinitePose);
	Report->SetStringField(TEXT("character_blueprint"), Blueprint->GetPathName());
	Report->SetStringField(TEXT("scope"),
	    TEXT(
	        "Generated key delegates + Blueprint movement input + active CharacterMovement floor collision/gravity + saved animation graph. No direct velocity or movement-mode writes; no viewport keyboard or rendering claim."));
	Report->SetNumberField(TEXT("forward_distance_cm"), Moved.X - Initial.X);
	Report->SetNumberField(TEXT("jump_height_cm"), PeakZ - FloorZ);
	Report->SetArrayField(TEXT("samples"), Samples);
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Json));
	TestTrue(TEXT("Save actual input and movement evidence"), FFileHelper::SaveStringToFile(Json, *(Directory / TEXT("movement-manifest.json"))));
	Runtime.ForwardErrorMessages(this);
	return true;
}
