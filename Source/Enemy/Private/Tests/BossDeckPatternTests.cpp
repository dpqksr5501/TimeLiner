#if WITH_DEV_AUTOMATION_TESTS

#include "BossAI/BossDeckPatternComponent.h"
#include "Animation/AnimMontage.h"
#include "GAS/Ability/Boss/GA_BossChainSlashDash.h"
#include "BossAI/ShipBossEnemy.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSamuraiPassMontageTest, "ArtisticSW.Enemy.BossDeckPatterns.SamuraiPassMontage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSamuraiPassMontageTest::RunTest(const FString& Parameters)
{
	FDashSlashMontageConfig Base;
	Base.Montage = NewObject<UAnimMontage>();
	FChainSlashDashStepConfig Pass;
	TestTrue(TEXT("Unconfigured pass uses the base cut"), Pass.ResolveMontage(Base).Montage == Base.Montage);
	Pass.StepMontage = NewObject<UAnimMontage>();
	const auto Selected = Pass.ResolveMontage(Base);
	TestTrue(TEXT("Per-pass override is local"), Selected.Montage == Pass.StepMontage && Base.Montage != Selected.Montage);
	TestEqual(TEXT("Section contract is preserved"), Selected.AttackSectionName, Base.AttackSectionName);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossDeckPatternGeometryTest, "ArtisticSW.Enemy.BossDeckPatterns.GeometryAndOptIn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossDeckPatternGeometryTest::RunTest(const FString& Parameters)
{
	const FBossDeckPatternSettings Defaults;
	TestFalse(TEXT("Ordinary bosses do not opt in to any additional moves"),
		Defaults.bSamuraiGuard || Defaults.bSamuraiRing || Defaults.bRogueFeint
		|| Defaults.bRogueWake || Defaults.bGunnerSignal || Defaults.ShotsBeforeReload != 0);

	FDeckWalkLocation Floor;
	Floor.LocalFloor = FVector(400, -160, 705);
	const auto Ring = UBossDeckPatternComponent::MakeSamuraiCue(EBossDeckPattern::SamuraiRing, Floor);
	TestFalse(TEXT("Ring center is safe"), Ring.Contains(Floor.LocalFloor));
	TestTrue(TEXT("Ring inner and outer boundaries are active"),
		Ring.Contains(Floor.LocalFloor + FVector(Ring.InnerRadius, 0., 0.))
		&& Ring.Contains(Floor.LocalFloor + FVector(0., -Ring.OuterRadius, 0.)));
	TestFalse(TEXT("Beyond the ring is safe"), Ring.Contains(Floor.LocalFloor + FVector(Ring.OuterRadius + 1., 0., 0.)));

	auto Counter = UBossDeckPatternComponent::MakeSamuraiCue(EBossDeckPattern::SamuraiGuard, Floor);
	Counter.LocalDirection = FVector(0, -1, 0);
	TestFalse(TEXT("The guard itself cannot hit"), Counter.Contains(Floor.LocalFloor + FVector(0, -110, 0)));
	Counter.Pattern = EBossDeckPattern::SamuraiCounter;
	TestTrue(TEXT("Committed counter follows its local forward"), Counter.Contains(Floor.LocalFloor + FVector(0, -110, 0)));
	TestFalse(TEXT("Flanking the guard avoids the counter"),
		Counter.Contains(Floor.LocalFloor + FVector(110, -15, 0)) || Counter.Contains(Floor.LocalFloor + FVector(0, 110, 0)));

	FBossDeckPatternCue Lane;
	Lane.Pattern = EBossDeckPattern::GunnerSignal;
	Lane.LocalOrigin = Floor.LocalFloor;
	Lane.LocalDirection = FVector(0, 1, 0);
	Lane.InnerRadius = 26.f;
	Lane.OuterRadius = 900.f;
	TestTrue(TEXT("Support lane spans its marked width"), Lane.Contains(Floor.LocalFloor + FVector(-26, 100, 0)));
	TestFalse(TEXT("Stepping over the lane edge avoids the shot"),
		Lane.Contains(Floor.LocalFloor + FVector(-27, 100, 0)) || Lane.Contains(Floor.LocalFloor + FVector(0, 901, 0)));
	Lane.Pattern = EBossDeckPattern::RogueFeint;
	TestFalse(TEXT("A decoy has no hit region"), Lane.Contains(Floor.LocalFloor));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBossDeckPatternPresentationTest, "ArtisticSW.Enemy.BossDeckPatterns.Presentation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBossDeckPatternPresentationTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Path : {
		TEXT("/Game/GameplayAbilitySystem/Enemy/Balancing/T1/BP_T1Boss_Enemy.BP_T1Boss_Enemy_C"),
		TEXT("/Game/GameplayAbilitySystem/Enemy/Balancing/T2/T2_BP_ShipBoss_Rogue.T2_BP_ShipBoss_Rogue_C"),
		TEXT("/Game/GameplayAbilitySystem/Enemy/Balancing/T4/T4_BP_ShipBoss_Samurai.T4_BP_ShipBoss_Samurai_C") })
	{
		auto* Class = LoadClass<AShipBossEnemy>(nullptr, Path);
		if (!TestNotNull(Path, Class)) continue;
		const auto& Profile = Class->GetDefaultObject<AShipBossEnemy>()->DeckPatterns;
		TestNotNull(TEXT("Deck material assigned"), Profile.WarningMaterial.Get());
		if (TestNotNull(TEXT("Deck plane assigned"), Profile.WarningPlane.Get()))
			TestTrue(TEXT("UV plane has 100 cm sides"), Profile.WarningPlane->GetBounds().BoxExtent.Equals(FVector(50, 50, 0), 0.1));
		if (Class->GetName().Contains(TEXT("T1Boss")))
		{
			for (UAnimMontage* Pose : { Profile.SignalDrawMontage.Get(), Profile.SignalFireMontage.Get() })
			{
				if (!TestNotNull(TEXT("Signal gesture assigned"), Pose)) continue;
				TestTrue(TEXT("No gameplay events on support gesture"), Pose->Notifies.IsEmpty());
				TestTrue(TEXT("Draw and release overlap without a gap"), Pose->GetPlayLength() > 0.92f);
				for (const auto& Track : Pose->SlotAnimTracks)
					for (const auto& Segment : Track.AnimTrack.AnimSegments)
						TestTrue(TEXT("Support clip has no nested events"),
							Segment.GetAnimReference() && Segment.GetAnimReference()->Notifies.IsEmpty());
			}
		}
		if (Class->GetName().Contains(TEXT("Samurai")))
		{
			for (UAnimMontage* Pose : { Profile.GuardMontage.Get(), Profile.RingMontage.Get() })
			{
				if (!TestNotNull(TEXT("Samurai gesture assigned"), Pose)) continue;
				const int32 Strike = Pose->GetSectionIndex(TEXT("Strike"));
				TestTrue(TEXT("No hold rewind before the latest counter"),
					Strike != INDEX_NONE && Pose->GetAnimCompositeSection(Strike).GetTime() > 1.60f);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGunnerCommandCycleTest, "ArtisticSW.Enemy.BossDeckPatterns.GunnerCommand",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FGunnerCommandCycleTest::RunTest(const FString& Parameters)
{
	FBossDeckPatternSettings Profile;
	TestFalse(TEXT("Requires signal profile"), Profile.IsCommandPhase(10.f, 100.f));
	Profile.bGunnerSignal = true;
	TestFalse(TEXT("Opening"), Profile.IsCommandPhase(51.f, 100.f));
	TestTrue(TEXT("Inclusive threshold"), Profile.IsCommandPhase(50.f, 100.f));
	TestFalse(TEXT("Dead"), Profile.IsCommandPhase(0.f, 100.f));
	TestFalse(TEXT("Invalid maximum"), Profile.IsCommandPhase(1.f, 0.f));
	TestEqual(TEXT("Disabled reload"), Profile.ReloadInterval(true), 0);
	Profile.ShotsBeforeReload = 3;
	TestEqual(TEXT("Opening cadence"), Profile.ReloadInterval(false), 3);
	TestEqual(TEXT("Command cadence"), Profile.ReloadInterval(true), 2);
	Profile.ShotsBeforeReload = 1;
	TestEqual(TEXT("Single remains single"), Profile.ReloadInterval(true), 1);
	Profile.CommandPhaseHealth = 0.f;
	TestFalse(TEXT("Phase opt out"), Profile.IsCommandPhase(1.f, 100.f));
	return true;
}

#endif
