#include "Movement/SWMoverMontageRootMove.h"

#include "BaseGameplayTags.h"
#include "MoverSimulationTypes.h"
#include "Movement/SWPlayerLocomotion.h"
#include "SWCharacterMovementComponent.h"

bool FSWMoverMontageRootMove::GenerateMove(const FMoverTickStartData& StartState, const FMoverTimeStep& TimeStep,
	const UMoverComponent* Mover, UMoverBlackboard* Blackboard, FProposedMove& Proposed)
{
	if (!Super::GenerateMove(StartState, TimeStep, Mover, Blackboard, Proposed))
	{
		return false;
	}
	const FTransform Motion(FQuat::Identity, Proposed.LinearVelocity);
	Proposed.LinearVelocity = USWCharacterMovementComponent::RedirectRootMotionTranslation(Motion, TranslationDirection).GetTranslation();
	if (bPreserveFacing)
	{
		Proposed.AngularVelocityDegrees = FVector::ZeroVector;
		const auto* SyncState = StartState.SyncState.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
		const double StepSeconds = TimeStep.StepMs * 0.001;
		if (SyncState && StepSeconds > UE_SMALL_NUMBER)
		{
			Proposed.AngularVelocityDegrees.Z = SWPlayerLocomotion::ComputeRollTurnYawRate(
				SyncState->GetOrientation_WorldSpace().Yaw, TranslationDirection.Rotation().Yaw, StepSeconds);
		}
	}
	return true;
}

FLayeredMoveBase* FSWMoverMontageRootMove::Clone() const
{
	return new FSWMoverMontageRootMove(*this);
}

void FSWMoverMontageRootMove::NetSerialize(FArchive& Ar)
{
	Super::NetSerialize(Ar);
	Ar << TranslationDirection;
	Ar.SerializeBits(&bPreserveFacing, 1);
}

UScriptStruct* FSWMoverMontageRootMove::GetScriptStruct() const
{
	return StaticStruct();
}

FSWMoverHitReactionPush::FSWMoverHitReactionPush()
{
	ApplyFinishVelocityClamp();
}

void FSWMoverHitReactionPush::ApplyFinishVelocityClamp()
{
	FinishVelocitySettings.FinishVelocityMode = ELayeredMoveFinishVelocityMode::ClampVelocity;
	FinishVelocitySettings.ClampVelocity = 120.f;
}

void FSWMoverHitReactionPush::NetSerialize(FArchive& Ar)
{
	Super::NetSerialize(Ar);
	// UE 5.8.3 omits finish settings on save. Reused moves also need the hit reaction clamp.
	if (Ar.IsLoading() && !Ar.IsError())
	{
		ApplyFinishVelocityClamp();
	}
}

bool FSWMoverHitReactionPush::GenerateMove_Async(const FMoverTickStartData& StartState, const FMoverTimeStep& TimeStep,
	UMoverBlackboard* Blackboard, FProposedMove& Proposed)
{
	if (!Super::GenerateMove_Async(StartState, TimeStep, Blackboard, Proposed))
	{
		return false;
	}
	// The proposed push keeps gravity. UE 5.8's residual clamp reads the move's stored OverrideVelocity mode.
	Proposed.MixMode = EMoveMixMode::OverrideAllExceptVerticalVelocity;
	return true;
}

bool FSWMoverHitReactionPush::HasGameplayTag(FGameplayTag TagToFind, bool bExactMatch) const
{
	const FGameplayTag HitTag = GameplayAbility_HitReaction;
	return (bExactMatch ? HitTag.MatchesTagExact(TagToFind) : HitTag.MatchesTag(TagToFind))
		|| Super::HasGameplayTag(TagToFind, bExactMatch);
}
