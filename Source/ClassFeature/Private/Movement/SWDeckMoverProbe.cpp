#include "Movement/SWDeckMoverProbe.h"

#include "Animation/AnimMontage.h"
#include "BasePlayer.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DefaultMovementSet/Settings/CommonLegacyMovementSettings.h"
#include "Engine/World.h"
#include "Movement/SWMoverMontageRootMove.h"
#include "Movement/SWMoverWalkingMode.h"
#include "MoverComponent.h"
#include "MoverDataModelTypes.h"
#include "MoverSimulationTypes.h"
#include "MoveLibrary/FloorQueryUtils.h"
#include "MoveLibrary/MovementUtils.h"

void SWDeckMover::SampleFloor(const FSimulationTickParams& Params, const UCommonLegacyMovementSettings& Settings,
	UPrimitiveComponent& Base, const UCapsuleComponent& Capsule, const FVector& Up)
{
	const int32 Frame = Params.TimeStep.ServerFrame;
	const AActor* Player = Capsule.GetOwner();
	UWorld* World = Capsule.GetWorld();
	if (Frame % 20 != 0 || !World || !Player || !Player->HasAuthority()
		|| Player->GetFName() != TEXT("BP_Player_Woman_C_0") || Base.GetFName() != TEXT("DeckMesh_Simple")
		|| !Base.GetOwner() || Base.GetOwner()->GetFName() != TEXT("BP_ES_Mid_1_C_1"))
	{
		return;
	}

	FFloorCheckSettings Check;
	Check.FloorSweepDistance = Settings.FloorSweepDistance;
	Check.MaxWalkSlopeCosine = Settings.MaxWalkSlopeCosine;
	Check.bUseFlatBaseForFloorChecks = Settings.bUseFlatBaseForFloorChecks;
	Check.PerchRadiusThreshold = Settings.PerchRadiusThreshold;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(SWDeckFloorSample), false, Player);
	FCollisionResponseParams Response;
	UMovementUtils::InitCollisionParams(&Capsule, Query, Response);
	const float HalfHeight = Capsule.GetScaledCapsuleHalfHeight();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Capsule.GetScaledCapsuleRadius(), HalfHeight);
	const FTransform Deck = Base.GetComponentTransform();
	auto Sample = [&](const TCHAR* Id, const FVector& Location)
	{
		FFloorCheckResult Floor;
		UFloorQueryUtils::FindFloor(Params.MovingComps, Check, Location, Floor);
		const FVector Bottom = Location - Up * HalfHeight;
		FHitResult Center;
		const bool bHit = World->LineTraceSingleByChannel(Center, Location, Bottom - Up * 15.,
			Capsule.GetCollisionObjectType(), Query, Response);
		const bool bWalkable = bHit && UFloorQueryUtils::IsHitSurfaceWalkable(Center, Up, Check.MaxWalkSlopeCosine);
		const bool bOverlap = Base.OverlapComponent(Location, Capsule.GetComponentQuat(), Shape);
		const float SweepPen = Floor.HitResult.bBlockingHit ? (Floor.HitResult.ImpactPoint - Bottom).Dot(Up) : 0.f;
		const float Verified = SWPlayerLocomotion::VerifiedDeckLiftDepth(Floor, SweepPen, HalfHeight,
			Center, Bottom, Up, Check.MaxWalkSlopeCosine);
		UE_LOG(LogTemp, Log, TEXT("[SWFloorSample] SF=%d Id=%s Walkable=%d LineFallback=%d SameBase=%d SweepPen=%.3f FloorDist=%.3f LineDist=%.3f ")
			TEXT("CenterHit=%d CenterSameBase=%d CenterWalkable=%d CenterPen=%.3f CapsuleOverlap=%d Verified=%d VerifiedPen=%.3f"),
			Frame, Id, int32(Floor.IsWalkableFloor()), int32(Floor.bLineTrace), int32(Floor.HitResult.GetComponent() == &Base),
			SweepPen, Floor.FloorDist, Floor.LineDist,
			int32(bHit), int32(Center.GetComponent() == &Base), int32(bWalkable),
			bHit ? (Center.ImpactPoint - Bottom).Dot(Up) : 0., int32(bOverlap), int32(Verified > 0.f), Verified);
		return Center;
	};

	const FVector C1(936.803, -154.136, 767.785);
	Sample(TEXT("C1"), Deck.TransformPosition(C1));
	Sample(TEXT("C2"), Deck.TransformPosition(FVector(935.569, -139.635, 769.111)));
	Sample(TEXT("A2"), Deck.TransformPosition(FVector(941.065, -90.975, 767.454)));
	Sample(TEXT("A2_2"), Deck.TransformPosition(FVector(680.929, -21.754, 772.579)));
	Sample(TEXT("A7"), Deck.TransformPosition(FVector(926.303, 47.688, 769.618)));
	Sample(TEXT("A7_2"), Deck.TransformPosition(FVector(926.254, 49.362, 796.194)));
	for (int32 Offset = 3; Offset <= 12; Offset += 3)
	{
		Sample(*FString::Printf(TEXT("C1_X-%d"), Offset), Deck.TransformPosition(C1 - FVector(Offset, 0., 0.)));
		Sample(*FString::Printf(TEXT("C1_X+%d"), Offset), Deck.TransformPosition(C1 + FVector(Offset, 0., 0.)));
	}
	const FHitResult Flat = Sample(TEXT("Flat"), Deck.TransformPosition(FVector(829.644, -1.307, 768.005)));
	if (Flat.GetComponent() == &Base && UFloorQueryUtils::IsHitSurfaceWalkable(Flat, Up, Check.MaxWalkSlopeCosine))
	{
		Sample(TEXT("FlatPen6"), Flat.ImpactPoint + Up * (HalfHeight - 6.f));
	}
}

void SWDeckMover::Snapshot(const UMoverComponent& Mover, const TCHAR* Event, const FMoverTimeStep& Step,
	const FMoverSyncState& Sync, const FMoverInputCmdContext* Input, const FString& Detail)
{
	const auto* Player = Cast<ABasePlayer>(Mover.GetOwner());
	const auto* Capsule = Mover.GetUpdatedComponent();
	const auto* World = Mover.GetWorld();
	if (!Player || !Capsule || !World)
	{
		return;
	}

	const auto* State = Sync.SyncStateCollection.FindDataByType<FMoverDefaultSyncState>();
	const auto* Base = State ? State->GetMovementBase() : nullptr;
	const auto* Mesh = Player->GetMesh();
	const FVector Location = Capsule->GetComponentLocation();
	const auto* Push = Sync.LayeredMoves.FindActiveMove<FSWMoverHitReactionPush>();
	const auto* Move = Input ? Input->InputCollection.FindDataByType<FCharacterDefaultInputs>() : nullptr;
	const FTransform Frame = Base ? Base->GetComponentTransform() : FTransform::Identity;
	const auto* Role = Player->HasAuthority() ? TEXT("Authority")
		: Player->GetLocalRole() == ROLE_AutonomousProxy ? TEXT("Owner") : TEXT("Observer");

	UE_LOG(LogTemp, Log, TEXT("[SWDeckMover] Event=%s GFrameCounter=%llu World=%s Time=%.6f ServerFrame=%d BaseSimTimeMs=%.3f StepMs=%.3f Resim=%d Role=%s Player=%s Component=%s Mode=%s ")
		TEXT("Base=%s BasePos=(%s) BaseRot=(%s) BaseScale=(%s) Capsule=(%s) CapsuleLocal=(%s) Sync=(%s) SyncBaseSpace=(%s) Mesh=(%s) Velocity=(%s) ")
		TEXT("Input=%s Move=(%s) Jump=%d Montage=%s RootMotion=%d HitPush=%d FinishMode=%d FinishClamp=%.2f %s"),
		Event, GFrameCounter, *World->GetName(), World->GetTimeSeconds(), Step.ServerFrame,
		Step.BaseSimTimeMs, Step.StepMs, int32(Step.bIsResimulating), Role, *Player->GetName(), *Capsule->GetName(),
		*Sync.MovementMode.ToString(), *GetPathNameSafe(Base), *Frame.GetLocation().ToString(),
		*Frame.GetRotation().ToString(), *Frame.GetScale3D().ToString(), *Location.ToString(),
		Base ? *Frame.InverseTransformPosition(Location).ToString() : TEXT("None"),
		State ? *State->GetLocation_WorldSpace().ToString() : TEXT("None"),
		Base ? *State->GetLocation_BaseSpace().ToString() : TEXT("None"),
		Mesh ? *Mesh->GetComponentLocation().ToString() : TEXT("None"),
		State ? *State->GetVelocity_WorldSpace().ToString() : TEXT("None"),
		!Input ? TEXT("NA") : Move ? TEXT("Present") : TEXT("Missing"),
		Move ? *Move->GetMoveInput_WorldSpace().ToString() : TEXT("None"), int32(Move && Move->bIsJumpPressed),
		*GetNameSafe(Player->GetCurrentMontage()), int32(Sync.LayeredMoves.FindActiveMove<FLayeredMove_AnimRootMotion>() != nullptr),
		int32(Push != nullptr), Push ? int32(Push->FinishVelocitySettings.FinishVelocityMode) : INDEX_NONE,
		Push ? Push->FinishVelocitySettings.ClampVelocity : 0.f, *Detail);
}
