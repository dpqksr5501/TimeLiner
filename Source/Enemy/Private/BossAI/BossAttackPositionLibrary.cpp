#include "BossAI/BossAttackPositionLibrary.h"

#include "BossAI/ShipBossEnemy.h"
#include "DeckAI/DeckWalkAreaComponent.h"
#include "DeckAI/DeckCombatTargetResolverComponent.h"
#include "ShipAI/EnemyShip.h"
#include "Weapon/BaseWeapon.h"
#include "Weapon/BaseWeaponComponent.h"

bool UBossAttackPositionLibrary::CanMeleeAttackFromCurrentPosition(const AShipBossEnemy* Boss, AActor* Target, float AttackRangeInset)
{
	if (!Boss || !Boss->CanEngageActor(Target) || Boss->IsBossHidden()) return false;
	const AEnemyShip* Ship = Boss->GetHostShip();
	const UDeckWalkAreaComponent* Area = Ship ? Ship->GetDeckWalkAreaComponent() : nullptr;
	FDeckWalkLocation Self;
	FDeckTargetAnchor Other;
	if (!Area || !Area->ResolveActorOnDeck(*Boss, Self)
		|| !UDeckCombatTargetResolverComponent::ResolveFor(Boss, Target, Other) || !Other.HasCurrentEvidence()
		|| Self.SurfaceId != Other.SurfaceId) return false;
	return HasMeleeReachAndSight(*Boss, *Target, Boss->GetActorLocation(), AttackRangeInset);
}

bool UBossAttackPositionLibrary::HasMeleeReachAndSight(const AShipBossEnemy& Boss, const AActor& Target,
	const FVector& From, float AttackRangeInset)
{
	const UBaseWeaponComponent* Weapon = Boss.GetWeaponComponent();
	const float Range = Weapon ? FMath::Max(0.f, Weapon->GetCurrentAttackRange() - FMath::Max(0.f, AttackRangeInset)) : 0.f;
	if (!Weapon || !Weapon->IsWeaponEquipped() || !IsValid(Weapon->GetCurrentWeapon()) || Range <= 0.f
		|| FVector::DistSquared(From, Target.GetActorLocation()) > FMath::Square(Range)) return false;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(BossVanishAttackLOS), true, &Boss);
	Params.AddIgnoredActor(Weapon->GetCurrentWeapon());
	FHitResult Hit;
	return Boss.GetWorld() && (!Boss.GetWorld()->LineTraceSingleByChannel(
		Hit, From, Target.GetActorLocation(), ECC_Visibility, Params) || Hit.GetActor() == &Target);
}
