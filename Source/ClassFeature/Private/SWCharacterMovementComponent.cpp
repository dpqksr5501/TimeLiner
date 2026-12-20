#include "SWCharacterMovementComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/NetConnection.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "Ship.h"
#include "SwimmingComponent.h"
#include "BasePlayer.h"
#include "BaseGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Components/CapsuleComponent.h"
#include "DefaultMovementSet/CharacterMoverComponent.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "MoveLibrary/FloorQueryUtils.h"
#include "MoveLibrary/BasedMovementUtils.h"
#include "MoveLibrary/MoverBlackboard.h"
#include "Components/BaseHealthComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "HAL/PlatformTime.h"

namespace
{
	bool IsDeadPlayerMovement(const ACharacter* Character)
	{
		const ABasePlayer* Player = Cast<ABasePlayer>(Character);
		return Player && (Player->ShouldKeepCharacterMovementOnDeath()
			|| (Player->GetHealthComponent() && Player->GetHealthComponent()->IsDead()));
	}

	USkeletalMeshComponent* GetShipDeathRagdoll(ACharacter* Character)
	{
		const ABasePlayer* Player = Cast<ABasePlayer>(Character);
		UPrimitiveComponent* Base = Character ? Cast<UPrimitiveComponent>(Character->GetMovementBaseObject()) : nullptr;
		USkeletalMeshComponent* Mesh = Character ? Character->GetMesh() : nullptr;
		return Player && Player->ShouldKeepCharacterMovementOnDeath() && IsValid(Base)
			&& IsValid(Base->GetOwner()) && Base->GetOwner()->IsA<AShip>()
			&& Base->GetCollisionProfileName() == TEXT("ShipDeck")
			&& Mesh && Mesh->IsAnySimulatingPhysics() ? Mesh : nullptr;
	}

	constexpr double MaxSurfaceWaveTimeAgeSeconds = 2.0;
	constexpr double MaxSurfaceWaveTimeLeadSeconds = 0.25;
	constexpr double SurfaceWaveTimeDeltaToleranceSeconds = 0.25;
	constexpr double SurfaceWaveTimeBackwardToleranceSeconds = 0.05;

	class FSavedMove_SWCharacter final : public FSavedMove_Character
	{
	public:
		using Super = FSavedMove_Character;

		uint8 bSavedSwimDive : 1;
		uint8 bSavedSwimAscend : 1;
		FSwimPredictionState SavedSwimState;
		bool bHasSurfaceWaveServerTime = false;
		double SurfaceWaveServerTimeSeconds = 0.0;

		FSavedMove_SWCharacter()
			: bSavedSwimDive(false)
			, bSavedSwimAscend(false)
		{
		}

		virtual void Clear() override
		{
			Super::Clear();
			bSavedSwimDive = false;
			bSavedSwimAscend = false;
			SavedSwimState = FSwimPredictionState();
			bHasSurfaceWaveServerTime = false;
			SurfaceWaveServerTimeSeconds = 0.0;
		}

		virtual uint8 GetCompressedFlags() const override
		{
			uint8 Result = Super::GetCompressedFlags();
			if (bSavedSwimDive)
			{
				Result |= FLAG_Custom_0;
			}
			if (bSavedSwimAscend)
			{
				Result |= FLAG_Custom_1;
			}
			return Result;
		}

		virtual bool CanCombineWith(
			const FSavedMovePtr& NewMove,
			ACharacter* InCharacter,
			float MaxDelta) const override
		{
			const FSavedMove_SWCharacter* NewSWMove =
				static_cast<const FSavedMove_SWCharacter*>(NewMove.Get());
			if (bSavedSwimDive != NewSWMove->bSavedSwimDive
				|| bSavedSwimAscend != NewSWMove->bSavedSwimAscend
				|| SavedSwimState.MovementState != NewSWMove->SavedSwimState.MovementState
				|| SavedSwimState.bRawDiveInputHeld != NewSWMove->SavedSwimState.bRawDiveInputHeld
				|| SavedSwimState.bRawAscendInputHeld != NewSWMove->SavedSwimState.bRawAscendInputHeld
				|| SavedSwimState.bDiveInputSuppressedUntilRelease != NewSWMove->SavedSwimState.bDiveInputSuppressedUntilRelease
				|| SavedSwimState.bAscendInputSuppressedUntilRelease != NewSWMove->SavedSwimState.bAscendInputSuppressedUntilRelease
				|| FMath::Abs(SavedSwimState.SurfaceTransitionElapsed - NewSWMove->SavedSwimState.SurfaceTransitionElapsed) > MaxDelta
				|| FMath::Abs(SavedSwimState.SurfaceTransitionStallElapsed - NewSWMove->SavedSwimState.SurfaceTransitionStallElapsed) > MaxDelta
				|| FMath::Abs(SavedSwimState.SurfaceTransitionEntryHoldElapsed - NewSWMove->SavedSwimState.SurfaceTransitionEntryHoldElapsed) > MaxDelta
				|| !FMath::IsNearlyEqual(SavedSwimState.LastSurfaceTransitionProgressDepth, NewSWMove->SavedSwimState.LastSurfaceTransitionProgressDepth, 5.0f))
			{
				return false;
			}
			if (bHasSurfaceWaveServerTime != NewSWMove->bHasSurfaceWaveServerTime
				|| (bHasSurfaceWaveServerTime
					&& SurfaceWaveServerTimeSeconds != NewSWMove->SurfaceWaveServerTimeSeconds))
			{
				return false;
			}
			return Super::CanCombineWith(NewMove, InCharacter, MaxDelta);
		}

		virtual void SetMoveFor(
			ACharacter* Character,
			float InDeltaTime,
			const FVector& NewAcceleration,
			FNetworkPredictionData_Client_Character& ClientData) override
		{
			Super::SetMoveFor(Character, InDeltaTime, NewAcceleration, ClientData);
			if (USWCharacterMovementComponent* Movement =
				Cast<USWCharacterMovementComponent>(Character->GetCharacterMovement()))
			{
				const float VerticalInput = Movement->GetSwimmingVerticalInput();
				bSavedSwimDive = VerticalInput < -KINDA_SMALL_NUMBER;
				bSavedSwimAscend = VerticalInput > KINDA_SMALL_NUMBER;
				SavedSwimState = Movement->GetSwimmingPredictionState();
				double CapturedTime = 0.0;
				bHasSurfaceWaveServerTime = Movement->ShouldCaptureSurfaceWaveTime()
					&& Movement->CaptureCurrentSurfaceWaveServerTime(CapturedTime);
				SurfaceWaveServerTimeSeconds = bHasSurfaceWaveServerTime ? CapturedTime : 0.0;
				if (bHasSurfaceWaveServerTime)
				{
					Movement->SetActiveSurfaceWaveServerTime(SurfaceWaveServerTimeSeconds);
				}
				else
				{
					Movement->ClearActiveSurfaceWaveServerTime();
				}
			}
		}

		virtual void PrepMoveFor(ACharacter* Character) override
		{
			Super::PrepMoveFor(Character);
			if (USWCharacterMovementComponent* Movement =
				Cast<USWCharacterMovementComponent>(Character->GetCharacterMovement()))
			{
				Movement->RestoreSavedSwimmingState(SavedSwimState);
				if (bHasSurfaceWaveServerTime)
				{
					Movement->SetActiveSurfaceWaveServerTime(SurfaceWaveServerTimeSeconds);
				}
				else
				{
					Movement->ClearActiveSurfaceWaveServerTime();
				}
			}
		}

		virtual void PostUpdate(ACharacter* Character, EPostUpdateMode PostUpdateMode) override
		{
			Super::PostUpdate(Character, PostUpdateMode);
			if (USWCharacterMovementComponent* Movement =
				Cast<USWCharacterMovementComponent>(Character->GetCharacterMovement()))
			{
				Movement->ClearActiveSurfaceWaveServerTime();
			}
		}
	};

	class FNetworkPredictionData_Client_SWCharacter final
		: public FNetworkPredictionData_Client_Character
	{
	public:
		explicit FNetworkPredictionData_Client_SWCharacter(
			const UCharacterMovementComponent& ClientMovement)
			: FNetworkPredictionData_Client_Character(ClientMovement)
		{
		}

		virtual FSavedMovePtr AllocateNewMove() override
		{
			return MakeShared<FSavedMove_SWCharacter>();
		}
	};
}

void FCharacterNetworkMoveData_SWCharacter::ClientFillNetworkMoveData(
	const FSavedMove_Character& ClientMove,
	ENetworkMoveType MoveType)
{
	FCharacterNetworkMoveData::ClientFillNetworkMoveData(ClientMove, MoveType);
	const FSavedMove_SWCharacter& SWMove = static_cast<const FSavedMove_SWCharacter&>(ClientMove);
	bHasSurfaceWaveServerTime = SWMove.bHasSurfaceWaveServerTime;
	SurfaceWaveServerTimeSeconds = bHasSurfaceWaveServerTime ? SWMove.SurfaceWaveServerTimeSeconds : 0.0;
	if (USwimmingComponent::GetNetworkDiagnosticLevel() > 0 && bHasSurfaceWaveServerTime
		&& MoveType == ENetworkMoveType::NewMove && ClientMove.CharacterOwner && !MovementBasePhysicsObjectOwner)
		if (USwimmingComponent* Swim = ClientMove.CharacterOwner->FindComponentByClass<USwimmingComponent>())
			Swim->LogPairedWaterProbe(TEXT("ClientSend"), TimeStamp, SurfaceWaveServerTimeSeconds, Location, ClientMove.DeltaTime, true);
}

bool FCharacterNetworkMoveData_SWCharacter::Serialize(
	UCharacterMovementComponent& CharacterMovement,
	FArchive& Ar,
	UPackageMap* PackageMap,
	ENetworkMoveType MoveType)
{
	if (!FCharacterNetworkMoveData::Serialize(CharacterMovement, Ar, PackageMap, MoveType))
	{
		return false;
	}
	Ar.SerializeBits(&bHasSurfaceWaveServerTime, 1);
	if (bHasSurfaceWaveServerTime)
	{
		Ar << SurfaceWaveServerTimeSeconds;
		if (Ar.IsLoading()
			&& (!FMath::IsFinite(SurfaceWaveServerTimeSeconds) || SurfaceWaveServerTimeSeconds < 0.0))
		{
			SurfaceWaveServerTimeSeconds = 0.0;
			Ar.SetError();
		}
	}
	else
	{
		SurfaceWaveServerTimeSeconds = 0.0;
	}
	return !Ar.IsError();
}

FCharacterNetworkMoveDataContainer_SWCharacter::FCharacterNetworkMoveDataContainer_SWCharacter()
{
	NewMoveData = &MoveData[0];
	PendingMoveData = &MoveData[1];
	OldMoveData = &MoveData[2];
}

USWCharacterMovementComponent::USWCharacterMovementComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	SetNetworkMoveDataContainer(SWMoveDataContainer);
	ProcessRootMotionPostConvertToWorld.BindUObject(
		this, &USWCharacterMovementComponent::RedirectHitReactionRootMotion);
}

void USWCharacterMovementComponent::UseMoverAsMovementOwner()
{
	bMoverDrivesMovement = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetComponentTickEnabled(false);
}

void USWCharacterMovementComponent::SetComponentTickEnabled(bool bEnabled)
{
	Super::SetComponentTickEnabled(bEnabled && !bMoverDrivesMovement);
}

void USWCharacterMovementComponent::MirrorMoverState(EMovementMode Mode, const FVector& InVelocity,
	const FFindFloorResult& Floor, UPrimitiveComponent* Base, FName BaseBone, uint8 CustomMode)
{
	if (!bMoverDrivesMovement || !CharacterOwner)
	{
		return;
	}
	Velocity = InVelocity;
	CurrentFloor = Floor;
	if (CharacterOwner->GetMovementBaseObject() != Base || CharacterOwner->GetBasedMovement().BoneName != BaseBone)
	{
		FMovementBaseInterfaceData BaseData(Base);
		CharacterOwner->SetBase(&BaseData, BaseBone);
	}
	SetMovementMode(Mode, CustomMode);
}

void USWCharacterMovementComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	if (!bMoverDrivesMovement)
	{
		Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	}
}

bool USWCharacterMovementComponent::CanSeparateFromEnemy(ACharacter& Enemy) const
{
	const auto* Player = Cast<ABasePlayer>(CharacterOwner);
	const auto* Other = Cast<ABaseCharacter>(&Enemy);
	if (!IsValid(Player) || !Player->HasAuthority() || !IsValid(Other) || !Other->IsEnemyCharacterForEffects()
		|| Player->IsMountedForDamage() || IsDeadPlayerMovement(Player))
	{
		return false;
	}
	const auto CanSeparate = [](const ABaseCharacter& Character)
	{
		const auto* Move = Character.GetCharacterMovement();
		const auto* Body = Character.GetCapsuleComponent();
		const auto* ASC = Character.GetAbilitySystemComponent();
		return Character.GetActorEnableCollision() && IsValid(Body) && Body->IsRegistered()
			&& IsValid(Move) && Move->MovementMode == MOVE_Walking && Move->UpdatedComponent == Body
			&& Body->IsQueryCollisionEnabled() && !Body->IsSimulatingPhysics()
			&& !Move->HasAnimRootMotion() && !Move->HasRootMotionSources()
			&& !(ASC && (ASC->HasMatchingGameplayTag(State_Attacking) || ASC->HasMatchingGameplayTag(State_Damaged)
				|| ASC->HasMatchingGameplayTag(State_Status_Knockback) || ASC->HasMatchingGameplayTag(State_Boss_Busy)
				|| ASC->HasMatchingGameplayTag(State_Control_MovementBlocked) || ASC->HasMatchingGameplayTag(State_Status_Stun)));
	};
	const auto* Health = Other->FindComponentByClass<UBaseHealthComponent>();
	if ((Health && Health->IsDead()) || !CanSeparate(*Player) || !CanSeparate(*Other))
	{
		return false;
	}
	auto* Mover = Player->GetLocomotionMover();
	const auto* Body = Player->GetCapsuleComponent();
	auto* Obstacle = Enemy.GetCapsuleComponent();
	return Body->GetCollisionResponseToComponent(Obstacle) == ECR_Block
		&& (bMoverDrivesMovement ? (IsValid(Mover) && Mover->IsRegistered() && Mover->GetUpdatedComponent() == Body
			&& Mover->GetSyncState().MovementMode == DefaultModeNames::Walking && !Mover->GetSyncState().LayeredMoves.HasAnyMoves())
			: IsComponentTickEnabled());
}

bool USWCharacterMovementComponent::CanFollowShipPastPlayer(
	ACharacter& Enemy, const FVector& EnemyStart, const FVector& EnemyTarget) const
{
	if (!CanSeparateFromEnemy(Enemy))
	{
		return false;
	}
	auto* Mover = bMoverDrivesMovement ? CastChecked<ABasePlayer>(CharacterOwner)->GetLocomotionMover() : nullptr;
	auto* PlayerBase = Mover ? Mover->GetMovementBase() : Cast<UPrimitiveComponent>(CharacterOwner->GetMovementBaseObject());
	const auto* EnemyBase = Cast<UPrimitiveComponent>(Enemy.GetMovementBaseObject());
	if (!IsValid(PlayerBase) || !IsValid(EnemyBase) || !PlayerBase->IsRegistered() || !EnemyBase->IsRegistered()
		|| !Cast<AShip>(PlayerBase->GetOwner()) || PlayerBase->GetOwner() != EnemyBase->GetOwner())
	{
		return false;
	}

	const auto* Body = CharacterOwner->GetCapsuleComponent();
	const auto* Obstacle = Enemy.GetCapsuleComponent();
	const FVector Start = Body->GetComponentLocation();
	FVector Target;
	if (Mover)
	{
		// Same contact transform as ApplyMovementBaseChange, even if the player's late tick already ran.
		FRelativeBaseInfo Info;
		const auto* Blackboard = Mover->GetSimBlackboard();
		if (!Blackboard || !Blackboard->TryGet(CommonBlackboard::LastFoundDynamicMovementBase, Info)
			|| Info.MovementBase.Get() != PlayerBase || !Info.HasRelativeInfo()
			|| !UBasedMovementUtils::TransformBasedLocationToWorld(PlayerBase, Info.BoneName, Info.ContactLocalPosition, Target))
		{
			return false;
		}
		Target += Info.WorldspaceOffsetFromContactPos;
	}
	else
	{
		if (!CharacterOwner->GetBasedMovement().BoneName.IsNone() || !OldBaseQuat.IsNormalized() || HasCustomGravity())
		{
			return false;
		}
		const FVector FeetOffset = FVector::UpVector * Body->GetScaledCapsuleHalfHeight();
		const FVector LocalFeet = OldBaseQuat.UnrotateVector(Start - FeetOffset - OldBaseLocation);
		Target = PlayerBase->GetComponentQuat().RotateVector(LocalFeet) + PlayerBase->GetComponentLocation() + FeetOffset;
	}
	const double RadiusSum = Body->GetScaledCapsuleRadius() + Obstacle->GetScaledCapsuleRadius();
	const FVector RelativeEnd = Target - EnemyTarget;
	if (Target.ContainsNaN() || FVector::DistSquared(Start, Target) > FMath::Square(100.)
		|| RelativeEnd.Size2D() < RadiusSum - 1. || FVector2D(Start - EnemyStart).Dot(FVector2D(RelativeEnd)) <= 0.)
	{
		return false;
	}
	if (Target.Equals(Start, UE_KINDA_SMALL_NUMBER))
	{
		return true;
	}
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PlayerShipFollow), false, CharacterOwner);
	FCollisionResponseParams Response;
	Body->InitSweepCollisionParams(Query, Response);
	Query.AddIgnoredComponent(PlayerBase);
	Query.AddIgnoredComponent(Obstacle);
	return !GetWorld()->SweepTestByChannel(Start, Target, Body->GetComponentQuat(),
		Body->GetCollisionObjectType(), Body->GetCollisionShape(), Query, Response);
}

bool USWCharacterMovementComponent::FindEnemySeparation(ACharacter& Enemy, FVector& Destination, FFloorCheckResult* MoverFloor) const
{
	if (!CanSeparateFromEnemy(Enemy))
	{
		return false;
	}

	const auto* Player = CastChecked<ABasePlayer>(CharacterOwner);
	auto* Mover = Player->GetLocomotionMover();
	const auto* Body = Player->GetCapsuleComponent();
	const auto* Obstacle = Enemy.GetCapsuleComponent();
	const FVector Start = Body->GetComponentLocation();
	const FVector Offset = Start - Obstacle->GetComponentLocation();
	const double Depth = Body->GetScaledCapsuleRadius() + Obstacle->GetScaledCapsuleRadius() - Offset.Size2D();
	// Only side contacts along the straight sections of the two capsules.
	if (Depth <= 0. || Depth > 0.25 * FMath::Min(Body->GetScaledCapsuleRadius(), Obstacle->GetScaledCapsuleRadius())
		|| FMath::Abs(Offset.Z) > Body->GetScaledCapsuleHalfHeight_WithoutHemisphere()
			+ Obstacle->GetScaledCapsuleHalfHeight_WithoutHemisphere())
	{
		return false;
	}
	Destination = Start + Offset.GetSafeNormal2D() * (Depth + 0.25);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PlayerEnemySeparation), false, Player);
	FCollisionResponseParams Response;
	Body->InitSweepCollisionParams(Query, Response);
	const auto Channel = Body->GetCollisionObjectType();
	const FCollisionShape Shape = Body->GetCollisionShape();
	UWorld* World = GetWorld();
	if (World->OverlapBlockingTestByChannel(Destination, Body->GetComponentQuat(), Channel, Shape, Query, Response))
	{
		return false;
	}
	// Ignore only the initial overlap during the outward sweep. Require support under the new center.
	Query.AddIgnoredComponent(Obstacle);
	FHitResult Floor;
	if (World->SweepTestByChannel(Start, Destination, Body->GetComponentQuat(), Channel, Shape, Query, Response))
	{
		return false;
	}
	if (!World->LineTraceSingleByChannel(Floor, Destination,
			Destination - FVector::UpVector * (Body->GetScaledCapsuleHalfHeight() + MaxStepHeight), Channel, Query, Response)
		|| !IsWalkable(Floor))
	{
		return false;
	}
	// Ships are Pawns. Runtime collision overrides can rename the current deck profile to Custom.
	if (const APawn* Support = Cast<APawn>(Floor.GetActor()))
	{
		const auto* PlayerBase = bMoverDrivesMovement ? Mover->GetMovementBase() : Cast<UPrimitiveComponent>(Player->GetMovementBaseObject());
		const auto* EnemyBase = Cast<UPrimitiveComponent>(Enemy.GetMovementBaseObject());
		const auto* Deck = Floor.GetComponent();
		if (!Support->IsA<AShip>() || !IsValid(PlayerBase) || PlayerBase->GetOwner() != Support
			|| !IsValid(EnemyBase) || EnemyBase->GetOwner() != Support || !IsValid(Deck)
			|| (Deck != PlayerBase && Deck->GetCollisionProfileName() != TEXT("ShipDeck")))
		{
			return false;
		}
	}
	if (!bMoverDrivesMovement)
	{
		return true;
	}
	// Check walking support when queuing the separation and again at consumption.
	const auto* Settings = Mover->FindSharedSettings<UCommonLegacyMovementSettings>();
	if (!Settings)
	{
		return false;
	}
	FFloorCheckSettings Check;
	Check.FloorSweepDistance = Settings->FloorSweepDistance;
	Check.MaxWalkSlopeCosine = Settings->MaxWalkSlopeCosine;
	Check.bUseFlatBaseForFloorChecks = Settings->bUseFlatBaseForFloorChecks;
	Check.PerchRadiusThreshold = Settings->PerchRadiusThreshold;
	FFloorCheckResult Preview;
	FFloorCheckResult& Result = MoverFloor ? *MoverFloor : Preview;
	UFloorQueryUtils::FindFloor(FMovingComponentSet(Mover), Check, Destination, Result);
	return Result.IsWalkableFloor();
}

bool USWCharacterMovementComponent::RequestEnemySeparation(ACharacter& Enemy)
{
	FVector Destination;
	if (!FindEnemySeparation(Enemy, Destination, nullptr))
	{
		if (PendingSeparationEnemy.Get() == &Enemy)
		{
			PendingSeparationEnemy.Reset();
		}
		return false;
	}
	if (PendingSeparationEnemy.Get() == &Enemy && GFrameCounter - SeparationRequestFrame <= 2)
	{
		if (GFrameCounter - SeparationRequestFrame <= 1)
		{
			return true;
		}
		// Drop the expired request. Later contacts may request separation again.
		PendingSeparationEnemy.Reset();
		return false;
	}
	PendingSeparationEnemy = &Enemy;
	SeparationRequestFrame = GFrameCounter;
	return true;
}

bool USWCharacterMovementComponent::ConsumeEnemySeparation(FVector& Destination, FFloorCheckResult* MoverFloor)
{
	ACharacter* Enemy = PendingSeparationEnemy.Get();
	PendingSeparationEnemy.Reset();
	return Enemy && GFrameCounter - SeparationRequestFrame <= 1 && FindEnemySeparation(*Enemy, Destination, MoverFloor);
}

void USWCharacterMovementComponent::PerformMovement(float DeltaTime)
{
	if (!bMoverDrivesMovement)
	{
		FVector Destination;
		if (ConsumeEnemySeparation(Destination))
		{
			UpdatedComponent->SetWorldLocation(Destination, false, nullptr, ETeleportType::TeleportPhysics);
			bForceNextFloorCheck = true;
		}
		Super::PerformMovement(DeltaTime);
	}
}

void USWCharacterMovementComponent::SimulateMovement(float DeltaTime)
{
	if (!bMoverDrivesMovement)
	{
		Super::SimulateMovement(DeltaTime);
	}
}

void USWCharacterMovementComponent::ServerMove_PerformMovement(const FCharacterNetworkMoveData& MoveData)
{
	if (!bMoverDrivesMovement)
	{
		Super::ServerMove_PerformMovement(MoveData);
	}
}

void USWCharacterMovementComponent::BeginHitReactionRootMotion(const FVector& WorldDirection)
{
	HitReactionRootMotionDirection = FVector(WorldDirection.X, WorldDirection.Y, 0.0f).GetSafeNormal();
	bRedirectHitReactionRootMotion = !HitReactionRootMotionDirection.IsNearlyZero();
}

void USWCharacterMovementComponent::EndHitReactionRootMotion()
{
	bRedirectHitReactionRootMotion = false;
	HitReactionRootMotionDirection = FVector::ZeroVector;
}

FTransform USWCharacterMovementComponent::RedirectRootMotionTranslation(
	const FTransform& WorldRootMotion,
	const FVector& WorldDirection)
{
	const FVector HorizontalDirection = FVector(WorldDirection.X, WorldDirection.Y, 0.0f).GetSafeNormal();
	if (HorizontalDirection.IsNearlyZero())
	{
		return WorldRootMotion;
	}

	FTransform RedirectedRootMotion = WorldRootMotion;
	const FVector AuthoredTranslation = WorldRootMotion.GetTranslation();
	const float HorizontalDistance = AuthoredTranslation.Size2D();
	if (HorizontalDistance > KINDA_SMALL_NUMBER)
	{
		FVector RedirectedTranslation = HorizontalDirection * HorizontalDistance;
		RedirectedTranslation.Z = AuthoredTranslation.Z;
		RedirectedRootMotion.SetTranslation(RedirectedTranslation);
	}
	return RedirectedRootMotion;
}

FTransform USWCharacterMovementComponent::RedirectHitReactionRootMotion(
	const FTransform& WorldRootMotion,
	UCharacterMovementComponent* MovementComponent,
	float DeltaSeconds) const
{
	if (!bRedirectHitReactionRootMotion || HitReactionRootMotionDirection.IsNearlyZero())
	{
		return WorldRootMotion;
	}

	return RedirectRootMotionTranslation(WorldRootMotion, HitReactionRootMotionDirection);
}

void USWCharacterMovementComponent::SetSwimmingVerticalInput(float InVerticalInput)
{
	if (ACharacter* CharOwner = CharacterOwner)
	{
		if (USwimmingComponent* SwimComp = CharOwner->FindComponentByClass<USwimmingComponent>())
		{
			SwimComp->SetVerticalSwimInput(InVerticalInput);
		}
	}
}

float USWCharacterMovementComponent::GetSwimmingVerticalInput() const
{
	if (const ACharacter* CharOwner = CharacterOwner)
	{
		if (const USwimmingComponent* SwimComp =
			CharOwner->FindComponentByClass<USwimmingComponent>())
		{
			return SwimComp->GetVerticalSwimInput();
		}
	}
	return 0.0f;
}

ESwimMovementState USWCharacterMovementComponent::GetSwimmingMovementState() const
{
	if (const ACharacter* CharOwner = CharacterOwner)
	{
		if (const USwimmingComponent* SwimComp =
			CharOwner->FindComponentByClass<USwimmingComponent>())
		{
			return SwimComp->GetMovementState();
		}
	}
	return ESwimMovementState::Surface;
}

void USWCharacterMovementComponent::SetSwimmingVerticalInput(bool bDiveHeld, bool bAscendHeld)
{
	if (ACharacter* CharOwner = CharacterOwner)
	{
		if (USwimmingComponent* SwimComp = CharOwner->FindComponentByClass<USwimmingComponent>())
		{
			SwimComp->SetRawVerticalSwimInput(bDiveHeld, bAscendHeld);
		}
	}
}

FSwimPredictionState USWCharacterMovementComponent::GetSwimmingPredictionState() const
{
	if (const ACharacter* CharOwner = CharacterOwner)
	{
		if (const USwimmingComponent* SwimComp = CharOwner->FindComponentByClass<USwimmingComponent>())
		{
			return SwimComp->GetPredictionState();
		}
	}
	return FSwimPredictionState();
}

void USWCharacterMovementComponent::RestoreSavedSwimmingState(
	const FSwimPredictionState& InState)
{
	if (ACharacter* CharOwner = CharacterOwner)
	{
		if (USwimmingComponent* SwimComp = CharOwner->FindComponentByClass<USwimmingComponent>())
		{
			SwimComp->RestorePredictedSwimState(InState);
		}
	}
}

bool USWCharacterMovementComponent::ShouldCaptureSurfaceWaveTime() const
{
	if (const ACharacter* CharOwner = CharacterOwner)
	{
		if (const USwimmingComponent* SwimComp = CharOwner->FindComponentByClass<USwimmingComponent>())
		{
			return SwimComp->NeedsDeterministicWaveTime();
		}
	}
	return false;
}

bool USWCharacterMovementComponent::CaptureCurrentSurfaceWaveServerTime(double& OutServerTime) const
{
	OutServerTime = 0.0;
	const UWorld* World = GetWorld();
	const AGameStateBase* GameState = World ? World->GetGameState() : nullptr;
	if (!GameState)
	{
		return false;
	}
	const double ServerTime = static_cast<double>(GameState->GetServerWorldTimeSeconds());
	if (!FMath::IsFinite(ServerTime) || ServerTime < 0.0)
	{
		return false;
	}
	OutServerTime = ServerTime;
	return true;
}

void USWCharacterMovementComponent::SetActiveSurfaceWaveServerTime(double ServerTimeSeconds)
{
	if (!FMath::IsFinite(ServerTimeSeconds) || ServerTimeSeconds < 0.0)
	{
		ClearActiveSurfaceWaveServerTime();
		return;
	}
	bHasActiveSurfaceWaveServerTime = true;
	ActiveSurfaceWaveServerTimeSeconds = ServerTimeSeconds;
}

void USWCharacterMovementComponent::ClearActiveSurfaceWaveServerTime()
{
	bHasActiveSurfaceWaveServerTime = false;
	ActiveSurfaceWaveServerTimeSeconds = 0.0;
}

bool USWCharacterMovementComponent::TryGetActiveSurfaceWaveServerTime(double& OutServerTime) const
{
	OutServerTime = bHasActiveSurfaceWaveServerTime ? ActiveSurfaceWaveServerTimeSeconds : 0.0;
	return bHasActiveSurfaceWaveServerTime;
}

void USWCharacterMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	Super::PhysCustom(DeltaTime, Iterations);

	if (CustomMovementMode == static_cast<uint8>(ECustomMovementMode::CMOVE_Swimming))
	{
		if (ACharacter* CharOwner = CharacterOwner)
		{
			if (USwimmingComponent* SwimComp = CharOwner->FindComponentByClass<USwimmingComponent>())
			{
				SwimComp->UpdateSwimmingMovement(DeltaTime);
			}
		}
	}
}

bool USWCharacterMovementComponent::DoJump(bool bReplayingMoves, float DeltaTime)
{
	UPrimitiveComponent* Base = CharacterOwner ? Cast<UPrimitiveComponent>(CharacterOwner->GetMovementBaseObject()) : nullptr;
	if (MovementMode != MOVE_Walking || !Base || !Base->GetOwner()->IsA<AShip>())
	{
		return Super::DoJump(bReplayingMoves, DeltaTime);
	}

	// A ship's heave must not increase the initial jump speed. Let CMC
	// retain its normal jump checks, hold/count handling, and prediction.
	const FVector PreviousVelocity = Velocity;
	Velocity = FVector::VectorPlaneProject(Velocity, GetGravityDirection());
	if (!Super::DoJump(bReplayingMoves, DeltaTime))
	{
		Velocity = PreviousVelocity;
		return false;
	}
	return true;
}

FVector USWCharacterMovementComponent::GetImpartedMovementBaseVelocity() const
{
	const UPrimitiveComponent* Base = CharacterOwner ? Cast<UPrimitiveComponent>(CharacterOwner->GetMovementBaseObject()) : nullptr;
	// Ship displacement is transported by based movement, not added to
	// the player's velocity. This also avoids an impulse when leaving its edge.
	if (Base && Base->GetOwner()->IsA<AShip>())
	{
		return FVector::ZeroVector;
	}
	return Super::GetImpartedMovementBaseVelocity();
}

void USWCharacterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
	if (bMoverDrivesMovement)
	{
		if (CharacterOwner)
		{
			CharacterOwner->OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
		}
		return;
	}

	if (MovementMode == MOVE_Falling && PreviousMovementMode != MOVE_Falling)
	{
		UPrimitiveComponent* Base = CharacterOwner ? Cast<UPrimitiveComponent>(CharacterOwner->GetMovementBaseObject()) : nullptr;
		bStayBasedInAir = PreviousMovementMode == MOVE_Walking && Base
			&& Base->GetOwner()->IsA<AShip>() && !IsDeadPlayerMovement(CharacterOwner);
		if (bStayBasedInAir)
		{
			// Keep the downward base query long enough to cover the jump apex.
			const float GravityMagnitude = FMath::Abs(GetGravityZ());
			if (GravityMagnitude > KINDA_SMALL_NUMBER)
			{
				StayBasedInAirHeight = FMath::Max(StayBasedInAirHeight,
					FMath::Square(JumpZVelocity) / (2.0f * GravityMagnitude) + MaxStepHeight + 50.0f);
			}
		}
	}
	else if (MovementMode != MOVE_Falling)
	{
		bStayBasedInAir = false;
	}
	Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
}

FVector USWCharacterMovementComponent::ConstrainInputAcceleration(const FVector& InputAcceleration) const
{
	return IsDeadPlayerMovement(CharacterOwner) ? FVector::ZeroVector : Super::ConstrainInputAcceleration(InputAcceleration);
}

void USWCharacterMovementComponent::UpdateBasedMovement(float DeltaSeconds)
{
	if (bMoverDrivesMovement)
	{
		return;
	}
	USkeletalMeshComponent* Mesh = GetShipDeathRagdoll(CharacterOwner);
	TWeakObjectPtr<UPrimitiveComponent> Base = CharacterOwner ? Cast<UPrimitiveComponent>(CharacterOwner->GetMovementBaseObject()) : nullptr;
	const FVector OldLocation = UpdatedComponent ? UpdatedComponent->GetComponentLocation() : FVector::ZeroVector;
	// The engine already transports physics bodies when the base itself simulates.
	const bool bEngineTransportsBodies = Base.IsValid() && Base->IsSimulatingPhysics();
	const bool bFollowShipJump = IsFalling() && bStayBasedInAir && Base.IsValid()
		&& Base->GetOwner()->IsA<AShip>();
	const FQuat PreviousBaseRotation = OldBaseQuat;
	Super::UpdateBasedMovement(DeltaSeconds);
	if (bFollowShipJump && Cast<UPrimitiveComponent>(CharacterOwner->GetMovementBaseObject()) == Base.Get())
	{
		FVector BaseLocation;
		FQuat BaseRotation;
		if (MovementBaseUtility::GetMovementBaseTransform(CharacterOwner->GetMovementBaseInterfaceData(),
			CharacterOwner->GetBasedMovement().BoneName, BaseLocation, BaseRotation))
		{
			// Rotate player-controlled horizontal momentum with the deck while
			// preserving the standard world-vertical jump/gravity trajectory.
			const float YawDelta = (BaseRotation * PreviousBaseRotation.Inverse()).Rotator().Yaw;
			Velocity = FRotator(0.0f, YawDelta, 0.0f).RotateVector(Velocity);
		}
	}
	if (Mesh && !bEngineTransportsBodies && UpdatedComponent && Base.IsValid()
		&& Cast<UPrimitiveComponent>(CharacterOwner->GetMovementBaseObject()) == Base.Get())
	{
		const FVector Delta = UpdatedComponent->GetComponentLocation() - OldLocation;
		if (!Delta.IsNearlyZero()) Mesh->ApplyDeltaToAllPhysicsTransforms(Delta, FQuat::Identity);
	}
}

void USWCharacterMovementComponent::SmoothCorrection(const FVector& OldLocation, const FQuat& OldRotation,
	const FVector& NewLocation, const FQuat& NewRotation)
{
	if (bMoverDrivesMovement)
	{
		return;
	}
	USkeletalMeshComponent* Mesh = GetShipDeathRagdoll(CharacterOwner);
	const FVector BeforeCorrection = UpdatedComponent ? UpdatedComponent->GetComponentLocation() : FVector::ZeroVector;
	Super::SmoothCorrection(OldLocation, OldRotation, NewLocation, NewRotation);
	if (USwimmingComponent::GetNetworkDiagnosticLevel() > 0 && CharacterOwner)
	{
		if (USwimmingComponent* Swim = CharacterOwner->FindComponentByClass<USwimmingComponent>(); Swim && Swim->IsCustomSwimming())
		{
			++SwimCorrectionDiagnosticCount;
			Swim->LogNetworkDiagnostic(TEXT("Correction"), 0.0f, FString::Printf(
				TEXT("Count=%u Old=%s New=%s Error=%s ErrorCm=%.3f Before=%s After=%s RotationDeg=%.3f MeshOffset=%s"),
				SwimCorrectionDiagnosticCount, *OldLocation.ToCompactString(), *NewLocation.ToCompactString(),
				*(NewLocation - OldLocation).ToCompactString(), FVector::Dist(NewLocation, OldLocation),
				*BeforeCorrection.ToCompactString(), UpdatedComponent ? *UpdatedComponent->GetComponentLocation().ToCompactString() : TEXT("None"),
				FMath::RadiansToDegrees(OldRotation.AngularDistance(NewRotation)),
				ClientPredictionData ? *ClientPredictionData->MeshTranslationOffset.ToCompactString() : TEXT("None")));
		}
	}
	if (Mesh && UpdatedComponent)
	{
		const FVector Delta = UpdatedComponent->GetComponentLocation() - BeforeCorrection;
		if (!Delta.IsNearlyZero()) Mesh->ApplyDeltaToAllPhysicsTransforms(Delta, FQuat::Identity);
	}
}

void USWCharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
	Super::UpdateFromCompressedFlags(Flags);
	if (IsDeadPlayerMovement(CharacterOwner))
	{
		CharacterOwner->StopJumping();
		SetSwimmingVerticalInput(false, false);
		return;
	}

	const bool bDive = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
	const bool bAscend = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
	SetSwimmingVerticalInput(bDive, bAscend);
}

FNetworkPredictionData_Client* USWCharacterMovementComponent::GetPredictionData_Client() const
{
	if (!ClientPredictionData)
	{
		USWCharacterMovementComponent* MutableThis =
			const_cast<USWCharacterMovementComponent*>(this);
		MutableThis->ClientPredictionData =
			new FNetworkPredictionData_Client_SWCharacter(*this);
	}
	return ClientPredictionData;
}

bool USWCharacterMovementComponent::ValidateSurfaceWaveServerTime(
	double TransmittedTime,
	float ClientTimeStamp,
	bool bIsOldMove,
	double ServerNow) const
{
	if (!FMath::IsFinite(TransmittedTime) || TransmittedTime < 0.0
		|| TransmittedTime < ServerNow - MaxSurfaceWaveTimeAgeSeconds
		|| TransmittedTime > ServerNow + MaxSurfaceWaveTimeLeadSeconds)
	{
		return false;
	}
	if (bIsOldMove || !bHasAcceptedSurfaceWaveTimeAnchor)
	{
		return true;
	}
	const double WaveDelta = TransmittedTime - LastAcceptedSurfaceWaveServerTimeSeconds;
	const double MoveDelta = static_cast<double>(ClientTimeStamp - LastAcceptedSurfaceWaveClientTimeStamp);
	return TransmittedTime >= LastAcceptedSurfaceWaveServerTimeSeconds - SurfaceWaveTimeBackwardToleranceSeconds
		&& FMath::Abs(WaveDelta - MoveDelta) <= SurfaceWaveTimeDeltaToleranceSeconds;
}

void USWCharacterMovementComponent::MoveAutonomous(
	float ClientTimeStamp,
	float DeltaTime,
	uint8 CompressedFlags,
	const FVector& NewAccel)
{
	bForceSurfaceWaveCorrectionForCurrentMove = false;
	ClearActiveSurfaceWaveServerTime();
	ON_SCOPE_EXIT
	{
		ClearActiveSurfaceWaveServerTime();
	};

	const FCharacterNetworkMoveData* CurrentData = GetCurrentNetworkMoveData();
	const FCharacterNetworkMoveData_SWCharacter* SWData =
		static_cast<const FCharacterNetworkMoveData_SWCharacter*>(CurrentData);
	if (SWData && SWData->bHasSurfaceWaveServerTime)
	{
		const bool bAuthority = CharacterOwner && CharacterOwner->HasAuthority();
		if (!bAuthority)
		{
			SetActiveSurfaceWaveServerTime(SWData->SurfaceWaveServerTimeSeconds);
		}
		else if (const UWorld* World = GetWorld())
		{
			if (const AGameStateBase* GameState = World->GetGameState())
			{
				const bool bIsOldMove = SWMoveDataContainer.IsOldMoveData(CurrentData);
				const double ServerNow = static_cast<double>(GameState->GetServerWorldTimeSeconds());
				if (ValidateSurfaceWaveServerTime(
					SWData->SurfaceWaveServerTimeSeconds, ClientTimeStamp, bIsOldMove, ServerNow))
				{
					SetActiveSurfaceWaveServerTime(SWData->SurfaceWaveServerTimeSeconds);
					if (!bIsOldMove)
					{
						bHasAcceptedSurfaceWaveTimeAnchor = true;
						LastAcceptedSurfaceWaveServerTimeSeconds = SWData->SurfaceWaveServerTimeSeconds;
						LastAcceptedSurfaceWaveClientTimeStamp = ClientTimeStamp;
					}
				}
				else if (SWMoveDataContainer.IsNewMoveData(CurrentData))
				{
					bForceSurfaceWaveCorrectionForCurrentMove = true;
				}
			}
		}
	}

	if (USwimmingComponent::GetNetworkDiagnosticLevel() > 0 && CharacterOwner && SWData && SWData->bHasSurfaceWaveServerTime)
	{
		if (CharacterOwner->HasAuthority() && SWMoveDataContainer.IsNewMoveData(CurrentData) && !SWData->MovementBasePhysicsObjectOwner)
			if (USwimmingComponent* Swim = CharacterOwner->FindComponentByClass<USwimmingComponent>())
				Swim->LogPairedWaterProbe(TEXT("ServerReceive"), ClientTimeStamp, SWData->SurfaceWaveServerTimeSeconds,
					SWData->Location, DeltaTime, bHasActiveSurfaceWaveServerTime);
		const double Now = FPlatformTime::Seconds();
		if (bForceSurfaceWaveCorrectionForCurrentMove || USwimmingComponent::GetNetworkDiagnosticLevel() > 1
			|| Now - LastSwimMoveDiagnosticTime >= 0.1)
		{
			LastSwimMoveDiagnosticTime = Now;
			if (USwimmingComponent* Swim = CharacterOwner->FindComponentByClass<USwimmingComponent>())
				Swim->LogNetworkDiagnostic(TEXT("MoveTime"), DeltaTime, FString::Printf(
					TEXT("ClientStamp=%.6f Flags=%u SentWaveT=%.6f ActiveWaveT=%.6f AnchorWaveT=%.6f AnchorStamp=%.6f Accepted=%d ForceCorrection=%d OldMove=%d NewMove=%d InputAccel=%s"),
					ClientTimeStamp, uint32(CompressedFlags), SWData->SurfaceWaveServerTimeSeconds, ActiveSurfaceWaveServerTimeSeconds,
					LastAcceptedSurfaceWaveServerTimeSeconds, LastAcceptedSurfaceWaveClientTimeStamp, bHasActiveSurfaceWaveServerTime,
					bForceSurfaceWaveCorrectionForCurrentMove, SWMoveDataContainer.IsOldMoveData(CurrentData),
					SWMoveDataContainer.IsNewMoveData(CurrentData), *NewAccel.ToCompactString()));
		}
	}
	Super::MoveAutonomous(ClientTimeStamp, DeltaTime, CompressedFlags,
		IsDeadPlayerMovement(CharacterOwner) ? FVector::ZeroVector : NewAccel);
}

void USWCharacterMovementComponent::SendClientAdjustment()
{
	if (bMoverDrivesMovement)
	{
		return;
	}
	const UNetConnection* Connection = CharacterOwner ? CharacterOwner->GetNetConnection() : nullptr;
	if (Connection && !Connection->IsNetReady())
	{
		// The net driver drops unreliable movement responses while saturated.
		// Keep the pending response and retry as soon as the connection can send it.
		return;
	}
	Super::SendClientAdjustment();
}

void USWCharacterMovementComponent::OnClientTimeStampResetDetected()
{
	Super::OnClientTimeStampResetDetected();
	if (bHasAcceptedSurfaceWaveTimeAnchor)
	{
		LastAcceptedSurfaceWaveClientTimeStamp -= MinTimeBetweenTimeStampResets;
	}
}

void USWCharacterMovementComponent::ResetPredictionData_Client()
{
	Super::ResetPredictionData_Client();
	ResetSurfaceWavePrediction(TEXT("ClientPredictionReset"));
}

void USWCharacterMovementComponent::ResetPredictionData_Server()
{
	Super::ResetPredictionData_Server();
	ResetSurfaceWavePrediction(TEXT("ServerPredictionReset"));
}

void USWCharacterMovementComponent::ResetSurfaceWavePrediction(const TCHAR* Reason)
{
	if (USwimmingComponent::GetNetworkDiagnosticLevel() > 0 && bHasAcceptedSurfaceWaveTimeAnchor)
		UE_LOG(LogTemp, Display, TEXT("[SwimNetReset] Reason=%s Pawn=%s Role=%d PreviousWaveT=%.9f PreviousStamp=%.9f"),
			Reason, *GetNameSafe(CharacterOwner), CharacterOwner ? int32(CharacterOwner->GetLocalRole()) : -1,
			LastAcceptedSurfaceWaveServerTimeSeconds, LastAcceptedSurfaceWaveClientTimeStamp);
	// Possession changes reset CMC timestamps; anchors from the old prediction session cannot validate new moves.
	ClearActiveSurfaceWaveServerTime();
	bHasAcceptedSurfaceWaveTimeAnchor = false;
	LastAcceptedSurfaceWaveServerTimeSeconds = 0.0;
	LastAcceptedSurfaceWaveClientTimeStamp = 0.0f;
	bForceSurfaceWaveCorrectionForCurrentMove = false;
	LastSwimMoveDiagnosticTime = -1.0;
}

void USWCharacterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
	Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
	if (const ABasePlayer* Player = Cast<ABasePlayer>(CharacterOwner);
		Player && Player->ShouldKeepCharacterMovementOnDeath()) return;

	if (MovementMode == MOVE_Walking)
	{
		UPrimitiveComponent* Base = CharacterOwner ? Cast<UPrimitiveComponent>(CharacterOwner->GetMovementBaseObject()) : nullptr;
		AShip* Ship = Base ? Cast<AShip>(Base->GetOwner()) : nullptr;
		LastStandingShip = Ship;
	}
	else if (MovementMode == MOVE_Swimming || CustomMovementMode == static_cast<uint8>(ECustomMovementMode::CMOVE_Swimming))
	{
		LastStandingShip = nullptr;
	}

	if (ACharacter* CharOwner = CharacterOwner)
	{
		if (USwimmingComponent* SwimComp = CharOwner->FindComponentByClass<USwimmingComponent>())
		{
			SwimComp->CheckWaterTransitions(DeltaSeconds);
		}
	}
}

bool USWCharacterMovementComponent::ServerExceedsAllowablePositionError(
	float ClientTimeStamp,
	float DeltaTime,
	const FVector& Accel,
	const FVector& ClientWorldLocation,
	const FVector& RelativeClientLocation,
	FMovementBaseInterfaceData* ClientMovementBase,
	FName ClientBaseBoneName,
	uint8 ClientMovementMode)
{
	if (bForceSurfaceWaveCorrectionForCurrentMove)
	{
		if (USwimmingComponent::GetNetworkDiagnosticLevel() > 0 && CharacterOwner)
			if (USwimmingComponent* Swim = CharacterOwner->FindComponentByClass<USwimmingComponent>())
				Swim->LogNetworkDiagnostic(TEXT("ServerError"), DeltaTime, TEXT("Reason=InvalidWaveTime ForceCorrection=1"));
		return true;
	}
	const bool bExceedsDefaultTolerance = Super::ServerExceedsAllowablePositionError(
		ClientTimeStamp,
		DeltaTime,
		Accel,
		ClientWorldLocation,
		RelativeClientLocation,
		ClientMovementBase,
		ClientBaseBoneName,
		ClientMovementMode);
	if (USwimmingComponent::GetNetworkDiagnosticLevel() > 0 && CharacterOwner)
		if (USwimmingComponent* Swim = CharacterOwner->FindComponentByClass<USwimmingComponent>(); Swim && Swim->IsCustomSwimming() && bExceedsDefaultTolerance)
			Swim->LogNetworkDiagnostic(TEXT("ServerError"), DeltaTime, FString::Printf(
				TEXT("Reason=Position ClientStamp=%.6f ClientPos=%s ServerPos=%s ErrorCm=%.3f ClientMode=%u ServerMode=%u ClientBase=%s ServerBase=%s"),
				ClientTimeStamp, *ClientWorldLocation.ToCompactString(), *CharacterOwner->GetActorLocation().ToCompactString(),
				FVector::Dist(ClientWorldLocation, CharacterOwner->GetActorLocation()), uint32(ClientMovementMode), uint32(PackNetworkMovementMode()),
				*GetNameSafe(ClientMovementBase ? ClientMovementBase->GetMovementBaseObject() : nullptr),
				*GetNameSafe(CharacterOwner->GetMovementBaseObject())));

	if (!bExceedsDefaultTolerance)
	{
		return false;
	}

	float RelativeError = 0.0f;
	if (CanUseShipBasedClientPosition(
		RelativeClientLocation,
		ClientMovementBase,
		ClientBaseBoneName,
		ClientMovementMode,
		RelativeError))
	{
		return false;
	}

	return true;
}

bool USWCharacterMovementComponent::ServerShouldUseAuthoritativePosition(
	float ClientTimeStamp,
	float DeltaTime,
	const FVector& Accel,
	const FVector& ClientWorldLocation,
	const FVector& RelativeClientLocation,
	FMovementBaseInterfaceData* ClientMovementBase,
	FName ClientBaseBoneName,
	uint8 ClientMovementMode)
{
	float RelativeError = 0.0f;
	if (CanUseShipBasedClientPosition(
		RelativeClientLocation,
		ClientMovementBase,
		ClientBaseBoneName,
		ClientMovementMode,
		RelativeError))
	{
		// Reconstructing ClientWorldLocation from the server's current ship
		// transform maps the client's predicted base-relative result onto the
		// authoritative ship without requiring both game threads to sample the
		// async physics body on the same render frame.
		return true;
	}

	return Super::ServerShouldUseAuthoritativePosition(
		ClientTimeStamp,
		DeltaTime,
		Accel,
		ClientWorldLocation,
		RelativeClientLocation,
		ClientMovementBase,
		ClientBaseBoneName,
		ClientMovementMode);
}

bool USWCharacterMovementComponent::CanUseShipBasedClientPosition(
	const FVector& RelativeClientLocation,
	const FMovementBaseInterfaceData* ClientMovementBase,
	FName ClientBaseBoneName,
	uint8 ClientMovementMode,
	float& OutRelativeError) const
{
	OutRelativeError = TNumericLimits<float>::Max();

	if (ShipBasedClientAuthorityMaxError <= 0.0f
		|| !CharacterOwner
		|| !UpdatedComponent
		|| !(MovementMode == MOVE_Walking || (MovementMode == MOVE_Falling && bStayBasedInAir))
		|| PackNetworkMovementMode() != ClientMovementMode
		|| !ClientMovementBase || !ClientMovementBase->IsValid())
	{
		return false;
	}

	const FMovementBaseInterfaceData* ServerMovementBase = CharacterOwner->GetMovementBaseInterfaceData();
	AShip* ClientShip = Cast<AShip>(ClientMovementBase->GetMovementBaseObjectOwner());
	AShip* ServerShip = ServerMovementBase && ServerMovementBase->IsValid()
		? Cast<AShip>(ServerMovementBase->GetMovementBaseObjectOwner()) : nullptr;
	if (ServerShip)
	{
		const_cast<USWCharacterMovementComponent*>(this)->LastStandingShip = ServerShip;
	}
	if (!ClientShip || ClientShip != ServerShip
		|| ClientBaseBoneName != CharacterOwner->GetBasedMovement().BoneName
		|| !MovementBaseUtility::UseRelativeLocation(ClientMovementBase)
		|| !MovementBaseUtility::UseRelativeLocation(ServerMovementBase))
	{
		return false;
	}

	FVector ServerRelativeLocation = FVector::ZeroVector;
	if (!MovementBaseUtility::TransformLocationToLocal(
		ServerMovementBase,
		CharacterOwner->GetBasedMovement().BoneName,
		UpdatedComponent->GetComponentLocation(),
		ServerRelativeLocation))
	{
		return false;
	}

	OutRelativeError = FVector::Distance(ServerRelativeLocation, RelativeClientLocation);
	return OutRelativeError <= ShipBasedClientAuthorityMaxError;
}
