#pragma once

#include "DefaultMovementSet/CharacterMoverComponent.h"
#include "DefaultMovementSet/Modes/SmoothWalkingMode.h"
#include "InstantMovementEffect.h"
#include "Movement/SWPlayerLocomotion.h"
#include "SWMoverWalkingMode.generated.h"

class UFallingMode;
struct FFloorCheckResult;

namespace SWPlayerLocomotion
{
	float VerifiedDeckLiftDepth(const FFloorCheckResult& Floor, float SweepDepth, float HalfHeight,
		const FHitResult& Center, const FVector& Bottom, const FVector& Up, float MaxWalkSlopeCosine);
}

USTRUCT()
struct FSWMoverGaitState : public FMoverDataStructBase
{
	GENERATED_BODY()

	ESWPlayerGait Gait = ESWPlayerGait::Run;
	ESWPlayerGait LastGroundMoveGait = ESWPlayerGait::Run;

	virtual FMoverDataStructBase* Clone() const override { return new FSWMoverGaitState(*this); }
	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
	virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;
	virtual bool ShouldReconcile(const FMoverDataStructBase& AuthorityState) const override;
	virtual void Interpolate(const FMoverDataStructBase& From, const FMoverDataStructBase& To, float Pct) override;
};

template<>
struct TStructOpsTypeTraits<FSWMoverGaitState> : TStructOpsTypeTraitsBase2<FSWMoverGaitState>
{
	enum { WithNetSerializer = true, WithCopy = true };
};

USTRUCT()
struct FSWMoverMountEffect : public FInstantMovementEffect
{
	GENERATED_BODY()

	bool bMount = false;
	TWeakObjectPtr<UPrimitiveComponent> Base;
	TWeakObjectPtr<USceneComponent> TargetFrame;
	FTransform WorldTarget = FTransform::Identity;
	FTransform RelativeTarget = FTransform::Identity;

	virtual FInstantMovementEffect* Clone() const override { return new FSWMoverMountEffect(*this); }
	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }
	virtual bool ApplyMovementEffect(FApplyMovementEffectParams& Params, FMoverSyncState& Output) override;
};

UCLASS()
class USWMoverMountedMode : public UBaseMovementMode
{
	GENERATED_BODY()

public:
	static const FName ModeName;
	virtual void SimulationTick_Implementation(const FSimulationTickParams& Params, FMoverTickEndData& Output) override;
};

UCLASS()
class USWMoverWalkingMode : public UWalkingMode
{
	GENERATED_BODY()

public:
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion")
	FSWPlayerGaitSpeeds GaitSpeeds;

	virtual void GenerateMove_Implementation(const FMoverSimContext& SimContext, const FMoverTickStartData& StartState,
		const FMoverTimeStep& TimeStep, FProposedMove& OutProposedMove) const override;
	virtual void OnRegistered(FName ModeName, const FMoverSimContext& SimContext) override;
	virtual void OnUnregistered(const FMoverSimContext& SimContext) override;
	virtual void SimulationTick_Implementation(const FSimulationTickParams& Params, FMoverTickEndData& Output) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<USmoothWalkingMode> SmoothWalking;
};

UCLASS()
class USWMoverFallingMode : public UBaseMovementMode
{
	GENERATED_BODY()

public:
	USWMoverFallingMode();

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion", meta = (ClampMin = "0", ForceUnits = "deg/s"))
	float AirTurningRate = 300.f;

	virtual void GenerateMove_Implementation(const FMoverSimContext& SimContext, const FMoverTickStartData& StartState,
		const FMoverTimeStep& TimeStep, FProposedMove& OutProposedMove) const override;
	virtual void OnRegistered(FName ModeName, const FMoverSimContext& SimContext) override;
	virtual void OnUnregistered(const FMoverSimContext& SimContext) override;
	virtual void SimulationTick_Implementation(const FSimulationTickParams& Params, FMoverTickEndData& Output) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UFallingMode> FallingSolver;
};

UCLASS()
class USWPlayerMoverComponent : public UCharacterMoverComponent
{
	GENERATED_BODY()

public:
	USWPlayerMoverComponent();
	FSWMoverGaitState GetGroundGaitState() const;
	virtual void OnPostSimulate(const FMoverTimeStep& TimeStep, const FMoverTickStartData& StartData,
		FMoverTickEndData& EndData) override;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void ProbeRollback(const FMoverTimeStep& CurrentTimeStep, const FMoverTimeStep& ExpungedTimeStep);

	UFUNCTION()
	void RefreshBasedFrame(const FTransform& TransformDelta, const FMoverTimeStep& TimeStep);
};
