#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "BasePlayer.h"
#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GAS/Ability/GA_PlayerHitReaction.h"
#include "Movement/SWMoverMontageRootMove.h"
#include "Movement/SWMoverWalkingMode.h"
#include "MoverSimulationTypes.h"
#include "Serialization/BitReader.h"
#include "Serialization/BitWriter.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "SWCharacterMovementComponent.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPlayerHitReactionConfigurationTest,
	"ArtisticSW.GAS.HitReaction.PlayerConfiguration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerHitReactionConfigurationTest::RunTest(const FString& Parameters)
{
	const UClass* HitReactionClass = LoadObject<UClass>(
		nullptr,
		TEXT("/Game/GameplayAbilitySystem/Ability/GA_HitReact.GA_HitReact_C"));
	if (!TestNotNull(TEXT("Player HitReaction Blueprint class loads"), HitReactionClass))
	{
		return false;
	}

	TestEqual(
		TEXT("Player HitReaction Blueprint directly inherits the player-specific native ability"),
		HitReactionClass->GetSuperClass(),
		UGA_PlayerHitReaction::StaticClass());

	const UGA_PlayerHitReaction* HitReactionCDO =
		HitReactionClass->GetDefaultObject<UGA_PlayerHitReaction>();
	for (const FName MontagePropertyName :
		{ FName(TEXT("FrontHitReactionMontage")), FName(TEXT("BackHitReactionMontage")) })
	{
		const FObjectProperty* MontageProperty = FindFProperty<FObjectProperty>(
			HitReactionClass, MontagePropertyName);
		const UAnimMontage* Montage = MontageProperty && HitReactionCDO
			? Cast<UAnimMontage>(MontageProperty->GetObjectPropertyValue_InContainer(HitReactionCDO))
			: nullptr;
		if (TestNotNull(*FString::Printf(TEXT("%s is configured"), *MontagePropertyName.ToString()), Montage))
		{
			const FTransform RootMotion = Montage->ExtractRootMotionFromTrackRange(
				0.0f, Montage->GetPlayLength(), FAnimExtractContext());
			AddInfo(FString::Printf(TEXT("%s root motion translation: %s"),
				*MontagePropertyName.ToString(), *RootMotion.GetTranslation().ToCompactString()));
		}
	}

	for (const auto Side : { EBaseHitReactionDirection::Left, EBaseHitReactionDirection::Right })
	{
		const FName Key(Side == EBaseHitReactionDirection::Left ? TEXT("LeftHitReactionMontage") : TEXT("RightHitReactionMontage"));
		const auto* Property = FindFProperty<FObjectProperty>(HitReactionClass, Key);
		if (!Property || !HitReactionCDO) return false;
		const auto* Authored = Cast<UAnimMontage>(Property->GetObjectPropertyValue_InContainer(HitReactionCDO));
		const auto* Resolved = HitReactionCDO->GetHitReactionMontage(Side);
		TestTrue(TEXT("Side hit uses an authored clip first, otherwise the player's flinch"),
			Resolved && Resolved == (Authored ? Authored : HitReactionCDO->GetHitReactionMontage(EBaseHitReactionDirection::Front)));
	}

	const FTransform AuthoredRootMotion(
		FQuat(FVector::UpVector, FMath::DegreesToRadians(5.0f)),
		FVector(30.0f, 40.0f, 7.0f));
	const FTransform RedirectedRootMotion =
		USWCharacterMovementComponent::RedirectRootMotionTranslation(
			AuthoredRootMotion, FVector(-2.0f, 0.0f, 1.0f));
	TestEqual(TEXT("Hit reaction keeps the authored horizontal root-motion distance"),
		static_cast<float>(RedirectedRootMotion.GetTranslation().Size2D()), 50.0f);
	TestEqual(TEXT("Hit reaction redirects root motion away from the damage source"),
		static_cast<float>(RedirectedRootMotion.GetTranslation().X), -50.0f);
	TestEqual(TEXT("Hit reaction preserves authored vertical root motion"),
		static_cast<float>(RedirectedRootMotion.GetTranslation().Z), 7.0f);
	TestTrue(TEXT("Hit reaction preserves authored root-motion rotation"),
		RedirectedRootMotion.GetRotation().Equals(AuthoredRootMotion.GetRotation()));

	USWCharacterMovementComponent* MovementComponent =
		NewObject<USWCharacterMovementComponent>();
	MovementComponent->BeginHitReactionRootMotion(FVector(3.0f, 4.0f, 12.0f));
	TestTrue(TEXT("Hit reaction root-motion redirection becomes active"),
		MovementComponent->IsRedirectingHitReactionRootMotion());
	TestTrue(TEXT("Hit reaction root-motion direction is horizontal and normalized"),
		MovementComponent->GetHitReactionRootMotionDirection().Equals(FVector(0.6f, 0.8f, 0.0f)));
	MovementComponent->EndHitReactionRootMotion();
	TestFalse(TEXT("Hit reaction root-motion redirection is cleared when the ability ends"),
		MovementComponent->IsRedirectingHitReactionRootMotion());

	const FFloatProperty* FallbackStrengthProperty = FindFProperty<FFloatProperty>(
		HitReactionClass, TEXT("FallbackRootMotionStrength"));
	const FFloatProperty* FallbackDurationProperty = FindFProperty<FFloatProperty>(
		HitReactionClass, TEXT("FallbackRootMotionDuration"));
	TestTrue(TEXT("Montages without authored root motion receive a fallback push"),
		FallbackStrengthProperty && FallbackDurationProperty && HitReactionCDO
		&& FallbackStrengthProperty->GetPropertyValue_InContainer(HitReactionCDO) > 0.0f
		&& FallbackDurationProperty->GetPropertyValue_InContainer(HitReactionCDO) > 0.0f);

	for (const TCHAR* PlayerPath : {
		TEXT("/Game/Blueprints/Player/BP_Player_Man.BP_Player_Man_C"),
		TEXT("/Game/Blueprints/Player/BP_Player_Woman.BP_Player_Woman_C") })
	{
		const UClass* PlayerClass = LoadObject<UClass>(nullptr, PlayerPath);
		if (!TestNotNull(PlayerPath, PlayerClass))
		{
			continue;
		}

		const ABasePlayer* PlayerCDO = PlayerClass->GetDefaultObject<ABasePlayer>();
		if (!TestNotNull(TEXT("Player Blueprint CDO exists"), PlayerCDO))
		{
			continue;
		}

		const bool bGrantsHitReaction = PlayerCDO->DefaultGrantedAbilities.ContainsByPredicate(
			[HitReactionClass](const TSubclassOf<UGameplayAbility>& GrantedAbility)
			{
				return GrantedAbility.Get() == HitReactionClass;
			});
		TestTrue(TEXT("Player grants its HitReaction ability when possessed"), bGrantsHitReaction);
		const UClass* AnimClass = PlayerCDO->GetMesh()->GetAnimClass();
		if (TestNotNull(TEXT("Player configures an AnimBP"), AnimClass))
		{
			TestEqual(TEXT("Player AnimBP uses networked montage root motion"),
				AnimClass->GetDefaultObject<UAnimInstance>()->RootMotionMode.GetValue(),
				ERootMotionMode::RootMotionFromMontagesOnly);
		}
	}

	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPlayerHitReactionPushNetSerializeTest,
	"ArtisticSW.GAS.HitReaction.PushNetSerialize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerHitReactionPushNetSerializeTest::RunTest(const FString& Parameters)
{
	FSWMoverHitReactionPush Sender;
	Sender.Velocity = FVector(270.f, -360.f, 0.f);
	Sender.DurationMs = 220.f;
	Sender.MixMode = EMoveMixMode::OverrideVelocity;

	const auto CheckFinishVelocity = [this](const FString& Label, const FSWMoverHitReactionPush& Push)
	{
		TestEqual(Label + TEXT(" finish mode"), Push.FinishVelocitySettings.FinishVelocityMode,
			ELayeredMoveFinishVelocityMode::ClampVelocity);
		TestEqual(Label + TEXT(" speed limit"), Push.FinishVelocitySettings.ClampVelocity, 120.f);
	};
	CheckFinishVelocity(TEXT("Sender before save"), Sender);

	// LinearVelocity serializes the MagnitudeOverTime object reference even when null.
	TArray<uint8> Bytes;
	{
		FMemoryWriter Writer(Bytes);
		FObjectAndNameAsStringProxyArchive Save(Writer, false);
		Sender.NetSerialize(Save);
		if (!TestFalse(TEXT("Push saves without errors"), Save.IsError()))
		{
			return false;
		}
	}
	CheckFinishVelocity(TEXT("Sender after save"), Sender);

	const auto CheckReceiver = [&](const FString& Label, FSWMoverHitReactionPush& Receiver)
	{
		FMemoryReader Reader(Bytes);
		FObjectAndNameAsStringProxyArchive Load(Reader, false);
		Receiver.NetSerialize(Load);
		TestFalse(Label + TEXT(" loads without errors"), Load.IsError());
		TestTrue(Label + TEXT(" consumes the entire push"), Reader.AtEnd());
		TestEqual(Label + TEXT(" mix mode"), Receiver.MixMode, EMoveMixMode::OverrideVelocity);
		TestEqual(Label + TEXT(" duration (ms)"), Receiver.DurationMs, 220.f);
		TestEqual(Label + TEXT(" velocity"), Receiver.Velocity, Sender.Velocity);
		CheckFinishVelocity(Label, Receiver);
	};

	FSWMoverHitReactionPush Fresh;
	CheckReceiver(TEXT("Fresh receiver"), Fresh);

	FSWMoverHitReactionPush Reused;
	Reused.FinishVelocitySettings.FinishVelocityMode = ELayeredMoveFinishVelocityMode::SetVelocity;
	Reused.FinishVelocitySettings.ClampVelocity = 999.f;
	CheckReceiver(TEXT("Reused receiver"), Reused);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FPlayerHitReactionPushWalkingResimTest,
	"ArtisticSW.GAS.HitReaction.PushWalkingResim",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerHitReactionPushWalkingResimTest::RunTest(const FString& Parameters)
{
	const auto* Spring = FindObjectSafe<UScriptStruct>(nullptr, TEXT("/Script/Mover.SmoothWalkingState"));
	if (!TestNotNull(TEXT("Mover exposes the walking spring type"), Spring))
	{
		return false;
	}

	FMoverTimeStep Step;
	Step.bIsResimulating = true;
	Step.bIsFirstResimFrame = true;
	FMoverSyncState Sync;
	Sync.MovementMode = DefaultModeNames::Walking;
	Sync.SyncStateCollection.FindOrAddDataByType(Spring);
	auto ShouldRestore = [&Step, &Sync](bool bTravel = false, bool bFound = false)
	{
		return SWPlayerLocomotion::ShouldRestorePushWalking(Step, Sync, bTravel, bFound);
	};
	TestFalse(TEXT("Ordinary walking"), ShouldRestore());
	auto Push = MakeShared<FSWMoverHitReactionPush>();
	Push->DurationMs = 220.f;
	Sync.LayeredMoves.QueueLayeredMove(Push);
	TestFalse(TEXT("Queued push"), ShouldRestore());
	Sync.LayeredMoves.GenerateActiveMoves(Step, nullptr, nullptr);
	TestTrue(TEXT("Active push with a restored spring and missing marker"), ShouldRestore());
	{
		auto* Deck = NewObject<UBoxComponent>();
		Sync.SyncStateCollection.FindOrAddMutableDataByType<FMoverDefaultSyncState>().SetMovementBase(Deck);
		FMoverSyncState Idle;
		Idle.MovementMode = DefaultModeNames::Walking;
		Idle.SyncStateCollection.FindOrAddDataByType(Spring);
		auto& Default = Idle.SyncStateCollection.FindOrAddMutableDataByType<FMoverDefaultSyncState>();
		TestEqual(TEXT("Detached base"), int32(FSWMoverGaitState::NextPushDecaySteps(Sync, Idle, true)), 0);
		Default.SetMovementBase(Deck);
		auto& History = Idle.SyncStateCollection.FindOrAddMutableDataByType<FSWMoverGaitState>();
		History.PushDecaySteps = FSWMoverGaitState::NextPushDecaySteps(Sync, Idle, true);
		TestEqual(TEXT("Push exit"), int32(History.PushDecaySteps), 10);
		TestTrue(TEXT("First idle replay"), SWPlayerLocomotion::ShouldRestorePushWalking(Step, Idle, false, false));
		TestFalse(TEXT("Travel overrides history"), SWPlayerLocomotion::ShouldRestorePushWalking(Step, Idle, true, false));
		TestEqual(TEXT("Travel clears history"), int32(FSWMoverGaitState::NextPushDecaySteps(Idle, Idle, false)), 0);
		FBitWriter Writer(8);
		bool bSuccess = false;
		TestTrue(TEXT("Save history"), History.NetSerialize(Writer, nullptr, bSuccess) && bSuccess);
		TestEqual(TEXT("Gaits and decay fit one byte"), Writer.GetNumBits(), int64(8));
		FBitReader Reader(Writer.GetData(), Writer.GetNumBits());
		FSWMoverGaitState Received;
		TestTrue(TEXT("History disagreement reconciles"), Received.ShouldReconcile(History));
		TestTrue(TEXT("Read history"), Received.NetSerialize(Reader, nullptr, bSuccess) && bSuccess);
		TestFalse(TEXT("History matches"), Received.ShouldReconcile(History));
		History.PushDecaySteps = Received.PushDecaySteps;
		for (int32 Offset = 1; Offset <= 10; ++Offset)
		{
			TestEqual(FString::Printf(TEXT("Remaining at +%d"), Offset), int32(History.PushDecaySteps), 11 - Offset);
			TestTrue(FString::Printf(TEXT("Idle replay at +%d"), Offset),
				SWPlayerLocomotion::ShouldRestorePushWalking(Step, Idle, false, false));
			History.PushDecaySteps = FSWMoverGaitState::NextPushDecaySteps(Idle, Idle, true);
		}
		TestEqual(TEXT("Consumed at end of +10"), int32(History.PushDecaySteps), 0);
		TestFalse(TEXT("Expired history"), SWPlayerLocomotion::ShouldRestorePushWalking(Step, Idle, false, false));
		uint8 Invalid = 11 << 4;
		FBitReader InvalidReader(&Invalid, 8);
		TestFalse(TEXT("Reject history beyond ten steps"), Received.NetSerialize(InvalidReader, nullptr, bSuccess));
	}
	TestFalse(TEXT("Existing marker, including an explicit false"), ShouldRestore(false, true));
	TestFalse(TEXT("Travel input"), ShouldRestore(true));
	Step.bIsFirstResimFrame = false;
	TestFalse(TEXT("Later replay frame"), ShouldRestore());
	Step.bIsFirstResimFrame = true;
	Step.bIsResimulating = false;
	TestFalse(TEXT("Forward simulation"), ShouldRestore());
	Step.bIsResimulating = true;
	Sync.MovementMode = DefaultModeNames::Falling;
	TestFalse(TEXT("Falling"), ShouldRestore());
	Sync.MovementMode = DefaultModeNames::Walking;
	Sync.SyncStateCollection.RemoveDataByType(Spring);
	TestFalse(TEXT("Missing spring"), ShouldRestore());
	Sync.SyncStateCollection.FindOrAddDataByType(Spring);
	Sync.LayeredMoves.QueueLayeredMove(MakeShared<FSWMoverMontageRootMove>());
	Sync.LayeredMoves.GenerateActiveMoves(Step, nullptr, nullptr);
	TestFalse(TEXT("Concurrent animation root motion"), ShouldRestore());
	return !HasAnyErrors();
}

#endif
