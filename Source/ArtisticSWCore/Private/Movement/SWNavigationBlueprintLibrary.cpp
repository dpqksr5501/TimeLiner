#include "Movement/SWNavigationBlueprintLibrary.h"

#include "NavigationSystem.h"

bool USWNavigationBlueprintLibrary::SampleNavigableLocation(UObject* WorldContextObject, const FVector& Origin,
    FVector& RandomLocation, float Radius, ANavigationData* NavData, TSubclassOf<UNavigationQueryFilter> FilterClass)
{
    return UNavigationSystemV1::K2_GetRandomLocationInNavigableRadius(
        WorldContextObject, Origin, RandomLocation, Radius, NavData, FilterClass);
}
