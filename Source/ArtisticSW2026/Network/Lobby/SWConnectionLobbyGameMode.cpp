#include "Network/Lobby/SWConnectionLobbyGameMode.h"
#include "Network/Lobby/SWConnectionLobbyPlayerController.h"

ASWConnectionLobbyGameMode::ASWConnectionLobbyGameMode()
{
	DefaultPawnClass = nullptr;
	HUDClass = nullptr;
	PlayerControllerClass = ASWConnectionLobbyPlayerController::StaticClass();
}

bool ASWConnectionLobbyGameMode::PlayerCanRestart_Implementation(APlayerController* Player)
{
	return false;
}

void ASWConnectionLobbyGameMode::InitializeHUDForPlayer_Implementation(APlayerController* NewPlayer)
{
	// The lobby player controller installs its UMG widget directly.
}
