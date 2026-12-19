#include "Movement/SWMoverWalkingMode.h"

#include "BasePlayer.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "DefaultMovementSet/Modes/FallingMode.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "Engine/World.h"
#include "Movement/SWMoverSwimmingMode.h"
#include "MoverDataModelTypes.h"
#include "MoveLibrary/FloorQueryUtils.h"
#include "MoveLibrary/MoverBlackboard.h"
#include "MoveLibrary/MovementUtils.h"
#include "ShipBoardingPoint.h"
#include "UObject/UnrealType.h"

namespace
{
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

bool FSWMoverGaitState::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	uint8 State = uint8(Gait) | (uint8(LastGroundMoveGait) << 2);
	Ar.SerializeBits(&State, 4);
	bOutSuccess = !Ar.IsError() && (State & 3) <= uint8(ESWPlayerGait::Sprint) && (State >> 2) <= uint8(ESWPlayerGait::Sprint);
	if (Ar.IsLoading() && bOutSuccess)
	{
		Gait = ESWPlayerGait(State & 3);
		LastGroundMoveGait = ESWPlayerGait(State >> 2);
	}
	return bOutSuccess;
}

bool FSWMoverGaitState::ShouldReconcile(const FMoverDataStructBase& AuthorityState) const
{
	const auto& Authority = static_cast<const FSWMoverGaitState&>(AuthorityState);
	return Gait != Authority.Gait || LastGroundMoveGait != Authority.LastGroundMoveGait;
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
	OnBasedMovementApplied.AddUniqueDynamic(this, &ThisClass::RefreshBasedFrame);
}

void USWPlayerMoverComponent::RefreshBasedFrame(const FTransform&, const FMoverTimeStep&)
{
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
	if (EndData.SyncState.MovementMode == DefaultModeNames::Walking && Move && !Move->GetMoveInput_WorldSpace().IsNearlyZero())
	{
		GaitState.LastGroundMoveGait = GaitState.Gait;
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

	// Dynamic thin surfaces (such as moving ship decks) can leave a penetrating capsule
	// unresolved across UFloorQueryUtils's line-trace fallback and swept floor adjustment.
	FFloorCheckResult Floor;
	if (!Blackboard->TryGet(CommonBlackboard::LastFloorResult, Floor) || !Floor.IsWalkableFloor()
		|| !UBasedMovementUtils::IsADynamicBase(Floor.HitResult.GetComponent()))
	{
		return;
	}

	// Mirror UE::FloorQueryUtility::MIN_FLOOR_DIST (1.9f) / MAX_FLOOR_DIST (2.4f), which are not MOVER_API exported in UE 5.8.
	constexpr float SWMinFloorDist = 1.9f;
	constexpr float SWMaxFloorDist = 2.4f;

	const FVector Up = Mover->GetUpDirection();
	const FVector CapsuleLoc = Capsule->GetComponentLocation();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float CapsuleBottomUp = CapsuleLoc.Dot(Up) - HalfHeight;
	const float FloorImpactUp = Floor.HitResult.ImpactPoint.Dot(Up);
	const float Penetration = FloorImpactUp - CapsuleBottomUp;
	if (Penetration <= SWMaxFloorDist || Penetration >= HalfHeight)
	{
		return;
	}

	constexpr float DesiredClearance = (SWMinFloorDist + SWMaxFloorDist) * 0.5f;
	const FVector LiftedLoc = CapsuleLoc + Up * (Penetration + DesiredClearance);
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
		return;
	}

	Capsule->SetWorldLocation(LiftedLoc, false, nullptr, ETeleportType::TeleportPhysics);
	OutputSync->SetTransforms_WorldSpace(LiftedLoc, OutputSync->GetOrientation_WorldSpace(),
		OutputSync->GetVelocity_WorldSpace(), OutputSync->GetAngularVelocityDegrees_WorldSpace(),
		OutputSync->GetMovementBase(), OutputSync->GetMovementBaseBoneName());
	Capsule->ComponentVelocity = OutputSync->GetVelocity_WorldSpace();

	Floor.FloorDist = DesiredClearance;
	Floor.LineDist = DesiredClearance;
	Floor.bLineTrace = false;
	Floor.HitResult.bStartPenetrating = false;
	Blackboard->Set(CommonBlackboard::LastFloorResult, Floor);

	if (OutputSync->GetMovementBase())
	{
		FRelativeBaseInfo BaseInfo;
		BaseInfo.SetFromFloorResult(Floor, LiftedLoc, Up);
		Blackboard->Set(CommonBlackboard::LastFoundDynamicMovementBase, BaseInfo);
	}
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
	Solver->GenerateMove_Implementation(SimContext, StartState, TimeStep, OutProposedMove);
}
