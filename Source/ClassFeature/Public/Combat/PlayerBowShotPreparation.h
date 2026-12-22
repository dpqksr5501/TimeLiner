#pragma once

#include "Engine/HitResult.h"
#include "Item/Projectiles/ProjectileLaunchTypes.h"

class AActor;

/** Player bow: choose a fixed deck line or independent physical flight at release. */
namespace PlayerBowShotPreparation
{
	CLASSFEATURE_API AActor* GetSupportedShip(const AActor* Actor);
	CLASSFEATURE_API bool IsDeckTarget(const AActor* Shooter, const FHitResult& Surface);
	CLASSFEATURE_API double GetGravityScale(double AuthoredScale);
	/** Only independent ship shots need a point velocity at launch. */
	CLASSFEATURE_API bool Prepare(const AActor* Shooter, const FProjectileShotInput& Input,
		FProjectileShotSnapshot& OutShot, const FHitResult& Surface = FHitResult());
}
