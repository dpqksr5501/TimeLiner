#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "BasePlayerController.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "UI/SWSinglePlayerMenu.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSinglePlayerMenuTest, "ArtisticSW.SinglePlayer.MenuBlueprints",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSinglePlayerMenuTest::RunTest(const FString& Parameters)
{
	using EState = ESWSinglePlayerState;
	const UClass* ControllerClass = LoadClass<ABasePlayerController>(nullptr,
		TEXT("/Game/Blueprints/Player/BP_BasePlayerController.BP_BasePlayerController_C"));
	if (!TestNotNull(TEXT("Controller Blueprint"), ControllerClass)) return false;
	const auto* Controller = ControllerClass->GetDefaultObject<ABasePlayerController>();
	TestNull(TEXT("No modal while playing"), Controller->GetSinglePlayerMenuClass(EState::Playing).Get());

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
	TSet<UClass*> Classes;
	for (const auto State : {EState::Cleared, EState::Defeated, EState::Paused})
	{
		const auto Class = Controller->GetSinglePlayerMenuClass(State);
		if (!TestNotNull(TEXT("Assigned class"), Class.Get())) return false;
		Classes.Add(Class.Get());
		auto* Menu = CreateWidget<USWSinglePlayerMenu>(World, Class);
		if (!TestNotNull(*Class->GetName(), Menu)) return false;
		const bool bPause = State == EState::Paused;
		const bool bClear = State == EState::Cleared;
		TestFalse(TEXT("Wrong menu cannot pause the world"), Menu->BindMenuActions(bPause ? EState::Cleared : EState::Paused));
		TestTrue(TEXT("Bind expected menu"), Menu->BindMenuActions(State));
		auto* Message = Cast<UTextBlock>(Menu->GetWidgetFromName(TEXT("MenuMessage")));
		if (!TestNotNull(TEXT("Status or restart error"), Message)) return false;
		TestFalse(TEXT("Message is authored in Designer"), Message->GetText().IsEmptyOrWhitespace());
		TestEqual(TEXT("Only victory initially displays a message"), Message->GetVisibility(),
			bClear ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		const auto CheckAction = [this, Menu](FName Name, FName Action, bool bExpected)
		{
			auto* Button = Cast<UButton>(Menu->GetWidgetFromName(Name));
			TestEqual(*Name.ToString(), Button != nullptr, bExpected);
			if (Button) TestTrue(*Name.ToString(), Button->OnClicked.Contains(Menu, Action));
		};
		CheckAction(TEXT("ResumeButton"), TEXT("Resume"), bPause);
		CheckAction(TEXT("RestartButton"), TEXT("Restart"), !bClear);
		CheckAction(TEXT("QuitButton"), TEXT("Quit"), true);

		// UWidget::IsVisible reads Slate and always returns false before TakeWidget().
		const TSharedRef<SWidget> SlateMenu = Menu->TakeWidget();
		Menu->ConfigureExhibition(true);
		if (bPause)
		{
			TestTrue(TEXT("LAN menu explains that play continues"), Message->IsVisible());
			TestTrue(TEXT("Pause menu has a resume action"), Menu->IsPauseMenu());
		}
		if (auto* Restart = Cast<UButton>(Menu->GetWidgetFromName(TEXT("RestartButton"))))
		{
			TestTrue(TEXT("Host can restart"), Restart->GetIsEnabled() && Restart->IsVisible());
			Menu->ConfigureExhibition(false);
			TestFalse(TEXT("Guest cannot restart"), Restart->GetIsEnabled());
			TestEqual(TEXT("Guest restart hidden"), Restart->GetVisibility(), ESlateVisibility::Collapsed);
			if (!bPause) TestTrue(TEXT("Guest defeat explains restart"), Message->IsVisible());
		}
	}
	TestEqual(TEXT("Independent menu Blueprints"), Classes.Num(), 3);
	return true;
}

#endif
