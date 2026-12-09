#include "Animation/MotionMatchingAnimInstance.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "PoseSearch/AnimNode_PoseSearchHistoryCollector.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "PoseSearch/PoseSearchLibrary.h"

ESWPlayerGait UMotionMatchingAnimInstance::GetGroundTransitionGait_Implementation() const
{
    if (!CachedLocomotionStateComponent)
    {
        return ESWPlayerGait::Run;
    }
    if (CachedLocomotionStateComponent->bIsSprinting)
    {
        return ESWPlayerGait::Sprint;
    }
    return SWPlayerLocomotion::IsWalkInput(CachedLocomotionStateComponent->CachedMoveInput)
        ? ESWPlayerGait::Walk : ESWPlayerGait::Run;
}

void UMotionMatchingAnimInstance::RequestGroundTransition_Implementation(ESWGroundTransitionRequest Request)
{
    if (GroundDatabaseChooser && StateControllerPlaybackHoldState == EStateControllerPresentationState::TransitionToPivot)
    {
        // Resolve against the latest input on the next state-controller update.
        bGroundTransitionRequested = true;
    }
}

UPoseSearchDatabase* UMotionMatchingAnimInstance::ResolveGroundLoopDatabase(float DeltaSeconds)
{
    using EState = EStateControllerPresentationState;
    if (!GroundDatabaseChooser || CachedLocomotionStateComponent->bIsInAir)
    {
        bWasInGroundLoop = false;
        GroundGaitBlendRemaining = 0.f;
        return nullptr;
    }

    FSWGroundLocomotionQuery Query;
    Query.Style = GroundLocomotionStyle;
    Query.Gait = GetGroundTransitionGait_Implementation();
    const bool bMovingLand = StateControllerPlaybackHoldState == EState::TransitionToLand &&
        CachedLocomotionStateComponent->bLandWasMoving;
    if (StateControllerPlaybackHoldState == EState::TransitionToLand)
    {
        Query.Gait = CachedLocomotionStateComponent->bLandWasSprinting ? ESWPlayerGait::Sprint : ESWPlayerGait::Run;
    }

    const bool bGroundLoop = StateControllerPlaybackHoldState == EState::LocomotionLoop;
    const bool bStationary = StateControllerPlaybackHoldState == EState::IdleLoop ||
        StateControllerPlaybackHoldState == EState::TurnInPlace ||
        StateControllerPlaybackHoldState == EState::TransitionToStop ||
        (StateControllerPlaybackHoldState == EState::TransitionToLand && !bMovingLand);

    if (bGroundLoop && bWasInGroundLoop && PreviousGroundLoopGait != Query.Gait)
    {
        GroundGaitBlendRemaining = 0.3f;
    }
    else
    {
        GroundGaitBlendRemaining = bGroundLoop ? FMath::Max(0.f, GroundGaitBlendRemaining - DeltaSeconds) : 0.f;
    }
    bWasInGroundLoop = bGroundLoop;
    PreviousGroundLoopGait = Query.Gait;

    if (bGroundLoop && GroundGaitBlendRemaining > 0.f)
    {
        Query.Phase = ESWGroundLocomotionPhase::GaitTransition;
        if (UPoseSearchDatabase* Database = USWGroundLocomotionLibrary::SelectDatabase(GroundDatabaseChooser, Query))
        {
            return Database;
        }
    }

    Query.Phase = bStationary ? ESWGroundLocomotionPhase::Idle : ESWGroundLocomotionPhase::Loop;
    return USWGroundLocomotionLibrary::SelectDatabase(GroundDatabaseChooser, Query);
}

UAnimationAsset* UMotionMatchingAnimInstance::MatchGroundTransition(
    EStateControllerPresentationState State, FS_ChooserOutputs& Outputs, float& HoldDuration)
{
    if (!GroundDatabaseChooser || !GetSkelMeshComponent() || GetSkelMeshComponent()->GetAnimInstance() != this)
    {
        return nullptr;
    }

    FSWGroundLocomotionQuery Query;
    Query.Style = GroundLocomotionStyle;
    Query.Gait = GetGroundTransitionGait_Implementation();
    switch (State)
    {
    case EStateControllerPresentationState::TransitionToStart:
        Query.Phase = ESWGroundLocomotionPhase::Start;
        break;
    case EStateControllerPresentationState::TransitionToStop:
        Query.Phase = ESWGroundLocomotionPhase::Stop;
        if (StateControllerGait == EGaitIntent::Sprint)
        {
            Query.Gait = ESWPlayerGait::Sprint;
        }
        else
        {
            const bool bWasWalking = CachedLocomotionStateComponent->bStopRequested
                ? CachedLocomotionStateComponent->bStopWasWalking : CachedLocomotionStateComponent->bLastGroundMoveWasWalking;
            Query.Gait = bWasWalking ? ESWPlayerGait::Walk : ESWPlayerGait::Run;
        }
        break;
    case EStateControllerPresentationState::TransitionToPivot:
        Query.Phase = ESWGroundLocomotionPhase::Pivot;
        if (Query.Gait == ESWPlayerGait::Sprint)
        {
            Query.Gait = ESWPlayerGait::Run;
        }
        break;
    case EStateControllerPresentationState::TurnInPlace:
        Query.Phase = ESWGroundLocomotionPhase::TurnInPlace;
        break;
    default:
        return nullptr;
    }

    UPoseSearchDatabase* Database = USWGroundLocomotionLibrary::SelectDatabase(GroundDatabaseChooser, Query);
    if (!Database)
    {
        return nullptr;
    }

    if (Query.Phase == ESWGroundLocomotionPhase::TurnInPlace)
    {
        const int32 Index = FMath::RoundToInt(StateControllerTurnInPlaceIndexForChooser);
        if (Index < 1 || Index > 4)
        {
            return nullptr;
        }
        const double Direction = Index <= 2 ? -1.0 : 1.0;
        const double TargetAngle = Index == 2 || Index == 4 ? 180.0 : 90.0;
        double BestError = MAX_dbl;
        UAnimSequence* BestClip = nullptr;
        for (int32 AssetIndex = 0; AssetIndex < Database->GetNumAnimationAssets(); ++AssetIndex)
        {
            UAnimSequence* Clip = Cast<UAnimSequence>(Database->GetAnimationAsset(AssetIndex));
            if (!Clip)
            {
                continue;
            }
            const double Halfway = Clip->GetPlayLength() * 0.5;
            const double FirstYaw = Clip->ExtractRootMotionFromRange(0.0, Halfway, FAnimExtractContext()).Rotator().Yaw;
            const double LastYaw = Clip->ExtractRootMotionFromRange(Halfway, Clip->GetPlayLength(), FAnimExtractContext()).Rotator().Yaw;
            const double SignedAngle = (FirstYaw + LastYaw) * Direction;
            const double Error = FMath::Abs(SignedAngle - TargetAngle);
            if (SignedAngle > 0.0 && Error < BestError)
            {
                BestError = Error;
                BestClip = Clip;
            }
        }
        return BestClip;
    }

    const FQuat MeshRotation = GetSkelMeshComponent()->GetRelativeRotation().Quaternion();
    const FVector RequestedTravel = FRotator(0.0, -45.0 * int32(StateControllerMovementDirection), 0.0).Vector();
    const FAnimNode_PoseSearchHistoryCollector_Base* History = UPoseSearchLibrary::FindPoseHistoryNode(GroundPoseHistoryTag, this);
    const UE::PoseSearch::FPoseHistory* PoseHistory = History ? History->GetPoseHistoryPtr() : nullptr;
    float MatchedTime = 0.f;
    UAnimSequence* BestClip = USWGroundLocomotionLibrary::MatchDirectionalSequence(*this, *Database, PoseHistory,
        Query.Phase, RequestedTravel, MeshRotation, MatchedTime);
    if (BestClip)
    {
        USWGroundLocomotionLibrary::ResolveTransitionPlaybackRange(*BestClip, Query.Phase, MatchedTime, Outputs.StartTime, HoldDuration);
    }
    return BestClip;
}
