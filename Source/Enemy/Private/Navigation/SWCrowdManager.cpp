#include "SWCrowdManager.h"

#include "Engine/World.h"

void USWCrowdManager::OnNavDataUnregistered(ANavigationData& NavData)
{
	const UWorld* World = GetWorld();
	if (World && (World->bIsTearingDown || World->IsBeingCleanedUp()))
	{
		if (GetNavData() == &NavData)
		{
			SetNavData(nullptr, false);
			DestroyCrowdManager();
		}
		return;
	}

	Super::OnNavDataUnregistered(NavData);
}
