#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BossAI/BossGunAimLine.h"
#include "BossGunCombatComponent.generated.h"

class AGunnerBossEnemy;
class UGunnerBossCombatData;

UENUM()
enum class EGunnerPreparation : uint8 { Aim, Command, Rest };

/** Server socket/trace queries, movement lock and presentation lifetime. GA owns attack timing/damage. */
UCLASS(ClassGroup = (Enemy), meta = (BlueprintSpawnableComponent))
class ENEMY_API UBossGunCombatComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UBossGunCombatComponent();
	bool CanStart(AActor* Target) const;
	bool IsLiveTarget(AActor* Target) const;
	bool IsRuntimeValid(AActor* Target) const;
	bool GetOrigin(FVector& Out) const;
	FVector GetAimPoint(AActor* Target) const;
	bool HasClearLine(AActor* Target) const;
	bool HasClearLineFrom(AActor* Target, const FVector& Start) const;
	bool Trace(const FVector& Start, const FVector& Direction, FHitResult& OutHit, FVector& OutEnd) const;
	enum class EAction : uint8 { Single, Feint, Burst };
	static EAction SelectAction(uint32 Step, bool bEnabled);
	EAction NextAction() const;
	void RecordShot(bool bFirst);
	bool WantsVolley() const;
	bool InPostAttackGap() const;
	void RecordSignal(bool bPaired);
	uint32 BeginAttack(AActor* Target);
	void ResolvePreparedShot(uint32 AttackId, const FVector& Start, const FVector& End, const FHitResult& Hit);
	void PlayPreparation(EGunnerPreparation Cue);
	EGunnerImpact ClassifyImpact(const FHitResult& Hit) const;
	bool UpdateAim(uint32 AttackId, AActor* Target, EBossGunAimPhase Phase, float StartTime, float EndTime, float PlannedShotTime);
	static FVector StepFacing(FVector Forward, FVector Offset, FVector Up, float DeltaTime);
	static FVector ConstrainRay(FVector Forward, FVector Offset);
	bool LockAim(uint32 AttackId, AActor* Target);
	bool BuildShot(uint32 AttackId, FHitResult& OutHit, FVector& OutStart, FVector& OutEnd);
	void ShowShot(uint32 AttackId, const FVector& Start, const FVector& End, const FHitResult& Hit);
	void SetHiddenPhase(uint32 AttackId, EBossGunAimPhase Phase, float StartTime, float EndTime);
	void FinishAttack(uint32 AttackId, float PostAttackGap, bool bCancelled = true);
	void ResetCombat();
	bool IsAttackLocked() const { return bAttackLocked; }
	bool OwnsAttack(uint32 AttackId) const { return AttackId != 0 && ActiveAttackId == AttackId; }
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	UPROPERTY(ReplicatedUsing = OnRep_AttackLocked) bool bAttackLocked = false;
	UFUNCTION() void OnRep_AttackLocked();
	UPROPERTY(Transient) TObjectPtr<ABossGunAimLine> AimLine;
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastShotFeedback(FVector_NetQuantize Start, FVector_NetQuantize End,
		FVector_NetQuantizeNormal Normal, EGunnerImpact Kind);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastPreparation(EGunnerPreparation Cue);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastArmorHit(FVector_NetQuantize Point);
private:
	AGunnerBossEnemy* Boss() const;
	const UGunnerBossCombatData* Data() const;
	void ApplyMovementLock();
	void UpdateLockedFacing();
	TWeakObjectPtr<AActor> TrackingTarget;
	FVector LockedWorldDirection() const;
	void OnCommanderHurt(float Damage, const struct FGameplayEffectContextHandle& Context, bool bPeriodic);
	double NextArmorSound = 0.;
	uint32 RotationStep = 0;
	bool bPreferVolley = true;
	uint32 NextAttackId = 0;
	uint32 ActiveAttackId = 0;
	double NextAttackTime = 0.;
	FVector LocalLockedDirection = FVector::ForwardVector;
	FQuat LocalLockedFacing = FQuat::Identity;
	TWeakObjectPtr<USceneComponent> LockedFrame;
	bool bAimLocked = false;
	bool bLocalLockApplied = false;
	bool bOldControllerYaw = false;
	bool bOldOrientToMovement = false;
	bool bOldDesiredRotation = false;
	float OldBaseSpeed = 0.f;
	uint8 OldPoseTickPolicy = 0;
	uint8 OldRootMotionMode = 0;
};
