#include "GAS/Ability/Boss/GA_BossDeckPattern.h"

#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "BaseGameplayTags.h"
#include "BossAI/BossGunMovementComponent.h"
#include "BossAI/BossGunCombatComponent.h"
#include "BossAI/GunnerBossCombatData.h"
#include "BossAI/GunnerBossEnemy.h"
#include "BossAI/ShipBossEnemy.h"
#include "Components/BaseHealthComponent.h"
#include "DeckAI/DeckRangedEnemy.h"
#include "DeckAI/DeckWalkAreaComponent.h"
#include "DeckAI/DeckWalkRouteComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

namespace
{
	bool IsInterrupted(const UAbilitySystemComponent& ASC)
	{
		return ASC.HasMatchingGameplayTag(State_Dead) || ASC.HasMatchingGameplayTag(State_Status_Stun)
			|| ASC.HasMatchingGameplayTag(State_Status_Knockback) || ASC.HasMatchingGameplayTag(State_Control_MovementBlocked);
	}

	void StopDeckMovement(ACharacter& Character)
	{
		Character.ConsumeMovementInputVector();
		Character.GetCharacterMovement()->StopMovementImmediately();
	}
}

UGA_BossDeckPattern::UGA_BossDeckPattern()
{
	SetBossAbilityTags({}, {});
	ActivationBlockedTags.AddTag(State_Status_Stun);
	ActivationBlockedTags.AddTag(State_Status_Knockback);
	ActivationBlockedTags.AddTag(State_Control_MovementBlocked);
}

void UGA_BossDeckPattern::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	AShipBossEnemy* Boss = GetBossAvatar();
	auto* Patterns = Boss ? Boss->GetDeckPatterns() : nullptr;
	auto* Deck = Patterns ? Patterns->Area() : nullptr;
	AActor* Target = GetBossTarget();
	if (!Boss || !Boss->HasAuthority() || !Deck || !Boss->CanEngageActor(Target))
	{
		Interrupt();
		return;
	}

	float Duration = 0.f;
	UAnimMontage* Montage = nullptr;
	ADeckEnemy* Crew = nullptr;
	ActiveCue = {};
	const auto& Settings = Patterns->GetSettings();
	auto* Gunner = Cast<AGunnerBossEnemy>(Boss);
	if (Gunner)
	{
		if (Patterns->NeedsReload() && Patterns->ResolveFloor(*Boss, OriginFloor))
		{
			ActiveCue.Pattern = EBossDeckPattern::GunnerReload;
			ActiveCue.LocalOrigin = OriginFloor.LocalFloor;
			Montage = Settings.ReloadMontage;
			Duration = Montage ? FMath::Clamp(Montage->GetPlayLength(), 1.3f, 2.4f) : 1.65f;
		}
		else if (Patterns->BuildSignal(Crew, OriginFloor, ActiveCue)) Duration = 1.1f;
	}
	else
	{
		const EBossDeckPattern Pattern = Patterns->ChooseSamurai(OriginFloor);
		ActiveCue = UBossDeckPatternComponent::MakeSamuraiCue(Pattern, OriginFloor);
		if (ActiveCue.Pattern == EBossDeckPattern::SamuraiGuard)
		{
			Montage = Settings.GuardMontage;
			Duration = 1.12f;
		}
		else if (ActiveCue.Pattern == EBossDeckPattern::SamuraiRing)
		{
			Montage = Settings.RingMontage;
			Duration = 1.15f;
		}
	}
	if (Duration <= 0.f || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		Interrupt();
		return;
	}

	LockedTarget = Target;
	bOwnsPhase = true;
	if (Gunner)
	{
		Gunner->GunMovement->Stop();
		if (ActiveCue.Pattern == EBossDeckPattern::GunnerReload && !Montage)
			Gunner->GunCombat->PlayPreparation(EGunnerPreparation::Rest);
	}
	StopDeckMovement(*Boss);
	if (!Crew)
	{
		if (ActiveCue.Pattern != EBossDeckPattern::GunnerReload) Boss->FaceAttackTarget(Target);
		const FVector BodyOrigin = Boss->GetActorLocation();
		ActiveCue.LocalDirection = (Deck->ToLocal(BodyOrigin + Boss->GetActorForwardVector())
			- Deck->ToLocal(BodyOrigin)).GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	}
	if (Crew)
	{
		SupportASC = Crew->GetAbilitySystemComponent();
		SupportASC->AddLooseGameplayTag(State_Boss_Busy);
		if (auto* Route = Crew->GetDeckWalkRouteComponent()) Route->StopWalkingMovement();
		StopDeckMovement(*Crew);
		const FVector SignalForward = Deck->ToWorld(ActiveCue.LocalOrigin + ActiveCue.LocalDirection)
			- Deck->ToWorld(ActiveCue.LocalOrigin);
		SignalYawOffset = FMath::UnwindDegrees(float(Crew->GetActorRotation().Yaw - SignalForward.Rotation().Yaw));
		Patterns->ConsumeSignal();
		if (Gunner)
		{
			auto* Gun = Gunner->GunCombat.Get();
			Gun->PlayPreparation(EGunnerPreparation::Command);
			FDeckWalkLocation Shooter;
			if (Gun->WantsVolley() && Patterns->ResolveFloor(*Boss, Shooter, OriginFloor.SurfaceId)
				&& FVector::DistSquared2D(Boss->GetActorLocation(), Target->GetActorLocation()) > FMath::Square(350.))
			{
				VolleyId = Gun->BeginAttack(Target);
				if (VolleyId)
				{
					Duration = Gunner->CombatData->Basic.PrepareTime;
					Montage = Gunner->CombatData->Basic.Montage;
				}
			}
		}
	}
	else if (!Gunner) Patterns->ConsumeSamurai(ActiveCue.Pattern);

	Patterns->Show(ActiveCue, Duration);
	ActiveCue = Patterns->GetCue();
	LastSignalTurnTime = ActiveCue.StartTime;
	UE_LOG(LogTemp, Log, TEXT("[BossDeckPattern] %s begins %s"), *GetNameSafe(Boss), *UEnum::GetValueAsString(ActiveCue.Pattern));
	PlayPatternMontage(Montage);
	if (VolleyId && IsActive())
	{
		const auto& Pose = Gunner->CombatData->Basic;
		GetAbilitySystemComponentFromActorInfo()->CurrentMontageSetNextSectionName(Pose.PrepareSection, Pose.PrepareSection);
		TickVolley(Duration);
	}
	if (IsActive())
		GetWorld()->GetTimerManager().SetTimer(PatternTimer, this, &ThisClass::TickPattern, 0.025f, true);
}

void UGA_BossDeckPattern::PlayPatternMontage(UAnimMontage* Montage)
{
	if (!Montage) return;
	ActiveMontage = Montage;
	MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this,
		TEXT("DeckPattern"), Montage, VolleyId ? CastChecked<AGunnerBossEnemy>(GetBossAvatar())->CombatData->Basic.MontagePlayRate : 1.f,
		NAME_None, true, 0.f);
	if (!MontageTask) return;
	MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::Interrupt);
	MontageTask->OnCancelled.AddDynamic(this, &ThisClass::Interrupt);
	MontageTask->ReadyForActivation();
}

void UGA_BossDeckPattern::JumpMontage(FName Section)
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponentFromActorInfo();
	if (ASC && ASC->GetAnimatingAbility() == this && ActiveMontage && ActiveMontage->IsValidSectionName(Section))
		ASC->CurrentMontageJumpToSection(Section);
}

bool UGA_BossDeckPattern::TryGuard(AActor* Attacker)
{
	auto* Character = Cast<ACharacter>(Attacker);
	AShipBossEnemy* Boss = GetBossAvatar();
	auto* Patterns = Boss ? Boss->GetDeckPatterns() : nullptr;
	if (!IsActive() || ActiveCue.Pattern != EBossDeckPattern::SamuraiGuard || !Patterns || !IsValid(Character)
		|| !Boss->CanEngageActor(Character) || Patterns->ServerTime() >= ActiveCue.EndTime
		|| Patterns->ServerTime() < ActiveCue.StartTime + 0.23f
		|| IsInterrupted(*GetAbilitySystemComponentFromActorInfo())) return false;
	FDeckWalkLocation AttackerFloor;
	if (!Patterns->ResolveFloor(*Character, AttackerFloor, OriginFloor.SurfaceId)) return false;
	FBossDeckPatternCue Counter = ActiveCue;
	Counter.Pattern = EBossDeckPattern::SamuraiCounter;
	if (!Counter.Contains(AttackerFloor.LocalFloor)) return false;
	// Change phase synchronously before the next hit can reach the damage pipeline.
	Patterns->Show(Counter, 0.64f);
	ActiveCue = Patterns->GetCue();
	return true;
}

void UGA_BossDeckPattern::EndVolley(bool bCancelled)
{
	if (VolleyId)
	{
		if (auto* Gunner = Cast<AGunnerBossEnemy>(GetBossAvatar()))
			Gunner->GunCombat->FinishAttack(VolleyId, Gunner->CombatData ? Gunner->CombatData->Basic.PostAttackGap : 0.f, bCancelled);
	}
	VolleyId = 0;
	bVolleyLocked = bVolleyReleased = false;
}

void UGA_BossDeckPattern::TickVolley(float Remaining)
{
	auto* Gunner = Cast<AGunnerBossEnemy>(GetBossAvatar());
	if (!Gunner || !Gunner->CombatData || !VolleyId || bVolleyReleased) return;
	auto* Gun = Gunner->GunCombat.Get();
	auto* Patterns = Gunner->GetDeckPatterns();
	auto* Target = LockedTarget.Get();
	const auto& Pose = Gunner->CombatData->Basic;
	if (!Gun->OwnsAttack(VolleyId) || !Gun->IsRuntimeValid(Target))
	{
		Interrupt();
		return;
	}
	if (!bVolleyLocked && Remaining <= Pose.LockTime)
	{
		// Both lanes must have a shared reachable exit. If a late hitch ate the
		// warning or cover changed, the archer alone completes the existing signal.
		FVector Start, End;
		FHitResult Hit;
		auto* Deck = Patterns->Area();
		if (Remaining < 0.48f || !Gun->HasClearLine(Target) || !Gun->LockAim(VolleyId, Target)
			|| !Gun->BuildShot(VolleyId, Hit, Start, End))
		{
			EndVolley(true);
			return;
		}
		FBossDeckPatternCue Lane = ActiveCue;
		Lane.LocalOrigin = Deck->ToLocal(Start);
		Lane.LocalDirection = (Deck->ToLocal(End) - Lane.LocalOrigin).GetSafeNormal2D();
		Lane.InnerRadius = 46.f;
		Lane.OuterRadius = Gunner->CombatData->AttackRange;
		if (Lane.LocalDirection.IsNearlyZero() || !Patterns->HasEscape(*Gunner, OriginFloor, ActiveCue,
			FMath::Min(Remaining, Gunner->CombatData->Ray.PreShotShowTime), &Lane))
		{
			EndVolley(true);
			return;
		}
		bVolleyLocked = true;
	}
	const auto Phase = bVolleyLocked ? EBossGunAimPhase::Locked : EBossGunAimPhase::Tracking;
	if (!Gun->UpdateAim(VolleyId, Target, Phase, ActiveCue.StartTime, ActiveCue.EndTime, ActiveCue.EndTime))
		Interrupt();
}

void UGA_BossDeckPattern::TickPattern()
{
	AShipBossEnemy* Boss = GetBossAvatar();
	auto* Patterns = Boss ? Boss->GetDeckPatterns() : nullptr;
	auto* Deck = Patterns ? Patterns->Area() : nullptr;
	auto* ASC = GetAbilitySystemComponentFromActorInfo();
	if (!IsActive() || !Deck || !ASC || IsInterrupted(*ASC) || !Deck->IsLocationValid(OriginFloor)
		|| Boss->GetHealthComponent()->IsDead() || !Boss->CanEngageActor(LockedTarget.Get()))
	{
		Interrupt();
		return;
	}

	if (bVolleyReleased)
	{
		if (Patterns->ServerTime() >= ActiveCue.EndTime)
			EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		return;
	}

	const bool bSignal = ActiveCue.Pattern == EBossDeckPattern::GunnerSignal;
	ADeckEnemy* Crew = ActiveCue.SignalSource.Get();
	if (bSignal && (!ActiveCue.IsCurrentSignaller(Crew)
		|| Crew->GetDeckHostShip() != Boss->GetHostShip() || !SupportASC.IsValid() || IsInterrupted(*SupportASC.Get())))
	{
		Interrupt();
		return;
	}

	ABaseEnemy* Source = bSignal ? static_cast<ABaseEnemy*>(Crew) : Boss;
	FDeckWalkLocation LiveFloor;
	if (!Patterns->ResolveFloor(*Source, LiveFloor, OriginFloor.SurfaceId)
		|| FVector::DistSquared2D(LiveFloor.LocalFloor, OriginFloor.LocalFloor) > FMath::Square(75.f))
	{
		Interrupt();
		return;
	}
	const FVector WorldDirection = Deck->ToWorld(ActiveCue.LocalOrigin + ActiveCue.LocalDirection)
		- Deck->ToWorld(ActiveCue.LocalOrigin);
	const float Now = Patterns->ServerTime();
	const float Remaining = ActiveCue.EndTime - Now;
	if (bSignal)
	{
		if (VolleyId)
		{
			TickVolley(Remaining);
			if (!IsActive()) return;
		}
		// Timer catch-up calls share a timestamp. Never spend a hitch's entire turn in one frame.
		const float Step = FMath::Clamp(Now - LastSignalTurnTime, 0.f, 0.05f);
		LastSignalTurnTime = Now;
		SignalYawOffset = FMath::FInterpConstantTo(SignalYawOffset, 0.f, Step, 225.f);
		if (Remaining <= 0.f && FMath::Abs(SignalYawOffset) > 5.f)
		{
			Interrupt();
			return;
		}
	}
	Source->SetActorRotation(FRotator(0.f, WorldDirection.Rotation().Yaw + (bSignal ? SignalYawOffset : 0.f), 0.f));
	if (!bStartedStrike && Remaining <= 0.16f
		&& (ActiveCue.Pattern == EBossDeckPattern::SamuraiCounter || ActiveCue.Pattern == EBossDeckPattern::SamuraiRing))
	{
		bStartedStrike = true;
		JumpMontage(TEXT("Strike"));
	}
	if (Remaining > 0.f) return;

	switch (ActiveCue.Pattern)
	{
	case EBossDeckPattern::SamuraiGuard:
		JumpMontage(TEXT("Release"));
		Recover(0.35f);
		break;
	case EBossDeckPattern::SamuraiCounter:
	case EBossDeckPattern::SamuraiRing:
		Patterns->ApplyPatternHit(*Source, OriginFloor, ActiveCue,
			ActiveCue.Pattern == EBossDeckPattern::SamuraiCounter ? 0.85f : 0.9f);
		if (IsActive()) Recover(0.74f);
		break;
	case EBossDeckPattern::GunnerReload:
		// Only the authoritative expiry commits the reload. Stun and lost targets leave it pending.
		Patterns->FinishReload();
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		break;
	case EBossDeckPattern::GunnerSignal:
	{
		auto* Gunner = CastChecked<AGunnerBossEnemy>(Boss);
		auto* Gun = Gunner->GunCombat.Get();
		FHitResult Hit;
		FVector Start, End;
		const bool bPaired = VolleyId && bVolleyLocked && Gun->BuildShot(VolleyId, Hit, Start, End)
			&& PrepareStrengthAttack(0.55f);
		Gun->RecordSignal(bPaired);
		UE_LOG(LogTemp, Verbose, TEXT("[Commander] Signal paired=%d"), bPaired);
		Patterns->ApplyPatternHit(*Source, OriginFloor, ActiveCue, bPaired ? 0.55f : 0.85f);
		if (!IsActive()) return;
		if (bPaired && Gun->OwnsAttack(VolleyId))
		{
			bVolleyReleased = true;
			const auto& Pose = Gunner->CombatData->Basic;
			ASC->CurrentMontageSetNextSectionName(Pose.FireSection, Pose.RecoverySection);
			JumpMontage(Pose.FireSection);
			Gun->ResolvePreparedShot(VolleyId, Start, End, Hit);
			if (!IsActive()) return;
			Patterns->CountSingleShot();
			ActiveCue.EndTime = Now + Pose.RecoveryTime;
			Gun->SetHiddenPhase(VolleyId, EBossGunAimPhase::Recovery, Now, ActiveCue.EndTime);
		}
		else EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		break;
	}
	default:
		EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
		break;
	}
}

void UGA_BossDeckPattern::Recover(float Duration)
{
	ActiveCue.Pattern = EBossDeckPattern::Recovery;
	auto* Patterns = GetBossAvatar()->GetDeckPatterns();
	Patterns->Show(ActiveCue, Duration);
	ActiveCue = Patterns->GetCue();
}

void UGA_BossDeckPattern::Interrupt()
{
	if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}

void UGA_BossDeckPattern::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive()) return;
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(PatternTimer);
	EndVolley(bWasCancelled);
	if (SupportASC.IsValid() && IsValid(ActiveCue.SignalSource)
		&& ActiveCue.SignalSource->GetPoolActivationGeneration() == ActiveCue.SignalGeneration)
		SupportASC->RemoveLooseGameplayTag(State_Boss_Busy);
	if (bOwnsPhase)
	{
		if (AShipBossEnemy* Boss = GetBossAvatar()) Boss->GetDeckPatterns()->Clear();
		UE_LOG(LogTemp, Log, TEXT("[BossDeckPattern] %s ends %s cancelled=%d"),
			*GetNameSafe(GetBossAvatar()), *UEnum::GetValueAsString(ActiveCue.Pattern), bWasCancelled);
	}
	bOwnsPhase = false;
	bStartedStrike = false;
	SupportASC.Reset();
	LockedTarget.Reset();
	ActiveCue = {};
	if (MontageTask)
	{
		MontageTask->OnInterrupted.RemoveAll(this);
		MontageTask->OnCancelled.RemoveAll(this);
	}
	if (auto* ASC = GetAbilitySystemComponentFromActorInfo(); ASC && ASC->GetAnimatingAbility() == this)
		ASC->CurrentMontageStop(0.14f);
	MontageTask = nullptr;
	ActiveMontage = nullptr;
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
