#include "Animation/SWMoverGroundAnimInstance.h"
#include "BasePlayer.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

#include "Animation/AnimClassInterface.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSubsystem_Tag.h"
#include "Animation/AnimTypes.h"
#include "Animation/BlendSpace.h"
#include "AnimNodes/AnimNode_SequenceEvaluator.h"
#include "AnimNodes/AnimNode_TwoWayBlend.h"
#include "BlendStack/AnimNode_BlendStack.h"
#include "Chooser.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "MoveLibrary/FloorQueryUtils.h"
#include "MoveLibrary/MoverBlackboard.h"
#include "Movement/SWMoverWalkingMode.h"
#include "MoverPoseSearchTrajectoryPredictor.h"
#include "MoverDataModelTypes.h"
#include "PoseSearch/AnimNode_PoseSearchHistoryCollector.h"
#include "PoseSearch/PoseSearchContext.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "PoseSearch/PoseSearchHistory.h"
#include "PoseSearch/PoseSearchIndex.h"
#include "PoseSearch/PoseSearchSchema.h"
#include "UObject/UnrealType.h"

DEFINE_LOG_CATEGORY_STATIC(LogSWGroundHandoff, Log, All);

const FName USWMoverGroundAnimInstance::ProjectAirAndWaterGraphTag(TEXT("ProjectAirAndWater"));
const FName USWMoverGroundAnimInstance::GroundBlendStackTag(TEXT("State Machine Blend Stack"));
const FName USWMoverGroundAnimInstance::StandingLandingEvaluatorTag(TEXT("SW Standing Landing"));
const FName USWMoverGroundAnimInstance::MovingLandingEvaluatorTag(TEXT("SW Moving Landing"));
const FName USWMoverGroundAnimInstance::MovingTakeoffEvaluatorTag(TEXT("SW Moving Takeoff"));
const FName USWMoverGroundAnimInstance::MovingJumpBlendTag(TEXT("SW Moving Air Blend"));
const FName USWMoverGroundAnimInstance::AlternateJumpEvaluatorTag(TEXT("SW Alternate Moving Takeoff"));

namespace
{
constexpr double MinJumpLaunchSpeed = 30.0;

FFloatInterval GetLateralSamplingRange(const UPoseSearchDatabase& Database, int32 AssetIndex)
{
#if WITH_EDITORONLY_DATA
	return Database.GetDatabaseAnimationAsset(AssetIndex)->GetSamplingRange();
#else
	// Cook strips the authored range. Use the indexed sequence samples, including split segments.
	const int32 Rate = Database.Schema ? Database.Schema->SampleRate : 0;
	FFloatInterval Range;
	if (Rate > 0)
	{
		for (const auto& Segment : Database.GetSearchIndex().Assets)
		{
			if (Segment.GetSourceAssetIdx() == AssetIndex && Segment.GetNumPoses() > 0)
			{
				Range.Include(Segment.GetFirstSampleTime(Rate));
				Range.Include(Segment.GetLastSampleTime(Rate));
			}
		}
	}
	return Range.IsValid() ? Range : FFloatInterval(0.f, 0.f);
#endif
}

enum class EAirbornePose : int32
{
	Ground,
	Takeoff,
	MovingTakeoff,
	Fall,
	Land,
	MovingLand
};

using FAnimationFieldMap = TMap<FName, const FProperty*>;

// Values of E_ExperimentalStateMachineState in the authored donor graph.
enum class EGroundState : uint8
{
	IdleLoop = 0,
	TransitionToIdle = 1,
	LocomotionLoop = 2,
	TransitionToLocomotion = 3,
	IdleBreak = 6
};

void CacheAnimationFields(const UScriptStruct& Struct, FAnimationFieldMap& Fields)
{
	for (TFieldIterator<FProperty> It(&Struct); It; ++It)
	{
		Fields.Add(FName(It->GetAuthoredName()), *It);
	}
}

template<typename T>
void WriteStruct(const FAnimationFieldMap& Fields, void* Container, FName Field, const T& Value)
{
	const auto* Property = CastField<FStructProperty>(Fields.FindRef(Field));
	if (Property && Property->Struct == TBaseStructure<T>::Get())
	{
		*Property->ContainerPtrToValuePtr<T>(Container) = Value;
	}
}

void WriteBool(const FAnimationFieldMap& Fields, void* Container, FName Field, bool bValue)
{
	if (const auto* Property = CastField<FBoolProperty>(Fields.FindRef(Field)))
	{
		Property->SetPropertyValue_InContainer(Container, bValue);
	}
}

void WriteNumber(const FAnimationFieldMap& Fields, void* Container, FName Field, double Value)
{
	if (const auto* Property = CastField<FNumericProperty>(Fields.FindRef(Field)); Property && Property->IsFloatingPoint())
	{
		Property->SetFloatingPointPropertyValue(Property->ContainerPtrToValuePtr<void>(Container), Value);
	}
}

void WriteInt(const FAnimationFieldMap& Fields, void* Container, FName Field, int32 Value)
{
	if (const auto* Property = CastField<FIntProperty>(Fields.FindRef(Field)))
	{
		Property->SetPropertyValue_InContainer(Container, Value);
	}
}

const FName OffsetRootBoneEnabledField(TEXT("OffsetRootBoneEnabled"));
const FName MMDatabaseLODField(TEXT("MMDatabaseLOD"));
const FName OffsetRootTranslationRadiusField(TEXT("OffsetRootTranslationRadius"));
const FName UseThreadSafeUpdateAnimationField(TEXT("UseThreadSafeUpdateAnimation"));
const FName LocomotionSetupField(TEXT("LocomotionSetup"));
const FName UseExperimentalStateMachineField(TEXT("UseExperimentalStateMachine"));
const FName FootPlacementModeField(TEXT("FootPlacementMode"));
const FName FootPlacementEnabledField(TEXT("FootPlacement_Enable"));
const FName FootPlacementDebugField(TEXT("FootPlacement_Debug"));
const FName HasMoverField(TEXT("HasMover"));
const FName HasOwningActorField(TEXT("HasOwningActor"));
const FName NetworkRoleField(TEXT("NetworkRole"));

void WriteSampleEnum(const FAnimationFieldMap& Fields, void* Container, FName Field, uint8 Value)
{
	if (const auto* Property = CastField<FByteProperty>(Fields.FindRef(Field)); Property && Property->Enum)
	{
		Property->SetPropertyValue_InContainer(Container, Value);
	}
}

// Ground slope spaces have three non-mirrored samples along X. Use the
// nearest sample for the contact/pose handoff and the shared normalized time.
UAnimSequence* GetGroundSlopeSample(const UBlendSpace& BlendSpace, double Slope)
{
	const FBlendSample* Best = nullptr;
	for (const FBlendSample& Sample : BlendSpace.GetBlendSamples())
	{
		if (Sample.Animation && (!Best || FMath::Abs(Sample.SampleValue.X - Slope) < FMath::Abs(Best->SampleValue.X - Slope)))
		{
			Best = &Sample;
		}
	}
	return Best ? Best->Animation.Get() : nullptr;
}

ESWLandingDirection GetCardinalDirection(const FVector& Travel, const FRotator& Facing)
{
	const FVector Local = Facing.UnrotateVector(Travel);
	if (FMath::Abs(Local.X) >= FMath::Abs(Local.Y))
	{
		return Local.X >= 0.0 ? ESWLandingDirection::Forward : ESWLandingDirection::Backward;
	}
	return Local.Y < 0.0 ? ESWLandingDirection::Left : ESWLandingDirection::Right;
}

uint8 GetSampleDirection(const FVector& Travel, const FRotator& Facing)
{
	// The imported AnimBP uses the authored GASP direction values.
	switch (GetCardinalDirection(Travel.GetSafeNormal2D(), Facing))
	{
	case ESWLandingDirection::Backward: return 1;
	case ESWLandingDirection::Left: return 2;
	case ESWLandingDirection::Right: return 4;
	default: return 0;
	}
}
}

TScriptInterface<IPoseSearchTrajectoryPredictorInterface> USWMoverGroundAnimInstance::GetGroundTrajectoryPredictor() const
{
	return TScriptInterface<IPoseSearchTrajectoryPredictorInterface>(GroundTrajectoryPredictor.Get());
}

void USWMoverGroundAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();
	const APawn* Pawn = TryGetPawnOwner();
	PlayerMover = Pawn ? Pawn->FindComponentByClass<USWPlayerMoverComponent>() : nullptr;
	if (USWPlayerMoverComponent* Mover = PlayerMover.Get())
	{
		if (!GroundTrajectoryPredictor)
		{
			GroundTrajectoryPredictor = NewObject<UMoverTrajectoryPredictor>(this);
		}
		GroundTrajectoryPredictor->Setup(Mover);
	}
	else
	{
		GroundTrajectoryPredictor = nullptr;
	}
	GroundLoopDatabase = nullptr;
	GroundEntryClip = nullptr;
	ActiveLandingVariant = {};
	bActiveLandingMoving = false;
	bGroundEntryMatched = false;
	bAccumulateGroundLoopRotation = false;
	GroundEntryExitTime = 0.f;
	GroundSlopeBlend = 0.f;
	PreviousMovementBase.Reset();
	PreviousMovementBaseBone = NAME_None;
	PreviousBaseTransform = FTransform::Identity;
	LastAirVelocity = FVector::ZeroVector;
	GroundVelocity = FVector::ZeroVector;
	GroundLean = FVector2D::ZeroVector;
	TravelIntent = FVector::ZeroVector;
	PriorTravelIntent = FVector::ZeroVector;
	GroundLoopTravelDirection = FVector::ZeroVector;
	ActorRotation = FQuat::Identity;
	GroundFacing = FQuat::Identity;
	MeshRotation = FQuat::Identity;
	bWasFalling = false;
	bGrounded = false;
	bMounted = false;
	bUseProjectAirAndWaterPose = false;
	AirbornePoseBranch = int32(EAirbornePose::Ground);
	LastGroundedHeight.Reset();
	PrimaryJumpPose = {};
	AlternateJumpPose = {};
	bAlternateJumpPose = false;
	AirRedirectTimeRemaining = 0.f;
	JumpLaunchHeight = 0.;
	FallLoopEntryTime = 0.;
	TakeoffUpSpeedSquared = 0.;
	for (float& Time : AirbornePoseElapsed)
	{
		Time = 0.f;
	}
	bMovingTakeoff = false;
	bUsingJumpSequence = false;
	bFullBodyMontageOwnsPose = false;
	bRollMontageOwnsFacing = false;
	bRequestedGroundPivot = false;
	CurrentGait = ESWPlayerGait::Run;
	LastTravelGait = ESWPlayerGait::Run;
	PreviousTravelGait = ESWPlayerGait::Run;
	GroundTransitionTimeRemaining = 0.f;
	PendingIdleTurnYaw = 0.f;
	PendingMovingTurnYaw = 0.f;
	GroundStrafeYawRate = 0.f;
	GroundStrafeCurve = 0;
	PlayedStrafeCurve = 0;
	bHasTimedGroundIdleTransition = false;
	bGroundStopRecoveryComplete = false;
	GroundStopRecoveryTime = -1.f;
	GroundStopRecoveryClip.Reset();
	bHasPreviousActorFacing = false;

	CmcRuntimeSettings.Reset();
	for (FName Field : {OffsetRootBoneEnabledField, MMDatabaseLODField, OffsetRootTranslationRadiusField,
		UseThreadSafeUpdateAnimationField, LocomotionSetupField, UseExperimentalStateMachineField,
		FootPlacementModeField, FootPlacementEnabledField, FootPlacementDebugField, HasMoverField, HasOwningActorField, NetworkRoleField})
	{
		if (const FProperty* Property = FindFProperty<FProperty>(GetClass(), Field))
		{
			CmcRuntimeSettings.Add(Field, Property);
		}
	}
	SnapshotFields.Reset();
	InputFields.Reset();
	SnapshotProperty = FindFProperty<FStructProperty>(GetClass(), TEXT("CharacterProperties"));
	InputStateProperty = nullptr;
	if (bUseNativeLocomotionGraphState)
	{
		RefreshCmcRuntimeSettings();
	}
	if (SnapshotProperty && SnapshotProperty->Struct)
	{
		CacheAnimationFields(*SnapshotProperty->Struct, SnapshotFields);
		InputStateProperty = CastField<FStructProperty>(SnapshotFields.FindRef(TEXT("InputState")));
		if (InputStateProperty && InputStateProperty->Struct)
		{
			CacheAnimationFields(*InputStateProperty->Struct, InputFields);
		}
	}
}

void USWMoverGroundAnimInstance::RefreshCmcRuntimeSettings()
{
	check(IsInGameThread());
	const IConsoleManager& Console = IConsoleManager::Get();
	static const IConsoleVariable* const OffsetRoot = Console.FindConsoleVariable(TEXT("a.AnimNode.OffsetRootBone.Enable"));
	static const IConsoleVariable* const DatabaseLOD = Console.FindConsoleVariable(TEXT("DDCvar.MMDatabaseLOD"));
	static const IConsoleVariable* const TranslationRadius = Console.FindConsoleVariable(TEXT("DDCvar.OffsetRootBone.TranslationRadius"));
	static const IConsoleVariable* const ThreadSafeUpdate = Console.FindConsoleVariable(TEXT("DDCVar.ThreadSafeAnimationUpdate.Enable"));
	static const IConsoleVariable* const FootPlacementMode = Console.FindConsoleVariable(TEXT("DDCVar.FootPlacementMode"));
	static const IConsoleVariable* const FootPlacementEnabled = Console.FindConsoleVariable(TEXT("a.AnimNode.FootPlacement.Enable"));
	static const IConsoleVariable* const FootPlacementDebug = Console.FindConsoleVariable(TEXT("a.AnimNode.FootPlacement.Debug"));

	WriteBool(CmcRuntimeSettings, this, OffsetRootBoneEnabledField,
		OffsetRoot && OffsetRoot->GetBool() && !bRollMontageOwnsFacing);
	WriteInt(CmcRuntimeSettings, this, MMDatabaseLODField, DatabaseLOD ? DatabaseLOD->GetInt() : 0);
	WriteNumber(CmcRuntimeSettings, this, OffsetRootTranslationRadiusField, TranslationRadius ? TranslationRadius->GetFloat() : 0.f);
	WriteBool(CmcRuntimeSettings, this, UseThreadSafeUpdateAnimationField, ThreadSafeUpdate && ThreadSafeUpdate->GetBool());
	WriteInt(CmcRuntimeSettings, this, LocomotionSetupField, GetGroundGraphBranch());
	WriteBool(CmcRuntimeSettings, this, UseExperimentalStateMachineField, bUseGroundStateController);
	WriteInt(CmcRuntimeSettings, this, FootPlacementModeField, FootPlacementMode ? FootPlacementMode->GetInt() : 0);
	WriteBool(CmcRuntimeSettings, this, FootPlacementEnabledField, FootPlacementEnabled && FootPlacementEnabled->GetBool());
	WriteBool(CmcRuntimeSettings, this, FootPlacementDebugField, FootPlacementDebug && FootPlacementDebug->GetBool());

	if (bUseNativeLocomotionGraphState)
	{
		const APawn* Pawn = TryGetPawnOwner();
		WriteBool(CmcRuntimeSettings, this, HasOwningActorField, Pawn != nullptr);
		WriteBool(CmcRuntimeSettings, this, HasMoverField, PlayerMover.IsValid());
		WriteSampleEnum(CmcRuntimeSettings, this, NetworkRoleField, uint8(Pawn ? Pawn->GetLocalRole() : ROLE_None));
	}
}

void USWMoverGroundAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(SW_MoverNativeAnimUpdate);
	Super::NativeUpdateAnimation(DeltaSeconds);
	bFullBodyMontageOwnsPose = GetSlotMontageGlobalWeight(TEXT("DefaultSlot")) > 0.05f;
	FRotator UnusedRollFacing;
	const ABasePlayer* RollOwner = Cast<ABasePlayer>(TryGetPawnOwner());
	bRollMontageOwnsFacing = RollOwner && RollOwner->GetMoverRollFacing(UnusedRollFacing);
	if (bUseNativeLocomotionGraphState)
	{
		RefreshCmcRuntimeSettings();
	}
	bAccumulateGroundLoopRotation = false;
	const APawn* Pawn = TryGetPawnOwner();
	const USWPlayerMoverComponent* Mover = PlayerMover.Get();
	if (!Pawn || !Mover || !SnapshotProperty || !InputStateProperty)
	{
		return;
	}
	if (bGroundEntryMatched)
	{
		GroundEntryClip = nullptr;
		bGroundEntryMatched = false;
	}
	if (GroundTransitionTimeRemaining > 0.f)
	{
		const auto* Stack = GroundEntryClip ? FindGroundBlendStack() : nullptr;
		if (Stack && Stack->GetAnimAsset() == GroundEntryClip)
		{
			GroundTransitionTimeRemaining = GroundEntryExitTime - Stack->GetAccumulatedTime();
		}
		else
		{
			GroundTransitionTimeRemaining -= DeltaSeconds;
		}
		if (GroundTransitionTimeRemaining <= 0.f)
		{
			RequestGroundTransition_Implementation(ESWGroundTransitionRequest::ToLoop);
		}
	}

	const FCharacterDefaultInputs* Input =
		Mover->GetLastInputCmd().InputCollection.FindDataByType<FCharacterDefaultInputs>();
	const FVector Intent = Input ? Input->GetMoveInput_WorldSpace() : FVector::ZeroVector;
	const bool bHasIntent = !Intent.IsNearlyZero();
	const FRotator Aim = Input ? Input->ControlRotation : Pawn->GetActorRotation();
	const FRotator Facing(0.0, Aim.Yaw, 0.0);
	const double CameraStep = bHasPreviousActorFacing
		? FMath::FindDeltaAngleDegrees(GroundFacing.Rotator().Yaw, Facing.Yaw) : 0.;
	GroundFacing = Facing.Quaternion();
	const bool bPhysicalGround = Mover->IsOnGround();
	bMounted = Mover->GetSyncState().MovementMode == USWMoverMountedMode::ModeName;
	const bool bOnGround = bPhysicalGround || bMounted;
	const bool bFalling = Mover->IsFalling();
	const FSWMoverGaitState Gait = Mover->GetGroundGaitState();
	const FVector Velocity = Mover->GetVelocity();
	const FVector TravelDirection = Intent.GetSafeNormal2D();
	const double GroundSpeed = Velocity.Size2D();
	FVector2D TargetLean = FVector2D::ZeroVector;
	if (bPhysicalGround && bHasIntent && GroundSpeed > 80.0 && GroundVelocity.SizeSquared2D() > FMath::Square(80.0)
		&& DeltaSeconds > UE_SMALL_NUMBER)
	{
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Velocity.GetSafeNormal2D());
		const double LateralAcceleration = (Velocity - GroundVelocity).Dot(Right) / DeltaSeconds;
		const double ReferenceAcceleration = FMath::GetMappedRangeValueClamped(FVector2D(200.0, 500.0),
			FVector2D(320.0, 800.0), GroundSpeed);
		const double Amount = FMath::Clamp(LateralAcceleration / ReferenceAcceleration, -1.0, 1.0);
		const FVector LocalTravel = Facing.UnrotateVector(Velocity.GetSafeNormal2D());
		TargetLean = FVector2D(LocalTravel.X, -LocalTravel.Y) * Amount;
	}
	GroundLean = FMath::Lerp(GroundLean, TargetLean, 1.0 - FMath::Exp(-10.0 * DeltaSeconds));
	bRequestedGroundPivot = bOnGround && SWPlayerLocomotion::IsGroundPivot(Intent, GroundVelocity)
		&& TravelDirection.Dot(TravelIntent.GetSafeNormal2D()) < -0.5;
	PriorTravelIntent = TravelIntent;
	TravelIntent = Intent;
	GroundVelocity = Velocity;
	const FQuat CurrentFacing = Pawn->GetActorQuat();
	const double StepYaw = bHasPreviousActorFacing
		? FMath::FindDeltaAngleDegrees(ActorRotation.Rotator().Yaw, CurrentFacing.Rotator().Yaw) : 0.0;
	if (bPhysicalGround && !bHasIntent && Velocity.SizeSquared2D() <= FMath::Square(10.f))
	{
		if (bHasPreviousActorFacing)
		{
			PendingIdleTurnYaw = FMath::Clamp(PendingIdleTurnYaw + float(StepYaw), -180.f, 180.f);
		}
	}
	else
	{
		PendingIdleTurnYaw = 0.f;
	}
	bHasPreviousActorFacing = true;
	ActorRotation = CurrentFacing;
	MeshRotation = GetSkelMeshComponent()->GetRelativeRotation().Quaternion();
	bGrounded = bOnGround;
	PendingMovingTurnYaw = 0.f;
	// A continuous camera-relative sweep keeps the loop and its Steering.
	// An authored 90-degree turn requires a discrete change in move intent and
	// an actual velocity miss of at least half the authored turn angle.
	constexpr double MinTurnAngle = 45.0;
	const double MaxAlignedDot = FMath::Cos(FMath::DegreesToRadians(MinTurnAngle));
	if (bPhysicalGround && !bFullBodyMontageOwnsPose && GroundSpeed >= 120.0 && !bRequestedGroundPivot
		&& !PriorTravelIntent.IsNearlyZero() && TravelDirection.Dot(Facing.Vector()) >= 0.9
		&& PriorTravelIntent.GetSafeNormal2D().Dot(TravelDirection) <= MaxAlignedDot)
	{
		const double RedirectYaw = FMath::FindDeltaAngleDegrees(Velocity.Rotation().Yaw, TravelDirection.Rotation().Yaw);
		if (FMath::Abs(RedirectYaw) >= MinTurnAngle)
		{
			PendingMovingTurnYaw = float(RedirectYaw);
		}
	}
	const bool bJustLanded = bWasFalling && bPhysicalGround;
	bUseProjectAirAndWaterPose = Mover->IsSwimming();
	const int32 PreviousAirbornePose = AirbornePoseBranch;
	const double ActorHeight = Pawn->GetActorLocation().Z;
	if (bPhysicalGround)
	{
		LastGroundedHeight = ActorHeight;
	}
	else if (!bFalling)
	{
		LastGroundedHeight.Reset();
	}
	if (bFalling)
	{
		if (!bWasFalling)
		{
			bMovingTakeoff = Velocity.SizeSquared2D() > FMath::Square(120.f);
			PrimaryJumpPose = {};
			AlternateJumpPose = {};
			bAlternateJumpPose = false;
			AirRedirectTimeRemaining = 0.f;
			JumpLaunchGait = Gait.LastGroundMoveGait;
			JumpDirection = GetCardinalDirection(Velocity, Facing);
			if (bMovingTakeoff)
			{
				if (const auto* Variant = FindJumpPose(JumpDirection))
				{
					PrimaryJumpPose = *Variant;
				}
			}
			JumpLaunchHeight = LastGroundedHeight.Get(ActorHeight - Velocity.Z * DeltaSeconds);
			const double RiseFromTakeoff = FMath::Max(0., ActorHeight - JumpLaunchHeight);
			bUsingJumpSequence = Velocity.Z > MinJumpLaunchSpeed
				|| (LastGroundedHeight.IsSet() && RiseFromTakeoff > FMath::Abs(Velocity.Z) * DeltaSeconds);
			// Replicas may first sample this flight above the takeoff point. Recover the
			// launch energy from the sampled velocity and the observed rise.
			const double Gravity = FMath::Max(0., -Mover->GetGravityAcceleration().Z);
			TakeoffUpSpeedSquared = bUsingJumpSequence
				? FMath::Square(Velocity.Z) + 2.0 * Gravity * RiseFromTakeoff : 0.;
			FallLoopEntryTime = 0.;
		}
		else if (bUsingJumpSequence && bMovingTakeoff && !bFullBodyMontageOwnsPose && !DirectionalJumpVariants.IsEmpty())
		{
			AirRedirectTimeRemaining = FMath::Max(0.f, AirRedirectTimeRemaining - DeltaSeconds);
			const double LaunchSpeed = FMath::Sqrt(TakeoffUpSpeedSquared);
			const double Progress = LaunchSpeed > MinJumpLaunchSpeed
				? (1. - Velocity.Z / LaunchSpeed) * 0.5 : 1.;
			const double Gravity = FMath::Max(0., -Mover->GetGravityAcceleration().Z);
			const double TimeToLaunchHeight = Gravity > UE_SMALL_NUMBER
				? (Velocity.Z + LaunchSpeed) / Gravity : 0.;
			constexpr float EarliestRedirect = 0.05f;
			if (AirRedirectTimeRemaining <= 0.f && Progress < AirRedirectMaxProgress
				&& AirbornePoseElapsed[int32(EAirbornePose::MovingTakeoff)] >= EarliestRedirect
				&& TimeToLaunchHeight >= AirRedirectBlendTime && GroundSpeed > MinMovingLandingSpeed)
			{
				const double TravelAngle = FMath::FindDeltaAngleDegrees(Facing.Yaw, Velocity.Rotation().Yaw);
				const double PreviousCenter = JumpDirection == ESWLandingDirection::Forward ? 0.
					: JumpDirection == ESWLandingDirection::Backward ? 180.
					: JumpDirection == ESWLandingDirection::Left ? -90. : 90.;
				if (FMath::Abs(FMath::FindDeltaAngleDegrees(PreviousCenter, TravelAngle)) > 55.)
				{
					const auto Direction = GetCardinalDirection(Velocity, Facing);
					if (const auto* Variant = FindJumpPose(Direction); Direction != JumpDirection && Variant)
					{
						if (GetSelectedJumpPose().Sequence != Variant->Sequence)
						{
							bAlternateJumpPose = !bAlternateJumpPose;
							(bAlternateJumpPose ? AlternateJumpPose : PrimaryJumpPose) = *Variant;
							AirRedirectTimeRemaining = AirRedirectBlendTime;
						}
						JumpDirection = Direction;
					}
				}
			}
		}
		const FSWJumpVariant& JumpPose = GetSelectedJumpPose();
		const int32 JumpStyle = bMovingTakeoff ? 1 : 0;
		const bool bHasDescent = JumpPose.Sequence || JumpFlightEnd[JumpStyle] > 0.;
		const bool bBeyondLaunchHeight = Velocity.Z < 0. && ActorHeight < JumpLaunchHeight + Velocity.Z * DeltaSeconds;
		if (bUsingJumpSequence && (bHasDescent ? bBeyondLaunchHeight : Velocity.Z <= MinJumpLaunchSpeed))
		{
			bUsingJumpSequence = false;
			FallLoopEntryTime = JumpPose.Sequence ? JumpPose.FallLoopEntry : FallLoopEntryFromJump[JumpStyle];
		}
		AirbornePoseBranch = int32(bUsingJumpSequence
			? (bMovingTakeoff ? EAirbornePose::MovingTakeoff : EAirbornePose::Takeoff) : EAirbornePose::Fall);
		LastAirVelocity = Velocity;
		if (AirbornePoseBranch == int32(EAirbornePose::MovingTakeoff))
		{
			const auto* Class = IAnimClassInterface::GetFromClass(GetClass());
			const auto* Tags = Class ? Class->FindSubsystem<FAnimSubsystem_Tag>() : nullptr;
			if (auto* Blend = Tags ? Tags->FindNodeByTag<FAnimNode_TwoWayBlend>(MovingJumpBlendTag, this) : nullptr)
			{
				Blend->Alpha = GetAirRedirectAlpha();
				if (auto* Alternate = Tags->FindNodeByTag<FAnimNode_SequenceEvaluator>(AlternateJumpEvaluatorTag, this))
				{
					Alternate->SetSequence(GetAlternateMovingJumpSequence());
					Alternate->SetExplicitTime(static_cast<float>(GetAlternateMovingJumpTime()));
				}
			}
		}
	}
	else if (bJustLanded && !bFullBodyMontageOwnsPose && LastAirVelocity.Z < -MinLandingImpactSpeed)
	{
		ActiveLandingVariant = {};
		bActiveLandingMoving = GroundSpeed > MinMovingLandingSpeed;
		const ESWPlayerGait LandingGait = Gait.Gait;
		// A regular jump recovers its launch energy on descent. Only the remaining
		// impact energy represents the drop below the takeoff surface.
		const double ExtraDropSpeedSquared = FMath::Square(LastAirVelocity.Z) - TakeoffUpSpeedSquared;
		const bool bHeavyLanding = ExtraDropSpeedSquared >= FMath::Square(double(HeavyLandingSpeedThreshold));
		const FSWMovingLandingVariant* Variant = nullptr;
		if (!bActiveLandingMoving)
		{
			Variant = bHeavyLanding ? &StandingHeavyLanding : nullptr;
		}
		else
		{
			const FVector ImpactTravel = LastAirVelocity.SizeSquared2D() > FMath::Square(double(MinMovingLandingSpeed))
				? LastAirVelocity : Velocity;
			const ESWLandingDirection Direction = GetCardinalDirection(ImpactTravel.GetSafeNormal2D(), Facing);
			if (const auto* Directional = DirectionalLandingVariants.Find(Direction))
			{
				// GASP authors Walk and Run for these directions. Sprint uses the running recovery.
				const bool bWalk = LandingGait == ESWPlayerGait::Walk;
				Variant = bHeavyLanding ? (bWalk ? &Directional->WalkHeavy : &Directional->RunHeavy)
					: (bWalk ? &Directional->WalkLight : &Directional->RunLight);
			}
			else if (Direction == ESWLandingDirection::Forward)
			{
				Variant = (bHeavyLanding ? ForwardHeavyLandingVariants : ForwardLandingVariants).Find(LandingGait);
				if (!bHeavyLanding && PreviousAirbornePose == int32(EAirbornePose::MovingTakeoff))
				{
					if (const auto* Matched = GetSelectedJumpPose().LightLandingOverrides.Find(LandingGait))
					{
						Variant = Matched;
					}
				}
			}
		}

		// Keep the selected clip and range together until this landing has blended out.
		if (Variant && Variant->Sequence && Variant->PlaybackRange.Y > Variant->PlaybackRange.X)
		{
			ActiveLandingVariant = *Variant;
			bActiveLandingMoving = Variant != &StandingHeavyLanding;
		}
		AirbornePoseBranch = int32(bActiveLandingMoving ? EAirbornePose::MovingLand : EAirbornePose::Land);
	}
	else if (!bPhysicalGround || bFullBodyMontageOwnsPose || PreviousAirbornePose < int32(EAirbornePose::Land)
		|| !IsLandingRecovering(PreviousAirbornePose == int32(EAirbornePose::MovingLand)))
	{
		AirbornePoseBranch = int32(EAirbornePose::Ground);
	}
	if (AirbornePoseBranch != PreviousAirbornePose)
	{
		AirbornePoseElapsed[AirbornePoseBranch] = 0.f;
	}
	else if (AirbornePoseBranch != int32(EAirbornePose::Ground))
	{
		AirbornePoseElapsed[AirbornePoseBranch] += DeltaSeconds;
	}
	bWasFalling = bFalling;
	if (bUseGroundStateController && bPhysicalGround && bHasIntent && GroundSpeed > 10.0 && UseGroundPoseCorrections())
	{
		const auto* Stack = FindGroundBlendStack();
		bAccumulateGroundLoopRotation = Stack && Stack->IsLooping();
	}
	const bool bLeavingLanding = AirbornePoseBranch == int32(EAirbornePose::Ground) &&
		(PreviousAirbornePose == int32(EAirbornePose::Land) || PreviousAirbornePose == int32(EAirbornePose::MovingLand));
	if (!bPhysicalGround || !bHasIntent || bFullBodyMontageOwnsPose)
	{
		if (bLeavingLanding)
		{
			UE_LOG(LogSWGroundHandoff, VeryVerbose, TEXT("Landing handoff skipped: grounded=%d intent=%d full body=%d"),
				bPhysicalGround, bHasIntent, bFullBodyMontageOwnsPose);
		}
		GroundEntryClip = nullptr;
		GroundLoopTravelDirection = FVector::ZeroVector;
	}
	else if (bLeavingLanding)
	{
		const auto* Landing = FindLandingEvaluator(PreviousAirbornePose == int32(EAirbornePose::MovingLand));
		GroundEntryClip = Landing ? Cast<UAnimSequence>(Landing->GetSequence()) : nullptr;
		if (GroundEntryClip)
		{
			// The evaluator still holds the last time used for the displayed landing.
			GroundEntryExitTime = Landing->GetExplicitTime();
			const auto* Stack = FindGroundBlendStack();
			// A gait change that occurred in flight may still be playing a ground
			// transition beneath the landing. Recover from the visible pose.
			constexpr double AlignedTravelDot = 0.9;
			if (bKeepGroundSearchActiveInAir && Stack && !Stack->IsLooping()
				&& PriorTravelIntent.GetSafeNormal2D().Dot(TravelDirection) >= AlignedTravelDot
				&& Velocity.GetSafeNormal2D().Dot(TravelDirection) >= AlignedTravelDot)
			{
				GroundTransitionTimeRemaining = 0.f;
				RequestGroundTransition_Implementation(ESWGroundTransitionRequest::ToLoop);
			}
			UE_LOG(LogSWGroundHandoff, VeryVerbose, TEXT("Landing source %s at %.3f"),
				*GetNameSafe(GroundEntryClip), GroundEntryExitTime);
		}
	}
	bGroundStopRecoveryComplete = false;
	if (bUseNativeLocomotionGraphState && bPhysicalGround && !bHasIntent
		&& !bFullBodyMontageOwnsPose && AirbornePoseBranch == int32(EAirbornePose::Ground))
	{
		const auto* Stack = FindGroundBlendStack();
		UAnimSequence* Clip = Stack && !Stack->IsLooping() ? Cast<UAnimSequence>(Stack->GetAnimAsset()) : nullptr;
		if (Clip != GroundStopRecoveryClip.Get())
		{
			GroundStopRecoveryClip = Clip;
			GroundStopRecoveryTime = -1.f;
			if (Clip)
			{
				for (const FAnimNotifyEvent& Event : Clip->Notifies)
				{
					const auto* Recovery = Cast<USWAnimNotifyState_GroundTransition>(Event.NotifyStateClass);
					if (Recovery && !Recovery->bRequireDifferentGait && Recovery->Request == ESWGroundTransitionRequest::ToLoop)
					{
						GroundStopRecoveryTime = Event.GetTriggerTime();
						break;
					}
				}
			}
		}
		bGroundStopRecoveryComplete = Clip && GroundStopRecoveryTime >= 0.f
			&& Stack->GetAccumulatedTime() >= GroundStopRecoveryTime && GroundSpeed <= 10.;
	}

	CurrentGait = Gait.Gait;
	const FVector LocalIntent = GroundFacing.UnrotateVector(TravelDirection);
	const double MinCurveSpeed = CurrentGait == ESWPlayerGait::Walk ? 90. : 260.;
	const bool bLateralTravel = UseGroundPoseCorrections() && !bMounted && bHasIntent && CurrentGait != ESWPlayerGait::Sprint
		&& GroundSpeed >= MinCurveSpeed && FMath::Abs(LocalIntent.Y) >= 0.7;
	if (bLateralTravel && DeltaSeconds > UE_SMALL_NUMBER && FMath::Abs(CameraStep) < 35.)
	{
		const float YawRate = float(FMath::Clamp(CameraStep / DeltaSeconds, -220., 220.));
		GroundStrafeYawRate = FMath::Lerp(GroundStrafeYawRate, YawRate, 1.f - FMath::Exp(-12.f * DeltaSeconds));
	}
	else
	{
		GroundStrafeYawRate = 0.f;
	}
	const float CurveThreshold = GroundStrafeCurve == 0 ? 35.f : 20.f;
	GroundStrafeCurve = FMath::Abs(GroundStrafeYawRate) >= CurveThreshold ? (GroundStrafeYawRate > 0.f ? 1 : -1) : 0;
	if (!UseGroundPoseCorrections() || bMounted || !bHasIntent)
	{
		PlayedStrafeCurve = 0;
	}
	else if (PlayedStrafeCurve && GroundStrafeCurve != PlayedStrafeCurve)
	{
		GroundTransitionTimeRemaining = 0.f;
		RequestGroundTransition_Implementation(ESWGroundTransitionRequest::ReTransition);
	}
	PreviousTravelGait = LastTravelGait;
	LastTravelGait = Gait.LastGroundMoveGait;

	FVector GroundNormal = Pawn->GetActorUpVector();
	FVector GroundLocation = Pawn->GetActorLocation();
	if (const auto* Capsule = Mover->GetUpdatedComponent<UCapsuleComponent>())
	{
		GroundLocation = Capsule->GetComponentLocation() - GroundNormal * Capsule->GetScaledCapsuleHalfHeight();
	}
	FFloorCheckResult Floor;
	const UMoverBlackboard* Blackboard = Mover->GetSimBlackboard();
	const bool bHasWalkableFloor = bOnGround && Blackboard
		&& Blackboard->TryGet(CommonBlackboard::LastFloorResult, Floor) && Floor.IsWalkableFloor();
	if (bHasWalkableFloor)
	{
		GroundLocation = Floor.HitResult.ImpactPoint;
		GroundNormal = Floor.HitResult.ImpactNormal;
	}
	float TargetSlopeBlend = 0.f;
	if (bPhysicalGround && bHasWalkableFloor && bHasIntent && GroundSpeed > 10.0)
	{
		const double InclineDegrees = FMath::RadiansToDegrees(FMath::Atan2(
			-GroundNormal.Dot(Velocity.GetSafeNormal2D()), GroundNormal.Z));
		// The stock GASP up and down samples were captured on 30-degree slopes.
		TargetSlopeBlend = float(FMath::Clamp(InclineDegrees / 30., -1., 1.));
	}
	GroundSlopeBlend = FMath::FInterpTo(GroundSlopeBlend, TargetSlopeBlend, DeltaSeconds, 8.f);

	FTransform BaseDelta = FTransform::Identity;
	if (UPrimitiveComponent* Base = Mover->GetMovementBase())
	{
		const FName Bone = Mover->GetMovementBaseBoneName();
		const FTransform Transform = Base->GetSocketTransform(Bone);
		if (Base == PreviousMovementBase.Get() && Bone == PreviousMovementBaseBone)
		{
			// Foot placement expects the displacement at the pawn, not the
			// translation term of a rotation about the world origin.
			const FVector PawnLocation = Pawn->GetActorLocation();
			const FVector PreviousPawnLocation = PreviousBaseTransform.TransformPosition(
				Transform.InverseTransformPosition(PawnLocation));
			const FQuat RotationDelta = Transform.GetRotation() * PreviousBaseTransform.GetRotation().Inverse();
			BaseDelta = FTransform(RotationDelta, PawnLocation - PreviousPawnLocation);
		}
		PreviousBaseTransform = Transform;
		PreviousMovementBase = Base;
		PreviousMovementBaseBone = Bone;
	}
	else
	{
		PreviousMovementBase.Reset();
	}

	const auto* AirSettings = Mover->FindSharedSettings<UCommonLegacyMovementSettings>();
	const float MaxAcceleration = bOnGround || !AirSettings
		? SWPlayerLocomotion::GetGroundAcceleration(CurrentGait) : AirSettings->Acceleration;
	const float MaxDeceleration = bOnGround || !AirSettings
		? SWPlayerLocomotion::GetGroundDeceleration(bHasIntent) : AirSettings->Deceleration;

	void* Snapshot = SnapshotProperty->ContainerPtrToValuePtr<void>(this);
	// The ground-only graph stays ready under the project air and water pose.
	WriteSampleEnum(SnapshotFields, Snapshot, TEXT("MovementMode"), (bOnGround || bKeepGroundSearchActiveInAir) ? 0 : 1);
	WriteSampleEnum(SnapshotFields, Snapshot, TEXT("RotationMode"), 1);
	WriteSampleEnum(SnapshotFields, Snapshot, TEXT("Stance"), 0);
	WriteSampleEnum(SnapshotFields, Snapshot, TEXT("Gait"), uint8(CurrentGait));
	WriteSampleEnum(SnapshotFields, Snapshot, TEXT("MovementDirection"), GetSampleDirection(bHasIntent ? Intent : Velocity, Facing));
	WriteStruct(SnapshotFields, Snapshot, TEXT("ActorTransform"), Pawn->GetActorTransform());
	const FVector SampleVelocity = bKeepGroundSearchActiveInAir ? FVector(Velocity.X, Velocity.Y, 0.) : Velocity;
	WriteStruct(SnapshotFields, Snapshot, TEXT("Velocity"), SampleVelocity);
	WriteStruct(SnapshotFields, Snapshot, TEXT("InputAcceleration"), Intent * MaxAcceleration);
	WriteStruct(SnapshotFields, Snapshot, TEXT("OrientationIntent"), Facing);
	WriteStruct(SnapshotFields, Snapshot, TEXT("AimingRotation"), Aim);
	WriteStruct(SnapshotFields, Snapshot, TEXT("GroundLocation"), GroundLocation);
	WriteStruct(SnapshotFields, Snapshot, TEXT("GroundNormal"), GroundNormal);
	WriteStruct(SnapshotFields, Snapshot, TEXT("BasedMovementDelta"), BaseDelta);
	WriteStruct(SnapshotFields, Snapshot, TEXT("LandVelocity"), LastAirVelocity);
	WriteBool(SnapshotFields, Snapshot, TEXT("JustLanded"), bJustLanded && !bKeepGroundSearchActiveInAir);
	WriteNumber(SnapshotFields, Snapshot, TEXT("CurrentMaxAcceleration"), MaxAcceleration);
	WriteNumber(SnapshotFields, Snapshot, TEXT("CurrentMaxDeceleration"), MaxDeceleration);

	void* InputState = InputStateProperty->ContainerPtrToValuePtr<void>(Snapshot);
	WriteBool(InputFields, InputState, TEXT("WantsToSprint"), CurrentGait == ESWPlayerGait::Sprint);
	WriteBool(InputFields, InputState, TEXT("WantsToWalk"), CurrentGait == ESWPlayerGait::Walk);
	WriteBool(InputFields, InputState, TEXT("WantsToStrafe"), true);

	FSWGroundLocomotionQuery Query;
	Query.Style = GroundLocomotionStyle;
	Query.Gait = bHasIntent ? CurrentGait : LastTravelGait;
	Query.Phase = bHasIntent || Velocity.SizeSquared2D() > FMath::Square(10.0)
		? ESWGroundLocomotionPhase::Loop : ESWGroundLocomotionPhase::Idle;
	if (!bOnGround)
	{
		GroundLoopDatabase = nullptr;
	}
	else if (!GroundLoopDatabase || GroundLoopChooser.Get() != GroundDatabaseChooser.Get()
		|| GroundLoopQuery.Style != Query.Style || GroundLoopQuery.Gait != Query.Gait || GroundLoopQuery.Phase != Query.Phase)
	{
		GroundLoopDatabase = USWGroundLocomotionLibrary::SelectDatabase(GroundDatabaseChooser, Query);
		GroundLoopChooser = GroundDatabaseChooser.Get();
		GroundLoopQuery = Query;
	}
}

FAnimNode_BlendStack* USWMoverGroundAnimInstance::FindGroundBlendStack()
{
	const IAnimClassInterface* Class = IAnimClassInterface::GetFromClass(GetClass());
	const FAnimSubsystem_Tag* Tags = Class ? Class->FindSubsystem<FAnimSubsystem_Tag>() : nullptr;
	return Tags ? Tags->FindNodeByTag<FAnimNode_BlendStack>(GroundBlendStackTag, this) : nullptr;
}

const FAnimNode_SequenceEvaluatorBase* USWMoverGroundAnimInstance::FindLandingEvaluator(bool bMoving) const
{
	const auto* Class = IAnimClassInterface::GetFromClass(GetClass());
	const auto* Tags = Class ? Class->FindSubsystem<FAnimSubsystem_Tag>() : nullptr;
	const FName Tag = bMoving ? MovingLandingEvaluatorTag : StandingLandingEvaluatorTag;
	return Tags ? Tags->FindNodeByTag<FAnimNode_SequenceEvaluatorBase>(Tag, this) : nullptr;
}

bool USWMoverGroundAnimInstance::IsLandingRecovering(bool bMoving) const
{
	const auto* Landing = FindLandingEvaluator(bMoving);
	const double RecoveryEnd = ActiveLandingVariant.Sequence && bActiveLandingMoving == bMoving
		? ActiveLandingVariant.PlaybackRange.Y
		: (bMoving ? LandingRecoveryEnd.Y : LandingRecoveryEnd.X);
	const UAnimSequenceBase* Sequence = Landing ? Landing->GetSequence() : nullptr;
	const double AssetEnd = RecoveryEnd > 0. ? RecoveryEnd : (Sequence ? Sequence->GetPlayLength() : 0.);
	return Sequence && Landing->GetExplicitTime() < AssetEnd - UE_KINDA_SMALL_NUMBER;
}

UAnimSequenceBase* USWMoverGroundAnimInstance::GetMovingLandingSequence(UAnimSequenceBase* DefaultSequence) const
{
	return bActiveLandingMoving && ActiveLandingVariant.Sequence ? ActiveLandingVariant.Sequence.Get() : DefaultSequence;
}

UAnimSequenceBase* USWMoverGroundAnimInstance::GetMovingJumpSequence(UAnimSequenceBase* DefaultSequence) const
{
	return PrimaryJumpPose.Sequence ? PrimaryJumpPose.Sequence.Get() : DefaultSequence;
}

float USWMoverGroundAnimInstance::GetAirRedirectAlpha() const
{
	const float Progress = AirRedirectBlendTime > UE_SMALL_NUMBER
		? 1.f - FMath::Clamp(AirRedirectTimeRemaining / AirRedirectBlendTime, 0.f, 1.f) : 1.f;
	const float Weight = FMath::SmoothStep(0.f, 1.f, Progress);
	return bAlternateJumpPose ? Weight : 1.f - Weight;
}

UAnimSequenceBase* USWMoverGroundAnimInstance::GetAlternateMovingJumpSequence() const
{
	return AlternateJumpPose.Sequence ? AlternateJumpPose.Sequence.Get() : PrimaryJumpPose.Sequence.Get();
}

double USWMoverGroundAnimInstance::GetAlternateMovingJumpTime() const
{
	const FSWJumpVariant& Pose = AlternateJumpPose.Sequence ? AlternateJumpPose : PrimaryJumpPose;
	return SampleJumpPose(Pose.AscentRange.X, Pose.AscentRange.Y, Pose.FlightEnd);
}

const FSWJumpVariant* USWMoverGroundAnimInstance::FindJumpPose(ESWLandingDirection Direction) const
{
	const FSWJumpVariant* Pose = Direction == ESWLandingDirection::Forward
		? ForwardJumpVariants.Find(JumpLaunchGait) : DirectionalJumpVariants.Find(Direction);
	return Pose && Pose->Sequence && Pose->FlightEnd > Pose->AscentRange.Y && Pose->AscentRange.Y > Pose->AscentRange.X
		? Pose : nullptr;
}

double USWMoverGroundAnimInstance::SampleJumpPose(double RangeStart, double Apex, double FlightEnd) const
{
	const double LaunchSpeed = FMath::Sqrt(TakeoffUpSpeedSquared);
	if (LaunchSpeed <= MinJumpLaunchSpeed)
	{
		return RangeStart;
	}
	if (FlightEnd > Apex)
	{
		const double VerticalPhase = FMath::Clamp(LastAirVelocity.Z / LaunchSpeed, -1., 1.);
		return VerticalPhase >= 0. ? FMath::Lerp(Apex, RangeStart, VerticalPhase)
			: FMath::Lerp(Apex, FlightEnd, -VerticalPhase);
	}
	const double Alpha = FMath::Clamp((LaunchSpeed - LastAirVelocity.Z) / (LaunchSpeed - MinJumpLaunchSpeed), 0., 1.);
	return FMath::Lerp(RangeStart, Apex, Alpha);
}

UAnimSequenceBase* USWMoverGroundAnimInstance::GetStandingLandingSequence(UAnimSequenceBase* DefaultSequence) const
{
	return !bActiveLandingMoving && ActiveLandingVariant.Sequence ? ActiveLandingVariant.Sequence.Get() : DefaultSequence;
}

double USWMoverGroundAnimInstance::GetAirborneSampleTime(int32 Branch, double RangeStart, double RangeEnd, bool bLoop) const
{
	const bool bMovingLanding = Branch == int32(EAirbornePose::MovingLand);
	if (bMovingLanding || Branch == int32(EAirbornePose::Land))
	{
		if (ActiveLandingVariant.Sequence && bActiveLandingMoving == bMovingLanding)
		{
			RangeStart = ActiveLandingVariant.PlaybackRange.X;
			RangeEnd = ActiveLandingVariant.PlaybackRange.Y;
		}
		else
		{
			const double RecoveryEnd = bMovingLanding ? LandingRecoveryEnd.Y : LandingRecoveryEnd.X;
			if (RecoveryEnd > RangeStart)
			{
				RangeEnd = FMath::Min(RangeEnd, RecoveryEnd);
			}
		}
	}
	const auto* JumpVariant = Branch == int32(EAirbornePose::MovingTakeoff) && PrimaryJumpPose.Sequence ? &PrimaryJumpPose : nullptr;
	if (JumpVariant)
	{
		RangeStart = JumpVariant->AscentRange.X;
		RangeEnd = JumpVariant->AscentRange.Y;
	}
	const double Length = RangeEnd - RangeStart;
	if (Branch <= int32(EAirbornePose::Ground) || Branch >= UE_ARRAY_COUNT(AirbornePoseElapsed) || Length <= UE_SMALL_NUMBER)
	{
		return RangeStart;
	}
	// Drive takeoff through the full authored range over the actual ascent for either body.
	const bool bTakeoff = Branch == int32(EAirbornePose::Takeoff) || Branch == int32(EAirbornePose::MovingTakeoff);
	if (bTakeoff && TakeoffUpSpeedSquared > FMath::Square(MinJumpLaunchSpeed))
	{
		const double FlightEnd = JumpVariant ? JumpVariant->FlightEnd
			: JumpFlightEnd[Branch == int32(EAirbornePose::MovingTakeoff) ? 1 : 0];
		return SampleJumpPose(RangeStart, RangeEnd, FlightEnd);
	}
	const double EntryTime = Branch == int32(EAirbornePose::Fall) ? FallLoopEntryTime : 0.;
	const double Elapsed = AirbornePoseElapsed[Branch] + EntryTime;
	return RangeStart + (bLoop ? FMath::Fmod(Elapsed, Length) : FMath::Min(Elapsed, Length));
}

FTransformTrajectory USWMoverGroundAnimInstance::PredictGroundStrafeTrajectory(const FTransformTrajectory& Trajectory) const
{
	if (GroundStrafeCurve == 0)
	{
		return Trajectory;
	}
	FTransformTrajectory Result = Trajectory;
	const FTransformTrajectorySample* Previous = nullptr;
	FVector Position = FVector::ZeroVector;
	for (int32 Index = 0; Index < Trajectory.Samples.Num(); ++Index)
	{
		const FTransformTrajectorySample& Sample = Trajectory.Samples[Index];
		if (Sample.TimeInSeconds > 0.f && Previous)
		{
			// Keep Mover's predicted speed and height. Bend its horizontal steps
			// as repeated camera-relative input would, before world collision.
			const double T = FMath::Min(0.5, 0.5 * (FMath::Max(0.f, Previous->TimeInSeconds) + Sample.TimeInSeconds));
			const FVector Step = Sample.Position - Previous->Position;
			Position += FQuat(FVector::UpVector, FMath::DegreesToRadians(GroundStrafeYawRate * T)).RotateVector(Step);
			Result.Samples[Index].Position = Position;
			const double FacingTime = FMath::Min(0.5, double(Sample.TimeInSeconds));
			Result.Samples[Index].Facing = FQuat(FVector::UpVector,
				FMath::DegreesToRadians(GroundStrafeYawRate * FacingTime)) * Sample.Facing;
		}
		else
		{
			Position = Sample.Position;
		}
		Previous = &Sample;
	}
	return Result;
}

bool USWMoverGroundAnimInstance::WantsMovingTurn() const
{
	if (!UseGroundPoseCorrections() || GroundTransitionTimeRemaining > 0.f || TravelIntent.IsNearlyZero())
	{
		return false;
	}

	// Keep a directional loop through small changes around its selected heading.
	// The authored ground directions are spaced 45 degrees apart.
	constexpr double LoopDirectionChangeDot = 0.866025403784;
	const FVector LocalIntent = GroundFacing.UnrotateVector(TravelIntent).GetSafeNormal2D();
	return GroundStrafeCurve != PlayedStrafeCurve
		|| (PlayedStrafeCurve && GroundTransitionTimeRemaining <= 0.f)
		|| !FMath::IsNearlyZero(PendingMovingTurnYaw)
		|| (!GroundLoopTravelDirection.IsNearlyZero() && GroundLoopTravelDirection.Dot(LocalIntent) < LoopDirectionChangeDot);
}

ESWPlayerGait USWMoverGroundAnimInstance::GetGroundTransitionGait_Implementation() const
{
	return CurrentGait;
}

void USWMoverGroundAnimInstance::RequestGroundTransition_Implementation(ESWGroundTransitionRequest Request)
{
	const FName Flag = Request == ESWGroundTransitionRequest::ReTransition
		? TEXT("NotifyTransition_Re-Transition") : TEXT("NotifyTransition_ToLoop");
	if (const auto* Property = FindFProperty<FBoolProperty>(GetClass(), Flag))
	{
		Property->SetPropertyValue_InContainer(this, true);
	}
}

void USWMoverGroundAnimInstance::GetGroundLoopDatabases(TArray<UPoseSearchDatabase*>& Result) const
{
	Result.Reset();
	if (GroundLoopDatabase)
	{
		Result.Add(GroundLoopDatabase);
	}
}

EPoseSearchInterruptMode USWMoverGroundAnimInstance::ResolveGroundInterrupt(EPoseSearchInterruptMode Original) const
{
	if (Original == EPoseSearchInterruptMode::DoNotInterrupt || Original == EPoseSearchInterruptMode::InterruptOnDatabaseChange)
	{
		return EPoseSearchInterruptMode::InterruptOnDatabaseChangeAndInvalidateContinuingPose;
	}
	return Original;
}

void USWMoverGroundAnimInstance::ResolveCmcStateSearchInputs(const TArray<UPoseSearchDatabase*>& Databases,
	TArray<UAnimationAsset*>& FallbackClips, TArray<UObject*>& SearchAssets)
{
	FallbackClips.Reset();
	SearchAssets.Reset();
	for (UPoseSearchDatabase* Database : Databases)
	{
		if (!Database)
		{
			continue;
		}
		SearchAssets.Add(Database);
		for (int32 Index = 0; Index < Database->GetNumAnimationAssets(); ++Index)
		{
			if (auto* Clip = Cast<UAnimationAsset>(Database->GetAnimationAsset(Index)))
			{
				FallbackClips.Add(Clip);
				break;
			}
		}
	}
}

FSWGroundLocomotionQuery USWMoverGroundAnimInstance::GetGroundLoopChooserInput() const
{
	FSWGroundLocomotionQuery Query = GroundLoopQuery;
	Query.Style = GroundLocomotionStyle;
	if (!GroundLoopDatabase)
	{
		Query.Phase = ESWGroundLocomotionPhase::Unavailable;
	}
	return Query;
}

FSWGroundLocomotionQuery USWMoverGroundAnimInstance::GetGroundStateChooserInput(uint8 State) const
{
	FSWGroundLocomotionQuery Query = GetGroundLoopChooserInput();
	Query.Phase = ESWGroundLocomotionPhase::Unavailable;
	if (!bGrounded)
	{
		return Query;
	}
	Query.Gait = TravelIntent.IsNearlyZero() ? LastTravelGait : CurrentGait;
	switch (EGroundState(State))
	{
	case EGroundState::IdleLoop:
	case EGroundState::IdleBreak:
		Query.Phase = ESWGroundLocomotionPhase::Idle;
		break;
	case EGroundState::TransitionToIdle:
		if (!PriorTravelIntent.IsNearlyZero() || GroundVelocity.SizeSquared2D() > FMath::Square(10.0))
		{
			Query.Phase = ESWGroundLocomotionPhase::Stop;
		}
		else if (WantsIdleTurn())
		{
			Query.Phase = ESWGroundLocomotionPhase::TurnInPlace;
		}
		else
		{
			// Landing and return from another pose branch can enter the idle
			// transition with no stop or turn to play.
			Query.Phase = ESWGroundLocomotionPhase::Idle;
		}
		break;
	case EGroundState::LocomotionLoop:
		Query.Phase = GroundStrafeCurve ? ESWGroundLocomotionPhase::LateralCycle : ESWGroundLocomotionPhase::Loop;
		break;
	case EGroundState::TransitionToLocomotion:
		if (bRequestedGroundPivot || SWPlayerLocomotion::IsGroundPivot(TravelIntent, GroundVelocity))
		{
			Query.Phase = ESWGroundLocomotionPhase::Pivot;
			if (Query.Gait == ESWPlayerGait::Sprint)
			{
				Query.Gait = ESWPlayerGait::Run;
			}
		}
		else if (PriorTravelIntent.IsNearlyZero() || GroundVelocity.SizeSquared2D() < FMath::Square(80.0))
		{
			Query.Phase = ESWGroundLocomotionPhase::Start;
		}
		else
		{
			Query.Phase = PreviousTravelGait != CurrentGait
				? ESWGroundLocomotionPhase::GaitTransition : ESWGroundLocomotionPhase::MovingTurn;
			if (Query.Phase == ESWGroundLocomotionPhase::GaitTransition)
			{
				Query.SourceGait = ESWGroundSourceGait(PreviousTravelGait);
			}
			else if (GroundStrafeCurve)
			{
				Query.Phase = ESWGroundLocomotionPhase::LateralCycle;
			}
			else if (FMath::IsNearlyZero(PendingMovingTurnYaw) ||
				FMath::Abs(GroundLoopTravelDirection.Y) >= 0.7)
			{
				Query.Phase = ESWGroundLocomotionPhase::Loop;
			}
		}
		break;
	default:
		break;
	}
	return Query;
}

void USWMoverGroundAnimInstance::MatchGroundStatePose(uint8 State, const FPoseHistoryReference& PoseHistory,
	UAnimationAsset*& Result, double& StartTime, double& BlendTime)
{
	Result = nullptr;
	StartTime = 0.0;
	BlendTime = 0.2;
	GroundTransitionTimeRemaining = 0.f;
	bHasTimedGroundIdleTransition = false;
	FSWGroundLocomotionQuery Query = GetGroundStateChooserInput(State);
	if (Query.Phase == ESWGroundLocomotionPhase::Unavailable)
	{
		return;
	}
	bHasTimedGroundIdleTransition = Query.Phase == ESWGroundLocomotionPhase::Idle
		&& EGroundState(State) == EGroundState::TransitionToIdle;

	UPoseSearchDatabase* Database = USWGroundLocomotionLibrary::SelectDatabase(GroundDatabaseChooser, Query);
	if (!Database)
	{
		Database = GroundLoopDatabase;
		if (Query.Phase == ESWGroundLocomotionPhase::GaitTransition)
		{
			Query.Phase = ESWGroundLocomotionPhase::Loop;
		}
	}
	if (!Database)
	{
		return;
	}

	const UE::PoseSearch::IPoseHistory* History = PoseHistory.PoseHistory.Get();
	const bool bStop = Query.Phase == ESWGroundLocomotionPhase::Stop;
	const bool bTurn = Query.Phase == ESWGroundLocomotionPhase::TurnInPlace;
	const bool bMovingTurn = Query.Phase == ESWGroundLocomotionPhase::MovingTurn;
	if (bTurn)
	{
		Result = USWGroundLocomotionLibrary::MatchIdleTurnSequence(*Database, PendingIdleTurnYaw);
		PendingIdleTurnYaw = 0.f;
		if (Result)
		{
			BlendTime = 0.1;
		}
	}
	if (bMovingTurn)
	{
		float Begin = 0.f;
		float End = 0.f;
		Result = USWGroundLocomotionLibrary::MatchMovingTurnSequence(*Database, PendingMovingTurnYaw, Begin, End);
		if (auto* Sequence = Cast<UAnimSequence>(Result))
		{
			StartTime = Begin;
			BlendTime = 0.14;
			GroundTransitionTimeRemaining = End - Begin;
			GroundEntryClip = Sequence;
			bGroundEntryMatched = false;
			GroundEntryExitTime = End;
		}
	}
	const FVector Travel = bStop ? GroundVelocity : TravelIntent;
	// Move input is generated in this same Strafe facing frame. The physical
	// capsule can trail it during a fast camera change or network smoothing.
	const FVector LocalTravel = GroundFacing.UnrotateVector(Travel).GetSafeNormal2D();
	if (!Result && !Travel.IsNearlyZero() && Query.Phase != ESWGroundLocomotionPhase::Idle &&
		Query.Phase != ESWGroundLocomotionPhase::TurnInPlace)
	{
		float MatchedTime = 0.f;
		Result = USWGroundLocomotionLibrary::MatchDirectionalSequence(*this, *Database, History,
			Query.Phase, LocalTravel, MeshRotation, MatchedTime);
		StartTime = MatchedTime;
	}

	if (!Result && History && !History->IsEmpty())
	{
		const UObject* AnimationContexts[] = {this};
		const UE::PoseSearch::FRole Roles[] = {UE::PoseSearch::DefaultRole};
		const UE::PoseSearch::IPoseHistory* Histories[] = {History};
		const UObject* Assets[] = {Database};
		FPoseSearchBlueprintResult Match;
		if (Match.InitFrom(UPoseSearchLibrary::MotionMatch(AnimationContexts, Roles, Histories, Assets, {}, {}, {}), 1.f))
		{
			Result = Cast<UAnimationAsset>(Match.SelectedAnim);
			StartTime = Match.SelectedTime;
		}
	}
	if (!Result && Query.Phase == ESWGroundLocomotionPhase::Idle && Database->GetNumAnimationAssets() == 1)
	{
		Result = Cast<UAnimationAsset>(Database->GetAnimationAsset(0));
	}
	ResolveGroundPlayback(Query, Result, StartTime);
}

void USWMoverGroundAnimInstance::MatchLateralCycle(const UPoseSearchDatabase& Database, UAnimationAsset*& Animation, double& StartTime)
{
	const FVector Approach = GroundFacing.UnrotateVector(TravelIntent).GetSafeNormal2D();
	const double ForwardSign = Approach.Y * GroundStrafeCurve < 0.0 ? 1.0 : -1.0;
	const FVector Destination(ForwardSign, 0., 0.);
	FMemMark Mark(FMemStack::Get());
	UE::PoseSearch::FStackAssetSet Candidates;
	UAnimSequence* FirstCandidate = nullptr;
	float FallbackTime = 0.f;
	bool bSelectedFits = false;
	for (int32 Index = 0; Index < Database.GetNumAnimationAssets(); ++Index)
	{
		const auto* Entry = Database.GetDatabaseAnimationAsset(Index);
		auto* Clip = Entry ? Cast<UAnimSequence>(Entry->GetAnimationAsset()) : nullptr;
		if (!Clip || Clip->GetPlayLength() <= 1.f)
		{
			continue;
		}
		const auto DirectionOver = [this, Clip](double Begin, double End)
		{
			const FVector Step = Clip->ExtractRootTrackTransform(FAnimExtractContext(End), nullptr).GetLocation()
				- Clip->ExtractRootTrackTransform(FAnimExtractContext(Begin), nullptr).GetLocation();
			return MeshRotation.RotateVector(Step).GetSafeNormal2D();
		};
		const double Length = Clip->GetPlayLength();
		if (DirectionOver(0.12, 0.48).Dot(Approach) < 0.6
			|| DirectionOver(Length - 0.45, Length).Dot(Destination) < 0.6)
		{
			continue;
		}
		const FFloatInterval Range = GetLateralSamplingRange(Database, Index);
		Candidates.Add(Clip);
		if (!FirstCandidate)
		{
			FirstCandidate = Clip;
			FallbackTime = Range.Min;
		}
		bSelectedFits |= Clip == Animation && StartTime <= Range.Max - 0.3;
	}
	if (bSelectedFits || Candidates.IsEmpty())
	{
		return;
	}
	const auto* HistoryNode = UPoseSearchLibrary::FindPoseHistoryNode(TEXT("PoseHistory"), this);
	const auto* History = HistoryNode ? HistoryNode->GetPoseHistoryPtr() : nullptr;
	if (History && !History->IsEmpty())
	{
		FChooserEvaluationContext AnimContext;
		AnimContext.AddObjectParam(this);
		UE::PoseSearch::FSearchContext Search(0.f, {}, {});
		Search.AddRole(UE::PoseSearch::DefaultRole, &AnimContext, History);
		Search.SetAssetsToConsiderSet(&Candidates);
		UE::PoseSearch::FSearchResults_Single Results;
		Database.Search(Search, Results);
		FPoseSearchBlueprintResult Match;
		if (Match.InitFrom(Results.GetBestResult(), 1.f) && Candidates.Contains(Match.SelectedAnim.Get()))
		{
			Animation = Cast<UAnimationAsset>(Match.SelectedAnim);
			StartTime = Match.SelectedTime;
			return;
		}
	}
	Animation = FirstCandidate;
	StartTime = FallbackTime;
}

void USWMoverGroundAnimInstance::PrepareCmcGroundPlayback(uint8 State, UAnimationAsset* SelectedAnimation,
	double SelectedTime, UAnimationAsset*& Animation, double& StartTime)
{
	Animation = SelectedAnimation;
	StartTime = SelectedTime;
	GroundTransitionTimeRemaining = 0.f;
	bHasTimedGroundIdleTransition = false;
	FSWGroundLocomotionQuery Query = GetGroundStateChooserInput(State);
	if (Query.Phase == ESWGroundLocomotionPhase::LateralCycle)
	{
		if (const UPoseSearchDatabase* Database = USWGroundLocomotionLibrary::SelectDatabase(GroundDatabaseChooser, Query))
		{
			MatchLateralCycle(*Database, Animation, StartTime);
		}
		if (!Animation)
		{
			Query.Phase = ESWGroundLocomotionPhase::Loop;
		}
	}
	if (Query.Phase == ESWGroundLocomotionPhase::Loop)
	{
		const FVector LocalTravel = GroundFacing.UnrotateVector(TravelIntent).GetSafeNormal2D();
		float MatchTime = 0.f;
		UAnimSequence* Directional = LocalTravel.X >= 0.9659258 ? GroundForwardLoops.FindRef(Query.Gait).Get() : nullptr;
		if (!Directional && (GroundLoopTravelDirection.Dot(LocalTravel) < 0.8660254 || PlayedStrafeCurve)
			&& !LocalTravel.IsNearlyZero() && GroundLoopDatabase)
		{
			Directional = USWGroundLocomotionLibrary::MatchDirectionalSequence(
				*this, *GroundLoopDatabase, nullptr, Query.Phase, LocalTravel, MeshRotation, MatchTime);
		}
		if (Directional && Directional != Animation)
		{
			Animation = Directional;
			StartTime = MatchTime;
		}
	}
	ResolveGroundPlayback(Query, Animation, StartTime);
}

void USWMoverGroundAnimInstance::ResolveGroundPlayback(FSWGroundLocomotionQuery Query, UAnimationAsset*& Result, double& StartTime)
{
	const bool bStop = Query.Phase == ESWGroundLocomotionPhase::Stop;
	const bool bTurn = Query.Phase == ESWGroundLocomotionPhase::TurnInPlace;
	const FVector LocalTravel = GroundFacing.UnrotateVector(bStop ? GroundVelocity : TravelIntent).GetSafeNormal2D();
	if (Query.Phase == ESWGroundLocomotionPhase::LateralCycle)
	{
		if (auto* Sequence = Cast<UAnimSequence>(Result))
		{
			PlayedStrafeCurve = GroundStrafeCurve;
			GroundLoopTravelDirection = LocalTravel;
			float End = Sequence->GetPlayLength();
			if (const UPoseSearchDatabase* Database = USWGroundLocomotionLibrary::SelectDatabase(GroundDatabaseChooser, Query))
			{
				for (int32 Index = 0; Index < Database->GetNumAnimationAssets(); ++Index)
				{
					const auto* Entry = Database->GetDatabaseAnimationAsset(Index);
					if (Entry && Entry->GetAnimationAsset() == Sequence)
					{
						const FFloatInterval Range = GetLateralSamplingRange(*Database, Index);
						if (Range.Max > Range.Min)
						{
							End = Range.Max;
							StartTime = FMath::Clamp(StartTime, double(Range.Min), double(FMath::Max(Range.Min, End - 0.15f)));
						}
						break;
					}
				}
			}
			if (FAnimNode_BlendStack* Stack = FindGroundBlendStack(); Stack && Stack->GetAnimAsset() == Sequence
				&& FMath::Abs(Stack->GetAccumulatedTime() - StartTime) > 0.1)
			{
				Stack->ForceBlendNextUpdate();
			}
			GroundTransitionTimeRemaining = End - float(StartTime);
			GroundEntryClip = Sequence;
			GroundEntryExitTime = End;
			bGroundEntryMatched = false;
		}
	}
	if (Query.Phase == ESWGroundLocomotionPhase::Loop && Result)
	{
		const UAnimSequence* Loop = Cast<UAnimSequence>(Result);
		bool bNormalizedTime = false;
		for (UBlendSpace* BlendSpace : ForwardSlopeLoops)
		{
			if (Loop && BlendSpace && GetGroundSlopeSample(*BlendSpace, 0.) == Loop)
			{
				const UAnimSequence* SlopeSample = GetGroundSlopeSample(*BlendSpace, GroundSlopeBlend);
				StartTime = Loop->GetPlayLength() > 0.f ? StartTime * SlopeSample->GetPlayLength() / Loop->GetPlayLength() : 0.;
				Loop = SlopeSample;
				Result = BlendSpace;
				bNormalizedTime = true;
				break;
			}
		}
		if (!GroundEntryClip)
		{
			const auto* Stack = FindGroundBlendStack();
			if (Stack && Stack->IsLooping() && Stack->GetAnimAsset() != Result)
			{
				GroundEntryExitTime = Stack->GetAccumulatedTime();
				GroundEntryClip = Cast<UAnimSequence>(Stack->GetAnimAsset());
				if (const auto* PreviousBlendSpace = Cast<UBlendSpace>(Stack->GetAnimAsset()))
				{
					GroundEntryClip = GetGroundSlopeSample(*PreviousBlendSpace, Stack->GetBlendParameters().X);
					GroundEntryExitTime *= GroundEntryClip ? GroundEntryClip->GetPlayLength() : 0.f;
				}
			}
		}
		GroundLoopTravelDirection = LocalTravel;
		PlayedStrafeCurve = 0;
		if (Loop && GroundEntryClip)
		{
			if (!bGroundEntryMatched)
			{
				const auto* Stack = FindGroundBlendStack();
				if (Stack && Stack->GetAnimAsset() == GroundEntryClip)
				{
					GroundEntryExitTime = Stack->GetAccumulatedTime();
				}
			}
			const float ExitTime = GroundEntryExitTime;
			const float PoseSearchTime = float(StartTime);
			StartTime = USWGroundLocomotionLibrary::MatchGroundLoopEntry(*GroundEntryClip, ExitTime,
				*Loop, PoseSearchTime);
			UE_LOG(LogSWGroundHandoff, VeryVerbose, TEXT("Loop entry %s@%.3f to %s@%.3f (search %.3f, same skeleton %d)"),
				*GetNameSafe(GroundEntryClip), ExitTime, *GetNameSafe(Loop), StartTime, PoseSearchTime,
				GroundEntryClip->GetSkeleton() == Loop->GetSkeleton());
		}
		// State entry and reinitialization may each select a pose before evaluation.
		bGroundEntryMatched = GroundEntryClip != nullptr;
		if (bNormalizedTime)
		{
			const double Length = Loop->GetPlayLength();
			StartTime = Length > 0. ? FMath::Fmod(StartTime, Length) / Length : 0.;
		}
	}
	if (auto* Sequence = Cast<UAnimSequence>(Result); Sequence &&
		(Query.Phase == ESWGroundLocomotionPhase::Start || Query.Phase == ESWGroundLocomotionPhase::GaitTransition
			|| Query.Phase == ESWGroundLocomotionPhase::Pivot || bStop))
	{
		float PlaybackStart = 0.f;
		USWGroundLocomotionLibrary::ResolveTransitionPlaybackRange(*Sequence, Query.Phase,
			float(StartTime), PlaybackStart, GroundTransitionTimeRemaining);
		bHasTimedGroundIdleTransition = bStop && GroundTransitionTimeRemaining > 0.f;
		StartTime = PlaybackStart;
		if (!bStop && GroundTransitionTimeRemaining > 0.f)
		{
			GroundEntryClip = Sequence;
			bGroundEntryMatched = false;
			GroundEntryExitTime = PlaybackStart + GroundTransitionTimeRemaining;
		}
	}
	else if (const auto* TurnSequence = Cast<UAnimSequence>(Result); bTurn && TurnSequence)
	{
		GroundTransitionTimeRemaining = TurnSequence->GetPlayLength() - StartTime;
		bHasTimedGroundIdleTransition = GroundTransitionTimeRemaining > 0.f;
	}
}
