#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AI/BaseAIController.h"
#include "AbilitySystemComponent.h"
#include "BaseGameplayTags.h"
#include "BasePlayer.h"
#include "BossAI/GunnerBossEnemy.h"
#include "BossAI/BossDeckPatternComponent.h"
#include "BossAI/BossGunAimLine.h"
#include "BossAI/BossGunCombatComponent.h"
#include "Materials/MaterialInterface.h"
#include "DeckAI/DeckRangedEnemy.h"
#include "DeckAI/DeckCombatTargetResolverComponent.h"
#include "DeckAI/DeckWalkAreaComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Enum.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "Perception/AIPerceptionTypes.h"
#include "ShipAI/EnemyShip.h"
#include "Misc/ScopeExit.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDeckStickyFocusTest, "ArtisticSW.Enemy.ShotFocus.SightLossAndTaskRefresh",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDeckStickyFocusTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("DeckStickyFocusWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->CreateAISystem();
	ON_SCOPE_EXIT { FlushAsyncLoading(); World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AEnemyShip* Ship = World->SpawnActor<AEnemyShip>(Spawn);
	Ship->BuoyancyRoot->SetSimulatePhysics(false);
	auto* Frame = Ship->GetShipDeckMesh();
	Frame->SetRelativeScale3D(FVector::OneVector);
	Frame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	auto* Floor = NewObject<UStaticMeshComponent>(Ship, TEXT("FocusTestFloor"));
	Ship->AddInstanceComponent(Floor);
	Floor->SetupAttachment(Frame);
	Floor->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Floor->SetRelativeScale3D(FVector(20.f, 20.f, 0.1f));
	Floor->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Floor->SetCollisionResponseToAllChannels(ECR_Block);
	Floor->RegisterComponent();
	auto* Area = Ship->GetDeckWalkAreaComponent();
	FDeckWalkSurfaceSettings Surface;
	Surface.SurfaceId = TEXT("FocusDeck"); Surface.FloorComponentNames = {TEXT("FocusTestFloor")};
	Surface.bTraceComplex = false; Surface.MinimumFloorZ = 0.f; Surface.MaximumFloorZ = 20.f;
	*FindFProperty<FArrayProperty>(Area->GetClass(), TEXT("Surfaces"))->ContainerPtrToValuePtr<TArray<FDeckWalkSurfaceSettings>>(Area) = {Surface};
	*FindFProperty<FArrayProperty>(Area->GetClass(), TEXT("ObstacleComponentNames"))->ContainerPtrToValuePtr<TArray<FName>>(Area) = {TEXT("FocusTestFloor")};
	Frame->UpdateComponentToWorld();
	Floor->RecreatePhysicsState();
	Area->Rebuild();
	if (!TestTrue(TEXT("Test deck built"), Area->IsReady())) return false;
	// Self-contained keys isolate focus policy from unrelated behavior-tree authoring.
	auto* Blackboard = NewObject<UBlackboardData>(World);
	FBlackboardEntry StateEntry;
	StateEntry.EntryName = TEXT("State");
	auto* EnumKey = NewObject<UBlackboardKeyType_Enum>(Blackboard);
	EnumKey->EnumType = StaticEnum<EEnemyAIState>();
	StateEntry.KeyType = EnumKey;
	Blackboard->Keys.Add(StateEntry);
	FBlackboardEntry TargetEntry;
	TargetEntry.EntryName = TEXT("TargetActor");
	TargetEntry.KeyType = NewObject<UBlackboardKeyType_Object>(Blackboard);
	Blackboard->Keys.Add(TargetEntry);
	for (bool bBoss : {false, true})
	{
		ABaseEnemy* Enemy = bBoss ? static_cast<ABaseEnemy*>(World->SpawnActor<AGunnerBossEnemy>(Spawn))
			: static_cast<ABaseEnemy*>(World->SpawnActor<ADeckEnemy>(Spawn));
		if (auto* Deck = Cast<ADeckEnemy>(Enemy)) Deck->SetHostShip(Ship);
		else FindFProperty<FObjectPropertyBase>(Enemy->GetClass(), TEXT("HostShip"))->SetObjectPropertyValue_InContainer(Enemy, Ship);
		auto* AI = World->SpawnActor<ABaseAIController>(Spawn);
		AI->SetPawn(Enemy);
		UBlackboardComponent* BB = nullptr;
		if (!TestTrue(TEXT("AI system initializes the test Blackboard"), AI->UseBlackboard(Blackboard, BB))) return false;
		auto* Player = World->SpawnActor<ABasePlayer>(FVector(100.f, 100.f, 100.f), FRotator::ZeroRotator, Spawn);
		TestTrue(TEXT("Acquire valid player"), AI->SetCombatTarget(Player));
		TestEqual(TEXT("Target acquisition enters Combat"), AI->GetEnemyState(), EEnemyAIState::Combat);
		TestTrue(TEXT("Acquired player has a valid same-deck tracking anchor"), AI->ShouldRetainDeckCombatTarget());
		FAIStimulus LostSight;
		AI->HandleSightStimulus(Player, LostSight);
		TestEqual(TEXT("Brief sight loss keeps player on the deck"), AI->GetCombatTarget(), static_cast<AActor*>(Player));
		AI->ClearFocus(EAIFocusPriority::Gameplay);
		TestTrue(TEXT("Next task can refresh player focus"), AI->RefreshDeckCombatFocus());
		TestEqual(TEXT("Focus restored after another task cleared it"), AI->GetFocusActor(), static_cast<AActor*>(Player));
		if (bBoss)
		{
			UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();
			const FRotator CommittedFacing(0.f, -35.f, 0.f);
			Enemy->SetActorRotation(CommittedFacing);
			AI->SetFocus(Player, EAIFocusPriority::Gameplay);
			for (const FGameplayTag Tag : {State_Boss_Busy.GetTag(), State_Status_Stun.GetTag(), State_Status_Knockback.GetTag()})
			{
				ASC->AddLooseGameplayTag(Tag);
				AI->UpdateControlRotation(0.1f);
				TestTrue(TEXT("Focus cannot turn the boss during a committed attack or interruption"),
					Enemy->GetActorRotation().Equals(CommittedFacing, 0.01));
				TestTrue(TEXT("CharacterMovement also sees the attack-owned heading"),
					AI->GetControlRotation().Equals(CommittedFacing, 0.01));
				ASC->RemoveLooseGameplayTag(Tag);
			}
			AI->UpdateControlRotation(0.1f);
			TestFalse(TEXT("Normal target tracking resumes when the facing constraint ends"),
				Enemy->GetActorRotation().Equals(CommittedFacing, 0.01));
		}
		Player->SetActorLocation(FVector(20000.f, 0.f, 100.f));
		Enemy->FindComponentByClass<UDeckCombatTargetResolverComponent>()->Reset();
		AI->Tick(0.3f);
		TestNull(TEXT("Player leaving deck expires sticky target"), AI->GetCombatTarget());
		Player->Destroy(); AI->SetPawn(nullptr); AI->Destroy(); Enemy->Destroy();
	}
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGunnerTrackingTest, "ArtisticSW.Enemy.ShotFocus.ClosePass",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGunnerTrackingTest::RunTest(const FString& Parameters)
{
	const FVector X = FVector::ForwardVector;
	const FVector Y = FVector::RightVector;
	const FVector Z = FVector::UpVector;
	for (const FVector Offset : {FVector::ZeroVector, -X * 80., Y * 60., -Y * 60.})
	{
		TestTrue(TEXT("Inside dead zone holds yaw"), UBossGunCombatComponent::StepFacing(X, Offset, Z, .03f).Equals(X));
		const FVector Ray = UBossGunCombatComponent::ConstrainRay(X, Offset);
		TestTrue(TEXT("No inversion at socket crossover"), Ray.IsNormalized() && Ray.X > .92);
	}
	const FVector Turn = UBossGunCombatComponent::StepFacing(X, Y * 500., Z, .5f);
	TestTrue(TEXT("Hitch still has a bounded turn"), Turn.Y > 0 && Turn.X > .98);
	const FQuat Tilt(Y, .33);
	TestTrue(TEXT("Follows the deck plane"), UBossGunCombatComponent::StepFacing(Tilt.RotateVector(X),
		Y * 500., Tilt.RotateVector(Z), .5f).Equals(Tilt.RotateVector(Turn), .001));
	const FVector Far(500, 20, -55);
	TestTrue(TEXT("Ordinary reach is unchanged"), UBossGunCombatComponent::ConstrainRay(X, Far).Equals(Far.GetSafeNormal()));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGunnerReloadStateTest, "ArtisticSW.Enemy.BossDeckPatterns.ReloadState",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGunnerReloadStateTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("GunnerReloadWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	auto* Boss = World->SpawnActor<AGunnerBossEnemy>();
	Boss->DeckPatterns.ShotsBeforeReload = 3;
	auto* Patterns = Boss->GetDeckPatterns();
	Patterns->CountSingleShot();
	Patterns->CountSingleShot();
	TestFalse(TEXT("Opening has a third shot"), Patterns->NeedsReload());
	Patterns->CountSingleShot();
	TestTrue(TEXT("Third shot requires reload"), Patterns->NeedsReload());
	FBossDeckPatternCue Cue;
	Cue.Pattern = EBossDeckPattern::GunnerReload;
	Patterns->Show(Cue, 2.2f);
	TestTrue(TEXT("Reload cue is active"), Patterns->GetCue().Pattern == EBossDeckPattern::GunnerReload);
	TestTrue(TEXT("Starting a reload does not complete it"), Patterns->NeedsReload());
	Patterns->Clear();
	TestTrue(TEXT("Interrupted cue is removed"), Patterns->GetCue().Pattern == EBossDeckPattern::None);
	TestTrue(TEXT("Clearing a cancelled cue cannot complete the reload"), Patterns->NeedsReload());
	Patterns->FinishReload();
	TestFalse(TEXT("Completion restores the attack cycle"), Patterns->NeedsReload());
	TestFalse(TEXT("Opening reload does not force a move"), Patterns->TakeRepositionRequest());
	Patterns->CountSingleShot();
	Patterns->ResetGunnerCycle();
	Patterns->CountSingleShot();
	Patterns->CountSingleShot();
	TestFalse(TEXT("Restored cycle does not inherit shots"), Patterns->NeedsReload());
	Patterns->CountSingleShot();
	TestTrue(TEXT("Restored cycle still reloads"), Patterns->NeedsReload());
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCommanderCycleTest, "ArtisticSW.Enemy.ShotFocus.CommanderCycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FCommanderCycleTest::RunTest(const FString& Parameters)
{
	using EAction = UBossGunCombatComponent::EAction;
	const EAction Order[] = { EAction::Single, EAction::Single, EAction::Feint, EAction::Single, EAction::Burst };
	for (uint32 Step = 0; Step < 15; ++Step)
	{
		TestTrue(TEXT("Basic-only skins remain basic"), UBossGunCombatComponent::SelectAction(Step, false) == EAction::Single);
		TestTrue(TEXT("No adjacent specials"), UBossGunCombatComponent::SelectAction(Step, true) == Order[Step % 5]);
	}
	auto* Class = LoadClass<AGunnerBossEnemy>(nullptr,
		TEXT("/Game/GameplayAbilitySystem/Enemy/Balancing/T1/BP_T1Boss_Enemy.BP_T1Boss_Enemy_C"));
	if (!TestNotNull(TEXT("Commander blueprint"), Class)) return false;
	const auto* Profile = Class->GetDefaultObject<AGunnerBossEnemy>()->CombatData.Get();
	if (!TestNotNull(TEXT("Commander profile"), Profile)) return false;
	FString Error;
	TestTrue(TEXT("Complete commander profile"), Profile->bCommanderPatterns && Profile->Validate(Error)
		&& Profile->Smoke && Profile->AimSound && Profile->CommandSound);
	TestTrue(TEXT("Burst fits three warned shots with a recovery and capped total damage"),
		Profile->BurstShotCount == 3 && Profile->Burst.PrepareTime >= 1.f && Profile->Burst.LockTime >= .4f
		&& Profile->Burst.ShotGap >= .19f && Profile->Burst.RecoveryTime >= .2f
		&& Profile->Burst.DamageCoefficient * Profile->BurstShotCount <= 1.35f * Profile->Basic.DamageCoefficient);
	TestNull(TEXT("Miss produces no impact"), Profile->ImpactFor(EGunnerImpact::Miss));
	for (auto Kind : { EGunnerImpact::Wood, EGunnerImpact::Water, EGunnerImpact::Metal, EGunnerImpact::Character, EGunnerImpact::Other })
	{
		const auto* Row = Profile->ImpactFor(Kind);
		TestTrue(TEXT("Surface feedback assigned"), Row && Row->Effect && Row->Sound);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGunnerShotCylinderTest, "ArtisticSW.Enemy.ShotFocus.ShotCylinder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FGunnerShotCylinderTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, TEXT("GunnerCylinderWorld"));
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); };
	auto* Boss = World->SpawnActor<AGunnerBossEnemy>();
	auto* GunnerClass = LoadClass<AGunnerBossEnemy>(nullptr,
		TEXT("/Game/GameplayAbilitySystem/Enemy/Balancing/T1/BP_T1Boss_Enemy.BP_T1Boss_Enemy_C"));
	if (!TestNotNull(TEXT("Configured T1 boss"), GunnerClass)) return false;
	const auto* Defaults = GunnerClass->GetDefaultObject<AGunnerBossEnemy>();
	Boss->GetMesh()->SetSkeletalMesh(Defaults->GetMesh()->GetSkeletalMeshAsset());
	if (!TestNotNull(TEXT("Configured combat data"), Defaults->CombatData.Get())) return false;
	const FName Socket = Defaults->CombatData->FireSocketName;
	TestTrue(TEXT("Original socket remains available"), Boss->GetMesh()->DoesSocketExist(TEXT("Gun_Muzzle")));
	TestTrue(TEXT("T1 keeps the rest window without a magazine swap"),
		!Defaults->DeckPatterns.ReloadMontage && Defaults->DeckPatterns.ShotsBeforeReload > 0);
	TestTrue(TEXT("T1 arrival material assigned"), Defaults->DeckPatterns.SummonMaterial != nullptr);
	TestTrue(TEXT("T1 has a narrow warning stroke"),
		Defaults->CombatData->Ray.ShotRadius > 0.f && Defaults->CombatData->Ray.ShotRadius <= 1.f);
	if (!TestTrue(TEXT("T1 resolves the live endpoint"), Boss->GetMesh()->DoesSocketExist(Socket))) return false;
	TestTrue(TEXT("T1 resolves its prop attachment"), Boss->GetMesh()->DoesSocketExist(TEXT("Gun")));
	auto* Target = World->SpawnActor<AActor>();
	auto* TargetRoot = NewObject<USceneComponent>(Target);
	Target->SetRootComponent(TargetRoot);
	TargetRoot->RegisterComponent();
	const FVector Start = Boss->GetMesh()->GetSocketLocation(Socket);
	Target->SetActorLocation(Start + FVector(600.f, 0.f, 0.f));
	const FVector End = Target->GetActorLocation() + FVector(0.f, 25.f, 10.f);
	auto* Line = World->SpawnActor<ABossGunAimLine>();
	FGunnerBossRaySettings Settings;
	Settings.ShotRadius = 9.f;
	Settings.ShotMaterial = LoadObject<UMaterialInterface>(nullptr,
		TEXT("/Game/GameplayAbilitySystem/Enemy/Balancing/T1/VFX/M_T1Boss_ShotCylinder.M_T1Boss_ShotCylinder"));
	if (!TestNotNull(TEXT("Authored shot material exists"), Settings.ShotMaterial.Get())) return false;
	Line->Initialize(Boss, Socket, Settings);
	auto* Mesh = CastChecked<UStaticMeshComponent>(Line->GetRootComponent());
	auto* Pulse = Cast<UStaticMeshComponent>(Mesh->GetChildComponent(0));
	if (!TestNotNull(TEXT("Dedicated pulse"), Pulse)) return false;
	TestEqual(TEXT("Pulse does not block the trace"), Pulse->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	Line->SetAim(EBossGunAimPhase::Feint, End, 0.52f, 0.92f, TargetRoot);
	TestFalse(TEXT("Feint doesn't start before its cue"), Line->IsVisibleAt(0.5f));
	TestTrue(TEXT("Feint produces an early warning"), Line->IsVisibleAt(0.62f));
	TestFalse(TEXT("Feint clears before the live lock"), Line->IsVisibleAt(0.92f));
	Line->SetAim(EBossGunAimPhase::Tracking, End, 0.f, 2.f, TargetRoot);
	Line->Tick(0.f);
	TestFalse(TEXT("Early preparation keeps the beam hidden"), Mesh->IsVisible());
	TestFalse(TEXT("Beam stays hidden more than 0.5 seconds before the shot"), Line->IsVisibleAt(1.499f));
	TestTrue(TEXT("Beam starts exactly 0.5 seconds before the shot"), Line->IsVisibleAt(1.5f));
	auto* DeckFrame = NewObject<USceneComponent>(Boss);
	DeckFrame->RegisterComponent();
	const FVector LocalRay = (End - Start).GetSafeNormal();
	const float TraceLength = FVector::Distance(Start, End);
	Line->SetLockedAim(DeckFrame, LocalRay, TraceLength, 0.f, 2.f, 2.f);
	Line->Tick(0.f);
	TestFalse(TEXT("Aim lock does not override the visibility deadline"), Mesh->IsVisible());
	TestTrue(TEXT("Final locked preparation is visible"), Line->IsVisibleAt(1.999f));
	Target->AddActorWorldOffset(FVector(0.f, 375.f, 0.f));
	FVector LockedStart, LockedEnd;
	TestTrue(TEXT("Locked ray can resolve after the target moves"), Line->ResolveEndpoints(LockedStart, LockedEnd));
	TestTrue(TEXT("A dodging target cannot pull the locked endpoint"), LockedEnd.Equals(End, 0.01));
	DeckFrame->SetWorldRotation(FRotator(0.f, 60.f, 0.f));
	TestTrue(TEXT("Locked ray still resolves after the ship turns"), Line->ResolveEndpoints(LockedStart, LockedEnd));
	TestTrue(TEXT("Locked ray turns with the deck while originating at the live muzzle"),
		LockedEnd.Equals(LockedStart + DeckFrame->GetComponentTransform().TransformVectorNoScale(LocalRay) * TraceLength, 0.01));
	Target->AddActorWorldOffset(FVector(0.f, -375.f, 0.f));
	Line->ShowShot(Start, End, TargetRoot);
	TestTrue(TEXT("Confirmed firing shows the live beam"), Mesh->IsVisible());
	TestTrue(TEXT("Shot pulse starts near the origin"), Pulse->IsVisible() && Pulse->GetComponentLocation().Equals(Start, 55.));
	Line->SetAim(EBossGunAimPhase::Tracking, End, 0.f, .3f, TargetRoot, NAME_None, .3f);
	TestTrue(TEXT("Next warning restores the endpoint dot after a shot"),
		Pulse->IsVisible() && Pulse->GetComponentLocation().Equals(End, 0.1));
	TestTrue(TEXT("Beam remains while the attack is active"), Line->IsVisibleAt(0.999f));
	Line->SetAim(EBossGunAimPhase::Tracking, End, 0.2f, 0.85f, TargetRoot, NAME_None, 1.2f);
	TestTrue(TEXT("A burst keeps its beam between shots"), Line->IsVisibleAt(1.1f));
	Line->SetAim(EBossGunAimPhase::Tracking, End, 0.2f, 2.4f, TargetRoot, NAME_None, 3.f);
	TestTrue(TEXT("An active attack does not expire the beam after one second"), Line->IsVisibleAt(1.1f));
	// Recovery belongs to the attack and keeps the live beam until completion.
	Line->SetAim(EBossGunAimPhase::Recovery, FVector::ZeroVector, 0.f, 0.35f);
	TestTrue(TEXT("Long recovery keeps the beam beyond the old lifetime"), Line->IsVisibleAt(2.f));
	TestTrue(TEXT("User radius is applied in world units"), FMath::IsNearlyEqual(Line->GetActorScale3D().X * 50.f, 9.f, 0.01f));
	TestTrue(TEXT("Cylinder spans the live endpoints"), FMath::IsNearlyEqual(Line->GetActorScale3D().Z * 100.f, (End - Start).Size(), 0.01));
	TestEqual(TEXT("Cylinder never becomes a damage or cover collider"), Mesh->GetCollisionEnabled(), ECollisionEnabled::NoCollision);
	Boss->AddActorWorldOffset(FVector(140.f, 70.f, 20.f));
	Target->AddActorWorldOffset(FVector(100.f, -20.f, 40.f));
	Target->SetActorRotation(FRotator(0.f, 70.f, 0.f));
	Line->Tick(0.f);
	FVector LiveStart, LiveEnd;
	TestTrue(TEXT("Moved endpoints still resolve"), Line->ResolveEndpoints(LiveStart, LiveEnd));
	TestTrue(TEXT("Start follows the current muzzle rather than the historical shot"), LiveStart.Equals(Boss->GetMesh()->GetSocketLocation(Socket), 0.01));
	TestFalse(TEXT("Muzzle actually moved in this test"), LiveStart.Equals(Start, 0.01));
	TestTrue(TEXT("End follows target-local impact through translation and rotation"),
		LiveEnd.Equals(TargetRoot->GetComponentTransform().TransformPosition(FVector(0.f, 25.f, 10.f)), 0.01));
	TestTrue(TEXT("Cylinder midpoint follows both endpoints"), Line->GetActorLocation().Equals((LiveStart + LiveEnd) * 0.5f, 0.01));
	Line->SetAim(EBossGunAimPhase::Recovery, FVector::ZeroVector, 0.f, 2.f);
	World->Tick(LEVELTICK_All, 0.3f);
	Line->Tick(0.3f);
	TestTrue(TEXT("Beam is still visible immediately before attack completion"), Mesh->IsVisible());
	Line->FinishPresentation(false);
	TestTrue(TEXT("Attack end destroys the presentation immediately"), Line->IsActorBeingDestroyed());
	TestFalse(TEXT("Attack end leaves no visible beam"), Mesh->IsVisible());
	TestFalse(TEXT("Normal completion before one second has no remaining visual tail"), Line->IsVisibleAt(0.3f));
	TestTrue(TEXT("Normal completion does not schedule a delayed lifespan"), Line->GetLifeSpan() == 0.f);
	auto* CloseLine = World->SpawnActor<ABossGunAimLine>();
	CloseLine->Initialize(Boss, Socket, Settings);
	const FVector Direction = DeckFrame->GetForwardVector();
	CloseLine->SetLockedAim(DeckFrame, FVector::ForwardVector, 1000.f, 0.f, 0.2f, 0.2f);
	CloseLine->ShowShot(LiveStart, LiveStart + Direction * 35., TargetRoot);
	Target->AddActorWorldOffset(-Direction * 90.);
	FVector NearStart, NearEnd;
	TestTrue(TEXT("Near afterglow stays on the locked axis when a hit reaction crosses the muzzle"),
		CloseLine->ResolveEndpoints(NearStart, NearEnd) && (NearEnd - NearStart).Equals(Direction * 35., 0.01));
	CloseLine->FinishPresentation();
	auto* CancelledLine = World->SpawnActor<ABossGunAimLine>();
	CancelledLine->Initialize(Boss, Socket, Settings);
	CancelledLine->ShowShot(Start, End);
	auto* CancelledMesh = CancelledLine->FindComponentByClass<UStaticMeshComponent>();
	TestTrue(TEXT("Another committed shot starts visible"), CancelledMesh->IsVisible());
	CancelledLine->FinishPresentation(true);
	TestTrue(TEXT("Cancellation also destroys the presentation immediately"), CancelledLine->IsActorBeingDestroyed());
	TestFalse(TEXT("Cancellation leaves no visible beam"), CancelledMesh->IsVisible());
	auto* InvalidLine = World->SpawnActor<ABossGunAimLine>();
	InvalidLine->Initialize(Boss, Socket, Settings);
	InvalidLine->ShowShot(Start, End, TargetRoot);
	TargetRoot->DestroyComponent();
	InvalidLine->Tick(0.f);
	TestFalse(TEXT("A destroyed endpoint cannot leave a floating stale beam"),
		InvalidLine->FindComponentByClass<UStaticMeshComponent>()->IsVisible());
	InvalidLine->FinishPresentation();
	return !HasAnyErrors();
}
#endif
