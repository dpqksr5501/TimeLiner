#include "DeckAI/DeckEnemyCharacterMovementComponent.h"
#include "DeckAI/DeckContactProbe.h"
#include "DeckAI/DeckWalkRouteComponent.h"
#include "GameFramework/Character.h"

void UDeckEnemyCharacterMovementComponent::HandleImpact(const FHitResult& Hit, float TimeSlice, const FVector& MoveDelta)
{
	SWDeckContact::Sample(CharacterOwner, TEXT("Impact.Enter"), &Hit, MoveDelta);
	Super::HandleImpact(Hit, TimeSlice, MoveDelta);
	if (UDeckWalkRouteComponent* Route = CharacterOwner ? CharacterOwner->FindComponentByClass<UDeckWalkRouteComponent>() : nullptr)
		Route->ObserveMovementImpact(Hit, MoveDelta);
	SWDeckContact::Sample(CharacterOwner, TEXT("Impact.Exit"), &Hit, MoveDelta);
}

FVector UDeckEnemyCharacterMovementComponent::GetPenetrationAdjustment(const FHitResult& Hit) const
{
	SWDeckContact::Sample(CharacterOwner, TEXT("Adjustment.Enter"), &Hit);
	if (UDeckWalkRouteComponent* Route = CharacterOwner ? CharacterOwner->FindComponentByClass<UDeckWalkRouteComponent>() : nullptr)
	{
		Route->ObserveMovementImpact(Hit, FVector::ZeroVector);
		FVector SafeAdjustment;
		if (Route->TryGetSafePenetrationAdjustment(Hit, SafeAdjustment))
		{
			SWDeckContact::Sample(CharacterOwner, TEXT("Adjustment.Safe"), &Hit, SafeAdjustment);
			return SafeAdjustment;
		}
	}
	const FVector Adjustment = Super::GetPenetrationAdjustment(Hit);
	SWDeckContact::Sample(CharacterOwner, TEXT("Adjustment.Default"), &Hit, Adjustment);
	return Adjustment;
}

#if UE_BUILD_DEVELOPMENT || WITH_EDITOR
bool UDeckEnemyCharacterMovementComponent::ResolvePenetrationImpl(const FVector& Adjustment, const FHitResult& Hit, const FQuat& NewRotation)
{
	if (!SWDeckContact::Enabled() || !UpdatedComponent) return Super::ResolvePenetrationImpl(Adjustment, Hit, NewRotation);
	const FVector Start = UpdatedComponent->GetComponentLocation();
	SWDeckContact::Sample(CharacterOwner, TEXT("Resolve.Request"), &Hit, Adjustment);
	const bool bResolved = Super::ResolvePenetrationImpl(Adjustment, Hit, NewRotation);
	if (UpdatedComponent)
		SWDeckContact::Sample(CharacterOwner, TEXT("Resolve.Actual"), &Hit, UpdatedComponent->GetComponentLocation() - Start, bResolved);
	return bResolved;
}

void UDeckEnemyCharacterMovementComponent::PerformMovement(float DeltaTime)
{
	if (!SWDeckContact::Enabled() || !UpdatedComponent)
	{
		Super::PerformMovement(DeltaTime);
		return;
	}
	const FVector Start = UpdatedComponent->GetComponentLocation();
	if (!PendingImpulseToApply.IsZero()) SWDeckContact::Sample(CharacterOwner, TEXT("Impulse"), nullptr, PendingImpulseToApply);
	if (!PendingForceToApply.IsZero()) SWDeckContact::Sample(CharacterOwner, TEXT("Force"), nullptr, PendingForceToApply);
	if (!PendingLaunchVelocity.IsZero()) SWDeckContact::Sample(CharacterOwner, TEXT("Launch"), nullptr, PendingLaunchVelocity);
	SWDeckContact::Sample(CharacterOwner, TEXT("Move.Enter"));
	Super::PerformMovement(DeltaTime);
	if (UpdatedComponent)
		SWDeckContact::Sample(CharacterOwner, TEXT("Move.Exit"), nullptr, UpdatedComponent->GetComponentLocation() - Start);
}
#endif
