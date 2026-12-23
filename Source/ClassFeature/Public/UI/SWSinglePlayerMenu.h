#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SinglePlayer/SWSinglePlayerSubsystem.h"
#include "SWSinglePlayerMenu.generated.h"

class UButton;
class UTextBlock;

/** Shared input and actions. Each menu owns its layout and text in the UMG Designer. */
UCLASS(Abstract)
class CLASSFEATURE_API USWSinglePlayerMenu : public UUserWidget
{
	GENERATED_BODY()

public:
	bool BindMenuActions(ESWSinglePlayerState Menu);
	void FocusFirstButton();
	bool IsPauseMenu() const { return ResumeButton != nullptr; }
	void ConfigureExhibition(bool bHost);
	void ShowRestartFailure();

protected:
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	UFUNCTION() void Resume();
	UFUNCTION() void Restart();
	UFUNCTION() void Quit();
	UPROPERTY(Transient) TObjectPtr<UButton> FirstButton;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UTextBlock> MenuMessage;
	UPROPERTY(meta=(BindWidget)) TObjectPtr<UButton> QuitButton;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UButton> ResumeButton;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UButton> RestartButton;
};
