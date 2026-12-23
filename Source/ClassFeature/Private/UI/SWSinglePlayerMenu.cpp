#include "UI/SWSinglePlayerMenu.h"
#include "BasePlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Components/SizeBox.h"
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

void USWSinglePlayerMenu::ConfigureExhibition(bool bHost)
{
	if (ResumeButton)
	{
		if (auto* Title = Cast<UTextBlock>(GetWidgetFromName(TEXT("MenuTitle"))))
			Title->SetText(FText::FromString(TEXT("게임 메뉴")));
		MenuMessage->SetText(FText::FromString(TEXT("메뉴를 열어도 게임은 계속 진행됩니다.")));
		MenuMessage->SetVisibility(ESlateVisibility::HitTestInvisible);
	}
	if (!bHost && RestartButton)
	{
		RestartButton->SetIsEnabled(false);
		RestartButton->SetVisibility(ESlateVisibility::Collapsed);
		if (auto* Box = Cast<USizeBox>(RestartButton->GetParent())) Box->SetVisibility(ESlateVisibility::Collapsed);
		if (!ResumeButton)
		{
			FirstButton = QuitButton;
			MenuMessage->SetText(FText::FromString(TEXT("호스트가 다시 시작할 수 있습니다.")));
			MenuMessage->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
	}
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

void USWSinglePlayerMenu::ShowRestartFailure()
{
	SetIsEnabled(true);
	MenuMessage->SetText(FText::FromString(TEXT("게임을 다시 시작하지 못했습니다.")));
	MenuMessage->SetVisibility(ESlateVisibility::Visible);
}

void USWSinglePlayerMenu::Restart()
{
	auto* PC = GetOwningPlayer<ABasePlayerController>();
	if (PC && PC->IsExhibitionPlayer())
	{
		if (!RestartButton || !RestartButton->GetIsEnabled()) return;
		SetIsEnabled(false);
		PC->ServerRestartExhibition();
		return;
	}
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
	if (auto* PC = GetOwningPlayer<ABasePlayerController>(); PC && PC->IsExhibitionPlayer())
	{
		UKismetSystemLibrary::QuitGame(GetWorld(), PC, EQuitPreference::Quit, false);
		return;
	}
	if (auto* Run = USWSinglePlayerSubsystem::GetActive(GetWorld())) Run->Quit(GetOwningPlayer());
}
