#include "UI/SWObjectiveEntry.h"

#include "Components/Border.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/Image.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Rendering/DrawElements.h"

void FSWObjectiveProgress::Initialize(UWorld* InWorld, const TArray<FSWObjectiveDefinition>& Definitions)
{
	if (bInitialized && World == InWorld) return;
	*this = FSWObjectiveProgress();
	World = InWorld;
	bInitialized = true;
	TSet<FName> Seen;
	for (const FSWObjectiveDefinition& Def : Definitions)
	{
		if (Def.Id.IsNone() || Def.Text.IsEmptyOrWhitespace() || Seen.Contains(Def.Id))
		{
			UE_LOG(LogTemp, Warning, TEXT("HUD: skipped empty or duplicate objective '%s'"), *Def.Id.ToString());
			continue;
		}
		Seen.Add(Def.Id);
		TArray<FName>& Rows = Def.bCannonOnly ? Mounted : General;
		if (Def.bAutoShow && Rows.Num() < MaxRows)
		{
			Rows.Add(Def.Id);
			Activated.Add(Def.Id);
		}
	}
}

bool FSWObjectiveProgress::Add(const FSWObjectiveDefinition& Def)
{
	TArray<FName>& Rows = Def.bCannonOnly ? Mounted : General;
	if (Def.Id.IsNone() || Def.Text.IsEmptyOrWhitespace() || Completed.Contains(Def.Id) || Rows.Contains(Def.Id)) return false;
	Rows.Insert(Def.Id, 0);
	Activated.Add(Def.Id);
	Rows.SetNum(FMath::Min(MaxRows, Rows.Num()));
	return true;
}

bool FSWObjectiveProgress::Complete(FName Id)
{
	if (!Activated.Contains(Id) || Completed.Contains(Id)) return false;
	Completed.Add(Id);
	General.Remove(Id);
	Mounted.Remove(Id);
	return true;
}

void USWObjectiveEntry::ShowObjective(const FText& Text, const FSWObjectiveStyle& Style, bool bDone)
{
	if (!ObjectiveAccentWidth || !ObjectiveAccent || !ObjectiveBackground || !CheckSpace ||
		!CompletionCheck || !LevelObjectiveTitle || !LevelObjectiveText) return;

	ObjectiveAccentWidth->SetWidthOverride(Style.AccentWidth);
	ObjectiveAccent->SetBrushColor(Style.Accent);
	ObjectiveAccent->SetPadding(FMargin(0));
	ObjectiveBackground->SetPadding(Style.Padding);
	CheckSpace->SetWidthOverride(Style.CheckSize);
	CheckSpace->SetHeightOverride(Style.CheckSize);
	for (UWidget* Child : {static_cast<UWidget*>(ObjectiveBackground), static_cast<UWidget*>(LevelObjectiveText)})
	{
		if (auto* Box = Cast<UHorizontalBoxSlot>(Child->Slot)) Box->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
	}
	for (UWidget* Child : {static_cast<UWidget*>(CheckSpace), static_cast<UWidget*>(LevelObjectiveTitle), static_cast<UWidget*>(LevelObjectiveText)})
	{
		if (auto* Box = Cast<UHorizontalBoxSlot>(Child->Slot))
		{
			Box->SetVerticalAlignment(VAlign_Center);
			Box->SetPadding(FMargin(0, 0, Child == LevelObjectiveText ? 0 : 6, 0));
		}
	}
	for (UTextBlock* Line : {LevelObjectiveTitle.Get(), LevelObjectiveText.Get()})
	{
		const bool bTitle = Line == LevelObjectiveTitle;
		FSlateFontInfo Font = Line->GetFont();
		if (Style.Font) Font.FontObject = Style.Font;
		Font.TypefaceFontName = bTitle ? TEXT("Bold") : TEXT("Regular");
		Font.Size = bTitle ? Style.TitleSize : Style.TextSize;
		Line->SetFont(Font);
		Line->SetShadowOffset(FVector2D(0, 1));
		Line->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, 0.6f));
		Line->SetText(bTitle ? Style.Title : Text);
	}
	LevelObjectiveText->SetAutoWrapText(true);
	bDrawCheck = bDone && !Style.CheckImage;
	MarkCenter = Style.AccentWidth + Style.Padding.Left + Style.CheckSize * 0.5f;
	MarkColor = Style.CheckColor;
	CompletionCheck->SetVisibility(bDone && Style.CheckImage ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Hidden);
	if (Style.CheckImage)
	{
		CompletionCheck->SetBrushFromTexture(Style.CheckImage);
		CompletionCheck->SetColorAndOpacity(Style.CheckColor);
	}
	SetCompletionAlpha(bDone ? 1.f : 0.f, Style);
}

void USWObjectiveEntry::SetCompletionAlpha(float Alpha, const FSWObjectiveStyle& Style)
{
	if (!ObjectiveBackground || !LevelObjectiveTitle || !LevelObjectiveText || !CompletionCheck) return;
	const float Light = FMath::Lerp(1.f, Style.CompletedBrightness, Alpha);
	const FLinearColor Tint(Light, Light, Light, 1.f);
	ObjectiveBackground->SetBrushColor(FMath::Lerp(Style.Background, Style.CompletedBackground, Alpha));
	LevelObjectiveTitle->SetColorAndOpacity(FSlateColor(Style.Accent * Tint));
	LevelObjectiveText->SetColorAndOpacity(FSlateColor(Style.TextColor * Tint));
	MarkSize = Style.CheckSize * Alpha;
	CompletionCheck->SetRenderScale(FVector2D(Alpha, Alpha));
}

int32 USWObjectiveEntry::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry,
	const FSlateRect& Culling, FSlateWindowElementList& Elements, int32 Layer,
	const FWidgetStyle& Style, bool bEnabled) const
{
	Layer = Super::NativePaint(Args, Geometry, Culling, Elements, Layer, Style, bEnabled);
	if (bDrawCheck && MarkSize > 0.f)
	{
		const FVector2f Center(MarkCenter, Geometry.GetLocalSize().Y * 0.5f);
		TArray<FVector2f> Points = {Center + FVector2f(-0.36f, 0.f) * MarkSize,
			Center + FVector2f(-0.10f, 0.26f) * MarkSize, Center + FVector2f(0.36f, -0.30f) * MarkSize};
		FSlateDrawElement::MakeLines(Elements, ++Layer, Geometry.ToPaintGeometry(), Points,
			ESlateDrawEffect::None, MarkColor * Style.GetColorAndOpacityTint(), true, FMath::Max(1.f, MarkSize * 0.12f));
	}
	return Layer;
}
