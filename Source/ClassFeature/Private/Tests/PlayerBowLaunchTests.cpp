#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Movement/SWMovementBase.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "BaseAttributeSet.h"
#include "BaseCharacter.h"
#include "BaseGameplayTags.h"
#include "Combat/PlayerAimComponent.h"
#include "Combat/PlayerBowAimResolver.h"
#include "Components/CapsuleComponent.h"
#include "Components/CombatHurtboxComponent.h"
#include "Item/Projectiles/ArrowCollisionQuery.h"
#include "Item/Projectiles/ProjectileShotPreparation.h"
#include "Combat/PlayerBowShotPreparation.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "GASCombatLibrary.h"
#include "Item/Projectiles/PlayerArrowProjectile.h"
#include "Settings_Item.h"
#include "Ship.h"
#include "UObject/UnrealType.h"

namespace PlayerBowLaunchTests
{
	struct FWorldScope
	{
		TGuardValue<TSoftObjectPtr<UDataTable>> CraftingGuard{GetMutableDefault<USettings_Item>()->CraftingRecipeDataTable, {}};
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		FWorldScope() { GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World); }
		~FWorldScope() { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); }

		AShip* MakeShip()
		{
			AShip* Ship = World->SpawnActor<AShip>();
			if (!Ship) return nullptr;
			Ship->BuoyancyRoot->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Ship->BuoyancyRoot->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
			Ship->BuoyancyRoot->SetSimulatePhysics(true);
			Ship->SetActorLocation(FVector(10000, 10000, 1000));
			return Ship;
		}
	};

	FProjectileShotInput MakeInput(const FVector& Muzzle)
	{
		FProjectileShotInput Input;
		Input.ShotId = FGuid::NewGuid();
		Input.MuzzleTransform = FTransform(FRotator(17, 80, -23), Muzzle);
		Input.AimPoint = Muzzle + FVector(10000, 0, 0);
		Input.Speed = 4000.0;
		Input.GravityZ = -196.0;
		return Input;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerBowShipInheritanceTest,
	"ArtisticSW.PlayerBow.ShipPointVelocity", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerBowShipInheritanceTest::RunTest(const FString& Parameters)
{
	PlayerBowLaunchTests::FWorldScope Scope;
	AShip* Ship = Scope.MakeShip();
	ACharacter* Shooter = Scope.World->SpawnActor<ACharacter>();
	if (!TestNotNull(TEXT("Ship"), Ship) || !TestNotNull(TEXT("Shooter"), Shooter)) return false;
	Shooter->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SWMovementBase::Set(*Shooter, Ship->GetDeckMeshComplex());
	Shooter->GetCharacterMovement()->Velocity = FVector(600, -200, 0);
	const FVector LinearVelocity(1200, -300, 80);
	const FVector AngularVelocity(0.15, -0.25, 0.4);
	Ship->BuoyancyRoot->SetPhysicsLinearVelocity(LinearVelocity);
	Ship->BuoyancyRoot->SetPhysicsAngularVelocityInRadians(AngularVelocity);
	if (!TestTrue(TEXT("Ship uses a real physics body"), Ship->BuoyancyRoot->IsSimulatingPhysics())) return false;
	TestTrue(TEXT("Physics linear velocity is configured"), Ship->BuoyancyRoot->GetPhysicsLinearVelocity().Equals(LinearVelocity, 0.1));
	TestTrue(TEXT("Physics angular velocity is configured"), Ship->BuoyancyRoot->GetPhysicsAngularVelocityInRadians().Equals(AngularVelocity, 0.001));

	for (const FVector Offset : { FVector(400, 100, 600), FVector(-400, -100, 600) })
	{
		const FVector Muzzle = Ship->BuoyancyRoot->GetCenterOfMass() + Offset;
		const FProjectileShotInput Input = PlayerBowLaunchTests::MakeInput(Muzzle);
		FProjectileShotSnapshot Shot;
		if (!TestTrue(TEXT("Grounded shot prepares"), PlayerBowShotPreparation::Prepare(Shooter, Input, Shot))) return false;
		const FVector PointVelocity = LinearVelocity + FVector::CrossProduct(AngularVelocity, Offset);
		TestTrue(TEXT("Socket velocity includes roll, pitch and yaw at the actual muzzle"), Shot.InheritedVelocity.Equals(PointVelocity, 0.1));
		TestTrue(TEXT("Velocity sums once and excludes character walking"), Shot.WorldVelocity.Equals(FVector(4000, 0, 0) + PointVelocity, 0.1));
		TestTrue(TEXT("World speed can exceed the authored relative speed"), Shot.WorldVelocity.Size() > Input.Speed);
		TestTrue(TEXT("Spawn rotation follows combined world velocity"), Shot.SpawnTransform.GetRotation().GetForwardVector().Equals(Shot.WorldVelocity.GetSafeNormal(), 0.001));
		TestTrue(TEXT("Relative aim remains separate from inherited velocity"), Shot.Input.AimDirection.Equals(FVector::ForwardVector));
		TestTrue(TEXT("Gravity remains the authored natural drop"), Shot.Input.GravityZ == Input.GravityZ);
	}

	const auto Input = PlayerBowLaunchTests::MakeInput(Ship->GetActorLocation() + FVector(0, 0, 600));
	FProjectileShotSnapshot Shot;
	Ship->BuoyancyRoot->SetPhysicsLinearVelocity(FVector::ZeroVector);
	Ship->BuoyancyRoot->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	TestTrue(TEXT("Stationary ship keeps direct relative aim"), PlayerBowShotPreparation::Prepare(Shooter, Input, Shot)
		&& Shot.InheritedVelocity.IsNearlyZero() && Shot.WorldVelocity.Equals(FVector(4000, 0, 0)));

	Shooter->SetOwner(Ship); // Lifecycle ownership is not physical support.
	Shooter->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	SWMovementBase::Set(*Shooter, nullptr);
	Ship->BuoyancyRoot->SetPhysicsLinearVelocity(LinearVelocity);
	TestTrue(TEXT("Air shot ignores a stale ship owner and character velocity"), PlayerBowShotPreparation::Prepare(Shooter, Input, Shot)
		&& !Shot.bHasMotionSample && Shot.InheritedVelocity.IsNearlyZero() && Shot.WorldVelocity.Equals(FVector(4000, 0, 0)));

	Shooter->GetCharacterMovement()->SetMovementMode(MOVE_None);
	Shooter->AttachToComponent(Ship->GetDeckMeshComplex(), FAttachmentTransformRules::KeepWorldTransform);
	TestTrue(TEXT("Attached passenger inherits ship motion without stale walking velocity"), PlayerBowShotPreparation::Prepare(Shooter, Input, Shot)
		&& Shot.InheritedVelocity.Equals(LinearVelocity, 0.1));
	Ship->BuoyancyRoot->SetSimulatePhysics(false);
	TestFalse(TEXT("Unavailable supported ship velocity rejects the shot"), PlayerBowShotPreparation::Prepare(Shooter, Input, Shot));
	TestTrue(TEXT("Rejected preparation leaves no partially committed velocity"), Shot.WorldVelocity.IsNearlyZero());
	Shooter->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	TestTrue(TEXT("Unattached ground shot still prepares without a ship sample"), PlayerBowShotPreparation::Prepare(Shooter, Input, Shot)
		&& Shot.InheritedVelocity.IsNearlyZero() && Shot.WorldVelocity.Equals(FVector(4000, 0, 0)));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerBowIndependentFlightTest,
	"ArtisticSW.PlayerBow.IndependentFlight", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerBowIndependentFlightTest::RunTest(const FString& Parameters)
{
	PlayerBowLaunchTests::FWorldScope Scope;
	APlayerArrowProjectile* Defaults = GetMutableDefault<APlayerArrowProjectile>();
	FFloatProperty* SpeedProperty = FindFProperty<FFloatProperty>(AArrowProjectile::StaticClass(), TEXT("InitialLaunchSpeed"));
	if (!TestNotNull(TEXT("Arrow launch speed is exposed as an editor property"), SpeedProperty)) return false;
	float& AuthoredSpeed = *SpeedProperty->ContainerPtrToValuePtr<float>(Defaults);
	TGuardValue<float> SpeedGuard(AuthoredSpeed, 0.0f);
	TestEqual(TEXT("Zero preserves the bow's existing draw speed"), Defaults->ResolveInitialLaunchSpeed(4000.0f), 4000.0f);
	AuthoredSpeed = 6200.0f;
	AShip* Ship = Scope.MakeShip();
	ACharacter* Shooter = Scope.World->SpawnActor<ACharacter>();
	if (!TestNotNull(TEXT("Ship"), Ship) || !TestNotNull(TEXT("Shooter"), Shooter)) return false;
	Shooter->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SWMovementBase::Set(*Shooter, Ship->GetDeckMeshComplex());
	Ship->BuoyancyRoot->SetPhysicsLinearVelocity(FVector(2000, 500, 100));
	auto Input = PlayerBowLaunchTests::MakeInput(Ship->GetActorLocation() + FVector(0, 0, 600));
	Input.Speed = Defaults->ResolveInitialLaunchSpeed(Input.Speed);
	FProjectileShotSnapshot Shot;
	if (!TestTrue(TEXT("Ship shot prepares"), PlayerBowShotPreparation::Prepare(Shooter, Input, Shot))) return false;
	TestTrue(TEXT("Authored launch speed reaches the snapshot before ship inertia is added"),
		FMath::IsNearlyEqual(Shot.Input.Speed, 6200.0)
		&& (Shot.WorldVelocity - Shot.InheritedVelocity).Equals(Shot.Input.AimDirection * 6200.0, 0.01));

	UAbilitySystemComponent* ASC = NewObject<UAbilitySystemComponent>(Shooter);
	Shooter->AddInstanceComponent(ASC);
	ASC->RegisterComponent();
	ASC->InitAbilityActorInfo(Shooter, Shooter);
	ASC->AddAttributeSetSubobject(NewObject<UBaseAttributeSet>(Shooter));
	ASC->SetNumericAttributeBase(UBaseAttributeSet::GetStrengthAttribute(), 30.0f);

	// Change the ship after commit. Neither construction nor flight may sample it again.
	Ship->BuoyancyRoot->SetPhysicsLinearVelocity(FVector(-3000, -1000, 0));
	Ship->BuoyancyRoot->SetPhysicsAngularVelocityInRadians(FVector(0, 0, 1));
	for (const TCHAR* Path : { TEXT("/Script/ArtisticSWCore.PlayerArrowProjectile"),
		TEXT("/Game/GameplayAbilitySystem/Weapon/BP_Arrow.BP_Arrow_C") })
	{
		UClass* Class = LoadClass<APlayerArrowProjectile>(nullptr, Path);
		if (!TestNotNull(Path, Class)) continue;
		auto* Arrow = Scope.World->SpawnActorDeferred<APlayerArrowProjectile>(Class, Shot.SpawnTransform, Shooter, Shooter,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!TestNotNull(TEXT("Arrow spawns"), Arrow)) continue;
		Arrow->FinishSpawning(Shot.SpawnTransform);
		Arrow->AttachToComponent(Ship->GetDeckMeshComplex(), FAttachmentTransformRules::KeepWorldTransform);
		auto* Movement = Arrow->GetProjectileMovement();
		Movement->InitialSpeed = 100.0f;
		Movement->MaxSpeed = 2000.0f;
		Movement->bInitialVelocityInLocalSpace = true;
		FStrengthDamageRequest Damage;
		Damage.SourceASC = ASC;
		Damage.InstigatorActor = Shooter;
		Damage.EffectCauser = Arrow;
		Damage.AttackCoefficient = 1.0f;
		TestTrue(TEXT("Strength payload initializes"), Arrow->InitializeStrengthDamage(ASC, Shooter, UGASCombatLibrary::MakeStrengthDamageEffectSpec(Damage)));
		if (!TestTrue(TEXT("Player shot launches"), Arrow->LaunchPlayerShot(Shot, nullptr))) { Arrow->Destroy(); continue; }
		TestNull(TEXT("Launched arrow has no ship parent"), Arrow->GetAttachParentActor());
		TestTrue(TEXT("Construction uses the committed world origin and velocity"),
			Arrow->GetActorLocation().Equals(Shot.SpawnTransform.GetLocation(), 0.01) && Movement->Velocity.Equals(Shot.WorldVelocity, 0.01));
		TestTrue(TEXT("Relative fire speed does not clamp or reinterpret world speed"),
			Movement->MaxSpeed == 0.0f && Movement->InitialSpeed == 0.0f && !Movement->bInitialVelocityInLocalSpace);

		const FVector Start = Arrow->GetActorLocation();
		Movement->TickComponent(0.02f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Release frame does not integrate pre-launch time"), Arrow->GetActorLocation().Equals(Start));
		Ship->SetActorTransform(FTransform(FRotator(20, 90, 15), FVector(-5000, -5000, 0)), false, nullptr, ETeleportType::TeleportPhysics);
		TestTrue(TEXT("Ship movement cannot drag the arrow"), Arrow->GetActorLocation().Equals(Start));
		{
			TGuardValue<uint64> FrameGuard(GFrameCounter, GFrameCounter + 1);
			Movement->TickComponent(0.02f, LEVELTICK_All, nullptr);
		}
		const FVector ExpectedLocation = Start + Shot.WorldVelocity * 0.02 + FVector(0, 0, 0.5 * Input.GravityZ * 0.02 * 0.02);
		TestTrue(TEXT("Independent flight integrates the captured inertia and natural gravity"), Arrow->GetActorLocation().Equals(ExpectedLocation, 0.2));
		TestTrue(TEXT("Flight velocity changes only by gravity"), Movement->Velocity.Equals(Shot.WorldVelocity + FVector(0, 0, Input.GravityZ * 0.02), 0.1));
		Arrow->SetRole(ROLE_SimulatedProxy);
		TestFalse(TEXT("A client cannot relaunch or add ship velocity again"), Arrow->LaunchPlayerShot(Shot, nullptr));
		Arrow->SetRole(ROLE_Authority);
		Arrow->Destroy();
	}

	Ship->BuoyancyRoot->SetPhysicsLinearVelocity(FVector(-Input.Speed, 0, 0));
	Ship->BuoyancyRoot->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
	if (!TestTrue(TEXT("Exactly cancelling velocities still prepare a physical arrow"),
		PlayerBowShotPreparation::Prepare(Shooter, Input, Shot) && Shot.WorldVelocity.IsNearlyZero())) return false;
	auto* FallingArrow = Scope.World->SpawnActor<APlayerArrowProjectile>();
	if (!TestNotNull(TEXT("Zero-world-speed arrow"), FallingArrow)) return false;
	FStrengthDamageRequest Damage;
	Damage.SourceASC = ASC;
	Damage.InstigatorActor = Shooter;
	Damage.EffectCauser = FallingArrow;
	Damage.AttackCoefficient = 1.0f;
	FallingArrow->InitializeStrengthDamage(ASC, Shooter, UGASCombatLibrary::MakeStrengthDamageEffectSpec(Damage));
	TestTrue(TEXT("Zero-world-speed arrow launches"), FallingArrow->LaunchPlayerShot(Shot, nullptr));
	{
		TGuardValue<uint64> FrameGuard(GFrameCounter, GFrameCounter + 1);
		FallingArrow->GetProjectileMovement()->TickComponent(0.02f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("Exactly cancelled initial motion falls naturally under gravity"),
		FallingArrow->GetActorLocation().Z < Input.MuzzleTransform.GetLocation().Z
		&& FallingArrow->GetProjectileMovement()->Velocity.Equals(FVector(0, 0, Input.GravityZ * 0.02), 0.1));
	FallingArrow->Destroy();
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerBowDeckViewTest,
	"ArtisticSW.PlayerBow.DeckView", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerBowDeckViewTest::RunTest(const FString& Parameters)
{
	PlayerBowLaunchTests::FWorldScope Scope;
	AShip* Ship = Scope.MakeShip();
	ACharacter* Shooter = Scope.World->SpawnActor<ACharacter>();
	if (!Ship || !Shooter) return false;
	Shooter->SetActorLocation(Ship->GetActorLocation() + FVector(0, 0, 600));
	Shooter->GetCharacterMovement()->SetMovementMode(MOVE_None);
	Shooter->AttachToComponent(Ship->GetDeckMeshComplex(), FAttachmentTransformRules::KeepWorldTransform);
	auto* Aim = NewObject<UPlayerAimComponent>(Shooter);
	Aim->RegisterComponent();
	FGameplayEventData Event;
	auto* Request = new FGameplayAbilityTargetData_ProjectileShot();
	Request->ShotId = FGuid::NewGuid();
	Event.TargetData.Add(Request);
	FPlayerShotView View;
	if (!TestTrue(TEXT("Authorized release"), Aim->BeginShot(Event, View.ShotId))) return false;
	View.SampleServerTime = ProjectileShotPreparation::GetServerTime(Scope.World);
	const FVector Muzzle = Ship->GetActorLocation() + FVector(0, 0, 650);
	View.Origin = Muzzle - FVector(200, 0, 0);
	View.Direction = FVector::ForwardVector;
	Aim->EncodeShotView(View, nullptr, Muzzle);
	TestFalse(TEXT("Empty space keeps the world ray"), View.bShipRelative);

	auto* Rail = NewObject<UBoxComponent>(Ship);
	Ship->AddInstanceComponent(Rail);
	Rail->SetupAttachment(Ship->GetRootComponent());
	Rail->SetRelativeLocation(FVector(300, 0, 650));
	Rail->SetBoxExtent(FVector(20));
	Rail->SetCollisionProfileName(TEXT("ShipDeck"));
	Rail->RegisterComponent();
	Aim->EncodeShotView(View, nullptr, Muzzle);
	TestTrue(TEXT("Own ship cover encodes the camera in ship space"),
		View.bShipRelative && View.Ship == Ship && View.Origin.Equals(FVector(-200, 0, 650), 0.1));
	TestTrue(TEXT("Relative view accepted"), Aim->ValidateView(View));
	FPlayerShotView Invalid = View;
	Invalid.Ship = Shooter;
	TestFalse(TEXT("Wrong support rejected"), Aim->ValidateView(Invalid));
	Invalid = View;
	Invalid.SampleServerTime -= 10;
	TestFalse(TEXT("Stale view rejected"), Aim->ValidateView(Invalid));
	Invalid = View;
	Invalid.Origin = FVector(50000, 0, 0);
	TestFalse(TEXT("Distant camera rejected"), Aim->ValidateView(Invalid));
	Invalid = View;
	Invalid.Direction = FVector::ZeroVector;
	TestFalse(TEXT("Malformed direction rejected"), Aim->ValidateView(Invalid));
	Aim->AcceptView(View);
	Invalid.Direction = FVector(1, 0.1, 0).GetSafeNormal();
	Aim->AcceptView(Invalid);
	const FTransform Frame(FRotator(5, 30, 10), FVector(13000, 14000, 1200));
	Ship->SetActorTransform(Frame, false, nullptr, ETeleportType::TeleportPhysics);
	FVector Point, Direction;
	FHitResult Surface;
	double Time;
	const auto Resolve = [&]()
	{
		return Aim->ResolveShotAim(View.ShotId, nullptr, Frame.TransformPosition(FVector(0, 0, 650)),
			Point, Direction, Time, Surface);
	};
	TestTrue(TEXT("Server retrace preserves the moving cover"),
		Resolve() == EPlayerShotAimResult::Ready && Surface.GetComponent() == Rail
		&& Point.Equals(Frame.TransformPosition(FVector(280, 0, 650)), 0.1));
	auto Input = PlayerBowLaunchTests::MakeInput(Frame.TransformPosition(FVector(0, 0, 650)));
	Input.AimPoint = Point;
	FProjectileShotSnapshot Shot;
	TestTrue(TEXT("Ship cover does not activate deck flight"),
		PlayerBowShotPreparation::Prepare(Shooter, Input, Shot, Surface)
		&& Shot.Input.Profile.VelocityPolicy == EProjectileVelocityPolicy::PhysicalInheritance);
	Rail->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	TestTrue(TEXT("Commit reconstructs the original ray after ship movement, ignoring duplicate"),
		Resolve() == EPlayerShotAimResult::Ready && Direction.Equals(Frame.GetRotation().GetForwardVector(), 0.001)
		&& Point.Equals(Frame.TransformPosition(FVector(9800, 0, 650)), 0.1));
	Shooter->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	TestTrue(TEXT("Lost support rejects a relative packet"), Resolve() == EPlayerShotAimResult::Rejected);
	Aim->EndShot(View.ShotId);
	FGuid Replay;
	TestFalse(TEXT("Cannot reuse release ID"), Aim->BeginShot(Event, Replay));
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerBowDeckFlightTest,
	"ArtisticSW.PlayerBow.DeckFlight", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerBowDeckFlightTest::RunTest(const FString& Parameters)
{
	PlayerBowLaunchTests::FWorldScope Scope;
	AShip* Ship = Scope.MakeShip();
	auto* Shooter = Scope.World->SpawnActor<ABaseCharacter>();
	UClass* EnemyClass = LoadClass<ABaseCharacter>(nullptr,
		TEXT("/Game/GameplayAbilitySystem/Enemy/Balancing/T1/T1_BP_DeckMeleeEnemy.T1_BP_DeckMeleeEnemy_C"));
	UClass* ArrowClass = LoadClass<APlayerArrowProjectile>(nullptr,
		TEXT("/Game/GameplayAbilitySystem/Weapon/BP_Arrow.BP_Arrow_C"));
	if (!Ship || !Shooter || !EnemyClass || !ArrowClass) return false;
	const FTransform Initial = Ship->GetActorTransform();
	const FVector Muzzle = Ship->GetActorLocation() + FVector(0, 0, 600);
	const FVector EnemyPosition = Muzzle + FVector(1000, 0, 0);
	auto* Enemy = Scope.World->SpawnActor<ABaseCharacter>(EnemyClass, EnemyPosition, FRotator::ZeroRotator);
	if (!Enemy || !Enemy->GetAbilitySystemComponent()) return false;
	auto* Health = FindObject<UBaseAttributeSet>(Enemy, TEXT("BasicAttributeSet"));
	if (!Health) return false;
	auto* TargetASC = Enemy->GetAbilitySystemComponent();
	TargetASC->AddAttributeSetSubobject(Health);
	TargetASC->InitAbilityActorInfo(Enemy, Enemy);
	Health->InitMaxHealth(100.f);
	TargetASC->AddLooseGameplayTag(Team_Enemy);
	Enemy->SetActorEnableCollision(true);
	Enemy->GetCapsuleComponent()->RecreatePhysicsState();
	Enemy->CombatHurtboxComponent->InitializeHurtbox();
	auto* ASC = NewObject<UAbilitySystemComponent>(Shooter);
	Shooter->AbilitySystemComponent = ASC;
	ASC->RegisterComponent();
	ASC->InitAbilityActorInfo(Shooter, Shooter);
	auto* Stats = NewObject<UBaseAttributeSet>(Shooter);
	ASC->AddAttributeSetSubobject(Stats);
	Stats->InitStrength(10.f);
	ASC->AddLooseGameplayTag(Team_Player);
	Shooter->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SWMovementBase::Set(*Shooter, Ship->GetDeckMeshComplex());
	Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
	SWMovementBase::Set(*Enemy, Ship->BuoyancyRoot);

	AShip* OtherShip = Scope.MakeShip();
	if (!OtherShip) return false;
	OtherShip->SetActorLocation(Initial.GetLocation() + FVector(10000, 0, 0), false, nullptr, ETeleportType::TeleportPhysics);
	enum class ECase { Moving, Stationary, Cover, Dodge, StaticHit, StaticMiss, LostShip };
	for (ECase Scenario : { ECase::Moving, ECase::Stationary, ECase::Cover, ECase::Dodge,
		ECase::StaticHit, ECase::StaticMiss, ECase::LostShip })
	{
		Ship->SetActorTransform(Initial, false, nullptr, ETeleportType::TeleportPhysics);
		Ship->BuoyancyRoot->SetPhysicsLinearVelocity(Scenario == ECase::Stationary ? FVector::ZeroVector : FVector(0, 1200, 0));
		Enemy->SetActorLocation(EnemyPosition);
		Health->InitHealth(100.f);
		auto Input = PlayerBowLaunchTests::MakeInput(Muzzle);
		FHitResult Surface;
		const FVector Camera = Muzzle + FVector(-200, 0, 150);
		if (!TestTrue(TEXT("Camera selects authored deck enemy"), PlayerBowAimResolver::Resolve(Scope.World,
			Shooter, nullptr, Muzzle, Camera, EnemyPosition - Camera, 10000, Input.ShotId,
			Input.AimPoint, Input.AimDirection, &Surface) && Surface.GetActor() == Enemy)) return false;
		FProjectileShotSnapshot Shot;
		SWMovementBase::Set(*Enemy, nullptr);
		TestTrue(TEXT("Unsupported target preserves physical launch"), PlayerBowShotPreparation::Prepare(Shooter, Input, Shot, Surface)
			&& Shot.Input.Profile.VelocityPolicy == EProjectileVelocityPolicy::PhysicalInheritance);
		SWMovementBase::Set(*Enemy, OtherShip->GetDeckMeshComplex());
		TestTrue(TEXT("Other hull preserves independent flight and shooter inertia"),
			PlayerBowShotPreparation::Prepare(Shooter, Input, Shot, Surface)
			&& Shot.Input.Profile.VelocityPolicy == EProjectileVelocityPolicy::PhysicalInheritance
			&& !Shot.FlightFrame.IsValid() && Shot.InheritedVelocity.Equals(Ship->BuoyancyRoot->GetPhysicsLinearVelocity(), 0.1));
		SWMovementBase::Set(*Enemy, Ship->BuoyancyRoot);
		if (!TestTrue(TEXT("Same hull selects deck line without double inheritance"),
			PlayerBowShotPreparation::Prepare(Shooter, Input, Shot, Surface)
			&& Shot.Input.Profile.VelocityPolicy == EProjectileVelocityPolicy::DeckLine
			&& Shot.InheritedVelocity.IsZero() && Shot.WorldVelocity.Equals((Input.AimPoint - Muzzle).GetSafeNormal() * Input.Speed, 0.01))) return false;

		AActor* Cover = nullptr;
		if (Scenario == ECase::Cover)
		{
			Cover = Scope.World->SpawnActor<AActor>();
			auto* Rail = NewObject<UBoxComponent>(Cover);
			Cover->AddInstanceComponent(Rail);
			Cover->SetRootComponent(Rail);
			Rail->SetBoxExtent(FVector(20));
			Rail->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Rail->SetCollisionResponseToAllChannels(ECR_Block);
			Rail->RegisterComponent();
			Cover->SetActorLocation(Muzzle + Shot.Input.AimDirection * 200);
			FHitResult Block;
			TestTrue(TEXT("Rail obstructs muzzle, leaves sight clear"),
				ArrowCollisionQuery::IsAimObstructed(Scope.World, Shot, ArrowClass->GetDefaultObject<APlayerArrowProjectile>()->GetObstacleCollisionHalfExtent(),
					FCollisionQueryParams(), Block) && Block.GetActor() == Cover
				&& !ArrowCollisionQuery::TraceObstacles(Scope.World, Camera, Input.AimPoint, FCollisionQueryParams(), Block));
		}
		auto* Arrow = Scope.World->SpawnActorDeferred<APlayerArrowProjectile>(ArrowClass, Shot.SpawnTransform, Shooter, Shooter,
			ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
		if (!Arrow) return false;
		Arrow->FinishSpawning(Shot.SpawnTransform);
		FStrengthDamageRequest Damage;
		Damage.SourceASC = ASC;
		Damage.InstigatorActor = Shooter;
		Damage.EffectCauser = Arrow;
		Damage.AttackCoefficient = 1.f;
		if (!TestTrue(TEXT("BP_Arrow deck launch"), Arrow->InitializeStrengthDamage(ASC, Shooter,
			UGASCombatLibrary::MakeStrengthDamageEffectSpec(Damage)) && Arrow->LaunchPlayerShot(Shot, nullptr))) return false;
		auto* Movement = Arrow->GetProjectileMovement();
		const auto Step = [&]() { Movement->TickComponent(0.02f, LEVELTICK_All, nullptr); };
		Step();
		TestTrue(TEXT("No release frame integration"), Arrow->GetActorLocation().Equals(Muzzle));
		TGuardValue<uint64> Guard(GFrameCounter, GFrameCounter + 1);
		if (Scenario == ECase::LostShip)
		{
			Ship->Destroy();
			Step();
			TestTrue(TEXT("Lost ship releases with cached inertia and gravity"),
				Movement->Velocity.Equals(Shot.WorldVelocity + FVector(0, 1200, Input.GravityZ * 0.02), 0.1));
			break;
		}
		if (Scenario == ECase::StaticHit || Scenario == ECase::StaticMiss)
		{
			const FVector Shift(0, 400, 0);
			const FVector End = Muzzle + Shift + Shot.Input.AimDirection * 80;
			Ship->SetActorLocation(Initial.GetLocation() + Shift, false, nullptr, ETeleportType::TeleportPhysics);
			// One wall intersects only the world chord. The other intersects only the rebased segment.
			AActor* Wall = Scope.World->SpawnActor<AActor>();
			auto* Box = NewObject<UBoxComponent>(Wall);
			Wall->AddInstanceComponent(Box);
			Wall->SetRootComponent(Box);
			Box->SetMobility(EComponentMobility::Static);
			Box->SetWorldLocation(Scenario == ECase::StaticHit ? (Muzzle + End) * 0.5 : Muzzle + Shift);
			Box->SetBoxExtent(FVector(10));
			Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
			Box->SetCollisionObjectType(ECC_WorldStatic);
			Box->SetCollisionResponseToAllChannels(ECR_Block);
			Box->RegisterComponent();
			const auto CrossesWall = [&](const FVector& Start)
			{
				FHitResult Hit;
				return ArrowCollisionQuery::SweepObstacles(Scope.World, Start, End, Shot.SpawnTransform.GetRotation(),
					Arrow->GetObstacleCollisionHalfExtent(), Arrow->MakeFlightQueryParams(), Hit) && Hit.GetActor() == Wall;
			};
			TestTrue(TEXT("Fixture separates world and deck paths"),
				CrossesWall(Muzzle) == (Scenario == ECase::StaticHit)
				&& CrossesWall(Muzzle + Shift) == (Scenario == ECase::StaticMiss));
			Step();
			if (Scenario == ECase::StaticHit)
				TestNull(TEXT("Lateral crossing stops at static wall"), Movement->UpdatedComponent.Get());
			else
			{
				TestTrue(TEXT("Static wall outside world chord does not block rebased flight"),
					Movement->UpdatedComponent && Arrow->GetActorLocation().Equals(End, 0.1));
				Arrow->Destroy();
			}
			TestEqual(TEXT("Crossing does not damage enemy"), Health->GetHealth(), 100.f);
			Wall->Destroy();
			continue;
		}
		int32 Samples = 0;
		double MaxError = 0.0;
		if (Scenario == ECase::Dodge) Enemy->SetActorLocation(EnemyPosition + FVector(0, 500, 0));
		for (int32 I = 1; I <= 14 && Movement->UpdatedComponent; ++I)
		{
			if (Scenario == ECase::Moving)
			{
				const FTransform Frame(FRotator(I, I * 4, -I), Initial.GetLocation() + FVector(10 * I, 4 * I * I, 8 * I));
				Ship->SetActorTransform(Frame, false, nullptr, ETeleportType::TeleportPhysics);
				Enemy->SetActorLocation(Frame.TransformPosition(FVector(1000, 0, 600)));
			}
			Step();
			if (Movement->UpdatedComponent && I * 80 < FVector::Distance(Input.AimPoint, Muzzle))
			{
				const FVector Local = Ship->GetActorTransform().InverseTransformPositionNoScale(Arrow->GetActorLocation());
				const double Error = FVector::Distance(Local, FVector(0, 0, 600) + Shot.Input.AimDirection * (I * 80.0));
				++Samples;
				MaxError = FMath::Max(MaxError, Error);
				TestTrue(FString::Printf(TEXT("Deck step %d error %.5f cm"), I, Error), Error < 0.1);
			}
		}
		if (Scenario == ECase::Moving)
		{
			TestTrue(TEXT("Moving deck sampled before impact"), Samples > 0);
			AddInfo(FString::Printf(TEXT("Moving deck samples=%d max error=%.6f cm"), Samples, MaxError));
		}
		if (Scenario == ECase::Dodge)
		{
			const double FreeTime = 0.28 - FVector::Distance(Input.AimPoint, Muzzle) / Input.Speed;
			TestTrue(TEXT("Dodged arrow resumes gravity with remaining time and ship inertia"),
				Movement->UpdatedComponent && Movement->Velocity.Equals(Shot.WorldVelocity + FVector(0, 1200, Input.GravityZ * FreeTime), 0.1));
			Arrow->Destroy();
		}
		else TestNull(TEXT("First blocking sweep stops arrow"), Movement->UpdatedComponent.Get());
		TestEqual(TEXT("Only unobstructed enemy takes one hit"), Health->GetHealth(),
			Scenario == ECase::Moving || Scenario == ECase::Stationary ? 90.f : 100.f);
		if (Cover) Cover->Destroy();
	}
	FlushAsyncLoading();
	return !HasAnyErrors();
}

#endif
