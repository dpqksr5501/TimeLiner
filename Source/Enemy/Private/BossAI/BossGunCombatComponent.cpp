#include "BossAI/BossGunCombatComponent.h"
#include "BossAI/BossDeckPatternComponent.h"
#include "BossAI/GunnerBossEnemy.h"
#include "BossAI/GunnerBossCombatData.h"
#include "BossAI/BossGunMovementComponent.h"
#include "BaseGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "AIController.h"
#include "Animation/AnimInstance.h"
#include "Components/BaseHealthComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ShipAI/EnemyShip.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Misc/App.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Components/CombatHitResolverComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"

UBossGunCombatComponent::UBossGunCombatComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	SetIsReplicatedByDefault(true);
}

AGunnerBossEnemy* UBossGunCombatComponent::Boss() const { return Cast<AGunnerBossEnemy>(GetOwner()); }
const UGunnerBossCombatData* UBossGunCombatComponent::Data() const { return Boss() ? Boss()->CombatData.Get() : nullptr; }

void UBossGunCombatComponent::BeginPlay()
{
	Super::BeginPlay();
	const auto* Profile = Data();
	if (Profile && Profile->bCommanderPatterns && GetNetMode() != NM_DedicatedServer && FApp::CanEverRender())
	{
		// Begin asynchronous preparation before the first visible shot. Never stall combat to wait for shaders.
		for (UNiagaraSystem* Effect : { Profile->MuzzleFlash.Get(), Profile->Smoke.Get(), Profile->CharacterHit.Effect.Get(),
			Profile->WoodHit.Effect.Get(), Profile->MetalHit.Effect.Get(), Profile->WaterHit.Effect.Get(), Profile->OtherHit.Effect.Get() })
		{
			if (!Effect) continue;
#if WITH_EDITOR
			Effect->PollForCompilationComplete();
#endif
			Effect->PrecacheAssetPSOs();
		}
	}
	if (Boss() && Boss()->HasAuthority() && Data() && Data()->bCommanderPatterns && Boss()->GetHealthComponent())
		Boss()->GetHealthComponent()->OnConfirmedDamage.AddUObject(this, &ThisClass::OnCommanderHurt);
}

void UBossGunCombatComponent::OnCommanderHurt(float Damage, const FGameplayEffectContextHandle& Context, bool bPeriodic)
{
	if (bPeriodic || !(Damage > 0.f) || !GetWorld() || !Data() || !Data()->bCommanderPatterns) return;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextArmorSound) return;
	NextArmorSound = Now + 0.17;
	const auto* Hit = Context.GetHitResult();
	const FVector Center = GetOwner()->GetActorLocation();
	MulticastArmorHit(Hit && FVector::DistSquared(Hit->ImpactPoint, Center) < FMath::Square(150.)
		? FVector(Hit->ImpactPoint) : Center);
}

void UBossGunCombatComponent::MulticastArmorHit_Implementation(FVector_NetQuantize Point)
{
	// The existing Boss.Hit cue owns particles and stagger. Never restart an aiming montage here.
	const auto* Settings = Data();
	if (!Settings || GetNetMode() == NM_DedicatedServer) return;
	if (Settings->MetalHit.Sound)
		UGameplayStatics::PlaySoundAtLocation(this, Settings->MetalHit.Sound, Point, 0.4f,
			FMath::FRandRange(0.78f, 0.93f), 0.f, Settings->SpatialAttenuation);
	if (Settings->CharacterHit.Sound)
		UGameplayStatics::PlaySoundAtLocation(this, Settings->CharacterHit.Sound, Point, 0.34f,
			FMath::FRandRange(0.86f, 0.98f), 0.f, Settings->SpatialAttenuation);
}

void UBossGunCombatComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UBossGunCombatComponent, bAttackLocked);
}

bool UBossGunCombatComponent::IsLiveTarget(AActor* Target) const
{
	return IsValid(Boss()) && Boss()->CanEngageActor(Target);
}

bool UBossGunCombatComponent::IsRuntimeValid(AActor* Target) const
{
	const AGunnerBossEnemy* OwnerBoss = Boss();
	if (!IsValid(OwnerBoss) || !OwnerBoss->HasAuthority() || !IsValid(OwnerBoss->GetHostShip())
		|| OwnerBoss->IsActorBeingDestroyed() || OwnerBoss->GetHealthComponent()->IsDead() || !IsLiveTarget(Target)) return false;
	const UAbilitySystemComponent* ASC = OwnerBoss->GetAbilitySystemComponent();
	return ASC && !ASC->HasMatchingGameplayTag(State_Dead) && !ASC->HasMatchingGameplayTag(State_Status_Stun)
		&& !ASC->HasMatchingGameplayTag(State_Control_MovementBlocked) && !ASC->HasMatchingGameplayTag(State_Status_Knockback);
}

bool UBossGunCombatComponent::GetOrigin(FVector& Out) const
{
	const UGunnerBossCombatData* Settings = Data();
	const USkeletalMeshComponent* Mesh = Boss() ? Boss()->GetMesh() : nullptr;
	if (!Settings || !Mesh || Settings->FireSocketName.IsNone() || !Mesh->DoesSocketExist(Settings->FireSocketName)) return false;
	Out = Mesh->GetSocketLocation(Settings->FireSocketName);
	return !Out.ContainsNaN();
}

FVector UBossGunCombatComponent::GetAimPoint(AActor* Target) const
{
	return Target && Data() ? Target->GetActorTransform().TransformPosition(Data()->TargetAimOffset) : FVector::ZeroVector;
}

bool UBossGunCombatComponent::Trace(const FVector& Start, const FVector& Direction, FHitResult& OutHit, FVector& OutEnd) const
{
	const UGunnerBossCombatData* Settings = Data();
	OutHit = FHitResult();
	if (!Settings || !GetWorld() || Start.ContainsNaN() || Direction.ContainsNaN() || Direction.IsNearlyZero()) return false;
	OutEnd = Start + Direction.GetSafeNormal() * Settings->AttackRange;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(BossGunShot), Settings->bTraceComplex, GetOwner());
	TArray<AActor*> Attachments;
	GetOwner()->GetAttachedActors(Attachments, true, true);
	Params.AddIgnoredActors(Attachments);
	Params.bReturnPhysicalMaterial = true;
	// Keep HostShip in this query so its rails/walls remain real cover.
	GetWorld()->LineTraceSingleByChannel(OutHit, Start, OutEnd, Settings->TraceChannel, Params);
	if (OutHit.bBlockingHit) OutEnd = OutHit.ImpactPoint;
	return true;
}

bool UBossGunCombatComponent::HasClearLineFrom(AActor* Target, const FVector& Start) const
{
	if (!IsLiveTarget(Target) || !Data()) return false;
	const FVector Delta = GetAimPoint(Target) - Start;
	if (Delta.IsNearlyZero() || Delta.SizeSquared() > FMath::Square(Data()->AttackRange)) return false;
	FHitResult Hit;
	FVector End;
	return Trace(Start, Delta, Hit, End) && (!Hit.bBlockingHit || Hit.GetActor() == Target
		|| FVector::DistSquared(Start, Hit.ImpactPoint) > Delta.SizeSquared());
}

bool UBossGunCombatComponent::HasClearLine(AActor* Target) const
{
	FVector Start;
	return GetOrigin(Start) && HasClearLineFrom(Target, Start);
}

bool UBossGunCombatComponent::InPostAttackGap() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < NextAttackTime;
}

bool UBossGunCombatComponent::CanStart(AActor* Target) const
{
	FString Error;
	return !bAttackLocked && Data() && Data()->Validate(Error) && IsRuntimeValid(Target)
		&& !Boss()->GetDeckPatterns()->NeedsReload()
		&& !InPostAttackGap() && HasClearLine(Target);
}

UBossGunCombatComponent::EAction UBossGunCombatComponent::SelectAction(uint32 Step, bool bEnabled)
{
	if (!bEnabled) return EAction::Single;
	switch (Step % 5)
	{
	case 2: return EAction::Feint;
	case 4: return EAction::Burst;
	default: return EAction::Single;
	}
}

UBossGunCombatComponent::EAction UBossGunCombatComponent::NextAction() const
{
	return SelectAction(RotationStep, Data() && Data()->bCommanderPatterns);
}

void UBossGunCombatComponent::RecordShot(bool bFirst)
{
	if (bFirst) RotationStep = (RotationStep + 1) % 5;
	Boss()->GetDeckPatterns()->CountSingleShot();
}

bool UBossGunCombatComponent::WantsVolley() const
{
	return Data() && Data()->bCommanderPatterns && (bPreferVolley || Boss()->GetDeckPatterns()->IsCommandPhase());
}

void UBossGunCombatComponent::RecordSignal(bool bPaired)
{
	bPreferVolley = !bPaired;
}

uint32 UBossGunCombatComponent::BeginAttack(AActor* Target)
{
	if (!CanStart(Target)) return 0;
	AGunnerBossEnemy* OwnerBoss = Boss();
	FActorSpawnParameters Params;
	Params.Owner = OwnerBoss;
	Params.Instigator = OwnerBoss;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AimLine = GetWorld()->SpawnActor<ABossGunAimLine>(ABossGunAimLine::StaticClass(), OwnerBoss->GetActorTransform(), Params);
	if (!AimLine) return 0;
	AimLine->Initialize(OwnerBoss, Data()->FireSocketName, Data()->Ray);
	if (++NextAttackId == 0) ++NextAttackId;
	ActiveAttackId = NextAttackId;
	bAimLocked = false;
	OwnerBoss->GunMovement->Stop();
	bAttackLocked = true;
	ApplyMovementLock();
	OwnerBoss->ForceNetUpdate();
	PlayPreparation(EGunnerPreparation::Aim);
	return ActiveAttackId;
}

void UBossGunCombatComponent::OnRep_AttackLocked() { ApplyMovementLock(); }

void UBossGunCombatComponent::ApplyMovementLock()
{
	AGunnerBossEnemy* OwnerBoss = Boss();
	UCharacterMovementComponent* Movement = OwnerBoss ? OwnerBoss->GetCharacterMovement() : nullptr;
	USkeletalMeshComponent* Mesh = OwnerBoss ? OwnerBoss->GetMesh() : nullptr;
	if (!Movement || !Mesh) return;
	UAnimInstance* Anim = Mesh->GetAnimInstance();
	if (bAttackLocked && !bLocalLockApplied)
	{
		bLocalLockApplied = true;
		SetComponentTickEnabled(OwnerBoss->HasAuthority());
		OldBaseSpeed = OwnerBoss->GetBaseMovementSpeed();
		bOldControllerYaw = OwnerBoss->bUseControllerRotationYaw;
		bOldOrientToMovement = Movement->bOrientRotationToMovement;
		bOldDesiredRotation = Movement->bUseControllerDesiredRotation;
		OldPoseTickPolicy = static_cast<uint8>(Mesh->VisibilityBasedAnimTickOption);
		OldRootMotionMode = Anim ? static_cast<uint8>(Anim->RootMotionMode.GetValue()) : 0;
		OwnerBoss->bUseControllerRotationYaw = false;
		Movement->bOrientRotationToMovement = false;
		Movement->bUseControllerDesiredRotation = false;
		if (Anim) Anim->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
		if (OwnerBoss->HasAuthority())
		{
			if (AAIController* AI = Cast<AAIController>(OwnerBoss->GetController()))
			{
				AI->StopMovement();
				AI->ClearFocus(EAIFocusPriority::Gameplay);
			}
			OwnerBoss->ConsumeMovementInputVector();
			Movement->StopMovementImmediately();
			OwnerBoss->SetBaseMovementSpeed(0.f);
			Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Mesh->RefreshBoneTransforms();
		}
	}
	else if (!bAttackLocked && bLocalLockApplied)
	{
		bLocalLockApplied = false;
		SetComponentTickEnabled(false);
		Mesh->VisibilityBasedAnimTickOption = static_cast<EVisibilityBasedAnimTickOption>(OldPoseTickPolicy);
		if (Anim) Anim->SetRootMotionMode(static_cast<ERootMotionMode::Type>(OldRootMotionMode));
		if (!OwnerBoss->GetHealthComponent()->IsDead())
		{
			OwnerBoss->bUseControllerRotationYaw = bOldControllerYaw;
			Movement->bOrientRotationToMovement = bOldOrientToMovement;
			Movement->bUseControllerDesiredRotation = bOldDesiredRotation;
			if (OwnerBoss->HasAuthority()) OwnerBoss->SetBaseMovementSpeed(OldBaseSpeed);
		}
	}
}

FVector UBossGunCombatComponent::LockedWorldDirection() const
{
	return LockedFrame.IsValid() ? LockedFrame->GetComponentTransform().TransformVectorNoScale(LocalLockedDirection).GetSafeNormal()
		: FVector::ZeroVector;
}

void UBossGunCombatComponent::UpdateLockedFacing()
{
	AGunnerBossEnemy* OwnerBoss = Boss();
	if (!OwnerBoss || !LockedFrame.IsValid()) return;
	const FQuat Facing = LockedFrame->GetComponentTransform().TransformRotation(LocalLockedFacing);
	if (!OwnerBoss->GetActorQuat().Equals(Facing)) OwnerBoss->SetActorRotation(Facing);
}

FVector UBossGunCombatComponent::StepFacing(FVector Forward, FVector Offset, FVector Up, float DeltaTime)
{
	Up = Up.GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
	const FVector Flat = FVector::VectorPlaneProject(Forward, Up).GetSafeNormal();
	const FVector Target = FVector::VectorPlaneProject(Offset, Up);
	// Facing is undefined when a target crosses the capsule. Let it leave the inner radius first.
	if (Flat.IsNearlyZero() || Target.SizeSquared() <= FMath::Square(105.) || DeltaTime <= 0.f) return Flat;
	const double Angle = FMath::Atan2(FVector::DotProduct(Up, FVector::CrossProduct(Flat, Target)),
		FVector::DotProduct(Flat, Target));
	const double Limit = FMath::DegreesToRadians(185.) * FMath::Min(DeltaTime, 0.05f)
		* FMath::SmoothStep(105., 205., Target.Size());
	return FQuat(Up, FMath::Clamp(Angle, -Limit, Limit)).RotateVector(Flat);
}

FVector UBossGunCombatComponent::ConstrainRay(FVector Forward, FVector Offset)
{
	// A player can pass inside the animated socket. Never fold the ray behind the pose.
	const FVector Axis = Forward.GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
	const double Depth = FVector::DotProduct(Offset, Axis);
	const double Span = FMath::Max(Depth, 105.);
	const FVector Side = (Offset - Depth * Axis).GetClampedToMaxSize(Span * 0.40);
	return (Axis * Span + Side).GetSafeNormal();
}

bool UBossGunCombatComponent::UpdateAim(uint32 AttackId, AActor* Target, EBossGunAimPhase Phase, float StartTime, float EndTime, float PlannedShotTime)
{
	if (!OwnsAttack(AttackId) || !IsRuntimeValid(Target) || !AimLine) return false;
	if (bAimLocked) UpdateLockedFacing();
	FVector Start;
	if (!GetOrigin(Start)) return false;
	if (!bAimLocked)
	{
		LockedFrame.Reset();
		TrackingTarget = Target;
	}
	const FVector Direction = bAimLocked ? LockedWorldDirection()
		: ConstrainRay(Boss()->GetActorForwardVector(), GetAimPoint(Target) - Start);
	if (Direction.IsNearlyZero()) return false;
	FHitResult Hit;
	FVector End;
	if (!Trace(Start, Direction, Hit, End)) return false;
	if (bAimLocked)
	{
		// Keep the warning on the committed ray even if the actor it was pointing at dodges away.
		AimLine->SetLockedAim(LockedFrame.Get(), LocalLockedDirection, FVector::Distance(Start, End),
			StartTime, EndTime, PlannedShotTime);
	}
	else
	{
		USceneComponent* Anchor = Hit.GetComponent()
			? static_cast<USceneComponent*>(Hit.GetComponent()) : Boss()->GetHostShip()->GetDeckMeshComplex();
		AimLine->SetAim(Phase, End, StartTime, EndTime, Anchor, Hit.bBlockingHit ? Hit.BoneName : NAME_None, PlannedShotTime);
	}
	return true;
}

bool UBossGunCombatComponent::LockAim(uint32 AttackId, AActor* Target)
{
	FVector Start;
	if (!OwnsAttack(AttackId) || !IsRuntimeValid(Target) || !GetOrigin(Start)) return false;
	const FVector Direction = ConstrainRay(Boss()->GetActorForwardVector(), GetAimPoint(Target) - Start);
	if (Direction.IsNearlyZero()) return false;
	LockedFrame = Boss()->GetHostShip()->GetDeckMeshComplex();
	if (!LockedFrame.IsValid()) return false;
	const FTransform& Frame = LockedFrame->GetComponentTransform();
	TrackingTarget.Reset();
	LocalLockedDirection = Frame.InverseTransformVectorNoScale(Direction);
	LocalLockedFacing = Frame.InverseTransformRotation(Boss()->GetActorQuat());
	bAimLocked = true;
	return true;
}

bool UBossGunCombatComponent::BuildShot(uint32 AttackId, FHitResult& OutHit, FVector& OutStart, FVector& OutEnd)
{
	if (!OwnsAttack(AttackId) || !bAimLocked || !LockedFrame.IsValid()) return false;
	UpdateLockedFacing();
	return GetOrigin(OutStart) && Trace(OutStart, LockedWorldDirection(), OutHit, OutEnd);
}

void UBossGunCombatComponent::ResolvePreparedShot(uint32 AttackId, const FVector& Start, const FVector& End, const FHitResult& Hit)
{
	if (!GetOwner()->HasAuthority() || !OwnsAttack(AttackId)) return;
	// A single authoritative trace resolves cover. Never replay damage from cosmetic effects.
	if (Hit.bBlockingHit && IsLiveTarget(Hit.GetActor()))
	{
		if (auto* Resolver = GetOwner()->FindComponentByClass<UCombatHitResolverComponent>())
			Resolver->ResolveHit(UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Hit.GetActor()), Hit, true, false, false);
	}
	if (OwnsAttack(AttackId)) ShowShot(AttackId, Start, End, Hit);
}

EGunnerImpact UBossGunCombatComponent::ClassifyImpact(const FHitResult& Hit) const
{
	if (!Hit.bBlockingHit) return EGunnerImpact::Miss;
	if (Cast<ACharacter>(Hit.GetActor())) return EGunnerImpact::Character;
	switch (UPhysicalMaterial::DetermineSurfaceType(Hit.PhysMaterial.Get()))
	{
	case SurfaceType4: return EGunnerImpact::Water;
	case SurfaceType5: return EGunnerImpact::Wood;
	case SurfaceType7: return EGunnerImpact::Metal;
	default: return Cast<AEnemyShip>(Hit.GetActor()) ? EGunnerImpact::Wood : EGunnerImpact::Other;
	}
}

void UBossGunCombatComponent::ShowShot(uint32 AttackId, const FVector& Start, const FVector& End, const FHitResult& Hit)
{
	if (!GetOwner()->HasAuthority() || !OwnsAttack(AttackId)) return;
	USceneComponent* Anchor = Hit.GetComponent() ? static_cast<USceneComponent*>(Hit.GetComponent()) : Boss()->GetHostShip()->GetDeckMeshComplex();
	if (AimLine) AimLine->ShowShot(Start, End, Anchor, Hit.bBlockingHit ? Hit.BoneName : NAME_None);
	MulticastShotFeedback(Start, End, Hit.ImpactNormal.GetSafeNormal(), ClassifyImpact(Hit));
}

void UBossGunCombatComponent::PlayPreparation(EGunnerPreparation Cue)
{
	const auto* Settings = Data();
	if (!GetOwner()->HasAuthority() || !Settings) return;
	if (Cue == EGunnerPreparation::Command ? Settings->CommandSound != nullptr : Settings->AimSound != nullptr)
		MulticastPreparation(Cue);
}

void UBossGunCombatComponent::MulticastPreparation_Implementation(EGunnerPreparation Cue)
{
	const auto* Settings = Data();
	if (!Settings || GetNetMode() == NM_DedicatedServer) return;
	const bool bCommand = Cue == EGunnerPreparation::Command;
	const bool bRest = Cue == EGunnerPreparation::Rest;
	USoundBase* Sound = bCommand ? Settings->CommandSound.Get() : Settings->AimSound.Get();
	const float Pitch = bRest ? 0.72f : 1.f;
	const float Gain = bCommand ? 0.72f : (bRest ? 0.26f : 0.36f);
	if (Sound) UGameplayStatics::PlaySoundAtLocation(this, Sound, GetOwner()->GetActorLocation(),
		Gain, Pitch * FMath::FRandRange(0.96f, 1.04f), 0.f, Settings->SpatialAttenuation);
}

void UBossGunCombatComponent::MulticastShotFeedback_Implementation(FVector_NetQuantize Start, FVector_NetQuantize End,
	FVector_NetQuantizeNormal Normal, EGunnerImpact Kind)
{
	const auto* Settings = Data();
	if (!Settings || GetNetMode() == NM_DedicatedServer) return;
	// Render at the local animated socket on moving ships. Damage always uses the server ray.
	FVector Origin = Start;
	FVector Socket;
	if (GetOrigin(Socket) && FVector::DistSquared(Socket, Origin) < FMath::Square(120.)) Origin = Socket;
	const FRotator Rotation = (FVector(End) - FVector(Start)).Rotation();
	const float Fade = ABossGunAimLine::CameraScale(this, Origin);
	const auto Play = [&](USoundBase* Sound, FVector At, float Gain, float Pitch)
	{
		if (Sound) UGameplayStatics::PlaySoundAtLocation(this, Sound, At, Gain,
			Pitch * FMath::FRandRange(0.96f, 1.04f), 0.f, Settings->SpatialAttenuation);
	};
	Play(Settings->ShotSound, Origin, 0.82f, 1.f);
	if (Settings->MuzzleFlash)
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Settings->MuzzleFlash, Origin, Rotation,
			FVector(Settings->MuzzleFlashScale * Fade));
	if (Settings->Smoke && Fade > 0.45f)
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Settings->Smoke, Origin, Rotation, FVector(0.42f * Fade));
	if (const auto* Impact = Settings->ImpactFor(Kind))
	{
		Play(Impact->Sound, End, 0.62f, 1.08f);
		if (Impact->Effect && FMath::IsFinite(Impact->Scale) && Impact->Scale > 0.f)
			UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, Impact->Effect, End, Normal.Rotation(),
				FVector(FMath::Min(Impact->Scale, 2.f)));
	}
}

void UBossGunCombatComponent::SetHiddenPhase(uint32 AttackId, EBossGunAimPhase Phase, float StartTime, float EndTime)
{
	if (!OwnsAttack(AttackId)) return;
	bAimLocked = false;
	if (AimLine) AimLine->SetAim(Phase, FVector::ZeroVector, StartTime, EndTime);
}

void UBossGunCombatComponent::FinishAttack(uint32 AttackId, float PostAttackGap, bool bCancelled)
{
	if (!GetOwner()->HasAuthority() || !OwnsAttack(AttackId)) return;
	NextAttackTime = GetWorld()->GetTimeSeconds() + FMath::Max(0.f, PostAttackGap);
	TrackingTarget.Reset();
	ActiveAttackId = 0;
	bAimLocked = false;
	LockedFrame.Reset();
	if (AimLine)
	{
		AimLine->FinishPresentation(bCancelled);
	}
	AimLine = nullptr;
	bAttackLocked = false;
	ApplyMovementLock();
	GetOwner()->ForceNetUpdate();
}

void UBossGunCombatComponent::ResetCombat()
{
	if (GetOwner()->HasAuthority())
	{
		FinishAttack(ActiveAttackId, 0.f);
		NextAttackTime = 0.;
		RotationStep = 0;
		NextArmorSound = 0.;
		bPreferVolley = true;
	}
	else { bAttackLocked = false; ApplyMovementLock(); }
}

void UBossGunCombatComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Boss() && Boss()->GetHealthComponent()) Boss()->GetHealthComponent()->OnConfirmedDamage.RemoveAll(this);
	ResetCombat();
	Super::EndPlay(EndPlayReason);
}

void UBossGunCombatComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AGunnerBossEnemy* OwnerBoss = Boss();
	if (!OwnerBoss || !OwnerBoss->HasAuthority() || !bAttackLocked) return;
	if (LockedFrame.IsValid()) UpdateLockedFacing();
	else if (AActor* Target = TrackingTarget.Get(); IsValid(Target) && IsValid(OwnerBoss->GetHostShip()))
	{
		const auto* Deck = OwnerBoss->GetHostShip()->GetDeckMeshComplex();
		const FVector Up = Deck ? Deck->GetUpVector() : FVector::UpVector;
		const FVector Facing = StepFacing(OwnerBoss->GetActorForwardVector(),
			GetAimPoint(Target) - OwnerBoss->GetActorLocation(), Up, DeltaTime);
		if (!Facing.IsNearlyZero()) OwnerBoss->SetActorRotation(FRotationMatrix::MakeFromXZ(Facing, Up).ToQuat());
	}
	// Also protects atomic attacks from a different BT subtree issuing walking commands.
	OwnerBoss->ConsumeMovementInputVector();
	OwnerBoss->SetBaseMovementSpeed(0.f);
	if (OwnerBoss->GetCharacterMovement()->IsMovingOnGround()) OwnerBoss->GetCharacterMovement()->StopMovementImmediately();
}
