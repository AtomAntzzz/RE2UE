#include "Import/RELocomotionBuilder.h"
#include "AgentGraphLayoutLibrary.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace1D.h"
#include "AnimationGraph.h"
#include "AnimationGraphSchema.h"
#include "AnimationStateGraph.h"
#include "AnimationStateMachineGraph.h"
#include "AnimationTransitionGraph.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_StateMachine.h"
#include "AnimGraphNode_StateResult.h"
#include "AnimGraphNode_TransitionResult.h"
#include "AnimStateEntryNode.h"
#include "AnimStateNode.h"
#include "AnimStateTransitionNode.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EdGraphSchema_K2.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "Factories/AnimBlueprintFactory.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "K2Node_AnimGetter.h"
#include "K2Node_CallFunction.h"
#include "K2Node_DynamicCast.h"
#include "K2Node_Event.h"
#include "K2Node_InputAxisKeyEvent.h"
#include "K2Node_InputKey.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "KismetAnimationLibrary.h"
#include "KismetCompiler.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UnrealType.h"

namespace
{
	// These helpers only describe native graph nodes; no function in this module is
	// referenced by a generated blueprint.
	struct FNativeGraph
	{
		UEdGraph* Graph;
		FString& Error;

		template <typename T, typename Configure> T* Add(Configure Setup)
		{
			FGraphNodeCreator<T> Creator(*Graph);
			T* Node = Creator.CreateNode(false);
			Setup(Node);
			Creator.Finalize();
			return Node;
		}
		template <typename T> T* Add()
		{
			return Add<T>([](T*) {});
		}

		void Link(UEdGraphPin* A, UEdGraphPin* B)
		{
			if (!Graph->GetSchema()->TryCreateConnection(A, B) && Error.IsEmpty())
			{
				Error = FString::Printf(
				    TEXT("Cannot connect native graph pins %s.%s -> %s.%s"), *A->GetOwningNode()->GetName(), *A->PinName.ToString(), *B->GetOwningNode()->GetName(), *B->PinName.ToString());
			}
		}
		void Value(UEdGraphPin* Pin, const FString& Text)
		{
			Graph->GetSchema()->TrySetDefaultValue(*Pin, Text);
		}
		UK2Node_CallFunction* Call(UClass* Class, FName Name)
		{
			return Add<UK2Node_CallFunction>([&](UK2Node_CallFunction* Node) { Node->SetFromFunction(Class->FindFunctionByName(Name)); });
		}
		UEdGraphPin* Get(FName Name)
		{
			return Add<UK2Node_VariableGet>([&](UK2Node_VariableGet* Node) { Node->VariableReference.SetSelfMember(Name); })->GetValuePin();
		}
		UK2Node_VariableSet* Set(FName Name, UClass* Owner = nullptr)
		{
			return Add<UK2Node_VariableSet>([&](UK2Node_VariableSet* Node)
			{
				if (Owner)
				{
					Node->VariableReference.SetExternalMember(Name, Owner);
				}
				else
				{
					Node->VariableReference.SetSelfMember(Name);
				}
			});
		}
		UEdGraphPin* Unary(FName Function, UEdGraphPin* A, FName Input = TEXT("A"))
		{
			auto* Node = Call(UKismetMathLibrary::StaticClass(), Function);
			Link(A, Node->FindPinChecked(Input));
			return Node->GetReturnValuePin();
		}
		UEdGraphPin* Binary(FName Function, UEdGraphPin* A, UEdGraphPin* B)
		{
			auto* Node = Call(UKismetMathLibrary::StaticClass(), Function);
			Link(A, Node->FindPinChecked(TEXT("A")));
			Link(B, Node->FindPinChecked(TEXT("B")));
			return Node->GetReturnValuePin();
		}
		UEdGraphPin* Compare(FName Function, UEdGraphPin* A, double B)
		{
			auto* Node = Call(UKismetMathLibrary::StaticClass(), Function);
			Link(A, Node->FindPinChecked(TEXT("A")));
			Value(Node->FindPinChecked(TEXT("B")), LexToString(B));
			return Node->GetReturnValuePin();
		}
	};

	void AddVariable(UBlueprint* Blueprint, FName Name, FName Category, FName SubCategory = NAME_None, UObject* Object = nullptr)
	{
		FEdGraphPinType Type;
		Type.PinCategory = Category;
		Type.PinSubCategory = SubCategory;
		Type.PinSubCategoryObject = Object;
		FBlueprintEditorUtils::AddMemberVariable(Blueprint, Name, Type);
	}

	UEdGraph* EmptyEventGraph(UBlueprint* Blueprint)
	{
		UEdGraph* Graph = Blueprint->UbergraphPages[0];
		const auto Nodes = Graph->Nodes;
		for (UEdGraphNode* Node : Nodes)
		{
			Graph->RemoveNode(Node);
		}
		return Graph;
	}

	UK2Node_Event* AddEvent(UBlueprint* Blueprint, FNativeGraph& Builder, UClass* Class, FName Name)
	{
		int32 Y = 0;
		return FKismetEditorUtilities::AddDefaultEventNode(Blueprint, Builder.Graph, Name, Class, Y);
	}

	bool Compile(UBlueprint* Blueprint, FString& Error)
	{
		if (!Error.IsEmpty())
		{
			return false;
		}
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		FCompilerResultsLog Log;
		FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::None, &Log);
		if (Log.NumErrors || Blueprint->Status == BS_Error || !Blueprint->GeneratedClass)
		{
			Error = FString::Printf(TEXT("Native locomotion blueprint %s failed to compile (%d errors; see compiler log)"), *Blueprint->GetName(), Log.NumErrors);
			return false;
		}
		return true;
	}

	UBlendSpace* BuildSpeedBlend(const RE2UE::FLocomotionBuildInput& Input, bool Weapon)
	{
		const FString Name = Weapon ? TEXT("BS_WeaponMove") : TEXT("BS_Move");
		auto* Blend =
		    NewObject<UBlendSpace>(CreatePackage(*(Input.PackagePath / Name)), Weapon ? UBlendSpace1D::StaticClass() : UBlendSpace::StaticClass(), *Name, RF_Public | RF_Standalone | RF_Transactional);
		Blend->SetSkeleton(Input.Mesh->GetSkeleton());
		// BlendParameters is an editor-exposed fixed UPROPERTY array with no mutable accessor.
		FStructProperty* Parameters = FindFProperty<FStructProperty>(UBlendSpace::StaticClass(), TEXT("BlendParameters"));
		FBlendParameter* Speed = Parameters->ContainerPtrToValuePtr<FBlendParameter>(Blend, Weapon ? 0 : 1);
		Speed->DisplayName = TEXT("Speed");
		Speed->Min = 0.f;
		Speed->Max = Input.DashSpeed;
		Speed->GridNum = 12;
		if (!Weapon)
		{
			FBlendParameter* Direction = Parameters->ContainerPtrToValuePtr<FBlendParameter>(Blend, 0);
			Direction->DisplayName = TEXT("Direction");
			Direction->Min = -180.f;
			Direction->Max = 180.f;
			Direction->GridNum = 4;
			Direction->bWrapInput = true;
			const TCHAR* Directions[] = {TEXT("Backward"), TEXT("Left"), TEXT("Forward"), TEXT("Right"), TEXT("Backward")};
			for (int32 Index = 0; Index < 5; ++Index)
			{
				const float Angle = -180.f + Index * 90.f;
				Blend->AddSample(Input.Sequences.FindChecked(TEXT("Idle")), FVector(Angle, 0, 0));
				Blend->AddSample(Input.Sequences.FindChecked(FName(*(FString(TEXT("Walk")) + Directions[Index]))), FVector(Angle, Input.WalkSpeed, 0));
				Blend->AddSample(Input.Sequences.FindChecked(FName(*(FString(TEXT("Run")) + Directions[Index]))), FVector(Angle, Input.RunSpeed, 0));
			}
			Blend->AddSample(Input.Sequences.FindChecked(TEXT("Dash")), FVector(0, Input.DashSpeed, 0));
			Blend->ResampleData();
			Blend->MarkPackageDirty();
			return Blend;
		}
		const TCHAR* Names[] = {TEXT("Idle"), TEXT("Walk"), TEXT("Run"), TEXT("Dash")};
		const float Speeds[] = {0.f, Input.WalkSpeed, Input.RunSpeed, Input.DashSpeed};
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FName Role(*(FString(TEXT("Weapon")) + Names[Index]));
			Blend->AddSample(Input.Sequences.FindChecked(Role), FVector(Speeds[Index], 0, 0));
		}
		Blend->ResampleData();
		Blend->MarkPackageDirty();
		return Blend;
	}

	void BuildInputUpdate(UAnimBlueprint* Blueprint, FString& Error)
	{
		FNativeGraph B{EmptyEventGraph(Blueprint), Error};
		auto* Event = AddEvent(Blueprint, B, UAnimInstance::StaticClass(), TEXT("BlueprintUpdateAnimation"));
		auto* Pawn = B.Call(UAnimInstance::StaticClass(), TEXT("TryGetPawnOwner"));
		auto* Cast = B.Add<UK2Node_DynamicCast>([](UK2Node_DynamicCast* Node) { Node->TargetType = ACharacter::StaticClass(); });
		B.Link(Event->FindPinChecked(UEdGraphSchema_K2::PN_Then), Cast->GetExecPin());
		B.Link(Pawn->GetReturnValuePin(), Cast->GetCastSourcePin());
		auto* Velocity = B.Call(AActor::StaticClass(), TEXT("GetVelocity"));
		B.Link(Cast->GetCastResultPin(), Velocity->FindPinChecked(UEdGraphSchema_K2::PN_Self));
		auto* Rotation = B.Call(AActor::StaticClass(), TEXT("K2_GetActorRotation"));
		B.Link(Cast->GetCastResultPin(), Rotation->FindPinChecked(UEdGraphSchema_K2::PN_Self));
		UEdGraphPin* Tail = Cast->GetValidCastPin();
		auto Set = [&](FName Name, UEdGraphPin* Value)
		{
			auto* Node = B.Set(Name);
			B.Link(Tail, Node->GetExecPin());
			B.Link(Value, Node->FindPinChecked(Name, EGPD_Input));
			Tail = Node->GetThenPin();
		};
		Set(TEXT("Speed"), B.Unary(TEXT("VSizeXY"), Velocity->GetReturnValuePin()));
		auto* Direction = B.Call(UKismetAnimationLibrary::StaticClass(), TEXT("CalculateDirection"));
		B.Link(Velocity->GetReturnValuePin(), Direction->FindPinChecked(TEXT("Velocity")));
		B.Link(Rotation->GetReturnValuePin(), Direction->FindPinChecked(TEXT("BaseRotation")));
		Set(TEXT("Direction"), Direction->GetReturnValuePin());
		auto* Movement = B.Call(APawn::StaticClass(), TEXT("GetMovementComponent"));
		B.Link(Cast->GetCastResultPin(), Movement->FindPinChecked(UEdGraphSchema_K2::PN_Self));
		auto* Falling = B.Call(UNavMovementComponent::StaticClass(), TEXT("IsFalling"));
		B.Link(Movement->GetReturnValuePin(), Falling->FindPinChecked(UEdGraphSchema_K2::PN_Self));
		Set(TEXT("IsFalling"), Falling->GetReturnValuePin());
		auto* BreakVelocity = B.Call(UKismetMathLibrary::StaticClass(), TEXT("BreakVector"));
		B.Link(Velocity->GetReturnValuePin(), BreakVelocity->FindPinChecked(TEXT("InVec")));
		Set(TEXT("VerticalSpeed"), BreakVelocity->FindPinChecked(TEXT("Z")));
		auto* Delta = B.Binary(TEXT("NormalizedDeltaRotator"), Rotation->GetReturnValuePin(), B.Get(TEXT("PreviousRotation")));
		auto* BreakDelta = B.Call(UKismetMathLibrary::StaticClass(), TEXT("BreakRotator"));
		B.Link(Delta, BreakDelta->FindPinChecked(TEXT("InRot")));
		Set(TEXT("YawDelta"), BreakDelta->FindPinChecked(TEXT("Yaw")));
		Set(TEXT("PreviousRotation"), Rotation->GetReturnValuePin());
		auto* Initialize = AddEvent(Blueprint, B, UAnimInstance::StaticClass(), TEXT("BlueprintInitializeAnimation"));
		auto* InitialPawn = B.Call(UAnimInstance::StaticClass(), TEXT("TryGetPawnOwner"));
		auto* InitialCast = B.Add<UK2Node_DynamicCast>([](UK2Node_DynamicCast* Node) { Node->TargetType = ACharacter::StaticClass(); });
		B.Link(Initialize->FindPinChecked(UEdGraphSchema_K2::PN_Then), InitialCast->GetExecPin());
		B.Link(InitialPawn->GetReturnValuePin(), InitialCast->GetCastSourcePin());
		auto* InitialRotation = B.Call(AActor::StaticClass(), TEXT("K2_GetActorRotation"));
		B.Link(InitialCast->GetCastResultPin(), InitialRotation->FindPinChecked(UEdGraphSchema_K2::PN_Self));
		auto* Previous = B.Set(TEXT("PreviousRotation"));
		B.Link(InitialCast->GetValidCastPin(), Previous->GetExecPin());
		B.Link(InitialRotation->GetReturnValuePin(), Previous->FindPinChecked(TEXT("PreviousRotation"), EGPD_Input));
	}

	enum class ERule
	{
		Moving,
		Stopped,
		Ascending,
		Descending,
		Grounded,
		TurnLeft,
		TurnRight,
		FinishedMoving,
		FinishedStopped
	};

	UAnimGraphNode_StateMachine* BuildMachine(
	    UAnimBlueprint* Blueprint, UEdGraph* AnimGraph, const RE2UE::FLocomotionBuildInput& Input, UBlendSpace* Blend, bool Weapon, FString& Error, TArray<FString>& Warnings)
	{
		FNativeGraph Root{AnimGraph, Error};
		auto* Machine = Root.Add<UAnimGraphNode_StateMachine>();
		Machine->NodePosX = -900;
		Machine->NodePosY = Weapon ? 350 : -100;
		FBlueprintEditorUtils::RenameGraph(Machine->EditorStateMachineGraph, Weapon ? TEXT("WeaponUpperBody") : TEXT("Locomotion"));
		auto* Graph = CastChecked<UAnimationStateMachineGraph>(Machine->EditorStateMachineGraph);
		FNativeGraph B{Graph, Error};
		TMap<FName, UAnimStateNode*> States;
		for (FName Role : {FName("Idle"), FName("Start"), FName("Move"), FName("Stop"), FName("TurnLeft"), FName("TurnRight"), FName("Jump"), FName("Fall"), FName("Land")})
		{
			UAnimSequence* Sequence = nullptr;
			if (Role != TEXT("Move"))
			{
				const FName Key(*(FString(Weapon ? TEXT("Weapon") : TEXT("")) + Role.ToString()));
				if (UAnimSequence* const* Found = Input.Sequences.Find(Key))
				{
					Sequence = *Found;
				}
				else
				{
					Sequence = Input.Sequences.FindChecked(Role);
					Warnings.Add(FString::Printf(TEXT("%s uses the imported %s clip on the upper-body layer; no separate weapon clip was supplied"), *Key.ToString(), *Role.ToString()));
				}
			}
			auto* State = B.Add<UAnimStateNode>();
			FBlueprintEditorUtils::RenameGraph(State->BoundGraph, Role.ToString());
			States.Add(Role, State);
			FNativeGraph Pose{State->BoundGraph, Error};
			UEdGraphPin* Output;
			if (Role == TEXT("Move"))
			{
				auto* Player = Pose.Add<UAnimGraphNode_BlendSpacePlayer>([&](UAnimGraphNode_BlendSpacePlayer* Node)
				{
					Node->SetAnimationAsset(Blend);
					Node->Node.SetLoop(true);
				});
				if (Weapon)
				{
					Pose.Link(Pose.Get(TEXT("Speed")), Player->FindPinChecked(TEXT("X")));
				}
				else
				{
					Pose.Link(Pose.Get(TEXT("Direction")), Player->FindPinChecked(TEXT("X")));
					auto* Limit = Pose.Call(UKismetMathLibrary::StaticClass(), TEXT("FMin"));
					Pose.Link(Pose.Get(TEXT("Speed")), Limit->FindPinChecked(TEXT("A")));
					Pose.Value(Limit->FindPinChecked(TEXT("B")), LexToString(Input.RunSpeed));
					auto* Select = Pose.Call(UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
					Pose.Link(Pose.Get(TEXT("Speed")), Select->FindPinChecked(TEXT("A")));
					Pose.Link(Limit->GetReturnValuePin(), Select->FindPinChecked(TEXT("B")));
					Pose.Link(Pose.Compare(TEXT("LessEqual_DoubleDouble"), Pose.Unary(TEXT("Abs"), Pose.Get(TEXT("Direction"))), 45), Select->FindPinChecked(TEXT("bPickA")));
					Pose.Link(Select->GetReturnValuePin(), Player->FindPinChecked(TEXT("Y")));
				}
				Output = Player->FindPinChecked(TEXT("Pose"));
			}
			else
			{
				auto* Player = Pose.Add<UAnimGraphNode_SequencePlayer>([&](UAnimGraphNode_SequencePlayer* Node)
				{
					Node->SetAnimationAsset(Sequence);
					Node->Node.SetLoopAnimation(Role == TEXT("Idle") || Role == TEXT("Fall"));
				});
				Output = Player->FindPinChecked(TEXT("Pose"));
			}
			auto* StateResult = CastChecked<UAnimationStateGraph>(State->BoundGraph)->GetResultNode();
			StateResult->NodePosX = 1800;
			Pose.Link(Output, StateResult->FindPinChecked(TEXT("Result")));
		}
		B.Link(Graph->EntryNode->GetOutputPin(), States.FindChecked(TEXT("Idle"))->GetInputPin());
		auto Transition = [&](FName From, FName To, ERule Rule, int32 Priority = 1)
		{
			auto* Edge = B.Add<UAnimStateTransitionNode>();
			Edge->CreateConnections(States.FindChecked(From), States.FindChecked(To));
			Edge->CrossfadeDuration = .12f;
			Edge->PriorityOrder = Priority;
			FNativeGraph R{Edge->BoundGraph, Error};
			UEdGraphPin* Value = nullptr;
			switch (Rule)
			{
			case ERule::Moving:
				Value = R.Compare(TEXT("Greater_DoubleDouble"), R.Get(TEXT("Speed")), 10);
				break;
			case ERule::Stopped:
				Value = R.Compare(TEXT("LessEqual_DoubleDouble"), R.Get(TEXT("Speed")), 10);
				break;
			case ERule::Ascending:
			case ERule::Descending:
				Value = R.Binary(
				    TEXT("BooleanAND"), R.Get(TEXT("IsFalling")), R.Compare(Rule == ERule::Ascending ? TEXT("Greater_DoubleDouble") : TEXT("LessEqual_DoubleDouble"), R.Get(TEXT("VerticalSpeed")), 0));
				break;
			case ERule::Grounded:
				Value = R.Unary(TEXT("Not_PreBool"), R.Get(TEXT("IsFalling")));
				break;
			case ERule::TurnLeft:
			case ERule::TurnRight:
				Value = R.Binary(TEXT("BooleanAND"),
				    R.Compare(TEXT("LessEqual_DoubleDouble"), R.Get(TEXT("Speed")), 10),
				    R.Compare(Rule == ERule::TurnLeft ? TEXT("Less_DoubleDouble") : TEXT("Greater_DoubleDouble"), R.Get(TEXT("YawDelta")), Rule == ERule::TurnLeft ? -.5 : .5));
				break;
			case ERule::FinishedMoving:
			case ERule::FinishedStopped:
			{
				auto* Time = R.Add<UK2Node_AnimGetter>([&](UK2Node_AnimGetter* Node)
				{
					Node->SourceNode = Machine;
					Node->SourceStateNode = States.FindChecked(From);
					Node->GetterClass = UAnimInstance::StaticClass();
					Node->SourceAnimBlueprint = Blueprint;
					Node->SetFromFunction(UAnimInstance::StaticClass()->FindFunctionByName(TEXT("GetRelevantAnimTimeRemaining")));
				});
				Value = R.Binary(TEXT("BooleanAND"),
				    R.Compare(TEXT("LessEqual_DoubleDouble"), Time->GetReturnValuePin(), .12),
				    R.Compare(Rule == ERule::FinishedMoving ? TEXT("Greater_DoubleDouble") : TEXT("LessEqual_DoubleDouble"), R.Get(TEXT("Speed")), 10));
				break;
			}
			}
			auto* TransitionResult = CastChecked<UAnimationTransitionGraph>(Edge->BoundGraph)->GetResultNode();
			TransitionResult->NodePosX = 1600;
			R.Link(Value, TransitionResult->FindPinChecked(TEXT("bCanEnterTransition")));
		};
		Transition(TEXT("Idle"), TEXT("Start"), ERule::Moving);
		Transition(TEXT("Move"), TEXT("Stop"), ERule::Stopped);
		Transition(TEXT("Start"), TEXT("Move"), ERule::FinishedMoving);
		Transition(TEXT("Start"), TEXT("Idle"), ERule::FinishedStopped);
		Transition(TEXT("Stop"), TEXT("Idle"), ERule::FinishedStopped);
		Transition(TEXT("Stop"), TEXT("Move"), ERule::Moving);
		for (FName Turn : {FName("TurnLeft"), FName("TurnRight")})
		{
			Transition(TEXT("Idle"), Turn, Turn == TEXT("TurnLeft") ? ERule::TurnLeft : ERule::TurnRight, 2);
			Transition(Turn, TEXT("Idle"), ERule::FinishedStopped);
			Transition(Turn, TEXT("Move"), ERule::Moving);
		}
		for (const auto& Pair : States)
		{
			if (Pair.Key != TEXT("Jump") && Pair.Key != TEXT("Fall"))
			{
				Transition(Pair.Key, TEXT("Jump"), ERule::Ascending, 0);
				Transition(Pair.Key, TEXT("Fall"), ERule::Descending, 0);
			}
		}
		Transition(TEXT("Jump"), TEXT("Fall"), ERule::Descending);
		Transition(TEXT("Jump"), TEXT("Land"), ERule::Grounded);
		Transition(TEXT("Fall"), TEXT("Land"), ERule::Grounded);
		Transition(TEXT("Land"), TEXT("Move"), ERule::FinishedMoving);
		Transition(TEXT("Land"), TEXT("Idle"), ERule::FinishedStopped);
		return Machine;
	}

	UBlueprint* BuildCharacter(const RE2UE::FLocomotionBuildInput& Input, UAnimBlueprint* Animation, FString& Error)
	{
		UPackage* Package = CreatePackage(*(Input.PackagePath / TEXT("BP_LocomotionCharacter")));
		UBlueprint* Blueprint = FKismetEditorUtilities::CreateBlueprint(ACharacter::StaticClass(), Package, TEXT("BP_LocomotionCharacter"), BPTYPE_Normal);
		for (FName Name : {FName("ForwardHeld"), FName("BackwardHeld"), FName("LeftHeld"), FName("RightHeld"), FName("WeaponMode"), FName("SprintHeld"), FName("WalkHeld")})
		{
			AddVariable(Blueprint, Name, UEdGraphSchema_K2::PC_Boolean);
		}
		FNativeGraph B{EmptyEventGraph(Blueprint), Error};
		const FKey Keys[] = {EKeys::W, EKeys::S, EKeys::A, EKeys::D};
		const FName Variables[] = {TEXT("ForwardHeld"), TEXT("BackwardHeld"), TEXT("LeftHeld"), TEXT("RightHeld")};
		for (int32 I = 0; I < 4; ++I)
		{
			auto* Key = B.Add<UK2Node_InputKey>([&](UK2Node_InputKey* Node) { Node->InputKey = Keys[I]; });
			for (bool Pressed : {true, false})
			{
				auto* Set = B.Set(Variables[I]);
				B.Link(Key->FindPinChecked(Pressed ? TEXT("Pressed") : TEXT("Released")), Set->GetExecPin());
				B.Value(Set->FindPinChecked(Variables[I], EGPD_Input), Pressed ? TEXT("true") : TEXT("false"));
			}
		}
		auto* Tick = AddEvent(Blueprint, B, AActor::StaticClass(), TEXT("ReceiveTick"));
		UEdGraphPin* Tail = Tick->FindPinChecked(UEdGraphSchema_K2::PN_Then);
		for (int32 I = 0; I < 2; ++I)
		{
			auto* Axis = B.Binary(TEXT("Subtract_DoubleDouble"),
			    B.Unary(TEXT("Conv_BoolToDouble"), B.Get(I == 0 ? TEXT("ForwardHeld") : TEXT("RightHeld")), TEXT("InBool")),
			    B.Unary(TEXT("Conv_BoolToDouble"), B.Get(I == 0 ? TEXT("BackwardHeld") : TEXT("LeftHeld")), TEXT("InBool")));
			auto* Direction = B.Call(AActor::StaticClass(), I == 0 ? TEXT("GetActorForwardVector") : TEXT("GetActorRightVector"));
			auto* Move = B.Call(APawn::StaticClass(), TEXT("AddMovementInput"));
			B.Link(Tail, Move->GetExecPin());
			B.Link(Direction->GetReturnValuePin(), Move->FindPinChecked(TEXT("WorldDirection")));
			B.Link(Axis, Move->FindPinChecked(TEXT("ScaleValue")));
			Tail = Move->GetThenPin();
		}
		auto* Space = B.Add<UK2Node_InputKey>([](UK2Node_InputKey* Node) { Node->InputKey = EKeys::SpaceBar; });
		B.Link(Space->FindPinChecked(TEXT("Pressed")), B.Call(ACharacter::StaticClass(), TEXT("Jump"))->GetExecPin());
		B.Link(Space->FindPinChecked(TEXT("Released")), B.Call(ACharacter::StaticClass(), TEXT("StopJumping"))->GetExecPin());
		auto* Mouse = B.Add<UK2Node_InputAxisKeyEvent>([](UK2Node_InputAxisKeyEvent* Node) { Node->Initialize(EKeys::MouseX); });
		auto* Yaw = B.Call(APawn::StaticClass(), TEXT("AddControllerYawInput"));
		B.Link(Mouse->FindPinChecked(UEdGraphSchema_K2::PN_Then), Yaw->GetExecPin());
		B.Link(Mouse->FindPinChecked(TEXT("AxisValue")), Yaw->FindPinChecked(TEXT("Val")));
		for (bool Sprint : {true, false})
		{
			auto* Key = B.Add<UK2Node_InputKey>([&](UK2Node_InputKey* Node) { Node->InputKey = Sprint ? EKeys::LeftShift : EKeys::LeftControl; });
			for (bool Pressed : {true, false})
			{
				const FName Name = Sprint ? TEXT("SprintHeld") : TEXT("WalkHeld");
				auto* Set = B.Set(Name);
				B.Link(Key->FindPinChecked(Pressed ? TEXT("Pressed") : TEXT("Released")), Set->GetExecPin());
				B.Value(Set->FindPinChecked(Name, EGPD_Input), Pressed ? TEXT("true") : TEXT("false"));
			}
		}
		auto* Movement = B.Call(APawn::StaticClass(), TEXT("GetMovementComponent"));
		auto* MovementCast = B.Add<UK2Node_DynamicCast>([](UK2Node_DynamicCast* Node)
		{
			Node->TargetType = UCharacterMovementComponent::StaticClass();
			Node->SetPurity(true);
		});
		B.Link(Movement->GetReturnValuePin(), MovementCast->GetCastSourcePin());
		auto* Strafing = B.Binary(TEXT("BooleanOR"), B.Get(TEXT("LeftHeld")), B.Get(TEXT("RightHeld")));
		auto* NotForward = B.Binary(TEXT("BooleanOR"), B.Get(TEXT("BackwardHeld")), Strafing);
		auto* ForwardOnly = B.Binary(TEXT("BooleanAND"), B.Get(TEXT("ForwardHeld")), B.Unary(TEXT("Not_PreBool"), NotForward));
		auto* SprintSpeed = B.Call(UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
		B.Value(SprintSpeed->FindPinChecked(TEXT("A")), LexToString(Input.DashSpeed));
		B.Value(SprintSpeed->FindPinChecked(TEXT("B")), LexToString(Input.RunSpeed));
		B.Link(B.Binary(TEXT("BooleanAND"), B.Get(TEXT("SprintHeld")), ForwardOnly), SprintSpeed->FindPinChecked(TEXT("bPickA")));
		auto* WalkSpeed = B.Call(UKismetMathLibrary::StaticClass(), TEXT("SelectFloat"));
		B.Value(WalkSpeed->FindPinChecked(TEXT("A")), LexToString(Input.WalkSpeed));
		B.Link(SprintSpeed->GetReturnValuePin(), WalkSpeed->FindPinChecked(TEXT("B")));
		B.Link(B.Get(TEXT("WalkHeld")), WalkSpeed->FindPinChecked(TEXT("bPickA")));
		auto* SetSpeed = B.Set(TEXT("MaxWalkSpeed"), UCharacterMovementComponent::StaticClass());
		B.Link(Tail, SetSpeed->GetExecPin());
		B.Link(MovementCast->GetCastResultPin(), SetSpeed->FindPinChecked(UEdGraphSchema_K2::PN_Self));
		B.Link(WalkSpeed->GetReturnValuePin(), SetSpeed->FindPinChecked(TEXT("MaxWalkSpeed"), EGPD_Input));
		auto* WeaponKey = B.Add<UK2Node_InputKey>([](UK2Node_InputKey* Node) { Node->InputKey = EKeys::Q; });
		auto* Toggle = B.Set(TEXT("WeaponMode"));
		B.Link(WeaponKey->FindPinChecked(TEXT("Pressed")), Toggle->GetExecPin());
		B.Link(B.Unary(TEXT("Not_PreBool"), B.Get(TEXT("WeaponMode"))), Toggle->FindPinChecked(TEXT("WeaponMode"), EGPD_Input));
		UEdGraphPin* Mesh = B.Get(TEXT("Mesh"));
		auto* Instance = B.Call(USkeletalMeshComponent::StaticClass(), TEXT("GetAnimInstance"));
		B.Link(Mesh, Instance->FindPinChecked(UEdGraphSchema_K2::PN_Self));
		auto* AnimCast = B.Add<UK2Node_DynamicCast>([&](UK2Node_DynamicCast* Node) { Node->TargetType = Animation->GeneratedClass; });
		B.Link(Toggle->GetThenPin(), AnimCast->GetExecPin());
		B.Link(Instance->GetReturnValuePin(), AnimCast->GetCastSourcePin());
		auto* SetWeapon = B.Set(TEXT("WeaponMode"), Animation->GeneratedClass);
		B.Link(AnimCast->GetValidCastPin(), SetWeapon->GetExecPin());
		B.Link(AnimCast->GetCastResultPin(), SetWeapon->FindPinChecked(UEdGraphSchema_K2::PN_Self));
		B.Link(B.Get(TEXT("WeaponMode")), SetWeapon->FindPinChecked(TEXT("WeaponMode"), EGPD_Input));
		USCS_Node* ArmNode = Blueprint->SimpleConstructionScript->CreateNode(USpringArmComponent::StaticClass(), TEXT("CameraBoom"));
		Blueprint->SimpleConstructionScript->AddNode(ArmNode);
		auto* Arm = CastChecked<USpringArmComponent>(ArmNode->ComponentTemplate);
		Arm->TargetArmLength = 350.f;
		Arm->SocketOffset = FVector(0, 0, 65);
		Arm->bUsePawnControlRotation = true;
		USCS_Node* CameraNode = Blueprint->SimpleConstructionScript->CreateNode(UCameraComponent::StaticClass(), TEXT("FollowCamera"));
		ArmNode->AddChildNode(CameraNode);
		CameraNode->AttachToName = USpringArmComponent::SocketName;
		if (!Compile(Blueprint, Error))
		{
			return nullptr;
		}
		auto* Character = CastChecked<ACharacter>(Blueprint->GeneratedClass->GetDefaultObject());
		Character->AutoPossessPlayer = EAutoReceiveInput::Player0;
		Character->bUseControllerRotationYaw = true;
		Character->GetCharacterMovement()->bOrientRotationToMovement = false;
		Character->GetCharacterMovement()->MaxWalkSpeed = Input.RunSpeed;
		Character->GetCharacterMovement()->JumpZVelocity = 500.f;
		Character->GetCapsuleComponent()->InitCapsuleSize(35.f, 90.f);
		Character->GetMesh()->SetSkeletalMesh(Input.Mesh);
		Character->GetMesh()->SetRelativeLocation(FVector(0, 0, -90));
		Character->GetMesh()->SetRelativeRotation(FRotator(0, -90, 0));
		Character->GetMesh()->SetAnimInstanceClass(Animation->GeneratedClass);
		Character->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		Blueprint->MarkPackageDirty();
		return Blueprint;
	}
} // namespace

bool RE2UE::BuildLocomotion(const FLocomotionBuildInput& Input, FLocomotionBuildResult& Result, FString& Error)
{
	Result = {};
	Error.Reset();
	if (!Input.Mesh || !Input.Mesh->GetSkeleton())
	{
		Error = TEXT("Locomotion requires a SkeletalMesh with a Skeleton");
		return false;
	}
	if (!FPackageName::IsValidLongPackageName(Input.PackagePath))
	{
		Error = TEXT("Locomotion output must be a valid package folder");
		return false;
	}
	if (Input.WeaponLayerBone.IsNone() || Input.Mesh->GetRefSkeleton().FindBoneIndex(Input.WeaponLayerBone) == INDEX_NONE)
	{
		Error = TEXT("Locomotion requires an explicit existing upper-body layer bone");
		return false;
	}
	if (!(Input.WalkSpeed > 0 && Input.RunSpeed > Input.WalkSpeed && Input.DashSpeed > Input.RunSpeed))
	{
		Error = TEXT("Locomotion speeds must satisfy 0 < WalkSpeed < RunSpeed < DashSpeed");
		return false;
	}
	for (FName Required : {FName("Idle"),
	         FName("Walk"),
	         FName("Run"),
	         FName("Dash"),
	         FName("Start"),
	         FName("Stop"),
	         FName("TurnLeft"),
	         FName("TurnRight"),
	         FName("Jump"),
	         FName("Fall"),
	         FName("Land"),
	         FName("WalkForward"),
	         FName("WalkBackward"),
	         FName("WalkLeft"),
	         FName("WalkRight"),
	         FName("RunForward"),
	         FName("RunBackward"),
	         FName("RunLeft"),
	         FName("RunRight"),
	         FName("WeaponIdle"),
	         FName("WeaponWalk"),
	         FName("WeaponRun"),
	         FName("WeaponDash")})
	{
		if (!Input.Sequences.Contains(Required))
		{
			Error = FString::Printf(TEXT("Missing required locomotion role %s"), *Required.ToString());
			return false;
		}
	}
	for (const auto& Pair : Input.Sequences)
	{
		if (!Pair.Value || Pair.Value->GetSkeleton() != Input.Mesh->GetSkeleton() || Pair.Value->GetPlayLength() <= 0 || Pair.Value->IsValidAdditive())
		{
			Error = FString::Printf(TEXT("Role %s must contain non-additive frames on the target Skeleton"), *Pair.Key.ToString());
			return false;
		}
	}
	for (const TCHAR* Name : {TEXT("ABP_Locomotion"), TEXT("BS_Move"), TEXT("BS_WeaponMove"), TEXT("BP_LocomotionCharacter")})
	{
		const FString Path = Input.PackagePath / Name;
		if (FindObject<UPackage>(nullptr, *Path) || FPackageName::DoesPackageExist(Path))
		{
			Error = FString::Printf(TEXT("Locomotion output already exists: %s; existing assets are preserved; use a new output folder"), *Path);
			return false;
		}
	}
	// Blueprint compilation can collect garbage. Preview mesh references are
	// soft, and this API also accepts transient inputs which have no asset owner.
	// The mesh's reflected Skeleton property keeps its skeleton alive as well.
	TStrongObjectPtr<USkeletalMesh> RetainedMesh(Input.Mesh);
	TArray<TStrongObjectPtr<UAnimSequence>> RetainedSequences;
	RetainedSequences.Reserve(Input.Sequences.Num());
	for (const auto& Pair : Input.Sequences)
	{
		RetainedSequences.Emplace(Pair.Value);
	}
	Result.NormalMove = BuildSpeedBlend(Input, false);
	Result.WeaponMove = BuildSpeedBlend(Input, true);
	Result.Assets.Add(Result.NormalMove);
	Result.Assets.Add(Result.WeaponMove);
	auto* Factory = NewObject<UAnimBlueprintFactory>();
	Factory->ParentClass = UAnimInstance::StaticClass();
	Factory->TargetSkeleton = Input.Mesh->GetSkeleton();
	Factory->PreviewSkeletalMesh = Input.Mesh;
	Result.AnimationBlueprint = CastChecked<UAnimBlueprint>(Factory->FactoryCreateNew(
	    UAnimBlueprint::StaticClass(), CreatePackage(*(Input.PackagePath / TEXT("ABP_Locomotion"))), TEXT("ABP_Locomotion"), RF_Public | RF_Standalone | RF_Transactional, nullptr, GWarn));
	UAnimBlueprint* Blueprint = Result.AnimationBlueprint;
	Result.Assets.Add(Blueprint);
	for (FName Name : {FName("Speed"), FName("Direction"), FName("VerticalSpeed"), FName("YawDelta")})
	{
		AddVariable(Blueprint, Name, UEdGraphSchema_K2::PC_Real, UEdGraphSchema_K2::PC_Double);
	}
	for (FName Name : {FName("IsFalling"), FName("WeaponMode")})
	{
		AddVariable(Blueprint, Name, UEdGraphSchema_K2::PC_Boolean);
	}
	AddVariable(Blueprint, TEXT("PreviousRotation"), UEdGraphSchema_K2::PC_Struct, NAME_None, TBaseStructure<FRotator>::Get());
	BuildInputUpdate(Blueprint, Error);
	UEdGraph* Graph = nullptr;
	for (UEdGraph* Candidate : Blueprint->FunctionGraphs)
	{
		if (Candidate->GetFName() == TEXT("AnimGraph"))
		{
			Graph = Candidate;
		}
	}
	check(Graph);
	UAnimGraphNode_Root* Root = nullptr;
	const auto OldNodes = Graph->Nodes;
	for (UEdGraphNode* Node : OldNodes)
	{
		if (auto* ExistingRoot = Cast<UAnimGraphNode_Root>(Node))
		{
			Root = ExistingRoot;
		}
		else
		{
			Graph->RemoveNode(Node);
		}
	}
	check(Root);
	// RenameGraph can request intermediate skeleton compilation. Keep the factory
	// root valid throughout construction, then connect the completed pose tree.
	auto* Normal = BuildMachine(Blueprint, Graph, Input, Result.NormalMove, false, Error, Result.Warnings);
	auto* Weapon = BuildMachine(Blueprint, Graph, Input, Result.WeaponMove, true, Error, Result.Warnings);
	FNativeGraph B{Graph, Error};
	auto* Layer = B.Add<UAnimGraphNode_LayeredBoneBlend>([&](UAnimGraphNode_LayeredBoneBlend* Node)
	{
		FBranchFilter Filter;
		Filter.BoneName = Input.WeaponLayerBone;
		Filter.BlendDepth = 1;
		Node->Node.LayerSetup[0].BranchFilters.Add(Filter);
		Node->Node.bMeshSpaceRotationBlend = true;
	});
	B.Link(Normal->FindPinChecked(TEXT("Pose")), Layer->FindPinChecked(TEXT("BasePose")));
	B.Link(Weapon->FindPinChecked(TEXT("Pose")), Layer->FindPinChecked(TEXT("BlendPoses_0")));
	B.Link(B.Unary(TEXT("Conv_BoolToDouble"), B.Get(TEXT("WeaponMode")), TEXT("InBool")), Layer->FindPinChecked(TEXT("BlendWeights_0")));
	Root->NodePosX = 1000;
	B.Link(Layer->FindPinChecked(TEXT("Pose")), Root->FindPinChecked(TEXT("Result")));
	if (!Compile(Blueprint, Error))
	{
		return false;
	}
	Result.CharacterBlueprint = BuildCharacter(Input, Blueprint, Error);
	if (!Result.CharacterBlueprint)
	{
		return false;
	}
	Result.Assets.Add(Result.CharacterBlueprint);
	if (!UAgentGraphLayoutLibrary::LayoutObject(Blueprint, Error) || !UAgentGraphLayoutLibrary::LayoutObject(Result.CharacterBlueprint, Error))
	{
		return false;
	}
	for (UObject* Asset : Result.Assets)
	{
		Asset->MarkPackageDirty();
	}
	Result.Warnings.Add(TEXT("UE locomotion approximation: supplied four-direction walk/run clips drive lower-body Direction/Speed; dash is forward-only"));
	Result.Warnings.Add(TEXT("WeaponMode selects a generic imported upper-body combat stance; weapon props and all vocation-specific behavior are outside this generated demo"));
	return true;
}
