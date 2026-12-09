#pragma once

#include "GameFramework/Pawn.h"
#include "MoverSimulationTypes.h"
#include "Movement/SWPlayerLocomotion.h"
#include "SWMoverPlayerPawn.generated.h"

class UCameraComponent;
class UCapsuleComponent;
class UCharacterMoverComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UInputMappingContext;
class USkeletalMeshComponent;
class USpringArmComponent;
class USWFoleyComponent;
struct FInputActionValue;

UCLASS(Blueprintable)
class CLASSFEATURE_API ASWMoverPlayerPawn : public APawn, public IMoverInputProducerInterface
{
	GENERATED_BODY()

public:
	ASWMoverPlayerPawn();
	virtual FVector GetVelocity() const override;
	virtual void ProduceInput_Implementation(int32 SimTimeMs, FMoverInputCmdContext& InputCmd) override;

	UFUNCTION(BlueprintPure, Category = "Locomotion")
	UCharacterMoverComponent* GetMover() const { return Mover; }

	UFUNCTION(BlueprintPure, Category = "Locomotion")
	USkeletalMeshComponent* GetMesh() const { return Mesh; }
	UCapsuleComponent* GetCapsuleComponent() const { return Capsule; }

	UFUNCTION(BlueprintPure, Category = "Locomotion")
	ESWPlayerGait GetMovementGait() const;

	UFUNCTION(BlueprintPure, Category = "Locomotion")
	ESWPlayerGait GetLastGroundMovementGait() const;

	UFUNCTION(BlueprintCallable, Category = "Locomotion|Input")
	void SetMoveIntent(FVector2D RightAndForward);

	UFUNCTION(BlueprintCallable, Category = "Locomotion|Input")
	void SetSprintRequested(bool bRequested) { Requests.bWantsSprint = bRequested; }

	UFUNCTION(BlueprintCallable, Category = "Locomotion|Input")
	void SetWalkRequested(bool bRequested) { Requests.bWantsWalk = bRequested; }

protected:
	virtual void PostInitializeComponents() override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void PawnClientRestart() override;
	virtual void UnPossessed() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Locomotion")
	TObjectPtr<UCapsuleComponent> Capsule;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Locomotion")
	TObjectPtr<UCharacterMoverComponent> Mover;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Locomotion")
	TObjectPtr<USkeletalMeshComponent> Mesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Audio")
	TObjectPtr<USWFoleyComponent> FoleyComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<USpringArmComponent> SpringArm;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

private:
	void Move(const FInputActionValue& Value);
	void Look(const FInputActionValue& Value);
	void StopMove();
	void StartSprint();
	void StopSprint();
	void ToggleWalk();
	void StartJump();
	void StopJump();
	void RemoveInputContexts();

	UPROPERTY()
	TArray<TObjectPtr<UInputMappingContext>> InputContexts;

	UPROPERTY()
	TObjectPtr<UInputAction> MoveAction;
	UPROPERTY()
	TObjectPtr<UInputAction> LookAction;
	UPROPERTY()
	TObjectPtr<UInputAction> MouseLookAction;
	UPROPERTY()
	TObjectPtr<UInputAction> JumpAction;

	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> InputSubsystem;
	TArray<TWeakObjectPtr<UInputMappingContext>> AddedContexts;
	FVector2D MoveIntent = FVector2D::ZeroVector;
	FSWPlayerLocomotionInputs Requests;
	bool bJumpPressed = false;
	bool bJumpJustPressed = false;
};
