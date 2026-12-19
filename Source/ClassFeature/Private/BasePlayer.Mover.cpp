#include "BasePlayer.h"

#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Animation/LocomotionAnimStateComponent.h"
#include "Animation/SWMoverGroundAnimInstance.h"
#include "BaseGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "EnhancedPlayerInput.h"
#include "GameFramework/Controller.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MoveLibrary/FloorQueryUtils.h"
#include "MoveLibrary/MoverBlackboard.h"
#include "Movement/SWMoverWalkingMode.h"
#include "Movement/SWDeckMoverProbe.h"
#include "Movement/SWMoverSwimmingMode.h"
#include "Movement/SWMoverMontageRootMove.h"
#include "Movement/SWPlayerLocomotion.h"
#include "MoverDataModelTypes.h"
#include "SWCharacterMovementComponent.h"
#include "SwimmingComponent.h"

void ABasePlayer::InitializeMoverLocomotion()
{
	bool bEnabled = bUseMoverLocomotion;
#if WITH_EDITOR
	const UWorld* World = GetWorld();
	bEnabled |= World && World->WorldType == EWorldType::PIE &&
		FParse::Param(FCommandLine::Get(), TEXT("SWTestProductionMover"));
#endif
	auto* LegacyMovement = Cast<USWCharacterMovementComponent>(GetCharacterMovement());
	if (!bEnabled || !LegacyMovement || LocomotionMover)
	{
		return;
	}

	LocomotionMover = NewObject<USWPlayerMoverComponent>(this, TEXT("LocomotionMover"));
	LocomotionMover->SetNetAddressable();
	LocomotionMover->InputProducer = this;
	LocomotionMover->SetPrimaryVisualComponent(GetMesh());
	LocomotionMover->OnPostFinalize.AddUniqueDynamic(this, &ThisClass::OnLocomotionMoverFinalized);
	SetReplicatingMovement(false);
	LegacyMovement->UseMoverAsMovementOwner();
	bUseControllerRotationYaw = false;
	LocomotionMover->RegisterComponent();
	GetMesh()->AddTickPrerequisiteComponent(LocomotionMover);
	GetMesh()->OnAnimInitialized.AddUniqueDynamic(this, &ThisClass::BindMoverMontageSource);
	BindMoverMontageSource();

	if (auto* Settings = LocomotionMover->FindSharedSettings_Mutable<UCommonLegacyMovementSettings>())
	{
		Settings->MaxSpeed = FSWPlayerGaitSpeeds().Sprint;
		Settings->JumpUpwardsSpeed = SWPlayerLocomotion::JumpLaunchSpeed;
		Settings->bIgnoreBaseRotation = true;
	}

	// Initialize the authored trajectory predictor after the Mover has registered.
	if (UClass* AnimationClass = MoverAnimationClass.Get(); AnimationClass && GetMesh()->GetAnimClass() != AnimationClass)
	{
		GetMesh()->SetAnimInstanceClass(AnimationClass);
	}
	else if (GetMesh()->GetAnimInstance() && GetMesh()->GetAnimInstance()->IsA<USWMoverGroundAnimInstance>())
	{
		GetMesh()->InitAnim(true);
	}
}

void ABasePlayer::BindMoverMontageSource()
{
	if (UAnimInstance* Previous = MoverMontageSource.Get())
	{
		Previous->OnMontageStarted.RemoveDynamic(this, &ThisClass::OnMoverMontageStarted);
	}
	PendingMoverMontage.Reset();
	SetMoverRollMontage(nullptr, FVector::ForwardVector);
	MoverMontageSource = GetMesh()->GetAnimInstance();
	if (UAnimInstance* Current = MoverMontageSource.Get())
	{
		Current->OnMontageStarted.AddUniqueDynamic(this, &ThisClass::OnMoverMontageStarted);
	}
}

void ABasePlayer::OnMoverMontageStarted(UAnimMontage* Montage)
{
	if (GetLocalRole() != ROLE_SimulatedProxy && Montage && Montage->HasRootMotion())
	{
		PendingMoverMontage = Montage;
		if (Montage == MoverRollMontage.Get())
		{
			const auto* Animation = MoverMontageSource.Get();
			const auto* Instance = Animation ? Animation->GetActiveInstanceForMontage(Montage) : nullptr;
			MoverRollMontageInstanceId = Instance ? Instance->GetInstanceID() : INDEX_NONE;
		}
	}
}

void ABasePlayer::SetMoverHitReactionMontage(UAnimMontage* Montage)
{
	ActiveMoverHitReactionMontage = Montage;
}

void ABasePlayer::SetMoverRollMontage(UAnimMontage* Montage, const FVector& Direction)
{
	MoverRollMontage = Montage;
	MoverRollDirection = Direction.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
	MoverRollMontageInstanceId = INDEX_NONE;
}

FVector ABasePlayer::ResolveMoverRollDirection(bool* bOutHasInput) const
{
	FVector2D Axes = FVector2D::ZeroVector;
	if (!IsMoveInputIgnored())
	{
		if (!MoverMoveAxes.ContainsNaN() && MoverMoveAxes.SizeSquared() > 0.01f)
		{
			Axes = MoverMoveAxes;
		}
		else if (AnimStateComponent && !AnimStateComponent->CachedMoveInput.ContainsNaN()
			&& AnimStateComponent->CachedMoveInput.SizeSquared() > 0.01f)
		{
			Axes = AnimStateComponent->CachedMoveInput;
		}
		else if (MoveAction)
		{
			if (const auto* PC = Cast<APlayerController>(GetController()))
			{
				if (const auto* EnhancedInput = Cast<UEnhancedPlayerInput>(PC->PlayerInput))
				{
					const FVector2D LiveAxes = EnhancedInput->GetActionValue(MoveAction).Get<FVector2D>();
					if (!LiveAxes.ContainsNaN() && LiveAxes.SizeSquared() > 0.01f)
					{
						Axes = LiveAxes;
					}
				}
			}
		}
	}

	const FRotator ControlRot = GetController() ? GetController()->GetControlRotation() : GetActorRotation();
	bool bHasInput = false;
	const FVector Direction = SWPlayerLocomotion::ResolveDirectionalMoveWorld(ControlRot, Axes, GetActorRotation(), bHasInput);
	if (bOutHasInput)
	{
		*bOutHasInput = bHasInput;
	}
	return Direction;
}

bool ABasePlayer::GetMoverRollFacing(FRotator& OutFacing) const
{
	const UAnimMontage* Roll = MoverRollMontage.Get();
	const auto* ASC = GetAbilitySystemComponent();
	if (!Roll || (ASC && ASC->HasMatchingGameplayTag(State_Damaged)))
	{
		return false;
	}
	auto* Animation = MoverMontageSource.Get();
	const auto* Instance = Animation && MoverRollMontageInstanceId != INDEX_NONE
		? Animation->GetMontageInstanceForID(MoverRollMontageInstanceId) : nullptr;
	const bool bPending = PendingMoverMontage.Get() == Roll;
	if (!bPending && (!Instance || (Instance->IsStopped() && Instance->GetWeight() <= ZERO_ANIMWEIGHT_THRESH)))
	{
		return false;
	}
	OutFacing = MoverRollDirection.Rotation();
	return true;
}

void ABasePlayer::UpdateMoverMontageRootMotion()
{
	UAnimMontage* Montage = PendingMoverMontage.Get();
	if (!Montage)
	{
		return;
	}
	PendingMoverMontage.Reset();
	UAnimInstance* Animation = MoverMontageSource.Get();
	FAnimMontageInstance* Instance = Animation ? Animation->GetActiveInstanceForMontage(Montage) : nullptr;
	if (!Instance)
	{
		return;
	}

	const float PlayRate = Instance->GetPlayRate();
	const float Rate = FMath::Abs(PlayRate * Montage->RateScale);
	if (Rate <= UE_SMALL_NUMBER)
	{
		return;
	}
	const float Start = Instance->GetPosition();
	const float RemainingTime = (PlayRate >= 0.f ? Montage->GetPlayLength() - Start : Start) / Rate;
	if (RemainingTime <= UE_SMALL_NUMBER)
	{
		return;
	}

	TSharedPtr<FLayeredMove_AnimRootMotion> Move;
	const auto* Legacy = Cast<USWCharacterMovementComponent>(GetCharacterMovement());
	const bool bRolling = MoverRollMontage.Get() == Montage;
	const bool bRedirectHit = ActiveMoverHitReactionMontage.Get() == Montage && Legacy && Legacy->IsRedirectingHitReactionRootMotion();
	if (bRolling || bRedirectHit)
	{
		auto RootMove = MakeShared<FSWMoverMontageRootMove>();
		RootMove->TranslationDirection = bRedirectHit
			? Legacy->GetHitReactionRootMotionDirection() : MoverRollDirection;
		RootMove->bPreserveFacing = bRolling && !bRedirectHit;
		Move = MoveTemp(RootMove);
	}
	else
	{
		Move = MakeShared<FLayeredMove_AnimRootMotion>();
	}
	Move->DurationMs = RemainingTime * 1000.f;
	Move->MixMode = EMoveMixMode::OverrideAll;
	Move->MontageState.Montage = Montage;
	Move->MontageState.PlayRate = PlayRate;
	Move->MontageState.StartingMontagePosition = Start;
	Move->MontageState.CurrentPosition = Start;
	Move->MontageState.BlendOutTimeSeconds = Montage->GetDefaultBlendOutTime();
	Move->MontageState.bEnableAutoBlendOut = Montage->CompositeSections.IsEmpty() ||
		Montage->CompositeSections.Last().NextSectionName.IsNone();
	Instance->PushDisableRootMotion();
	LocomotionMover->CancelFeaturesWithTag(Mover_AnimRootMotion_Montage, false);
	LocomotionMover->QueueLayeredMove(Move);
}

UCharacterMoverComponent* ABasePlayer::GetLocomotionMover() const
{
	return LocomotionMover;
}

FVector ABasePlayer::GetVelocity() const
{
	return LocomotionMover ? LocomotionMover->GetVelocity() : Super::GetVelocity();
}

void ABasePlayer::SetReplicateMovement(bool bInReplicateMovement)
{
	Super::SetReplicateMovement(bInReplicateMovement && !LocomotionMover);
}

bool ABasePlayer::UsesMoverMounts() const
{
	return LocomotionMover != nullptr;
}

AActor* ABasePlayer::GetMountedStation() const
{
	return UsesMoverMounts() ? MountedStation.Get() : GetAttachParentActor();
}

void ABasePlayer::QueueMountedMove(AActor* Station, UPrimitiveComponent* Base, USceneComponent* TargetFrame,
	const FTransform& Target)
{
	const UWorld* World = GetWorld();
	if (!HasAuthority() || !LocomotionMover || !LocomotionMover->IsRegistered() || !World || World->bIsTearingDown)
	{
		return;
	}
	MountedStation = Station;
	if (Station)
	{
		PendingMoverMontage.Reset();
		SetMoverRollMontage(nullptr, FVector::ForwardVector);
		LocomotionMover->CancelFeaturesWithTag(Mover_AnimRootMotion_Montage, false);
	}

	auto Move = MakeShared<FSWMoverMountEffect>();
	Move->bMount = Station != nullptr;
	Move->Base = Base;
	Move->TargetFrame = TargetFrame;
	Move->WorldTarget = Target;
	if (TargetFrame)
	{
		Move->RelativeTarget = Target.GetRelativeTransform(TargetFrame->GetComponentTransform());
	}
	LocomotionMover->QueueInstantMovementEffect(Move);
	ForceNetUpdate();
}

bool ABasePlayer::AllowsMoverSprint() const
{
	const auto* ASC = GetAbilitySystemComponent();
	const bool bBlockedByAbility = ASC && (ASC->HasMatchingGameplayTag(State_Attacking) ||
		ASC->HasMatchingGameplayTag(State_Rolling) || ASC->HasMatchingGameplayTag(State_Damaged));
	const bool bInWater = SwimmingComponent && (SwimmingComponent->IsCustomSwimming() || SwimmingComponent->IsInShallowWater());
	return !IsMoveInputIgnored() && !bBlockedByAbility && !bInWater;
}

void ABasePlayer::ProduceInput_Implementation(int32 SimTimeMs, FMoverInputCmdContext& InputCmd)
{
	const AController* DrivingController = GetController();
	const bool bHasControl = DrivingController && !IsMoveInputIgnored() && !IsOperatingCannon();
	FRotator RollFacing;
	const bool bRollOwnsFacing = GetMoverRollFacing(RollFacing);
	const bool bAllowJumpInput = bHasControl && !bRollOwnsFacing;
	FSWPlayerLocomotionInputs Requests;
	Requests.bWantsWalk = bHasControl && bWalkInputRequested;
	Requests.bWantsSprint = bHasControl && bSprintInputHeld && AllowsMoverSprint();
	USWMoverSwimmingMode::WriteWaterInput(SwimmingComponent, Requests,
		bHasControl && (bSwimDiveInputHeld || bAutomaticSwimDiveHeld), bHasControl && bSwimAscendInputHeld);
	const FRotator Facing = bHasControl ? DrivingController->GetControlRotation() : GetActorRotation();
	// The roll's layered move owns the displacement. Preserve the live travel
	// intent so ground locomotion is ready underneath the montage blend-out.
	SWPlayerLocomotion::WriteMoverInput(InputCmd, Facing,
		bHasControl ? MoverMoveAxes : FVector2D::ZeroVector, Requests,
		bAllowJumpInput && bMoverJumpHeld, bAllowJumpInput && bMoverJumpPressed);
	if (bRollOwnsFacing)
	{
		InputCmd.InputCollection.FindOrAddMutableDataByType<FCharacterDefaultInputs>()
			.OrientationIntent = RollFacing.Vector();
	}
	if (SWDeckMover::Enabled() && LocomotionMover)
	{
		SWDeckMover::Snapshot(*LocomotionMover, TEXT("ProduceInput"), LocomotionMover->GetLastTimeStep(),
			LocomotionMover->GetSyncState(), &InputCmd, FString::Printf(TEXT("InputTimeMs=%d Control=%d"), SimTimeMs, int32(bHasControl)));
	}
	bMoverJumpPressed = false;
}

void ABasePlayer::OnLocomotionMoverFinalized(const FMoverSyncState& SyncState, const FMoverAuxStateContext& AuxState)
{
	if (SWDeckMover::Enabled() && LocomotionMover)
	{
		SWDeckMover::Snapshot(*LocomotionMover, TEXT("Finalize"), LocomotionMover->GetLastTimeStep(), SyncState,
			&LocomotionMover->GetLastInputCmd());
	}
	auto* LegacyMovement = Cast<USWCharacterMovementComponent>(GetCharacterMovement());
	const auto* State = SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	if (!LegacyMovement || !State)
	{
		return;
	}

	const bool bGrounded = LocomotionMover->IsOnGround();
	FFindFloorResult LegacyFloor;
	FFloorCheckResult Floor;
	if (const UMoverBlackboard* Blackboard = LocomotionMover->GetSimBlackboard();
		bGrounded && Blackboard && Blackboard->TryGet(CommonBlackboard::LastFloorResult, Floor))
	{
		LegacyFloor.SetFromSweep(Floor.HitResult, Floor.FloorDist, Floor.IsWalkableFloor());
		if (Floor.bLineTrace)
		{
			LegacyFloor.SetFromLineTrace(Floor.HitResult, Floor.FloorDist, Floor.LineDist, Floor.IsWalkableFloor());
		}
	}
	const bool bSwimming = SyncState.MovementMode == USWMoverSwimmingMode::ModeName;
	const EMovementMode Mode = bSwimming ? MOVE_Custom
		: bGrounded ? MOVE_Walking : LocomotionMover->IsFalling() ? MOVE_Falling : MOVE_None;
	const bool bEnteredWater = bSwimming && SwimmingComponent && !SwimmingComponent->IsCustomSwimming()
		&& GetLocalRole() != ROLE_SimulatedProxy;
	const bool bJustLanded = bGrounded && LegacyMovement->IsFalling() && LegacyFloor.IsWalkableFloor();
	if (bJustLanded && GetLocalRole() != ROLE_SimulatedProxy)
	{
		Landed(LegacyFloor.HitResult);
	}
	LegacyMovement->MirrorMoverState(Mode, State->GetVelocity_WorldSpace(), LegacyFloor,
		State->GetMovementBase(), State->GetMovementBaseBoneName(),
		bSwimming ? uint8(ECustomMovementMode::CMOVE_Swimming) : 0);
	if (SwimmingComponent)
	{
		const auto* Water = SyncState.SyncStateCollection.FindDataByType<FSWMoverSwimmingState>();
		USWMoverSwimmingMode::FinalizeWaterState(*SwimmingComponent, Water, bEnteredWater);
	}

	const bool bSprinting = LocomotionMover->GetGroundGaitState().Gait == ESWPlayerGait::Sprint;
	if (AnimStateComponent && AnimStateComponent->bIsSprinting != bSprinting)
	{
		AnimStateComponent->SetSprinting(bSprinting);
	}
}
