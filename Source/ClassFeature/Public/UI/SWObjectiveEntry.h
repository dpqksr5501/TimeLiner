#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "SWObjectiveEntry.generated.h"

class UBorder;
class UImage;
class USizeBox;
class UTextBlock;
class UFont;
class UTexture2D;

UENUM(BlueprintType)
enum class ESWObjectiveEvent : uint8
{
	Manual, ShipControl, CannonControl, CannonFire
};

USTRUCT(BlueprintType)
struct FSWObjectiveDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FName Id;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (MultiLine = true))
	FText Text;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ESWObjectiveEvent CompleteOn = ESWObjectiveEvent::Manual;

	/** Only appears while controlling a cannon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bCannonOnly = false;

	/** Show on first entry into the applicable context. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bAutoShow = true;
};

USTRUCT(BlueprintType)
struct FSWObjectiveStyle
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	FText Title = NSLOCTEXT("TimeLinerHUD", "TaskPrefix", "목표:");

	UPROPERTY(EditAnywhere)
	TObjectPtr<UFont> Font;

	UPROPERTY(EditAnywhere, meta=(ClampMin="1"))
	int32 TitleSize = 16;

	UPROPERTY(EditAnywhere, meta=(ClampMin="1"))
	int32 TextSize = 18;

	UPROPERTY(EditAnywhere)
	FLinearColor Accent = FLinearColor(1.f, 0.76f, 0.37f);

	UPROPERTY(EditAnywhere)
	FLinearColor TextColor = FLinearColor::White;

	UPROPERTY(EditAnywhere)
	FLinearColor Background = FLinearColor(0.018f, 0.045f, 0.065f, 0.8f);

	UPROPERTY(EditAnywhere)
	FLinearColor CompletedBackground = FLinearColor(0.005f, 0.012f, 0.018f, 0.95f);

	UPROPERTY(EditAnywhere, meta=(ClampMin="0", ClampMax="1"))
	float CompletedBrightness = 0.65f;

	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float RowSpacing = 8.f;

	UPROPERTY(EditAnywhere)
	FMargin Padding = FMargin(10.f, 12.f, 16.f, 12.f);

	UPROPERTY(EditAnywhere, meta=(ClampMin="0"))
	float AccentWidth = 3.f;

	UPROPERTY(EditAnywhere, meta=(ClampMin="1"))
	float CheckSize = 24.f;

	UPROPERTY(EditAnywhere)
	FLinearColor CheckColor = FLinearColor(1.f, 0.76f, 0.37f);

	/** Leave empty to draw a check without a font or texture dependency. */
	UPROPERTY(EditAnywhere)
	TObjectPtr<UTexture2D> CheckImage;
};

/** Local, per-world tutorial progress. Removal from the three visible slots is not completion. */
struct CLASSFEATURE_API FSWObjectiveProgress
{
	static constexpr int32 MaxRows = 3;
	TWeakObjectPtr<UWorld> World;
	TArray<FName> General;
	TArray<FName> Mounted;
	TSet<FName> Activated;
	TSet<FName> Completed;
	bool bCannon = false;
	bool bInitialized = false;

	const TArray<FName>& Current() const { return bCannon ? Mounted : General; }
	void Initialize(UWorld* InWorld, const TArray<FSWObjectiveDefinition>& Definitions);
	bool Add(const FSWObjectiveDefinition& Definition);
	bool Complete(FName Id);
};

UCLASS()
class CLASSFEATURE_API USWObjectiveEntry : public UUserWidget
{
	GENERATED_BODY()
public:
	void ShowObjective(const FText& Text, const FSWObjectiveStyle& Style, bool bDone);
	void SetCompletionAlpha(float Alpha, const FSWObjectiveStyle& Style);
protected:
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
		const FSlateRect& Culling, FSlateWindowElementList& Elements, int32 Layer,
		const FWidgetStyle& Style, bool bEnabled) const override;

	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<USizeBox> ObjectiveAccentWidth;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UBorder> ObjectiveAccent;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UBorder> ObjectiveBackground;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<USizeBox> CheckSpace;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UImage> CompletionCheck;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> LevelObjectiveTitle;
	UPROPERTY(meta=(BindWidgetOptional)) TObjectPtr<UTextBlock> LevelObjectiveText;

private:
	bool bDrawCheck = false;
	FLinearColor MarkColor;
	float MarkCenter = 0.f;
	float MarkSize = 0.f;
};
