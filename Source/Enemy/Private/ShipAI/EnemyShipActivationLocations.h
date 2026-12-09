#pragma once

#include "CoreMinimal.h"

class UWorld;

/** Player locations used for enemy ship dormancy and bundle activation. */
struct FEnemyShipActivationLocations
{
	explicit FEnemyShipActivationLocations(UWorld& World);

	bool IsInRange(const FVector& Location, float ShipRange) const;
	double GetInRangeDistanceSquared(const FVector& Location, float ShipRange) const;

private:
	TArray<FVector> PlayerShips;
	TArray<FVector> PlayerPawns;
};
