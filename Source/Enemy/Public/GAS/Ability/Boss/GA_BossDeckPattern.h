#pragma once

#include "CoreMinimal.h"
#include "BossAI/BossDeckPatternComponent.h"
#include "GAS/Ability/Boss/BossGameplayAbility.h"
#include "GA_BossDeckPattern.generated.h"

class ADeckEnemy;
class UAbilityTask_PlayMontageAndWait;

/** Additional committed actions offered by the existing Samurai and Gunner BT decisions. */
UCLASS(NotBlueprintable)
class ENEMY_API UGA_BossDeckPattern : public UBossGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_BossDeckPattern();
	bool TryGuard(AActor* Attacker);
	virtual bool ShouldSurviveBehaviorTreeAbort() const override { return true; }
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	void TickPattern();
	void TickVolley(float Remaining);
	void EndVolley(bool bCancelled);
	uint32 VolleyId = 0;
	bool bVolleyLocked = false;
	bool bVolleyReleased = false;
	void Recover(float Duration);
	void PlayPatternMontage(UAnimMontage* Montage);
	void JumpMontage(FName Section);
	UFUNCTION() void Interrupt();

	UPROPERTY(Transient) TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
	UPROPERTY(Transient) TObjectPtr<UAnimMontage> ActiveMontage;
	TWeakObjectPtr<AActor> LockedTarget;
	TWeakObjectPtr<UAbilitySystemComponent> SupportASC;
	FDeckWalkLocation OriginFloor;
	FBossDeckPatternCue ActiveCue;
	FTimerHandle PatternTimer;
	bool bOwnsPhase = false;
	bool bStartedStrike = false;
	float SignalYawOffset = 0.f;
	float LastSignalTurnTime = 0.f;
};
