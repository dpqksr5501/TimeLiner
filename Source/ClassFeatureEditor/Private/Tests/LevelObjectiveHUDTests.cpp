#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "BasePlayer.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Ship.h"
#include "Cannon.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "SinglePlayer/SWSinglePlayerSubsystem.h"
#include "UI/PlayerHUDWidget.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FLevelObjectiveHUDTest, "ArtisticSW.SinglePlayer.LevelObjectiveHUD",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FLevelObjectiveHUDTest::RunTest(const FString& Parameters)
{
	UClass* HUDClass = LoadClass<UPlayerHUDWidget>(nullptr,
		TEXT("/Game/Blueprints/02_UI/UI_HUD/WBP_PlayerHUD.WBP_PlayerHUD_C"));
	if (!TestNotNull(TEXT("Player HUD Blueprint"), HUDClass)) return false;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	ON_SCOPE_EXIT { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); };
	auto* Run = World->GetSubsystem<USWSinglePlayerSubsystem>();
	auto* HUD = CreateWidget<UPlayerHUDWidget>(World, HUDClass);
	auto* Player = World->SpawnActor<ABasePlayer>();
	if (!TestNotNull(TEXT("Run"), Run) || !TestNotNull(TEXT("HUD"), HUD)
		|| !TestNotNull(TEXT("Player"), Player)) return false;

	UWidget* Panel = HUD->GetWidgetFromName(TEXT("LevelObjectivePanel"));
	auto* First = HUD->GetObjectiveRow(0);
	if (!TestNotNull(TEXT("First objective entry"), First) ||
		!TestNotNull(TEXT("Third objective entry"), HUD->GetObjectiveRow(2))) return false;
	auto* Body = Cast<UTextBlock>(First->GetWidgetFromName(TEXT("LevelObjectiveText")));
	auto* LevelProperty = FindFProperty<FSoftObjectProperty>(HUDClass, TEXT("ObjectiveLevel"));
	if (!TestNotNull(TEXT("Designer panel"), Panel) || !TestNotNull(TEXT("Designer text"), Body)
		|| !TestNotNull(TEXT("Level property"), LevelProperty)) return false;
	auto* Slot = Cast<UCanvasPanelSlot>(Panel->Slot);
	if (!TestNotNull(TEXT("Editable Canvas slot"), Slot)) return false;
	auto& Level = *LevelProperty->ContainerPtrToValuePtr<TSoftObjectPtr<UWorld>>(HUD);
	if (!TestTrue(TEXT("Designer definitions"), HUD->ObjectiveDefinitions.Num() >= 3)) return false;
	TestFalse(TEXT("Designer body is populated"), HUD->ObjectiveDefinitions[0].Text.IsEmptyOrWhitespace());
	TestEqual(TEXT("Objective targets the configured single-player level"), Level.ToSoftObjectPath(),
		GetDefault<USWSinglePlayerSettings>()->SinglePlayerLevel.ToSoftObjectPath());

	// Edit just this instance to simulate a Designer change and a matching transient world.
	const FVector2D Position(81, 14);
	Slot->SetPosition(Position);
	HUD->ObjectiveDefinitions[0].Text = FText::FromString(TEXT("테스트 목표"));
	HUD->ObjectiveStyle.TextSize = 21;
	const auto Target = Level;
	Level = World;
	HUD->SetInventoryVisible(false);
	HUD->InitializeForPlayer(Player);
	TestEqual(TEXT("Normal world hides objective"), Panel->GetVisibility(), ESlateVisibility::Collapsed);
	{
		TGuardValue<TEnumAsByte<EWorldType::Type>> Preview(World->WorldType, EWorldType::PIE);
		HUD->RefreshLevelObjective();
		TestEqual(TEXT("Direct PIE previews the objective"), Panel->GetVisibility(), ESlateVisibility::HitTestInvisible);
		TestNull(TEXT("Preview does not start a single-player run"), USWSinglePlayerSubsystem::GetActive(World));
		HUD->SetInventoryVisible(true);
		TestEqual(TEXT("PIE inventory hides objective"), Panel->GetVisibility(), ESlateVisibility::Collapsed);
		HUD->SetInventoryVisible(false);
		TestEqual(TEXT("PIE restores the objective"), Panel->GetVisibility(), ESlateVisibility::HitTestInvisible);
		TestEqual(TEXT("PIE preserves Designer position"), Slot->GetPosition(), Position);
		TestEqual(TEXT("PIE preserves Designer font"), Body->GetFont().Size, 21.f);
		Level = Target;
		HUD->RefreshLevelObjective();
		TestEqual(TEXT("Other PIE maps hide objective"), Panel->GetVisibility(), ESlateVisibility::Collapsed);
	}
	Run->BeginRun();
	HUD->RefreshLevelObjective();
	TestEqual(TEXT("Wrong map hides objective"), Panel->GetVisibility(), ESlateVisibility::Collapsed);
	Level = World;
	HUD->RefreshLevelObjective();
	TestEqual(TEXT("Playing shows without input"), Panel->GetVisibility(), ESlateVisibility::HitTestInvisible);
	HUD->SetInventoryVisible(true);
	TestEqual(TEXT("Inventory hides objective"), Panel->GetVisibility(), ESlateVisibility::Collapsed);
	HUD->SetInventoryVisible(false);
	HUD->InitializeForPlayer(Player);
	TestEqual(TEXT("Rebind restores objective"), Panel->GetVisibility(), ESlateVisibility::HitTestInvisible);
	TestEqual(TEXT("Rebind preserves position"), Slot->GetPosition(), Position);
	TestEqual(TEXT("Rebind preserves font size"), Body->GetFont().Size, 21.f);
	TestEqual(TEXT("Rebind preserves text"), Body->GetText().ToString(), FString(TEXT("테스트 목표")));
	const auto Finish = [HUD]() { HUD->TickObjectiveRows(2.f); };
	Finish();
	TestEqual(TEXT("Two initial objectives"), HUD->DisplayedObjectives.Num(), 2);
	HUD->UpdateObjectivePawn(GetMutableDefault<ACannon>());
	TestTrue(TEXT("Cannon control checks once"), HUD->CheckingObjectives.Contains(TEXT("ControlCannon")));
	Finish();
	TestTrue(TEXT("Only the cannon prompt"), HUD->DisplayedObjectives == TArray<FName>{TEXT("FireCannon")});
	HUD->UpdateObjectivePawn(Player);
	TestTrue(TEXT("Only uncompleted general items return"), HUD->DisplayedObjectives == TArray<FName>{TEXT("PilotShip")});
	HUD->UpdateObjectivePawn(GetMutableDefault<ACannon>());
	TestTrue(TEXT("Remount restores undone prompt"), HUD->DisplayedObjectives.Contains(TEXT("FireCannon")));
	HUD->NotifyObjectiveEvent(ESWObjectiveEvent::CannonFire);
	Finish();
	TestEqual(TEXT("Finished cannon view stays empty"), Panel->GetVisibility(), ESlateVisibility::Collapsed);
	HUD->UpdateObjectivePawn(Player);
	HUD->UpdateObjectivePawn(GetMutableDefault<AShip>());
	Finish();
	TestEqual(TEXT("No empty panel"), Panel->GetVisibility(), ESlateVisibility::Collapsed);
	TestFalse(TEXT("Cannot replay completion"), HUD->CompleteObjective(TEXT("PilotShip")));
	TestFalse(TEXT("Cannot re-add completed objective"), HUD->AddObjective(TEXT("FireCannon")));

	for (const FName Id : {FName("A"), FName("B"), FName("C"), FName("D")})
	{
		HUD->ObjectiveDefinitions.Add({Id, FText::FromName(Id), ESWObjectiveEvent::Manual, false, false});
		TestTrue(TEXT("Explicit add"), HUD->AddObjective(Id));
		TestFalse(TEXT("Duplicate is ignored"), HUD->AddObjective(Id));
	}
	TestTrue(TEXT("Newest three in order"), HUD->DisplayedObjectives == TArray<FName>{TEXT("D"), TEXT("C"), TEXT("B")});
	TestTrue(TEXT("Third row grows above the original pair"), HUD->ObjectiveList->GetRenderTransform().Translation.Y < 0);
	TestFalse(TEXT("Eviction is not completion"), HUD->GetProgress().Completed.Contains(TEXT("A")));
	HUD->CompleteObjective(TEXT("C"));
	HUD->AddObjective(TEXT("A"));
	TestEqual(TEXT("No fourth slot while checking"), HUD->DisplayedObjectives.Num(), 3);
	Finish();
	TestTrue(TEXT("Pending changes applied"), HUD->DisplayedObjectives == TArray<FName>{TEXT("A"), TEXT("D"), TEXT("B")});
	HUD->GetProgress() = FSWObjectiveProgress();
	HUD->RefreshLevelObjective();
	TestEqual(TEXT("Original pair returns to its anchor"), HUD->ObjectiveList->GetRenderTransform().Translation.Y, 0.0);
	HUD->UpdateObjectivePawn(GetMutableDefault<ACannon>());
	TestTrue(TEXT("Record hidden completion during switch"), HUD->CompleteObjective(TEXT("PilotShip")));
	TestEqual(TEXT("Hidden row stays hidden during switch"), First->GetVisibility(), ESlateVisibility::Hidden);
	Finish();
	HUD->UpdateObjectivePawn(Player);
	TestEqual(TEXT("Hidden completed row stays gone"), Panel->GetVisibility(), ESlateVisibility::Collapsed);
	HUD->GetProgress() = FSWObjectiveProgress();
	HUD->RefreshLevelObjective();
	HUD->UpdateObjectivePawn(GetMutableDefault<ACannon>());
	HUD->NotifyObjectiveEvent(ESWObjectiveEvent::CannonFire);
	Finish();
	TestTrue(TEXT("Quick success is queued"), HUD->CheckingObjectives.Contains(TEXT("FireCannon")));
	HUD->UpdateObjectivePawn(Player);
	Finish();
	TestTrue(TEXT("Leaving cancels stale animations"), HUD->DisplayedObjectives == TArray<FName>{TEXT("PilotShip")});
	HUD->ObjectiveDefinitions = {{TEXT("Empty"), FText::GetEmpty()}};
	AddExpectedError(TEXT("skipped empty or duplicate objective"), EAutomationExpectedErrorFlags::Contains, 1);
	HUD->GetProgress() = FSWObjectiveProgress();
	HUD->RefreshLevelObjective();
	TestEqual(TEXT("Empty Designer text hides panel"), Panel->GetVisibility(), ESlateVisibility::Collapsed);
	return true;
}

#endif
