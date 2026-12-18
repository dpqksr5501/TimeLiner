// Fill out your copyright notice in the Description page of Project Settings.

#include "GAS/Ability/GA_PlayerHitReaction.h"
#include "Recovery/AbilityTask_MonitorStuckRecovery.h"

#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Animation/AnimMontage.h"
#include "BasePlayer.h"
#include "BaseGameplayTags.h"
#include "DefaultMovementSet/CharacterMoverComponent.h"
#include "Movement/SWMoverMontageRootMove.h"
#include "SWCharacterMovementComponent.h"

bool UGA_PlayerHitReaction::CanActivateAbility(const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, const FGameplayTagContainer* SourceTags,
	const FGameplayTagContainer* TargetTags, FGameplayTagContainer* OptionalRelevantTags) const
{
	const ABasePlayer* Player = ActorInfo ? Cast<ABasePlayer>(ActorInfo->AvatarActor.Get()) : nullptr;
	return (!Player || !Player->IsMountedForDamage())
		&& Super::CanActivateAbility(Handle, ActorInfo, SourceTags, TargetTags, OptionalRelevantTags);
}

UAnimMontage* UGA_PlayerHitReaction::GetHitReactionMontage(EBaseHitReactionDirection Direction) const
{
	if (UAnimMontage* Authored = Super::GetHitReactionMontage(Direction)) return Authored;
	// A player without a side clip can reuse the upper-body flinch. The original
	// impact direction still drives both Mover and CMC, including sideways pushes.
	const bool bSide = Direction == EBaseHitReactionDirection::Left || Direction == EBaseHitReactionDirection::Right;
	return bSide ? FrontHitReactionMontage.Get() : nullptr;
}

void UGA_PlayerHitReaction::OnHitReactionActivated(
	const FGameplayEventData& TriggerEventData,
	float DamageAmount,
	EBaseHitReactionDirection Direction)
{
	Super::OnHitReactionActivated(TriggerEventData, DamageAmount, Direction);

	ABasePlayer* Player = Cast<ABasePlayer>(GetAvatarActorFromActorInfo());
	HitReactingPlayer = Player;
	if (Player)
	{
		UAbilityTask_MonitorStuckRecovery::MonitorStuckRecovery(this)->ReadyForActivation();
		Player->bIsHitReacting = true;
		if (Player->GetLocomotionMover())
		{
			Player->SetMoverHitReactionMontage(GetHitReactionMontage(Direction));
		}

		if (USWCharacterMovementComponent* Movement =
			Cast<USWCharacterMovementComponent>(Player->GetCharacterMovement()))
		{
			const FVector RootMotionDirection = ResolveRootMotionDirection(TriggerEventData, Direction);
			Movement->BeginHitReactionRootMotion(RootMotionDirection);
			HitReactionMovementComponent = Movement;
			StartFallbackRootMotion(Direction, RootMotionDirection);
		}
	}
}

FVector UGA_PlayerHitReaction::ResolveRootMotionDirection(
	const FGameplayEventData& TriggerEventData,
	EBaseHitReactionDirection Direction) const
{
	const AActor* Avatar = GetAvatarActorFromActorInfo();
	if (!Avatar)
	{
		return FVector::ZeroVector;
	}

	FVector SourceLocation = FVector::ZeroVector;
	if (TryGetHitReactionSourceLocation(TriggerEventData, SourceLocation))
	{
		FVector AwayFromSource = Avatar->GetActorLocation() - SourceLocation;
		AwayFromSource.Z = 0.0f;
		if (AwayFromSource.Normalize())
		{
			return AwayFromSource;
		}
	}

	switch (Direction)
	{
	case EBaseHitReactionDirection::Front:
		return -Avatar->GetActorForwardVector();
	case EBaseHitReactionDirection::Back:
		return Avatar->GetActorForwardVector();
	case EBaseHitReactionDirection::Left:
		return Avatar->GetActorRightVector();
	case EBaseHitReactionDirection::Right:
		return -Avatar->GetActorRightVector();
	default:
		return -Avatar->GetActorForwardVector();
	}
}

void UGA_PlayerHitReaction::StartFallbackRootMotion(
	EBaseHitReactionDirection Direction,
	const FVector& WorldDirection)
{
	const UAnimMontage* Montage = GetHitReactionMontage(Direction);
	if ((Montage && Montage->HasRootMotion())
		|| WorldDirection.IsNearlyZero()
		|| FallbackRootMotionStrength <= 0.0f
		|| FallbackRootMotionDuration <= 0.0f)
	{
		return;
	}

	if (const ABasePlayer* Player = HitReactingPlayer.Get())
	{
		if (UCharacterMoverComponent* Mover = Player->GetLocomotionMover())
		{
			auto Push = MakeShared<FSWMoverHitReactionPush>();
			Push->Velocity = WorldDirection * FallbackRootMotionStrength;
			Push->DurationMs = FallbackRootMotionDuration * 1000.f;
			Push->MixMode = EMoveMixMode::OverrideVelocity;
			Push->FinishVelocitySettings.ClampVelocity = 120.f;
			Push->FinishVelocitySettings.FinishVelocityMode = ELayeredMoveFinishVelocityMode::ClampVelocity;
			Mover->QueueLayeredMove(Push);
			return;
		}
	}

	FallbackRootMotionTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
		this,
		FName(TEXT("HitReactionFallbackRootMotion")),
		WorldDirection,
		FallbackRootMotionStrength,
		FallbackRootMotionDuration,
		false,
		nullptr,
		ERootMotionFinishVelocityMode::ClampVelocity,
		FVector::ZeroVector,
		120.0f,
		true);
	if (FallbackRootMotionTask)
	{
		FallbackRootMotionTask->ReadyForActivation();
	}
}

void UGA_PlayerHitReaction::EndAbility(
	const FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo,
	bool bReplicateEndAbility,
	bool bWasCancelled)
{
	if (ABasePlayer* Player = HitReactingPlayer.Get())
	{
		Player->bIsHitReacting = false;
		if (UCharacterMoverComponent* Mover = Player->GetLocomotionMover())
		{
			Player->SetMoverHitReactionMontage(nullptr);
			Mover->CancelFeaturesWithTag(GameplayAbility_HitReaction, true);
		}
	}
	if (USWCharacterMovementComponent* Movement = HitReactionMovementComponent.Get())
	{
		Movement->EndHitReactionRootMotion();
	}
	HitReactionMovementComponent.Reset();
	FallbackRootMotionTask = nullptr;
	HitReactingPlayer.Reset();

	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
