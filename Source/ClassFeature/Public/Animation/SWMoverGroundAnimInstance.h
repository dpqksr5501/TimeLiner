#pragma once

#include "Animation/AnimInstance.h"
#include "Animation/TrajectoryTypes.h"
#include "Animation/SWAnimNotifyState_GroundTransition.h"
#include "Animation/SWGroundLocomotionLibrary.h"
#include "BoneControllers/AnimNode_OffsetRootBone.h"
#include "PoseSearch/PoseSearchTrajectoryPredictor.h"
#include "PoseSearch/PoseSearchLibrary.h"
#include "PoseSearch/PoseSearchHistory.h"
#include "SWMoverGroundAnimInstance.generated.h"

class UMoverTrajectoryPredictor;
class USWPlayerMoverComponent;
class UAnimSequence;
class UAnimSequenceBase;
class UBlendSpace;
class FProperty;
class FStructProperty;
struct FAnimNode_BlendStack;
struct FAnimNode_SequenceEvaluatorBase;

UENUM(BlueprintType)
enum class ESWLandingDirection : uint8
{
	Forward,
	Backward,
	Left,
	Right
};

USTRUCT(BlueprintType)
struct FSWMovingLandingVariant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Sequence;

	/** First ground sample and end of impact recovery in asset seconds. */
	UPROPERTY(EditAnywhere, Category = "Locomotion")
	FVector2D PlaybackRange = FVector2D::ZeroVector;
};

USTRUCT(BlueprintType)
struct FSWJumpVariant
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TObjectPtr<UAnimSequence> Sequence;

	/** Takeoff and apex in asset seconds. */
	UPROPERTY(EditAnywhere, Category = "Locomotion")
	FVector2D AscentRange = FVector2D::ZeroVector;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	double FlightEnd = 0.;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	double FallLoopEntry = 0.;

	/** Different impact gait can require the opposite lead foot. */
	UPROPERTY(EditAnywhere, Category = "Locomotion")
	TMap<ESWPlayerGait, FSWMovingLandingVariant> LightLandingOverrides;
};

USTRUCT(BlueprintType)
struct FSWDirectionalLandingVariants
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	FSWMovingLandingVariant WalkLight;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	FSWMovingLandingVariant RunLight;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	FSWMovingLandingVariant WalkHeavy;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	FSWMovingLandingVariant RunHeavy;
};

/** Supplies the authored locomotion graph with a snapshot of the finalized Mover state. */
UCLASS(Blueprintable)
class CLASSFEATURE_API USWMoverGroundAnimInstance : public UAnimInstance, public ISWGroundTransitionReceiver
{
	GENERATED_BODY()

public:
	static const FName ProjectAirAndWaterGraphTag;
	static const FName GroundBlendStackTag;
	static const FName StandingLandingEvaluatorTag;
	static const FName MovingLandingEvaluatorTag;
	static const FName MovingTakeoffEvaluatorTag;
	static const FName MovingJumpBlendTag;
	static const FName AlternateJumpEvaluatorTag;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	TScriptInterface<IPoseSearchTrajectoryPredictorInterface> GetGroundTrajectoryPredictor() const;

	/** Adapts a database Chooser to the CMC asset fallback and separate Pose Search input. */
	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	static void ResolveCmcStateSearchInputs(const TArray<UPoseSearchDatabase*>& Databases,
		TArray<UAnimationAsset*>& FallbackClips, TArray<UObject*>& SearchAssets);

	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual ESWPlayerGait GetGroundTransitionGait_Implementation() const override;
	virtual void RequestGroundTransition_Implementation(ESWGroundTransitionRequest Request) override;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Locomotion|Ground")
	TObjectPtr<UChooserTable> GroundDatabaseChooser;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Locomotion|Ground")
	ESWGroundLocomotionStyle GroundLocomotionStyle = ESWGroundLocomotionStyle::Neutral;

	/** Each BlendSpace replaces its own zero-slope sequence in the ground loop route. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Ground")
	TArray<TObjectPtr<UBlendSpace>> ForwardSlopeLoops;

	/** Explicit forward clips from the gait's loop database, used after lateral travel. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Ground")
	TMap<ESWPlayerGait, TObjectPtr<UAnimSequence>> GroundForwardLoops;

	/** Asset playheads where the authored landing clips have absorbed the impact and recovered. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air")
	FVector2D LandingRecoveryEnd = FVector2D::ZeroVector;

	/** Descending endpoint at the recorded takeoff height for standing and moving jumps. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air")
	FVector2D JumpFlightEnd = FVector2D::ZeroVector;

	/** Fall-loop phase closest to the final standing and moving jump pose. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air")
	FVector2D FallLoopEntryFromJump = FVector2D::ZeroVector;

	/** Additional forward takeoff poses chosen from the gait at liftoff. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air")
	TMap<ESWPlayerGait, FSWJumpVariant> ForwardJumpVariants;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air")
	TMap<ESWLandingDirection, FSWJumpVariant> DirectionalJumpVariants;

	/** Normalized flight progress beyond which the landing silhouette is held. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air", meta = (ClampMin = "0.1", ClampMax = "1"))
	float AirRedirectMaxProgress = 0.85f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air", meta = (ClampMin = "0.05", ClampMax = "0.3", Units = "s"))
	float AirRedirectBlendTime = 0.22f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air", meta = (ClampMin = "0", Units = "cm/s"))
	float MinLandingImpactSpeed = 180.f;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air", meta = (ClampMin = "0", Units = "cm/s"))
	float MinMovingLandingSpeed = 35.f;

	/** Forward moving landings for gaits with a distinct authored clip. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air")
	TMap<ESWPlayerGait, FSWMovingLandingVariant> ForwardLandingVariants;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air")
	TMap<ESWPlayerGait, FSWMovingLandingVariant> ForwardHeavyLandingVariants;

	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air")
	FSWMovingLandingVariant StandingHeavyLanding;

	/** Lateral and backward landings share the forward evaluator and its pose handoff. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air")
	TMap<ESWLandingDirection, FSWDirectionalLandingVariants> DirectionalLandingVariants;

	/** Impact speed from the additional drop below the takeoff surface. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Air", meta = (ClampMin = "0", Units = "cm/s"))
	float HeavyLandingSpeedThreshold = 600.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Locomotion|Ground")
	bool bUseGroundStateController = false;

	/** The player graph reads native settings and uses the native trajectory predictor. */
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Ground")
	bool bUseNativeLocomotionGraphState = false;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	int32 GetGroundGraphBranch() const { return bUseGroundStateController ? 1 : 0; }

	// Use the ground-only search while the airborne and swimming pose branches own presentation.
	UPROPERTY(EditDefaultsOnly, Category = "Locomotion|Ground")
	bool bKeepGroundSearchActiveInAir = false;

	/** Publishes the runtime settings consumed by the shared GASP graphs on the game thread. */
	UFUNCTION(BlueprintCallable, Category = "Locomotion|Ground")
	void RefreshCmcRuntimeSettings();

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	FTransformTrajectory PredictGroundStrafeTrajectory(const FTransformTrajectory& Trajectory) const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	bool UseGroundFootIK() const { return UseGroundPoseCorrections() && !bMounted; }

	UFUNCTION(BlueprintPure, Category = "Locomotion", meta = (BlueprintThreadSafe))
	bool UseProjectAirAndWaterPose() const { return bUseProjectAirAndWaterPose; }

	UFUNCTION(BlueprintPure, Category = "Locomotion", meta = (BlueprintThreadSafe))
	bool UseProjectMountedPose() const { return bMounted; }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	int32 GetAirbornePoseBranch() const { return AirbornePoseBranch; }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	double GetAirborneSampleTime(int32 Branch, double RangeStart, double RangeEnd, bool bLoop) const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	UAnimSequenceBase* GetMovingLandingSequence(UAnimSequenceBase* DefaultSequence) const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	UAnimSequenceBase* GetMovingJumpSequence(UAnimSequenceBase* DefaultSequence) const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	bool UsesAlternateJumpPose() const { return bAlternateJumpPose; }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	float GetAirRedirectBlendTime() const { return AirRedirectBlendTime; }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	float GetAirRedirectAlpha() const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	UAnimSequenceBase* GetAlternateMovingJumpSequence() const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	double GetAlternateMovingJumpTime() const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Air", meta = (BlueprintThreadSafe))
	UAnimSequenceBase* GetStandingLandingSequence(UAnimSequenceBase* DefaultSequence) const;

	UFUNCTION(BlueprintPure, Category = "Locomotion", meta = (BlueprintThreadSafe))
	bool UseGroundPoseCorrections() const { return bGrounded && AirbornePoseBranch == 0 && !bFullBodyMontageOwnsPose; }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	EOffsetRootBoneMode GetPlayerRootRotationMode() const
	{
		return (AirbornePoseBranch != 0 || bFullBodyMontageOwnsPose || bRollMontageOwnsFacing)
			? EOffsetRootBoneMode::Release
			: EOffsetRootBoneMode::Accumulate;
	}

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	EOffsetRootBoneMode GetGroundRootRotationMode() const
	{
		return bAccumulateGroundLoopRotation ? EOffsetRootBoneMode::Accumulate : EOffsetRootBoneMode::Release;
	}

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	float GetGroundStrideSpeed() const { return float(GroundVelocity.Size2D()); }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	FVector GetGroundSlopeBlendInput() const { return FVector(GroundSlopeBlend, 0., 0.); }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	double GetGroundLeanX() const { return GroundLean.X; }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	double GetGroundLeanY() const { return GroundLean.Y; }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	double GetRunLeanWeight() const { return CurrentGait == ESWPlayerGait::Walk ? 0.0 : 1.0; }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	bool ResolveGroundStopTransition(bool Original) const
	{
		return Original || bGroundStopRecoveryComplete
			|| (bHasTimedGroundIdleTransition && GroundTransitionTimeRemaining <= 0.f && TravelIntent.IsNearlyZero());
	}

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	bool WantsGroundPivot() const { return bRequestedGroundPivot; }

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	bool WantsMovingTurn() const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	bool WantsIdleTurn() const
	{
		return bGrounded && FMath::Abs(PendingIdleTurnYaw) >= 35.f && GroundTransitionTimeRemaining <= 0.f;
	}

	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	void GetGroundLoopDatabases(TArray<UPoseSearchDatabase*>& Result) const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	FSWGroundLocomotionQuery GetGroundLoopChooserInput() const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	FSWGroundLocomotionQuery GetGroundStateChooserInput(uint8 State) const;

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	EPoseSearchInterruptMode ResolveGroundInterrupt(EPoseSearchInterruptMode Original) const;

	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	void MatchGroundStatePose(uint8 State, const FPoseHistoryReference& PoseHistory,
		UAnimationAsset*& Result, double& StartTime, double& BlendTime);

	UFUNCTION(BlueprintCallable, BlueprintPure = false, Category = "Locomotion|Ground", meta = (BlueprintThreadSafe))
	void PrepareCmcGroundPlayback(uint8 State, UAnimationAsset* SelectedAnimation, double SelectedTime,
		UAnimationAsset*& Animation, double& StartTime);

	UFUNCTION(BlueprintPure, Category = "Locomotion|Ground")
	bool HasBoundMoverAnimation() const { return SnapshotProperty && PlayerMover.IsValid(); }

private:
	void ResolveGroundPlayback(FSWGroundLocomotionQuery Query, UAnimationAsset*& Result, double& StartTime);
	FAnimNode_BlendStack* FindGroundBlendStack();
	void MatchLateralCycle(const UPoseSearchDatabase& Database, UAnimationAsset*& Animation, double& StartTime);
	const FAnimNode_SequenceEvaluatorBase* FindLandingEvaluator(bool bMoving) const;
	bool IsLandingRecovering(bool bMoving) const;

	UPROPERTY(Transient)
	TObjectPtr<UPoseSearchDatabase> GroundLoopDatabase;

	TWeakObjectPtr<UChooserTable> GroundLoopChooser;
	FSWGroundLocomotionQuery GroundLoopQuery;

	UPROPERTY(Transient)
	TObjectPtr<UAnimSequence> GroundEntryClip;

	UPROPERTY(Transient)
	FSWMovingLandingVariant ActiveLandingVariant;
	bool bActiveLandingMoving = false;

	UPROPERTY(Transient)
	TObjectPtr<UMoverTrajectoryPredictor> GroundTrajectoryPredictor;

	TWeakObjectPtr<USWPlayerMoverComponent> PlayerMover;
	const FStructProperty* SnapshotProperty = nullptr;
	const FStructProperty* InputStateProperty = nullptr;
	TMap<FName, const FProperty*> SnapshotFields;
	TMap<FName, const FProperty*> InputFields;
	TMap<FName, const FProperty*> CmcRuntimeSettings;
	TWeakObjectPtr<UPrimitiveComponent> PreviousMovementBase;
	FName PreviousMovementBaseBone;
	FTransform PreviousBaseTransform = FTransform::Identity;
	FVector LastAirVelocity = FVector::ZeroVector;
	FVector GroundVelocity = FVector::ZeroVector;
	FVector TravelIntent = FVector::ZeroVector;
	FVector PriorTravelIntent = FVector::ZeroVector;
	FVector GroundLoopTravelDirection = FVector::ZeroVector;
	FVector2D GroundLean = FVector2D::ZeroVector;
	FQuat ActorRotation = FQuat::Identity;
	FQuat GroundFacing = FQuat::Identity;
	FQuat MeshRotation = FQuat::Identity;
	ESWPlayerGait CurrentGait = ESWPlayerGait::Run;
	ESWPlayerGait LastTravelGait = ESWPlayerGait::Run;
	UPROPERTY(Transient, BlueprintReadOnly, Category = "Locomotion|Ground", meta = (AllowPrivateAccess = "true"))
	ESWPlayerGait PreviousTravelGait = ESWPlayerGait::Run;
	float GroundTransitionTimeRemaining = 0.f;
	float GroundEntryExitTime = 0.f;
	float PendingIdleTurnYaw = 0.f;
	float GroundSlopeBlend = 0.f;
	float PendingMovingTurnYaw = 0.f;
	float GroundStrafeYawRate = 0.f;
	int8 GroundStrafeCurve = 0;
	int8 PlayedStrafeCurve = 0;
	double TakeoffUpSpeedSquared = 0.;
	TOptional<double> LastGroundedHeight;
	UPROPERTY(Transient)
	FSWJumpVariant PrimaryJumpPose;

	UPROPERTY(Transient)
	FSWJumpVariant AlternateJumpPose;

	const FSWJumpVariant& GetSelectedJumpPose() const { return bAlternateJumpPose ? AlternateJumpPose : PrimaryJumpPose; }
	const FSWJumpVariant* FindJumpPose(ESWLandingDirection Direction) const;
	double SampleJumpPose(double RangeStart, double Apex, double FlightEnd) const;
	ESWPlayerGait JumpLaunchGait = ESWPlayerGait::Run;
	ESWLandingDirection JumpDirection = ESWLandingDirection::Forward;
	bool bAlternateJumpPose = false;
	float AirRedirectTimeRemaining = 0.f;
	double JumpLaunchHeight = 0.;
	double FallLoopEntryTime = 0.;
	float AirbornePoseElapsed[6] = {};
	int32 AirbornePoseBranch = 0;
	bool bGroundEntryMatched = false;
	bool bAccumulateGroundLoopRotation = false;
	bool bMovingTakeoff = false;
	bool bUsingJumpSequence = false;
	bool bFullBodyMontageOwnsPose = false;
	bool bRollMontageOwnsFacing = false;
	bool bHasTimedGroundIdleTransition = false;
	bool bGroundStopRecoveryComplete = false;
	float GroundStopRecoveryTime = -1.f;
	TWeakObjectPtr<UAnimSequence> GroundStopRecoveryClip;
	bool bHasPreviousActorFacing = false;
	bool bGrounded = false;
	bool bWasFalling = false;
	bool bMounted = false;
	bool bUseProjectAirAndWaterPose = false;
	bool bRequestedGroundPivot = false;
};
