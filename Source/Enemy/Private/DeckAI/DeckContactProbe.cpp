#include "DeckAI/DeckContactProbe.h"

#if UE_BUILD_DEVELOPMENT || WITH_EDITOR
#include "AbilitySystemComponent.h"
#include "AbilitySystemInterface.h"
#include "BaseGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "DeckAI/DeckEnemyCombatComponent.h"
#include "DeckAI/DeckWalkAreaComponent.h"
#include "DeckAI/DeckWalkRouteComponent.h"
#include "DeckAI/DeckWaypointMovementInterface.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MoverComponent.h"
#include "ShipAI/EnemyShip.h"

bool SWDeckContact::Enabled()
{
	static const bool bEnabled = FParse::Param(FCommandLine::Get(), TEXT("SWDeckContactProbe"));
	return bEnabled;
}

void SWDeckContact::Sample(AActor* Actor, const TCHAR* Event, const FHitResult* Hit, const FVector& Delta, int32 Result)
{
	if (!Enabled() || !IsValid(Actor) || !Actor->HasAuthority()) return;
	ACharacter* Enemy = Cast<ACharacter>(Actor);
	const IDeckWaypointMovementInterface* Walker = Cast<IDeckWaypointMovementInterface>(Actor);
	AEnemyShip* Ship = Walker ? Walker->GetDeckHostShip() : nullptr;
	UDeckWalkAreaComponent* Area = IsValid(Ship) ? Ship->GetDeckWalkAreaComponent() : nullptr;
	UWorld* World = Actor->GetWorld();
	if (!World || !Area || !Area->IsReady() || !Enemy || !Enemy->GetCapsuleComponent()) return;
	UCharacterMovementComponent* Movement = Enemy->GetCharacterMovement();
	const UDeckWalkRouteComponent* Route = Enemy->FindComponentByClass<UDeckWalkRouteComponent>();
	if (!Movement || !Route) return;

	const FVector E = Enemy->GetCapsuleComponent()->GetComponentLocation();
	for (auto It = World->GetPlayerControllerIterator(); It; ++It)
	{
		ACharacter* Player = It->IsValid() ? It->Get()->GetCharacter() : nullptr;
		if (!IsValid(Player) || !Player->GetCapsuleComponent()) continue;
		const FVector P = Player->GetCapsuleComponent()->GetComponentLocation();
		if (FVector::DistSquared(P, E) > FMath::Square(500.0)) continue;

		const UMoverComponent* Mover = Player->FindComponentByClass<UMoverComponent>();
		const UPrimitiveComponent* PlayerBase = Mover ? Mover->GetMovementBase()
			: Cast<UPrimitiveComponent>(Player->GetMovementBaseObject());
		const UPrimitiveComponent* EnemyBase = Cast<UPrimitiveComponent>(Enemy->GetMovementBaseObject());
		FName PlayerSurface, EnemySurface;
		// Keep transient base loss visible when the deck still resolves the player's feet.
		if (!Area->GetActorSurface(Player, PlayerSurface) && !PlayerBase) continue;
		if (PlayerBase && (!PlayerBase->GetOwner() || (PlayerBase->GetOwner() != Ship && !PlayerBase->GetOwner()->IsAttachedTo(Ship)))) continue;
		Area->GetActorSurface(Enemy, EnemySurface);
		const FVector LocalE = Area->ToLocal(E), LocalP = Area->ToLocal(P);
		const double Gap = (LocalP - LocalE).Size2D() - Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius()
			- Player->GetCapsuleComponent()->GetScaledCapsuleRadius();
		const UDeckEnemyCombatComponent* Combat = Enemy->FindComponentByClass<UDeckEnemyCombatComponent>();
		const IAbilitySystemInterface* AbilityOwner = Cast<IAbilitySystemInterface>(Enemy);
		const UAbilitySystemComponent* ASC = AbilityOwner ? AbilityOwner->GetAbilitySystemComponent() : nullptr;
		UE_LOG(LogTemp, Log, TEXT("[SWDeckContact] Event=%s Frame=%llu Time=%.6f World=%s Enemy=%s Role=%d Player=%s PlayerRole=%d Ship=%s ")
			TEXT("Generation=%u Goal=%d Pending=%d Ordinary=%d Result=%d Delta=%s ")
			TEXT("EnemyBase=%s PlayerBase=%s EnemySurface=%s PlayerSurface=%s EnemyWorld=%s PlayerWorld=%s EnemyLocal=%s PlayerLocal=%s Gap=%.4f ")
			TEXT("EnemyVelocity=%s PlayerVelocity=%s Input=%s LastInput=%s Mode=%d PlayerMode=%s Commit=%d RootMotion=%d Sources=%d Knockback=%d Damaged=%d ")
			TEXT("HitActor=%s HitComponent=%s Normal=%s StartPenetrating=%d Depth=%.5f"),
			Event, GFrameCounter, World->GetTimeSeconds(), *World->GetName(), *Enemy->GetName(), int32(Enemy->GetLocalRole()),
			*Player->GetName(), int32(Player->GetLocalRole()), *Ship->GetName(),
			Route->GetRouteGeneration(), Route->HasGoal() ? Route->GetGoal().NodeIndex : INDEX_NONE,
			Route->HasPendingMovementBlock(), Route->IsOrdinaryWalking(), Result, *Delta.ToString(),
			*GetPathNameSafe(EnemyBase), *GetPathNameSafe(PlayerBase), *EnemySurface.ToString(), *PlayerSurface.ToString(),
			*E.ToString(), *P.ToString(), *LocalE.ToString(), *LocalP.ToString(), Gap,
			*Movement->Velocity.ToString(), *Player->GetVelocity().ToString(), *Enemy->GetPendingMovementInputVector().ToString(),
			*Enemy->GetLastMovementInputVector().ToString(), int32(Movement->MovementMode),
			Mover ? *Mover->GetMovementModeName().ToString() : TEXT("NoMover"), Combat && Combat->HasCommittedAttack(),
			Movement->HasAnimRootMotion(), Movement->HasRootMotionSources(), ASC && ASC->HasMatchingGameplayTag(State_Status_Knockback),
			ASC && ASC->HasMatchingGameplayTag(State_Damaged), *GetNameSafe(Hit ? Hit->GetActor() : nullptr),
			*GetNameSafe(Hit ? Hit->GetComponent() : nullptr), Hit ? *Hit->Normal.ToString() : TEXT("None"),
			Hit && Hit->bStartPenetrating, Hit ? Hit->PenetrationDepth : 0.f);
	}
}
#endif
