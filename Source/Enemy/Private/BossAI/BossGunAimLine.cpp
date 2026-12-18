#include "BossAI/BossGunAimLine.h"
#include "BossAI/GunnerBossEnemy.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/BaseHealthComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

ABossGunAimLine::ABossGunAimLine()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	ShotCylinder = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShotCylinder"));
	SetRootComponent(ShotCylinder);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	ShotCylinder->SetStaticMesh(Cylinder.Object);
	ShotCylinder->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ShotCylinder->SetGenerateOverlapEvents(false);
	ShotCylinder->SetCanEverAffectNavigation(false);
	ShotCylinder->SetCastShadow(false);

	Pulse = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShotPulse"));
	Pulse->SetupAttachment(ShotCylinder);
	Pulse->SetAbsolute(true, true, true);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Pulse->SetStaticMesh(Sphere.Object);
	Pulse->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pulse->SetGenerateOverlapEvents(false);
	Pulse->SetCanEverAffectNavigation(false);
	Pulse->SetCastShadow(false);
	Pulse->SetVisibility(false);

	Glint = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ShotGlint"));
	Glint->SetupAttachment(ShotCylinder);
	Glint->SetAbsolute(true, true, true);
	Glint->SetStaticMesh(Sphere.Object);
	Glint->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Glint->SetGenerateOverlapEvents(false);
	Glint->SetCanEverAffectNavigation(false);
	Glint->SetCastShadow(false);
	Glint->SetVisibility(false);
	ShotCylinder->SetVisibility(false);
}

void ABossGunAimLine::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) SetActorTickEnabled(false);
}

void ABossGunAimLine::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ABossGunAimLine, VisualState);
}

float ABossGunAimLine::ServerTime() const
{
	const AGameStateBase* State = GetWorld()->GetGameState();
	return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void ABossGunAimLine::Initialize(AGunnerBossEnemy* Boss, FName Socket, const FGunnerBossRaySettings& Ray)
{
	if (!HasAuthority()) return;
	VisualState.Boss = Boss;
	VisualState.Socket = Socket;
	VisualState.Ray = Ray;
	ForceNetUpdate();
	OnRep_VisualState();
}

void ABossGunAimLine::SetEndpoint(const FVector& End, USceneComponent* Anchor, FName Bone)
{
	VisualState.bDeckLocalEnd = false;
	VisualState.End = End;
	VisualState.EndAnchor = Anchor;
	VisualState.EndBone = Bone;
	VisualState.bHasEndAnchor = IsValid(Anchor);
	VisualState.LocalEnd = IsValid(Anchor)
		? (Bone.IsNone() ? Anchor->GetComponentTransform() : Anchor->GetSocketTransform(Bone)).InverseTransformPosition(End) : End;
}

void ABossGunAimLine::SetLockedAim(USceneComponent* Deck, const FVector& LocalDirection, float TraceLength,
	float StartTime, float EndTime, float PlannedShotTime)
{
	if (!HasAuthority() || !IsValid(Deck)) return;
	VisualState.Phase = EBossGunAimPhase::Locked;
	VisualState.PhaseStartTime = StartTime;
	VisualState.PhaseEndTime = EndTime;
	VisualState.PlannedShotTime = PlannedShotTime;
	VisualState.EndAnchor = Deck;
	VisualState.EndBone = NAME_None;
	VisualState.bHasEndAnchor = true;
	VisualState.bDeckLocalEnd = true;
	VisualState.LockedLocalDirection = LocalDirection;
	VisualState.LockedTraceLength = TraceLength;
	VisualState.bActive = true;
	ForceNetUpdate();
	OnRep_VisualState();
}

void ABossGunAimLine::SetAim(EBossGunAimPhase Phase, const FVector& End, float StartTime, float EndTime,
	USceneComponent* EndAnchor, FName EndBone, float PlannedShotTime)
{
	if (!HasAuthority()) return;
	VisualState.Phase = Phase;
	VisualState.PhaseStartTime = StartTime;
	VisualState.PhaseEndTime = EndTime;
	if (Phase == EBossGunAimPhase::Tracking || Phase == EBossGunAimPhase::Locked || Phase == EBossGunAimPhase::Feint)
	{
		// Do not swing the previous streak onto a new target between rounds.
		if (!VisualState.ShotSerial || Phase != EBossGunAimPhase::Tracking
			|| ServerTime() >= PlannedShotTime - VisualState.Ray.PreShotShowTime)
			SetEndpoint(End, EndAnchor, EndBone);
		VisualState.bActive = true;
		VisualState.PlannedShotTime = PlannedShotTime >= 0.f ? PlannedShotTime : EndTime;
	}
	// After firing, keep the live connection until this attack finishes.
	ForceNetUpdate();
	OnRep_VisualState();
}

void ABossGunAimLine::ShowShot(const FVector& Start, const FVector& End, USceneComponent* EndAnchor, FName EndBone)
{
	if (!HasAuthority()) return;
	++VisualState.ShotSerial;
	VisualState.ShotTime = ServerTime();
	VisualState.PlannedShotTime = -1.f;
	// A short segment attached to a reacting bone can flip across the muzzle.
	// Keep the committed deck direction and actual contact distance for its brief afterglow.
	const double Distance = FVector::Distance(Start, End);
	if (VisualState.bDeckLocalEnd && IsValid(VisualState.EndAnchor) && Distance < 150.)
		VisualState.LockedTraceLength = float(Distance);
	else
		SetEndpoint(End, EndAnchor, EndBone);
	VisualState.bActive = true;
	ForceNetUpdate();
	OnRep_VisualState();
}

void ABossGunAimLine::FinishPresentation(bool /*bCancelled*/)
{
	if (!HasAuthority()) return;
	VisualState.bAttackFinished = true;
	VisualState.bActive = false;
	ShotCylinder->SetVisibility(false, true);
	ForceNetUpdate();
	Destroy();
}

void ABossGunAimLine::OnRep_VisualState()
{
	if (GetNetMode() == NM_DedicatedServer) return;
	if (AppliedMaterial.Get() != VisualState.Ray.ShotMaterial || !ShotMaterialInstance)
	{
		AppliedMaterial = VisualState.Ray.ShotMaterial;
		GlintMaterial = VisualState.Ray.ShotMaterial
			? UMaterialInstanceDynamic::Create(VisualState.Ray.ShotMaterial, this) : nullptr;
		if (GlintMaterial)
		{
			Glint->SetMaterial(0, GlintMaterial);
			GlintMaterial->SetVectorParameterValue(TEXT("ShotColor"), FLinearColor(1.f, 0.27f, 0.035f));
			GlintMaterial->SetScalarParameterValue(TEXT("Brightness"), VisualState.Ray.ShotBrightness * 2.f);
		}
		PulseMaterial = VisualState.Ray.ShotMaterial
			? UMaterialInstanceDynamic::Create(VisualState.Ray.ShotMaterial, this) : nullptr;
		if (PulseMaterial)
		{
			Pulse->SetMaterial(0, PulseMaterial);
			PulseMaterial->SetScalarParameterValue(TEXT("Brightness"), VisualState.Ray.ShotBrightness * 1.6f);
			PulseMaterial->SetScalarParameterValue(TEXT("Fade"), 1.f);
		}
		ShotMaterialInstance = VisualState.Ray.ShotMaterial
			? UMaterialInstanceDynamic::Create(VisualState.Ray.ShotMaterial, this) : nullptr;
	}
	if (ShotMaterialInstance)
	{
		ShotCylinder->SetMaterial(0, ShotMaterialInstance);
		ShotMaterialInstance->SetScalarParameterValue(TEXT("Brightness"), VisualState.Ray.ShotBrightness);
	}
	RefreshShotPresentation();
}

bool ABossGunAimLine::ResolveEndpoints(FVector& OutStart, FVector& OutEnd) const
{
	const auto* Boss = VisualState.Boss.Get();
	const auto* Mesh = IsValid(Boss) ? Boss->GetMesh() : nullptr;
	if (!Mesh || Boss->IsActorBeingDestroyed() || (Boss->GetHealthComponent() && Boss->GetHealthComponent()->IsDead())
		|| !Mesh->DoesSocketExist(VisualState.Socket)) return false;
	OutStart = Mesh->GetSocketLocation(VisualState.Socket);
	if (VisualState.bDeckLocalEnd)
	{
		if (!IsValid(VisualState.EndAnchor)) return false;
		const FVector Direction = VisualState.EndAnchor->GetComponentTransform()
			.TransformVectorNoScale(VisualState.LockedLocalDirection).GetSafeNormal();
		OutEnd = OutStart + Direction * VisualState.LockedTraceLength;
	}
	else if (VisualState.bHasEndAnchor)
	{
		if (!IsValid(VisualState.EndAnchor)) return false;
		const auto* Anchor = VisualState.EndAnchor.Get();
		OutEnd = (VisualState.EndBone.IsNone() ? Anchor->GetComponentTransform() : Anchor->GetSocketTransform(VisualState.EndBone))
			.TransformPosition(VisualState.LocalEnd);
	}
	else OutEnd = VisualState.End;
	return !OutStart.ContainsNaN() && !OutEnd.ContainsNaN();
}

bool ABossGunAimLine::IsVisibleAt(float ServerSeconds) const
{
	if (!VisualState.bActive || VisualState.bAttackFinished) return false;
	if (VisualState.Phase == EBossGunAimPhase::Feint)
		return ServerSeconds >= VisualState.PhaseStartTime && ServerSeconds < VisualState.PhaseEndTime;
	const bool bBeforeShot = VisualState.PlannedShotTime >= 0.f
		&& (VisualState.Phase == EBossGunAimPhase::Tracking || VisualState.Phase == EBossGunAimPhase::Locked)
		&& ServerSeconds >= VisualState.PlannedShotTime - VisualState.Ray.PreShotShowTime
		&& ServerSeconds <= VisualState.PlannedShotTime;
	const bool bAfterShot = VisualState.ShotSerial != 0 && ServerSeconds >= VisualState.ShotTime;
	return bBeforeShot || bAfterShot;
}

float ABossGunAimLine::CameraScale(const UObject* Context, const FVector& Origin)
{
	const auto* Camera = UGameplayStatics::GetPlayerCameraManager(Context, 0);
	return Camera ? FMath::GetMappedRangeValueClamped(FVector2D(55, 225), FVector2D(0.38, 1.),
		FVector::Distance(Camera->GetCameraLocation(), Origin)) : 1.f;
}

void ABossGunAimLine::RefreshShotPresentation()
{
	FVector Start, End;
	const bool bHaveEndpoints = ResolveEndpoints(Start, End);
	const FVector Delta = bHaveEndpoints ? End - Start : FVector::ZeroVector;
	const float Now = ServerTime();
	const bool bVisible = IsVisibleAt(Now) && bHaveEndpoints && !Delta.IsNearlyZero() && ShotMaterialInstance;
	ShotCylinder->SetVisibility(bVisible);
	if (!bVisible) { Pulse->SetVisibility(false); Glint->SetVisibility(false); return; }
	// Engine cylinder: radius 50 cm, length 100 cm, longitudinal axis +Z.
	SetActorLocationAndRotation((Start + End) * 0.5f,
		FRotationMatrix::MakeFromZ(Delta).Rotator());
	SetActorScale3D(FVector(VisualState.Ray.ShotRadius / 50.f, VisualState.Ray.ShotRadius / 50.f, Delta.Size() / 100.f));
	const auto& Ray = VisualState.Ray;
	// A later preparation in the same burst reuses this actor and its shot serial.
	const bool bNextWarning = VisualState.PlannedShotTime >= 0.f
		&& Now >= VisualState.PlannedShotTime - Ray.PreShotShowTime
		&& (VisualState.Phase == EBossGunAimPhase::Tracking || VisualState.Phase == EBossGunAimPhase::Locked);
	const bool bFired = !bNextWarning && VisualState.ShotSerial != 0 && Now >= VisualState.ShotTime;
	const float Age = Now - VisualState.ShotTime;
	const bool bFeint = VisualState.Phase == EBossGunAimPhase::Feint;
	const float Strength = bFeint ? FMath::SmoothStep(0.f, 0.16f, VisualState.PhaseEndTime - Now) : 1.f;
	const FLinearColor Tint = VisualState.Phase == EBossGunAimPhase::Locked ? Ray.LockedColor : Ray.Color;
	ShotMaterialInstance->SetVectorParameterValue(TEXT("ShotColor"), bFired ? Ray.ShotColor : Tint);
	ShotMaterialInstance->SetScalarParameterValue(TEXT("Fade"),
		bFired ? 1.f - FMath::SmoothStep(0.025f, 0.17f, Age) : 0.64f * Strength);

	// Keep the warm core readable in daylight, even while Niagara is warming up.
	const auto* Profile = VisualState.Boss->CombatData.Get();
	const bool bGlint = bFired && Age < 0.087f && GlintMaterial && Profile && Profile->bCommanderPatterns;
	Glint->SetVisibility(bGlint);
	if (bGlint)
	{
		const float Ease = 1.f - FMath::SmoothStep(0.012f, 0.087f, Age);
		const float Near = CameraScale(this, Start);
		const double Size = FMath::Min(double(Profile->MuzzleFlashScale * Near * Ease), Delta.Size() / 30.);
		Glint->SetWorldLocationAndRotation(Start + Delta.GetSafeNormal() * (Size * 12.), GetActorRotation());
		Glint->SetWorldScale3D(FVector(0.14, 0.14, 0.32) * Size);
		GlintMaterial->SetScalarParameterValue(TEXT("Fade"), Ease);
	}

	// Travel is visual only. Keep both ends on the same instantaneous trace.
	const float Travel = FMath::Clamp(Age / 0.075f, 0.f, 1.f);
	const bool bPulse = PulseMaterial && (!bFired || Travel < 1.f);
	Pulse->SetVisibility(bPulse);
	if (!bPulse) return;
	const double Length = bFired ? FMath::Min(100., Delta.Size() * 0.32) : 3.6;
	const double Distance = bFired ? Length * 0.5 + Travel * (Delta.Size() - Length) : Delta.Size();
	Pulse->SetWorldLocationAndRotation(Start + Delta.GetSafeNormal() * Distance, GetActorRotation());
	// Keep a compact tip legible in the deck camera. The dot is cosmetic, never a hit radius.
	const float Urgency = 1.f - FMath::Clamp((VisualState.PlannedShotTime - Now) / 0.5f, 0.f, 1.f);
	Pulse->SetWorldScale3D(bFired ? FVector(0.036, 0.036, Length / 100.) : FVector(0.052 + 0.018 * Urgency));
	PulseMaterial->SetScalarParameterValue(TEXT("Fade"), Strength);
	PulseMaterial->SetVectorParameterValue(TEXT("ShotColor"), bFired ? FLinearColor(1.f, 0.77f, 0.35f) : Tint);
}

void ABossGunAimLine::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ShotCylinder->SetVisibility(false, true);
	Super::EndPlay(EndPlayReason);
}

void ABossGunAimLine::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (GetNetMode() != NM_DedicatedServer) RefreshShotPresentation();
}
