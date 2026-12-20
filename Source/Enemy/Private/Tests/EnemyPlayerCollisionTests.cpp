#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "BaseGameplayTags.h"
#include "BasePlayer.h"
#include "BossAI/GunnerBossEnemy.h"
#include "BossAI/ShipBossEnemy.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DeckAI/DeckEnemyCharacterMovementComponent.h"
#include "DeckAI/DeckRangedEnemy.h"
#include "EnemyCharacterMovementComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "MeleeEnemy/MeleeEnemy.h"
#include "Misc/ScopeExit.h"
#include "RangedEnemy/RangedEnemy.h"
#include "ShipAI/EnemyShip.h"
#include "SWCharacterMovementComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyPlayerCollisionDefaults,
	"ArtisticSW.Enemy.PlayerCollision.MovementDefaults",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyPlayerCollisionDefaults::RunTest(const FString& Parameters)
{
	for (const ABaseEnemy* Enemy : TArray<const ABaseEnemy*>{
		GetDefault<ABaseEnemy>(), GetDefault<AMeleeEnemy>(), GetDefault<ARangedEnemy>(),
		GetDefault<ADeckEnemy>(), GetDefault<ADeckRangedEnemy>(), GetDefault<AShipBossEnemy>(),
		GetDefault<AGunnerBossEnemy>() })
	{
		const auto* Movement = Enemy->GetCharacterMovement();
		TestNotNull(Enemy->GetName() + TEXT(" uses common enemy movement"), Cast<UEnemyCharacterMovementComponent>(Movement));
		TestEqual(Enemy->GetName() + TEXT(" retains deck movement where applicable"),
			Cast<UDeckEnemyCharacterMovementComponent>(Movement) != nullptr,
			Enemy->IsA<ADeckEnemy>() || Enemy->IsA<AShipBossEnemy>());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyPlayerCollisionRecovery,
	"ArtisticSW.Enemy.PlayerCollision.CapsuleRecovery",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyPlayerCollisionRecovery::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Collision world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		FlushAsyncLoading();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto AddBlocker = [&](FVector Center, FVector Extent)
	{
		AActor* Actor = World->SpawnActor<AActor>(Spawn);
		auto* Box = NewObject<UBoxComponent>(Actor);
		Actor->SetRootComponent(Box);
		Box->InitBoxExtent(Extent);
		Box->SetWorldLocation(Center);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->RegisterComponent();
		return Box;
	};
	auto* Floor = AddBlocker(FVector(0, 0, -10), FVector(1000, 1000, 10));
	auto* Player = World->SpawnActor<ABasePlayer>(FVector(500, 0, 100), FRotator::ZeroRotator, Spawn);
	auto* Melee = World->SpawnActor<AMeleeEnemy>(FVector(0, 0, 100), FRotator::ZeroRotator, Spawn);
	auto* Deck = World->SpawnActor<ADeckEnemy>(FVector(-500, 0, 100), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Player"), Player) || !TestNotNull(TEXT("Melee"), Melee)
		|| !TestNotNull(TEXT("Deck"), Deck)) return false;
	auto* PlayerMovement = CastChecked<USWCharacterMovementComponent>(Player->GetCharacterMovement());
	PlayerMovement->bRunPhysicsWithNoController = true;
	auto TickPlayer = [&]()
	{
		UActorComponent* Component = PlayerMovement;
		Component->TickComponent(1.f / 60.f, LEVELTICK_All, &Component->PrimaryComponentTick);
	};

	// No world tick or AI input. Drive each real movement component in a deterministic order.
	auto Place = [](ACharacter* Character, double X)
	{
		const double Z = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0;
		Character->SetActorLocation(FVector(X, 0, Z), false, nullptr, ETeleportType::TeleportPhysics);
		Character->GetCharacterMovement()->StopMovementImmediately();
		Character->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	};
	enum class ERecovery { Player, PlayerFirst, Neither, Expired, Enemy };
	auto CheckPair = [&](const TCHAR* Label, ABaseEnemy* Enemy, ACharacter* Other,
		ERecovery Expected, double Depth = 2.0, bool bFalling = false)
	{
		const double RadiusSum = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius()
			+ Other->GetCapsuleComponent()->GetScaledCapsuleRadius();
		Place(Enemy, 0);
		Place(Other, RadiusSum - Depth);
		if (bFalling) Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		const FVector Start = Enemy->GetActorLocation();
		const FVector OtherStart = Other->GetActorLocation();
		const FString Prefix = FString(Label) + TEXT(" ");
		UMovementComponent* Movement = Enemy->GetCharacterMovement();
		FHitResult Hit;
		Movement->MoveUpdatedComponent(FVector::ForwardVector, Enemy->GetActorQuat(), true, &Hit);
		if (!TestTrue(Prefix + TEXT("initial sweep hits the overlapping capsule"),
			Hit.bBlockingHit && Hit.bStartPenetrating && Hit.GetComponent() == Other->GetCapsuleComponent()
			&& Hit.PenetrationDepth > 0.f)) return;

		const FVector Adjustment = Movement->GetPenetrationAdjustment(Hit);
		TestEqual(Prefix + TEXT("only non-player contacts can adjust the enemy"), Adjustment.IsZero(), Other == Player);
		if (Expected == ERecovery::PlayerFirst)
		{
			FHitResult OtherHit;
			PlayerMovement->SafeMoveUpdatedComponent(-FVector::ForwardVector, Player->GetActorQuat(), true, OtherHit);
			TestTrue(Prefix + TEXT("player recovery leaves enemy still"), Start.Equals(Enemy->GetActorLocation()));
			Movement->SafeMoveUpdatedComponent(FVector::ForwardVector, Enemy->GetActorQuat(), true, Hit);
			TestTrue(Prefix + TEXT("ordinary contact blocks"), Hit.IsValidBlockingHit() && Hit.GetComponent() == Player->GetCapsuleComponent());
		}
		else
		{
			if (Expected == ERecovery::Expired)
			{
				if (!TestTrue(Prefix + TEXT("request queued"), PlayerMovement->RequestEnemySeparation(*Enemy))) return;
				PlayerMovement->SeparationRequestFrame -= 2;
			}
			const bool bMoved = Movement->ResolvePenetration(Adjustment, Hit, Enemy->GetActorQuat());
			TestEqual(Prefix + TEXT("recovery return value"), bMoved, Expected == ERecovery::Enemy);
			TestTrue(Prefix + TEXT("enemy never teleports the other pawn"), OtherStart.Equals(Other->GetActorLocation()));
			if (Other == Player)
			{
				TestEqual(Prefix + TEXT("pending separation"), PlayerMovement->PendingSeparationEnemy.Get() == Enemy,
					Expected == ERecovery::Player);
				if (Expected == ERecovery::Player)
				{
					TickPlayer();
					TestTrue(Prefix + TEXT("player moves by depth plus clearance"),
						FVector::Dist2D(Player->GetActorLocation(), OtherStart + FVector(Depth + 0.25, 0, 0)) < 0.01);
					TestTrue(Prefix + TEXT("idle player recovers without horizontal speed"),
						PlayerMovement->Velocity.Size2D() < KINDA_SMALL_NUMBER);
				}
			}
		}
		const FVector Delta = Enemy->GetActorLocation() - Start;
		AddInfo(FString::Printf(TEXT("%sdepth=%.3f enemy=%s other=%s"), *Prefix, Hit.PenetrationDepth,
			*Delta.ToString(), *(Other->GetActorLocation() - OtherStart).ToString()));
		if (Expected != ERecovery::PlayerFirst)
			TestTrue(Prefix + TEXT("expected enemy displacement"), Expected == ERecovery::Enemy ? Delta.X < -1.9 : Delta.IsNearlyZero());
		TestEqual(Prefix + TEXT("capsules separated"),
			FVector::Dist2D(Enemy->GetActorLocation(), Other->GetActorLocation()) >= RadiusSum - 0.01,
			Expected != ERecovery::Neither && Expected != ERecovery::Expired);
	};

	auto CheckExit = [&](const FString& Label)
	{
		const FVector EnemyStart = Melee->GetActorLocation();
		const double RadiusSum = Melee->GetCapsuleComponent()->GetScaledCapsuleRadius()
			+ Player->GetCapsuleComponent()->GetScaledCapsuleRadius();
		for (int32 Frame = 0; Frame < 12; ++Frame)
		{
			Player->AddMovementInput(FVector::ForwardVector, 1.f, true);
			TickPlayer();
		}
		TestTrue(Label + TEXT(" input clears overlap and continues forward"), Player->GetActorLocation().X > RadiusSum + 1.);
		TestTrue(Label + TEXT(" exit leaves enemy still"), EnemyStart.Equals(Melee->GetActorLocation()));
	};
	CheckPair(TEXT("Enemy first"), Melee, Player, ERecovery::Player);
	CheckPair(TEXT("Player first"), Melee, Player, ERecovery::PlayerFirst);
	CheckPair(TEXT("Expired request"), Melee, Player, ERecovery::Expired);
	CheckExit(TEXT("Expired request"));
	CheckPair(TEXT("Airborne enemy"), Melee, Player, ERecovery::Neither, 2.0, true);
	Melee->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	CheckExit(TEXT("Landed enemy"));
	if (auto* ASC = Melee->GetAbilitySystemComponent())
	{
		ASC->AddLooseGameplayTag(State_Attacking);
		CheckPair(TEXT("Attacking enemy"), Melee, Player, ERecovery::Neither);
		ASC->RemoveLooseGameplayTag(State_Attacking);
		CheckExit(TEXT("Ended attack"));
	}
	else AddError(TEXT("Melee enemy missing ability system for attack test"));

	const double EnemyRadius = Melee->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const double PlayerRadius = Player->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const double RadiusSum = EnemyRadius + PlayerRadius;
	CheckPair(TEXT("Deep overlap"), Melee, Player, ERecovery::Neither, 0.4 * FMath::Min(EnemyRadius, PlayerRadius));
	CheckExit(TEXT("Deep overlap"));
	const double WallFace = RadiusSum + PlayerRadius - 1.0;
	auto* Wall = AddBlocker(FVector(WallFace + 10, 0, 150), FVector(10, 200, 150));
	CheckPair(TEXT("Player backed against wall"), Melee, Player, ERecovery::Neither);
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	const FVector BlockedStart = Player->GetActorLocation();
	TestTrue(TEXT("Clear destination allows request"), PlayerMovement->RequestEnemySeparation(*Melee));
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	FVector Destination;
	TestFalse(TEXT("New blocker invalidates pending destination"), PlayerMovement->ConsumeEnemySeparation(Destination));
	TestTrue(TEXT("Rejected request leaves player in place"), Player->GetActorLocation().Equals(BlockedStart));
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CheckExit(TEXT("Wall removed"));
	Floor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	CheckPair(TEXT("Unsupported player"), Melee, Player, ERecovery::Neither);
	Floor->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CheckExit(TEXT("Support restored"));

	Place(Melee, 0);
	const FVector Start = Melee->GetActorLocation();
	UMovementComponent* Movement = Melee->GetCharacterMovement();
	Player->SetActorLocation(Start + FVector::UpVector * (Melee->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()
		+ Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - 2.), false, nullptr, ETeleportType::TeleportPhysics);
	const FVector Above = Player->GetActorLocation();
	FHitResult Vertical;
	Movement->MoveUpdatedComponent(FVector::UpVector, Melee->GetActorQuat(), true, &Vertical);
	if (TestTrue(TEXT("Vertical overlap"), Vertical.bStartPenetrating && Vertical.GetComponent() == Player->GetCapsuleComponent()
		&& Vertical.Normal.Z < -0.9f))
	{
		TestTrue(TEXT("Vertical adjustment zero"), Movement->GetPenetrationAdjustment(Vertical).IsZero());
		// Even a precomputed nonzero vector must not reach base recovery.
		TestFalse(TEXT("Vertical recovery suppressed"), Movement->ResolvePenetration(-FVector::UpVector, Vertical, Melee->GetActorQuat()));
		TestTrue(TEXT("Vertical contact leaves both still"), Start.Equals(Melee->GetActorLocation())
			&& Above.Equals(Player->GetActorLocation()) && !PlayerMovement->PendingSeparationEnemy.IsValid());
	}

	// A wall on the left pushes toward a diagonally placed player. Reproduce the second sweep
	// used by ResolvePenetrationImpl before testing the combined result.
	Place(Player, 500);
	Wall->SetWorldLocation(FVector(-EnemyRadius - 8, 0, 150));
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	FHitResult WallHit;
	Movement->MoveUpdatedComponent(-FVector::ForwardVector, Melee->GetActorQuat(), true, &WallHit);
	if (TestTrue(TEXT("First penetration is wall"), WallHit.bStartPenetrating && WallHit.GetComponent() == Wall))
	{
		const FVector WallAdjustment = Movement->GetPenetrationAdjustment(WallHit);
		TestTrue(TEXT("Wall supplies outward adjustment"), WallAdjustment.X > 1.9);
		Place(Player, 0);
		Player->SetActorLocation(Player->GetActorLocation() + FVector(0.6, 0.8, 0) * (RadiusSum - 2.));
		FHitResult Secondary;
		Movement->MoveUpdatedComponent(WallAdjustment, Melee->GetActorQuat(), true, &Secondary);
		TestTrue(TEXT("Wall correction meets overlapping player"), Secondary.bStartPenetrating
			&& Secondary.GetComponent() == Player->GetCapsuleComponent());
		TestTrue(TEXT("Secondary player adjustment zero"), Movement->GetPenetrationAdjustment(Secondary).IsZero());
		Movement->ResolvePenetration(WallAdjustment, WallHit, Melee->GetActorQuat());
		TestTrue(TEXT("No lateral correction from player"), FMath::IsNearlyZero(Melee->GetActorLocation().Y - Start.Y));
		Place(Player, 500);
		Place(Melee, 0);
		TestTrue(TEXT("Wall alone still resolves"), Movement->ResolvePenetration(WallAdjustment, WallHit, Melee->GetActorQuat())
			&& Melee->GetActorLocation().X > 1.9);
	}
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Place(Melee, -500);
	CheckPair(TEXT("Deck enemy first"), Deck, Player, ERecovery::Player, 4.);
	CheckPair(TEXT("Deck player first"), Deck, Player, ERecovery::PlayerFirst, 4.);
	Wall->SetWorldLocation(FVector(Deck->GetCapsuleComponent()->GetScaledCapsuleRadius() + 2. * PlayerRadius + 9., 0, 150));
	Wall->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CheckPair(TEXT("Deck blocked player"), Deck, Player, ERecovery::Neither, 4.);
	Wall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Place(Player, 500);
	CheckPair(TEXT("Enemy against enemy"), Deck, Melee, ERecovery::Enemy);

	// A narrow pocket has one open side. Ordinary blocking must leave the choice to the player.
	Place(Player, 0);
	Place(Melee, RadiusSum + 1.);
	Place(Deck, -(Deck->GetCapsuleComponent()->GetScaledCapsuleRadius() + PlayerRadius + 1.));
	AddBlocker(FVector(0, -PlayerRadius - 11., 150), FVector(200, 10, 150));
	const FVector MeleeStart = Melee->GetActorLocation();
	const FVector DeckStart = Deck->GetActorLocation();
	for (int32 Frame = 0; Frame < 12; ++Frame)
	{
		Player->AddMovementInput(FVector::ForwardVector, 1.f, true);
		TickPlayer();
	}
	TestTrue(TEXT("Ordinary pressure stays blocked without automatic escape"),
		Player->GetActorLocation().Size2D() <= 1.1 && !PlayerMovement->PendingSeparationEnemy.IsValid());
	for (int32 Frame = 0; Frame < 12; ++Frame)
	{
		Player->AddMovementInput(FVector::RightVector, 1.f, true);
		TickPlayer();
	}
	TestTrue(TEXT("Player can choose the open side"), Player->GetActorLocation().Y > 1.);
	TestTrue(TEXT("Neither enemy is displaced by player input"),
		MeleeStart.Equals(Melee->GetActorLocation()) && DeckStart.Equals(Deck->GetActorLocation()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FEnemyPlayerDeckFollow,
	"ArtisticSW.Enemy.PlayerCollision.DeckBaseFollow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FEnemyPlayerDeckFollow::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	if (!TestNotNull(TEXT("Deck collision world"), World)) return false;
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		FlushAsyncLoading();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector HullStart(0, 0, -10000);
	auto* Ship = World->SpawnActor<AEnemyShip>(HullStart, FRotator::ZeroRotator, Spawn);
	auto* OtherShip = World->SpawnActor<AEnemyShip>(HullStart - FVector(0, 0, 10000), FRotator::ZeroRotator, Spawn);
	auto* Enemy = World->SpawnActor<ADeckEnemy>(FVector(0, 0, 100), FRotator::ZeroRotator, Spawn);
	auto* Player = World->SpawnActor<ABasePlayer>(FVector(300, 0, 100), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Ship"), Ship) || !TestNotNull(TEXT("Second ship"), OtherShip)
		|| !TestNotNull(TEXT("Enemy"), Enemy) || !TestNotNull(TEXT("Player"), Player)) return false;
	Ship->BuoyancyRoot->SetSimulatePhysics(false);
	OtherShip->BuoyancyRoot->SetSimulatePhysics(false);

	// Use separate mobile components on one hull, isolated from the ship's authored geometry.
	auto MakeBase = [](AEnemyShip* Owner, double Z)
	{
		auto* Box = NewObject<UBoxComponent>(Owner);
		Box->SetupAttachment(Owner->GetRootComponent());
		Box->SetRelativeLocation(FVector(0, 0, Z - Owner->GetActorLocation().Z));
		Box->InitBoxExtent(FVector(500, 500, 5));
		Box->SetCollisionProfileName(TEXT("BlockAllDynamic"));
		Box->RegisterComponent();
		return Box;
	};
	auto* EnemyBase = MakeBase(Ship, -15);
	auto* PlayerBase = MakeBase(Ship, -5);
	auto* ForeignBase = MakeBase(OtherShip, -25);
	auto* EnemyBody = Enemy->GetCapsuleComponent();
	auto* PlayerBody = Player->GetCapsuleComponent();
	EnemyBody->IgnoreComponentWhenMoving(ForeignBase, true);
	const auto OriginalIgnores = EnemyBody->CopyArrayOfMoveIgnoreComponents();
	const double Radius = EnemyBody->GetScaledCapsuleRadius();
	const double RadiusSum = Radius + PlayerBody->GetScaledCapsuleRadius();
	constexpr double Gap = 3.0;
	constexpr float Dt = 1.f / 60.f;
	const FVector Shift(20, 0, 0);

	// A thin post on the enemy's flank intersects only the second part of the hull displacement.
	auto* PostOwner = World->SpawnActor<AActor>(Spawn);
	auto* Post = NewObject<UBoxComponent>(PostOwner);
	PostOwner->SetRootComponent(Post);
	Post->InitBoxExtent(FVector(1, 1, 100));
	Post->SetWorldLocation(FVector(0.6 * Radius + 11, 0.8 * Radius + 1, 100));
	Post->SetCollisionProfileName(TEXT("BlockAll"));
	Post->RegisterComponent();

	auto SetUp = [](ACharacter* Pawn, UPrimitiveComponent* Base, double X)
	{
		Pawn->SetActorLocation(FVector(X, 0, Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2),
			false, nullptr, ETeleportType::TeleportPhysics);
		Pawn->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		FMovementBaseInterfaceData BaseData(Base);
		Pawn->SetBase(&BaseData);
		Pawn->GetCharacterMovement()->SaveBaseLocation();
	};
	enum class ECase { EnemyFirst, PlayerFirst, ForeignShip, Airborne, SecondBlocker, PlayerBlocked };
	auto RunCase = [&](const FString& Label, ECase Case)
	{
		Ship->SetActorLocation(HullStart, false, nullptr, ETeleportType::TeleportPhysics);
		Post->SetCollisionEnabled(Case == ECase::SecondBlocker || Case == ECase::PlayerBlocked
			? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
		SetUp(Enemy, EnemyBase, 0);
		SetUp(Player, Case == ECase::ForeignShip ? ForeignBase : PlayerBase, RadiusSum + Gap);
		if (Case == ECase::Airborne) Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		const FVector EnemyStart = Enemy->GetActorLocation();
		const FVector PlayerStart = Player->GetActorLocation();
		if (Case == ECase::PlayerBlocked)
			Post->SetWorldLocation(PlayerStart + FVector(PlayerBody->GetScaledCapsuleRadius() + 10, 0, 0));
		Ship->SetActorLocation(HullStart + Shift, false, nullptr, ETeleportType::TeleportPhysics);
		if (Case == ECase::PlayerFirst) Player->GetCharacterMovement()->UpdateBasedMovement(Dt);
		const FVector BeforeFollow = Player->GetActorLocation();
		Enemy->GetCharacterMovement()->UpdateBasedMovement(Dt);
		const FVector Delta = Enemy->GetActorLocation() - EnemyStart;
		AddInfo(Label + TEXT(" enemy delta ") + Delta.ToString());
		TestTrue(Label + TEXT(" leaves player position alone"), Player->GetActorLocation().Equals(BeforeFollow));
		TestTrue(Label + TEXT(" preserves ignore list"), OriginalIgnores == EnemyBody->CopyArrayOfMoveIgnoreComponents());
		if (Case == ECase::ForeignShip || Case == ECase::Airborne || Case == ECase::PlayerBlocked)
		{
			TestTrue(Label + TEXT(" stops at player"), Delta.X > 0 && Delta.X <= Gap + 0.1);
			return;
		}
		if (Case == ECase::SecondBlocker)
		{
			// Replay with ordinary sweeps. UE pulls each hit back by a distance that depends
			// on sweep length, so the remaining sweep must start at the first actual stop.
			Enemy->SetActorLocation(EnemyStart, false, nullptr, ETeleportType::TeleportPhysics);
			FHitResult FirstHit;
			Enemy->GetCharacterMovement()->MoveUpdatedComponent(Shift, Enemy->GetActorQuat(), true, &FirstHit);
			if (!TestTrue(Label + TEXT(" first sweep hits player"),
				FirstHit.IsValidBlockingHit() && FirstHit.GetComponent() == PlayerBody)) return;
			const FVector FirstStop = Enemy->GetActorLocation() - EnemyStart;
			Player->SetActorLocation(PlayerStart + Shift, false, nullptr, ETeleportType::TeleportPhysics);
			FHitResult PostHit;
			Enemy->GetCharacterMovement()->MoveUpdatedComponent(Shift - FirstStop, Enemy->GetActorQuat(), true, &PostHit);
			const FVector PostStop = Enemy->GetActorLocation() - EnemyStart;
			TestTrue(Label + TEXT(" remaining sweep hits post"), PostHit.IsValidBlockingHit() && PostHit.GetComponent() == Post);
			TestTrue(Label + TEXT(" retry advances past first stop without reaching target"), Delta.X > FirstStop.X && Delta.X < Shift.X);
			TestTrue(Label + TEXT(" retry matches post sweep"), Delta.Equals(PostStop, 0.01));
			return;
		}
		TestTrue(Label + TEXT(" follows exactly once"), Delta.Equals(Shift, 0.01));
		if (Case == ECase::EnemyFirst) Player->GetCharacterMovement()->UpdateBasedMovement(Dt);
		TestTrue(Label + TEXT(" player completes own base move"), Player->GetActorLocation().Equals(PlayerStart + Shift, 0.01));
		FHitResult Hit;
		Enemy->GetCharacterMovement()->MoveUpdatedComponent(Shift, Enemy->GetActorQuat(), true, &Hit);
		TestTrue(Label + TEXT(" ordinary sweep blocks on player again"),
			Hit.IsValidBlockingHit() && Hit.GetComponent() == PlayerBody);
	};
	RunCase(TEXT("Same ship enemy first"), ECase::EnemyFirst);
	RunCase(TEXT("Same ship player first"), ECase::PlayerFirst);
	RunCase(TEXT("Different ship"), ECase::ForeignShip);
	RunCase(TEXT("Airborne player"), ECase::Airborne);
	RunCase(TEXT("Second blocker"), ECase::SecondBlocker);
	RunCase(TEXT("Blocked player path"), ECase::PlayerBlocked);

	// The walkable deck belongs to an APawn (AShip). It must still support separation.
	Post->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PlayerBase->SetCollisionProfileName(TEXT("ShipDeck"));
	SetUp(Enemy, EnemyBase, 0);
	SetUp(Player, PlayerBase, RadiusSum - 2.0);
	const FVector EnemyStart = Enemy->GetActorLocation();
	const FVector PlayerStart = Player->GetActorLocation();
	auto* PlayerMovement = Cast<USWCharacterMovementComponent>(Player->GetCharacterMovement());
	if (!TestNotNull(TEXT("Deck player movement"), PlayerMovement)) return false;
	FHitResult Hit;
	Enemy->GetCharacterMovement()->SafeMoveUpdatedComponent(FVector::ForwardVector, Enemy->GetActorQuat(), true, Hit);
	TestTrue(TEXT("Deck sweep starts inside player capsule"),
		Hit.bStartPenetrating && Hit.bBlockingHit && Hit.GetComponent() == PlayerBody);
	TestTrue(TEXT("Deck enemy stays put during overlap"), EnemyStart.Equals(Enemy->GetActorLocation()));
	TestTrue(TEXT("Deck player waits for own movement update"), PlayerStart.Equals(Player->GetActorLocation()));
	FVector Destination;
	if (!TestTrue(TEXT("Deck player receives separation request"), PlayerMovement->ConsumeEnemySeparation(Destination)))
		return false;
	TestTrue(TEXT("Deck separation clears overlap horizontally"), Destination.Equals(PlayerStart + FVector(2.25, 0, 0), 0.01));
	FHitResult FloorHit;
	FCollisionQueryParams FloorQuery(SCENE_QUERY_STAT(DeckSeparationSupport), false, Player);
	TestTrue(TEXT("Separation destination supported by player's ship deck"),
		World->LineTraceSingleByChannel(FloorHit, Destination,
			Destination - FVector::UpVector * (PlayerBody->GetScaledCapsuleHalfHeight() + 5),
			PlayerBody->GetCollisionObjectType(), FloorQuery)
		&& FloorHit.GetComponent() == PlayerBase && PlayerMovement->IsWalkable(FloorHit));
	return true;
}

#endif
