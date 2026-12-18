#include "UI/SWSinglePlayerMenu.h"
#include "BasePlayerController.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

bool USWSinglePlayerMenu::BindMenuActions(ESWSinglePlayerState Menu)
{
	const bool bPause = Menu == ESWSinglePlayerState::Paused;
	const bool bDefeat = Menu == ESWSinglePlayerState::Defeated;
	if ((!bPause && !bDefeat && Menu != ESWSinglePlayerState::Cleared) || !MenuMessage || !QuitButton
		|| (ResumeButton != nullptr) != bPause || (RestartButton != nullptr) != (bPause || bDefeat))
	{
		return false;
	}

	SetIsFocusable(true);
	if (ResumeButton) ResumeButton->OnClicked.AddUniqueDynamic(this, &ThisClass::Resume);
	if (RestartButton) RestartButton->OnClicked.AddUniqueDynamic(this, &ThisClass::Restart);
	QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::Quit);
	FirstButton = bPause ? ResumeButton : bDefeat ? RestartButton : QuitButton;
	return true;
}

void USWSinglePlayerMenu::FocusFirstButton()
{
	if (FirstButton) FirstButton->SetUserFocus(GetOwningPlayer());
}

FReply USWSinglePlayerMenu::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (Event.GetKey() == EKeys::Escape)
	{
		if (ResumeButton && !Event.IsRepeat()) Resume();
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, Event);
}

void USWSinglePlayerMenu::Resume()
{
	if (auto* PC = GetOwningPlayer<ABasePlayerController>()) PC->ResumeSinglePlayer();
}

void USWSinglePlayerMenu::Restart()
{
	if (auto* Run = USWSinglePlayerSubsystem::GetActive(GetWorld()))
	{
		if (Run->OpenConfiguredLevel()) SetIsEnabled(false);
		else
		{
			MenuMessage->SetVisibility(ESlateVisibility::Visible);
		}
	}
}

void USWSinglePlayerMenu::Quit()
{
	if (auto* Run = USWSinglePlayerSubsystem::GetActive(GetWorld())) Run->Quit(GetOwningPlayer());
}
