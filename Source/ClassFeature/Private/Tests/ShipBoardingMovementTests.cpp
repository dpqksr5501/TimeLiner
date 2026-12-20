#if WITH_DEV_AUTOMATION_TESTS

#include "BasePlayer.h"
#include "CollisionChannels.h"
#include "Components/CapsuleComponent.h"
#include "Components/ChildActorComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InteractableComponent.h"
#include "Misc/AutomationTest.h"
#include "Movement/SWMoverWalkingMode.h"
#include "MoverSimulationTypes.h"
#include "MoveLibrary/FloorQueryUtils.h"
#include "MoveLibrary/MoverBlackboard.h"
#include "PlayerLifeTestWorld.h"
#include "Ship.h"
#include "ShipBoardingPoint.h"
#include "SwimmingComponent.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FShipBoardingMovementTest,
	"ArtisticSW.Interaction.ShipBoarding.Swimmer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FShipBoardingMovementTest::RunTest(const FString&)
{
	PlayerLifeTests::FWorld Fixture;
	ABasePlayer* Player = Fixture.SpawnLife().Player;
	AShip* Ship = Fixture.World->SpawnActor<AShip>();
	AShipBoardingPoint* Point = Fixture.World->SpawnActor<AShipBoardingPoint>();
	if (!Player || !Ship || !Point) return false;
	Ship->BuoyancyRoot->SetSimulatePhysics(false);
	Ship->SetActorLocation(FVector(2000, 0, 0));
	Point->AttachToActor(Ship, FAttachmentTransformRules::KeepWorldTransform);
	Player->DispatchBeginPlay();
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Custom, uint8(ECustomMovementMode::CMOVE_Swimming));
	TestTrue(TEXT("Fixture is swimming"), Player->GetSwimmingComponent()->IsCustomSwimming());

	const FVector Origin = Player->GetActorLocation();
	Point->SetActorLocation(Origin + FVector(0, 175, 375));
	TArray<FHitResult> Hits;
	auto SelectsPoint = [&]()
	{
		return Player->PerformInteractTrace(Hits) && Hits.Num() == 1
			&& Hits[0].GetComponent() == Point->GetActiveBoardingInteractable();
	};
	TestTrue(TEXT("A swimmer alongside the ladder can board without turning"), SelectsPoint());
	Ship->GetHelmInteractable()->SetWorldLocation(Origin + FVector(60, 0, 0));
	Point->SetActorLocation(Origin + FVector(160, 0, 375));
	TestTrue(TEXT("A nearby helm cannot mask the raised boarding point while swimming"), SelectsPoint());
	Ship->GetHelmInteractable()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Point->SetActorLocation(Origin + FVector(500, 0, 375));
	TestFalse(TEXT("Vertical wave allowance does not extend horizontal reach"), SelectsPoint());
	Point->SetActorLocation(Origin + FVector(160, 0, 375));
	Ship->SetActorEnableCollision(false);
	TestFalse(TEXT("Disabled owner cannot offer boarding via its child"), SelectsPoint());
	Ship->SetActorEnableCollision(true);
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	TestFalse(TEXT("Dry players do not receive the vertical extension"), SelectsPoint());
	Point->SetActorLocation(Origin + FVector(100, 0, 0));
	Point->GetBoardingInteractable()->SetCollisionResponseToChannel(ECC_Interactable, ECR_Overlap);
	TestTrue(TEXT("Overlap-only prompts are actionable"), SelectsPoint());
	return !HasAnyErrors();
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FShipArrivalTest,
	"ArtisticSW.Interaction.ShipBoarding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FShipArrivalTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	Names.Add(TEXT("PlayerDeck"));
	Commands.Add(TEXT("/Game/Blueprints/Ship/Blueprints/BP_PlayerShip_Kelvin.BP_PlayerShip_Kelvin_C"));
	Names.Add(TEXT("EnemyDeck"));
	Commands.Add(TEXT("/Game/Blueprints/Ship/Enemy_Ship/Blueprints/BP_EnemyShip.BP_EnemyShip_C"));
}

bool FShipArrivalTest::RunTest(const FString& ClassPath)
{
	PlayerLifeTests::FWorld Fixture;
	Fixture.World->SetAllowDeferredPhysicsStateCreation(false);
	// Enemy ship BeginPlay also prepares the deck crew and its blackboards.
	if (!TestNotNull(TEXT("Deck crew AI system"), Fixture.World->CreateAISystem())) return false;
	UClass* ShipClass = LoadClass<AShip>(nullptr, *ClassPath);
	if (!TestNotNull(TEXT("Ship blueprint"), ShipClass)) return false;
#if WITH_EDITOR
	// This world performs queries immediately without an editor tick to finish async mesh compilation.
	const auto* Defaults = ShipClass->GetDefaultObject<AShip>();
	UStaticMesh* Meshes[] = {Defaults->GetDeckMeshSimple()->GetStaticMesh(), Defaults->GetDeckMeshComplex()->GetStaticMesh(),
		Defaults->BuoyancyRoot->GetStaticMesh()};
	if (!TestNotNull(TEXT("Simple deck"), Meshes[0]) || !TestNotNull(TEXT("Complex deck"), Meshes[1])) return false;
	if (!TestNotNull(TEXT("Physics hull"), Meshes[2])) return false;
	FStaticMeshCompilingManager::Get().FinishCompilation(Meshes);
#endif
	AShip* Ship = Fixture.World->SpawnActor<AShip>(ShipClass, FVector::ZeroVector, FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Ship"), Ship)) return false;
	Ship->DispatchBeginPlay();
	TestTrue(TEXT("The active blueprint hull participates in physics"),
		Ship->BuoyancyRoot->HasValidPhysicsState() && Ship->BuoyancyRoot->IsPhysicsCollisionEnabled());
	TestEqual(TEXT("Physics hull uses the ship channel"), Ship->BuoyancyRoot->GetCollisionObjectType(), ECC_ShipHull);
	TestEqual(TEXT("Ships block each other before combat"), Ship->BuoyancyRoot->GetCollisionResponseToChannel(ECC_ShipHull), ECR_Block);
	Ship->BuoyancyRoot->SetSimulatePhysics(false);
	for (UStaticMeshComponent* Deck : {Ship->GetDeckMeshSimple(), Ship->GetDeckMeshComplex()})
	{
		TestTrue(TEXT("Deck has a physics state before the first query"), Deck->HasValidPhysicsState());
		TestEqual(TEXT("Deck retains its structural profile"), Deck->GetCollisionProfileName(), FName(TEXT("ShipDeck")));
		TestEqual(TEXT("Deck blocks players"), Deck->GetCollisionResponseToChannel(ECC_Pawn), ECR_Block);
	}
	// Exercise the actual Blueprint collision through the production Mover, not just a ray against the ramp.
	int32 RampCount = 0;
	for (UStaticMeshComponent* Ramp : TInlineComponentArray<UStaticMeshComponent*>(Ship))
	{
		if (Ramp->GetFName() != TEXT("Stair_Front") && Ramp->GetFName() != TEXT("Stair_Back")) continue;
		++RampCount;
		const FVector Center = Ramp->GetRelativeLocation();
		const FSWPlayerGaitSpeeds Speeds;
		struct FWalkCase { float Speed; float Hz; float Roll; };
		for (const FWalkCase Case : {FWalkCase{Speeds.Walk, 60, 0}, FWalkCase{Speeds.Run, 60, -5}, FWalkCase{Speeds.Sprint, 30, 4}, FWalkCase{Speeds.Sprint, 30, -5}})
		{
			Ship->SetActorRotation(FRotator(0, 0, Case.Roll), ETeleportType::TeleportPhysics);
			const FTransform DeckTransform = Ship->GetActorTransform();
			const FVector Foot = DeckTransform.TransformPosition(Center - FVector(0, 166, 0));
			FHitResult Ground;
			Fixture.World->LineTraceSingleByChannel(Ground, Foot, Foot - FVector(0, 0, 250), ECC_Pawn);
			if (!TestTrue(TEXT("Stair has a lower approach"), Ground.IsValidBlockingHit())) continue;

			ACharacter* Walker = Fixture.World->SpawnActor<ACharacter>(FVector(-5000, 0, 0), FRotator::ZeroRotator);
			auto* Capsule = Walker->GetCapsuleComponent();
			Capsule->SetCapsuleSize(35.f, 90.f);
			auto* StairMover = NewObject<USWPlayerMoverComponent>(Walker);
			StairMover->RegisterComponent();
			StairMover->SetUpdatedComponent(Capsule);
			Walker->DispatchBeginPlay();
			const FVector Start = Ground.Location + FVector(0, 0, 92.15);
			Walker->SetActorLocation(Start, false, nullptr, ETeleportType::TeleportPhysics);
			auto* Mode = StairMover->FindMode_Mutable<USWMoverWalkingMode>(DefaultModeNames::Walking);
			FSimulationTickParams Move;
			Move.MovingComps.SetFrom(StairMover);
			Move.SimBlackboard = StairMover->GetSimBlackboard_Mutable();
			Move.TimeStep.StepMs = 1000.f / Case.Hz;
			if (!TestNotNull(TEXT("Stair walking mode"), Mode)) return false;
			Move.StartState.SyncState.MovementMode = DefaultModeNames::Walking;
			auto& Initial = Move.StartState.SyncState.SyncStateCollection.FindOrAddMutableDataByType<FMoverDefaultSyncState>();
			Initial.SetTransforms_WorldSpace(Start, FRotator::ZeroRotator, FVector::ZeroVector, FVector::ZeroVector, Ground.GetComponent());
			FFloorCheckResult Base;
			Base.SetFromSweep(Ground, 2.15f, true);
			StairMover->GetSimBlackboard_Mutable()->Set(CommonBlackboard::LastFloorResult, Base);
			for (int32 Sign : {1, -1})
			{
				Move.ProposedMove.LinearVelocity = FVector(0, Sign * Case.Speed, 0);
				for (int32 Step = 0; Step < 195; ++Step)
				{
					Move.TimeStep.BaseSimTimeMs += Move.TimeStep.StepMs;
					FMoverTickEndData End;
					End.SyncState = Move.StartState.SyncState;
					Mode->SimulationTick_Implementation(Move, End);
					Move.StartState.SyncState = End.SyncState;
					const FVector Position = DeckTransform.InverseTransformPosition(Walker->GetActorLocation());
					if (!TestTrue(*FString::Printf(TEXT("Stays grounded on %s speed %.0f step %d at %s"), *Ramp->GetName(), Case.Speed, Step, *Position.ToString()),
						End.MovementEndState.NextModeName.IsNone())) break;
					if ((Sign > 0 && Position.Y > Center.Y + 141) || (Sign < 0 && Position.Y < Center.Y - 159)) break;
				}
				const FVector EndLocation = DeckTransform.InverseTransformPosition(Walker->GetActorLocation());
				const bool bArrived = Sign > 0 ? EndLocation.Z > 750 && EndLocation.Y > Center.Y + 140
					: FMath::Abs(EndLocation.Z - DeckTransform.InverseTransformPosition(Start).Z) < 8 && EndLocation.Y < Center.Y - 158;
				if (!TestTrue(*FString::Printf(TEXT("Traverse %s sign %d from %s ended %s"), *Ramp->GetName(), Sign, *Start.ToString(), *EndLocation.ToString()), bArrived)) break;
			}
			Walker->Destroy();
		}
		Ship->SetActorRotation(FRotator::ZeroRotator, ETeleportType::TeleportPhysics);
	}
	TestEqual(TEXT("Authored walk ramps"), RampCount, ClassPath.Contains(TEXT("BP_PlayerShip_Kelvin")) ? 2 : 1);
	// Do not fill the cabin while closing gaps below its floor.
	for (int32 X : {-500, 800, 1050})
	{
		FHitResult Floor;
		Fixture.World->LineTraceSingleByChannel(Floor, FVector(X, 0, 250), FVector(X, 0, -200), ECC_Pawn);
		TestTrue(TEXT("Lower cabin has its original floor above the keel"),
			Floor.IsValidBlockingHit() && Floor.GetActor() == Ship && Floor.Location.Z > 30
			&& (Floor.GetComponent() == Ship->GetDeckMeshSimple() || Floor.GetComponent() == Ship->GetDeckMeshComplex()));
	}
	ABasePlayer* Swimmer = Fixture.SpawnLife().Player;
	if (!TestNotNull(TEXT("Swimmer"), Swimmer)) return false;
	Swimmer->DispatchBeginPlay();
	Swimmer->GetCharacterMovement()->SetMovementMode(MOVE_Custom, uint8(ECustomMovementMode::CMOVE_Swimming));
	TArray<IInteractable*> Points;
	TSet<int32> Sides;
	for (const UChildActorComponent* Slot : TInlineComponentArray<UChildActorComponent*>(Ship))
	{
		if (const auto* Point = Cast<AShipBoardingPoint>(Slot->GetChildActor()))
		{
			auto* Shape = Point->GetActiveBoardingInteractable();
			auto* BoardingInteraction = Cast<IInteractable>(Shape);
			if (!TestNotNull(TEXT("Boarding interaction"), BoardingInteraction)) return false;
			Points.Add(BoardingInteraction);
			const int32 Side = Shape->Bounds.Origin.Y < 0 ? -1 : 1;
			Sides.Add(Side);
			TestTrue(TEXT("Same side capsule as the player ship"), Shape->IsA<UCapsuleComponent>()
				&& Shape->Bounds.Origin.Equals(FVector(100, Side * 650, 200), .1)
				&& Shape->Bounds.BoxExtent.Equals(FVector(1100, 130, 130), .1));
			AddInfo(FString::Printf(TEXT("Boarding shape %s center %s extent %s"), *Shape->GetName(),
				*Shape->Bounds.Origin.ToString(), *Shape->Bounds.BoxExtent.ToString()));
			TestTrue(TEXT("Ship accepts its boarding child"), Point->IsWithinSeaBoardingReach(Shape, Shape->Bounds.Origin, 130.f));
			// Include both narrow ends and the waterline heights where sustained
			// forward swimming previously crossed the centerline in Lvl_CY.
			for (const FCollisionShape& Capsule : {FCollisionShape::MakeCapsule(35.f, 90.f), FCollisionShape::MakeCapsule(42.f, 96.f)})
			{
				for (int32 X : {-950, -820, -550, 100, 720, 850, 1050, 1150})
				{
					for (int32 Height = -150; Height <= 300; Height += 50)
					{
						const FVector End(X, 0, Height);
						const FVector Start = End + FVector(0, Side * 1500, 0);
						FHitResult Hull;
						Fixture.World->SweepSingleByChannel(Hull, Start, End, FQuat::Identity, ECC_Pawn,
							Capsule);
						const FString Sample = FString::Printf(TEXT("X=%d Side=%d Z=%d R=%.0f"), X, Side, Height, Capsule.GetCapsuleRadius());
						TestTrue(*FString::Printf(TEXT("Swimmer stops outside the hull %s"), *Sample),
							Hull.IsValidBlockingHit() && Hull.GetActor() == Ship && Hull.Location.Y * Side > 0);
						Swimmer->SetActorLocation(Hull.Location, false, nullptr, ETeleportType::TeleportPhysics);
						TArray<FHitResult> Targets;
						TestTrue(*FString::Printf(TEXT("Correct boarding side at contact %s"), *Sample),
							Swimmer->PerformInteractTrace(Targets) && Targets.Num() == 1 && Targets[0].GetActor() == Point);
						Swimmer->SetActorLocation(FVector(4000, 0, 0), false, nullptr, ETeleportType::TeleportPhysics);
					}
				}
			}
		}
	}
	if (!TestEqual(TEXT("Exactly two boarding points"), Points.Num(), 2)) return false;
	TestEqual(TEXT("One point per side"), Sides.Num(), 2);
	const FVector Arrival = Ship->GetBoardingArrivalPoint()->GetComponentLocation();
	TestTrue(TEXT("Shared upper deck arrival"), Arrival.Equals(FVector(0, 0, 840), .1));
	AddInfo(FString::Printf(TEXT("Authored arrival %s"), *Arrival.ToString()));
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FVector Start(-4000, Index * 200, 0);
		ACharacter* Character = Fixture.World->SpawnActor<ACharacter>(Start, FRotator::ZeroRotator);
		if (!TestNotNull(TEXT("Boarding character"), Character)) return false;
		Points[Index]->Interact(Character);
		const FVector Location = Character->GetActorLocation();
		FFindFloorResult Floor;
		Character->GetCharacterMovement()->ComputeFloorDist(Location, 40.f, 40.f, Floor,
			Character->GetCapsuleComponent()->GetScaledCapsuleRadius());
		AddInfo(FString::Printf(TEXT("Boarded %s floor %s dist %.1f walkable %d"), *Location.ToString(),
			*GetNameSafe(Floor.HitResult.GetComponent()), Floor.FloorDist, Floor.IsWalkableFloor()));
		TestTrue(TEXT("Each arrival has a walkable deck immediately below the capsule"),
			Floor.IsWalkableFloor() && Floor.HitResult.GetActor() == Ship && Floor.FloorDist >= 0.f && Floor.FloorDist < 5.f);
	}

	ACharacter* Passenger = Fixture.World->SpawnActor<ACharacter>(FVector(-4000, 500, 0), FRotator::ZeroRotator);
	if (!TestNotNull(TEXT("Mover passenger"), Passenger)) return false;
	auto* Mover = NewObject<USWPlayerMoverComponent>(Passenger);
	Mover->RegisterComponent();
	Mover->SetUpdatedComponent(Passenger->GetCapsuleComponent());
	Passenger->DispatchBeginPlay();
	if (!TestNotNull(TEXT("Mover simulation"), Mover->GetSimBlackboard_Mutable())) return false;
	FApplyMovementEffectParams Params{};
	Params.UpdatedPrimitive = Passenger->GetCapsuleComponent();
	Params.UpdatedComponent = Params.UpdatedPrimitive;
	Params.MoverComp = Mover;
	FSWMoverMountEffect Effect;
	Effect.TargetFrame = Ship->GetBoardingArrivalPoint();
	Effect.WorldTarget = Effect.TargetFrame->GetComponentTransform();
	Ship->SetActorLocationAndRotation(FVector(300, 400, 100), FRotator(2, 35, 5), false, nullptr, ETeleportType::TeleportPhysics);
	FMoverSyncState Output;
	if (!TestTrue(TEXT("Queued boarding resolves against the moved ship"), Effect.ApplyMovementEffect(Params, Output))) return false;
	const auto* Sync = Output.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	FFloorCheckResult Floor;
	TestTrue(TEXT("Mover starts walking upright on the new deck with matching floor and base"),
		Sync && Output.MovementMode == DefaultModeNames::Walking
		&& Passenger->GetActorUpVector().Equals(FVector::UpVector, 0.001)
		&& Mover->GetSimBlackboard_Mutable()->TryGet(CommonBlackboard::LastFloorResult, Floor)
		&& Floor.IsWalkableFloor() && Floor.HitResult.GetActor() == Ship
		&& Sync->GetMovementBase() == Floor.HitResult.GetComponent()
		&& Sync->GetLocation_WorldSpace().Equals(Passenger->GetActorLocation(), .1));

	auto* Walking = Mover->FindMode_Mutable<USWMoverWalkingMode>(DefaultModeNames::Walking);
	if (!TestNotNull(TEXT("Production walking mode"), Walking)) return false;
	const FVector WalkStart = Ship->GetActorTransform().InverseTransformPosition(Passenger->GetActorLocation());
	FSimulationTickParams Tick;
	Tick.MovingComps.SetFrom(Mover);
	Tick.SimBlackboard = Mover->GetSimBlackboard_Mutable();
	Tick.TimeStep.StepMs = 1000.f / 60.f;
	Tick.ProposedMove.LinearVelocity = Ship->GetActorForwardVector().GetSafeNormal2D() * 180.f;
	for (int32 Step = 0; Step < 30; ++Step)
	{
		Ship->AddActorWorldOffset(FVector(2, 0, 0.5), false, nullptr, ETeleportType::TeleportPhysics);
		Tick.TimeStep.BaseSimTimeMs = Step * Tick.TimeStep.StepMs;
		Tick.StartState.SyncState = Output;
		FMoverTickEndData End;
		End.SyncState = Output;
		Walking->SimulationTick_Implementation(Tick, End);
		const auto* State = End.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
		if (!TestTrue(TEXT("Walking keeps the moving deck as its base"),
			State && State->GetMovementBase() && State->GetMovementBase()->GetOwner() == Ship
			&& End.MovementEndState.NextModeName.IsNone())) return false;
		Output = End.SyncState;
	}
	const FVector Travel = Ship->GetActorTransform().InverseTransformPosition(Passenger->GetActorLocation()) - WalkStart;
	AddInfo(FString::Printf(TEXT("Deck-relative walk in 30 steps %s"), *Travel.ToString()));
	TestTrue(TEXT("Passenger advances relative to the moving deck without sinking"), Travel.X > 80 && FMath::Abs(Travel.Z) < 5);

	const FVector Before = Passenger->GetActorLocation();
	// The long horizontal capsule's world bounds include empty corners when the ship turns.
	for (const UChildActorComponent* Slot : TInlineComponentArray<UChildActorComponent*>(Ship))
	{
		if (const auto* Point = Cast<AShipBoardingPoint>(Slot->GetChildActor()))
		{
			auto* Shape = Point->GetActiveBoardingInteractable();
			const FVector Corner = Shape->Bounds.Origin + Shape->Bounds.BoxExtent * FVector(.9, -.9, 0);
			TestFalse(TEXT("Rotated empty bounds corners are outside boarding reach"),
				Point->IsWithinSeaBoardingReach(Shape, Corner, 225.f));
		}
	}
	Ship->SetActorEnableCollision(false);
	TestFalse(TEXT("A disabled ship cannot complete a pending boarding"), Effect.ApplyMovementEffect(Params, Output));
	TestTrue(TEXT("Rejected arrival preserves position"), Passenger->GetActorLocation().Equals(Before));
	return !HasAnyErrors();
}
#endif
