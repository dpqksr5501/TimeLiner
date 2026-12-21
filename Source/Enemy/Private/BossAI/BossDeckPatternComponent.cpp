#include "BossAI/BossDeckPatternComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BaseGameplayTags.h"
#include "BossAI/ShipBossEnemy.h"
#include "BossAI/GunnerBossEnemy.h"
#include "BossAI/BossGunCombatComponent.h"
#include "CollisionChannels.h"
#include "Components/BaseHealthComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/CombatHitResolverComponent.h"
#include "Components/LineBatchComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeckAI/DeckRangedEnemy.h"
#include "DeckAI/DeckWalkAreaComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Weapon/BaseWeapon.h"
#include "Weapon/BaseWeaponComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerController.h"
#include "GASCombatLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "ShipAI/EnemyShip.h"

namespace
{
	constexpr float SignalHeight = 78.f;
	constexpr float CounterHalfAngle = 52.f;
	constexpr float RingInner = 130.f;
	constexpr float RingOuter = 280.f;
	constexpr float WakeRadius = 145.f;
	constexpr float ReleaseDuration = 0.23f;

	bool IsGroundAttack(EBossDeckPattern Pattern)
	{
		return Pattern == EBossDeckPattern::SamuraiCounter || Pattern == EBossDeckPattern::SamuraiRing
			|| Pattern == EBossDeckPattern::RogueWake || Pattern == EBossDeckPattern::GunnerSignal;
	}

	bool TracePatternLine(const ABaseEnemy& Source, const AActor* Target, FVector Start, FVector End, FHitResult& OutHit)
	{
		FCollisionQueryParams Params(SCENE_QUERY_STAT(BossPatternCover), true, &Source);
		if (Target) Params.AddIgnoredActor(Target);
		TArray<AActor*> Attached;
		Source.GetAttachedActors(Attached, true, true);
		Params.AddIgnoredActors(Attached);
		return Source.GetWorld()->LineTraceSingleByChannel(OutHit, Start, End, ECC_WeaponAim, Params);
	}

	bool ClearPatternLine(const ABaseEnemy& Source, const AActor& Target, FVector Start, FVector End)
	{
		FHitResult Hit;
		return !TracePatternLine(Source, &Target, Start, End, Hit);
	}
}

bool FBossDeckPatternCue::IsCurrentSignaller(const ADeckEnemy* Crew) const
{
	return Pattern == EBossDeckPattern::GunnerSignal && IsValid(Crew) && Crew == SignalSource
		&& Crew->GetPoolActivationGeneration() == SignalGeneration && Crew->IsPoolActive()
		&& !Crew->GetHealthComponent()->IsDead();
}

bool FBossDeckPatternCue::Contains(const FVector& LocalPosition) const
{
	const FVector Delta = LocalPosition - LocalOrigin;
	if (Pattern == EBossDeckPattern::GunnerSignal)
	{
		const double Along = Delta.X * LocalDirection.X + Delta.Y * LocalDirection.Y;
		const double Lateral = Delta.Y * LocalDirection.X - Delta.X * LocalDirection.Y;
		return Along > 0. && Along <= OuterRadius && FMath::Abs(Lateral) <= InnerRadius;
	}
	const double Distance = Delta.Size2D();
	if (Distance < InnerRadius || Distance > OuterRadius) return false;
	if (Pattern == EBossDeckPattern::SamuraiCounter)
		return FVector::DotProduct(Delta.GetSafeNormal2D(), LocalDirection)
			>= FMath::Cos(FMath::DegreesToRadians(CounterHalfAngle));
	return Pattern == EBossDeckPattern::SamuraiRing || Pattern == EBossDeckPattern::RogueWake;
}

UBossDeckPatternComponent::UBossDeckPatternComponent()
{
	SetIsReplicatedByDefault(true);
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
}

AShipBossEnemy* UBossDeckPatternComponent::Boss() const { return Cast<AShipBossEnemy>(GetOwner()); }

const FBossDeckPatternSettings& UBossDeckPatternComponent::GetSettings() const
{
	static const FBossDeckPatternSettings Disabled;
	return Boss() ? Boss()->DeckPatterns : Disabled;
}

UDeckWalkAreaComponent* UBossDeckPatternComponent::Area() const
{
	const AShipBossEnemy* OwnerBoss = Boss();
	const AEnemyShip* Ship = OwnerBoss ? OwnerBoss->GetHostShip() : nullptr;
	return IsValid(Ship) ? Ship->GetDeckWalkAreaComponent() : nullptr;
}

float UBossDeckPatternComponent::ServerTime() const
{
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	return GameState ? GameState->GetServerWorldTimeSeconds() : (World ? World->GetTimeSeconds() : 0.f);
}

bool UBossDeckPatternComponent::ResolveFloor(const ACharacter& Character, FDeckWalkLocation& Out, FName Surface) const
{
	const UDeckWalkAreaComponent* Deck = Area();
	return Deck && Deck->ResolveActorDeckSupport(Character, Surface, 48.f, Out);
}

EBossDeckPattern UBossDeckPatternComponent::ChooseSamurai(FDeckWalkLocation& OutFloor) const
{
	const auto& Settings = GetSettings();
	if ((!Settings.bSamuraiGuard && !Settings.bSamuraiRing) || ServerTime() < NextSamurai) return EBossDeckPattern::None;
	const AShipBossEnemy* OwnerBoss = Boss();
	ACharacter* Target = Cast<ACharacter>(OwnerBoss ? OwnerBoss->GetBossCombatTarget() : nullptr);
	FDeckWalkLocation TargetFloor;
	if (!OwnerBoss || !IsValid(Target) || !OwnerBoss->CanEngageActor(Target)
		|| !ResolveFloor(*OwnerBoss, OutFloor) || !ResolveFloor(*Target, TargetFloor, OutFloor.SurfaceId)
		|| FVector::DistSquared2D(OutFloor.LocalFloor, TargetFloor.LocalFloor) > FMath::Square(285.f))
		return EBossDeckPattern::None;

	if (Settings.bSamuraiRing && (!Settings.bSamuraiGuard || LastSamurai == EBossDeckPattern::SamuraiGuard))
	{
		if (HasEscape(*OwnerBoss, OutFloor, MakeSamuraiCue(EBossDeckPattern::SamuraiRing, OutFloor), 1.15f))
			return EBossDeckPattern::SamuraiRing;
		return Settings.bSamuraiGuard ? EBossDeckPattern::SamuraiGuard : EBossDeckPattern::None;
	}
	return EBossDeckPattern::SamuraiGuard;
}

FBossDeckPatternCue UBossDeckPatternComponent::MakeSamuraiCue(EBossDeckPattern Pattern, const FDeckWalkLocation& Floor)
{
	FBossDeckPatternCue Result;
	Result.Pattern = Pattern;
	Result.LocalOrigin = Floor.LocalFloor;
	Result.InnerRadius = Pattern == EBossDeckPattern::SamuraiRing ? RingInner : 0.f;
	Result.OuterRadius = Pattern == EBossDeckPattern::SamuraiRing ? RingOuter : 245.f;
	return Result;
}

void UBossDeckPatternComponent::ConsumeSamurai(EBossDeckPattern Pattern)
{
	LastSamurai = Pattern;
	NextSamurai = ServerTime() + 11.f;
}

EBossDeckPattern UBossDeckPatternComponent::ChooseRogue(const FDeckWalkLocation& Departure,
	const FDeckWalkLocation& Destination, AActor* Target, FBossDeckPatternCue& OutCue) const
{
	const auto& Settings = GetSettings();
	UDeckWalkAreaComponent* Deck = Area();
	const ACharacter* Player = Cast<ACharacter>(Target);
	FDeckWalkLocation TargetFloor;
	if ((!Settings.bRogueFeint && !Settings.bRogueWake) || !Deck || !Player || !Deck->IsLocationValid(Destination)
		|| Departure.SurfaceId != Destination.SurfaceId || !ResolveFloor(*Player, TargetFloor, Departure.SurfaceId))
		return EBossDeckPattern::None;

	const auto TryFeint = [&]()
	{
		const FVector Offset = (Destination.LocalFloor - TargetFloor.LocalFloor).GetSafeNormal2D() * 160.f;
		if (Offset.IsNearlyZero()) return false;
		const FVector Side(-Offset.Y, Offset.X, 0.);
		const FVector Height(0., 0., 92.);
		const FVector Eyes = Deck->ToWorld(TargetFloor.LocalFloor + Height);
		for (const float Sign : { 1.f, -1.f })
		{
			FDeckWalkLocation Feint;
			if (!Deck->ResolvePreciseLocalFloor(TargetFloor.LocalFloor + Side * Sign, Departure.SurfaceId, Feint)) continue;
			const FVector WorldFeint = Deck->ToWorld(Feint.LocalFloor + Height);
			FHitResult Obstacle;
			if (Deck->TraceDeckObstacle(Eyes, WorldFeint, Obstacle)
				|| !ClearPatternLine(*Boss(), *Player, Eyes, WorldFeint)) continue;
			OutCue = {};
			OutCue.Pattern = EBossDeckPattern::RogueFeint;
			OutCue.LocalOrigin = Feint.LocalFloor;
			OutCue.LocalDirection = (TargetFloor.LocalFloor - Feint.LocalFloor).GetSafeNormal2D();
			return true;
		}
		return false;
	};
	const bool bPreferFeint = LastRogue == EBossDeckPattern::RogueWake;
	if (Settings.bRogueFeint && bPreferFeint && TryFeint()) return OutCue.Pattern;
	if (Settings.bRogueWake)
	{
		OutCue.Pattern = EBossDeckPattern::RogueWake;
		OutCue.LocalOrigin = Departure.LocalFloor;
		OutCue.OuterRadius = WakeRadius;
		if (HasEscape(*Boss(), Departure, OutCue, 0.85f)) return OutCue.Pattern;
	}
	if (Settings.bRogueFeint && !bPreferFeint && TryFeint()) return OutCue.Pattern;
	return EBossDeckPattern::None;
}

void UBossDeckPatternComponent::ConsumeRogue(EBossDeckPattern Pattern) { LastRogue = Pattern; }

bool UBossDeckPatternComponent::BuildSignal(ADeckEnemy*& OutSource, FDeckWalkLocation& OutFloor, FBossDeckPatternCue& OutCue) const
{
	OutSource = nullptr;
	if (!GetSettings().bGunnerSignal || ServerTime() < NextSignal || NeedsReload()) return false;
	// A BT decision can arrive just before the gap expires. Do not spend a paired
	// command on a solo arrow merely because the boss is still recovering.
	if (const auto* Gunner = Cast<AGunnerBossEnemy>(Boss()); Gunner && Gunner->GunCombat
		&& Gunner->GunCombat->WantsVolley() && Gunner->GunCombat->InPostAttackGap()) return false;
	const AShipBossEnemy* OwnerBoss = Boss();
	const ACharacter* Target = Cast<ACharacter>(OwnerBoss ? OwnerBoss->GetBossCombatTarget() : nullptr);
	FDeckWalkLocation TargetFloor;
	if (!Target || !ResolveFloor(*Target, TargetFloor)) return false;
	const UDeckWalkAreaComponent* Deck = Area();
	for (const TWeakObjectPtr<ADeckEnemy>& Enemy : OwnerBoss->GetPatternSummons())
	{
		ADeckEnemy* Crew = Enemy.Get();
		if (!Crew || !Crew->IsPoolActive() || Crew->GetHealthComponent()->IsDead()
			|| Crew->GetDeckCombatRole() != EDeckEnemyCombatRole::Ranged || Crew->GetDeckHostShip() != OwnerBoss->GetHostShip()
			|| !ResolveFloor(*Crew, OutFloor, TargetFloor.SurfaceId)) continue;
		const auto* ASC = Crew->GetAbilitySystemComponent();
		if (!ASC || ASC->HasMatchingGameplayTag(State_Attacking) || ASC->HasMatchingGameplayTag(State_Boss_Busy)
			|| ASC->HasMatchingGameplayTag(State_Status_Stun) || ASC->HasMatchingGameplayTag(State_Status_Knockback)) continue;
		const FVector Delta = TargetFloor.LocalFloor - OutFloor.LocalFloor;
		const double Distance = Delta.Size2D();
		if (Distance < 235. || Distance > 1200.) continue;
		const FVector Height(0., 0., SignalHeight);
		if (!ClearPatternLine(*Crew, *Target, Deck->ToWorld(OutFloor.LocalFloor + Height),
			Deck->ToWorld(TargetFloor.LocalFloor + Height))) continue;
		OutCue.Pattern = EBossDeckPattern::GunnerSignal;
		OutCue.LocalOrigin = OutFloor.LocalFloor;
		OutCue.LocalDirection = Delta.GetSafeNormal2D();
		OutCue.InnerRadius = 26.f;
		OutCue.OuterRadius = FMath::Min(Distance + 125., 1250.);
		if (!HasEscape(*Crew, OutFloor, OutCue, 1.1f)) continue;
		OutCue.SignalSource = Crew;
		OutCue.SignalGeneration = Crew->GetPoolActivationGeneration();
		OutSource = Crew;
		return true;
	}
	return false;
}

bool FBossDeckPatternSettings::IsCommandPhase(float Health, float Maximum) const
{
	return bGunnerSignal && FMath::IsFinite(Health) && Health > 0.f && FMath::IsFinite(Maximum)
		&& Maximum > 0.f && FMath::IsFinite(CommandPhaseHealth) && CommandPhaseHealth > 0.f
		&& Health <= Maximum * FMath::Min(CommandPhaseHealth, 1.f);
}

int32 FBossDeckPatternSettings::ReloadInterval(bool bCommand) const
{
	const int32 Opening = FMath::Clamp(ShotsBeforeReload, 0, 12);
	return bCommand && Opening > 1 ? Opening - 1 : Opening;
}

bool UBossDeckPatternComponent::IsCommandPhase() const
{
	const auto* Health = Boss() ? Boss()->GetHealthComponent() : nullptr;
	return Health && GetSettings().IsCommandPhase(Health->GetHealth(), Health->GetMaxHealth());
}

void UBossDeckPatternComponent::ConsumeSignal()
{
	const auto& Settings = GetSettings();
	const float Interval = IsCommandPhase() ? Settings.CommandSignalInterval : Settings.SignalInterval;
	NextSignal = ServerTime() + (FMath::IsFinite(Interval) ? FMath::Max(1.f, Interval) : 14.f);
}

void UBossDeckPatternComponent::CountSingleShot()
{
	const int32 Target = FMath::Clamp(GetSettings().ShotsBeforeReload, 0, 12);
	if (Target > 0) SingleShots = FMath::Min(Target, SingleShots + 1);
}

bool UBossDeckPatternComponent::NeedsReload() const
{
	const int32 Target = GetSettings().ReloadInterval(IsCommandPhase());
	return Target > 0 && SingleShots >= Target;
}

void UBossDeckPatternComponent::FinishReload()
{
	SingleShots = 0;
	RepositionUntil = IsCommandPhase() ? ServerTime() + 2.f : 0.f;
}

bool UBossDeckPatternComponent::TakeRepositionRequest()
{
	const bool bReady = ServerTime() < RepositionUntil && IsCommandPhase();
	RepositionUntil = 0.f;
	return bReady;
}

void UBossDeckPatternComponent::ResetGunnerCycle()
{
	SingleShots = 0;
	RepositionUntil = NextSignal = 0.f;
}

bool UBossDeckPatternComponent::HasEscape(const ABaseEnemy& Source, const FDeckWalkLocation& Floor,
	const FBossDeckPatternCue& InCue, float WarningSeconds, const FBossDeckPatternCue* SecondLane) const
{
	const UDeckWalkAreaComponent* Deck = Area();
	if (!Deck || !Deck->IsLocationValid(Floor)) return false;
	const auto Threatened = [&](const FVector& Point)
	{
		return InCue.Contains(Point) || (SecondLane && SecondLane->Contains(Point));
	};
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ACharacter* Player = Cast<ACharacter>(It->Get() ? It->Get()->GetPawn() : nullptr);
		FDeckWalkLocation Feet;
		if (!Player || !Source.CanEngageActor(Player) || !ResolveFloor(*Player, Feet, Floor.SurfaceId)
			|| !Threatened(Feet.LocalFloor)) continue;

		bool bCanEscape = false;
		const float Speed = FMath::Clamp(Player->GetCharacterMovement()->MaxWalkSpeed, 0.f, 300.f);
		const float Reach = Speed * FMath::Max(0.f, WarningSeconds - 0.32f);
		for (const float Fraction : { 0.55f, 0.95f })
		{
			for (int32 Direction = 0; Direction < 8 && !bCanEscape; ++Direction)
			{
				const double Angle = Direction * UE_PI / 4.;
				const FVector Offset(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
				FDeckWalkLocation Exit;
				if (Threatened(Feet.LocalFloor + Offset * Reach * Fraction)
					|| !Deck->ResolvePreciseLocalFloor(Feet.LocalFloor + Offset * Reach * Fraction, Feet.SurfaceId, Exit)
					|| !Deck->IsSupportedSegment(Feet, Exit)) continue;
				const FVector WorldDelta = Deck->ToWorld(Exit.LocalFloor) - Deck->ToWorld(Feet.LocalFloor);
				FHitResult Block;
				bCanEscape = !Deck->TraceMovementSegment(*Player, Player->GetActorLocation(),
					Player->GetActorLocation() + WorldDelta, Block);
			}
			if (bCanEscape) break;
		}
		if (!bCanEscape) return false;
	}
	return true;
}

void UBossDeckPatternComponent::ApplyPatternHit(ABaseEnemy& Source, const FDeckWalkLocation& Floor,
	const FBossDeckPatternCue& InCue, float Coefficient)
{
	const UDeckWalkAreaComponent* Deck = Area();
	if (!Source.HasAuthority() || !Deck || !Deck->IsLocationValid(Floor) || !IsGroundAttack(InCue.Pattern)) return;
	FStrengthDamageRequest Request;
	Request.SourceASC = Source.GetAbilitySystemComponent();
	Request.InstigatorActor = &Source;
	Request.EffectCauser = &Source;
	Request.AttackCoefficient = Coefficient;
	const auto Spec = UGASCombatLibrary::MakeStrengthDamageEffectSpec(Request);
	auto* Resolver = UCombatHitResolverComponent::GetOrCreate(&Source);
	if (!Resolver || !Resolver->OpenWindow(Spec)) return;
	const FVector Height(0., 0., InCue.Pattern == EBossDeckPattern::GunnerSignal ? SignalHeight : 45.);
	const FVector Origin = Deck->ToWorld(InCue.LocalOrigin + Height);
	ACharacter* FirstInLane = nullptr;
	FVector FirstImpact = FVector::ZeroVector;
	double FirstDistance = TNumericLimits<double>::Max();
	const auto ResolveHit = [&](ACharacter& Player, const FVector& Impact)
	{
		FHitResult Hit(&Player, Player.GetCapsuleComponent(), Impact, (Origin - Impact).GetSafeNormal());
		Hit.TraceStart = Origin;
		Hit.TraceEnd = Impact;
		Resolver->ResolveHit(UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(&Player), Hit, true, false, false);
	};
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		ACharacter* Player = Cast<ACharacter>(It->Get() ? It->Get()->GetPawn() : nullptr);
		FDeckWalkLocation Feet;
		if (!Player || !Source.CanEngageActor(Player) || !ResolveFloor(*Player, Feet, Floor.SurfaceId)
			|| !InCue.Contains(Feet.LocalFloor)) continue;
		const FVector End = Deck->ToWorld(Feet.LocalFloor + Height);
		FHitResult DeckHit;
		if (Deck->TraceDeckObstacle(Origin, End, DeckHit) || !ClearPatternLine(Source, *Player, Origin, End)) continue;
		if (InCue.Pattern != EBossDeckPattern::GunnerSignal) ResolveHit(*Player, End);
		else
		{
			const double Distance = FVector::DotProduct(Feet.LocalFloor - InCue.LocalOrigin, InCue.LocalDirection);
			if (Distance >= FirstDistance) continue;
			FirstInLane = Player;
			FirstImpact = End;
			FirstDistance = Distance;
		}
	}
	if (IsValid(FirstInLane)) ResolveHit(*FirstInLane, FirstImpact);
	Resolver->CloseWindow();

	FVector LocalEnd = InCue.LocalOrigin;
	if (InCue.Pattern == EBossDeckPattern::GunnerSignal)
	{
		if (IsValid(FirstInLane)) LocalEnd = Deck->ToLocal(FirstImpact);
		else
		{
			LocalEnd += Height + InCue.LocalDirection * InCue.OuterRadius;
			const FVector End = Deck->ToWorld(LocalEnd);
			FHitResult ShotBlock, DeckBlock;
			if (TracePatternLine(Source, nullptr, Origin, End, ShotBlock))
				LocalEnd = Deck->ToLocal(ShotBlock.ImpactPoint);
			if (Deck->TraceDeckObstacle(Origin, End, DeckBlock) && (!ShotBlock.bBlockingHit || DeckBlock.Time < ShotBlock.Time))
				LocalEnd = Deck->ToLocal(DeckBlock.ImpactPoint);
		}
	}
	if (const auto* OwnerBoss = Boss(); IsValid(OwnerBoss) && !OwnerBoss->IsActorBeingDestroyed())
		MulticastRelease(OwnerBoss->GetHostShip(), InCue, LocalEnd, ServerTime());
}

void UBossDeckPatternComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBossDeckPatternComponent, Cue);
}

void UBossDeckPatternComponent::Show(const FBossDeckPatternCue& InCue, float Duration)
{
	if (!GetOwner()->HasAuthority()) return;
	Cue = InCue;
	Cue.StartTime = ServerTime();
	Cue.EndTime = Cue.StartTime + Duration;
	GetOwner()->ForceNetUpdate();
	if (GetNetMode() != NM_DedicatedServer) OnRep_Cue();
}

void UBossDeckPatternComponent::Clear()
{
	if (Cue.Pattern != EBossDeckPattern::None) Show({}, 0.f);
}

void UBossDeckPatternComponent::OnRep_Cue()
{
	if (Cue.Pattern != EBossDeckPattern::GunnerSignal || SignalCueTime != Cue.StartTime) StopSignalPose();
	if (Cue.Pattern != EBossDeckPattern::RogueFeint) ClearAfterimage();
	const bool bActive = Cue.Pattern != EBossDeckPattern::None || ServerTime() < Release.EndTime;
	if (!bActive) HideWarning();
	SetComponentTickEnabled(bActive);
}

void UBossDeckPatternComponent::NotifySummon(const ADeckEnemy& Crew)
{
	const auto* Deck = Area();
	if (!Deck || !GetSettings().SummonMaterial || !Boss() || !Boss()->HasAuthority()) return;
	const FVector Feet = Crew.GetActorLocation() - Crew.GetActorUpVector() * Crew.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	FDeckWalkLocation Support;
	const FVector Floor = ResolveFloor(Crew, Support) ? Support.LocalFloor : Deck->ToLocal(Feet);
	if (auto* Commander = Cast<AGunnerBossEnemy>(Boss())) Commander->GunCombat->PlayPreparation(EGunnerPreparation::Command);
	MulticastSummon(Boss()->GetHostShip(), Floor, ServerTime());
}

void UBossDeckPatternComponent::MulticastSummon_Implementation(AEnemyShip* Ship, FVector_NetQuantize LocalFloor, float AtTime)
{
	const auto& Settings = GetSettings();
	auto* Frame = IsValid(Ship) ? Ship->GetShipDeckMesh() : nullptr;
	constexpr float Duration = 0.84f;
	const float Age = FMath::Max(0.f, ServerTime() - AtTime);
	if (!Frame || !Settings.SummonMaterial || !Settings.WarningPlane || Age >= Duration
		|| GetNetMode() == NM_DedicatedServer) return;

	// Independent of the boss warning slot. Simultaneous arrivals must not cancel a live pattern.
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const bool bUpright = Index != 0;
		auto* Plane = NewObject<UStaticMeshComponent>(Ship);
		Plane->SetupAttachment(Frame);
		Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Plane->SetGenerateOverlapEvents(false);
		Plane->SetCanEverAffectNavigation(false);
		Plane->SetCastShadow(false);
		Plane->SetStaticMesh(Settings.WarningPlane);
		const FRotator Rotation = bUpright ? FRotator(0., 45. + 90. * Index, 90.) : FRotator::ZeroRotator;
		Plane->SetRelativeTransform(FTransform(Rotation, LocalFloor + FVector(0., 0., bUpright ? 106. : 5.),
			FVector(2.1, 2.1, 1.)));
		auto* Arrival = UMaterialInstanceDynamic::Create(Settings.SummonMaterial, Plane);
		Arrival->SetScalarParameterValue(TEXT("Born"), GetWorld()->GetTimeSeconds() - Age);
		Arrival->SetScalarParameterValue(TEXT("Lifetime"), Duration);
		Arrival->SetScalarParameterValue(TEXT("Vertical"), float(Index));
		Plane->SetMaterial(0, Arrival);
		Plane->RegisterComponent();
		FTimerHandle Cleanup;
		GetWorld()->GetTimerManager().SetTimer(Cleanup, FTimerDelegate::CreateWeakLambda(Plane, [Plane]()
		{
			Plane->DestroyComponent();
		}), Duration - Age, false);
	}
}

void UBossDeckPatternComponent::MulticastRelease_Implementation(AEnemyShip* Ship, const FBossDeckPatternCue& Shape,
	FVector_NetQuantize LocalEnd, float AtTime)
{
	if (GetNetMode() == NM_DedicatedServer || !IsValid(Ship) || !IsValid(Boss()) || Boss()->GetHostShip() != Ship
		|| ServerTime() >= AtTime + ReleaseDuration) return;
	Release = Shape;
	Release.StartTime = AtTime;
	Release.EndTime = AtTime + ReleaseDuration;
	ReleaseShip = Ship;
	ReleaseEnd = LocalEnd;
	// Use this peer's animated socket only for the trail. The server endpoint
	// and the obstruction test stay independent of mesh LOD and pose ticking.
	ReleaseStart = Shape.LocalOrigin + FVector(0., 0., SignalHeight);
	ADeckEnemy* Crew = Shape.SignalSource.Get();
	FTransform Socket;
	if (Shape.IsCurrentSignaller(Crew) && Crew->GetDeckHostShip() == Ship && Area() && Crew->GetRangedAttackOrigin(Socket))
	{
		const FVector LocalSocket = Area()->ToLocal(Socket.GetLocation());
		const FVector Delta = LocalSocket - Shape.LocalOrigin;
		if (Delta.SizeSquared2D() < FMath::Square(150.) && Delta.Z > 50. && Delta.Z < 225.
			&& FVector::DotProduct(ReleaseEnd - LocalSocket, Shape.LocalDirection) > 0.)
			ReleaseStart = LocalSocket;
	}
	Release.SignalSource = nullptr;
	SetComponentTickEnabled(true);

	const auto& Settings = GetSettings();
	USoundBase* Sound = nullptr;
	switch (Shape.Pattern)
	{
	case EBossDeckPattern::RogueWake: Sound = Settings.RogueWakeSound; break;
	case EBossDeckPattern::SamuraiCounter: Sound = Settings.CounterSound; break;
	case EBossDeckPattern::SamuraiRing: Sound = Settings.RingSound; break;
	case EBossDeckPattern::GunnerSignal: Sound = Settings.SignalReleaseSound; break;
	default: break;
	}
	if (Sound)
		if (const auto* Deck = Area())
			UGameplayStatics::PlaySoundAtLocation(this, Sound, Deck->ToWorld(Shape.Pattern == EBossDeckPattern::GunnerSignal
				? ReleaseStart : Shape.LocalOrigin), 0.65f,
				1.f, 0.f, Settings.PatternAttenuation.Get());
}

void UBossDeckPatternComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	const float Now = ServerTime();
	const bool bHasBoss = IsValid(Boss()) && !Boss()->GetHealthComponent()->IsDead();
	const bool bHasCue = bHasBoss && Now < Cue.EndTime;
	const bool bHasRelease = bHasBoss && Now < Release.EndTime && ReleaseShip.Get() == Boss()->GetHostShip();
	if (!bHasCue && !bHasRelease)
	{
		HideWarning();
		StopSignalPose();
		ClearAfterimage();
		SetComponentTickEnabled(false);
		return;
	}
	if (!Area())
	{
		ClearAfterimage();
		HideWarning();
		StopSignalPose();
		return;
	}
	if (bHasRelease)
	{
		StopSignalPose();
		DrawCue(Release, FMath::Clamp((Now - Release.StartTime) / ReleaseDuration, 0.f, 1.f), true);
		return;
	}
	if (Cue.Pattern == EBossDeckPattern::RogueArrival && LastArrivalSound != Cue.StartTime)
	{
		LastArrivalSound = Cue.StartTime;
		if (USoundBase* Sound = GetSettings().RogueArrivalSound)
			UGameplayStatics::PlaySoundAtLocation(this, Sound, Area()->ToWorld(Cue.LocalOrigin), 0.72f,
				1.f, 0.f, GetSettings().PatternAttenuation.Get());
	}
	const float Progress = FMath::Clamp((Now - Cue.StartTime) / FMath::Max(0.01f, Cue.EndTime - Cue.StartTime), 0.f, 1.f);
	if (Cue.Pattern == EBossDeckPattern::RogueFeint) UpdateAfterimage(Progress);
	if (Cue.Pattern == EBossDeckPattern::GunnerSignal) UpdateSignalPose(Now);
	DrawCue(Cue, Progress, false);
}

void UBossDeckPatternComponent::UpdateSignalPose(float Now)
{
	ADeckEnemy* Crew = Cue.SignalSource.Get();
	if (!Cue.IsCurrentSignaller(Crew) || Crew->GetDeckHostShip() != Boss()->GetHostShip())
	{
		StopSignalPose();
		return;
	}
	auto* Anim = Crew->GetMesh() ? Crew->GetMesh()->GetAnimInstance() : nullptr;
	if (!Anim) return;
	// Fire clip reaches the release pose 0.32 s in. Late arrivals seek
	// straight to their part of the gesture, never replaying a missed draw.
	const float FireStart = Cue.EndTime - 0.32f;
	const bool bFire = Now >= FireStart;
	const auto& Settings = GetSettings();
	UAnimMontage* Pose = bFire ? Settings.SignalFireMontage.Get() : Settings.SignalDrawMontage.Get();
	if (!Pose || (PosingCrew == Crew && SignalPose == Pose)) return;
	// The paired attack has a longer windup. Keep the archer on its authored draw-to-release interval.
	const float DrawStart = FMath::Max(Cue.StartTime, Cue.EndTime - 1.1f);
	if (!bFire && Now < DrawStart) return;
	const float Offset = FMath::Max(0.f, Now - (bFire ? FireStart : DrawStart));
	const USkeletalMesh* Mesh = Crew->GetMesh()->GetSkeletalMeshAsset();
	if (Offset >= Pose->GetPlayLength() || !Mesh || Mesh->GetSkeleton() != Pose->GetSkeleton()) return;
	PosingCrew = Crew;
	SignalPose = Pose;
	SignalCueTime = Cue.StartTime;
	Anim->Montage_Play(Pose, 1.f, EMontagePlayReturnType::MontageLength, Offset, false);
}

void UBossDeckPatternComponent::StopSignalPose()
{
	if (ADeckEnemy* Crew = PosingCrew.Get(); Crew && Crew->GetMesh() && SignalPose.IsValid())
	{
		auto* Anim = Crew->GetMesh()->GetAnimInstance();
		if (Anim && Anim->Montage_IsActive(SignalPose.Get()))
			Anim->Montage_Stop(SignalPose == GetSettings().SignalFireMontage.Get() ? 0.26f : 0.12f, SignalPose.Get());
	}
	PosingCrew.Reset();
	SignalPose.Reset();
	SignalCueTime = -1.f;
}

void UBossDeckPatternComponent::UpdateSwordDraw(UMaterialInterface* Material, USoundBase* Sound, float LengthCm, float Flash, bool bCut)
{
	auto* OwnerBoss = Boss();
	auto* Weapons = IsValid(OwnerBoss) ? OwnerBoss->GetWeaponComponent().Get() : nullptr;
	auto* Weapon = Weapons && Weapons->IsWeaponEquipped() ? Weapons->GetCurrentWeapon() : nullptr;
	auto* Blade = IsValid(Weapon) ? Weapon->GetWeaponMesh() : nullptr;
	if (DrawWeapon.Get() != Blade) EndSwordDraw();
	if (!Blade || !Material || GetNetMode() == NM_DedicatedServer) return;
	if (!DrawingBlade)
	{
		BladeSlot = Blade->GetMaterialIndex(TEXT("silver"));
		if (BladeSlot == INDEX_NONE) return;
		DrawWeapon = Blade;
		OriginalBlade = Blade->GetMaterial(BladeSlot);
		DrawingBlade = Blade->CreateDynamicMaterialInstance(BladeSlot, Material);
		if (!DrawingBlade) { EndSwordDraw(); return; }
	}
	DrawingBlade->SetScalarParameterValue(TEXT("DrawLengthCm"), LengthCm);
	DrawingBlade->SetScalarParameterValue(TEXT("Flash"), Flash);
	if (bCut && !bDrawSoundPlayed && Sound)
	{
		bDrawSoundPlayed = true;
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Blade->GetComponentLocation(), 0.78f, 1.12f, 0.f,
			GetSettings().PatternAttenuation.Get());
	}
}

void UBossDeckPatternComponent::EndSwordDraw()
{
	if (auto* Blade = DrawWeapon.Get(); Blade && DrawingBlade && Blade->GetMaterial(BladeSlot) == DrawingBlade)
		Blade->SetMaterial(BladeSlot, OriginalBlade);
	DrawWeapon.Reset();
	DrawingBlade = nullptr;
	OriginalBlade = nullptr;
	BladeSlot = INDEX_NONE;
	bDrawSoundPlayed = false;
}

// Snapshot the visible mesh locally. The ship owns the reference frame, so the
// trail follows pitch and roll without simulating extra characters or hits.
void UBossDeckPatternComponent::MulticastSwordTrail_Implementation(AEnemyShip* Ship, float StartTime, float Duration)
{
	if (GetNetMode() == NM_DedicatedServer || !IsValid(Ship) || !GetSettings().SamuraiTrailMaterial
		|| !Boss() || Ship != Boss()->GetHostShip() || StartTime + Duration <= ServerTime()) return;
	ClearSwordTrail();
	TrailShip = Ship;
	TrailCutoff = StartTime + Duration;
	GetWorld()->GetTimerManager().SetTimer(TrailTimer, this, &ThisClass::TickSwordTrail, 1.f / 30.f, true);
	TickSwordTrail();
}

void UBossDeckPatternComponent::TickSwordTrail()
{
	constexpr float Lifetime = 0.16f;
	const float Now = ServerTime();
	AShipBossEnemy* OwnerBoss = Boss();
	AEnemyShip* Ship = TrailShip.Get();
	auto* Frame = Ship ? Ship->GetShipDeckMesh() : nullptr;
	auto* Source = IsValid(OwnerBoss) ? OwnerBoss->GetMesh() : nullptr;
	if (!IsValid(Frame) || !IsValid(Source) || !Source->GetSkeletalMeshAsset() || OwnerBoss->GetHostShip() != Ship
		|| OwnerBoss->IsBossHidden() || OwnerBoss->GetHealthComponent()->IsDead() || Now >= TrailCutoff + Lifetime)
	{
		ClearSwordTrail();
		return;
	}
	int32 Free = INDEX_NONE;
	for (int32 Index = 0; Index < TrailTimes.Num(); ++Index)
	{
		if (!IsValid(TrailPoses[Index]) || !IsValid(TrailMaterials[Index])) { ClearSwordTrail(); return; }
		const float Fade = FMath::SmoothStep(0.f, Lifetime, Now - TrailTimes[Index]);
		TrailMaterials[Index]->SetScalarParameterValue(TEXT("Opacity"), 0.65f * (1.f - Fade));
		if (Fade >= 1.f)
		{
			TrailPoses[Index]->SetVisibility(false);
			Free = Index;
		}
	}
	const FTransform Pose = Source->GetComponentTransform().GetRelativeTransform(Frame->GetComponentTransform());
	if (Now >= TrailCutoff || (!TrailTimes.IsEmpty() && FVector::DistSquared(Pose.GetLocation(), LastTrailPoint) < FMath::Square(85.f))) return;
	if (Free == INDEX_NONE)
	{
		if (TrailTimes.Num() >= 3) return;
		auto* Ghost = NewObject<UPoseableMeshComponent>(Ship);
		Ghost->SetupAttachment(Frame);
		Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Ghost->SetGenerateOverlapEvents(false);
		Ghost->SetCanEverAffectNavigation(false);
		Ghost->SetCastShadow(false);
		Ghost->SetSkinnedAssetAndUpdate(Source->GetSkeletalMeshAsset(), true);
		auto* Tint = UMaterialInstanceDynamic::Create(GetSettings().SamuraiTrailMaterial, Ghost);
		if (!Tint) { Ghost->DestroyComponent(); ClearSwordTrail(); return; }
		for (int32 Slot = 0; Slot < Source->GetNumMaterials(); ++Slot) Ghost->SetMaterial(Slot, Tint);
		Ghost->RegisterComponent();
		TrailPoses.Add(Ghost);
		TrailMaterials.Add(Tint);
		Free = TrailTimes.Add(Now);
	}
	TrailPoses[Free]->SetRelativeTransform(Pose);
	TrailPoses[Free]->CopyPoseFromSkeletalComponent(Source);
	TrailPoses[Free]->SetVisibility(true);
	TrailMaterials[Free]->SetScalarParameterValue(TEXT("Opacity"), 0.65f);
	TrailTimes[Free] = Now;
	LastTrailPoint = Pose.GetLocation();
}

void UBossDeckPatternComponent::ClearSwordTrail()
{
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(TrailTimer);
	for (auto& Ghost : TrailPoses) if (IsValid(Ghost)) Ghost->DestroyComponent();
	TrailPoses.Reset();
	TrailMaterials.Reset();
	TrailTimes.Reset();
	TrailShip.Reset();
}

void UBossDeckPatternComponent::UpdateAfterimage(float Progress)
{
	AShipBossEnemy* OwnerBoss = Boss();
	AEnemyShip* Ship = OwnerBoss->GetHostShip();
	if (AfterimageCueTime != Cue.StartTime || (IsValid(Afterimage) && Afterimage->GetOwner() != Ship))
	{
		ClearAfterimage();
		AfterimageCueTime = Cue.StartTime;
		auto* SourceMesh = OwnerBoss->GetMesh();
		auto* Frame = Ship->GetShipDeckMesh();
		auto* Material = GetSettings().RogueAfterimageMaterial.Get();
		if (!SourceMesh || !SourceMesh->GetSkeletalMeshAsset() || !Frame || !Material) return;
		Afterimage = NewObject<UPoseableMeshComponent>(Ship);
		Afterimage->SetupAttachment(Frame);
		Afterimage->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Afterimage->SetGenerateOverlapEvents(false);
		Afterimage->SetCanEverAffectNavigation(false);
		Afterimage->SetCastShadow(false);
		Afterimage->SetSkinnedAssetAndUpdate(SourceMesh->GetSkeletalMeshAsset(), true);
		AfterimageMaterial = UMaterialInstanceDynamic::Create(Material, Afterimage);
		for (int32 Slot = 0; Slot < SourceMesh->GetNumMaterials(); ++Slot) Afterimage->SetMaterial(Slot, AfterimageMaterial);
		Afterimage->RegisterComponent();
		Afterimage->CopyPoseFromSkeletalComponent(SourceMesh);

		const FVector Up = Frame->GetUpVector();
		const FVector Direction = Frame->GetComponentTransform().TransformVectorNoScale(Cue.LocalDirection);
		const FVector Position = Area()->ToWorld(Cue.LocalOrigin) + Up * OwnerBoss->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FTransform Decoy(FRotationMatrix::MakeFromXZ(Direction, Up).ToQuat(), Position, OwnerBoss->GetActorScale3D());
		Afterimage->SetWorldTransform(SourceMesh->GetComponentTransform().GetRelativeTransform(OwnerBoss->GetActorTransform()) * Decoy);
		AfterimageOrigin = Afterimage->GetRelativeLocation();
	}
	// Resolve from the captured origin each frame, even on a rotating deck.
	if (IsValid(Afterimage))
		Afterimage->SetRelativeLocation(AfterimageOrigin + Cue.LocalDirection * (38.f * FMath::SmoothStep(0.26f, 1.f, Progress)));
	if (IsValid(AfterimageMaterial))
		AfterimageMaterial->SetScalarParameterValue(TEXT("Opacity"),
			FMath::SmoothStep(0.f, 0.16f, Progress) * (1.f - FMath::SmoothStep(0.35f, 1.f, Progress)));
}

void UBossDeckPatternComponent::ClearAfterimage()
{
	if (IsValid(Afterimage)) Afterimage->DestroyComponent();
	Afterimage = nullptr;
	AfterimageMaterial = nullptr;
	AfterimageCueTime = -1.f;
}

void UBossDeckPatternComponent::HideWarning()
{
	if (IsValid(Warning)) Warning->SetVisibility(false);
	if (IsValid(Lines)) Lines->Flush();
}

bool UBossDeckPatternComponent::DrawWarning(const FBossDeckPatternCue& Shape, float Progress, bool bRelease)
{
	const auto& Settings = GetSettings();
	AEnemyShip* Ship = Boss()->GetHostShip();
	auto* Frame = Ship->GetShipDeckMesh();
	if (!Frame || !Settings.WarningPlane || !Settings.WarningMaterial) return false;

	// Material modes are independent of the replicated enum. Distances are in deck cm.
	enum class EMark { Circle, Sector, Lane, Guard, Feint, Arrival, Recovery, Reload };
	EMark Mark = EMark::Circle;
	FLinearColor Tint(2.6f, 0.34f, 0.045f);
	float Radius = Shape.OuterRadius;
	switch (Shape.Pattern)
	{
	case EBossDeckPattern::SamuraiRing: break;
	case EBossDeckPattern::SamuraiCounter: Mark = EMark::Sector; break;
	case EBossDeckPattern::SamuraiGuard:
		Mark = EMark::Guard;
		Tint = FLinearColor(0.12f, 1.15f, 2.2f);
		break;
	case EBossDeckPattern::RogueWake: Tint = FLinearColor(1.85f, 0.14f, 0.72f); break;
	case EBossDeckPattern::RogueFeint:
		Mark = EMark::Feint;
		Tint = FLinearColor(0.74f, 0.32f, 2.3f);
		Radius = 72.f;
		break;
	case EBossDeckPattern::RogueArrival: Mark = EMark::Arrival; Radius = 64.f; break;
	case EBossDeckPattern::GunnerSignal: Mark = EMark::Lane; break;
	case EBossDeckPattern::GunnerReload:
	case EBossDeckPattern::Recovery:
		Mark = Shape.Pattern == EBossDeckPattern::GunnerReload ? EMark::Reload : EMark::Recovery;
		Tint = FLinearColor(0.42f, 1.23f, 1.63f);
		Radius = 72.f;
		break;
	default: return false;
	}

	if (!IsValid(Warning) || Warning->GetOwner() != Ship)
	{
		if (IsValid(Warning)) Warning->DestroyComponent();
		Warning = NewObject<UStaticMeshComponent>(Ship);
		Warning->SetupAttachment(Frame);
		Warning->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Warning->SetGenerateOverlapEvents(false);
		Warning->SetCanEverAffectNavigation(false);
		Warning->SetCastShadow(false);
		Warning->SetStaticMesh(Settings.WarningPlane);
		WarningMaterial = UMaterialInstanceDynamic::Create(Settings.WarningMaterial, Warning);
		Warning->SetMaterial(0, WarningMaterial);
		Warning->RegisterComponent();
	}
	const bool bLane = Mark == EMark::Lane;
	const float HalfLength = (bLane ? Radius * 0.5f : Radius) + 12.f;
	const float HalfWidth = (bLane ? Shape.InnerRadius : Radius) + 12.f;
	const FVector Forward = Shape.LocalDirection.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	const FVector Center = Shape.LocalOrigin + Forward * (bLane ? Radius * 0.5f : 0.f) + FVector(0., 0., 5.);
	Warning->SetRelativeTransform(FTransform(Forward.Rotation(), Center, FVector(HalfLength / 50.f, HalfWidth / 50.f, 1.)));
	WarningMaterial->SetVectorParameterValue(TEXT("BoundsCm"), FLinearColor(Radius, Shape.InnerRadius, FMath::DegreesToRadians(CounterHalfAngle)));
	WarningMaterial->SetVectorParameterValue(TEXT("Phase"), FLinearColor(Progress, bRelease ? 1.f : 0.f, static_cast<float>(Mark)));
	WarningMaterial->SetVectorParameterValue(TEXT("Ink"), Tint);
	Warning->SetVisibility(true);
	return true;
}

void UBossDeckPatternComponent::DrawCue(const FBossDeckPatternCue& Shape, float Progress, bool bRelease)
{
	const bool bMarked = DrawWarning(Shape, Progress, bRelease);
	if (bMarked && !(bRelease && Shape.Pattern == EBossDeckPattern::GunnerSignal))
	{
		if (IsValid(Lines)) Lines->Flush();
		return;
	}
	if (!bMarked && IsValid(Warning)) Warning->SetVisibility(false);
	// Vanish hides every primitive owned by the boss, including unattached
	// components. The local telegraph belongs to the visible deck instead.
	AEnemyShip* Ship = Boss()->GetHostShip();
	if (!IsValid(Lines) || Lines->GetOwner() != Ship)
	{
		if (IsValid(Lines)) Lines->DestroyComponent();
		Lines = NewObject<ULineBatchComponent>(Ship);
		Lines->RegisterComponent();
	}
	Lines->Flush();
	const UDeckWalkAreaComponent* Deck = Area();
	const FVector Ahead = Shape.LocalDirection.GetSafeNormal2D();
	const FVector Across(-Ahead.Y, Ahead.X, 0.);
	TArray<FBatchedLine, TInlineAllocator<160>> Segments;
	FLinearColor Color(1.0f, 0.38f, 0.08f);
	float Thickness = 2.5f;
	const auto Line = [&](FVector Start, FVector End)
	{
		Segments.Emplace(Deck->ToWorld(Shape.LocalOrigin + Start), Deck->ToWorld(Shape.LocalOrigin + End),
			Color, -1.f, Thickness, SDPG_World);
	};
	const auto Arc = [&](float Radius, float Height, float StartAngle, float Sweep, int32 Steps)
	{
		const auto Vertex = [&](float Angle)
		{
			return (Ahead * FMath::Cos(Angle) + Across * FMath::Sin(Angle)) * Radius + FVector(0., 0., Height);
		};
		for (int32 Step = 0; Step < Steps; ++Step)
			Line(Vertex(StartAngle + Sweep * Step / Steps), Vertex(StartAngle + Sweep * (Step + 1) / Steps));
	};
	const float Circle = 2.f * UE_PI;
	if (bRelease)
	{
		// Fire/impact draws after the last gameplay trace, and yields to recovery as it fades.
		const float Fade = 1.f - FMath::SmoothStep(0.05f, 1.f, Progress);
		Color = FLinearColor(1.f, 0.81f, 0.49f) * Fade;
		Thickness = FMath::Lerp(4.8f, 1.f, Progress);
		switch (Shape.Pattern)
		{
		case EBossDeckPattern::GunnerSignal:
		{
			const FVector Start = ReleaseStart - Shape.LocalOrigin;
			const FVector End = ReleaseEnd - Shape.LocalOrigin;
			// The server has already resolved the shot. Show its full path on the first frame.
			Thickness = FMath::Lerp(1.25f, 0.5f, Progress);
			Line(FMath::Lerp(Start, End, FMath::SmoothStep(0.10f, 1.f, Progress)), End);
			const float Head = FMath::Min(1.f, 0.17f + Progress * 2.5f);
			Thickness = 1.9f;
			Color = FLinearColor(3.f, 2.1f, 0.85f) * Fade;
			Line(FMath::Lerp(Start, End, Head - 0.17f), FMath::Lerp(Start, End, Head));
			break;
		}
		case EBossDeckPattern::RogueWake:
			Color = FLinearColor(0.81f, 0.48f, 1.f) * Fade;
			Arc(Shape.OuterRadius * FMath::Lerp(0.18f, 1.f, Progress), 12.f, 0.f, Circle, 32);
			Thickness *= 0.45f;
			Arc(Shape.OuterRadius, 8.f, 0.f, Circle, 48);
			break;
		case EBossDeckPattern::SamuraiCounter:
		{
			const float Angle = FMath::DegreesToRadians(CounterHalfAngle);
			Arc(Shape.OuterRadius * FMath::Lerp(0.45f, 1.f, Progress), 24.f, -Angle, 2.f * Angle, 22);
			break;
		}
		case EBossDeckPattern::SamuraiRing:
			Arc(FMath::Lerp(Shape.InnerRadius, Shape.OuterRadius, Progress), 14.f, 0.f, Circle, 48);
			Thickness *= 0.45f;
			Arc(Shape.InnerRadius, 8.f, 0.f, Circle, 48);
			Arc(Shape.OuterRadius, 8.f, 0.f, Circle, 48);
			break;
		default: break;
		}
		Lines->DrawLines(Segments);
		return;
	}
	switch (Shape.Pattern)
	{
	case EBossDeckPattern::RogueFeint:
		Color = FLinearColor(0.57f, 0.39f, 0.88f, 1.f) * FMath::Lerp(1.1f, 0.58f, Progress);
		Thickness = 2.f;
		Arc(49.f + 24.f * Progress, 9.f, 0.85f, 3.9f, 18);
		break;
	case EBossDeckPattern::RogueArrival:
		Line(FVector(-33, -32, 7), FVector(32, 38, 13));
		Line(FVector(-20, -35, 7), FVector(44, 15, 14));
		Line(FVector(0, 0, 12), FVector(0, 0, 94 * (1.f - 0.55f * Progress)));
		break;
	case EBossDeckPattern::RogueWake:
		Arc(Shape.OuterRadius, 7.f, 0.f, Circle, 48);
		Arc(Shape.OuterRadius * (1.f - Progress), 7.f, 0.f, Circle, 24);
		Line(FVector(-50, -31, 8), FVector(50, 31, 8));
		break;
	case EBossDeckPattern::SamuraiGuard:
	case EBossDeckPattern::SamuraiCounter:
	{
		const bool bGuard = Shape.Pattern == EBossDeckPattern::SamuraiGuard;
		if (bGuard) Color = FLinearColor(0.18f, 0.72f, 1.f);
		const float HalfAngle = FMath::DegreesToRadians(CounterHalfAngle);
		const float Radius = Shape.OuterRadius;
		Arc(Radius, 9.f, -HalfAngle, 2.f * HalfAngle, 16);
		for (const float Side : { -1.f, 1.f })
			Line(FVector(0, 0, 9), Ahead * (Radius * FMath::Cos(HalfAngle))
				+ Across * (Radius * FMath::Sin(HalfAngle) * Side) + FVector(0, 0, 9));
		if (!bGuard) Arc(Radius * Progress, 9.f, -HalfAngle, 2.f * HalfAngle, 12);
		break;
	}
	case EBossDeckPattern::SamuraiRing:
		Arc(Shape.InnerRadius, 8.f, 0.f, Circle, 48);
		Arc(Shape.OuterRadius, 8.f, 0.f, Circle, 48);
		Thickness = 1.35f;
		Arc(FMath::Lerp(Shape.InnerRadius, Shape.OuterRadius, Progress), 8.f, 0.f, Circle, 32);
		break;
	case EBossDeckPattern::GunnerSignal:
	{
		const FVector Height(0, 0, SignalHeight);
		const FVector Far = Ahead * Shape.OuterRadius;
		for (const float Side : { -1.f, 1.f })
		{
			const FVector Edge = Across * (Shape.InnerRadius * Side);
			Line(FVector(0, 0, 9) + Edge, Far + FVector(0, 0, 9) + Edge);
		}
		const FVector Tip = Ahead * (Shape.OuterRadius * Progress) + Height;
		Line(Height, Tip);
		Line(Tip, Tip - Ahead * 35.f + Across * 13.f);
		Line(Tip, Tip - Ahead * 35.f - Across * 13.f);
		Line(FVector(0, 0, 105), FVector(0, 0, 205));
		Line(FVector(0, 0, 205), Across * 52.f + FVector(0, 0, 187));
		Line(Across * 52.f + FVector(0, 0, 187), FVector(0, 0, 167));
		break;
	}
	case EBossDeckPattern::GunnerReload:
		Color = FLinearColor(0.53f, 0.77f, 0.89f);
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const float Segment = FMath::Clamp((1.f - Progress) * 3.f - Index, 0.f, 1.f);
			if (Segment > 0.f) Arc(72.f, 8.f, -Index * Circle / 3.f, -Segment * 1.78f, 12);
		}
		break;
	case EBossDeckPattern::Recovery:
		Color = FLinearColor(0.53f, 0.77f, 0.89f);
		Arc(72.f, 8.f, 0.f, -Circle * (1.f - Progress), 24);
		break;
	default:
		break;
	}
	Lines->DrawLines(Segments);
}

void UBossDeckPatternComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	EndSwordDraw();
	ClearSwordTrail();
	ClearAfterimage();
	StopSignalPose();
	if (IsValid(Warning)) Warning->DestroyComponent();
	if (IsValid(Lines)) Lines->DestroyComponent();
	Super::EndPlay(Reason);
}
