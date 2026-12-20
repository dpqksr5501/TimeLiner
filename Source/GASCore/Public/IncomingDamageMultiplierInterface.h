#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "IncomingDamageMultiplierInterface.generated.h"

struct FGameplayEffectContextHandle;

UINTERFACE(MinimalAPI)
class UIncomingDamageMultiplierInterface : public UInterface
{
	GENERATED_BODY()
};

/** Supplies the target's current multiplier when GAS damage is resolved. */
class GASCORE_API IIncomingDamageMultiplierInterface
{
	GENERATED_BODY()

public:
	virtual float GetIncomingDamageMultiplier() const { return 1.f; }
	/** Optional, authoritative defense for positive damage through the shared damage attribute. */
	virtual bool BlockIncomingDamage(const FGameplayEffectContextHandle& Context, bool bPeriodic) { return false; }
};
