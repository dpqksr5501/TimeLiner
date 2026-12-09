#include "Animation/SWRigUnit_FootSoleTargets.h"

#include "Animation/SWFootSoleProfile.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Rigs/RigHierarchy.h"

namespace
{
void AlignFootTargets(URigHierarchy& Hierarchy, const TArray<FSWFootSolePoint>& Points,
    const FRigElementKey& AnkleKey, const FRigElementKey& ToeKey, const FRigElementKey& FloorKey, const FRigElementKey& BallBone,
    const FVector& Up, float Contact)
{
    if (Points.IsEmpty() || !Hierarchy.Contains(AnkleKey) || !Hierarchy.Contains(ToeKey) || !Hierarchy.Contains(FloorKey) || !Hierarchy.Contains(BallBone))
    {
        return;
    }

    const FTransform Floor = Hierarchy.GetGlobalTransform(FloorKey);
    const FVector Normal = Floor.GetRotation().GetUpVector();
    const double UpDot = Normal.Dot(Up);
    // Fade in at four to eight degrees. Keep the established flat-ground targets.
    const double SlopeWeight = 1. - FMath::SmoothStep(0.990268, 0.997564, UpDot);
    if (SlopeWeight <= UE_SMALL_NUMBER || UpDot < 0.65)
    {
        return;
    }

    const FTransform Ankle = Hierarchy.GetGlobalTransform(AnkleKey);
    FTransform Toe = Hierarchy.GetGlobalTransform(ToeKey);
    // The solver aims at the toe control while the rendered ball remains at the mesh's joint length.
    Toe.SetTranslation(Ankle.TransformPosition(Hierarchy.GetLocalTransform(BallBone).GetTranslation()));
    double Clearance = TNumericLimits<double>::Max();
    for (const FSWFootSolePoint& Sample : Points)
    {
        const FVector Position = FMath::Lerp(Ankle.TransformPosition(Sample.AnkleLocal),
            Toe.TransformPosition(Sample.BallLocal), Sample.BallWeight);
        Clearance = FMath::Min(Clearance, (Position - Floor.GetTranslation()).Dot(Normal));
    }

    constexpr double TargetClearance = 0.3;
    constexpr double MaxLift = 16.0;
    constexpr double MaxDrop = 14.0;
    const double PlantWeight = FMath::SmoothStep(0.55, 0.95, double(Contact));
    double Adjustment = FMath::Clamp(TargetClearance - Clearance, -MaxDrop, MaxLift);
    if (Adjustment < 0.0)
    {
        // Retain the animated arc on the swing leg.
        Adjustment *= PlantWeight;
    }
    // A normal-only displacement keeps the target's position along the terrain.
    const FVector Translation = Normal * Adjustment * SlopeWeight;
    // Move the generated goals. The controls' local offsets are read again on the next frame.
    const FRigElementKey AnkleGoal = Hierarchy.GetFirstParent(AnkleKey);
    const FRigElementKey ToeGoal = Hierarchy.GetFirstParent(ToeKey);
    if (AnkleGoal.Type != ERigElementType::Null || ToeGoal.Type != ERigElementType::Null)
    {
        return;
    }

    FTransform AnkleTarget = Hierarchy.GetGlobalTransform(AnkleGoal);
    FTransform ToeTarget = Hierarchy.GetGlobalTransform(ToeGoal);
    AnkleTarget.AddToTranslation(Translation);
    ToeTarget.AddToTranslation(Translation);
    if (Hierarchy.IsParentedTo(ToeGoal, AnkleGoal))
    {
        Hierarchy.SetGlobalTransform(AnkleGoal, AnkleTarget);
        Hierarchy.SetGlobalTransform(ToeGoal, ToeTarget);
    }
    else
    {
        Hierarchy.SetGlobalTransform(ToeGoal, ToeTarget);
        Hierarchy.SetGlobalTransform(AnkleGoal, AnkleTarget);
    }
}
}

FRigUnit_SWFootSoleTargets_Execute()
{
    DECLARE_SCOPE_HIERARCHICAL_COUNTER_RIGUNIT()
    URigHierarchy* Hierarchy = ExecuteContext.Hierarchy;
    const auto* Component = Cast<USkeletalMeshComponent>(ExecuteContext.GetOwningComponent());
    USkeletalMesh* Mesh = Component ? Component->GetSkeletalMeshAsset() : nullptr;
    const auto* Profile = Mesh ? Mesh->GetAssetUserData<USWFootSoleProfile>() : nullptr;
    if (!bTraceEnabled || !Hierarchy || !Profile)
    {
        return;
    }

    const FVector Up = ExecuteContext.ToVMSpace(FQuat::Identity).GetUpVector();
    static const FRigElementKey LeftAnkle(TEXT("foot_l_ctrl"), ERigElementType::Control);
    static const FRigElementKey LeftToe(TEXT("toe_l_ctrl"), ERigElementType::Control);
    static const FRigElementKey LeftFloor(TEXT("smoothed_floor_l_ctrl"), ERigElementType::Control);
    static const FRigElementKey RightAnkle(TEXT("foot_r_ctrl"), ERigElementType::Control);
    static const FRigElementKey RightToe(TEXT("toe_r_ctrl"), ERigElementType::Control);
    static const FRigElementKey RightFloor(TEXT("smoothed_floor_r_ctrl"), ERigElementType::Control);
    static const FRigElementKey LeftBall(TEXT("ball_l"), ERigElementType::Bone);
    static const FRigElementKey RightBall(TEXT("ball_r"), ERigElementType::Bone);
    AlignFootTargets(*Hierarchy, Profile->Left, LeftAnkle, LeftToe, LeftFloor, LeftBall, Up, LeftContact);
    AlignFootTargets(*Hierarchy, Profile->Right, RightAnkle, RightToe, RightFloor, RightBall, Up, RightContact);
}
