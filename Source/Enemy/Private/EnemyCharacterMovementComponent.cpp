#include "EnemyCharacterMovementComponent.h"

#include "BaseEnemy.h"
#include "BasePlayer.h"
#include "Components/CapsuleComponent.h"
#include "DeckAI/DeckEnemyCombatComponent.h"
#include "SWCharacterMovementComponent.h"

namespace
{
const ABasePlayer* GetBlockingPlayer(const ABaseEnemy* Enemy, const FHitResult& Hit)
{
	if (!Hit.bBlockingHit || !IsValid(Enemy) || !Enemy->HasAuthority())
	{
		return nullptr;
	}
	const auto* Player = Cast<ABasePlayer>(Hit.GetActor());
	return IsValid(Player) && Hit.GetComponent() == Player->GetCapsuleComponent() ? Player : nullptr;
}
}

bool UEnemyCharacterMovementComponent::IsPlayerCapsulePenetration(const FHitResult& Hit) const
{
	return Hit.bStartPenetrating && GetBlockingPlayer(Cast<ABaseEnemy>(CharacterOwner), Hit);
}

FVector UEnemyCharacterMovementComponent::GetPenetrationAdjustment(const FHitResult& Hit) const
{
	// The engine can combine a second hit's adjustment with the initial correction.
	return IsPlayerCapsulePenetration(Hit) ? FVector::ZeroVector : Super::GetPenetrationAdjustment(Hit);
}

USWCharacterMovementComponent* UEnemyCharacterMovementComponent::GetBlockingPlayerMovement(const FHitResult& Hit) const
{
	const auto* Enemy = Cast<ABaseEnemy>(CharacterOwner);
	const auto* Player = GetBlockingPlayer(Enemy, Hit);
	if (!Player || MovementMode != MOVE_Walking
		|| !PendingLaunchVelocity.IsNearlyZero() || !PendingImpulseToApply.IsNearlyZero() || !PendingForceToApply.IsNearlyZero())
	{
		return nullptr;
	}
	const auto* Combat = Enemy->FindComponentByClass<UDeckEnemyCombatComponent>();
	return Combat && Combat->HasCommittedAttack() ? nullptr : Cast<USWCharacterMovementComponent>(Player->GetCharacterMovement());
}

bool UEnemyCharacterMovementComponent::ResolvePenetrationImpl(
	const FVector& Adjustment, const FHitResult& Hit, const FQuat& NewRotation)
{
	if (!IsPlayerCapsulePenetration(Hit))
	{
		return Super::ResolvePenetrationImpl(Adjustment, Hit, NewRotation);
	}
	if (FMath::Abs(Hit.Normal.Z) < 0.2f)
	{
		if (auto* Movement = GetBlockingPlayerMovement(Hit))
		{
			Movement->RequestEnemySeparation(*CharacterOwner);
		}
	}
	// The enemy didn't move. Don't retry its original sweep through the player.
	return false;
}
