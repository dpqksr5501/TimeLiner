#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WaveSystem/Data/WaveSpawnTypes.h"
#include "SWSinglePlayerObjectiveSubsystem.generated.h"

class ABaseEnemy;
class ADeckEnemy;
class UBaseHealthComponent;

/** One objective per map. Never count actor destruction or a pool return as a kill. */
UCLASS(BlueprintType)
class ENEMY_API USWSinglePlayerObjectiveSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	void RegisterEnemy(ABaseEnemy* Enemy);
	/** Withdraw a boss reinforcement without awarding a kill or counting a generic despawn. */
	void RetireBossSummon(ADeckEnemy* Enemy);

	/** For levels with Wait For Final Spawn, call once after the final batch was created. */
	UFUNCTION(BlueprintCallable, Category="Single Player")
	void FinishSinglePlayerSpawning();

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FSWSinglePlayerObjectiveTest;
#endif
	bool CanClear() const;
	UFUNCTION() void HandleRemoved(ABaseEnemy* Enemy, EWaveEnemyRemoveReason Reason);
	UFUNCTION() void HandleWaveVictory();
	void CheckForClear();
	void ConfirmClear();

	TSet<TWeakObjectPtr<ABaseEnemy>> Remaining;
	TSet<TWeakObjectPtr<UBaseHealthComponent>> DeathsInProgress;
	FTimerHandle ClearTimer;
	bool bHasKill = false;
	bool bClearSent = false;
	bool bWaitingForSpawns = false;
	bool bWaitingForVictory = false;
};
