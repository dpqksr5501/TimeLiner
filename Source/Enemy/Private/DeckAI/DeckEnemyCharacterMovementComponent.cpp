#include "DeckAI/DeckEnemyCharacterMovementComponent.h"
#include "DeckAI/DeckContactProbe.h"
#include "DeckAI/DeckWalkRouteComponent.h"
#include "GameFramework/Character.h"
#include "Components/CapsuleComponent.h"
#include "SWCharacterMovementComponent.h"

void UDeckEnemyCharacterMovementComponent::OnUnableToFollowBaseMove(
	const FVector& DeltaPosition, const FVector& OldLocation, const FHitResult& Hit)
{
	Super::OnUnableToFollowBaseMove(DeltaPosition, OldLocation, Hit);
	if (!IsValid(UpdatedPrimitive) || !CharacterOwner || !CharacterOwner->HasAuthority()) return;

	const FVector Start = UpdatedPrimitive->GetComponentLocation();
	const FVector Target = OldLocation + DeltaPosition;
	const FVector Remaining = Target - Start;
	SWDeckContact::Sample(CharacterOwner, TEXT("Base.Blocked"), &Hit, Remaining);
	auto* Movement = GetBlockingPlayerMovement(Hit);
	if (!Movement || DeltaPosition.SizeSquared() > FMath::Square(100.) || Remaining.Dot(DeltaPosition) <= 0.
		|| !Movement->CanFollowShipPastPlayer(*CharacterOwner, OldLocation, Target))
	{
		return;
	}

	// The two base updates can run in either order. Exclude only the stale capsule for this sweep.
	UPrimitiveComponent* Body = UpdatedPrimitive;
	UPrimitiveComponent* Blocker = Hit.GetComponent();
	const bool bAlreadyIgnored = Body->GetMoveIgnoreComponents().Contains(Blocker);
	if (!bAlreadyIgnored) Body->IgnoreComponentWhenMoving(Blocker, true);
	FHitResult RetryHit(1.f);
	MoveUpdatedComponent(Remaining, Body->GetComponentQuat(), true, &RetryHit);
	if (!bAlreadyIgnored && IsValid(Body)) Body->IgnoreComponentWhenMoving(Blocker, false);
	if (!IsValid(Body) || !CharacterOwner) return;

	const FVector End = Body->GetComponentLocation();
	SWDeckContact::Sample(CharacterOwner, TEXT("Base.Retry"), &Hit, End - Start);
	if (RetryHit.bBlockingHit)
	{
		SWDeckContact::Sample(CharacterOwner, TEXT("Base.RetryBlocked"), &RetryHit, Target - End);
	}
}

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
		if (!IsPlayerCapsulePenetration(Hit) && Route->TryGetSafePenetrationAdjustment(Hit, SafeAdjustment))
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
