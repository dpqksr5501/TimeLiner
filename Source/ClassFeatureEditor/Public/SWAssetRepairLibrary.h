#pragma once
#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SWAssetRepairLibrary.generated.h"

/** Explicit, editor-only package migration. Does not change gameplay on load. */
UCLASS()
class CLASSFEATUREEDITOR_API USWAssetRepairLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    /** Create a standard redirect at an absent historical path; never overwrite an asset. */
    UFUNCTION(BlueprintCallable, Category="Artistic SW|Asset Repair")
    static bool CreateHistoricalRedirector(const FString& PackageName, UObject* Destination);

    /** Stable graph/default snapshot for checking editor-only serialization repairs. */
    UFUNCTION(BlueprintCallable, Category="Artistic SW|Asset Repair")
    static FString DescribeBlueprintState(class UBlueprint* Blueprint);

    /** Inspect cooked convex hulls, optionally removing only hulls Chaos could not construct. */
    UFUNCTION(BlueprintCallable, Category="Artistic SW|Asset Repair")
    static TArray<int32> RepairInvalidConvexCollision(class UStaticMesh* Mesh, bool bApply = false);

    /** Rename legacy input events in the Stylized Weather demo without changing their graph links. */
    UFUNCTION(BlueprintCallable, Category="Artistic SW|Asset Repair")
    static int32 MigrateWeatherDemoInput(class UBlueprint* Blueprint);

    /** Replace deprecated pure navigation calls while preserving their graph links. */
    UFUNCTION(BlueprintCallable, Category="Artistic SW|Asset Repair")
    static bool MigrateRandomNavigationCall(class UBlueprint* Blueprint);

    /** Replace matching montage segments while retaining timings, slots, and notifies. */
    UFUNCTION(BlueprintCallable, Category="Artistic SW|Asset Repair")
    static bool ReplaceMontageSequence(class UAnimMontage* Montage, class UAnimSequence* Previous, class UAnimSequence* Replacement);
};
