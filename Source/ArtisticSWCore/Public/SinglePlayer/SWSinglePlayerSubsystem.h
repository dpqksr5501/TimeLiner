#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Subsystems/WorldSubsystem.h"
#include "SWSinglePlayerSubsystem.generated.h"

UCLASS(Config=Game, DefaultConfig, meta=(DisplayName="TimeLiner Single Player"))
class ARTISTICSWCORE_API USWSinglePlayerSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Gameplay map opened from ConnectionLobby and included by SWPackagingAssetManager. */
	UPROPERTY(Config, EditAnywhere, Category="Single Player")
	TSoftObjectPtr<UWorld> SinglePlayerLevel;

	/** For delayed waves outside WaveGameMode. Call FinishSinglePlayerSpawning after the last spawn. */
	UPROPERTY(Config, EditAnywhere, Category="Single Player")
	bool bWaitForFinalSpawn = false;
};

enum class ESWSinglePlayerState : uint8
{
	Inactive, Playing, Paused, Cleared, Defeated, Travelling, Quitting
};

/** Lives only for this world. Absolute travel drops the opt-in URL flag on unrelated maps. */
UCLASS()
class ARTISTICSWCORE_API USWSinglePlayerSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static USWSinglePlayerSubsystem* GetActive(UWorld* World);
	static bool IsSinglePlayerRequest(ENetMode Mode, const FString& Options);
	bool OpenConfiguredLevel();
	void BeginRun();
	bool ShowMenu(ESWSinglePlayerState Menu);
	bool Resume();
	void Quit(APlayerController* Player);
	ESWSinglePlayerState GetState() const { return State; }

	DECLARE_MULTICAST_DELEGATE(FOnClearRequested);
	FOnClearRequested OnClearRequested;

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

private:
	ESWSinglePlayerState State = ESWSinglePlayerState::Inactive;
};
