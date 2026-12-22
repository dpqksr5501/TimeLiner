#include "Item/Projectiles/ArrowProjectileMovementComponent.h"

#include "Item/Projectiles/ArrowCollisionQuery.h"
#include "Item/Projectiles/ArrowProjectile.h"

#include "Item/Projectiles/ProjectileLaunchTypes.h"
#include "Movement/MovementFrameVelocity.h"

void UArrowProjectileMovementComponent::StartDeckLine(const FProjectileShotSnapshot& Shot)
{
	FlightFrame = Shot.FlightFrame;
	LocalPosition = Shot.LocalOrigin;
	LocalDirection = Shot.LocalDirection;
	ReleaseSpeed = Shot.Input.Speed;
	RemainingDistance = FVector::Distance(Shot.Input.AimPoint, Shot.SpawnTransform.GetLocation());
	FVector PointVelocity;
	ExitVelocity = Shot.WorldVelocity;
	if (MovementFrameVelocity::TryGetPointVelocity(FlightFrame->GetRootComponent(), NAME_None,
		Shot.SpawnTransform.GetLocation(), PointVelocity)) ExitVelocity += PointVelocity;
	SetTickGroup(TG_PostUpdateWork);
}

float UArrowProjectileMovementComponent::AdvanceDeckLine(float DeltaTime)
{
	AActor* Frame = FlightFrame.Get();
	if (!Frame || !Frame->GetRootComponent() || Frame->GetActorTransform().ContainsNaN())
	{
		RemainingDistance = 0.0;
		return DeltaTime;
	}

	const double Travel = FMath::Min(RemainingDistance, ReleaseSpeed * DeltaTime);
	const FTransform Transform = Frame->GetActorTransform();
	// Rebase BOTH endpoints before testing against the current deck and hurtboxes.
	const FVector Start = Transform.TransformPositionNoScale(LocalPosition);
	LocalPosition += LocalDirection * Travel;
	const FVector End = Transform.TransformPositionNoScale(LocalPosition);
	Velocity = Transform.TransformVectorNoScale(LocalDirection) * ReleaseSpeed;
	const FQuat Facing = Velocity.ToOrientationQuat();
	AArrowProjectile* Arrow = CastChecked<AArrowProjectile>(GetOwner());
	FHitResult Hit;
	const FVector Previous = UpdatedComponent->GetComponentLocation();
	const bool bRebased = !Previous.Equals(Start);
	bool bBlocked = ArrowCollisionQuery::SweepFlight(*Arrow, Start, End, Facing, Hit,
		bRebased ? EQueryMobilityType::Dynamic : EQueryMobilityType::Any);
	FVector Destination = bBlocked ? FMath::Lerp(Start, End, Hit.Time) : End;

	// Stationary scenery does not travel with the deck. Only check its world-space chord.
	if (bRebased)
	{
		FCollisionQueryParams Params = Arrow->MakeFlightQueryParams();
		Params.MobilityType = EQueryMobilityType::Static;
		FHitResult FixedHit;
		if (ArrowCollisionQuery::SweepObstacles(GetWorld(), Previous, End, Facing,
			Arrow->GetObstacleCollisionHalfExtent(), Params, FixedHit) && (!bBlocked || FixedHit.Time <= Hit.Time))
		{
			Hit = FixedHit;
			bBlocked = true;
			Destination = FMath::Lerp(Previous, End, Hit.Time);
		}
	}

	Super::MoveUpdatedComponentImpl(Destination - Previous, Facing, false, nullptr, ETeleportType::None);
	if (bBlocked)
	{
		float Unused = 0.0f;
		HandleBlockingHit(Hit, DeltaTime, End - Start, Unused);
		return 0.0f;
	}

	UpdateComponentVelocity();
	// Cache inertia only for leaving the frame, never integrate it into the local line.
	FVector PointVelocity;
	ExitVelocity = Velocity;
	if (MovementFrameVelocity::TryGetPointVelocity(Frame->GetRootComponent(), NAME_None, End, PointVelocity))
		ExitVelocity += PointVelocity;
	RemainingDistance -= Travel;
	return RemainingDistance > 0.0 ? 0.0f : static_cast<float>(DeltaTime - Travel / ReleaseSpeed);
}

void UArrowProjectileMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType,
	FActorComponentTickFunction* TickFunction)
{
	// A late-frame spawn must not integrate a whole frame that occurred before release.
	if (LaunchFrame == GFrameCounter) return;
	if (RemainingDistance > 0.0)
	{
		if (!UpdatedComponent || !bSimulationEnabled || ShouldSkipUpdate(DeltaTime) || !GetOwner()->HasAuthority()) return;
		DeltaTime = AdvanceDeckLine(DeltaTime);
		if (!UpdatedComponent || RemainingDistance > 0.0) return;
		FlightFrame.Reset();
		Velocity = ExitVelocity;
		UpdateComponentVelocity();
		if (DeltaTime <= 0.0f) return;
	}
	Super::TickComponent(DeltaTime, TickType, TickFunction);
}

bool UArrowProjectileMovementComponent::MoveUpdatedComponentImpl(const FVector& Delta, const FQuat& NewRotation,
	bool bSweep, FHitResult* OutHit, ETeleportType Teleport)
{
	AArrowProjectile* Arrow = Cast<AArrowProjectile>(GetOwner());
	if (!Arrow || !UpdatedComponent)
		return Super::MoveUpdatedComponentImpl(Delta, NewRotation, bSweep, OutHit, Teleport);

	FHitResult Hit(1.0f);
	bool bBlocked = false;
	if (bSweep && Teleport == ETeleportType::None && Arrow->HasAuthority())
	{
		const FVector Start = UpdatedComponent->GetComponentLocation();
		bBlocked = ArrowCollisionQuery::SweepFlight(*Arrow, Start, Start + Delta, NewRotation, Hit);
	}
	// Do not run a second engine sweep with the large legacy BoxComp. Collision was
	// already resolved above, before either damage or StopSimulating can occur.
	const bool bMoved = Super::MoveUpdatedComponentImpl(Delta * (bBlocked ? Hit.Time : 1.0f),
		NewRotation, false, nullptr, Teleport);
	if (OutHit) *OutHit = Hit;
	return bMoved;
}

UProjectileMovementComponent::EHandleBlockingHitResult UArrowProjectileMovementComponent::HandleBlockingHit(
	const FHitResult& Hit, float TimeTick, const FVector& MoveDelta, float& SubTickTimeRemaining)
{
	SubTickTimeRemaining = 0.0f;
	// The engine has now advanced velocity to impact time. Preserve it for damage/FX
	// before StopSimulating zeroes the velocity. Initial penetrations take this path too.
	UpdateComponentVelocity();
	if (AArrowProjectile* Arrow = Cast<AArrowProjectile>(GetOwner())) Arrow->HandleFlightImpact(Hit);
	if (UpdatedComponent) StopSimulating(Hit);
	return EHandleBlockingHitResult::Abort;
}
