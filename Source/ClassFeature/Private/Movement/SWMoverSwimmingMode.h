#pragma once

#include "MovementMode.h"
#include "MovementModeTransition.h"
#include "SwimmingComponent.h"
#include "SWMoverSwimmingMode.generated.h"

USTRUCT()
struct FSWMoverSwimmingState : public FMoverDataStructBase
{
	GENERATED_BODY()

	FSwimPredictionState Prediction;
	float QueryFailureSeconds = 0.f;
	float WaveAnchorSeconds = 0.f;
	float WaveAnchorSimMs = 0.f;
	bool bSwimming = false;
	bool bUnderwater = false;
	bool bShallow = false;

	virtual FMoverDataStructBase* Clone() const override { return new FSWMoverSwimmingState(*this); }
	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
	virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;
	virtual bool ShouldReconcile(const FMoverDataStructBase& AuthorityState) const override;
	virtual void Interpolate(const FMoverDataStructBase& From, const FMoverDataStructBase& To, float Pct) override;
};

template<>
struct TStructOpsTypeTraits<FSWMoverSwimmingState> : TStructOpsTypeTraitsBase2<FSWMoverSwimmingState>
{
	enum { WithNetSerializer = true, WithCopy = true };
};

UCLASS()
class USWMoverSwimmingMode : public UBaseMovementMode
{
	GENERATED_BODY()

public:
	USWMoverSwimmingMode();
	static const FName ModeName;
	static void WriteWaterInput(const USwimmingComponent* Swimming, struct FSWPlayerLocomotionInputs& Requests,
		bool bDive, bool bAscend);
	static void FinalizeWaterState(USwimmingComponent& Swimming, const FSWMoverSwimmingState* State, bool bEntered);
	static void UpdateShallowContact(const UMoverComponent& Mover, const FMoverTimeStep& TimeStep,
		const FMoverTickStartData& StartData, FMoverTickEndData& EndData);
	virtual void SimulationTick_Implementation(const FSimulationTickParams& Params, FMoverTickEndData& Output) override;
};

UCLASS()
class USWMoverWaterEntry : public UBaseMovementModeTransition
{
	GENERATED_BODY()

public:
	virtual FTransitionEvalResult Evaluate_Implementation(const FSimulationTickParams& Params) const override;
};
