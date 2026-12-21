#pragma once

#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "SWAnimNotifyState_SwordDraw.generated.h"

class UMaterialInterface;
class USoundBase;

/** Cosmetic only. Per-weapon state lives on the owner, never on the shared notify. */
UCLASS(meta = (DisplayName = "Samurai Sword Draw"))
class ENEMY_API USWAnimNotifyState_SwordDraw : public UAnimNotifyState
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere, Category = "Draw") TObjectPtr<UMaterialInterface> DrawMaterial;
	UPROPERTY(EditAnywhere, Category = "Draw") TObjectPtr<USoundBase> DrawSound;
	virtual void NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation, float FrameDeltaTime,
		const FAnimNotifyEventReference& EventReference) override;
	virtual void NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
		const FAnimNotifyEventReference& EventReference) override;
};
