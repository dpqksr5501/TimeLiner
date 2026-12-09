#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "Movement/SWPlayerLocomotion.h"
#include "SWGroundLocomotionLibrary.generated.h"

class UChooserTable;
class UAnimInstance;
class UAnimSequence;
class UPoseSearchDatabase;

namespace UE::PoseSearch
{
	struct IPoseHistory;
}

UENUM(BlueprintType)
enum class ESWGroundLocomotionStyle : uint8
{
	Neutral,
	Relaxed
};

UENUM(BlueprintType)
enum class ESWGroundLocomotionPhase : uint8
{
	Idle,
	TurnInPlace,
	Loop,
	Start,
	Stop,
	Pivot,
	MovingTurn,
	GaitTransition,
	Unavailable UMETA(Hidden),
	LateralCycle
};

UENUM(BlueprintType)
enum class ESWGroundSourceGait : uint8
{
	Walk,
	Run,
	Sprint,
	Unspecified
};

USTRUCT(BlueprintType)
struct FSWGroundLocomotionQuery
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion")
	ESWGroundLocomotionStyle Style = ESWGroundLocomotionStyle::Neutral;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion")
	ESWPlayerGait Gait = ESWPlayerGait::Run;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion")
	ESWGroundLocomotionPhase Phase = ESWGroundLocomotionPhase::Idle;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion")
	ESWGroundSourceGait SourceGait = ESWGroundSourceGait::Unspecified;
};

UCLASS()
class CLASSFEATURE_API USWGroundLocomotionLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintPure, Category = "Locomotion")
	static UPoseSearchDatabase* SelectDatabase(const UChooserTable* Chooser, FSWGroundLocomotionQuery Query);

	static UAnimSequence* MatchDirectionalSequence(UAnimInstance& AnimInstance, const UPoseSearchDatabase& Database,
		const UE::PoseSearch::IPoseHistory* History, ESWGroundLocomotionPhase Phase,
		const FVector& LocalTravel, const FQuat& MeshRotation, float& MatchedTime);

	static void ResolveTransitionPlaybackRange(const UAnimSequence& Clip, ESWGroundLocomotionPhase Phase,
		float MatchedTime, float& StartTime, float& HoldDuration);

	static UAnimSequence* MatchIdleTurnSequence(const UPoseSearchDatabase& Database, double DesiredYaw);

	static UAnimSequence* MatchMovingTurnSequence(const UPoseSearchDatabase& Database, double DesiredYaw,
		float& StartTime, float& EndTime);

	static float MatchGroundLoopEntry(const UAnimSequence& Start, float ExitTime, const UAnimSequence& Loop, float FallbackTime);
};
