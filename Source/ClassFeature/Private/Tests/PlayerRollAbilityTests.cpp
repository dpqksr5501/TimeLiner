#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Abilities/GameplayAbility.h"
#include "BaseGameplayTags.h"
#include "GAS/Ability/GA_PlayerRoll.h"
#include "Movement/SWPlayerLocomotion.h"
#include "Roll/RollTypes.h"
#include "UObject/UnrealType.h"

namespace PlayerRollAbilityTests
{
	const FGameplayTagContainer* GetTagContainerProperty(
		const UGameplayAbility* Ability,
		const FName PropertyName)
	{
		const FStructProperty* Property = FindFProperty<FStructProperty>(
			UGameplayAbility::StaticClass(),
			PropertyName);
		return Property && Ability
			? Property->ContainerPtrToValuePtr<FGameplayTagContainer>(Ability)
			: nullptr;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPlayerRollAbilityPolicyTest,
	"ArtisticSW.GAS.Roll.AbilityPolicy",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerRollAbilityPolicyTest::RunTest(const FString& Parameters)
{
	const UGA_PlayerRoll* Ability = GetDefault<UGA_PlayerRoll>();
	if (!TestNotNull(TEXT("Native player roll CDO exists"), Ability))
	{
		return false;
	}

	TestTrue(TEXT("Roll has its identifying asset tag"),
		Ability->GetAssetTags().HasTagExact(GameplayAbility_Player_Roll));
	TestEqual(TEXT("Roll input uses the default C-key tag hierarchy"),
		Key_Default_C.GetTag().GetTagName(), FName(TEXT("Key.Default.C")));
	TestEqual(TEXT("Roll recovery uses a stable gameplay event contract"),
		Event_Ability_Roll_Recovery.GetTag().GetTagName(),
		FName(TEXT("Event.Ability.Roll.Recovery")));
	TestTrue(TEXT("Roll can be interrupted by confirmed hit reactions"),
		Ability->GetAssetTags().HasTagExact(GameplayAbility_InterruptibleByHit));
	TestEqual(TEXT("Roll keeps one ability instance per avatar"),
		Ability->GetInstancingPolicy(), EGameplayAbilityInstancingPolicy::InstancedPerActor);
	TestEqual(TEXT("Roll is locally predicted"),
		Ability->GetNetExecutionPolicy(), EGameplayAbilityNetExecutionPolicy::LocalPredicted);

	const FGameplayTagContainer* OwnedTags = PlayerRollAbilityTests::GetTagContainerProperty(
		Ability, TEXT("ActivationOwnedTags"));
	const FGameplayTagContainer* BlockedTags = PlayerRollAbilityTests::GetTagContainerProperty(
		Ability, TEXT("ActivationBlockedTags"));
	const FGameplayTagContainer* BlockAbilityTags = PlayerRollAbilityTests::GetTagContainerProperty(
		Ability, TEXT("BlockAbilitiesWithTag"));

	TestTrue(TEXT("Roll owns State.Rolling for its full ability lifetime"),
		OwnedTags && OwnedTags->HasTagExact(State_Rolling));
	TestTrue(TEXT("Dead actors cannot roll"),
		BlockedTags && BlockedTags->HasTagExact(State_Dead));
	TestTrue(TEXT("Damaged actors cannot start a roll"),
		BlockedTags && BlockedTags->HasTagExact(State_Damaged));
	TestTrue(TEXT("Roll cannot retrigger while already rolling"),
		BlockedTags && BlockedTags->HasTagExact(State_Rolling));
	TestTrue(TEXT("Interruptible attacks are blocked while rolling"),
		BlockAbilityTags && BlockAbilityTags->HasTagExact(GameplayAbility_InterruptibleByHit));

	const FRollIntent DefaultIntent;
	TestTrue(TEXT("Roll intent has a deterministic forward fallback"),
		DefaultIntent.WorldDirection.Equals(FVector::ForwardVector));
	TestFalse(TEXT("Default roll intent does not claim movement input"),
		DefaultIntent.bHasMovementInput);

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPlayerRollDirectionResolverTest,
	"ArtisticSW.GAS.Roll.DirectionalInputResolution",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerRollDirectionResolverTest::RunTest(const FString& Parameters)
{
	auto CheckDirection = [this](
		const TCHAR* Label,
		const FRotator& ControlRot,
		const FVector2D& Axes,
		const FRotator& ActorRot,
		float ExpectedYaw,
		bool bExpectedHasInput)
	{
		bool bHasInput = !bExpectedHasInput;
		const FVector Dir = SWPlayerLocomotion::ResolveDirectionalMoveWorld(ControlRot, Axes, ActorRot, bHasInput);
		TestEqual(FString::Printf(TEXT("%s hasInput"), Label), bHasInput, bExpectedHasInput);
		const float DeltaYaw = FMath::Abs(FMath::FindDeltaAngleDegrees(Dir.Rotation().Yaw, ExpectedYaw));
		TestTrue(FString::Printf(TEXT("%s yaw (actual=%.2f expected=%.2f)"), Label, Dir.Rotation().Yaw, ExpectedYaw),
			DeltaYaw < 0.1f);
	};

	const FRotator CamZero(0., 0., 0.);
	const FRotator ActorZero(0., 0., 0.);
	CheckDirection(TEXT("W forward"), CamZero, FVector2D(0., 1.), ActorZero, 0.f, true);
	CheckDirection(TEXT("S backward"), CamZero, FVector2D(0., -1.), ActorZero, 180.f, true);
	CheckDirection(TEXT("D right"), CamZero, FVector2D(1., 0.), ActorZero, 90.f, true);
	CheckDirection(TEXT("A left"), CamZero, FVector2D(-1., 0.), ActorZero, -90.f, true);
	CheckDirection(TEXT("W+D diagonal"), CamZero, FVector2D(1., 1.).GetSafeNormal(), ActorZero, 45.f, true);
	CheckDirection(TEXT("S+A diagonal"), CamZero, FVector2D(-1., -1.).GetSafeNormal(), ActorZero, -135.f, true);
	CheckDirection(TEXT("Rotated camera Yaw=90 + D"), FRotator(0., 90., 0.), FVector2D(1., 0.), ActorZero, 180.f, true);
	CheckDirection(TEXT("Zero input fallback"), CamZero, FVector2D::ZeroVector, FRotator(0., 135., 0.), 135.f, false);

	constexpr double Dt = 1.0 / 60.0;
	TestTrue(TEXT("180-deg roll turn clamps to RollMaxTurnRateDegPerSec"),
		FMath::IsNearlyEqual(FMath::Abs(SWPlayerLocomotion::ComputeRollTurnYawRate(0., 180., Dt)),
			SWPlayerLocomotion::RollMaxTurnRateDegPerSec, 0.01));
	TestTrue(TEXT("Small 10-deg roll turn reaches exact step rate without overshoot"),
		FMath::IsNearlyEqual(SWPlayerLocomotion::ComputeRollTurnYawRate(0., 10., Dt), 600.0, 0.01));
	TestTrue(TEXT("Zero delta roll turn returns zero rate"),
		FMath::IsNearlyZero(SWPlayerLocomotion::ComputeRollTurnYawRate(45., 45., Dt), 0.01));

	return !HasAnyErrors();
}

#endif
