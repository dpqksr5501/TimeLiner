#include "Movement/SWMoverLocomotionPreviewGameMode.h"

#include "Movement/SWMoverPlayerPawn.h"

ASWMoverLocomotionPreviewGameMode::ASWMoverLocomotionPreviewGameMode()
{
	DefaultPawnClass = ASWMoverPlayerPawn::StaticClass();
}
