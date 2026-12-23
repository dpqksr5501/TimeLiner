#include "Network/Lobby/SWConnectionLobbyWidget.h"
#include "Components/Button.h"
#include "TimerManager.h"
#include "Components/SizeBox.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "SinglePlayer/SWSinglePlayerSubsystem.h"
#include "Engine/World.h"
#include "Components/EditableTextBox.h"
#include "Components/TextBlock.h"
#include "Components/WidgetSwitcher.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/GameInstance.h"
#include "Kismet/KismetSystemLibrary.h"

USWRoomSubsystem* USWConnectionLobbyWidget::GetRoom() const
{
	return GetGameInstance() ? GetGameInstance()->GetSubsystem<USWRoomSubsystem>() : nullptr;
}

void USWConnectionLobbyWidget::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	// Preserve the designer's layout and style. An authored SinglePlayerButton takes precedence.
	if (!SinglePlayerButton && CreateButton && WidgetTree)
	{
		auto* Template = Cast<USizeBox>(CreateButton->GetParent());
		auto* Stack = Template ? Cast<UVerticalBox>(Template->GetParent()) : nullptr;
		if (Stack)
		{
			auto* Box = WidgetTree->ConstructWidget<USizeBox>();
			if (Template->IsWidthOverride()) Box->SetWidthOverride(Template->GetWidthOverride());
			if (Template->IsHeightOverride()) Box->SetHeightOverride(Template->GetHeightOverride());
			SinglePlayerButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("SinglePlayerButton"));
			FButtonStyle Style = CreateButton->GetStyle();
			Style.Hovered.TintColor = FSlateColor(FLinearColor(0.12f, 0.33f, 0.48f, 0.8f));
			SinglePlayerButton->SetStyle(Style);
			SinglePlayerButton->SetBackgroundColor(CreateButton->GetBackgroundColor());
			auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
			if (const auto* Existing = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("CreateButtonLabel"))))
			{
				FSlateFontInfo Font = Existing->GetFont();
				Font.Size = 30;
				Label->SetFont(Font);
				Label->SetColorAndOpacity(Existing->GetColorAndOpacity());
			}
			Label->SetJustification(ETextJustify::Center);
			Label->SetText(FText::FromString(TEXT("Single Player")));
			SinglePlayerButton->SetContent(Label);
			Box->SetContent(SinglePlayerButton);
			Stack->InsertChildAt(Stack->GetChildIndex(Template), Box, Template->Slot);
			// The canvas reserves 320 px, including the optional Continue row.
			for (UWidget* Row : Stack->GetAllChildren())
			{
				if (auto* RowSlot = Cast<UVerticalBoxSlot>(Row->Slot)) RowSlot->SetPadding(FMargin(0.f, 4.f));
			}
		}
	}
	if (SinglePlayerButton) SinglePlayerButton->OnClicked.AddUniqueDynamic(this, &ThisClass::StartSinglePlayer);
	if (CreateButton) CreateButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenCreate);
	if (ContinueButton) ContinueButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenContinue);
	if (JoinButton) JoinButton->OnClicked.AddUniqueDynamic(this, &ThisClass::OpenJoin);
	if (QuitButton) QuitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::Quit);
	if (AutoHostButton) AutoHostButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SubmitAuto);
	if (ManualHostButton) ManualHostButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SubmitManual);
	if (JoinSubmitButton) JoinSubmitButton->OnClicked.AddUniqueDynamic(this, &ThisClass::SubmitJoin);
	if (ConnectHostButton) ConnectHostButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ConnectHost);
	if (ConfirmCreateButton) ConfirmCreateButton->OnClicked.AddUniqueDynamic(this, &ThisClass::ConfirmCreate);
	if (ConfirmCancelButton) ConfirmCancelButton->OnClicked.AddUniqueDynamic(this, &ThisClass::Back);
	if (BackButton) BackButton->OnClicked.AddUniqueDynamic(this, &ThisClass::Back);
	if (RoomCodeOutput) RoomCodeOutput->SetIsReadOnly(true);
}

void USWConnectionLobbyWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// Hide legacy connectivity guidance authored in the lobby widget asset.
	if (WidgetTree) WidgetTree->ForEachWidget([](UWidget* Widget)
	{
		if (UTextBlock* Text = Cast<UTextBlock>(Widget))
		{
			const FString Value = Text->GetText().ToString();
			if (Value.Contains(TEXT("CGNAT"), ESearchCase::IgnoreCase)
				|| Value.Contains(TEXT("방화벽")) || Value.Contains(TEXT("firewall"), ESearchCase::IgnoreCase)
				|| Value.Contains(TEXT("NAT loopback"), ESearchCase::IgnoreCase))
			{
				Text->SetText(FText::GetEmpty());
				Text->SetVisibility(ESlateVisibility::Collapsed);
			}
		}
	});
	if (USWRoomSubsystem* Room = GetRoom())
	{
		Room->OnRoomChanged.AddUniqueDynamic(this, &ThisClass::HandleRoomChanged);
		bExhibition = Room->IsExhibition();
		if (bExhibition && Room->GetRoomState() == ESWRoomState::Idle)
		{
			// Wait until lobby input and the local controller are installed.
			GetWorld()->GetTimerManager().SetTimer(ExhibitionTimer, this, &ThisClass::StartExhibition, 0.25f, false);
		}
		else if (Room->GetRoomState() == ESWRoomState::Failed && Room->ShouldRetryExhibition())
		{
			GetWorld()->GetTimerManager().SetTimer(ExhibitionTimer, this, &ThisClass::StartExhibition, 3.f, false);
		}
	}
	Refresh();
}

void USWConnectionLobbyWidget::NativeDestruct()
{
	if (USWRoomSubsystem* Room = GetRoom()) Room->OnRoomChanged.RemoveDynamic(this, &ThisClass::HandleRoomChanged);
	if (GetWorld()) GetWorld()->GetTimerManager().ClearTimer(ExhibitionTimer);
	Super::NativeDestruct();
}

void USWConnectionLobbyWidget::StartExhibition()
{
	if (!bExhibition) return;
	GetWorld()->GetTimerManager().ClearTimer(ExhibitionTimer);
	if (USWRoomSubsystem* Room = GetRoom()) Room->StartExhibition();
}

void USWConnectionLobbyWidget::HandleRoomChanged(ESWRoomState State, FText Message)
{
	Refresh();
	if (bExhibition && State == ESWRoomState::Failed && GetRoom() && GetRoom()->ShouldRetryExhibition())
		GetWorld()->GetTimerManager().SetTimer(ExhibitionTimer, this, &ThisClass::StartExhibition, 3.f, false);
}

void USWConnectionLobbyWidget::Refresh()
{
	USWRoomSubsystem* Room = GetRoom();
	if (bExhibition && Room)
	{
		for (UButton* Button : {SinglePlayerButton.Get(), ContinueButton.Get(), JoinButton.Get()})
			if (Button) Button->SetVisibility(ESlateVisibility::Collapsed);
		const ESWRoomState State = Room->GetRoomState();
		const bool bFailed = State == ESWRoomState::Failed;
		if (CreateButton)
		{
			CreateButton->SetIsEnabled(bFailed || State == ESWRoomState::Idle);
			CreateButton->SetToolTipText(Room->GetRoomMessage());
			if (UTextBlock* Label = Cast<UTextBlock>(WidgetTree->FindWidget(TEXT("CreateButtonLabel"))))
				Label->SetText(bFailed ? FText::FromString(TEXT("다시 시도")) :
					State == ESWRoomState::Idle ? FText::FromString(TEXT("전시 시작")) : Room->GetRoomMessage());
		}
		if (StatusText) StatusText->SetText(Room->GetRoomMessage());
		return;
	}
	const bool bCanHost = Room && Room->CanHost();
	const bool bHostForm = Panel == EPanel::Create || Panel == EPanel::Continue;
	const bool bCanSubmit = Room && (Room->GetRoomState() == ESWRoomState::Idle || Room->GetRoomState() == ESWRoomState::Failed);
	auto Show = [](UWidget* Widget, bool bShow)
	{
		if (Widget) Widget->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	};
	Show(HomePanel, Panel == EPanel::Home);
	Show(ConnectionPanel, bHostForm || Panel == EPanel::Join);
	const ESlateVisibility ConfirmVisibility = Panel == EPanel::ConfirmCreate
		? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Hidden;
	if (ConfirmPanel) ConfirmPanel->SetVisibility(ConfirmVisibility);
	if (ConfirmPanel1) ConfirmPanel1->SetVisibility(ConfirmVisibility);
	if (LobbySwitcher)
	{
		UWidget* Page = Panel == EPanel::Home ? HomePanel.Get()
			: Panel == EPanel::ConfirmCreate ? ConfirmPanel.Get() : ConnectionPanel.Get();
		// HomePanel is nested inside SizeBox/Canvas; select the direct switcher child.
		while (Page && Page->GetParent() != LobbySwitcher) Page = Page->GetParent();
		if (Page) LobbySwitcher->SetActiveWidget(Page);
	}
	Show(NameSection, Panel != EPanel::Continue);
	Show(JoinSection, Panel == EPanel::Join);
	Show(HostSection, bHostForm);
	Show(ManualIPSection, bHostForm && Room && Room->NeedsManualPublicIP());
	Show(HostedRoomSection, bHostForm && Room && !Room->GetRoomCode().IsEmpty());
	const bool bHasSavedRoom = Room && Room->HasSavedRoom();
	// The authored wrapper is Collapsed; making only its child visible cannot
	// reveal the button. Keep the wrapper in sync with the save availability.
	if (WidgetTree) Show(WidgetTree->FindWidget(TEXT("ContinueButtonSizeBox")), bHasSavedRoom);
	Show(ContinueButton, bHasSavedRoom);
	if (ContinueButton) ContinueButton->SetIsEnabled(bCanHost);
	if (CreateButton) CreateButton->SetIsEnabled(bCanHost);
	if (SinglePlayerButton) SinglePlayerButton->SetIsEnabled(!Room || bCanSubmit);
	if (AutoHostButton) AutoHostButton->SetIsEnabled(bCanHost && bCanSubmit);
	if (ManualHostButton) ManualHostButton->SetIsEnabled(bCanHost && bCanSubmit);
	if (JoinSubmitButton) JoinSubmitButton->SetIsEnabled(bCanSubmit);
	if (ConnectHostButton) ConnectHostButton->SetIsEnabled(Room && Room->GetRoomState() == ESWRoomState::StartingServer && !Room->GetRoomCode().IsEmpty());
	if (RoomCodeOutput) RoomCodeOutput->SetText(FText::FromString(Room ? Room->GetRoomCode() : FString()));
	if (StatusText) StatusText->SetText(Room ? Room->GetRoomMessage() : FText::GetEmpty());
}

void USWConnectionLobbyWidget::StartSinglePlayer()
{
	if (Panel != EPanel::Home || !GetWorld()) return;
	const USWRoomSubsystem* Room = GetRoom();
	if (Room && Room->GetRoomState() != ESWRoomState::Idle && Room->GetRoomState() != ESWRoomState::Failed) return;
	if (GetWorld()->GetSubsystem<USWSinglePlayerSubsystem>()->OpenConfiguredLevel())
	{
		SetIsEnabled(false);
	}
	else if (SinglePlayerButton)
	{
		SinglePlayerButton->SetToolTipText(FText::FromString(TEXT("싱글 플레이 레벨 설정과 패키징 목록을 확인하세요.")));
		if (UTextBlock* Label = Cast<UTextBlock>(SinglePlayerButton->GetContent()))
		{
			Label->SetText(FText::FromString(TEXT("Map not set")));
		}
	}
}

void USWConnectionLobbyWidget::OpenCreate()
{
	if (bExhibition) { StartExhibition(); return; }
	if (USWRoomSubsystem* Room = GetRoom(); Room && Room->CanHost()) { Panel = EPanel::Create; Refresh(); }
}
void USWConnectionLobbyWidget::OpenContinue()
{
	if (USWRoomSubsystem* Room = GetRoom(); Room && Room->CanHost() && Room->HasSavedRoom()) { Panel = EPanel::Continue; Refresh(); }
}
void USWConnectionLobbyWidget::OpenJoin() { Panel = EPanel::Join; Refresh(); }
void USWConnectionLobbyWidget::Back()
{
	if (USWRoomSubsystem* Room = GetRoom()) Room->CancelPendingOperation();
	Panel = EPanel::Home;
	PendingCreateName.Reset();
	PendingCreateIP.Reset();
	Refresh();
}

void USWConnectionLobbyWidget::SubmitHosting(const FString& PublicIP)
{
	USWRoomSubsystem* Room = GetRoom();
	if (!Room || !Room->CanHost()) return;
	if (Room->GetRoomState() != ESWRoomState::Idle && Room->GetRoomState() != ESWRoomState::Failed) return;
	if (Panel == EPanel::Continue) Room->ContinueRoom(FString(), PublicIP);
	else if (Panel == EPanel::Create && NameInput)
	{
		if (Room->HasSavedRoom())
		{
			PendingCreateName = NameInput->GetText().ToString();
			PendingCreateIP = PublicIP;
			Panel = EPanel::ConfirmCreate;
		}
		else Room->CreateRoom(NameInput->GetText().ToString(), PublicIP);
	}
	Refresh();
}
void USWConnectionLobbyWidget::SubmitAuto() { SubmitHosting(FString()); }
void USWConnectionLobbyWidget::SubmitManual() { if (PublicIPInput) SubmitHosting(PublicIPInput->GetText().ToString()); }
void USWConnectionLobbyWidget::ConfirmCreate()
{
	if (Panel != EPanel::ConfirmCreate) return;
	Panel = EPanel::Create;
	if (USWRoomSubsystem* Room = GetRoom()) Room->CreateRoom(PendingCreateName, PendingCreateIP);
	PendingCreateName.Reset();
	PendingCreateIP.Reset();
	Refresh();
}
void USWConnectionLobbyWidget::SubmitJoin()
{
	if (Panel != EPanel::Join || !NameInput || !CodeInput) return;
	if (USWRoomSubsystem* Room = GetRoom()) Room->JoinRoom(NameInput->GetText().ToString(), CodeInput->GetText().ToString());
}
void USWConnectionLobbyWidget::ConnectHost() { if (USWRoomSubsystem* Room = GetRoom()) Room->ConnectHostedRoom(); }
void USWConnectionLobbyWidget::Quit()
{
	if (USWRoomSubsystem* Room = GetRoom()) Room->CancelPendingOperation();
	UKismetSystemLibrary::QuitGame(GetWorld(), GetOwningPlayer(), EQuitPreference::Quit, false);
}
