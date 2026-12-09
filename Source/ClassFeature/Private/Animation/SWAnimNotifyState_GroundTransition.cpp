#include "Animation/SWAnimNotifyState_GroundTransition.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimNotifyLibrary.h"
#include "Components/SkeletalMeshComponent.h"

void USWAnimNotifyState_GroundTransition::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	UAnimInstance* AnimInstance = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	if (!AnimInstance || !AnimInstance->Implements<USWGroundTransitionReceiver>() ||
		UAnimNotifyLibrary::IsBlendingOut(EventReference))
	{
		return;
	}

	if (!bRequireDifferentGait || ISWGroundTransitionReceiver::Execute_GetGroundTransitionGait(AnimInstance) != ReferenceGait)
	{
		ISWGroundTransitionReceiver::Execute_RequestGroundTransition(AnimInstance, Request);
	}
}
