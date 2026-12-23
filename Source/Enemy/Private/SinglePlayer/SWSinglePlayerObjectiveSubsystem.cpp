#include "SinglePlayer/SWSinglePlayerObjectiveSubsystem.h"
#include "SinglePlayer/SWSinglePlayerSubsystem.h"
#include "BaseEnemy.h"
#include "MultiGameMode.h"
#include "Components/BaseHealthComponent.h"
#include "DeckAI/DeckRangedEnemy.h"
#include "EngineUtils.h"
#include "GameFramework/WaveGameMode.h"
#include "TimerManager.h"
#include "WaveSystem/Manager/WaveSpawnManager.h"

namespace
{
AMultiGameMode* GetExhibitionMode(UWorld* World)
{
	auto* Mode = World ? World->GetAuthGameMode<AMultiGameMode>() : nullptr;
	return Mode && Mode->IsExhibitionSession() ? Mode : nullptr;
}
}

void USWSinglePlayerObjectiveSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!USWSinglePlayerSubsystem::GetActive(&InWorld) && !GetExhibitionMode(&InWorld)) return;
	bWaitingForSpawns = GetDefault<USWSinglePlayerSettings>()->bWaitForFinalSpawn;
	if (AWaveGameMode* Mode = InWorld.GetAuthGameMode<AWaveGameMode>())
	{
		bWaitingForVictory = !!TActorIterator<AWaveSpawnManager>(&InWorld) || Mode->GetTotalWaveCount() > 0;
		Mode->OnGameVictory.AddUniqueDynamic(this, &ThisClass::HandleWaveVictory);
	}
}

void USWSinglePlayerObjectiveSubsystem::RegisterEnemy(ABaseEnemy* Enemy)
{
	if (!IsValid(Enemy) || (!USWSinglePlayerSubsystem::GetActive(GetWorld()) && !GetExhibitionMode(GetWorld()))) return;
	if (const auto* Deck = Cast<ADeckEnemy>(Enemy); Deck && !Deck->IsPoolActive()) return;

	GetWorld()->GetTimerManager().ClearTimer(ClearTimer);
	Remaining.Add(Enemy);
	Enemy->OnBaseEnemyDeathNotified.AddUniqueDynamic(this, &ThisClass::HandleRemoved);
}

void USWSinglePlayerObjectiveSubsystem::RetireBossSummon(ADeckEnemy* Enemy)
{
	if (!IsValid(Enemy) || !Remaining.Remove(Enemy)) return;
	Enemy->OnBaseEnemyDeathNotified.RemoveDynamic(this, &ThisClass::HandleRemoved);
	CheckForClear();
}

void USWSinglePlayerObjectiveSubsystem::HandleRemoved(ABaseEnemy* Enemy, EWaveEnemyRemoveReason Reason)
{
	if (Reason != EWaveEnemyRemoveReason::Death || !Remaining.Remove(Enemy)) return;
	bHasKill = true;
	if (UBaseHealthComponent* Health = Enemy->FindComponentByClass<UBaseHealthComponent>())
	{
		DeathsInProgress.Add(Health);
	}
	CheckForClear();
}

void USWSinglePlayerObjectiveSubsystem::FinishSinglePlayerSpawning()
{
	bWaitingForSpawns = false;
	CheckForClear();
}

void USWSinglePlayerObjectiveSubsystem::HandleWaveVictory()
{
	bWaitingForVictory = false;
	CheckForClear();
}

bool USWSinglePlayerObjectiveSubsystem::CanClear() const
{
	return bHasKill && !bClearSent && !bWaitingForSpawns && !bWaitingForVictory && Remaining.IsEmpty();
}

void USWSinglePlayerObjectiveSubsystem::CheckForClear()
{
	if (!CanClear()) return;
	// Let death effects, drops and same-frame reinforcements finish before pausing.
	GetWorld()->GetTimerManager().SetTimer(ClearTimer, this, &ThisClass::ConfirmClear, 0.75f, false);
}

void USWSinglePlayerObjectiveSubsystem::ConfirmClear()
{
	auto* Run = USWSinglePlayerSubsystem::GetActive(GetWorld());
	auto* Exhibition = GetExhibitionMode(GetWorld());
	if (!CanClear() || (!Exhibition && (!Run || Run->GetState() != ESWSinglePlayerState::Playing))) return;
	for (const auto& Health : DeathsInProgress)
	{
		if (Health.IsValid() && Health->GetDeathState() == EBaseDeathState::DeathStarted)
		{
			CheckForClear();
			return;
		}
	}
	bClearSent = true;
	if (Exhibition) Exhibition->NotifyExhibitionClear();
	else Run->OnClearRequested.Broadcast();
}
