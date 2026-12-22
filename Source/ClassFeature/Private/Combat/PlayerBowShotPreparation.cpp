#include "Combat/PlayerBowShotPreparation.h"

#include "Components/SceneComponent.h"
#include "GameFramework/Actor.h"
#include "HAL/IConsoleManager.h"
#include "Item/Projectiles/ProjectileShotPreparation.h"
#include "Movement/MovementFrameVelocity.h"
#include "Ship.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "BaseCharacter.h"
#include "BaseGameplayTags.h"
#include "CollisionChannels.h"
#include "Components/CombatHurtboxComponent.h"
#include "Components/PrimitiveComponent.h"

namespace
{
	TAutoConsoleVariable<float> CVarPlayerBowGravityScale(TEXT("sw.PlayerBow.GravityScale"), -1.0f,
		TEXT("Player bow new shots only: -1 uses BP authored gravity; 0 disables gravity for aim diagnosis."), ECVF_Cheat);

	AShip* FindSupportedShip(const AActor* Shooter)
	{
		FName Bone;
		// Only current support or attachment transfers ship motion; Owner/HostShip can be stale.
		for (const USceneComponent* Component = MovementFrameVelocity::GetCarrier(Shooter, Bone);
			Component; Component = Component->GetAttachParent())
		{
			if (AShip* Ship = Cast<AShip>(Component->GetOwner())) return Ship;
		}
		return nullptr;
	}
}

AActor* PlayerBowShotPreparation::GetSupportedShip(const AActor* Actor)
{
	return FindSupportedShip(Actor);
}

bool PlayerBowShotPreparation::IsDeckTarget(const AActor* Shooter, const FHitResult& Surface)
{
	ACharacter* Target = Cast<ACharacter>(Surface.GetActor());
	if (!IsValid(Shooter) || !IsValid(Target) || Shooter == Target || !Surface.IsValidBlockingHit()
		|| !Surface.GetComponent() || Surface.GetComponent()->GetCollisionResponseToChannel(ECC_Arrow) != ECR_Block
		|| !UCombatHurtboxComponent::IsValidHitSurface(Target, Surface)) return false;
	const AShip* Frame = FindSupportedShip(Shooter);
	if (!IsValid(Frame) || Frame != FindSupportedShip(Target)) return false;
	// BaseEnemy installs loose team tags on authority only.
	const ABaseCharacter* Character = Cast<ABaseCharacter>(Target);
	if (!Shooter->HasAuthority() && Character && Character->IsEnemyCharacterForEffects()) return true;
	const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
	return ASC && ASC->HasMatchingGameplayTag(Team_Enemy) && !ASC->HasMatchingGameplayTag(Team_Player);
}

double PlayerBowShotPreparation::GetGravityScale(double AuthoredScale)
{
	const float Override = CVarPlayerBowGravityScale.GetValueOnGameThread();
	return FMath::IsFinite(Override) && Override >= 0.0f ? Override : AuthoredScale;
}

bool PlayerBowShotPreparation::Prepare(const AActor* Shooter, const FProjectileShotInput& Input,
	FProjectileShotSnapshot& OutShot, const FHitResult& Surface)
{
	OutShot = FProjectileShotSnapshot();
	if (!IsValid(Shooter) || !Shooter->GetWorld() || !Input.ShotId.IsValid()
		|| Input.MuzzleTransform.ContainsNaN() || !Input.MuzzleTransform.GetRotation().IsNormalized()
		|| Input.AimPoint.ContainsNaN()
		|| !FMath::IsFinite(Input.Speed) || Input.Speed <= 0.0
		|| !FMath::IsFinite(Input.GravityZ) || !FMath::IsFinite(Input.AimServerTime)) return false;
	const FVector Direction = (Input.AimPoint - Input.MuzzleTransform.GetLocation()).GetSafeNormal();
	if (Direction.IsNearlyZero()) return false; // Resolver must supply a distinct forward point.
	FProjectileShotSnapshot Shot;
	Shot.Input = Input;
	Shot.Input.AimDirection = Direction; // Direction of the shot relative to the ship, before inheritance.
	Shot.Input.Profile.VelocityPolicy = EProjectileVelocityPolicy::PhysicalInheritance;
	AShip* Ship = FindSupportedShip(Shooter);
	if (Ship && Surface.ImpactPoint.Equals(Input.AimPoint) && IsDeckTarget(Shooter, Surface))
	{
		Shot.Input.Profile.VelocityPolicy = EProjectileVelocityPolicy::DeckLine;
		Shot.FlightFrame = Ship;
		Shot.CarrierName = Ship->GetFName();
		const FTransform& Frame = Ship->GetActorTransform();
		Shot.LocalOrigin = Frame.InverseTransformPositionNoScale(Input.MuzzleTransform.GetLocation());
		Shot.LocalDirection = Frame.InverseTransformVectorNoScale(Direction);
	}
	else if (Ship)
	{
		// Sample the actual Chaos body at the socket, including angular motion. Do not add walking velocity.
		if (!Ship->TryGetMovementFrameVelocityAtPoint(Input.MuzzleTransform.GetLocation(), Shot.InheritedVelocity))
		{
			return false;
		}
		Shot.bHasMotionSample = true;
		Shot.CarrierName = Ship->GetFName();
	}
	// Deck shots use the unmodified release vector for facing and obstruction preview.
	Shot.WorldVelocity = Direction * Input.Speed + Shot.InheritedVelocity;
	if (Shot.WorldVelocity.ContainsNaN()) return false;
	// Opposite ship and release velocities can cancel exactly; gravity still acts on that arrow.
	const FVector Facing = Shot.WorldVelocity.IsNearlyZero() ? Direction : Shot.WorldVelocity;
	Shot.SpawnTransform = FTransform(Facing.Rotation(), Input.MuzzleTransform.GetLocation());
	Shot.CommitServerTime = ProjectileShotPreparation::GetServerTime(Shooter->GetWorld());
	Shot.CommitFrame = GFrameCounter;
	OutShot = Shot;
	return true;
}
