#include "Movement/SWPlayerLocomotion.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Animation/AnimSequence.h"
#include "Animation/SWGroundLocomotionLibrary.h"
#include "Components/BoxComponent.h"
#include "Misc/AutomationTest.h"
#include "Movement/SWMoverWalkingMode.h"
#include "MoveLibrary/FloorQueryUtils.h"
#include "Serialization/BitReader.h"
#include "Serialization/BitWriter.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSWDeckLiftVerificationTest, "ArtisticSW.Player.Mover.DeckLiftVerification",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSWDeckLiftVerificationTest::RunTest(const FString& Parameters)
{
	FFloorCheckResult Floor;
	Floor.bBlockingHit = Floor.bWalkableFloor = true;
	Floor.HitResult.Component = NewObject<UBoxComponent>();
	FHitResult Center;
	auto Verify = [&](float SweepDepth)
	{
		return SWPlayerLocomotion::VerifiedDeckLiftDepth(Floor, SweepDepth, 92.f, Center,
			FVector::ZeroVector, FVector::UpVector, 0.71f);
	};
	TestEqual(TEXT("Sweep retains its depth without a center hit"), Verify(6.f), 6.f);
	TestEqual(TEXT("Sweep at clearance limit"), Verify(2.4f), 0.f);
	TestEqual(TEXT("Sweep at half height"), Verify(92.f), 0.f);
	Floor.bLineTrace = true;
	TestEqual(TEXT("Missing center hit"), Verify(82.295f), 0.f);
	Center.Component = Floor.HitResult.Component;
	Center.bBlockingHit = true;
	Center.ImpactNormal = FVector::UpVector;
	Center.ImpactPoint = FVector(0., 0., -2.476);
	TestEqual(TEXT("A2 fallback with clearance"), Verify(82.295f), 0.f);
	Center.ImpactPoint.Z = 2.4;
	TestEqual(TEXT("Center at clearance limit"), Verify(82.295f), 0.f);
	Center.ImpactPoint.Z = 92.;
	TestEqual(TEXT("Center at half height"), Verify(82.295f), 0.f);
	Center.ImpactPoint.Z = 6.;
	TestEqual(TEXT("Fallback uses measured penetration"), Verify(82.295f), 6.f);
	Center.bStartPenetrating = true;
	TestEqual(TEXT("Ray starts inside geometry"), Verify(82.295f), 0.f);
	Center.bStartPenetrating = false;
	Center.ImpactNormal = FVector::ForwardVector;
	TestEqual(TEXT("Unwalkable surface"), Verify(82.295f), 0.f);
	Center.ImpactNormal = FVector::UpVector;
	Center.Component = NewObject<UBoxComponent>();
	TestEqual(TEXT("Different component"), Verify(82.295f), 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSWPlayerMoverGaitTest, "ArtisticSW.Mover.Locomotion.Gait",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSWPlayerMoverGaitTest::RunTest(const FString& Parameters)
{
	const FSWPlayerGaitSpeeds Speeds;
	TestEqual(TEXT("Walk"), Speeds.GetSpeed(ESWPlayerGait::Walk), 165.f);
	TestEqual(TEXT("Run"), Speeds.GetSpeed(ESWPlayerGait::Run), 500.f);
	TestEqual(TEXT("Sprint"), Speeds.GetSpeed(ESWPlayerGait::Sprint), 700.f);

	FSWPlayerLocomotionInputs Sprint;
	Sprint.bWantsSprint = true;
	const FRotator View(0, 137, 0);
	for (const FVector& LocalIntent : { FVector(1, -1, 0), FVector(1, 0, 0), FVector(1, 1, 0) })
	{
		const FVector WorldIntent = View.RotateVector(LocalIntent);
		TestEqual(TEXT("W and W diagonals sprint relative to view yaw"),
			SWPlayerLocomotion::ResolveGait(WorldIntent, View.Vector(), Sprint), ESWPlayerGait::Sprint);
	}
	for (const FVector& LocalIntent : { FVector(0, -1, 0), FVector(0, 1, 0), FVector(-1, -1, 0),
		FVector(-1, 0, 0), FVector(-1, 1, 0), FVector::ZeroVector })
	{
		const FVector WorldIntent = View.RotateVector(LocalIntent);
		TestEqual(TEXT("Lateral, backward and idle cannot sprint"),
			SWPlayerLocomotion::ResolveGait(WorldIntent, View.Vector(), Sprint), ESWPlayerGait::Run);
	}

	FSWPlayerLocomotionInputs Walk;
	Walk.bWantsWalk = true;
	TestEqual(TEXT("Walk request is honored"),
		SWPlayerLocomotion::ResolveGait(View.Vector(), View.Vector(), Walk), ESWPlayerGait::Walk);

	Sprint.bWantsWalk = true;
	FBitWriter Writer(5);
	bool bSuccess = false;
	TestTrue(TEXT("Serialize gait requests"), Sprint.NetSerialize(Writer, nullptr, bSuccess) && bSuccess);
	TestEqual(TEXT("Dry movement omits the wave timestamp"), Writer.GetNumBits(), int64(5));
	FBitReader Reader(Writer.GetData(), Writer.GetNumBits());
	FSWPlayerLocomotionInputs Remote;
	TestTrue(TEXT("Deserialize gait requests"), Remote.NetSerialize(Reader, nullptr, bSuccess) && bSuccess);
	TestTrue(TEXT("Both gait requests survive round trip"), Remote.bWantsWalk && Remote.bWantsSprint);
	TestEqual(TEXT("Forward sprint takes priority over walk"),
		SWPlayerLocomotion::ResolveGait(View.Vector(), View.Vector(), Remote), ESWPlayerGait::Sprint);
	TestEqual(TEXT("Forward release while sprint is held falls back to run even when walk is toggled"),
		SWPlayerLocomotion::ResolveGait(View.RotateVector(FVector::RightVector), View.Vector(), Remote), ESWPlayerGait::Run);

	FSWPlayerLocomotionInputs Swimming;
	Swimming.bSwimDive = true;
	Swimming.bSwimAscend = true;
	Swimming.WaterServerTimeSeconds = 27.25f;
	FBitWriter WaterWriter(37);
	TestTrue(TEXT("Serialize swim controls and wave time"), Swimming.NetSerialize(WaterWriter, nullptr, bSuccess) && bSuccess);
	FBitReader WaterReader(WaterWriter.GetData(), WaterWriter.GetNumBits());
	TestTrue(TEXT("Deserialize swim controls and wave time"), Remote.NetSerialize(WaterReader, nullptr, bSuccess) && bSuccess);
	TestTrue(TEXT("Both swim controls survive round trip"), Remote.bSwimDive && Remote.bSwimAscend);
	TestEqual(TEXT("Wave time survives round trip"), Remote.WaterServerTimeSeconds, Swimming.WaterServerTimeSeconds);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSWPlayerGroundLoopContactTest, "ArtisticSW.Mover.Locomotion.GroundLoopContact",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSWPlayerGroundLoopContactTest::RunTest(const FString& Parameters)
{
	const FName Left(TEXT("contact_l"));
	const FName Right(TEXT("contact_r"));
	const auto ReadContactMask = [Left, Right](const UAnimSequence& Sequence, double Time)
	{
		const FAnimExtractContext Context(Time);
		const int32 LeftPlant = Sequence.EvaluateCurveData(Left, Context) >= 0.5f ? 1 : 0;
		const int32 RightPlant = Sequence.EvaluateCurveData(Right, Context) >= 0.5f ? 2 : 0;
		return LeftPlant | RightPlant;
	};

	for (const TCHAR* Style : {TEXT("Neutral"), TEXT("Relaxed")})
	{
		for (const TCHAR* Gait : {TEXT("Walk"), TEXT("Run"), TEXT("Sprint")})
		{
			const FString Directory = FString::Printf(TEXT("/Game/Locomotion/Ground/%s/%s/"), Style, Gait);
			const FString LoopPath = Directory + FString::Printf(TEXT("A_%s_Loop_F.A_%s_Loop_F"), Gait, Gait);
			const FString StartPath = Directory + FString::Printf(TEXT("A_%s_Start_F_Lfoot.A_%s_Start_F_Lfoot"), Gait, Gait);
			const auto* Loop = LoadObject<UAnimSequence>(nullptr, *LoopPath);
			const auto* Start = LoadObject<UAnimSequence>(nullptr, *StartPath);
			if (!TestNotNull(LoopPath, Loop) || !TestNotNull(StartPath, Start))
			{
				continue;
			}
			if (!TestTrue(Directory + TEXT(" has authored contacts"),
				Start->HasCurveData(Left, false) && Start->HasCurveData(Right, false)
				&& Loop->HasCurveData(Left, false) && Loop->HasCurveData(Right, false)))
			{
				continue;
			}
			TSet<int32> AvailableMasks;
			for (double Time = 0.0; Time < Loop->GetPlayLength(); Time += 1.0 / 30.0)
			{
				AvailableMasks.Add(ReadContactMask(*Loop, Time));
			}

			int32 ComparedPoses = 0;
			for (double Time = 0.1; Time < Start->GetPlayLength(); Time += 0.13)
			{
				const int32 ExitMask = ReadContactMask(*Start, Time);
				if (AvailableMasks.Contains(ExitMask))
				{
					const float EntryTime = USWGroundLocomotionLibrary::MatchGroundLoopEntry(*Start, float(Time), *Loop, 0.f);
					TestEqual(FString::Printf(TEXT("%s contact at %.2fs"), *Directory, Time),
						ReadContactMask(*Loop, EntryTime), ExitMask);
					++ComparedPoses;
				}
			}
			TestTrue(Directory + TEXT(" has comparable poses"), ComparedPoses > 0);
		}
	}
	return !HasAnyErrors();
}
#endif
