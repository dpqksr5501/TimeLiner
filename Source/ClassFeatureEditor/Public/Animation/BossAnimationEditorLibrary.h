#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "BossAnimationEditorLibrary.generated.h"

class UAnimBlueprint;
class UAnimMontage;
class UAnimSequence;

UCLASS()
class CLASSFEATUREEDITOR_API UBossAnimationEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Use pose inertia for Idle <-> Walk / Run before the cached ground pose reaches any combat slots. */
	UFUNCTION(BlueprintCallable, Category = "Animation|Boss")
	static bool ConfigureGroundTransitions(UAnimBlueprint* Blueprint);

	/** Builds timing sections on dedicated in-place copies without gameplay notifies. */
	UFUNCTION(BlueprintCallable, Category = "Animation|Boss")
	static bool ConfigureDeckPatternMontage(UAnimMontage* Montage, UAnimSequence* Sequence,
		FName Slot, float StrikeStart, float StrikeContact, FName SingleSection = "Reload", float SingleDuration = 1.85f);
};
