#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SWCharacterRigValidationLibrary.generated.h"
class UAnimBlueprint;
class UAnimInstance;
class UBlueprint;
class USkeletalMeshComponent;
class USkeletalMesh;
class ACharacter;
class ABasePlayer;
class UPrimitiveComponent;

/** Editor-only inspection and explicit authoring for character rig migration. */
UCLASS()
class CLASSFEATUREEDITOR_API USWCharacterRigValidationLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString DescribeGraph(UBlueprint* Blueprint);
    /** Only named ModifyBone nodes are accepted; validate the entire set before mutation. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool BypassFixedBoneCorrections(UAnimBlueprint* Blueprint, const TArray<FName>& NodeNames);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString SnapshotCharacter(ACharacter* Character);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString SnapshotMotionMatching(UAnimInstance* Animation);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString SnapshotGroundPlayback(UAnimInstance* Animation);
    /** Signed clearance of rendered heel and toe geometry, inspected in PIE only. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString SnapshotFootSurface(USkeletalMeshComponent* Component, FVector PlanePoint, FVector PlaneNormal);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString BuildFootSoleProfile(USkeletalMesh* Mesh);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString DescribeMesh(USkeletalMesh* Mesh);
    /** New PA is fitted from this mesh, never reused from a different bind. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool EnsureRigPhysics(USkeletalMesh* Mesh);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool ConfigureCharacter(UBlueprint* Blueprint, USkeletalMesh* Mesh, UAnimBlueprint* Animation);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static ACharacter* SpawnTestCharacter(UWorld* World, UBlueprint* Blueprint, FVector Location);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool ConfigureTestGameMode(UBlueprint* Blueprint);
    /** Schedules real player input from the PIE game tick, where client RPCs use their normal route. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool QueueLocomotionInput(ABasePlayer* Player, FVector2D Axes, bool bSprint, bool bToggleWalk);
    /** Rebuild only final limb markers on this mesh; preserve authored gun/root. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool ConfigureFinalLimbMarkers(UAnimBlueprint* Blueprint, USkeletalMesh* Mesh);
    /** Append local-only braid dynamics to the existing women's mesh post process. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool ConfigureChWomanBraidDynamics(UAnimBlueprint* Blueprint, USkeletalMesh* Mesh);
    /** Restore the mesh's facial root alignment while keeping the facial descendants' local poses. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool ConfigurePlayerFaceAlignment(UAnimBlueprint* Blueprint, USkeletalMesh* Mesh);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString DescribeBraidEvaluation(USkeletalMeshComponent* Component);
    /** Explicit offline PA authoring, scoped to the two migrated player meshes. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool ConfigureRagdollPhysics(USkeletalMesh* Mesh, const FString& DescriptorJson);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString DescribeRagdollPhysics(USkeletalMesh* Mesh);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static FString SnapshotRagdoll(ACharacter* Character);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool ConfigureRagdollTestGameMode(UBlueprint* Blueprint);
    /** Queues lethal damage on the next authoritative PIE game tick. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool KillRagdollTestCharacter(ACharacter* Character, bool bDirectionalHit = false);
    /** Triggers the real hit-reaction ability in the authoritative PIE world. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool QueueHitReaction(ABasePlayer* Player, AActor* Source);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static bool QueueSwordValidationAction(ABasePlayer* Player, bool bAttack);
    /** Exercise production progress restore with its mandatory life-initialization barrier. */
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static ACharacter* SpawnRagdollTestNewLife(APlayerController* Controller, UBlueprint* Blueprint, FVector Location);
    UFUNCTION(BlueprintCallable, Category="Animation|Rig Validation")
    static void SetRagdollTestMovementBase(ACharacter* Character, UPrimitiveComponent* Base, FVector Velocity);
};
