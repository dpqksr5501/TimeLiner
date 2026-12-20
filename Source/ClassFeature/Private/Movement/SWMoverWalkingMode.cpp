#include "Movement/SWMoverWalkingMode.h"

#include "BasePlayer.h"
#include "SWCharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "DefaultMovementSet/Modes/FallingMode.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "Engine/World.h"
#include "Movement/SWDeckMoverProbe.h"
#include "Movement/SWMoverMontageRootMove.h"
#include "Movement/SWMoverSwimmingMode.h"
#include "MoverDataModelTypes.h"
#include "MoverSimulationTypes.h"
#include "MoveLibrary/FloorQueryUtils.h"
#include "MoveLibrary/MoverBlackboard.h"
#include "MoveLibrary/MovementUtils.h"
#include "ShipBoardingPoint.h"
#include "UObject/UnrealType.h"

namespace
{
// Mirror UE::FloorQueryUtility distances, which are not MOVER_API exported in UE 5.8.
constexpr float SWMinFloorDist = 1.9f;
constexpr float SWMaxFloorDist = 2.4f;

bool IsDeckLiftCandidate(float Depth, float HalfHeight)
{
	return Depth > SWMaxFloorDist && Depth < HalfHeight;
}

// UE 5.8 keeps FSmoothWalkingState private. Read only its reflected vectors for diagnostics.
FString ReadWalkingSpringXY(const FMoverDataCollection& Collection)
{
	const auto* Type = FindObjectSafe<UScriptStruct>(nullptr, TEXT("/Script/Mover.SmoothWalkingState"));
	const auto* Spring = Type ? Collection.FindDataByType(Type) : nullptr;
	if (!Spring)
	{
		return Type ? TEXT("Absent") : TEXT("UnknownType");
	}
	auto SizeXY = [Type, Spring](FName Name)
	{
		const auto* Field = FindFProperty<FStructProperty>(Type, Name);
		return Field && Field->Struct == TBaseStructure<FVector>::Get()
			? Field->ContainerPtrToValuePtr<FVector>(Spring)->Size2D() : -1.0;
	};
	return FString::Printf(TEXT("(V=%.2f,A=%.2f,I=%.2f)"), SizeXY(TEXT("SpringVelocity")),
		SizeXY(TEXT("SpringAcceleration")), SizeXY(TEXT("IntermediateVelocity")));
}

ESWPlayerGait ResolveMoverGait(const UMoverComponent* Mover, const FMoverDataCollection& Inputs)
{
	const ESWPlayerGait Gait = SWPlayerLocomotion::ResolveGait(Inputs);
	if (Gait == ESWPlayerGait::Sprint)
	{
		const auto* Player = Cast<ABasePlayer>(Mover ? Mover->GetOwner() : nullptr);
		if (Player && !Player->AllowsMoverSprint())
		{
			return ESWPlayerGait::Run;
		}
	}
	return Gait;
}
}

const FName USWMoverMountedMode::ModeName(TEXT("Mounted"));

bool FSWMoverMountEffect::ApplyMovementEffect(FApplyMovementEffectParams& Params, FMoverSyncState& Output)
{
	// A destroyed boarding target must not teleport a swimmer to stale world coordinates.
	// Preserve the world-space exit fallback when a mounted station disappears.
	const bool bLeavingStation = Params.StartState && Params.StartState->SyncState.MovementMode == USWMoverMountedMode::ModeName;
	if ((bMount && !Base.IsValid()) || (!bLeavingStation && TargetFrame.IsStale()))
	{
		return false;
	}

	const USceneComponent* Frame = TargetFrame.Get();
	FTransform Target = Frame ? RelativeTarget * Frame->GetComponentTransform() : WorldTarget;
	FHitResult DeckHit;
	if (const AShip* Ship = bMount ? nullptr : SWShipBoarding::GetArrivalShip(Frame))
	{
		const ACharacter* Character = Cast<ACharacter>(Params.UpdatedComponent->GetOwner());
		if (!Character || !SWShipBoarding::ResolveLanding(*Ship, *Character, Target, DeckHit))
		{
			return false;
		}
	}
	Params.UpdatedComponent->SetWorldLocationAndRotation(Target.GetLocation(), Target.GetRotation(),
		false, nullptr, ETeleportType::TeleportPhysics);
	auto& State = Output.SyncStateCollection.FindOrAddMutableDataByType<FMoverDefaultSyncState>();
	State.SetTransforms_WorldSpace(Target.GetLocation(), Target.Rotator(), FVector::ZeroVector, FVector::ZeroVector,
		bMount ? Base.Get() : DeckHit.GetComponent());
	State.MoveDirectionIntent = FVector::ZeroVector;
	Output.MovementMode = bMount ? USWMoverMountedMode::ModeName : (Frame ? DefaultModeNames::Walking : DefaultModeNames::Falling);

	UMoverBlackboard* Blackboard = Params.MoverComp->GetSimBlackboard_Mutable();
	if (DeckHit.IsValidBlockingHit())
	{
		FFloorCheckResult Floor;
		Floor.SetFromSweep(DeckHit, SWShipBoarding::FloorClearance, true);
		FRelativeBaseInfo BaseInfo;
		BaseInfo.SetFromFloorResult(Floor, Target.GetLocation(), Params.MoverComp->GetUpDirection());
		Blackboard->Set(CommonBlackboard::LastFloorResult, Floor);
		Blackboard->Set(CommonBlackboard::LastFoundDynamicMovementBase, BaseInfo);
	}
	else
	{
		Blackboard->Invalidate(CommonBlackboard::LastFloorResult);
		Blackboard->Invalidate(CommonBlackboard::LastFoundDynamicMovementBase);
	}
	return true;
}

void USWMoverMountedMode::SimulationTick_Implementation(const FSimulationTickParams& Params, FMoverTickEndData& Output)
{
	const auto* Start = Params.StartState.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	if (!Start)
	{
		return;
	}

	auto& State = Output.SyncState.SyncStateCollection.FindOrAddMutableDataByType<FMoverDefaultSyncState>();
	State = *Start;
	USceneComponent* Capsule = GetMoverComponent()->GetUpdatedComponent();
	if (!State.UpdateCurrentMovementBase())
	{
		// The station may be destroyed before its exit reaches this simulation step.
		State.SetTransforms_WorldSpace(Capsule->GetComponentLocation(), Capsule->GetComponentRotation(),
			FVector::ZeroVector, FVector::ZeroVector);
		Output.MovementEndState.NextModeName = DefaultModeNames::Falling;
		return;
	}

	Capsule->SetWorldLocationAndRotation(State.GetLocation_WorldSpace(), State.GetOrientation_WorldSpace(),
		false, nullptr, ETeleportType::TeleportPhysics);

	FRelativeBaseInfo BaseInfo;
	BaseInfo.MovementBase = State.GetMovementBase();
	UBasedMovementUtils::GetMovementBaseTransform(BaseInfo.MovementBase.Get(), NAME_None, BaseInfo.Location, BaseInfo.Rotation);
	BaseInfo.ContactLocalPosition = State.GetLocation_BaseSpace();
	GetMoverComponent()->GetSimBlackboard_Mutable()->Set(CommonBlackboard::LastFoundDynamicMovementBase, BaseInfo);
}

uint8 FSWMoverGaitState::NextPushDecaySteps(const FMoverSyncState& Start, const FMoverSyncState& End, bool bIdle)
{
	if (!bIdle || Start.MovementMode != DefaultModeNames::Walking || End.MovementMode != DefaultModeNames::Walking
		|| End.LayeredMoves.HasAnyMoves())
	{
		return 0;
	}
	const auto* Previous = Start.SyncStateCollection.FindDataByType<FSWMoverGaitState>();
	const bool bFinishedPush = Start.LayeredMoves.FindActiveMove<FSWMoverHitReactionPush>() != nullptr;
	if (bFinishedPush ? Start.LayeredMoves.GetActiveMoves().Num() != 1
		: (!Previous || !Previous->PushDecaySteps || Start.LayeredMoves.HasAnyMoves()))
	{
		return 0;
	}
	const auto* A = Start.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	const auto* B = End.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	if (!A || !B || !A->GetMovementBase() || A->GetMovementBase() != B->GetMovementBase()
		|| A->GetMovementBaseBoneName() != B->GetMovementBaseBoneName())
	{
		return 0;
	}
	// Each idle step consumes one count after generating its move, including step +10.
	return bFinishedPush ? MaxPushDecaySteps : Previous->PushDecaySteps - 1;
}

bool FSWMoverGaitState::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	uint8 State = uint8(Gait) | (uint8(LastGroundMoveGait) << 2) | (PushDecaySteps << 4);
	Ar.SerializeBits(&State, 8);
	bOutSuccess = !Ar.IsError() && (State & 3) <= uint8(ESWPlayerGait::Sprint)
		&& ((State >> 2) & 3) <= uint8(ESWPlayerGait::Sprint) && (State >> 4) <= MaxPushDecaySteps;
	if (Ar.IsLoading() && bOutSuccess)
	{
		Gait = ESWPlayerGait(State & 3);
		LastGroundMoveGait = ESWPlayerGait((State >> 2) & 3);
		PushDecaySteps = State >> 4;
	}
	return bOutSuccess;
}

bool FSWMoverGaitState::ShouldReconcile(const FMoverDataStructBase& AuthorityState) const
{
	const auto& Authority = static_cast<const FSWMoverGaitState&>(AuthorityState);
	return Gait != Authority.Gait || LastGroundMoveGait != Authority.LastGroundMoveGait
		|| PushDecaySteps != Authority.PushDecaySteps;
}

void FSWMoverGaitState::Interpolate(const FMoverDataStructBase& From, const FMoverDataStructBase& To, float Pct)
{
	*this = static_cast<const FSWMoverGaitState&>(Pct < 1.f ? From : To);
}

USWPlayerMoverComponent::USWPlayerMoverComponent()
{
	MovementModes.Add(DefaultModeNames::Walking, CreateDefaultSubobject<USWMoverWalkingMode>(TEXT("StrafeWalkingMode")));
	MovementModes.Add(DefaultModeNames::Falling, CreateDefaultSubobject<USWMoverFallingMode>(TEXT("PlayerFallingMode")));
	MovementModes.Add(USWMoverMountedMode::ModeName, CreateDefaultSubobject<USWMoverMountedMode>(TEXT("MountedMode")));
	MovementModes.Add(USWMoverSwimmingMode::ModeName, CreateDefaultSubobject<USWMoverSwimmingMode>(TEXT("SwimmingMode")));
	MovementModes.FindChecked(DefaultModeNames::Walking)->Transitions.Insert(
		CreateDefaultSubobject<USWMoverWaterEntry>(TEXT("WalkingWaterEntry")), 0);
	MovementModes.FindChecked(DefaultModeNames::Falling)->Transitions.Insert(
		CreateDefaultSubobject<USWMoverWaterEntry>(TEXT("FallingWaterEntry")), 0);
	PersistentSyncStateDataTypes.Emplace(FSWMoverGaitState::StaticStruct(), true);
	PersistentSyncStateDataTypes.Emplace(FSWMoverSwimmingState::StaticStruct(), true);
	bGatherInputFromAllInputProducerComponents = false;
	bSyncInputsForSimProxy = true;
	// Checkpoint recovery and other legacy teleports can still change the capsule directly.
	bAcceptExternalMovement = true;
	SetHandleStanceChanges(false);
}

void USWPlayerMoverComponent::BeginPlay()
{
	Super::BeginPlay();
	if (SWDeckMover::Enabled())
	{
		OnPostSimulationRollback.AddUniqueDynamic(this, &ThisClass::ProbeRollback);
	}
	OnBasedMovementApplied.AddUniqueDynamic(this, &ThisClass::RefreshBasedFrame);
}

void USWPlayerMoverComponent::ProbeRollback(const FMoverTimeStep& CurrentTimeStep, const FMoverTimeStep& ExpungedTimeStep)
{
	// UE restores the capsule before this delegate. Compare with the last recorded sample for this player.
	if (SWDeckMover::Enabled())
	{
		SWDeckMover::Snapshot(*this, TEXT("Rollback"), CurrentTimeStep, GetSyncState(), nullptr,
			FString::Printf(TEXT("ExpungedFrame=%d ExpungedTimeMs=%.3f"), ExpungedTimeStep.ServerFrame, ExpungedTimeStep.BaseSimTimeMs));
	}
}

void USWPlayerMoverComponent::RefreshBasedFrame(const FTransform& TransformDelta, const FMoverTimeStep& TimeStep)
{
	if (SWDeckMover::Enabled())
	{
		SWDeckMover::Snapshot(*this, TEXT("RefreshBefore"), TimeStep, GetSyncState(), nullptr,
			FString::Printf(TEXT("BaseDelta=(%s)"), *TransformDelta.GetTranslation().ToString()));
	}
	const auto* Previous = GetSyncState().SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	const USceneComponent* Capsule = GetUpdatedComponent();
	if (!Previous || !Previous->GetMovementBase() || !Capsule)
	{
		return;
	}
	if (Capsule->GetComponentLocation().Equals(Previous->GetLocation_WorldSpace(), UE_KINDA_SMALL_NUMBER) &&
		Capsule->GetComponentQuat().Equals(Previous->GetOrientation_WorldSpace().Quaternion(), UE_KINDA_SMALL_NUMBER))
	{
		return;
	}

	// Mover's late based tick has updated the capsule and the pending network state.
	// Publish that same frame to readers of the committed state before animation samples it.
	const FVector DeltaLocation = Capsule->GetComponentLocation() - Previous->GetLocation_WorldSpace();
	FMoverSyncState Frame = GetSyncState();
	auto& State = Frame.SyncStateCollection.FindOrAddMutableDataByType<FMoverDefaultSyncState>();
	State.SetTransforms_WorldSpace(Capsule->GetComponentLocation(), Capsule->GetComponentRotation(),
		Previous->GetVelocity_WorldSpace(), Previous->GetAngularVelocityDegrees_WorldSpace(),
		Previous->GetMovementBase(), Previous->GetMovementBaseBoneName());
	if (UMoverBlackboard* Blackboard = GetSimBlackboard_Mutable())
	{
		FFloorCheckResult Floor;
		if (Blackboard->TryGet(CommonBlackboard::LastFloorResult, Floor) && Floor.IsWalkableFloor())
		{
			Floor.HitResult.ImpactPoint += DeltaLocation;
			Floor.HitResult.Location += DeltaLocation;
			Blackboard->Set(CommonBlackboard::LastFloorResult, Floor);
		}
	}
	const FMoverAuxStateContext AuxState = CachedLastAuxState;
	UpdateCachedFrameState(&Frame, &AuxState);
	if (SWDeckMover::Enabled())
	{
		SWDeckMover::Snapshot(*this, TEXT("RefreshAfter"), TimeStep, GetSyncState(), nullptr,
			FString::Printf(TEXT("SyncDelta=(%s)"), *DeltaLocation.ToString()));
	}
}

FSWMoverGaitState USWPlayerMoverComponent::GetGroundGaitState() const
{
	const auto* Gait = GetSyncState().SyncStateCollection.FindDataByType<FSWMoverGaitState>();
	return Gait ? *Gait : FSWMoverGaitState();
}

void USWPlayerMoverComponent::OnPostSimulate(const FMoverTimeStep& TimeStep, const FMoverTickStartData& StartData,
	FMoverTickEndData& EndData)
{
	const FMoverDataCollection& Inputs = StartData.InputCmd.InputCollection;
	USWMoverSwimmingMode::UpdateShallowContact(*this, TimeStep, StartData, EndData);
	auto& GaitState = EndData.SyncState.SyncStateCollection.FindOrAddMutableDataByType<FSWMoverGaitState>();
	GaitState.Gait = ResolveMoverGait(this, Inputs);
	const auto* Move = Inputs.FindDataByType<FCharacterDefaultInputs>();
	GaitState.PushDecaySteps = FSWMoverGaitState::NextPushDecaySteps(StartData.SyncState, EndData.SyncState,
		Move && Move->GetMoveInput_WorldSpace().IsNearlyZero());
	if (EndData.SyncState.MovementMode == DefaultModeNames::Walking && Move && !Move->GetMoveInput_WorldSpace().IsNearlyZero())
	{
		GaitState.LastGroundMoveGait = GaitState.Gait;
	}
	if (SWDeckMover::Enabled())
	{
		// UE 5.8 UKinematicActorSimulation sets the flag on a private copy. Mirror its test
		// before Super advances the component's newest simulation timestamp.
		FMoverTimeStep ProbeStep = TimeStep;
		ProbeStep.bIsResimulating |= TimeStep.BaseSimTimeMs <= CachedNewestSimTickTimeStep.BaseSimTimeMs;
		const auto* Start = StartData.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
		const auto* End = EndData.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
		SWDeckMover::Snapshot(*this, TEXT("PostSim"), ProbeStep, EndData.SyncState, &StartData.InputCmd,
			Start && End ? FString::Printf(TEXT("Start=(%s) SimDelta=(%s)"), *Start->GetLocation_WorldSpace().ToString(),
				*(End->GetLocation_WorldSpace() - Start->GetLocation_WorldSpace()).ToString()) : FString());
	}
	Super::OnPostSimulate(TimeStep, StartData, EndData);
}

USWMoverFallingMode::USWMoverFallingMode()
{
	SharedSettingsClasses.Add(UCommonLegacyMovementSettings::StaticClass());
	GameplayTags.AddTag(Mover_IsInAir);
	GameplayTags.AddTag(Mover_IsFalling);
	GameplayTags.AddTag(Mover_SkipVerticalAnimRootMotion);
}

void USWMoverFallingMode::OnRegistered(FName ModeName, const FMoverSimContext& SimContext)
{
	Super::OnRegistered(ModeName, SimContext);
	FallingSolver = NewObject<UFallingMode>(GetMoverComponent());
	static_cast<UBaseMovementMode*>(FallingSolver.Get())->OnRegistered(ModeName, SimContext);
}

void USWMoverFallingMode::OnUnregistered(const FMoverSimContext& SimContext)
{
	if (FallingSolver)
	{
		static_cast<UBaseMovementMode*>(FallingSolver.Get())->OnUnregistered(SimContext);
		FallingSolver = nullptr;
	}
	Super::OnUnregistered(SimContext);
}

void USWMoverFallingMode::SimulationTick_Implementation(const FSimulationTickParams& Params, FMoverTickEndData& Output)
{
	if (ensure(FallingSolver))
	{
		FallingSolver->SimulationTick_Implementation(Params, Output);
	}
}

void USWMoverFallingMode::GenerateMove_Implementation(const FMoverSimContext& SimContext,
	const FMoverTickStartData& StartState, const FMoverTimeStep& TimeStep, FProposedMove& OutProposedMove) const
{
	if (!ensure(FallingSolver))
	{
		return;
	}

	FallingSolver->GenerateMove_Implementation(SimContext, StartState, TimeStep, OutProposedMove);
	const UMoverComponent* Mover = GetMoverComponent();
	const auto* Input = StartState.InputCmd.InputCollection.FindDataByType<FCharacterDefaultInputs>();
	const auto* State = StartState.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	const auto* Settings = Mover->FindSharedSettings<UCommonLegacyMovementSettings>();
	if (!Input || !State || !Settings)
	{
		return;
	}

	const FVector Up = Mover->GetUpDirection();
	const float StepSeconds = TimeStep.StepMs * 0.001f;
	if (!Input->OrientationIntent.IsNearlyZero())
	{
		const FRotator Facing = UMovementUtils::ApplyGravityToOrientationIntent(
			Input->GetOrientationIntentDir_WorldSpace().Rotation(), Mover->GetWorldToGravityTransform(), Settings->bShouldRemainVertical);
		OutProposedMove.AngularVelocityDegrees = UMovementUtils::ComputeAngularVelocityDegrees(
			State->GetOrientation_WorldSpace(), Facing, StepSeconds, AirTurningRate);
	}

	const auto* Walking = Mover->FindMode_Mutable<USWMoverWalkingMode>(DefaultModeNames::Walking);
	const float AirControl = FallingSolver->AirControlPercentage;
	if (!Walking || Input->GetMoveInputType() != EMoveInputType::DirectionalIntent || AirControl <= UE_SMALL_NUMBER)
	{
		return;
	}

	// Reuse the direction already constrained by the falling solver against the floor and walls.
	FComputeVelocityParams Planar;
	Planar.InitialVelocity = FVector::VectorPlaneProject(State->GetVelocity_WorldSpace(), Up);
	Planar.MoveDirectionIntent = OutProposedMove.DirectionIntent / AirControl;
	Planar.MoveInput = Planar.MoveDirectionIntent;
	Planar.MoveInputType = EMoveInputType::DirectionalIntent;
	Planar.DeltaSeconds = StepSeconds;
	Planar.MaxSpeed = Walking->GaitSpeeds.GetSpeed(ResolveMoverGait(Mover, StartState.InputCmd.InputCollection));
	Planar.Acceleration = Settings->Acceleration * AirControl;
	Planar.Deceleration = Planar.MoveDirectionIntent.IsNearlyZero() ? 0.f : FallingSolver->FallingDeceleration;
	Planar.Friction = FallingSolver->FallingLateralFriction;
	Planar.TurningBoost = Settings->TurningBoost;
	OutProposedMove.LinearVelocity = UMovementUtils::ComputeVelocity(Planar)
		+ Up * FVector::DotProduct(OutProposedMove.LinearVelocity, Up);
	OutProposedMove.DirectionIntent = Planar.MoveDirectionIntent;
	OutProposedMove.bHasDirIntent = !Planar.MoveDirectionIntent.IsNearlyZero();
}

void USWMoverWalkingMode::OnRegistered(const FName ModeName, const FMoverSimContext& SimContext)
{
	Super::OnRegistered(ModeName, SimContext);
	// The installed Mover module exposes the solver but does not export its constructors for native inheritance.
	SmoothWalking = NewObject<USmoothWalkingMode>(GetMoverComponent());
	SmoothWalking->OnRegistered(ModeName, SimContext);
}

void USWMoverWalkingMode::OnUnregistered(const FMoverSimContext& SimContext)
{
	if (SmoothWalking)
	{
		static_cast<UBaseMovementMode*>(SmoothWalking.Get())->OnUnregistered(SimContext);
		SmoothWalking = nullptr;
	}
	Super::OnUnregistered(SimContext);
}

void USWMoverWalkingMode::SimulationTick_Implementation(const FSimulationTickParams& Params, FMoverTickEndData& Output)
{
	if (!ensure(SmoothWalking))
	{
		return;
	}

	// A sprint down a steep ship stair can drop farther than the standard floor sweep in one tick.
	// Keep the solver's normal collision checks and scope the extra reach to that step only.
	auto* WalkingMover = GetMoverComponent();
	const auto* Start = Params.StartState.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	auto* Settings = WalkingMover->FindSharedSettings_Mutable<UCommonLegacyMovementSettings>();
	if (Settings && Start && Start->GetMovementBase())
	{
		const FVector UpAxis = WalkingMover->GetUpDirection();
		const FVector Delta = FVector::VectorPlaneProject(Params.ProposedMove.LinearVelocity, UpAxis) * (Params.TimeStep.StepMs * 0.001f);
		const float Reach = SWShipBoarding::StairFloorReach(Start->GetMovementBase(), Delta, UpAxis);
		TGuardValue<float> SweepGuard(Settings->FloorSweepDistance, FMath::Max(Settings->FloorSweepDistance, Reach));
		SmoothWalking->SimulationTick_Implementation(Params, Output);
	}
	else
	{
		SmoothWalking->SimulationTick_Implementation(Params, Output);
	}

	if (!Output.MovementEndState.NextModeName.IsNone() && Output.MovementEndState.NextModeName != DefaultModeNames::Walking)
	{
		return;
	}

	UMoverComponent* Mover = GetMoverComponent();
	UCapsuleComponent* Capsule = Cast<UCapsuleComponent>(Params.MovingComps.UpdatedComponent.Get());
	UMoverBlackboard* Blackboard = Mover ? Mover->GetSimBlackboard_Mutable() : nullptr;
	FMoverDefaultSyncState* OutputSync = Output.SyncState.SyncStateCollection.FindMutableDataByType<FMoverDefaultSyncState>();
	if (!Mover || !Capsule || !Blackboard || !OutputSync || !Capsule->GetWorld())
	{
		return;
	}

	// Also run on static floors and idle frames. Preserve the solver's velocity, excluding depenetration.
	auto* Player = Cast<ABasePlayer>(Capsule->GetOwner());
	auto* Legacy = Player ? Cast<USWCharacterMovementComponent>(Player->GetCharacterMovement()) : nullptr;
	FVector Destination;
	FFloorCheckResult NewFloor;
	if (Legacy && Legacy->ConsumeEnemySeparation(Destination, &NewFloor))
	{
		Capsule->SetWorldLocation(Destination, false, nullptr, ETeleportType::TeleportPhysics);
		Blackboard->Set(CommonBlackboard::LastFloorResult, NewFloor);
		FRelativeBaseInfo BaseInfo;
		if (UBasedMovementUtils::IsADynamicBase(NewFloor.HitResult.GetComponent()))
		{
			BaseInfo.SetFromFloorResult(NewFloor, Destination, Mover->GetUpDirection());
			Blackboard->Set(CommonBlackboard::LastFoundDynamicMovementBase, BaseInfo);
		}
		else
		{
			Blackboard->Invalidate(CommonBlackboard::LastFoundDynamicMovementBase);
		}
		OutputSync->SetTransforms_WorldSpace(Destination, OutputSync->GetOrientation_WorldSpace(),
			OutputSync->GetVelocity_WorldSpace(), OutputSync->GetAngularVelocityDegrees_WorldSpace(),
			BaseInfo.MovementBase.Get(), BaseInfo.BoneName);
		Capsule->ComponentVelocity = OutputSync->GetVelocity_WorldSpace();
	}

	// Dynamic thin surfaces (such as moving ship decks) can leave a penetrating capsule
	// unresolved across UFloorQueryUtils's line-trace fallback and swept floor adjustment.
	FFloorCheckResult Floor;
	if (!Blackboard->TryGet(CommonBlackboard::LastFloorResult, Floor) || !Floor.IsWalkableFloor()
		|| !UBasedMovementUtils::IsADynamicBase(Floor.HitResult.GetComponent()))
	{
		return;
	}

	const FVector Up = Mover->GetUpDirection();
	const FVector CapsuleLoc = Capsule->GetComponentLocation();
	if (SWDeckMover::Enabled() && CommonLegacySettings)
	{
		static const bool bSampleFloor = FParse::Param(FCommandLine::Get(), TEXT("SWDeckFloorSamples"));
		if (bSampleFloor)
		{
			SWDeckMover::SampleFloor(Params, *CommonLegacySettings, *Floor.HitResult.GetComponent(), *Capsule, Up);
		}
	}
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float CapsuleBottomUp = CapsuleLoc.Dot(Up) - HalfHeight;
	const float FloorImpactUp = Floor.HitResult.ImpactPoint.Dot(Up);
	const float Penetration = FloorImpactUp - CapsuleBottomUp;
	FString LiftDetail;
	auto ProbeLift = [&](const TCHAR* Event)
	{
		if (SWDeckMover::Enabled())
		{
			SWDeckMover::Snapshot(*Mover, Event, Params.TimeStep, Output.SyncState, nullptr,
				FString::Printf(TEXT("Floor=%s Penetration=%.3f LiftDelta=(%s)%s"), *GetPathNameSafe(Floor.HitResult.GetComponent()),
					Penetration, *(Capsule->GetComponentLocation() - CapsuleLoc).ToString(), *LiftDetail));
		}
	};
	if (!IsDeckLiftCandidate(Penetration, HalfHeight))
	{
		ProbeLift(TEXT("LiftSkipped"));
		return;
	}

	const FVector Bottom = CapsuleLoc - Up * HalfHeight;
	FHitResult Center;
	if (Floor.bLineTrace && CommonLegacySettings)
	{
		FCollisionQueryParams Query(SCENE_QUERY_STAT(SWMoverDeckLiftCenter), false, Capsule->GetOwner());
		FCollisionResponseParams Response;
		UMovementUtils::InitCollisionParams(Capsule, Query, Response);
		Capsule->GetWorld()->LineTraceSingleByChannel(Center, CapsuleLoc, Bottom - Up * 15.f,
			Capsule->GetCollisionObjectType(), Query, Response);
	}
	const float VerifiedDepth = SWPlayerLocomotion::VerifiedDeckLiftDepth(Floor, Penetration, HalfHeight,
		Center, Bottom, Up, CommonLegacySettings ? CommonLegacySettings->MaxWalkSlopeCosine : 1.f);
	if (SWDeckMover::Enabled())
	{
		const FHitResult& Hit = Floor.HitResult;
		UPrimitiveComponent* Surface = Hit.GetComponent();
		const bool bCenterHit = Center.bBlockingHit;
		const bool bOverlap = Surface && Surface->OverlapComponent(CapsuleLoc, Capsule->GetComponentQuat(),
			FCollisionShape::MakeCapsule(Radius, HalfHeight));
		// Positive CenterHeight means the center ray hit above the capsule bottom. Ignore it on misses.
		LiftDetail = FString::Printf(TEXT(" ImpactPoint=(%s) ImpactNormal=(%s) Location=(%s) bStartPenetrating=%d PenetrationDepth=%.3f")
			TEXT(" FloorDist=%.3f LineDist=%.3f bLineTrace=%d Radius=%.3f HalfHeight=%.3f CapsuleOverlap=%d")
			TEXT(" CenterHit=%d CenterHeight=%.3f CenterNormal=(%s) CenterStartPenetrating=%d VerifiedPen=%.3f"),
			*Hit.ImpactPoint.ToString(), *Hit.ImpactNormal.ToString(), *Hit.Location.ToString(), int32(Hit.bStartPenetrating),
			Hit.PenetrationDepth, Floor.FloorDist, Floor.LineDist, int32(Floor.bLineTrace), Radius, HalfHeight, int32(bOverlap),
			int32(bCenterHit), bCenterHit ? (Center.ImpactPoint - Bottom).Dot(Up) : 0.0,
			*Center.ImpactNormal.ToString(), int32(Center.bStartPenetrating), VerifiedDepth);
	}
	if (VerifiedDepth <= 0.f)
	{
		ProbeLift(TEXT("LiftRejected"));
		return;
	}

	constexpr float DesiredClearance = (SWMinFloorDist + SWMaxFloorDist) * 0.5f;
	const FVector LiftedLoc = CapsuleLoc + Up * (VerifiedDepth + DesiredClearance);
	const float ProbeRadius = FMath::Max(1.0f, Radius * 0.85f);
	const float HeadReach = FMath::Max(0.0f, HalfHeight - Radius);
	FCollisionQueryParams CeilingParams(SCENE_QUERY_STAT(SWMoverDeckLiftClearance), false, Capsule->GetOwner());
	FCollisionResponseParams CeilingResponse;
	UMovementUtils::InitCollisionParams(Capsule, CeilingParams, CeilingResponse);
	FHitResult CeilingHit;
	const bool bCeilingBlocked = Capsule->GetWorld()->SweepSingleByChannel(
		CeilingHit, LiftedLoc, LiftedLoc + Up * HeadReach, FQuat::Identity,
		Capsule->GetCollisionObjectType(), FCollisionShape::MakeSphere(ProbeRadius), CeilingParams, CeilingResponse);
	if (bCeilingBlocked)
	{
		ProbeLift(TEXT("LiftBlocked"));
		return;
	}

	Capsule->SetWorldLocation(LiftedLoc, false, nullptr, ETeleportType::TeleportPhysics);
	OutputSync->SetTransforms_WorldSpace(LiftedLoc, OutputSync->GetOrientation_WorldSpace(),
		OutputSync->GetVelocity_WorldSpace(), OutputSync->GetAngularVelocityDegrees_WorldSpace(),
		OutputSync->GetMovementBase(), OutputSync->GetMovementBaseBoneName());
	Capsule->ComponentVelocity = OutputSync->GetVelocity_WorldSpace();
	ProbeLift(TEXT("LiftApplied"));

	Floor.FloorDist = DesiredClearance;
	Floor.LineDist = DesiredClearance;
	if (Floor.bLineTrace)
	{
		Floor.HitResult = Center;
	}
	Floor.HitResult.bStartPenetrating = false;
	Blackboard->Set(CommonBlackboard::LastFloorResult, Floor);

	if (OutputSync->GetMovementBase())
	{
		FRelativeBaseInfo BaseInfo;
		BaseInfo.SetFromFloorResult(Floor, LiftedLoc, Up);
		Blackboard->Set(CommonBlackboard::LastFoundDynamicMovementBase, BaseInfo);
	}
}

float SWPlayerLocomotion::VerifiedDeckLiftDepth(const FFloorCheckResult& Floor, float SweepDepth, float HalfHeight,
	const FHitResult& Center, const FVector& Bottom, const FVector& Up, float MaxWalkSlopeCosine)
{
	if (!Floor.IsWalkableFloor() || !IsDeckLiftCandidate(SweepDepth, HalfHeight))
	{
		return 0.f;
	}
	if (!Floor.bLineTrace)
	{
		return SweepDepth;
	}
	// SetFromLineTrace retains the old sweep impact point even when the walkable hit came from a ray.
	if (!Center.GetComponent() || Center.GetComponent() != Floor.HitResult.GetComponent()
		|| !UFloorQueryUtils::IsHitSurfaceWalkable(Center, Up, MaxWalkSlopeCosine))
	{
		return 0.f;
	}
	const float Depth = (Center.ImpactPoint - Bottom).Dot(Up);
	return IsDeckLiftCandidate(Depth, HalfHeight) ? Depth : 0.f;
}

bool SWPlayerLocomotion::ShouldRestorePushWalking(const FMoverTimeStep& Step, const FMoverSyncState& Sync,
	bool bHasTravelIntent, bool bFoundDidGenerateMove)
{
	if (!Step.bIsResimulating || !Step.bIsFirstResimFrame || bFoundDidGenerateMove || bHasTravelIntent
		|| Sync.MovementMode != DefaultModeNames::Walking
		|| Sync.LayeredMoves.FindActiveMove<FLayeredMove_AnimRootMotion>())
	{
		return false;
	}

	if (!Sync.LayeredMoves.FindActiveMove<FSWMoverHitReactionPush>())
	{
		const auto* History = Sync.SyncStateCollection.FindDataByType<FSWMoverGaitState>();
		const auto* State = Sync.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
		if (!History || !History->PushDecaySteps || Sync.LayeredMoves.HasAnyMoves() || !State || !State->GetMovementBase())
		{
			return false;
		}
	}
	static const FName SpringName(TEXT("SmoothWalkingState"));
	return Sync.SyncStateCollection.GetDataArray().ContainsByPredicate([](const TSharedPtr<FMoverDataStructBase>& Data)
	{
		return Data && Data->GetScriptStruct()->GetFName() == SpringName;
	});
}

void USWMoverWalkingMode::GenerateMove_Implementation(const FMoverSimContext& SimContext, const FMoverTickStartData& StartState,
	const FMoverTimeStep& TimeStep, FProposedMove& OutProposedMove) const
{
	if (!ensure(SmoothWalking))
	{
		return;
	}

	const UMoverComponent* Mover = GetMoverComponent();
	const auto& Inputs = StartState.InputCmd.InputCollection;
	const ESWPlayerGait Gait = ResolveMoverGait(Mover, Inputs);
	float MaxSpeed = GaitSpeeds.GetSpeed(Gait);
	const auto* Water = StartState.SyncState.SyncStateCollection.FindDataByType<FSWMoverSwimmingState>();
	if (const auto* Player = Cast<ABasePlayer>(Mover->GetOwner()); Water && Water->bShallow && Player)
	{
		if (const USwimmingComponent* Swimming = Player->GetSwimmingComponent())
		{
			MaxSpeed = FMath::Min(MaxSpeed, Swimming->GetShallowWaterMaxWalkSpeed());
		}
	}

	const auto* Input = Inputs.FindDataByType<FCharacterDefaultInputs>();
	const auto* State = StartState.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	const bool bHasTravelIntent = Input ? !Input->GetMoveInput_WorldSpace().IsNearlyZero()
		: State && !State->GetIntent_WorldSpace().IsNearlyZero();
	const double Speed = State ? State->GetVelocity_WorldSpace().Size2D() : 0.0;
	const FVector2D RunToSprint(GaitSpeeds.Run, GaitSpeeds.Sprint);
	const double MovingFacingTime = FMath::GetMappedRangeValueClamped(RunToSprint, FVector2D(0.4, 0.8), Speed);
	double FacingTime = bHasTravelIntent ? MovingFacingTime : 0.2;
	if (bHasTravelIntent && State && Input && !Input->OrientationIntent.IsNearlyZero())
	{
		const double FacingError = FMath::Abs(FMath::FindDeltaAngleDegrees(State->GetOrientation_WorldSpace().Yaw,
			Input->GetOrientationIntentDir_WorldSpace().Rotation().Yaw));
		FacingTime = FMath::GetMappedRangeValueClamped(FVector2D(90.0, 135.0), FVector2D(MovingFacingTime, 0.2), FacingError);
	}

	// Scope authored tuning to this proposal so simulation and trajectory queries share the engine spring.
	static const auto* AccelerationProperty = FindFProperty<FFloatProperty>(USmoothWalkingMode::StaticClass(), TEXT("Acceleration"));
	static const auto* DecelerationProperty = FindFProperty<FFloatProperty>(USmoothWalkingMode::StaticClass(), TEXT("Deceleration"));
	static const auto* TurningProperty = FindFProperty<FFloatProperty>(USmoothWalkingMode::StaticClass(), TEXT("TurningStrength"));
	static const auto* FacingProperty = FindFProperty<FFloatProperty>(USmoothWalkingMode::StaticClass(), TEXT("FacingSmoothingTime"));
	check(AccelerationProperty && DecelerationProperty && TurningProperty && FacingProperty);
	USmoothWalkingMode* Solver = SmoothWalking.Get();
	const TGuardValue<float> SpeedGuard(Solver->MaxSpeedOverride, MaxSpeed);
	const TGuardValue<float> AccelerationGuard(*AccelerationProperty->ContainerPtrToValuePtr<float>(Solver),
		SWPlayerLocomotion::GetGroundAcceleration(Gait == ESWPlayerGait::Sprint && Speed < GaitSpeeds.Run ? ESWPlayerGait::Run : Gait));
	const TGuardValue<float> DecelerationGuard(*DecelerationProperty->ContainerPtrToValuePtr<float>(Solver),
		SWPlayerLocomotion::GetGroundDeceleration(bHasTravelIntent));
	const TGuardValue<float> TurningGuard(*TurningProperty->ContainerPtrToValuePtr<float>(Solver),
		FMath::GetMappedRangeValueClamped(RunToSprint, FVector2D(8.0, 4.0), Speed));
	const TGuardValue<float> FacingGuard(*FacingProperty->ContainerPtrToValuePtr<float>(Solver), FacingTime);
	const bool bProbe = SWDeckMover::Enabled();
	static const FName DidGenerateKey(TEXT("DidGenerateMove"));
	bool bDidGenerate = false;
	const bool bFound = (bProbe || (TimeStep.bIsResimulating && TimeStep.bIsFirstResimFrame))
		&& SimContext.Blackboard.TryGet(DidGenerateKey, bDidGenerate);
	const auto& Sync = StartState.SyncState;
	const FString Before = bProbe ? ReadWalkingSpringXY(Sync.SyncStateCollection) : FString();
	// Rollback can drop the one-frame marker while restoring the walking spring. Without it
	// SmoothWalking seeds the spring from the push's override velocity on the first replay.
	const bool bRestored = SWPlayerLocomotion::ShouldRestorePushWalking(TimeStep, Sync, bHasTravelIntent, bFound)
		&& SimContext.Blackboard.TrySet(DidGenerateKey, true);
	Solver->GenerateMove_Implementation(SimContext, StartState, TimeStep, OutProposedMove);
	if (bProbe)
	{
		const FString After = ReadWalkingSpringXY(Sync.SyncStateCollection);
		const auto* Player = Mover->GetOwner();
		const auto* Role = Player->HasAuthority() ? TEXT("Authority")
			: Player->GetLocalRole() == ROLE_AutonomousProxy ? TEXT("Owner") : TEXT("Observer");
		const auto* History = Sync.SyncStateCollection.FindDataByType<FSWMoverGaitState>();
		UE_LOG(LogTemp, Log, TEXT("[SWDeckMover] Event=WalkingSpring ServerFrame=%d Resim=%d Role=%s Player=%s HitPush=%d PushDecaySteps=%d ")
			TEXT("FirstResim=%d Restored=%d Found=%d DidGenerateMove=%d StartXY=%.2f ProposedXY=%.2f BeforeXY=%s AfterXY=%s"),
			TimeStep.ServerFrame, int32(TimeStep.bIsResimulating), Role, *Player->GetName(),
			int32(Sync.LayeredMoves.FindActiveMove<FSWMoverHitReactionPush>() != nullptr),
			History ? int32(History->PushDecaySteps) : 0,
			int32(TimeStep.bIsFirstResimFrame), int32(bRestored), int32(bFound), int32(bDidGenerate),
			Speed, OutProposedMove.LinearVelocity.Size2D(), *Before, *After);
	}
}
