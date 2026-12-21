#pragma once

#include "CoreMinimal.h"
#include "BossAI/BossDeckPointSelector.h"
#include "GAS/Ability/Boss/GA_BossDashSlash.h"
#include "GA_BossChainSlashDash.generated.h"

class UAbilityTask_BossTargetSnapshot;

USTRUCT(BlueprintType)
struct ENEMY_API FChainSlashDashStepConfig
{
	GENERATED_BODY()
	/** First step: total draw-to-dash time including Windup. Continuations dash immediately. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chain Slash Dash", meta = (ClampMin = "0.0", Units = "s"))
	float WaitBeforeDash = 2.f;
	/** Extension past the player along the Samurai-to-player line, independent of player facing. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chain Slash Dash", meta = (ClampMin = "1.0", Units = "cm"))
	float DistanceBeyondPlayer = 400.f;
	/** Optional per-pass cut using the same section names as the primary montage. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Chain Slash Dash")
	TObjectPtr<UAnimMontage> StepMontage;

	FDashSlashMontageConfig ResolveMontage(FDashSlashMontageConfig Base) const
	{
		if (StepMontage) Base.Montage = StepMontage;
		return Base;
	}
};

/** Owns the sequence only. Snapshot and individual dash tasks own their lifetimes. */
UCLASS()
class ENEMY_API UGA_BossChainSlashDash : public UGA_BossDashSlash
{
	GENERATED_BODY()
public:
	UGA_BossChainSlashDash();
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;
	virtual void ApplyCooldown(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo) const override;
#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
protected:
	virtual void HandleExecutionCompleted() override;
	virtual void HandleExecutionFailed() override;
	void StartNextStep();
	void FinishSequence(bool bCancelled);
	/** Number of entries is the number of visible passes. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Chain Slash Dash")
	TArray<FChainSlashDashStepConfig> Steps;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Boss|Chain Slash Dash")
	FBossDestinationSelectionSettings SelectionSettings;
private:
	bool ValidateSequenceConfig(FString& OutError) const;
	void CancelForPointFailure(const TCHAR* Reason);
	UPROPERTY() TObjectPtr<UAbilityTask_BossTargetSnapshot> TargetSnapshotTask;
	TWeakObjectPtr<AEnemyShip> SequenceShip;
	FTimerHandle NextStepTimer;
	int32 StepIndex = 0;
	bool bConsumedSequence = false;
	bool bEndingSequence = false;
};
