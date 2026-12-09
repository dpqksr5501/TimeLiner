#include "Animation/SWGroundLocomotionLibrary.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Chooser.h"
#include "PoseSearch/PoseSearchContext.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "PoseSearch/PoseSearchHistory.h"
#include "PoseSearch/PoseSearchLibrary.h"

namespace
{
FVector ReadRootPosition(const UAnimSequence& Clip, float Time)
{
	return Clip.ExtractRootTrackTransform(FAnimExtractContext(double(Time)), nullptr).GetLocation();
}
}

UPoseSearchDatabase* USWGroundLocomotionLibrary::SelectDatabase(const UChooserTable* Chooser, FSWGroundLocomotionQuery Query)
{
	if (!Chooser)
	{
		return nullptr;
	}

	FChooserEvaluationContext Context;
	Context.AddStructParam(Query);
	UPoseSearchDatabase* Database = nullptr;
	UChooserTable::EvaluateChooser(Context, Chooser, FObjectChooserBase::FObjectChooserIteratorCallback::CreateLambda(
		[&Database](UObject* Result)
		{
			Database = Cast<UPoseSearchDatabase>(Result);
			return Database ? FObjectChooserBase::EIteratorStatus::Stop : FObjectChooserBase::EIteratorStatus::Continue;
		}));
	return Database;
}

UAnimSequence* USWGroundLocomotionLibrary::MatchDirectionalSequence(UAnimInstance& AnimInstance,
	const UPoseSearchDatabase& Database, const UE::PoseSearch::IPoseHistory* History,
	ESWGroundLocomotionPhase Phase, const FVector& LocalTravel, const FQuat& MeshRotation, float& MatchedTime)
{
	MatchedTime = 0.f;
	TArray<TPair<UAnimSequence*, double>, TInlineAllocator<24>> Alignments;
	UAnimSequence* BestClip = nullptr;
	double BestAlignment = -1.0;
	for (int32 Index = 0; Index < Database.GetNumAnimationAssets(); ++Index)
	{
		UAnimSequence* Clip = Cast<UAnimSequence>(Database.GetAnimationAsset(Index));
		if (!Clip)
		{
			continue;
		}

		const double Length = Clip->GetPlayLength();
		double Start = FMath::Max(0.0, Length - 0.3);
		double End = Length;
		if (Phase == ESWGroundLocomotionPhase::Stop)
		{
			Start = 0.0;
			End = FMath::Min(0.25, Length);
		}
		else if (Phase == ESWGroundLocomotionPhase::Loop)
		{
			Start = 0.0;
		}
		const FVector Delta = Clip->ExtractRootTrackTransform(FAnimExtractContext(End), nullptr).GetLocation() -
			Clip->ExtractRootTrackTransform(FAnimExtractContext(Start), nullptr).GetLocation();
		const double Alignment = LocalTravel.Dot(MeshRotation.RotateVector(Delta).GetSafeNormal2D());
		Alignments.Emplace(Clip, Alignment);
		if (Alignment > BestAlignment)
		{
			BestAlignment = Alignment;
			BestClip = Clip;
		}
	}
	if (BestAlignment < 0.6)
	{
		return nullptr;
	}

	if (History && !History->IsEmpty())
	{
		FMemMark Mark(FMemStack::Get());
		UE::PoseSearch::FStackAssetSet Candidates;
		for (const auto& [Clip, Alignment] : Alignments)
		{
			if (Alignment >= BestAlignment - 0.08)
			{
				Candidates.Add(Clip);
			}
		}
		FChooserEvaluationContext AnimContext;
		AnimContext.AddObjectParam(&AnimInstance);
		UE::PoseSearch::FSearchContext SearchContext(0.f, {}, {});
		SearchContext.AddRole(UE::PoseSearch::DefaultRole, &AnimContext, History);
		SearchContext.SetAssetsToConsiderSet(&Candidates);
		UE::PoseSearch::FSearchResults_Single SearchResults;
		Database.Search(SearchContext, SearchResults);
		FPoseSearchBlueprintResult Result;
		if (Result.InitFrom(SearchResults.GetBestResult(), 1.f) && Candidates.Contains(Result.SelectedAnim.Get()))
		{
			MatchedTime = Result.SelectedTime;
			BestClip = CastChecked<UAnimSequence>(Result.SelectedAnim.Get());
		}
	}
	return BestClip;
}

UAnimSequence* USWGroundLocomotionLibrary::MatchIdleTurnSequence(const UPoseSearchDatabase& Database, double DesiredYaw)
{
	if (FMath::IsNearlyZero(DesiredYaw))
	{
		return nullptr;
	}
	UAnimSequence* BestClip = nullptr;
	double BestError = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Database.GetNumAnimationAssets(); ++Index)
	{
		auto* Clip = Cast<UAnimSequence>(Database.GetAnimationAsset(Index));
		if (!Clip)
		{
			continue;
		}
		double Turn = 0.0;
		double PreviousYaw = Clip->ExtractRootTrackTransform(FAnimExtractContext(0.0), nullptr).Rotator().Yaw;
		for (const double Fraction : {0.25, 0.5, 0.75, 1.0})
		{
			const double Yaw = Clip->ExtractRootTrackTransform(
				FAnimExtractContext(Clip->GetPlayLength() * Fraction), nullptr).Rotator().Yaw;
			Turn += FMath::FindDeltaAngleDegrees(PreviousYaw, Yaw);
			PreviousYaw = Yaw;
		}
		const double Error = FMath::Abs(Turn - DesiredYaw);
		if (Turn * DesiredYaw > 0.0 && Error < BestError)
		{
			BestClip = Clip;
			BestError = Error;
		}
	}
	return BestClip;
}

UAnimSequence* USWGroundLocomotionLibrary::MatchMovingTurnSequence(const UPoseSearchDatabase& Database,
	double DesiredYaw, float& StartTime, float& EndTime)
{
	UAnimSequence* BestClip = nullptr;
	double BestError = TNumericLimits<double>::Max();
	constexpr double Interval = 1.0 / 30.0;
	for (int32 Index = 0; Index < Database.GetNumAnimationAssets(); ++Index)
	{
		auto* Clip = Cast<UAnimSequence>(Database.GetAnimationAsset(Index));
		if (!Clip)
		{
			continue;
		}
		const double Length = Clip->GetPlayLength();
		double FirstStep = Length;
		double LastStep = 0.0;
		double TotalYaw = 0.0;
		double PreviousYaw = Clip->ExtractRootTrackTransform(FAnimExtractContext(0.0), nullptr).Rotator().Yaw;
		for (double Time = Interval; Time <= Length; Time += Interval)
		{
			const double Yaw = Clip->ExtractRootTrackTransform(FAnimExtractContext(Time), nullptr).Rotator().Yaw;
			const double Step = FMath::FindDeltaAngleDegrees(PreviousYaw, Yaw);
			PreviousYaw = Yaw;
			TotalYaw += Step;
			if (FMath::Abs(Step) >= 1.0)
			{
				FirstStep = FMath::Min(FirstStep, Time);
				LastStep = Time;
			}
		}
		const double Error = FMath::Abs(TotalYaw - DesiredYaw);
		if (TotalYaw * DesiredYaw > 0.0 && FMath::Abs(TotalYaw) >= 25.0 && LastStep > FirstStep && Error < BestError)
		{
			BestClip = Clip;
			BestError = Error;
			StartTime = float(FMath::Max(0.0, FirstStep - 0.10));
			EndTime = float(FMath::Min(Length, LastStep + 0.16));
		}
	}
	return BestClip;
}

float USWGroundLocomotionLibrary::MatchGroundLoopEntry(const UAnimSequence& Start, float ExitTime,
	const UAnimSequence& Loop, float FallbackTime)
{
	const USkeleton* Skeleton = Start.GetSkeleton();
	if (!Skeleton || Skeleton != Loop.GetSkeleton() || Loop.GetPlayLength() <= UE_SMALL_NUMBER)
	{
		return FallbackTime;
	}

	const FReferenceSkeleton& Reference = Skeleton->GetReferenceSkeleton();
	const FName Names[] = {TEXT("pelvis"), TEXT("thigh_l"), TEXT("calf_l"), TEXT("foot_l"),
		TEXT("thigh_r"), TEXT("calf_r"), TEXT("foot_r")};
	TArray<FSkeletonPoseBoneIndex, TInlineAllocator<UE_ARRAY_COUNT(Names)>> Bones;
	TArray<FTransform, TInlineAllocator<UE_ARRAY_COUNT(Names)>> ExitPose;
	for (const FName Name : Names)
	{
		const int32 Index = Reference.FindBoneIndex(Name);
		if (Index != INDEX_NONE)
		{
			Bones.Emplace(Index);
			Start.GetBoneTransform(ExitPose.AddDefaulted_GetRef(), Bones.Last(), FAnimExtractContext(double(ExitTime)), false);
		}
	}
	if (Bones.IsEmpty())
	{
		return FallbackTime;
	}

	const FName LeftContact(TEXT("contact_l"));
	const FName RightContact(TEXT("contact_r"));
	const bool bCompareContacts = Start.HasCurveData(LeftContact, false) && Start.HasCurveData(RightContact, false)
		&& Loop.HasCurveData(LeftContact, false) && Loop.HasCurveData(RightContact, false);
	const auto IsPlanted = [](const UAnimSequence& Sequence, FName Curve, double Time)
	{
		return Sequence.EvaluateCurveData(Curve, FAnimExtractContext(Time)) >= 0.5f;
	};
	const bool bExitLeftPlanted = bCompareContacts && IsPlanted(Start, LeftContact, ExitTime);
	const bool bExitRightPlanted = bCompareContacts && IsPlanted(Start, RightContact, ExitTime);

	const auto Index = [&Reference](FName Name) { return Reference.FindBoneIndex(Name); };
	const bool bCompareFootPositions = Bones.Num() == UE_ARRAY_COUNT(Names)
		&& Reference.GetParentIndex(Index(Names[1])) == Index(Names[0])
		&& Reference.GetParentIndex(Index(Names[2])) == Index(Names[1])
		&& Reference.GetParentIndex(Index(Names[3])) == Index(Names[2])
		&& Reference.GetParentIndex(Index(Names[4])) == Index(Names[0])
		&& Reference.GetParentIndex(Index(Names[5])) == Index(Names[4])
		&& Reference.GetParentIndex(Index(Names[6])) == Index(Names[5]);
	const auto FootPosition = [](TConstArrayView<FTransform> Pose, int32 Thigh)
	{
		return (Pose[Thigh + 2] * Pose[Thigh + 1] * Pose[Thigh] * Pose[0]).GetTranslation();
	};
	const FVector ExitLeftFoot = bCompareFootPositions ? FootPosition(ExitPose, 1) : FVector::ZeroVector;
	const FVector ExitRightFoot = bCompareFootPositions ? FootPosition(ExitPose, 4) : FVector::ZeroVector;
	const double LegScale = bCompareFootPositions
		? FMath::Max(1., Reference.GetRefBonePose()[Index(Names[2])].GetTranslation().Size()
			+ Reference.GetRefBonePose()[Index(Names[3])].GetTranslation().Size())
		: 1.;

	constexpr double SampleInterval = 1.0 / 30.0;
	int32 BestContactMismatch = 3;
	double BestScore = TNumericLimits<double>::Max();
	float BestTime = FallbackTime;
	for (double Time = 0.0; Time < Loop.GetPlayLength(); Time += SampleInterval)
	{
		const int32 ContactMismatch = bCompareContacts
			? int32(bExitLeftPlanted != IsPlanted(Loop, LeftContact, Time))
				+ int32(bExitRightPlanted != IsPlanted(Loop, RightContact, Time))
			: 0;
		if (ContactMismatch > BestContactMismatch)
		{
			continue;
		}

		double Score = 0.0;
		TArray<FTransform, TInlineAllocator<UE_ARRAY_COUNT(Names)>> EntryPose;
		for (int32 Bone = 0; Bone < Bones.Num(); ++Bone)
		{
			FTransform& Pose = EntryPose.AddDefaulted_GetRef();
			Loop.GetBoneTransform(Pose, Bones[Bone], FAnimExtractContext(Time), false);
			Score += 1.0 - FMath::Abs(ExitPose[Bone].GetRotation() | Pose.GetRotation());
		}
		if (bCompareFootPositions)
		{
			// Rotation alone cannot see a change in pelvis height or in the
			// ankle position created by the whole leg chain.
			Score += (FVector::DistSquared(ExitLeftFoot, FootPosition(EntryPose, 1)) * (bExitLeftPlanted ? 2. : 1.)
				+ FVector::DistSquared(ExitRightFoot, FootPosition(EntryPose, 4)) * (bExitRightPlanted ? 2. : 1.))
				/ FMath::Square(LegScale);
		}
		if (ContactMismatch < BestContactMismatch || Score < BestScore)
		{
			BestContactMismatch = ContactMismatch;
			BestScore = Score;
			BestTime = float(Time);
		}
	}
	return BestTime;
}

void USWGroundLocomotionLibrary::ResolveTransitionPlaybackRange(const UAnimSequence& Clip, ESWGroundLocomotionPhase Phase, float MatchedTime,
	float& StartTime, float& HoldDuration)
{
	const float Length = Clip.GetPlayLength();
	const bool bStop = Phase == ESWGroundLocomotionPhase::Stop;
	const bool bStart = Phase == ESWGroundLocomotionPhase::Start;
	const bool bPivot = Phase == ESWGroundLocomotionPhase::Pivot;
	if (Phase == ESWGroundLocomotionPhase::GaitTransition || bPivot)
	{
		const float SampleWindow = bPivot ? 0.25f : 0.15f;
		StartTime = FMath::Clamp(MatchedTime, 0.f, FMath::Max(0.f, Length - SampleWindow));
		HoldDuration = Length - StartTime;
		if (Length <= 4.f * SampleWindow)
		{
			return;
		}

		const auto VelocityOver = [&Clip](float Begin, float Duration)
		{
			return (ReadRootPosition(Clip, Begin + Duration) - ReadRootPosition(Clip, Begin)) / Duration;
		};
		const FVector InitialVelocity = VelocityOver(0.f, 2.f * SampleWindow);
		const FVector TerminalVelocity = VelocityOver(Length - 2.f * SampleWindow, 2.f * SampleWindow);
		const float TerminalSpeed = TerminalVelocity.Size2D();
		const float Tolerance = FMath::Max(10.f, TerminalSpeed * (bPivot ? 0.2f : 0.1f));
		if (bPivot ? TerminalSpeed <= 20.f : FMath::Abs(TerminalSpeed - InitialVelocity.Size2D()) <= 2.f * Tolerance)
		{
			return;
		}

		// Scan back from the stable destination cycle. For pivots, project onto
		// its direction so the approach at the same speed remains in the one-shot.
		const FVector TerminalDirection = TerminalVelocity.GetSafeNormal2D();
		float TailStart = Length;
		for (float At = Length - SampleWindow; At > 0.f; At -= 0.05f)
		{
			const FVector Velocity = VelocityOver(At, SampleWindow);
			const double Speed = bPivot ? Velocity.Dot(TerminalDirection) : Velocity.Size2D();
			if (FMath::Abs(Speed - TerminalSpeed) > Tolerance)
			{
				break;
			}
			TailStart = At;
		}
		HoldDuration = FMath::Clamp(TailStart + 0.5f * SampleWindow - StartTime, SampleWindow, HoldDuration);
		return;
	}

	if (!bStop && !bStart)
	{
		StartTime = FMath::Clamp(MatchedTime, 0.f, FMath::Max(0.f, Length - 0.15f));
		return;
	}

	// Donor Starts contain an extended loop tail, and Stops contain
	// a lead-in cycle. Bracket the change in speed using the root track.
	constexpr float SampleWindow = 0.15f;
	const float MovingSample = bStop ? 0.f : FMath::Max(0.f, Length - SampleWindow);
	const float TravelSpeed = FVector::Dist2D(ReadRootPosition(Clip, MovingSample),
		ReadRootPosition(Clip, FMath::Min(MovingSample + SampleWindow, Length))) / SampleWindow;
	if (TravelSpeed < 20.f)
	{
		StartTime = FMath::Clamp(MatchedTime, 0.f, FMath::Max(0.f, Length - 0.15f));
		return;
	}

	StartTime = bStart ? FMath::Clamp(MatchedTime, 0.f, 0.12f) : 0.f;
	float EndTime = Length;
	bool bFoundBrake = false;
	for (float At = 0.05f; At + SampleWindow < Length; At += 0.05f)
	{
		const float Speed = FVector::Dist2D(ReadRootPosition(Clip, At),
			ReadRootPosition(Clip, At + SampleWindow)) / SampleWindow;
		if (bStart && Speed >= TravelSpeed * 0.8f)
		{
			EndTime = At + SampleWindow;
			break;
		}
		if (bStop && !bFoundBrake && Speed <= TravelSpeed * 0.65f)
		{
			StartTime = FMath::Max(0.f, At - 0.12f);
			bFoundBrake = true;
		}
		if (bFoundBrake && Speed <= TravelSpeed * 0.08f)
		{
			EndTime = At + SampleWindow;
			break;
		}
	}
	if (bStart)
	{
		// Let an authored planted step finish once the start has reached its running cadence.
		const FName LeftContact(TEXT("contact_l"));
		const FName RightContact(TEXT("contact_r"));
		const auto Planted = [&Clip](FName Curve, double Time)
		{
			return Clip.EvaluateCurveData(Curve, FAnimExtractContext(Time)) >= 0.5f;
		};
		if (Clip.HasCurveData(LeftContact, false) && Clip.HasCurveData(RightContact, false))
		{
			constexpr double Frame = 1.0 / 60.0;
			const double LastStep = FMath::Min(double(Length), double(EndTime) + 0.24);
			for (double Time = EndTime; Time < LastStep; Time += Frame)
			{
				if ((Planted(LeftContact, Time) && !Planted(LeftContact, Time - Frame))
					|| (Planted(RightContact, Time) && !Planted(RightContact, Time - Frame)))
				{
					EndTime = float(Time);
					break;
				}
			}
		}
	}
	HoldDuration = FMath::Max(0.15f, EndTime - StartTime);
}
