#pragma once

#include "CoreMinimal.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "ArrowProjectileMovementComponent.generated.h"

struct FProjectileShotSnapshot;

/** Keeps engine gravity/substeps; delegates each segment's collision to the shared arrow query. */
UCLASS()
class ARTISTICSWCORE_API UArrowProjectileMovementComponent : public UProjectileMovementComponent
{
	GENERATED_BODY()

public:
	void MarkLaunchFrame() { LaunchFrame = GFrameCounter; RemainingDistance = 0.0; }
	void StartDeckLine(const FProjectileShotSnapshot& Shot);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

protected:
	virtual bool MoveUpdatedComponentImpl(const FVector& Delta, const FQuat& NewRotation,
		bool bSweep, FHitResult* OutHit = nullptr, ETeleportType Teleport = ETeleportType::None) override;
	virtual EHandleBlockingHitResult HandleBlockingHit(const FHitResult& Hit, float TimeTick,
		const FVector& MoveDelta, float& SubTickTimeRemaining) override;

private:
	float AdvanceDeckLine(float DeltaTime);
	TWeakObjectPtr<AActor> FlightFrame;
	FVector LocalPosition = FVector::ZeroVector;
	FVector LocalDirection = FVector::ZeroVector;
	FVector ExitVelocity = FVector::ZeroVector;
	double ReleaseSpeed = 0.0;
	double RemainingDistance = 0.0;
	uint64 LaunchFrame = MAX_uint64;
};
