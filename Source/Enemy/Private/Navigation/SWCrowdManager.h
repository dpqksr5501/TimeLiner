#pragma once

#include "Navigation/CrowdManager.h"
#include "SWCrowdManager.generated.h"

UCLASS()
class USWCrowdManager : public UCrowdManager
{
	GENERATED_BODY()

public:
	virtual void OnNavDataUnregistered(ANavigationData& NavData) override;
};
