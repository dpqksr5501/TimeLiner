#include "Movement/SWMoverSwimmingMode.h"

#include "BasePlayer.h"
#include "Components/CapsuleComponent.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "MoveLibrary/FloorQueryUtils.h"
#include "MoveLibrary/MovementUtils.h"
#include "MoveLibrary/MoverBlackboard.h"
#include "MoverComponent.h"
#include "MoverDataModelTypes.h"
#include "MoverSimulationTypes.h"
#include "MoverTypes.h"
#include "Movement/SWPlayerLocomotion.h"

namespace
{
USwimmingComponent* GetSwimming(const UMoverComponent* Mover)
{
	const ABasePlayer* Player = Cast<ABasePlayer>(Mover ? Mover->GetOwner() : nullptr);
	return Player ? Player->GetSwimmingComponent() : nullptr;
}

float ResolveWaterTime(float Now, const FSWPlayerLocomotionInputs* Input)
{
	const float Requested = Input ? Input->WaterServerTimeSeconds : 0.f;
	return Requested > 0.f && FMath::IsFinite(Requested) && Requested >= Now - 2.f && Requested <= Now + .25f
		? Requested : Now;
}

FVector ResolveSwimInput(const FCharacterDefaultInputs* Input, bool bCameraDirected)
{
	if (!Input)
	{
		return FVector::ZeroVector;
	}
	const FVector WorldInput = Input->GetMoveInput_WorldSpace();
	if (bCameraDirected)
	{
		const FRotator Yaw(0, Input->ControlRotation.Yaw, 0);
		const FVector Local = Yaw.UnrotateVector(WorldInput);
		return Input->ControlRotation.RotateVector(Local);
	}
	return WorldInput;
}
}

const FName USWMoverSwimmingMode::ModeName(TEXT("Swimming"));

bool FSWMoverSwimmingState::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	uint8 Flags = uint8(bSwimming) | (uint8(bUnderwater) << 1) | (uint8(bShallow) << 2)
		| (uint8(Prediction.MovementState) << 3) | (uint8(Prediction.bRawDiveInputHeld) << 5)
		| (uint8(Prediction.bRawAscendInputHeld) << 6) | (uint8(Prediction.bDiveInputSuppressedUntilRelease) << 7);
	Ar.SerializeBits(&Flags, 8);
	uint8 AscendSuppressed = uint8(Prediction.bAscendInputSuppressedUntilRelease);
	Ar.SerializeBits(&AscendSuppressed, 1);
	if (Ar.IsLoading())
	{
		bSwimming = (Flags & 1) != 0;
		bUnderwater = (Flags & 2) != 0;
		bShallow = (Flags & 4) != 0;
		Prediction.MovementState = ESwimMovementState((Flags >> 3) & 3);
		Prediction.bRawDiveInputHeld = (Flags & 32) != 0;
		Prediction.bRawAscendInputHeld = (Flags & 64) != 0;
		Prediction.bDiveInputSuppressedUntilRelease = (Flags & 128) != 0;
		Prediction.bAscendInputSuppressedUntilRelease = AscendSuppressed != 0;
	}
	if (bSwimming)
	{
		Ar << Prediction.SurfaceTransitionElapsed << Prediction.SurfaceTransitionStallElapsed
			<< Prediction.SurfaceTransitionEntryHoldElapsed << Prediction.LastSurfaceTransitionProgressDepth
			<< QueryFailureSeconds << WaveAnchorSeconds << WaveAnchorSimMs;
	}
	else if (Ar.IsLoading())
	{
		*this = FSWMoverSwimmingState();
		bShallow = (Flags & 4) != 0;
	}
	bOutSuccess = !Ar.IsError();
	return bOutSuccess;
}

bool FSWMoverSwimmingState::ShouldReconcile(const FMoverDataStructBase& AuthorityState) const
{
	const auto& Authority = static_cast<const FSWMoverSwimmingState&>(AuthorityState);
	return bSwimming != Authority.bSwimming || bShallow != Authority.bShallow || bUnderwater != Authority.bUnderwater
		|| Prediction.MovementState != Authority.Prediction.MovementState
		|| Prediction.bRawDiveInputHeld != Authority.Prediction.bRawDiveInputHeld
		|| Prediction.bRawAscendInputHeld != Authority.Prediction.bRawAscendInputHeld
		|| Prediction.bDiveInputSuppressedUntilRelease != Authority.Prediction.bDiveInputSuppressedUntilRelease
		|| Prediction.bAscendInputSuppressedUntilRelease != Authority.Prediction.bAscendInputSuppressedUntilRelease
		|| !FMath::IsNearlyEqual(Prediction.LastSurfaceTransitionProgressDepth, Authority.Prediction.LastSurfaceTransitionProgressDepth, 5.f)
		|| !FMath::IsNearlyEqual(Prediction.SurfaceTransitionElapsed, Authority.Prediction.SurfaceTransitionElapsed, .05f)
		|| !FMath::IsNearlyEqual(Prediction.SurfaceTransitionEntryHoldElapsed, Authority.Prediction.SurfaceTransitionEntryHoldElapsed, .05f)
		|| !FMath::IsNearlyEqual(Prediction.SurfaceTransitionStallElapsed, Authority.Prediction.SurfaceTransitionStallElapsed, .05f)
		|| !FMath::IsNearlyEqual(QueryFailureSeconds, Authority.QueryFailureSeconds, .05f)
		|| !FMath::IsNearlyEqual(WaveAnchorSeconds - WaveAnchorSimMs * .001f,
			Authority.WaveAnchorSeconds - Authority.WaveAnchorSimMs * .001f, .025f);
}

void FSWMoverSwimmingState::Interpolate(const FMoverDataStructBase& From, const FMoverDataStructBase& To, float Pct)
{
	*this = static_cast<const FSWMoverSwimmingState&>(Pct < 1.f ? From : To);
}

USWMoverSwimmingMode::USWMoverSwimmingMode()
{
	GameplayTags.AddTag(Mover_IsSwimming);
}

void USWMoverSwimmingMode::WriteWaterInput(const USwimmingComponent* Swimming, FSWPlayerLocomotionInputs& Requests,
	bool bDive, bool bAscend)
{
	if (Swimming && Swimming->NeedsDeterministicWaveTime())
	{
		Requests.bSwimDive = bDive;
		Requests.bSwimAscend = bAscend;
		Requests.WaterServerTimeSeconds = Swimming->GetCurrentSynchronizedServerTime();
	}
}

void USWMoverSwimmingMode::FinalizeWaterState(USwimmingComponent& Swimming, const FSWMoverSwimmingState* State, bool bEntered)
{
	Swimming.bIsInShallowWater = State && State->bShallow;
	if (State && State->bSwimming)
	{
		Swimming.RestorePredictedSwimState(State->Prediction);
		Swimming.bIsUnderwater = State->bUnderwater;
		if (bEntered)
		{
			Swimming.ApplySwimmingGameplayState(true);
		}
	}
}

void USWMoverSwimmingMode::UpdateShallowContact(const UMoverComponent& Mover, const FMoverTimeStep& TimeStep,
	const FMoverTickStartData& StartData, FMoverTickEndData& EndData)
{
	if (EndData.SyncState.MovementMode == ModeName)
	{
		return;
	}
	auto& State = EndData.SyncState.SyncStateCollection.FindOrAddMutableDataByType<FSWMoverSwimmingState>();
	State = FSWMoverSwimmingState();
	const USwimmingComponent* Swimming = GetSwimming(&Mover);
	if (EndData.SyncState.MovementMode != DefaultModeNames::Walking || !Swimming || !Swimming->CapsuleComponent
		|| !Swimming->NeedsDeterministicWaveTime() || Swimming->IsInsideCabinWaterCull())
	{
		return;
	}
	if (const auto* Sync = EndData.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>())
	{
		const auto* Input = StartData.InputCmd.InputCollection.FindDataByType<FSWPlayerLocomotionInputs>();
		const double WaveTime = ResolveWaterTime(Swimming->GetCurrentSynchronizedServerTime(), Input);
		State.bShallow = Swimming->QueryWaterContact(Sync->GetLocation_WorldSpace(), WaveTime).IsWet();
	}
}

FTransitionEvalResult USWMoverWaterEntry::Evaluate_Implementation(const FSimulationTickParams& Params) const
{
	const USwimmingComponent* Swimming = GetSwimming(GetMoverComponent());
	const auto* Sync = Params.StartState.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	if (!Sync || !Swimming || !Swimming->CapsuleComponent || !Swimming->NeedsDeterministicWaveTime()
		|| Swimming->IsInsideCabinWaterCull())
	{
		return FTransitionEvalResult::NoTransition;
	}
	const auto* Input = Params.StartState.InputCmd.InputCollection.FindDataByType<FSWPlayerLocomotionInputs>();
	const double WaveTime = ResolveWaterTime(Swimming->GetCurrentSynchronizedServerTime(), Input);
	const auto Contact = Swimming->QueryWaterContact(Sync->GetLocation_WorldSpace(), WaveTime);
	return Contact.IsWet() && Contact.FeetSubmersion >= Contact.EntryDepth
		? FTransitionEvalResult(USWMoverSwimmingMode::ModeName) : FTransitionEvalResult::NoTransition;
}

void USWMoverSwimmingMode::SimulationTick_Implementation(const FSimulationTickParams& Params, FMoverTickEndData& Output)
{
	UMoverComponent* Mover = GetMoverComponent();
	USwimmingComponent* Swimming = GetSwimming(Mover);
	USceneComponent* Updated = Params.MovingComps.UpdatedComponent.Get();
	const auto* StartSync = Params.StartState.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	if (!Swimming || !Swimming->CapsuleComponent || !Updated || !StartSync)
	{
		return;
	}
	const auto* PriorState = Params.StartState.SyncState.SyncStateCollection.FindDataByType<FSWMoverSwimmingState>();
	auto Water = PriorState ? *PriorState : FSWMoverSwimmingState();
	const auto* Input = Params.StartState.InputCmd.InputCollection.FindDataByType<FSWPlayerLocomotionInputs>();
	const float DeltaSeconds = Params.TimeStep.StepMs * .001f;
	const float SimMs = Params.TimeStep.BaseSimTimeMs;
	const bool bEntering = !Water.bSwimming;
	if (bEntering)
	{
		Water = FSWMoverSwimmingState();
		Water.bSwimming = true;
		Water.WaveAnchorSeconds = ResolveWaterTime(Swimming->GetCurrentSynchronizedServerTime(), Input);
		Water.WaveAnchorSimMs = SimMs;
	}
	const double WaveTime = Water.WaveAnchorSeconds + (SimMs - Water.WaveAnchorSimMs) * .001;
	const FVector Location = StartSync->GetLocation_WorldSpace();
	const auto Contact = Swimming->QueryWaterContact(Location, WaveTime);
	const bool bCabin = Swimming->IsInsideCabinWaterCull();
	Water.QueryFailureSeconds = Contact.Sample.bIsValid ? 0.f : Water.QueryFailureSeconds + DeltaSeconds;
	const bool bDry = bCabin || (Contact.Sample.bIsValid ? Contact.FeetSubmersion < Contact.ExitDepth
		: Water.QueryFailureSeconds >= Swimming->WaterQueryFailureGraceTime);
	if (bDry)
	{
		const auto* Settings = Mover->FindSharedSettings<UCommonLegacyMovementSettings>();
		FFloorCheckResult Floor;
		FFloorCheckSettings FloorSettings;
		if (Settings)
		{
			FloorSettings.FloorSweepDistance = Settings->FloorSweepDistance;
			FloorSettings.MaxWalkSlopeCosine = Settings->MaxWalkSlopeCosine;
			FloorSettings.bUseFlatBaseForFloorChecks = Settings->bUseFlatBaseForFloorChecks;
			FloorSettings.PerchRadiusThreshold = Settings->PerchRadiusThreshold;
		}
		UFloorQueryUtils::FindFloor(Params.MovingComps, FloorSettings, Location, Floor);
		if (Floor.IsWalkableFloor() || bCabin || !Contact.Sample.bIsValid || Contact.FeetSubmersion < -100.f)
		{
			Output.SyncState.SyncStateCollection.FindOrAddMutableDataByType<FSWMoverSwimmingState>() = FSWMoverSwimmingState();
			Output.MovementEndState.NextModeName = Floor.IsWalkableFloor() ? DefaultModeNames::Walking : DefaultModeNames::Falling;
			Output.MovementEndState.RemainingMs = Params.TimeStep.StepMs;
			return;
		}
	}

	const FSwimPredictionState CommittedPrediction = Swimming->GetPredictionState();
	const TGuardValue<bool> UnderwaterGuard(Swimming->bIsUnderwater, Water.bUnderwater);
	Swimming->RestorePredictedSwimState(Water.Prediction);
	if (bEntering && Contact.Sample.bIsValid)
	{
		const float Depth = Contact.Sample.SurfaceZ - Location.Z;
		Swimming->EnterSwimMovementState(Depth >= Swimming->SubmergedDepthThreshold
			? ESwimMovementState::Submerged : ESwimMovementState::Surface, Depth, TEXT("MoverWaterEntry"));
	}
	Swimming->SetRawVerticalSwimInput(Input && Input->bSwimDive, Input && Input->bSwimAscend);
	const auto* Move = Params.StartState.InputCmd.InputCollection.FindDataByType<FCharacterDefaultInputs>();
	const bool bCameraDirected = Water.bUnderwater && Swimming->MovementState == ESwimMovementState::Submerged
		&& !Swimming->HasVerticalSwimInput();
	const FVector Direction = ResolveSwimInput(Move, bCameraDirected);
	FVector Velocity = Swimming->ComputeSwimVelocity(DeltaSeconds, Contact.Sample, Location,
		StartSync->GetVelocity_WorldSpace(), Direction, bCameraDirected).Velocity;
	const FQuat Rotation = Move && !Move->OrientationIntent.IsNearlyZero()
		? Move->GetOrientationIntentDir_WorldSpace().ToOrientationQuat() : Updated->GetComponentQuat();
	FMovementRecord MoveRecord;
	MoveRecord.SetDeltaSeconds(DeltaSeconds);
	FHitResult Hit(1.f);
	if (!Velocity.IsNearlyZero() || !Rotation.Equals(Updated->GetComponentQuat()))
	{
		const FVector Delta = Velocity * DeltaSeconds;
		UMovementUtils::TrySafeMoveUpdatedComponent(Params.MovingComps, Delta, Rotation, true, Hit, ETeleportType::None, MoveRecord);
		if (Hit.IsValidBlockingHit())
		{
			if (Hit.Normal.Z > .5f && Velocity.Z < 0.f)
			{
				Velocity.Z = 0.f;
			}
			UMovementUtils::TryMoveToSlideAlongSurface(Params.MovingComps, Velocity * DeltaSeconds,
				1.f - Hit.Time, Rotation, Hit.Normal, Hit, true, MoveRecord);
		}
	}
	Swimming->UpdateSwimState(DeltaSeconds, Contact.Sample, Updated->GetComponentLocation().Z, Velocity, Hit.IsValidBlockingHit());
	if (Contact.Sample.bIsValid)
	{
		const double HeadZ = Updated->GetComponentLocation().Z + Swimming->CapsuleComponent->GetUnscaledCapsuleHalfHeight() - 15.f;
		const float Threshold = Water.bUnderwater ? -Swimming->UnderwaterExitHeadClearance : Swimming->UnderwaterEntryHeadSubmersion;
		Water.bUnderwater = Contact.Sample.SurfaceZ - HeadZ > Threshold;
	}
	Water.Prediction = Swimming->GetPredictionState();
	Swimming->RestorePredictedSwimState(CommittedPrediction);
	Output.SyncState.SyncStateCollection.FindOrAddMutableDataByType<FSWMoverSwimmingState>() = Water;
	auto& Sync = Output.SyncState.SyncStateCollection.FindOrAddMutableDataByType<FMoverDefaultSyncState>();
	Sync.MoveDirectionIntent = Direction;
	Sync.SetTransforms_WorldSpace(Updated->GetComponentLocation(), Updated->GetComponentRotation(), Velocity, FVector::ZeroVector);
	Mover->GetSimBlackboard_Mutable()->Invalidate(CommonBlackboard::LastFloorResult);
	Mover->GetSimBlackboard_Mutable()->Invalidate(CommonBlackboard::LastFoundDynamicMovementBase);
}
