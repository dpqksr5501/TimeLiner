#pragma once

#include "Animation/SWGroundLocomotionLibrary.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "Animation/SWMoverGroundAnimInstance.h"
#include "SWGroundLocomotionAuthoringLibrary.generated.h"

class UAnimSequence;
class UAnimSequenceBase;
class UAnimBlueprint;
class UBlendSpace;
class UChooserTable;
class UPoseSearchDatabase;
class UPoseSearchSchema;

USTRUCT(BlueprintType)
struct FSWGroundDatabaseRow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion")
	FSWGroundLocomotionQuery Query;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Locomotion")
	TObjectPtr<UPoseSearchDatabase> Database;
};

UCLASS()
class CLASSFEATUREEDITOR_API USWGroundLocomotionAuthoringLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Creates a database from an explicit style-specific clip list. Caller owns saving. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static UPoseSearchDatabase* CreateGroundDatabase(const FString& PackageName, UPoseSearchSchema* Schema,
		const TArray<UAnimSequence*>& Clips);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static UChooserTable* CreateGroundChooser(const FString& PackageName, const TArray<FSWGroundDatabaseRow>& Rows);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool AddGroundTurnDatabases(UChooserTable* Chooser, const TArray<FSWGroundDatabaseRow>& Rows);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool AddGroundGaitTransitionDatabases(UChooserTable* Chooser, const TArray<FSWGroundDatabaseRow>& Rows);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool RestoreEarlyGroundTransition(UAnimSequenceBase* Sequence, int32 EventIndex, FName NotifyName,
		float TriggerTime, float Duration, ESWPlayerGait ReferenceGait);

	/** Restores the stock Blueprint notify state lost when retargeting an incomplete source dependency set. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static int32 RestoreTransitionNotifies(UAnimSequenceBase* Target, const UAnimSequenceBase* Original);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool AddGroundClips(UPoseSearchDatabase* Database, const TArray<UAnimSequence*>& Clips);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigurePlayerGroundGraph(UAnimBlueprint* Blueprint, UChooserTable* Chooser, ESWGroundLocomotionStyle Style);

	/** Inspect the generated fields consumed by a donor AnimBP before binding native input. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static FString DescribeGroundAnimationContract(UAnimBlueprint* Blueprint, const TArray<FName>& Members);

	/** Rebind the donated Motion Matching and movement snapshot to the native Mover player. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool BindMoverGroundGraph(UAnimBlueprint* Blueprint, UChooserTable* Chooser, ESWGroundLocomotionStyle Style);

	/** Adapts the stock Mover snapshot for the isolated Manny graph before the asset remap. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool BindMoverLocomotionSnapshot(UAnimBlueprint* Blueprint);

	/** Lists authored source rows that have no searchable samples in the built database. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ReadUnindexedPoseRows(UPoseSearchDatabase* Database, TArray<int32>& UnindexedRows);

	/** Remaps authored object references in a copy of the original GASP Chooser. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static int32 RemapLocomotionChooser(UChooserTable* Chooser, const TMap<UObject*, UObject*>& Replacements);

	/** Supplies project data to the two existing CMC Chooser nodes. Keeps the separate Pose Search and pose links. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool BindCmcGroundChooserNodes(UAnimBlueprint* Blueprint, UChooserTable* GroundTable, ESWGroundLocomotionStyle Style);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigurePlayerCmcRuntime(UAnimBlueprint* Blueprint);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigurePlayerCmcStrafe(UAnimBlueprint* Blueprint);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool AddLateralCycleDatabases(UChooserTable* Chooser, const TArray<FSWGroundDatabaseRow>& Rows);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool InstallProjectAirAndWaterGraph(UAnimBlueprint* Ground, UAnimBlueprint* AirAndWater);

	/** Preserves the project's authored airborne branch and montage slots in the CMC graph. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool InstallCmcProjectPoseBranches(UAnimBlueprint* Cmc, UAnimBlueprint* ProjectGround, UAnimBlueprint* ProjectSwim);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool InstallCmcMountedPose(UAnimBlueprint* Cmc, UAnimBlueprint* ProjectGround);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool UsePlayerMeshForProceduralRigs(UAnimBlueprint* Blueprint);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool BindPlayerGroundPivot(UAnimBlueprint* Blueprint);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ReplaceRetargetedBoneTracks(UAnimSequence* Sequence, UAnimSequence* Corrected);

	/** Preserves the authored tumble on the skeleton while the roll root supplies translation. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool BakeRollRootRotationIntoPose(UAnimSequence* Sequence);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool InstallAirbornePoses(UAnimBlueprint* Blueprint, const TArray<UAnimSequence*>& Clips);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigureMoverRootYaw(UAnimBlueprint* Blueprint);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigureMoverPosePlayback(UAnimBlueprint* Blueprint);

	/** Routes project airborne and full-body montage poses around the ground-only correction layers. */
	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigureMoverGroundPoseCorrections(UAnimBlueprint* Blueprint);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigureMoverStrideWarping(UAnimBlueprint* Blueprint);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool BindMoverLandingHandoff(UAnimBlueprint* Blueprint);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigureMoverLandingRecovery(UAnimBlueprint* Blueprint);

	/** Reads jump descent and fall-loop handoff from the linked source clips. */
	UFUNCTION(BlueprintCallable, Category = "Locomotion|Authoring")
	static bool ConfigurePlayerJumpContinuity(UAnimBlueprint* Blueprint, UAnimSequence* Walk = nullptr,
		UAnimSequence* Sprint = nullptr, UAnimSequence* RunLandingAlternative = nullptr, UAnimSequence* Left = nullptr,
		UAnimSequence* Right = nullptr, UAnimSequence* Backward = nullptr);

	/** Filters forward Walk transitions by the previous gait before pose matching. */
	UFUNCTION(BlueprintCallable, Category = "Locomotion|Authoring")
	static bool ConfigureForwardWalkTransitionSource(UChooserTable* WalkTransitions);

	/** Binds the native ground route and removes the empty Blueprint snapshot callback. */
	UFUNCTION(BlueprintCallable, Category = "Locomotion|Authoring")
	static bool BindNativePlayerLocomotion(UAnimBlueprint* Blueprint);

	UFUNCTION(BlueprintCallable, Category = "Locomotion|Authoring")
	static bool RemoveUnusedPlayerBlueprintNodes(UBlueprint* Blueprint);

	/** Authors a stop-to-idle request at the clip's measured stationary tail. */
	UFUNCTION(BlueprintCallable, Category = "Locomotion|Authoring")
	static bool ConfigureStopCompletion(UAnimSequence* Clip);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigureMoverForwardLandingVariants(UAnimBlueprint* Blueprint, UAnimSequence* Walk, UAnimSequence* Sprint, UAnimSequence* Run = nullptr);

	UFUNCTION(BlueprintCallable, Category = "Locomotion|Authoring")
	static bool ConfigureMoverHeavyLandingVariants(UAnimBlueprint* Blueprint, UAnimSequence* Stand,
		UAnimSequence* Walk, UAnimSequence* Run, UAnimSequence* Sprint);

	UFUNCTION(BlueprintCallable, Category = "Locomotion|Authoring")
	static bool ConfigureMoverDirectionalLandingVariants(UAnimBlueprint* Blueprint,
		const TMap<ESWLandingDirection, FSWDirectionalLandingVariants>& Sources);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigureForwardSlopeBlendSpace(UBlendSpace* BlendSpace, UAnimSequence* Down, UAnimSequence* Flat, UAnimSequence* Up);

	UFUNCTION(BlueprintCallable, Category = "Artistic SW|Authoring|Locomotion")
	static bool ConfigureMoverSlopeLoops(UAnimBlueprint* Blueprint, UBlendSpace* Walk, UBlendSpace* Run);
};
