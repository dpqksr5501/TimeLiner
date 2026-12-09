#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "Movement/SWPlayerLocomotion.h"
#include "UObject/Interface.h"
#include "SWAnimNotifyState_GroundTransition.generated.h"

UENUM(BlueprintType)
enum class ESWGroundTransitionRequest : uint8
{
	ReTransition,
	ToLoop
};

UINTERFACE(BlueprintType)
class CLASSFEATURE_API USWGroundTransitionReceiver : public UInterface
{
	GENERATED_BODY()
};

class CLASSFEATURE_API ISWGroundTransitionReceiver
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Locomotion")
	ESWPlayerGait GetGroundTransitionGait() const;

	UFUNCTION(BlueprintNativeEvent, BlueprintCallable, Category = "Locomotion")
	void RequestGroundTransition(ESWGroundTransitionRequest Request);
};

UCLASS(meta = (DisplayName = "Early Ground Transition"))
class CLASSFEATURE_API USWAnimNotifyState_GroundTransition : public UAnimNotifyState
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Locomotion")
	bool bRequireDifferentGait = true;

	UPROPERTY(EditAnywhere, Category = "Locomotion", meta = (EditCondition = "bRequireDifferentGait"))
	ESWPlayerGait ReferenceGait = ESWPlayerGait::Walk;

	UPROPERTY(EditAnywhere, Category = "Locomotion")
	ESWGroundTransitionRequest Request = ESWGroundTransitionRequest::ReTransition;

	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime,
		const FAnimNotifyEventReference& EventReference) override;
};
