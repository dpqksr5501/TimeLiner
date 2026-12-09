#pragma once

#include "Engine/AssetUserData.h"
#include "SWFootSoleProfile.generated.h"

USTRUCT()
struct FSWFootSolePoint
{
    GENERATED_BODY()

    UPROPERTY()
    FVector AnkleLocal = FVector::ZeroVector;

    UPROPERTY()
    FVector BallLocal = FVector::ZeroVector;

    UPROPERTY()
    float BallWeight = 0.f;
};

/** Lower shoe support points baked from the mesh's skin weights in the editor. */
UCLASS()
class CLASSFEATURE_API USWFootSoleProfile : public UAssetUserData
{
    GENERATED_BODY()

public:
    UPROPERTY()
    TArray<FSWFootSolePoint> Left;

    UPROPERTY()
    TArray<FSWFootSolePoint> Right;
};
