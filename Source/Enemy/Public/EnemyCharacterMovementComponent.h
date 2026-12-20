#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EnemyCharacterMovementComponent.generated.h"

class USWCharacterMovementComponent;

UCLASS()
class ENEMY_API UEnemyCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	virtual FVector GetPenetrationAdjustment(const FHitResult& Hit) const override;

protected:
	bool IsPlayerCapsulePenetration(const FHitResult& Hit) const;
	USWCharacterMovementComponent* GetBlockingPlayerMovement(const FHitResult& Hit) const;
	virtual bool ResolvePenetrationImpl(const FVector& Adjustment, const FHitResult& Hit, const FQuat& NewRotation) override;
};
