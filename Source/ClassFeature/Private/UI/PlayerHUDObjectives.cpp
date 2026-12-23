#include "UI/PlayerHUDWidget.h"

#include "BasePlayer.h"
#include "BasePlayerController.h"
#include "Cannon.h"
#include "Ship.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "SinglePlayer/SWSinglePlayerSubsystem.h"

namespace
{
	// The canvas slot centers the original pair. Grow a third row above that pair.
	void AlignObjectiveList(UVerticalBox* List, USWObjectiveEntry* Top, float Spacing)
	{
		if (!List) return;
		const float Offset = Top ? -0.5f * (Top->GetDesiredSize().Y + Spacing) : 0.f;
		if (!FMath::IsNearlyEqual(static_cast<float>(List->GetRenderTransform().Translation.Y), Offset))
			List->SetRenderTranslation(FVector2D(0, Offset));
	}
}

FSWObjectiveProgress& UPlayerHUDWidget::GetProgress()
{
	auto* Owner = GetOwningPlayer<ABasePlayerController>();
	auto& State = Owner ? Owner->GetObjectiveProgress() : PreviewProgress;
	State.Initialize(GetWorld(), ObjectiveDefinitions);
	return State;
}

const FSWObjectiveDefinition* UPlayerHUDWidget::FindObjective(FName Id) const
{
	return ObjectiveDefinitions.FindByPredicate([Id](const FSWObjectiveDefinition& Def)
	{
		return !Id.IsNone() && Def.Id == Id && !Def.Text.IsEmptyOrWhitespace();
	});
}

USWObjectiveEntry* UPlayerHUDWidget::GetObjectiveRow(int32 Index) const
{
	return ObjectiveList ? Cast<USWObjectiveEntry>(ObjectiveList->GetChildAt(Index)) : nullptr;
}

void UPlayerHUDWidget::NativePreConstruct()
{
	Super::NativePreConstruct();
#if WITH_EDITORONLY_DATA
	if (!IsDesignTime() || !LevelObjectivePanel || !ObjectiveList) return;
	TArray<FName> Preview;
	for (const auto& Def : ObjectiveDefinitions)
	{
		if (Def.bAutoShow && Def.bCannonOnly == bPreviewCannon && FindObjective(Def.Id)) Preview.AddUnique(Def.Id);
	}
	for (const auto& Def : ObjectiveDefinitions)
	{
		if (Def.bCannonOnly == bPreviewCannon && FindObjective(Def.Id)) Preview.AddUnique(Def.Id);
	}
	Preview.SetNum(FMath::Min(Preview.Num(), PreviewRowCount));
	CheckingObjectives.Reset();
	if (Preview.IsValidIndex(PreviewCompletedRow - 1)) CheckingObjectives.Add(Preview[PreviewCompletedRow - 1]);
	DrawObjectiveRows(Preview);
	LevelObjectivePanel->SetVisibility(Preview.IsEmpty() ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
#endif
}

void UPlayerHUDWidget::DrawObjectiveRows(const TArray<FName>& Ids)
{
	DisplayedObjectives = Ids;
	for (int32 I = 0; I < FSWObjectiveProgress::MaxRows; ++I)
	{
		auto* Row = GetObjectiveRow(I);
		if (!Row) continue;
		const auto* Def = Ids.IsValidIndex(I) ? FindObjective(Ids[I]) : nullptr;
		Row->SetRenderTranslation(FVector2D::ZeroVector);
		Row->SetRenderOpacity(1.f);
		Row->SetVisibility(Def ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (!Def) continue;
		if (auto* RowSlot = Cast<UVerticalBoxSlot>(Row->Slot))
		{
			RowSlot->SetPadding(FMargin(0, I == 0 ? 0.f : ObjectiveStyle.RowSpacing, 0, 0));
		}
		Row->ShowObjective(Def->Text, ObjectiveStyle, CheckingObjectives.Contains(Def->Id));
	}
	USWObjectiveEntry* Top = Ids.Num() == FSWObjectiveProgress::MaxRows ? GetObjectiveRow(0) : nullptr;
	if (Top) Top->ForceLayoutPrepass();
	AlignObjectiveList(ObjectiveList, Top, ObjectiveStyle.RowSpacing);
}

void UPlayerHUDWidget::ResetObjectiveAnimations()
{
	CheckingObjectives.Reset();
	PendingChecks.Reset();
	EnteringObjectives.Reset();
	CheckElapsed = IntroElapsed = 0.f;
	bChangingToCannon = false;
}

void UPlayerHUDWidget::RefreshLevelObjective()
{
	if (!LevelObjectivePanel || !ObjectiveList || IsDesignTime()) return;
	UWorld* World = GetWorld();
	const auto* Run = USWSinglePlayerSubsystem::GetActive(World);
	const auto* Owner = GetOwningPlayer<ABasePlayerController>();
	const bool bLAN = Owner && Owner->IsExhibitionPlayer();
	const bool bEligible = Run ? Run->GetState() == ESWSinglePlayerState::Playing
		: bLAN ? !Owner->HasPlayMenu()
		: World && World->WorldType == EWorldType::PIE && World->GetNetMode() != NM_DedicatedServer;
	if (!bEligible || !CachedPlayer.IsValid() || IsInventoryVisible() || ObjectiveLevel.IsNull()
		|| UWorld::RemovePIEPrefix(World->GetOutermost()->GetName())
			!= UWorld::RemovePIEPrefix(ObjectiveLevel.ToSoftObjectPath().GetLongPackageName()))
	{
		ResetObjectiveAnimations();
		bObjectiveVisible = false;
		LevelObjectivePanel->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}

	// A finishing row owns its slot until the check and fade finish. New requests update the model immediately.
	if (!CheckingObjectives.IsEmpty()) return;
	auto& State = GetProgress();
	const auto& Rows = State.Current();
	if (bObjectiveVisible && DisplayedObjectives == Rows) return;
	ResetObjectiveAnimations();
	for (FName Id : Rows)
	{
		if (!DisplayedObjectives.Contains(Id) && ObjectiveIntroDuration > 0.f) EnteringObjectives.Add(Id);
	}
	DrawObjectiveRows(Rows);
	bObjectiveVisible = !Rows.IsEmpty();
	LevelObjectivePanel->SetVisibility(bObjectiveVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	TickObjectiveRows(0.f);
}

bool UPlayerHUDWidget::AddObjective(FName Id)
{
	const auto* Def = FindObjective(Id);
	if (!Def)
	{
		UE_LOG(LogTemp, Warning, TEXT("HUD: unknown or empty objective '%s'"), *Id.ToString());
		return false;
	}
	if (!GetProgress().Add(*Def)) return false;
	RefreshLevelObjective();
	return true;
}

bool UPlayerHUDWidget::CompleteObjective(FName Id)
{
	auto& State = GetProgress();
	if (!State.Complete(Id)) return false;

	// A success can arrive while the preceding control check still occupies the panel.
	if (bObjectiveVisible && bChangingToCannon && State.bCannon)
	{
		if (const auto* Def = FindObjective(Id); Def && Def->bCannonOnly) PendingChecks.AddUnique(Id);
		return true;
	}
	if (!bObjectiveVisible || !DisplayedObjectives.Contains(Id)) return true;
	EnteringObjectives.Reset();
	CheckingObjectives.AddUnique(Id);
	CheckElapsed = 0.f;
	DrawObjectiveRows(DisplayedObjectives);
	TickObjectiveRows(0.f);
	return true;
}

void UPlayerHUDWidget::NotifyObjectiveEvent(ESWObjectiveEvent Event)
{
	if (Event == ESWObjectiveEvent::Manual) return;
	for (const auto& Def : ObjectiveDefinitions)
	{
		if (Def.CompleteOn == Event && FindObjective(Def.Id) == &Def) CompleteObjective(Def.Id);
	}
}

void UPlayerHUDWidget::UpdateObjectivePawn(APawn* Pawn)
{
	if (!Pawn || !CachedPlayer.IsValid()) return;
	auto& State = GetProgress();
	const bool bMounted = Pawn->IsA<ACannon>();
	if (State.bCannon != bMounted)
	{
		ResetObjectiveAnimations();
		State.bCannon = bMounted;
		if (bMounted)
		{
			NotifyObjectiveEvent(ESWObjectiveEvent::CannonControl);
			if (!CheckingObjectives.IsEmpty())
			{
				// Hide the other general rows but keep the check in its original position.
				bChangingToCannon = true;
				for (int32 I = 0; I < DisplayedObjectives.Num(); ++I)
				{
					if (auto* Row = GetObjectiveRow(I); Row && !CheckingObjectives.Contains(DisplayedObjectives[I]))
						Row->SetVisibility(ESlateVisibility::Hidden);
				}
				return;
			}
			DisplayedObjectives.Reset();
		}
		else
		{
			// Restore the latest general list without replaying its introduction.
			DisplayedObjectives = State.General;
		}
		bObjectiveVisible = false;
		RefreshLevelObjective();
	}
	if (Pawn->IsA<AShip>()) NotifyObjectiveEvent(ESWObjectiveEvent::ShipControl);
}

void UPlayerHUDWidget::TickObjectiveRows(float DeltaTime)
{
	if (!bObjectiveVisible) return;
	// Wrapping can change after the first layout pass or a viewport resize.
	if (DisplayedObjectives.Num() == FSWObjectiveProgress::MaxRows)
		AlignObjectiveList(ObjectiveList, GetObjectiveRow(0), ObjectiveStyle.RowSpacing);
	if (!CheckingObjectives.IsEmpty())
	{
		CheckElapsed += DeltaTime;
		const float End = CheckHoldDuration + ObjectiveFadeDuration;
		if (CheckElapsed >= End)
		{
			CheckingObjectives = MoveTemp(PendingChecks);
			CheckElapsed = 0.f;
			bChangingToCannon = false;
			if (!CheckingObjectives.IsEmpty())
			{
				DrawObjectiveRows(CheckingObjectives);
				return;
			}
			RefreshLevelObjective();
			return;
		}
		const float Alpha = FMath::Clamp(CheckElapsed / 0.15f, 0.f, 1.f);
		const float Opacity = ObjectiveFadeDuration > 0.f
			? FMath::Clamp((End - CheckElapsed) / ObjectiveFadeDuration, 0.f, 1.f) : 1.f;
		for (int32 I = 0; I < DisplayedObjectives.Num(); ++I)
		{
			if (auto* Row = GetObjectiveRow(I); Row && CheckingObjectives.Contains(DisplayedObjectives[I]))
			{
				Row->SetCompletionAlpha(Alpha, ObjectiveStyle);
				Row->SetRenderOpacity(Opacity);
			}
		}
	}
	else if (!EnteringObjectives.IsEmpty())
	{
		IntroElapsed += DeltaTime;
		const float Alpha = FMath::Clamp(IntroElapsed / ObjectiveIntroDuration, 0.f, 1.f);
		for (int32 I = 0; I < DisplayedObjectives.Num(); ++I)
		{
			auto* Row = GetObjectiveRow(I);
			if (!Row) continue;
			const bool bNew = EnteringObjectives.Contains(DisplayedObjectives[I]);
			Row->SetRenderOpacity(bNew ? Alpha : 1.f);
			Row->SetRenderTranslation(bNew ? FVector2D(-12.f * (1.f - Alpha), 0)
				: FVector2D(0, -ObjectiveLift * 4.f * Alpha * (1.f - Alpha)));
		}
		if (Alpha >= 1.f) EnteringObjectives.Reset();
	}
}
