#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Skills/Abilities/GA_Bombardment.h"
#include "AbilitySystemComponent.h"
#include "BaseAttributeSet.h"
#include "BaseGameplayTags.h"
#include "BasePlayer.h"
#include "BasePlayerState.h"
#include "Bombardment.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "BasePlayerController.h"
#include "Inventory/InventoryComponent.h"
#include "PlayerLifeTestWorld.h"
#include "Ship.h"
#include "Skills/PlayerSkillComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBombardmentAbilityConfigurationTest,
	"ArtisticSW.Bombardment.GameplayAbilityConfiguration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBombardmentAbilityConfigurationTest::RunTest(const FString& Parameters)
{
	const UGA_Bombardment* Ability = GetDefault<UGA_Bombardment>();
	TestNotNull(TEXT("Bombardment GA CDO exists"), Ability);
	TestTrue(TEXT("Bombardment GA owns its activation tag"),
		Ability->GetAssetTags().HasTagExact(GameplayAbility_Skill_Bombardment));
	TestTrue(TEXT("Bombardment GA has an execution actor class"),
		Ability->BombardmentClass != nullptr);

	const ABasePlayer* Player = GetDefault<ABasePlayer>();
	TestTrue(TEXT("Player grants Bombardment by default"), Player->bGrantBombardmentAbility);
	TestTrue(TEXT("Player default Bombardment class is the native GA"),
		Player->BombardmentAbilityClass == UGA_Bombardment::StaticClass());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBombardmentShipModeIntegrationTest,
	"ArtisticSW.Bombardment.GameplayAbilityShipIntegration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBombardmentShipModeIntegrationTest::RunTest(const FString& Parameters)
{

	PlayerLifeTests::FWorld Fixture;
	UWorld* World = Fixture.World.Get();
	if (!TestNotNull(TEXT("Transient game world is created"), World))
	{
		return false;
	}
	const auto Life = Fixture.SpawnLife();
	ABasePlayerState* PlayerState = Life.State;
	ABasePlayerController* PlayerController = Life.Controller;
	ABasePlayer* Player = Life.Player;
	AShip* Ship = World->SpawnActor<AShip>();
	if (!TestNotNull(TEXT("PlayerState is spawned"), PlayerState)
		|| !TestNotNull(TEXT("PlayerController is spawned"), PlayerController)
		|| !TestNotNull(TEXT("Player is spawned"), Player)
		|| !TestNotNull(TEXT("Ship is spawned"), Ship))
	{
		return false;
	}

	UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();
	if (!TestNotNull(TEXT("Player ASC is initialized by possession"), ASC))
	{
		return false;
	}

	AddExpectedMessagePlain(FString::Printf(TEXT("No walkable ShipDeck found below HelmSeatPoint on %s;"), *Ship->GetName()),
		ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
	Ship->Board(Player);
	Ship->SetPlayerState(PlayerState);
	TestTrue(TEXT("Player controller possesses the ship"), Ship->IsPlayerControlled());
	TestTrue(TEXT("Ship tracks the riding player"), Ship->GetRidingPlayer() == Player);

	FGameplayTagContainer AbilityTags(GameplayAbility_Skill_Bombardment);
	UPlayerSkillComponent* SkillComponent = PlayerState->GetPlayerSkillComponent();
	if (!TestNotNull(TEXT("Player skill component exists"), SkillComponent)) return false;
	TestFalse(TEXT("Locked Bombardment cannot activate"),
		ASC->TryActivateAbilitiesByTag(AbilityTags, true));
	TestTrue(TEXT("Bombardment is unlocked for the targeting test"),
		SkillComponent && SkillComponent->UnlockSkill(GameplayAbility_Skill_Bombardment));
	const FGameplayTag BombardmentCost = SkillComponent->GetUsageMaterialTag(GameplayAbility_Skill_Bombardment);
	TestEqual(TEXT("One Bombardment material is added"),
		Player->GetInventoryComponent()->AddItem(BombardmentCost, 1), 1);
	TestTrue(TEXT("Helming preserves the living player's skill permission"), Player->CanUseSkill(GameplayAbility_Skill_Bombardment));
	TestTrue(TEXT("Helming preserves the character ASC avatar"), ASC->GetAvatarActor() == Player);
	TestTrue(TEXT("Bombardment GA activates by ability tag"),
		ASC->TryActivateAbilitiesByTag(AbilityTags, true));
	TestTrue(TEXT("GA activation enters ship targeting mode"), Ship->IsBombardmentTargeting());

	ASC->CancelAbilities(&AbilityTags);
	TestFalse(TEXT("Cancelling the GA exits ship targeting mode"), Ship->IsBombardmentTargeting());

	return true;
}

#endif
