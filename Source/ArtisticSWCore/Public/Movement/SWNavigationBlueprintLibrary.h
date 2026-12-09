#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "SWNavigationBlueprintLibrary.generated.h"

class ANavigationData;
class UNavigationQueryFilter;

UCLASS()
class ARTISTICSWCORE_API USWNavigationBlueprintLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()

public:
    // Keep the original evaluation order when migrating legacy pure navigation calls.
    UFUNCTION(BlueprintPure, Category="AI|Navigation", meta=(WorldContext="WorldContextObject", DisplayName="Sample Navigable Location"))
    static bool SampleNavigableLocation(UObject* WorldContextObject, const FVector& Origin, FVector& RandomLocation,
        float Radius, ANavigationData* NavData = nullptr, TSubclassOf<UNavigationQueryFilter> FilterClass = {});
};
