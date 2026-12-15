#include "SinglePlayer/SWSinglePlayerSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/PackageName.h"
#include "TimerManager.h"

namespace
{
	constexpr TCHAR SingleOption[] = TEXT("SWSinglePlayer");
	constexpr TCHAR ConnectionLobby[] = TEXT("/Game/Level/ConnectionLobby");
}

bool USWSinglePlayerSubsystem::IsSinglePlayerRequest(ENetMode Mode, const FString& Options)
{
	return Mode == NM_Standalone && UGameplayStatics::HasOption(Options, SingleOption);
}

USWSinglePlayerSubsystem* USWSinglePlayerSubsystem::GetActive(UWorld* World)
{
	auto* Run = World ? World->GetSubsystem<USWSinglePlayerSubsystem>() : nullptr;
	return Run && Run->State != ESWSinglePlayerState::Inactive ? Run : nullptr;
}

bool USWSinglePlayerSubsystem::OpenConfiguredLevel()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() != NM_Standalone ||
		(State != ESWSinglePlayerState::Inactive && State != ESWSinglePlayerState::Paused && State != ESWSinglePlayerState::Defeated))
	{
		return false;
	}

	const FString Map = GetDefault<USWSinglePlayerSettings>()->SinglePlayerLevel.ToSoftObjectPath().GetLongPackageName();
	if (Map.IsEmpty() || Map == ConnectionLobby || !FPackageName::DoesPackageExist(Map))
	{
		UE_LOG(LogTemp, Error, TEXT("Single Player: invalid or uncooked SinglePlayerLevel '%s'"), *Map);
		return false;
	}

	if (State != ESWSinglePlayerState::Inactive)
	{
		UGameplayStatics::SetGamePaused(World, false);
	}
	State = ESWSinglePlayerState::Travelling;
	UGameplayStatics::OpenLevel(World, FName(*Map), true, SingleOption);
	return true;
}

void USWSinglePlayerSubsystem::BeginRun()
{
	State = ESWSinglePlayerState::Playing;
}

void USWSinglePlayerSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const AGameModeBase* Mode = InWorld.GetAuthGameMode();
	if (!Mode || !IsSinglePlayerRequest(InWorld.GetNetMode(), Mode->OptionsString)) return;

	// PlayerController binds during BeginPlay. Reject misconfigured maps instead of leaving the player without a menu.
	InWorld.GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]
	{
		if (!OnClearRequested.IsBound())
		{
			UE_LOG(LogTemp, Error, TEXT("Single Player requires AMultiGameMode and ABasePlayerController. Returning to lobby."));
			UGameplayStatics::OpenLevel(GetWorld(), FName(ConnectionLobby), true);
		}
	}));
}

bool USWSinglePlayerSubsystem::ShowMenu(ESWSinglePlayerState Menu)
{
	if (State != ESWSinglePlayerState::Playing ||
		(Menu != ESWSinglePlayerState::Paused && Menu != ESWSinglePlayerState::Cleared && Menu != ESWSinglePlayerState::Defeated))
	{
		return false;
	}
	if (!UGameplayStatics::SetGamePaused(GetWorld(), true)) return false;
	State = Menu;
	return true;
}

bool USWSinglePlayerSubsystem::Resume()
{
	if (State != ESWSinglePlayerState::Paused || !UGameplayStatics::SetGamePaused(GetWorld(), false)) return false;
	State = ESWSinglePlayerState::Playing;
	return true;
}

void USWSinglePlayerSubsystem::Quit(APlayerController* Player)
{
	if (State != ESWSinglePlayerState::Paused && State != ESWSinglePlayerState::Cleared && State != ESWSinglePlayerState::Defeated) return;
	State = ESWSinglePlayerState::Quitting;
	UKismetSystemLibrary::QuitGame(GetWorld(), Player, EQuitPreference::Quit, false);
}
