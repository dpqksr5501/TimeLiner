#include "Animation/SWAnimNotifyState_SwordDraw.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "BossAI/BossDeckPatternComponent.h"
#include "BossAI/ShipBossEnemy.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"

void USWAnimNotifyState_SwordDraw::NotifyTick(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	float FrameDeltaTime, const FAnimNotifyEventReference& EventReference)
{
	AShipBossEnemy* Boss = MeshComp ? Cast<AShipBossEnemy>(MeshComp->GetOwner()) : nullptr;
	UAnimMontage* Montage = Cast<UAnimMontage>(Animation);
	auto* Anim = MeshComp ? MeshComp->GetAnimInstance() : nullptr;
	if (!Boss || !Boss->GetDeckPatterns() || Boss->GetMesh() != MeshComp || !Montage || !Anim
		|| !Anim->Montage_IsActive(Montage) || Boss->GetNetMode() == NM_DedicatedServer) return;

	// Section jumps and variable hold lengths must not advance the draw on a wall clock.
	const float Position = Anim->Montage_GetPosition(Montage);
	const FName Section = Anim->Montage_GetCurrentSection(Montage);
	const int32 Index = Montage->GetSectionIndex(Section);
	if (Index == INDEX_NONE) return;
	float Start, End;
	Montage->GetSectionStartAndEndTime(Index, Start, End);
	const float Alpha = FMath::Clamp((Position - Start) / FMath::Max(End - Start, KINDA_SMALL_NUMBER), 0.f, 1.f);
	const bool bCut = Section == TEXT("DashSlash") || Section == TEXT("DashHold");
	float Length = Section == TEXT("WindupHold") ? 6.f : 140.f;
	if (Section == TEXT("Windup")) Length = FMath::Lerp(140.f, 6.f, FMath::SmoothStep(0.25f, 0.9f, Alpha));
	if (bCut) Length = FMath::Lerp(6.f, 140.f, Section == TEXT("DashHold") ? 1.f : FMath::SmoothStep(0.f, 0.65f, Alpha));
	const float Flash = Section == TEXT("DashSlash") ? 5.f * FMath::Sin(PI * Alpha) : 0.f;
	Boss->GetDeckPatterns()->UpdateSwordDraw(DrawMaterial, DrawSound, Length, Flash, bCut);
}

void USWAnimNotifyState_SwordDraw::NotifyEnd(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
	const FAnimNotifyEventReference& EventReference)
{
	AShipBossEnemy* Boss = MeshComp ? Cast<AShipBossEnemy>(MeshComp->GetOwner()) : nullptr;
	if (Boss && Boss->GetMesh() == MeshComp && Boss->GetDeckPatterns()) Boss->GetDeckPatterns()->EndSwordDraw();
}
