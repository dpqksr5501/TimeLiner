#pragma once

#include "Units/RigUnit.h"
#include "SWRigUnit_FootSoleTargets.generated.h"

/** Positions the existing IK targets against the terrain using this mesh's boot geometry. */
USTRUCT(meta=(DisplayName="Align Foot Sole Targets", Category="Foot Placement"))
struct CLASSFEATURE_API FRigUnit_SWFootSoleTargets : public FRigUnitMutable
{
    GENERATED_BODY()

    RIGVM_METHOD()
    virtual void Execute() override;

    UPROPERTY(meta=(Input))
    float LeftContact = 0.f;

    UPROPERTY(meta=(Input))
    float RightContact = 0.f;

    UPROPERTY(meta=(Input))
    bool bTraceEnabled = true;
};
