#include "ShipBoardingPoint.h"

#include "BaseGameplayTags.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InteractableComponent.h"
#include "BoxInteractableComponent.h"
#include "CapsuleInteractableComponent.h"
#include "Ship.h"

namespace
{
	const FName StairTag(TEXT("ShipStairRamp"));
	constexpr float StairLimitDegrees = 73.f; // Steepest proxy is 64 degrees, plus roll.
}

void SWShipBoarding::ConfigureStairRamp(UPrimitiveComponent& Part)
{
	// Older Blueprint variants predate the tag. Avoid changing the whole hull or shared cube asset.
	if (Part.GetFName() == TEXT("Stair_Front") || Part.GetFName() == TEXT("Stair_Back"))
	{
		Part.ComponentTags.AddUnique(StairTag);
	}
	if (Part.ComponentHasTag(StairTag))
	{
		Part.SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Increase, StairLimitDegrees));
	}
}

float SWShipBoarding::StairFloorReach(const UPrimitiveComponent* Base, const FVector& PlanarDelta, const FVector& Up)
{
	if (!IsValid(Base) || !Base->ComponentHasTag(StairTag)) return 0.f;
	const FVector Normal = Base->GetUpVector();
	const double Vertical = Normal.Dot(Up);
	if (Vertical < FMath::Cos(FMath::DegreesToRadians(StairLimitDegrees))) return 0.f;
	// Predict only the drop along the current ramp. Bound the probe even after a long hitch.
	const double Drop = PlanarDelta.Dot(Normal) / Vertical;
	return FMath::Clamp(float(Drop) + FloorClearance + 2.f, 0.f, 80.f);
}

void SWShipBoarding::InstallWaterlineCollision(AShip& Ship)
{
	if (!Ship.GetDeckMeshComplex() || !Ship.GetDeckMeshComplex()->GetStaticMesh())
	{
		return;
	}

	// The detailed hull is a thin triangle surface. A rising hull can move past
	// a swimmer between sweeps. Close the two sides and keel with solid queries,
	// leaving the lower cabin floor (~39 cm) and both decks open.
	auto AddPanel = [&Ship](FName Name, FVector Center, FVector HalfSize)
	{
		auto* Panel = NewObject<UBoxComponent>(&Ship, Name);
		Panel->SetupAttachment(Ship.GetRootComponent());
		Panel->SetRelativeLocation(Center);
		Panel->InitBoxExtent(HalfSize);
		Panel->BodyInstance.bAutoWeld = false;
		Panel->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Panel->SetCollisionObjectType(ECC_WorldDynamic);
		Panel->SetCollisionResponseToAllChannels(ECR_Ignore);
		Panel->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		Panel->SetGenerateOverlapEvents(false);
		Panel->SetCanEverAffectNavigation(false);
		Panel->CanCharacterStepUpOn = ECB_No;
		Panel->SetWalkableSlopeOverride(FWalkableSlopeOverride(WalkableSlope_Unwalkable, 0.f));
		Panel->RegisterComponent();
	};
	const FVector SideExtent(1200, 35, 230);
	AddPanel(TEXT("PortWaterline"), FVector(100, -380, 65), SideExtent);
	AddPanel(TEXT("StarboardWaterline"), FVector(100, 380, 65), SideExtent);
	AddPanel(TEXT("KeelWaterline"), FVector(100, 0, -75), FVector(1200, 350, 90));
}

const AShip* SWShipBoarding::GetArrivalShip(const USceneComponent* Frame)
{
	const AShip* Ship = Frame ? Cast<AShip>(Frame->GetOwner()) : nullptr;
	if (!IsValid(Ship) || Frame != Ship->GetBoardingArrivalPoint())
	{
		return nullptr;
	}
	// Legacy test ships without deck meshes still use their exact authored target.
	const auto* Simple = Ship->GetDeckMeshSimple();
	const auto* Complex = Ship->GetDeckMeshComplex();
	return (Simple && Simple->GetStaticMesh()) || (Complex && Complex->GetStaticMesh()) ? Ship : nullptr;
}

bool SWShipBoarding::ResolveLanding(const AShip& Ship, const ACharacter& Character,
	FTransform& Target, FHitResult& DeckHit)
{
	const UCapsuleComponent* Capsule = Character.GetCapsuleComponent();
	const UCharacterMovementComponent* Movement = Character.GetCharacterMovement();
	if (!Capsule || !Movement || !Ship.AllowsPlayerBoarding() || Ship.IsSinking()
		|| Ship.IsHidden() || !Ship.GetActorEnableCollision())
	{
		return false;
	}

	const float Radius = Capsule->GetScaledCapsuleRadius();
	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, HalfHeight);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ShipBoardingLanding), false, &Character);
	Params.AddIgnoredActors(Capsule->GetMoveIgnoreActors());
	Params.AddIgnoredComponents(Capsule->GetMoveIgnoreComponents());
	const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
	const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
	const UWorld* World = Ship.GetWorld();
	const FRotator Facing(0.f, Target.Rotator().Yaw, 0.f);
	const FQuat Rotation = Facing.Quaternion();
	// Stay on this deck level. A second passenger may already occupy the shared marker.
	const float Spacing = Radius * 2.f + 5.f;
	const FVector Forward = Facing.Vector() * Spacing;
	const FVector Right = Rotation.GetRightVector() * Spacing;
	for (const FVector& Offset : {FVector::ZeroVector, Right, -Right, Forward, -Forward,
		Forward + Right, Forward - Right, -Forward + Right, -Forward - Right})
	{
		const FVector Start = Target.GetLocation() + Offset;
		const FVector End = Start - FVector::UpVector * (2.f * HalfHeight);
		FHitResult Hit;
		if (!World->SweepSingleByChannel(Hit, Start, End, Rotation, Channel, Shape, Params, Responses)
			|| !Hit.IsValidBlockingHit() || !Movement->IsWalkable(Hit)
			|| (Hit.GetComponent() != Ship.GetDeckMeshSimple() && Hit.GetComponent() != Ship.GetDeckMeshComplex()))
		{
			continue;
		}
		const FVector Standing = Hit.Location + FVector::UpVector * FloorClearance;
		if (!World->OverlapBlockingTestByChannel(Standing, Rotation, Channel, Shape, Params, Responses))
		{
			Target = FTransform(Rotation, Standing);
			DeckHit = Hit;
			return true;
		}
	}
	return false;
}

AShipBoardingPoint::AShipBoardingPoint()
{
	PrimaryActorTick.bCanEverTick = false;

	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));
	RootComponent = SceneRoot;

	PointMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PointMesh"));
	PointMesh->SetupAttachment(SceneRoot);
	PointMesh->SetCollisionProfileName(TEXT("NoCollision"));

	BoardingInteractable = CreateDefaultSubobject<UInteractableComponent>(TEXT("BoardingInteractable"));
	BoardingInteractable->SetupAttachment(SceneRoot);
	BoardingInteractable->SetCollisionProfileName(TEXT("Interactable"));
	BoardingInteractable->InteractableIdTag = Interactable_Id_Ship_BoardingPoint;

	BoardingBoxInteractable = CreateDefaultSubobject<UBoxInteractableComponent>(TEXT("BoardingBoxInteractable"));
	BoardingBoxInteractable->SetupAttachment(SceneRoot);
	BoardingBoxInteractable->SetCollisionProfileName(TEXT("Interactable"));
	BoardingBoxInteractable->InteractableIdTag = Interactable_Id_Ship_BoardingPoint;
	BoardingBoxInteractable->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BoardingBoxInteractable->SetVisibility(false);

	BoardingCapsuleInteractable = CreateDefaultSubobject<UCapsuleInteractableComponent>(TEXT("BoardingCapsuleInteractable"));
	BoardingCapsuleInteractable->SetupAttachment(SceneRoot);
	BoardingCapsuleInteractable->SetCollisionProfileName(TEXT("Interactable"));
	BoardingCapsuleInteractable->InteractableIdTag = Interactable_Id_Ship_BoardingPoint;
	BoardingCapsuleInteractable->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BoardingCapsuleInteractable->SetVisibility(false);

	bReplicates = true;
	SetReplicateMovement(false);
}

void AShipBoardingPoint::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (PointMesh)
	{
		PointMesh->SetStaticMesh(PointMeshAsset);
		PointMesh->SetRelativeTransform(MeshRelativeTransform);
	}

	if (bUseLegacySphereAuthoring && InteractionShape == EBoardingInteractionShape::Sphere)
	{
		if (BoardingInteractable)
		{
			BoardingInteractable->SetSphereRadius(FMath::Max(1.0f, InteractionSphereRadius));
			BoardingInteractable->SetRelativeTransform(InteractionRelativeTransform);
		}
	}

	RefreshInteractionShapeState();
}

void AShipBoardingPoint::BeginPlay()
{
	Super::BeginPlay();

	InitializeInteractionShapeComponents();
	RefreshInteractionShapeState();
}

void AShipBoardingPoint::InitializeInteractionShapeComponents()
{
	const FText ObjectText = NSLOCTEXT("ShipInteraction", "BoardingPointObject", "Ship");
	const FText ActionText = NSLOCTEXT("ShipInteraction", "BoardingPointAction", "Board");

	if (BoardingInteractable)
	{
		BoardingInteractable->InitializeInteractable(ObjectText, ActionText);
		BoardingInteractable->OnInteracted.AddUniqueDynamic(this, &AShipBoardingPoint::HandleInteracted);
	}

	if (BoardingBoxInteractable)
	{
		BoardingBoxInteractable->InitializeInteractable(ObjectText, ActionText);
		BoardingBoxInteractable->OnInteracted.AddUniqueDynamic(this, &AShipBoardingPoint::HandleInteracted);
	}

	if (BoardingCapsuleInteractable)
	{
		BoardingCapsuleInteractable->InitializeInteractable(ObjectText, ActionText);
		BoardingCapsuleInteractable->OnInteracted.AddUniqueDynamic(this, &AShipBoardingPoint::HandleInteracted);
	}
}

void AShipBoardingPoint::RefreshInteractionShapeState()
{
	const AShip* OwningShip = GetOwningShip();
	const bool bAllowsBoarding = !OwningShip || OwningShip->AllowsPlayerBoarding();

	auto UpdateShape = [bAllowsBoarding](UShapeComponent* ShapeComp, bool bSelected)
	{
		if (!ShapeComp)
		{
			return;
		}

		const bool bEnableQuery = bSelected && bAllowsBoarding;
		ShapeComp->SetCollisionEnabled(bEnableQuery ? ECollisionEnabled::QueryOnly : ECollisionEnabled::NoCollision);
		ShapeComp->SetVisibility(bSelected);
		ShapeComp->SetHiddenInGame(true);
	};

	UpdateShape(BoardingInteractable, InteractionShape == EBoardingInteractionShape::Sphere);
	UpdateShape(BoardingBoxInteractable, InteractionShape == EBoardingInteractionShape::Box);
	UpdateShape(BoardingCapsuleInteractable, InteractionShape == EBoardingInteractionShape::Capsule);
}

UShapeComponent* AShipBoardingPoint::GetActiveBoardingInteractable() const
{
	UShapeComponent* SelectedShape = nullptr;
	switch (InteractionShape)
	{
	case EBoardingInteractionShape::Sphere:
		SelectedShape = BoardingInteractable;
		break;
	case EBoardingInteractionShape::Box:
		SelectedShape = BoardingBoxInteractable;
		break;
	case EBoardingInteractionShape::Capsule:
		SelectedShape = BoardingCapsuleInteractable;
		break;
	default:
		SelectedShape = BoardingInteractable;
		break;
	}

	if (!SelectedShape)
	{
		SelectedShape = BoardingInteractable;
	}

	return SelectedShape;
}

bool AShipBoardingPoint::IsBoardingAvailable(const UPrimitiveComponent* Component) const
{
	const AShip* Ship = GetOwningShip();
	return IsValid(Ship) && Ship->AllowsPlayerBoarding() && !Ship->IsSinking()
		&& !Ship->IsHidden() && Ship->GetActorEnableCollision() && !IsHidden() && GetActorEnableCollision()
		&& IsValid(Component) && Component == GetActiveBoardingInteractable() && Component->IsQueryCollisionEnabled();
}

bool AShipBoardingPoint::IsWithinSeaBoardingReach(
	const UPrimitiveComponent* Component, const FVector& Origin, float Reach) const
{
	if (!IsBoardingAvailable(Component))
	{
		return false;
	}

	// A rotated boarding capsule can be much thinner than its world-space box.
	// Match the vertical sphere sweep used for target selection on the client.
	const float VerticalReach = Reach + SeaBoardingVerticalReach;
	return Reach > 0.f && FMath::Abs(Component->Bounds.GetBox().GetClosestPointTo(Origin).Z - Origin.Z) <= VerticalReach
		&& Component->OverlapComponent(Origin, FQuat::Identity, FCollisionShape::MakeCapsule(Reach, VerticalReach + Reach));
}

AShip* AShipBoardingPoint::GetOwningShip() const
{
	const AActor* Current = GetParentActor();
	if (!Current)
	{
		Current = GetAttachParentActor();
	}
	if (!Current)
	{
		Current = GetOwner();
	}

	while (Current)
	{
		if (AShip* Ship = const_cast<AShip*>(Cast<AShip>(Current)))
		{
			return Ship;
		}
		Current = Current->GetAttachParentActor();
	}

	return nullptr;
}

void AShipBoardingPoint::HandleInteracted(AActor* Interactor)
{
	if (AShip* Ship = GetOwningShip())
	{
		Ship->BoardFromSea(Interactor);
	}
}
