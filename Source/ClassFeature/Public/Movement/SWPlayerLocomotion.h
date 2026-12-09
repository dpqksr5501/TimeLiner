#pragma once

#include "CoreMinimal.h"
#include "MoverTypes.h"
#include "SWPlayerLocomotion.generated.h"

struct FMoverInputCmdContext;

UENUM(BlueprintType)
enum class ESWPlayerGait : uint8
{
	Walk,
	Run,
	Sprint
};

USTRUCT(BlueprintType)
struct FSWPlayerGaitSpeeds
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locomotion", meta = (ClampMin = "1.0", Units = "cm/s"))
	float Walk = 165.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locomotion", meta = (ClampMin = "1.0", Units = "cm/s"))
	float Run = 500.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locomotion", meta = (ClampMin = "1.0", Units = "cm/s"))
	float Sprint = 700.f;

	float GetSpeed(ESWPlayerGait Gait) const;
};

/** Requests travel in the input command so the server and replay resolve gait from the same input. */
USTRUCT()
struct FSWPlayerLocomotionInputs : public FMoverDataStructBase
{
	GENERATED_BODY()

	bool bWantsWalk = false;
	bool bWantsSprint = false;
	bool bSwimDive = false;
	bool bSwimAscend = false;
	float WaterServerTimeSeconds = 0.f;

	virtual FMoverDataStructBase* Clone() const override;
	virtual UScriptStruct* GetScriptStruct() const override;
	virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;
};

template<>
struct TStructOpsTypeTraits<FSWPlayerLocomotionInputs> : TStructOpsTypeTraitsBase2<FSWPlayerLocomotionInputs>
{
	enum { WithNetSerializer = true, WithCopy = true };
};

namespace SWPlayerLocomotion
{
	void WriteMoverInput(FMoverInputCmdContext& InputCmd, const FRotator& ControlRotation, FVector2D LocalAxes,
		const FSWPlayerLocomotionInputs& Requests, bool bJumpHeld, bool bJumpPressed);

	FVector ResolveDirectionalMoveWorld(const FRotator& ControlRotation, FVector2D LocalAxes,
		const FRotator& FallbackActorRotation, bool& bOutHasDirectionalInput);

	inline constexpr double MinSprintForwardDot = 0.70;
	inline constexpr double RollMaxTurnRateDegPerSec = 1200.0;
	inline constexpr float JumpLaunchSpeed = 500.f;
	inline constexpr float WalkInputScale = 165.f / 500.f;

	double ComputeRollTurnYawRate(double CurrentYaw, double TargetYaw, double StepSeconds);

	inline float GetGroundAcceleration(ESWPlayerGait Gait)
	{
		return Gait == ESWPlayerGait::Sprint ? 300.f : Gait == ESWPlayerGait::Walk ? 500.f : 800.f;
	}

	inline float GetGroundDeceleration(bool bHasTravelIntent)
	{
		return bHasTravelIntent ? 300.f : 1000.f;
	}

	inline bool IsGroundPivot(const FVector& TravelIntent, const FVector& PriorVelocity)
	{
		return PriorVelocity.SizeSquared2D() > FMath::Square(80.0)
			&& TravelIntent.GetSafeNormal2D().Dot(PriorVelocity.GetSafeNormal2D()) < -0.5;
	}

	inline bool IsSprintDirection(const FVector2D& Input)
	{
		return Input.GetSafeNormal().Y >= MinSprintForwardDot;
	}

	inline bool IsWalkInput(const FVector2D& Input)
	{
		const double MagnitudeSquared = Input.SizeSquared();
		return MagnitudeSquared > UE_KINDA_SMALL_NUMBER && MagnitudeSquared <= FMath::Square(0.5);
	}

	ESWPlayerGait ResolveGait(const FMoverDataCollection& Inputs);
	ESWPlayerGait ResolveGait(const FVector& MoveIntent, const FVector& ControlForward, const FSWPlayerLocomotionInputs& Requests);
}
