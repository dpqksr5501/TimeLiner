#include "GAS/Ability/Boss/GA_BossChainSlashDash.h"

#include "AbilitySystemComponent.h"
#include "AI/PointSelectionFailure.h"
#include "BaseGameplayTags.h"
#include "BossAI/ShipBossEnemy.h"
#include "BossAI/SamuraiDashRecoveryComponent.h"
#include "Components/CombatHitResolverComponent.h"
#include "DeckAI/DeckWalkAreaComponent.h"
#include "GAS/Tasks/AbilityTask_BossSlashDashExecution.h"
#include "GAS/Tasks/AbilityTask_BossTargetSnapshot.h"
#include "ShipAI/EnemyShip.h"
#include "TimerManager.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogBossChainSlashDash, Log, All);

UGA_BossChainSlashDash::UGA_BossChainSlashDash()
{
	SetBossAbilityTags(GameplayAbility_Boss_ChainSlashDash, Cooldown_Boss_ChainSlashDash);
	CooldownDuration = 10.f;
	Steps.AddDefaulted(2);
	Steps[1].WaitBeforeDash = 0.f;
	Steps[1].DistanceBeyondPlayer = 500.f;
}

void UGA_BossChainSlashDash::ApplyCooldown(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo) const
{
	// Commit checks cost/cooldown once; this pattern's cooldown starts after its last step or cancellation.
}

bool UGA_BossChainSlashDash::ValidateSequenceConfig(FString& OutError) const
{
	if (Steps.IsEmpty()) { OutError = TEXT("Steps must contain at least one visible dash."); return false; }
	if (!FMath::IsFinite(DashDuration) || DashDuration < 0.05f || !FMath::IsFinite(DashHitRadius) || DashHitRadius <= 0.f
		|| !FMath::IsFinite(MinimumDashDistance) || MinimumDashDistance < 1.f
		|| !FMath::IsFinite(SelectionSettings.MaximumDashDistance) || SelectionSettings.MaximumDashDistance < MinimumDashDistance)
	{
		OutError = TEXT("Dash distance, duration, or radius are invalid.");
		return false;
	}
	for (int32 Index = 0; Index < Steps.Num(); ++Index)
	{
		const auto& Step = Steps[Index];
		if (!UAbilityTask_BossSlashDashExecution::ValidateConfig(Step.ResolveMontage(MontageConfig), Step.WaitBeforeDash, OutError, Index > 0)
			|| Step.WaitBeforeDash < 0.f || !FMath::IsFinite(Step.DistanceBeyondPlayer) || Step.DistanceBeyondPlayer <= 0.f)
		{
			OutError = FString::Printf(TEXT("Steps[%d]: %s Check WaitBeforeDash and DistanceBeyondPlayer."), Index, *OutError);
			return false;
		}
	}
	return true;
}

#if WITH_EDITOR
EDataValidationResult UGA_BossChainSlashDash::IsDataValid(FDataValidationContext& Context) const
{
	const EDataValidationResult ParentResult = Super::IsDataValid(Context);
	FString Error;
	if (!ValidateSequenceConfig(Error)) { Context.AddError(FText::FromString(Error)); return EDataValidationResult::Invalid; }
	return ParentResult == EDataValidationResult::Invalid ? ParentResult : EDataValidationResult::Valid;
}
#endif

void UGA_BossChainSlashDash::ActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	const FGameplayEventData* TriggerEventData)
{
	// Skip the single-dash activation while retaining its settings and execution adapter.
	UBossGameplayAbility::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);
	StepIndex = 0;
	bConsumedSequence = false;
	bEndingSequence = false;
	AShipBossEnemy* Boss = GetBossAvatar();
	AActor* Target = GetBossTarget();
	SequenceShip = Boss ? Boss->GetHostShip() : nullptr;
	FString Error;
	if (!Boss || !Boss->HasAuthority() || !Boss->CanEngageActor(Target)) { FinishSequence(true); return; }
	if (!ValidateSequenceConfig(Error))
	{
		UE_LOG(LogBossChainSlashDash, Warning, TEXT("Invalid chain configuration: %s"), *Error);
		FinishSequence(true);
		return;
	}
	TargetSnapshotTask = UAbilityTask_BossTargetSnapshot::Track(this, Boss, Target);
	TargetSnapshotTask->ReadyForActivation();
	StartNextStep();
}

void UGA_BossChainSlashDash::StartNextStep()
{
	if (!IsActive() || bEndingSequence || !Steps.IsValidIndex(StepIndex)) return;
	AShipBossEnemy* Boss = GetBossAvatar();
	AEnemyShip* Ship = Boss ? Boss->GetHostShip() : nullptr;
	const UDeckWalkAreaComponent* Area = IsValid(Ship) ? Ship->GetDeckWalkAreaComponent() : nullptr;
	FDeckWalkLocation Start, Goal;
	FBossDestinationSelectionSettings Settings = SelectionSettings;
	Settings.MinimumDashTravelDistance = FMath::Max(Settings.MinimumDashTravelDistance, MinimumDashDistance);
	if (!Area || !Boss->CanEngageActor(GetBossTarget()) || !SequenceShip.IsValid() || Ship != SequenceShip.Get() || !TargetSnapshotTask
		|| !Area->ResolveActorOnDeck(*Boss, Start))
	{
		CancelForPointFailure(TEXT("Cannot resolve Samurai's current deck point."));
		return;
	}
	// Use precise feet XY for the ray; ResolveActorOnDeck normally returns a sampled node center.
	FVector LocalFeet = Area->ToLocal(Area->GetActorFeetWorld(*Boss));
	LocalFeet.Z = Start.LocalFloor.Z;
	FDeckWalkLocation PreciseStart;
	const auto Snapshot = TargetSnapshotTask->GetSnapshot();
	bool bFound = false;
	if (Area->ResolvePreciseLocalFloor(LocalFeet, Start.SurfaceId, PreciseStart))
	{
		// Keep the strike on its original ray. Near a rail, try a shorter exit,
		// never a snapped node or a hidden relocation on the other side.
		for (float Scale : {1.f, 0.75f, 0.5f, 0.35f})
		{
			const float Extension = Steps[StepIndex].DistanceBeyondPlayer * Scale;
			if (UBossDeckPointSelector::SelectDashBeyondSnapshot(*Boss, PreciseStart, Snapshot,
				Extension, Settings, TargetSnapshotTask->GetTrackedActor(), Goal)
				&& Boss->TrySetDestinationLocation(Goal, false))
			{
				bFound = true;
				break;
			}
		}
	}
	if (!bFound)
	{
		CancelForPointFailure(TEXT("No supported pass from current feet beyond target."));
		return;
	}
	if (StepIndex == 0)
	{
		if (!CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo)) { FinishSequence(true); return; }
		bConsumedSequence = true;
		Boss->FaceAttackTarget(GetBossTarget());
	}
	const bool bContinuation = StepIndex > 0;
	const float WaitBeforeDash = bContinuation ? 0.f : Steps[StepIndex].WaitBeforeDash;
	UE_LOG(LogBossChainSlashDash, Log, TEXT("Step %d/%d: wait %.2fs, beyond %.1fcm, frozen target=%d"),
		StepIndex + 1, Steps.Num(), WaitBeforeDash, FVector::Dist2D(Goal.LocalFloor, Snapshot.LocalFloor), TargetSnapshotTask->IsFrozen());
	if (!StartDashExecution(Steps[StepIndex].ResolveMontage(MontageConfig), WaitBeforeDash, bContinuation, StepIndex + 1 < Steps.Num())) FinishSequence(true);
}

void UGA_BossChainSlashDash::HandleExecutionCompleted()
{
	ExecutionTask = nullptr;
	if (!IsActive() || bEndingSequence) return;
	if (auto* Boss = GetBossAvatar())
		if (auto* Resolver = Boss->FindComponentByClass<UCombatHitResolverComponent>()) Resolver->CloseWindow();
	if (++StepIndex >= Steps.Num()) { FinishSequence(false); return; }
	if (GetWorld()) NextStepTimer = GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::StartNextStep);
	else FinishSequence(true);
}

void UGA_BossChainSlashDash::HandleExecutionFailed()
{
	ExecutionTask = nullptr;
	FinishSequence(true);
}

void UGA_BossChainSlashDash::FinishSequence(bool bCancelled)
{
	if (IsActive() && !bEndingSequence) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bCancelled);
}

void UGA_BossChainSlashDash::CancelForPointFailure(const TCHAR* Reason)
{
	EnemyPointSelectionFailure::Log(this, GetBossAvatar(), Reason);
	if (auto* Boss = GetBossAvatar())
		if (auto* Policy = Boss->GetSamuraiDashRecoveryComponent()) Policy->RecordPointFailure(GetBossTarget(), Reason);
	FinishSequence(true);
}

void UGA_BossChainSlashDash::EndAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility, bool bWasCancelled)
{
	if (!IsActive() || bEndingSequence) return;
	bEndingSequence = true;
	if (!bWasCancelled)
		if (auto* Boss = GetBossAvatar())
			if (auto* Policy = Boss->GetSamuraiDashRecoveryComponent()) Policy->RecordDashSuccess();
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(NextStepTimer);
	if (TargetSnapshotTask) { TargetSnapshotTask->EndTask(); TargetSnapshotTask = nullptr; }
	SequenceShip.Reset();
	if (bConsumedSequence)
	{
		bConsumedSequence = false;
		UBossGameplayAbility::ApplyCooldown(Handle, ActorInfo, ActivationInfo);
	}
	if (auto* Boss = GetBossAvatar()) Boss->ClearDestination();
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
