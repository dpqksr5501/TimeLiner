#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "BaseEnemy.h"
#include "DeckAI/DeckRangedEnemy.h"
#include "SinglePlayer/SWSinglePlayerSubsystem.h"
#include "SinglePlayer/SWSinglePlayerObjectiveSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSWSinglePlayerRequestTest, "ArtisticSW.SinglePlayer.TravelIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSWSinglePlayerRequestTest::RunTest(const FString& Parameters)
{
	const FString Options(TEXT("?SWSinglePlayer"));
	TestTrue(TEXT("Explicit standalone"), USWSinglePlayerSubsystem::IsSinglePlayerRequest(NM_Standalone, Options));
	TestFalse(TEXT("Lobby or editor preview"), USWSinglePlayerSubsystem::IsSinglePlayerRequest(NM_Standalone, TEXT("")));
	TestFalse(TEXT("Substring is not a flag"), USWSinglePlayerSubsystem::IsSinglePlayerRequest(NM_Standalone, TEXT("?Name=SWSinglePlayer")));
	for (ENetMode Mode : {NM_Client, NM_ListenServer, NM_DedicatedServer})
	{
		TestFalse(TEXT("Network sessions never opt in"), USWSinglePlayerSubsystem::IsSinglePlayerRequest(Mode, Options));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSWSinglePlayerObjectiveTest, "ArtisticSW.SinglePlayer.Objective",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSWSinglePlayerObjectiveTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	auto* Run = World->GetSubsystem<USWSinglePlayerSubsystem>();
	auto* Objective = World->GetSubsystem<USWSinglePlayerObjectiveSubsystem>();
	if (!TestNotNull(TEXT("Run"), Run) || !TestNotNull(TEXT("Objective"), Objective)) return false;
	TestNull(TEXT("Inactive by default"), USWSinglePlayerSubsystem::GetActive(World));
	Run->BeginRun();
	int32 Clears = 0;
	Run->OnClearRequested.AddLambda([&Clears]() { ++Clears; });
	Objective->ConfirmClear();
	TestEqual(TEXT("No clear on empty map"), Clears, 0);

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* First = World->SpawnActor<ABaseEnemy>(Spawn);
	auto* Last = World->SpawnActor<ABaseEnemy>(Spawn);
	auto* Reserve = World->SpawnActor<ADeckEnemy>(Spawn);
	if (!First || !Last || !Reserve) { AddError(TEXT("Cannot spawn test actors")); return false; }
	Objective->RegisterEnemy(Reserve);
	TestTrue(TEXT("Active summon blocks victory"), Objective->Remaining.Contains(Reserve));
	Objective->RetireBossSummon(Reserve);
	Objective->RetireBossSummon(Reserve);
	TestTrue(TEXT("Retiring a summon is idempotent and never awards a kill"),
		Objective->Remaining.IsEmpty() && !Objective->bHasKill);
	Objective->RegisterEnemy(Reserve);
	TestTrue(TEXT("A reused summon counts again"), Objective->Remaining.Contains(Reserve));
	Objective->RetireBossSummon(Reserve);
	Reserve->PrepareForPool();
	Objective->RegisterEnemy(Reserve);
	Objective->RegisterEnemy(First);
	Objective->RegisterEnemy(First);
	Objective->RegisterEnemy(Last);
	TestEqual(TEXT("Ignore duplicates and inactive reserves"), Objective->Remaining.Num(), 2);

	First->OnBaseEnemyDeathNotified.Broadcast(First, EWaveEnemyRemoveReason::Death);
	First->OnBaseEnemyDeathNotified.Broadcast(First, EWaveEnemyRemoveReason::Death);
	Last->OnBaseEnemyDeathNotified.Broadcast(Last, EWaveEnemyRemoveReason::Despawn);
	Objective->ConfirmClear();
	TestEqual(TEXT("Despawn and duplicate death do not clear"), Clears, 0);
	Last->OnBaseEnemyDeathNotified.Broadcast(Last, EWaveEnemyRemoveReason::Death);
	Objective->RegisterEnemy(First);
	Objective->ConfirmClear();
	TestEqual(TEXT("Reactivation cancels pending clear"), Clears, 0);

	Objective->bWaitingForSpawns = Objective->bWaitingForVictory = true;
	First->OnBaseEnemyDeathNotified.Broadcast(First, EWaveEnemyRemoveReason::Death);
	Objective->ConfirmClear();
	TestEqual(TEXT("Wait for spawning"), Clears, 0);
	Objective->FinishSinglePlayerSpawning();
	Objective->ConfirmClear();
	TestEqual(TEXT("Intermission is not victory"), Clears, 0);
	Objective->HandleWaveVictory();
	Objective->ConfirmClear();
	Objective->ConfirmClear();
	TestEqual(TEXT("Only one clear after final wave"), Clears, 1);
	return true;
}
#endif
