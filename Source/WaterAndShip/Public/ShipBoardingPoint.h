#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ShipBoardingPoint.generated.h"

class AShip;
class ACharacter;
class UInteractableComponent;
class UBoxInteractableComponent;
class UCapsuleInteractableComponent;
class UShapeComponent;
class UPrimitiveComponent;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;

namespace SWShipBoarding
{
	// Only the authored inclined collision proxies are walkable beyond the normal slope limit.
	WATERANDSHIP_API void ConfigureStairRamp(UPrimitiveComponent& Part);
	WATERANDSHIP_API float StairFloorReach(const UPrimitiveComponent* Base, const FVector& PlanarDelta, const FVector& Up);
	// Shared by the player and enemy variants of the same hull.
	WATERANDSHIP_API void InstallWaterlineCollision(AShip& Ship);
	// Both movement backends resolve against the current ship pose at teleport time.
	constexpr float FloorClearance = 2.15f;
	WATERANDSHIP_API const AShip* GetArrivalShip(const USceneComponent* Frame);
	WATERANDSHIP_API bool ResolveLanding(const AShip& Ship, const ACharacter& Character,
		FTransform& Target, FHitResult& DeckHit);
}

UENUM(BlueprintType)
enum class EBoardingInteractionShape : uint8
{
	Sphere,
	Box,
	Capsule
};

/**
 * A reusable sea-boarding point authored as a Child Actor Component inside a
 * ship Blueprint. Add or duplicate as many instances as the ship needs.
 */
UCLASS(BlueprintType, Blueprintable)
class WATERANDSHIP_API AShipBoardingPoint : public AActor
{
	GENERATED_BODY()

public:
	AShipBoardingPoint();

	virtual void OnConstruction(const FTransform& Transform) override;

	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	AShip* GetOwningShip() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	UInteractableComponent* GetBoardingInteractable() const { return BoardingInteractable; }

	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	UShapeComponent* GetActiveBoardingInteractable() const;

	// Wave motion can put a swimming pawn below the authored interaction shape.
	static constexpr float SeaBoardingVerticalReach = 400.0f;
	bool IsBoardingAvailable(const UPrimitiveComponent* Component) const;
	bool IsWithinSeaBoardingReach(const UPrimitiveComponent* Component, const FVector& Origin, float Reach) const;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ship|Boarding|Interaction")
	EBoardingInteractionShape InteractionShape = EBoardingInteractionShape::Sphere;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Ship|Boarding|Interaction|Legacy")
	bool bUseLegacySphereAuthoring = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Boarding|Visual")
	TObjectPtr<UStaticMesh> PointMeshAsset;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Boarding|Visual")
	FTransform MeshRelativeTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Boarding|Interaction")
	FTransform InteractionRelativeTransform = FTransform::Identity;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ship|Boarding|Interaction", meta = (ClampMin = "1.0", Units = "cm"))
	float InteractionSphereRadius = 100.0f;

protected:
	virtual void BeginPlay() override;

	UFUNCTION()
	void HandleInteracted(AActor* Interactor);

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding")
	TObjectPtr<UStaticMeshComponent> PointMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding")
	TObjectPtr<UInteractableComponent> BoardingInteractable;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding")
	TObjectPtr<UBoxInteractableComponent> BoardingBoxInteractable;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding")
	TObjectPtr<UCapsuleInteractableComponent> BoardingCapsuleInteractable;

private:
	void InitializeInteractionShapeComponents();
	void RefreshInteractionShapeState();
};
