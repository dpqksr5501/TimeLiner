#pragma once

#include "CoreMinimal.h"
#include "EnemyCharacterMovementComponent.h"
#include "DeckEnemyCharacterMovementComponent.generated.h"

/** Observe deck walking without changing attack, hit-reaction or client movement. */
UCLASS()
class ENEMY_API UDeckEnemyCharacterMovementComponent : public UEnemyCharacterMovementComponent
{
	GENERATED_BODY()
public:
	virtual void OnUnableToFollowBaseMove(const FVector& DeltaPosition, const FVector& OldLocation, const FHitResult& Hit) override;
	virtual void HandleImpact(const FHitResult& Hit, float TimeSlice = 0.f,
		const FVector& MoveDelta = FVector::ZeroVector) override;
	virtual FVector GetPenetrationAdjustment(const FHitResult& Hit) const override;
#if UE_BUILD_DEVELOPMENT || WITH_EDITOR
protected:
	virtual bool ResolvePenetrationImpl(const FVector& Adjustment, const FHitResult& Hit, const FQuat& NewRotation) override;
	virtual void PerformMovement(float DeltaTime) override;
#endif
};
