#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "BasePlayerController.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/GameStateBase.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "MultiGameMode.h"
#include "Network/SWConnectionSubsystem.h"
#include "UI/PlayerHUDWidget.h"
#include "UI/SWSinglePlayerMenu.h"
#include "UnrealClient.h"

namespace
{
template <typename T>
T* FindExhibitionWidget(UWorld* World)
{
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, T::StaticClass(), true);
	return Widgets.Num() == 1 ? Cast<T>(Widgets[0]) : nullptr;
}

// Run on both editor -game processes. Only the local listen host drives results and travel.
class FCheckExhibitionMenus : public IAutomationLatentCommand
{
public:
	explicit FCheckExhibitionMenus(FAutomationTestBase* InTest) : Test(InTest)
	{
		uint64 RunId = 0;
		FParse::Value(FCommandLine::Get(), TEXT("SWMenuRun="), RunId);
		SyncDir = FPaths::ProjectDir() / TEXT("Saved/LANUITests") / LexToString(RunId);
	}

	bool Update() override
	{
		const double Now = FPlatformTime::Seconds();
		if (Now > Deadline)
		{
			Test->AddError(FString::Printf(TEXT("LAN menu test timed out at step %d"), Step));
			return true;
		}
		if (Now < Next) return false;
		if (Step == 10) return true;
		UWorld* World = GEngine->GameViewport ? GEngine->GameViewport->GetWorld() : nullptr;
		auto* PC = World ? Cast<ABasePlayerController>(World->GetFirstPlayerController()) : nullptr;
		if (!PC || !PC->IsExhibitionPlayer() || !PC->GetPawn() || !World->GetGameState()
			|| World->GetGameState()->PlayerArray.Num() != 2) return false;
		if (auto* Conn = World->GetGameInstance()->GetSubsystem<USWConnectionSubsystem>();
			Conn && Conn->IsLoadingPresentationVisible()) return false;

		auto* Mode = World->GetAuthGameMode<AMultiGameMode>();
		const bool bHost = PC->HasAuthority();
		if (bHost && (!Mode || !Mode->IsExhibitionSession())) return false;
		auto* HUD = FindExhibitionWidget<UPlayerHUDWidget>(World);
		auto* Panel = HUD ? HUD->GetWidgetFromName(TEXT("LevelObjectivePanel")) : nullptr;
		auto* Menu = FindExhibitionWidget<USWSinglePlayerMenu>(World);
		auto Escape = [PC]()
		{
			FInputKeyEventArgs Key;
			Key.Key = EKeys::Escape;
			Key.Event = IE_Pressed;
			PC->InputKey(Key);
		};
		auto Snapshot = [bHost](const TCHAR* Name)
		{
			if (!FParse::Param(FCommandLine::Get(), TEXT("SWMenuShots"))) return;
			const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots") /
				FString::Printf(TEXT("LAN_%s_%s.png"), bHost ? TEXT("Host") : TEXT("Guest"), Name);
			FScreenshotRequest::RequestScreenshot(File, true, false);
		};

		// The guest's automation worker may start long after PostLogin. Synchronize
		// only the test processes on the same PC, without adding gameplay RPCs.
		if (Step == 4 || Step == 6 || Step == 8)
		{
			const FString Marker = SyncDir / FString::Printf(TEXT("GuestStep%d.ready"), Step);
			if (bHost && !FPaths::FileExists(Marker)) return false;
			if (!bHost && !Test->TestTrue(TEXT("Signal guest readiness"), FFileHelper::SaveStringToFile(TEXT("ready"), *Marker))) return true;
		}
		switch (Step)
		{
		case 0:
			if (!Panel || !Panel->IsVisible()) return false;
			Test->TestNull(TEXT("No menu opens remotely"), Menu);
			FirstWorld = World;
			Snapshot(TEXT("HUD"));
			Next = Now + 1;
			break;
		case 1:
			Escape();
			Opened = World->GetTimeSeconds();
			Next = Now + 1;
			break;
		case 2:
		{
			if (!Test->TestNotNull(TEXT("ESC opened existing menu"), Menu)) return true;
			Test->TestTrue(TEXT("Pause menu"), Menu->IsPauseMenu());
			Test->TestTrue(TEXT("Local menu leaves simulation running"), !UGameplayStatics::IsGamePaused(World) && World->GetTimeSeconds() > Opened);
			Test->TestTrue(TEXT("HUD hidden while in menu"), Panel && !Panel->IsVisible());
			auto* Restart = Cast<UButton>(Menu->GetWidgetFromName(TEXT("RestartButton")));
			Test->TestTrue(TEXT("Only host may restart"), Restart && Restart->IsVisible() == bHost && Restart->GetIsEnabled() == bHost);
			Snapshot(TEXT("Menu"));
			Next = Now + 1;
			break;
		}
		case 3:
		{
			auto* Resume = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("ResumeButton"))) : nullptr;
			if (!Test->TestNotNull(TEXT("Resume"), Resume)) return true;
			Resume->OnClicked.Broadcast();
			Test->TestTrue(TEXT("Resume restores HUD"), !PC->HasPlayMenu() && Panel && Panel->IsVisible());
			Escape();
			Next = Now + 1;
			break;
		}
		case 4:
			if (bHost)
			{
				auto* Ship = Mode->GetPlayerRespawnShip();
				if (!Test->TestNotNull(TEXT("Registered ship"), Ship)) return true;
				Mode->NotifyPlayerShipSinking(Ship);
				Mode->NotifyPlayerShipRemovedBySinking(Ship);
			}
			break;
		case 5:
			if (!Menu || Menu->IsPauseMenu()) return false;
			Test->TestTrue(TEXT("Defeat supersedes ESC"), Menu->GetClass() == PC->GetSinglePlayerMenuClass(ESWSinglePlayerState::Defeated).Get());
			Snapshot(TEXT("Defeat"));
			Next = Now + 3;
			break;
		case 6:
			if (bHost)
			{
				auto* Restart = Menu ? Cast<UButton>(Menu->GetWidgetFromName(TEXT("RestartButton"))) : nullptr;
				if (!Test->TestNotNull(TEXT("Host restart"), Restart)) return true;
				Restart->OnClicked.Broadcast();
			}
			break;
		case 7:
			if (FirstWorld.Get() == World || Menu || !Panel || !Panel->IsVisible()) return false;
			Test->TestFalse(TEXT("Restart restores game input"), GEngine->GameViewport->IgnoreInput() || PC->bShowMouseCursor);
			if (auto* State = PC->GetPlayerState<APlayerState>())
				Test->TestEqual(TEXT("Restart retains identity"), State->GetPlayerName(), FString(bHost ? TEXT("Host") : TEXT("Guest")));
			Next = Now + 2;
			break;
		case 8:
			if (bHost) Mode->NotifyExhibitionClear();
			break;
		case 9:
			if (!Menu) return false;
			Test->TestTrue(TEXT("Clear after shared restart"), Menu->GetClass() == PC->GetSinglePlayerMenuClass(ESWSinglePlayerState::Cleared).Get());
			Snapshot(TEXT("Clear"));
			Next = Now + (bHost ? 5 : 1);
			break;
		default:
			return true;
		}
		Test->AddInfo(FString::Printf(TEXT("LAN menu step %d complete"), Step++));
		return false;
	}
private:
	FAutomationTestBase* Test;
	TWeakObjectPtr<UWorld> FirstWorld;
	FString SyncDir;
	double Deadline = FPlatformTime::Seconds() + 240;
	double Next = 0;
	double Opened = 0;
	int32 Step = 0;
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FExhibitionMenuTest, "ArtisticSW.Exhibition.Menus",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

void FExhibitionMenuTest::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
	uint64 RunId = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("SWMenuRun="), RunId) && RunId &&
		FParse::Param(FCommandLine::Get(), TEXT("Exhibition")))
	{
		Names.Add(TEXT("TwoPlayers"));
		Commands.Add(TEXT("TwoPlayers"));
	}
}

bool FExhibitionMenuTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FCheckExhibitionMenus(this));
	return true;
}

#endif
