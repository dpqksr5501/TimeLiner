#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DeckAI/DeckWalkTypes.h"
#include "Engine/NetSerialization.h"
#include "BossDeckPatternComponent.generated.h"

class ABaseEnemy;
class ADeckEnemy;
class AEnemyShip;
class AShipBossEnemy;
class UAnimMontage;
class UDeckWalkAreaComponent;
class ULineBatchComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPoseableMeshComponent;
class USoundAttenuation;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EBossDeckPattern : uint8
{
	None, RogueFeint, RogueArrival, RogueWake, SamuraiGuard, SamuraiCounter, SamuraiRing,
	GunnerReload, GunnerSignal, Recovery
};

USTRUCT(BlueprintType)
struct ENEMY_API FBossDeckPatternCue
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Boss|Deck Patterns") EBossDeckPattern Pattern = EBossDeckPattern::None;
	UPROPERTY(BlueprintReadOnly, Category = "Boss|Deck Patterns") FVector LocalOrigin = FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly, Category = "Boss|Deck Patterns") FVector LocalDirection = FVector::ForwardVector;
	UPROPERTY(BlueprintReadOnly, Category = "Boss|Deck Patterns") float InnerRadius = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Boss|Deck Patterns") float OuterRadius = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Boss|Deck Patterns") float StartTime = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Boss|Deck Patterns") float EndTime = 0.f;
	UPROPERTY(BlueprintReadOnly, Category = "Boss|Deck Patterns") TObjectPtr<ADeckEnemy> SignalSource = nullptr;
	UPROPERTY() uint32 SignalGeneration = 0;

	bool Contains(const FVector& LocalPosition) const;
	bool IsCurrentSignaller(const ADeckEnemy* Crew) const;
};

/** Editable per encounter. Every pattern is opt-in, including those specific to the gunner. */
USTRUCT(BlueprintType)
struct ENEMY_API FBossDeckPatternSettings
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category = "Rogue") bool bRogueFeint = false;
	UPROPERTY(EditAnywhere, Category = "Rogue") bool bRogueWake = false;
	UPROPERTY(EditAnywhere, Category = "Rogue", meta = (EditCondition = "bRogueFeint"))
	TObjectPtr<USoundBase> RogueArrivalSound;
	UPROPERTY(EditAnywhere, Category = "Rogue", meta = (EditCondition = "bRogueFeint"))
	TObjectPtr<UMaterialInterface> RogueAfterimageMaterial;
	UPROPERTY(EditAnywhere, Category = "Rogue", meta = (EditCondition = "bRogueWake"))
	TObjectPtr<USoundBase> RogueWakeSound;
	UPROPERTY(EditAnywhere, Category = "Samurai")
	TObjectPtr<UMaterialInterface> SamuraiTrailMaterial;
	UPROPERTY(EditAnywhere, Category = "Samurai") bool bSamuraiGuard = false;
	UPROPERTY(EditAnywhere, Category = "Samurai") bool bSamuraiRing = false;
	UPROPERTY(EditAnywhere, Category = "Samurai", meta = (EditCondition = "bSamuraiGuard"))
	TObjectPtr<UAnimMontage> GuardMontage;
	UPROPERTY(EditAnywhere, Category = "Samurai", meta = (EditCondition = "bSamuraiRing"))
	TObjectPtr<UAnimMontage> RingMontage;
	UPROPERTY(EditAnywhere, Category = "Samurai", meta = (EditCondition = "bSamuraiGuard"))
	TObjectPtr<USoundBase> CounterSound;
	UPROPERTY(EditAnywhere, Category = "Samurai", meta = (EditCondition = "bSamuraiRing"))
	TObjectPtr<USoundBase> RingSound;
	UPROPERTY(EditAnywhere, Category = "Gunner", meta = (ClampMin = "0", ClampMax = "12"))
	int32 ShotsBeforeReload = 0;
	/** A zero threshold keeps the opening cadence throughout the encounter. */
	UPROPERTY(EditAnywhere, Category = "Gunner", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float CommandPhaseHealth = 0.5f;
	UPROPERTY(EditAnywhere, Category = "Gunner", meta = (ClampMin = "1.0", Units = "s"))
	float SignalInterval = 14.f;
	UPROPERTY(EditAnywhere, Category = "Gunner", meta = (ClampMin = "1.0", Units = "s"))
	float CommandSignalInterval = 9.f;
	bool IsCommandPhase(float Health, float Maximum) const;
	int32 ReloadInterval(bool bCommand) const;
	UPROPERTY(EditAnywhere, Category = "Gunner", meta = (EditCondition = "ShotsBeforeReload > 0"))
	TObjectPtr<UAnimMontage> ReloadMontage;
	UPROPERTY(EditAnywhere, Category = "Gunner") bool bGunnerSignal = false;
	UPROPERTY(EditAnywhere, Category = "Gunner", meta = (EditCondition = "bGunnerSignal"))
	TObjectPtr<USoundBase> SignalReleaseSound;
	UPROPERTY(EditAnywhere, Category = "Gunner", meta = (EditCondition = "bGunnerSignal"))
	TObjectPtr<UAnimMontage> SignalDrawMontage;
	UPROPERTY(EditAnywhere, Category = "Gunner", meta = (EditCondition = "bGunnerSignal"))
	TObjectPtr<UAnimMontage> SignalFireMontage;
	UPROPERTY(EditAnywhere, Category = "Presentation")
	TObjectPtr<UStaticMesh> WarningPlane;
	UPROPERTY(EditAnywhere, Category = "Presentation")
	TObjectPtr<UMaterialInterface> SummonMaterial;
	UPROPERTY(EditAnywhere, Category = "Presentation")
	TObjectPtr<UMaterialInterface> WarningMaterial;
	UPROPERTY(EditAnywhere, Category = "Audio")
	TObjectPtr<USoundAttenuation> PatternAttenuation;
};

/** Server owns admission, durations and hit geometry. The replicated cue drives rendering only. */
UCLASS()
class ENEMY_API UBossDeckPatternComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBossDeckPatternComponent();
	const FBossDeckPatternSettings& GetSettings() const;
	bool ResolveFloor(const ACharacter& Character, FDeckWalkLocation& Out, FName Surface = NAME_None) const;
	UDeckWalkAreaComponent* Area() const;

	EBossDeckPattern ChooseSamurai(FDeckWalkLocation& OutFloor) const;
	void ConsumeSamurai(EBossDeckPattern Pattern);
	EBossDeckPattern ChooseRogue(const FDeckWalkLocation& Departure, const FDeckWalkLocation& Destination,
		AActor* Target, FBossDeckPatternCue& OutCue) const;
	void ConsumeRogue(EBossDeckPattern Pattern);
	bool BuildSignal(ADeckEnemy*& OutSource, FDeckWalkLocation& OutFloor, FBossDeckPatternCue& OutCue) const;
	void ConsumeSignal();
	void CountSingleShot();
	bool NeedsReload() const;
	bool IsCommandPhase() const;
	void FinishReload();
	void ResetGunnerCycle();
	bool TakeRepositionRequest();

	void Show(const FBossDeckPatternCue& InCue, float Duration);
	void Clear();
	void ApplyPatternHit(ABaseEnemy& Source, const FDeckWalkLocation& Floor,
		const FBossDeckPatternCue& InCue, float Coefficient);
	bool HasEscape(const ABaseEnemy& Source, const FDeckWalkLocation& Floor,
		const FBossDeckPatternCue& InCue, float WarningSeconds, const FBossDeckPatternCue* SecondLane = nullptr) const;
	UFUNCTION(BlueprintPure, Category = "Boss|Deck Patterns")
	FBossDeckPatternCue GetCue() const { return Cue; }
	static FBossDeckPatternCue MakeSamuraiCue(EBossDeckPattern Pattern, const FDeckWalkLocation& Floor);
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSwordTrail(AEnemyShip* Ship, float StartTime, float Duration);
	void UpdateSwordDraw(UMaterialInterface* Material, USoundBase* Sound, float LengthCm, float Flash, bool bCut);
	void EndSwordDraw();
	void NotifySummon(const ADeckEnemy& Crew);
	float ServerTime() const;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

private:
	UFUNCTION() void OnRep_Cue();
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSummon(AEnemyShip* Ship, FVector_NetQuantize LocalFloor, float AtTime);
	/** Executed by the authoritative hit window, after the final obstacle/target query. */
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastRelease(AEnemyShip* Ship, const FBossDeckPatternCue& Shape, FVector_NetQuantize LocalEnd, float AtTime);
	void DrawCue(const FBossDeckPatternCue& Shape, float Progress, bool bRelease);
	bool DrawWarning(const FBossDeckPatternCue& Shape, float Progress, bool bRelease);
	void HideWarning();
	void UpdateSignalPose(float Now);
	void StopSignalPose();
	void UpdateAfterimage(float Progress);
	void ClearAfterimage();
	void TickSwordTrail();
	void ClearSwordTrail();
	TWeakObjectPtr<UStaticMeshComponent> DrawWeapon;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> OriginalBlade;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> DrawingBlade;
	int32 BladeSlot = INDEX_NONE;
	bool bDrawSoundPlayed = false;
	FTimerHandle TrailTimer;
	TWeakObjectPtr<AEnemyShip> TrailShip;
	FVector LastTrailPoint = FVector::ZeroVector;
	float TrailCutoff = 0.f;
	TArray<float> TrailTimes;
	UPROPERTY(Transient) TArray<TObjectPtr<UPoseableMeshComponent>> TrailPoses;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> TrailMaterials;
	AShipBossEnemy* Boss() const;

	UPROPERTY(ReplicatedUsing = OnRep_Cue) FBossDeckPatternCue Cue;
	UPROPERTY(Transient) TObjectPtr<ULineBatchComponent> Lines;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Warning;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> WarningMaterial;
	TWeakObjectPtr<ADeckEnemy> PosingCrew;
	TWeakObjectPtr<UAnimMontage> SignalPose;
	float SignalCueTime = -1.f;
	UPROPERTY(Transient) TObjectPtr<UPoseableMeshComponent> Afterimage;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> AfterimageMaterial;
	TWeakObjectPtr<AEnemyShip> ReleaseShip;
	FBossDeckPatternCue Release;
	FVector ReleaseEnd = FVector::ZeroVector;
	FVector ReleaseStart = FVector::ZeroVector;
	FVector AfterimageOrigin = FVector::ZeroVector;
	float AfterimageCueTime = -1.f;
	EBossDeckPattern LastRogue = EBossDeckPattern::RogueWake;
	EBossDeckPattern LastSamurai = EBossDeckPattern::SamuraiRing;
	float NextSamurai = 0.f;
	float NextSignal = 0.f;
	int32 SingleShots = 0;
	float RepositionUntil = 0.f;
	float LastArrivalSound = -1.f;
};
