#pragma once

#include "GameFramework/GameModeBase.h"
#include "SWMoverLocomotionPreviewGameMode.generated.h"

/** Explicit game-mode override for testing the Mover player before switching production spawning. */
UCLASS(NotBlueprintable, Transient)
class CLASSFEATURE_API ASWMoverLocomotionPreviewGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ASWMoverLocomotionPreviewGameMode();
};
