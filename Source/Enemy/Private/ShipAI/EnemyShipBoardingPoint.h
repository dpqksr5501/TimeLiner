#pragma once

#include "ShipBoardingPoint.h"
#include "EnemyShipBoardingPoint.generated.h"

/** Capsule defaults for both sides of the enemy hull. Interaction and landing are shared with the player ship. */
UCLASS(NotBlueprintable)
class AEnemyShipBoardingPoint : public AShipBoardingPoint
{
	GENERATED_BODY()

public:
	AEnemyShipBoardingPoint();
};
