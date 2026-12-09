#include "Movement/SWPlayerLocomotion.h"

#include "MoverDataModelTypes.h"
#include "MoverSimulationTypes.h"

float FSWPlayerGaitSpeeds::GetSpeed(ESWPlayerGait Gait) const
{
	switch (Gait)
	{
	case ESWPlayerGait::Walk:
		return Walk;
	case ESWPlayerGait::Sprint:
		return Sprint;
	default:
		return Run;
	}
}

FMoverDataStructBase* FSWPlayerLocomotionInputs::Clone() const
{
	return new FSWPlayerLocomotionInputs(*this);
}

UScriptStruct* FSWPlayerLocomotionInputs::GetScriptStruct() const
{
	return StaticStruct();
}

bool FSWPlayerLocomotionInputs::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	uint8 Flags = uint8(bWantsWalk) | (uint8(bWantsSprint) << 1) | (uint8(bSwimDive) << 2)
		| (uint8(bSwimAscend) << 3) | (uint8(WaterServerTimeSeconds > 0.f) << 4);
	Ar.SerializeBits(&Flags, 5);
	if (Ar.IsLoading())
	{
		bWantsWalk = (Flags & 1) != 0;
		bWantsSprint = (Flags & 2) != 0;
		bSwimDive = (Flags & 4) != 0;
		bSwimAscend = (Flags & 8) != 0;
	}
	if (Flags & 16)
	{
		Ar << WaterServerTimeSeconds;
	}
	else if (Ar.IsLoading())
	{
		WaterServerTimeSeconds = 0.f;
	}
	bOutSuccess = !Ar.IsError() && FMath::IsFinite(WaterServerTimeSeconds) && WaterServerTimeSeconds >= 0.f;
	return bOutSuccess;
}

void SWPlayerLocomotion::WriteMoverInput(FMoverInputCmdContext& InputCmd, const FRotator& ControlRotation,
	FVector2D LocalAxes, const FSWPlayerLocomotionInputs& Requests, bool bJumpHeld, bool bJumpPressed)
{
	FCharacterDefaultInputs& Move = InputCmd.InputCollection.FindOrAddMutableDataByType<FCharacterDefaultInputs>();
	Move = FCharacterDefaultInputs();
	Move.ControlRotation = ControlRotation;
	const FRotator ControlYaw(0, ControlRotation.Yaw, 0);
	Move.OrientationIntent = ControlYaw.Vector();
	LocalAxes = LocalAxes.ContainsNaN() ? FVector2D::ZeroVector : LocalAxes.GetClampedToMaxSize(1.0);
	Move.SetMoveInput(EMoveInputType::DirectionalIntent, ControlYaw.RotateVector(FVector(LocalAxes.Y, LocalAxes.X, 0)));
	Move.bIsJumpPressed = bJumpHeld;
	Move.bIsJumpJustPressed = bJumpPressed;
	InputCmd.InputCollection.FindOrAddMutableDataByType<FSWPlayerLocomotionInputs>() = Requests;
}

FVector SWPlayerLocomotion::ResolveDirectionalMoveWorld(const FRotator& ControlRotation, FVector2D LocalAxes,
	const FRotator& FallbackActorRotation, bool& bOutHasDirectionalInput)
{
	if (!LocalAxes.ContainsNaN() && LocalAxes.SizeSquared() > 0.01f)
	{
		const FRotator ControlYaw(0., ControlRotation.Yaw, 0.);
		bOutHasDirectionalInput = true;
		return ControlYaw.RotateVector(FVector(LocalAxes.Y, LocalAxes.X, 0.))
			.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	}

	bOutHasDirectionalInput = false;
	return FRotator(0., FallbackActorRotation.Yaw, 0.).Vector()
		.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
}

double SWPlayerLocomotion::ComputeRollTurnYawRate(double CurrentYaw, double TargetYaw, double StepSeconds)
{
	if (StepSeconds <= UE_SMALL_NUMBER)
	{
		return 0.0;
	}
	const double DeltaYaw = FMath::FindDeltaAngleDegrees(CurrentYaw, TargetYaw);
	return FMath::Clamp(DeltaYaw / StepSeconds, -RollMaxTurnRateDegPerSec, RollMaxTurnRateDegPerSec);
}

ESWPlayerGait SWPlayerLocomotion::ResolveGait(const FMoverDataCollection& Inputs)
{
	const auto* Move = Inputs.FindDataByType<FCharacterDefaultInputs>();
	const auto* Requests = Inputs.FindDataByType<FSWPlayerLocomotionInputs>();
	if (!Move || !Requests)
	{
		return ESWPlayerGait::Run;
	}
	const FVector ControlForward = FRotator(0, Move->ControlRotation.Yaw, 0).Vector();
	return ResolveGait(Move->GetMoveInput_WorldSpace(), ControlForward, *Requests);
}

ESWPlayerGait SWPlayerLocomotion::ResolveGait(const FVector& MoveIntent, const FVector& ControlForward, const FSWPlayerLocomotionInputs& Requests)
{
	if (Requests.bWantsSprint)
	{
		// Include both 45-degree keyboard diagonals with room for network quantization.
		const double ForwardDot = MoveIntent.GetSafeNormal2D().Dot(ControlForward.GetSafeNormal2D());
		if (ForwardDot >= MinSprintForwardDot)
		{
			return ESWPlayerGait::Sprint;
		}
		return ESWPlayerGait::Run;
	}
	return Requests.bWantsWalk ? ESWPlayerGait::Walk : ESWPlayerGait::Run;
}
