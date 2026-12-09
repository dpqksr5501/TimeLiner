#include "Animation/SWCharacterRigValidationLibrary.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimSubsystem_Tag.h"
#include "Animation/SWFootSoleProfile.h"
#include "Animation/SWMoverGroundAnimInstance.h"
#include "Animation/BlendSpace.h"
#include "AnimNodes/AnimNode_SequenceEvaluator.h"
#include "AnimNodes/AnimNode_TwoWayBlend.h"
#include "BlendStack/AnimNode_BlendStack.h"
#include "Animation/AnimationAsset.h"
#include "Animation/Skeleton.h"
#include "Animation/MotionMatchingAnimInstance.h"
#include "Animation/LocomotionAnimStateComponent.h"
#include "AnimGraphNode_ModifyBone.h"
#include "AnimGraphNode_AnimDynamics.h"
#include "AnimGraphNode_LinkedInputPose.h"
#include "AnimGraphNode_CopyBone.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_LocalToComponentSpace.h"
#include "AnimGraphNode_ComponentToLocalSpace.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Components/SkeletalMeshComponent.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphPin.h"
#include "EdGraph/EdGraphSchema.h"
#include "EdGraphSchema_K2.h"
#include "Engine/World.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "BasePlayer.h"
#include "BasePlayerController.h"
#include "SwimmingComponent.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "K2Node_Knot.h"
#include "K2Node_CallFunction.h"
#include "K2Node_Event.h"
#include "K2Node_Variable.h"
#include "K2Node_VariableGet.h"
#include "K2Node_VariableSet.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet/KismetSystemLibrary.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"
#include "PoseSearch/AnimNode_MotionMatching.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "UObject/UnrealType.h"

namespace
{
using FObject = TSharedPtr<FJsonObject>;
FObject Object() { return MakeShared<FJsonObject>(); }
FString Json(const FObject& O)
{
    FString Text;
    FJsonSerializer::Serialize(O.ToSharedRef(),TJsonWriterFactory<>::Create(&Text));
    return Text;
}
TSharedPtr<FJsonValue> Value(const FObject& O) { return MakeShared<FJsonValueObject>(O); }
TArray<TSharedPtr<FJsonValue>> Vector(const FVector& V)
{
    return {MakeShared<FJsonValueNumber>(V.X),MakeShared<FJsonValueNumber>(V.Y),MakeShared<FJsonValueNumber>(V.Z)};
}
FObject Transform(const FTransform& T)
{
    auto O=Object();O->SetArrayField(TEXT("position"),Vector(T.GetTranslation()));
    O->SetArrayField(TEXT("scale"),Vector(T.GetScale3D()));
    const FQuat Q=T.GetRotation();
    O->SetArrayField(TEXT("rotation"),{MakeShared<FJsonValueNumber>(Q.X),MakeShared<FJsonValueNumber>(Q.Y),MakeShared<FJsonValueNumber>(Q.Z),MakeShared<FJsonValueNumber>(Q.W)});
    return O;
}
TArray<FTransform> ComponentRef(const USkeletalMesh* Mesh)
{
    const auto& R=Mesh->GetRefSkeleton();TArray<FTransform> Result=R.GetRefBonePose();
    for(int32 I=1;I<Result.Num();++I)Result[I]*=Result[R.GetParentIndex(I)];
    return Result;
}
}

FString USWCharacterRigValidationLibrary::DescribeGraph(UBlueprint* BP)
{
    auto O=Object();if(!BP)return Json(O);
    O->SetStringField(TEXT("asset"),BP->GetPathName());
    if (auto* AnimBP = Cast<UAnimBlueprint>(BP))
    {
        O->SetStringField(TEXT("skeleton"), GetPathNameSafe(AnimBP->TargetSkeleton));
        O->SetStringField(TEXT("preview_mesh"), GetPathNameSafe(AnimBP->GetPreviewMesh(false)));
    }
    TArray<TSharedPtr<FJsonValue>> Variables;
    for (const FBPVariableDescription& Variable : BP->NewVariables)
    {
        Variables.Add(MakeShared<FJsonValueString>(Variable.VarName.ToString()));
    }
    O->SetArrayField(TEXT("variables"), Variables);
    TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);
    TArray<TSharedPtr<FJsonValue>> Rows;
    for(UEdGraph* G:Graphs)for(UEdGraphNode* N:G->Nodes)
    {
        auto R=Object();R->SetStringField(TEXT("name"),N->GetName());R->SetStringField(TEXT("guid"),N->NodeGuid.ToString());
        R->SetStringField(TEXT("graph"),G->GetName());R->SetStringField(TEXT("class"),N->GetClass()->GetName());R->SetStringField(TEXT("comment"),N->NodeComment);
        if (const auto* Call = Cast<UK2Node_CallFunction>(N))
        {
            R->SetStringField(TEXT("member"), Call->FunctionReference.GetMemberName().ToString());
        }
        else if (const auto* Variable = Cast<UK2Node_Variable>(N))
        {
            R->SetStringField(TEXT("member"), Variable->VariableReference.GetMemberName().ToString());
        }
        else if (const auto* Event = Cast<UK2Node_Event>(N))
        {
            R->SetStringField(TEXT("member"), Event->EventReference.GetMemberName().ToString());
        }
        if(auto* P=FindFProperty<FStructProperty>(N->GetClass(),TEXT("Node")))
        {
            FString Text;P->ExportText_InContainer(0,Text,N,nullptr,N,PPF_None);R->SetStringField(TEXT("settings"),Text);
        }
        TArray<TSharedPtr<FJsonValue>> Pins;
        for(UEdGraphPin* P:N->Pins)
        {
            auto Pin=Object();Pin->SetStringField(TEXT("name"),P->PinName.ToString());Pin->SetBoolField(TEXT("input"),P->Direction==EGPD_Input);
            Pin->SetStringField(TEXT("type"),GetPathNameSafe(P->PinType.PinSubCategoryObject.Get()));Pin->SetStringField(TEXT("default"),P->DefaultValue);
            TArray<TSharedPtr<FJsonValue>> Links;
            for(UEdGraphPin* L:P->LinkedTo)Links.Add(MakeShared<FJsonValueString>(L->GetOwningNode()->GetName()+TEXT(".")+L->PinName.ToString()));
            Pin->SetArrayField(TEXT("links"),Links);Pins.Add(Value(Pin));
        }
        R->SetArrayField(TEXT("pins"),Pins);Rows.Add(Value(R));
    }
    O->SetArrayField(TEXT("nodes"),Rows);return Json(O);
}

bool USWCharacterRigValidationLibrary::BypassFixedBoneCorrections(UAnimBlueprint* BP,const TArray<FName>& Names)
{
    if(!BP||Names.IsEmpty())return false;
    struct FBypass { UEdGraphNode* Node; UEdGraphPin* Input; UEdGraphPin* Output; };
    TArray<FBypass> Plan;TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);TSet<UEdGraphNode*> CorrectionReroutes;
    for(FName Name:Names)
    {
        UAnimGraphNode_ModifyBone* Match=nullptr;
        for(UEdGraph* G:Graphs)for(UEdGraphNode* N:G->Nodes)if(N->GetFName()==Name)
        { if(Match)return false;Match=Cast<UAnimGraphNode_ModifyBone>(N);if(!Match)return false; }
        if(!Match)return false;
        auto* Input=Match->FindPin(TEXT("ComponentPose"),EGPD_Input);auto* Output=Match->FindPin(TEXT("Pose"),EGPD_Output);
        if(!Input||!Output||Input->LinkedTo.Num()!=1||Output->LinkedTo.IsEmpty())return false;
        // A correction may fade in/out with alpha, but its authored transform
        // must be fixed. Never bypass a driven aim/contact transform here.
        for(auto* P:Match->Pins)if(P->Direction==EGPD_Input&&!P->LinkedTo.IsEmpty()
            &&(P->PinName==TEXT("Rotation")||P->PinName==TEXT("Translation")||P->PinName==TEXT("Scale")))return false;
        Plan.Add({Match,Input,Output});
        TArray<UEdGraphNode*> Pending;
        for(auto* Pin:Match->Pins)if(Pin!=Input&&Pin->Direction==EGPD_Input)for(auto* Link:Pin->LinkedTo)Pending.Add(Link->GetOwningNode());
        while(!Pending.IsEmpty())
        {
            auto* N=Pending.Pop();if(!N->IsA<UK2Node_Knot>()||CorrectionReroutes.Contains(N))continue;
            CorrectionReroutes.Add(N);
            for(auto* Pin:N->Pins)if(Pin->Direction==EGPD_Input)for(auto* Link:Pin->LinkedTo)Pending.Add(Link->GetOwningNode());
        }
    }
    BP->Modify();
    for(const auto& Item:Plan)
    {
        UEdGraphPin* Source=Item.Input->LinkedTo[0];auto Destinations=Item.Output->LinkedTo;
        auto* G=Item.Node->GetGraph();G->Modify();Item.Node->Modify();
        Item.Input->BreakAllPinLinks();Item.Output->BreakAllPinLinks();
        for(auto* Dest:Destinations)if(!G->GetSchema()->TryCreateConnection(Source,Dest))return false;
        FBlueprintEditorUtils::RemoveNode(BP,Item.Node,true);
    }
    bool bRemoved=true;
    while(bRemoved)
    {
        bRemoved=false;
        for(auto It=CorrectionReroutes.CreateIterator();It;++It)
        {
            auto* Node=*It;bool bUsed=false;
            for(auto* Pin:Node->Pins)if(Pin->Direction==EGPD_Output&&!Pin->LinkedTo.IsEmpty())bUsed=true;
            if(!bUsed){FBlueprintEditorUtils::RemoveNode(BP,Node,true);It.RemoveCurrent();bRemoved=true;}
        }
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);FKismetEditorUtilities::CompileBlueprint(BP);
    return BP->Status!=BS_Error;
}

FString USWCharacterRigValidationLibrary::SnapshotFootSurface(USkeletalMeshComponent* Component, FVector PlanePoint,
    FVector PlaneNormal)
{
    const USkeletalMesh* Mesh = Component ? Component->GetSkeletalMeshAsset() : nullptr;
    const FSkeletalMeshRenderData* Render = Mesh ? Mesh->GetResourceForRendering() : nullptr;
    const int32 LodIndex = Component ? Component->GetPredictedLODLevel() : INDEX_NONE;
    FSkinWeightVertexBuffer* Weights = Render && Render->LODRenderData.IsValidIndex(LodIndex)
        ? Component->GetSkinWeightBuffer(LodIndex) : nullptr;
    const FVector Normal = PlaneNormal.GetSafeNormal();
    if (!Weights || Normal.IsNearlyZero() || Component->GetComponentSpaceTransforms().IsEmpty())
    {
        return FString();
    }

    const FSkeletalMeshLODRenderData& Lod = Render->LODRenderData[LodIndex];
    const auto& RefVertices = Lod.StaticVertexBuffers.PositionVertexBuffer;
    if (!RefVertices.GetVertexData())
    {
        return FString();
    }

    TArray<FMatrix44f> RefToLocal;
    Component->GetCurrentRefToLocalMatrices(RefToLocal, LodIndex);
    const TArray<FTransform> Bind = ComponentRef(Mesh);
    const FTransform& ToWorld = Component->GetComponentTransform();
    const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
    const auto Output = Object();
    Output->SetStringField(TEXT("mesh"), Mesh->GetPathName());
    Output->SetNumberField(TEXT("lod"), LodIndex);
    for (const TCHAR* Side : { TEXT("l"), TEXT("r") })
    {
        const int32 Foot = Skeleton.FindBoneIndex(FName(*FString::Printf(TEXT("foot_%s"), Side)));
        const int32 Ball = Skeleton.FindBoneIndex(FName(*FString::Printf(TEXT("ball_%s"), Side)));
        if (!Bind.IsValidIndex(Foot) || !Bind.IsValidIndex(Ball))
        {
            return FString();
        }
        const FVector Ankle = Bind[Foot].GetTranslation();
        const FVector Toe = Bind[Ball].GetTranslation();
        const FVector FootDirection = (Toe - Ankle).GetSafeNormal2D();
        const double RegionBoundary = (Toe - Ankle).Dot(FootDirection) * 0.6;
        const double RefHeightLimit = FMath::Min(Ankle.Z, Toe.Z) + 1.;
        TArray<double> HeelSurface;
        TArray<double> ToeSurface;
        for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
        {
            if (Section.bDisabled || (!Section.BoneMap.Contains(Foot) && !Section.BoneMap.Contains(Ball)))
            {
                continue;
            }
            for (uint32 Vertex = Section.BaseVertexIndex; Vertex < Section.BaseVertexIndex + Section.NumVertices; ++Vertex)
            {
                const FVector Rest = FVector(RefVertices.VertexPosition(Vertex));
                if (Rest.Z > RefHeightLimit)
                {
                    continue;
                }
                uint32 FootWeight = 0;
                for (uint32 Influence = 0; Influence < Weights->GetMaxBoneInfluences(); ++Influence)
                {
                    const uint32 LocalBone = Weights->GetBoneIndex(Vertex, Influence);
                    if (Section.BoneMap.IsValidIndex(LocalBone) &&
                        (Section.BoneMap[LocalBone] == Foot || Section.BoneMap[LocalBone] == Ball))
                    {
                        FootWeight += Weights->GetBoneWeight(Vertex, Influence);
                    }
                }
                if (FootWeight < MAX_uint16 / 2)
                {
                    continue;
                }
                const FVector Skinned(USkinnedMeshComponent::GetSkinnedVertexPosition(Component, Vertex, Lod, *Weights, RefToLocal));
                const double Distance = (ToWorld.TransformPosition(Skinned) - PlanePoint).Dot(Normal);
                ((Rest - Ankle).Dot(FootDirection) < RegionBoundary ? HeelSurface : ToeSurface).Add(Distance);
            }
        }
        const auto FootResult = Object();
        for (auto [Region, Samples] : { TPair<const TCHAR*, TArray<double>*>{TEXT("heel"), &HeelSurface},
            {TEXT("toe"), &ToeSurface} })
        {
            Samples->Sort();
            const auto Info = Object();
            Info->SetNumberField(TEXT("verts"), Samples->Num());
            if (!Samples->IsEmpty())
            {
                Info->SetNumberField(TEXT("min_cm"), (*Samples)[0]);
                Info->SetNumberField(TEXT("near_min_cm"), (*Samples)[FMath::Min(Samples->Num() - 1, Samples->Num() / 50)]);
            }
            FootResult->SetObjectField(Region, Info);
        }
        Output->SetObjectField(Side, FootResult);
    }
    return Json(Output);
}
FString USWCharacterRigValidationLibrary::BuildFootSoleProfile(USkeletalMesh* Mesh)
{
    const FSkeletalMeshRenderData* Render = Mesh ? Mesh->GetResourceForRendering() : nullptr;
    if (!Render || !Render->LODRenderData.IsValidIndex(0))
    {
        return {};
    }

    const FSkeletalMeshLODRenderData& Lod = Render->LODRenderData[0];
    const auto& Vertices = Lod.StaticVertexBuffers.PositionVertexBuffer;
    const FSkinWeightVertexBuffer* Weights = Lod.GetSkinWeightVertexBuffer();
    if (!Vertices.GetVertexData() || !Weights)
    {
        return {};
    }

    const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
    const TArray<FTransform> Bind = ComponentRef(Mesh);
    TArray<FSWFootSolePoint> Feet[2];
    const FName AnkleNames[] = {TEXT("foot_l"), TEXT("foot_r")};
    const FName BallNames[] = {TEXT("ball_l"), TEXT("ball_r")};
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 Ankle = Skeleton.FindBoneIndex(AnkleNames[Side]);
        const int32 Ball = Skeleton.FindBoneIndex(BallNames[Side]);
        if (!Bind.IsValidIndex(Ankle) || !Bind.IsValidIndex(Ball))
        {
            return {};
        }

        const FVector AnklePosition = Bind[Ankle].GetTranslation();
        const FVector ForefootPosition = Bind[Ball].GetTranslation();
        const FVector Forward = (ForefootPosition - AnklePosition).GetSafeNormal2D();
        const double Boundary = (ForefootPosition - AnklePosition).Dot(Forward) * 0.6;
        const double HeightLimit = FMath::Min(AnklePosition.Z, ForefootPosition.Z) + 1.;
        struct FCandidate
        {
            FVector Reference;
            float BallWeight;
        };
        TArray<FCandidate> Regions[2];
        for (const FSkelMeshRenderSection& Section : Lod.RenderSections)
        {
            if (Section.bDisabled || (!Section.BoneMap.Contains(Ankle) && !Section.BoneMap.Contains(Ball)))
            {
                continue;
            }
            for (uint32 Vertex = Section.BaseVertexIndex; Vertex < Section.BaseVertexIndex + Section.NumVertices; ++Vertex)
            {
                const FVector Reference(Vertices.VertexPosition(Vertex));
                if (Reference.Z > HeightLimit)
                {
                    continue;
                }

                uint32 AnkleWeight = 0;
                uint32 BallWeight = 0;
                for (uint32 Influence = 0; Influence < Weights->GetMaxBoneInfluences(); ++Influence)
                {
                    const uint32 LocalBone = Weights->GetBoneIndex(Vertex, Influence);
                    if (!Section.BoneMap.IsValidIndex(LocalBone))
                    {
                        continue;
                    }
                    const int32 Bone = Section.BoneMap[LocalBone];
                    if (Bone == Ankle)
                    {
                        AnkleWeight += Weights->GetBoneWeight(Vertex, Influence);
                    }
                    else if (Bone == Ball)
                    {
                        BallWeight += Weights->GetBoneWeight(Vertex, Influence);
                    }
                }
                const uint32 Total = AnkleWeight + BallWeight;
                if (Total >= uint32(MAX_uint16 * 0.98))
                {
                    const int32 Zone = int32((Reference - AnklePosition).Dot(Forward) >= Boundary);
                    Regions[Zone].Add({Reference, float(BallWeight) / Total});
                }
            }
        }

        for (const TArray<FCandidate>& Candidates : Regions)
        {
            if (Candidates.IsEmpty())
            {
                return {};
            }

            TSet<int32> Selected;
            // Take lower support points under flat and oblique normals. The same samples drive either ramp direction.
            for (double X : {-1., 0., 1.})
            {
                for (double Y : {-1., 0., 1.})
                {
                    const FVector Normal(X, Y, 1.);
                    double BestDistance = TNumericLimits<double>::Max();
                    int32 BestIndex = INDEX_NONE;
                    for (int32 Index = 0; Index < Candidates.Num(); ++Index)
                    {
                        const double Distance = Candidates[Index].Reference.Dot(Normal);
                        if (Distance < BestDistance)
                        {
                            BestDistance = Distance;
                            BestIndex = Index;
                        }
                    }
                    if (!Selected.Contains(BestIndex))
                    {
                        const auto& Source = Candidates[BestIndex];
                        auto& Sample = Feet[Side].AddDefaulted_GetRef();
                        Sample.AnkleLocal = Bind[Ankle].InverseTransformPosition(Source.Reference);
                        Sample.BallLocal = Bind[Ball].InverseTransformPosition(Source.Reference);
                        Sample.BallWeight = Source.BallWeight;
                        Selected.Add(BestIndex);
                    }
                }
            }
        }
    }

    Mesh->Modify();
    auto* Profile = Mesh->GetAssetUserData<USWFootSoleProfile>();
    if (!Profile)
    {
        Profile = NewObject<USWFootSoleProfile>(Mesh, NAME_None, RF_Transactional);
        Mesh->AddAssetUserData(Profile);
    }
    Profile->Modify();
    Profile->Left = MoveTemp(Feet[0]);
    Profile->Right = MoveTemp(Feet[1]);
    Mesh->MarkPackageDirty();

    const auto Result = Object();
    Result->SetNumberField(TEXT("left"), Profile->Left.Num());
    Result->SetNumberField(TEXT("right"), Profile->Right.Num());
    return Json(Result);
}
FString USWCharacterRigValidationLibrary::DescribeMesh(USkeletalMesh* Mesh)
{
    auto O=Object();if(!Mesh)return Json(O);
    O->SetStringField(TEXT("asset"),Mesh->GetPathName());O->SetStringField(TEXT("skeleton"),GetPathNameSafe(Mesh->GetSkeleton()));
    O->SetStringField(TEXT("physics"),GetPathNameSafe(Mesh->GetPhysicsAsset()));
    const auto& R=Mesh->GetRefSkeleton();auto CS=ComponentRef(Mesh);TArray<TSharedPtr<FJsonValue>> Bones,Sockets,Bodies;
    for(int32 I=0;I<R.GetNum();++I)
    {auto B=Transform(CS[I]);B->SetStringField(TEXT("name"),R.GetBoneName(I).ToString());B->SetNumberField(TEXT("parent"),R.GetParentIndex(I));Bones.Add(Value(B));}
    for(const auto* S:Mesh->GetActiveSocketList())if(S)
    {auto X=Transform(S->GetSocketLocalTransform());X->SetStringField(TEXT("name"),S->SocketName.ToString());X->SetStringField(TEXT("bone"),S->BoneName.ToString());Sockets.Add(Value(X));}
    if(auto* PA=Mesh->GetPhysicsAsset())for(const USkeletalBodySetup* B:PA->SkeletalBodySetups)if(B)
    {auto X=Object();X->SetStringField(TEXT("bone"),B->BoneName.ToString());X->SetBoolField(TEXT("bone_exists"),R.FindBoneIndex(B->BoneName)!=INDEX_NONE);X->SetNumberField(TEXT("shapes"),B->AggGeom.GetElementCount());Bodies.Add(Value(X));}
    O->SetArrayField(TEXT("bones"),Bones);O->SetArrayField(TEXT("sockets"),Sockets);O->SetArrayField(TEXT("bodies"),Bodies);return Json(O);
}

namespace
{
TArray<TSharedPtr<FJsonValue>> ReadMotionMatching(UAnimInstance* Anim)
{
    TArray<TSharedPtr<FJsonValue>> Nodes;
    if (Anim)
    {
        for (TFieldIterator<FStructProperty> It(Anim->GetClass()); It; ++It)
        {
            if (It->Struct != FAnimNode_MotionMatching::StaticStruct())
            {
                continue;
            }
            const auto* Node = It->ContainerPtrToValuePtr<FAnimNode_MotionMatching>(Anim);
            const auto& Result = Node->GetMotionMatchingState().SearchResult;
            auto Row = Object();
            Row->SetStringField(TEXT("node"), It->GetName());
            Row->SetNumberField(TEXT("weight"), Node->GetCachedBlendWeight());
            Row->SetNumberField(TEXT("stack_size"), Node->AnimPlayers.Num());
            Row->SetStringField(TEXT("database"), GetPathNameSafe(Result.SelectedDatabase));
            const bool bValid = Result.SelectedAnim && Result.SelectedDatabase;
            Row->SetBoolField(TEXT("valid"), bValid);
            if (bValid)
            {
                Row->SetStringField(TEXT("animation"), GetPathNameSafe(Result.SelectedAnim));
                Row->SetNumberField(TEXT("asset_time"), Result.SelectedTime);
                Row->SetNumberField(TEXT("cost"), Result.SearchCost);
            }
            Nodes.Add(Value(Row));
        }
    }
    return Nodes;
}
}

FString USWCharacterRigValidationLibrary::SnapshotMotionMatching(UAnimInstance* Animation)
{
    auto Result = Object();
    Result->SetArrayField(TEXT("motion_matching"), ReadMotionMatching(Animation));
    return Json(Result);
}

FString USWCharacterRigValidationLibrary::SnapshotGroundPlayback(UAnimInstance* Animation)
{
    auto Result = Object();
    const auto* Ground = Cast<USWMoverGroundAnimInstance>(Animation);
    if (!Ground)
    {
        return Json(Result);
    }

    const IAnimClassInterface* Class = IAnimClassInterface::GetFromClass(Ground->GetClass());
    const auto* Tags = Class ? Class->FindSubsystem<FAnimSubsystem_Tag>() : nullptr;
    const auto* Stack = Tags ? Tags->FindNodeByTag<FAnimNode_BlendStack>(
        USWMoverGroundAnimInstance::GroundBlendStackTag, Ground) : nullptr;
    const UAnimationAsset* Asset = Stack ? Stack->GetAnimAsset() : nullptr;
    Result->SetBoolField(TEXT("valid_player"), Asset != nullptr);
    Result->SetStringField(TEXT("animation"), GetPathNameSafe(Asset));
    Result->SetNumberField(TEXT("playhead"), Asset ? Stack->GetAccumulatedTime() : 0.f);
    Result->SetNumberField(TEXT("blend_slope"), Asset ? Stack->GetBlendParameters().X : 0.);
    Result->SetNumberField(TEXT("requested_slope"), Ground->GetGroundSlopeBlendInput().X);
    Result->SetBoolField(TEXT("normalized_playhead"), Asset && Asset->IsA<UBlendSpace>());
    const int32 AirBranch = Ground->GetAirbornePoseBranch();
    Result->SetNumberField(TEXT("air_branch"), AirBranch);
    if (Tags && AirBranch == 2)
    {
        if (const auto* Blend = Tags->FindNodeByTag<FAnimNode_TwoWayBlend>(USWMoverGroundAnimInstance::MovingJumpBlendTag, Ground))
        {
            Result->SetNumberField(TEXT("air_blend_alpha"), Blend->Alpha);
        }
        if (const auto* Alternate = Tags->FindNodeByTag<FAnimNode_SequenceEvaluatorBase>(USWMoverGroundAnimInstance::AlternateJumpEvaluatorTag, Ground))
        {
            Result->SetStringField(TEXT("air_alternate_clip"), GetNameSafe(Alternate->GetSequence()));
            Result->SetNumberField(TEXT("air_alternate_time"), Alternate->GetExplicitTime());
        }
    }
    if (Tags && (AirBranch == 4 || AirBranch == 5))
    {
        const FName Tag = AirBranch == 5 ? USWMoverGroundAnimInstance::MovingLandingEvaluatorTag
            : USWMoverGroundAnimInstance::StandingLandingEvaluatorTag;
        if (const auto* Landing = Tags->FindNodeByTag<FAnimNode_SequenceEvaluatorBase>(Tag, Ground))
        {
            Result->SetStringField(TEXT("landing_animation"), GetPathNameSafe(Landing->GetSequence()));
            Result->SetNumberField(TEXT("landing_playhead"), Landing->GetExplicitTime());
        }
    }
    Result->SetNumberField(TEXT("full_body_weight"), Ground->GetSlotMontageGlobalWeight(TEXT("DefaultSlot")));
    Result->SetBoolField(TEXT("ground_corrections"), Ground->UseGroundPoseCorrections());
    return Json(Result);
}

FString USWCharacterRigValidationLibrary::SnapshotCharacter(ACharacter* Character)
{
    auto O=Object();if(!IsValid(Character))return Json(O);
    auto* C=Character->GetMesh();auto* Mesh=C->GetSkeletalMeshAsset();if(!Mesh)return Json(O);
    auto* Anim=C->GetAnimInstance();
    O->SetNumberField(TEXT("time"),Character->GetWorld()->GetTimeSeconds());O->SetStringField(TEXT("mesh"),Mesh->GetPathName());
    O->SetStringField(TEXT("anim_class"),Anim?Anim->GetClass()->GetPathName():TEXT(""));O->SetObjectField(TEXT("actor"),Transform(Character->GetActorTransform()));
    O->SetObjectField(TEXT("mesh_world"),Transform(C->GetComponentTransform()));
    O->SetArrayField(TEXT("velocity"),Vector(Character->GetVelocity()));
    O->SetNumberField(TEXT("movement_mode"),Character->GetCharacterMovement()->MovementMode);
    O->SetNumberField(TEXT("net_mode"),Character->GetNetMode());O->SetBoolField(TEXT("locally_controlled"),Character->IsLocallyControlled());
    if(auto* Player=Cast<ABasePlayer>(Character))
    {
        O->SetBoolField(TEXT("can_mutate_life"),Player->CanMutateLifeGameplay());O->SetBoolField(TEXT("sprint_held"),Player->bSprintInputHeld);
        O->SetBoolField(TEXT("attacking"),Player->bIsAttacking);O->SetBoolField(TEXT("dodging"),Player->bIsDodging);O->SetBoolField(TEXT("hit_reacting"),Player->bIsHitReacting);
        if(auto* Swim=Player->GetSwimmingComponent()){O->SetBoolField(TEXT("shallow_water"),Swim->IsInShallowWater());O->SetBoolField(TEXT("swimming"),Swim->IsCustomSwimming());}
        if(auto* PC=Cast<ABasePlayerController>(Player->GetController()))O->SetNumberField(TEXT("life_phase"),static_cast<int32>(PC->DeathFlowState.Phase));
    }
    if(auto* Presentation=Cast<UMotionMatchingAnimInstance>(Anim))
    {
        O->SetBoolField(TEXT("direct_override"),Presentation->GetThreadSafeShouldOverrideMotionMatching());
        O->SetStringField(TEXT("direct_animation"),GetPathNameSafe(Presentation->GetThreadSafeStateControllerSelectedAnimation()));
    }
    const auto& Ref=Mesh->GetRefSkeleton();const auto& CS=C->GetComponentSpaceTransforms();TArray<TSharedPtr<FJsonValue>> Bones;
    for(int32 I=0;I<CS.Num();++I)
    {
        auto B=Transform(CS[I]);B->SetStringField(TEXT("name"),Ref.GetBoneName(I).ToString());const int32 P=Ref.GetParentIndex(I);
        const FTransform Local=P==INDEX_NONE?CS[I]:CS[I].GetRelativeTransform(CS[P]);B->SetObjectField(TEXT("local"),Transform(Local));
        B->SetNumberField(TEXT("bind_length"),Ref.GetRefBonePose()[I].GetTranslation().Size());B->SetBoolField(TEXT("finite"),!CS[I].ContainsNaN());Bones.Add(Value(B));
    }
    if(auto* State=Character->FindComponentByClass<ULocomotionAnimStateComponent>())
    {O->SetNumberField(TEXT("locomotion_state"),static_cast<int32>(State->CurrentState));O->SetNumberField(TEXT("ground_speed"),State->GroundSpeed);O->SetBoolField(TEXT("sprinting"),State->bIsSprinting);}
    O->SetArrayField(TEXT("bones"),Bones);O->SetArrayField(TEXT("motion_matching"),ReadMotionMatching(Anim));return Json(O);
}

bool USWCharacterRigValidationLibrary::EnsureRigPhysics(USkeletalMesh* Mesh)
{
    if(!Mesh)return false;
    const bool bWoman=Mesh->GetPathName().StartsWith(TEXT("/Game/jiwon/Characters/ChWomanUE5/"));
    if(!bWoman&&!Mesh->GetPathName().StartsWith(TEXT("/Game/jiwon/Characters/ChManUE5/")))return false;
    // A reimport can retain mesh sockets while the lookup cache is stale.
    // Inspect serialized entries directly and remove only identical duplicates.
    auto& MeshSockets=Mesh->GetMeshOnlySocketList();TMap<FName,USkeletalMeshSocket*> First;
    TArray<int32> Duplicates;
    for(int32 I=0;I<MeshSockets.Num();++I)if(auto* Socket=MeshSockets[I].Get())
    {
        if(auto** Existing=First.Find(Socket->SocketName))
        {
            if((*Existing)->BoneName!=Socket->BoneName||!(*Existing)->GetSocketLocalTransform().Equals(Socket->GetSocketLocalTransform(),1.e-6f))return false;
            Duplicates.Add(I);
        }
        else First.Add(Socket->SocketName,Socket);
    }
    for(int32 I=Duplicates.Num()-1;I>=0;--I){MeshSockets.RemoveAt(Duplicates[I]);Mesh->MarkPackageDirty();}
    TSet<FName> ExistingNames;
    for(const auto* Socket:Mesh->GetActiveSocketList())if(Socket)ExistingNames.Add(Socket->SocketName);
    if(auto* Source=LoadObject<USkeletalMesh>(nullptr,bWoman?TEXT("/Game/jiwon/Characters/SKM_Player_Woman.SKM_Player_Woman"):TEXT("/Game/jiwon/Characters/SKM_Player_Man.SKM_Player_Man")))
    {
        for(const auto* Socket:Source->GetActiveSocketList())if(Socket&&!ExistingNames.Contains(Socket->SocketName)
            &&Mesh->GetRefSkeleton().FindBoneIndex(Socket->BoneName)!=INDEX_NONE)
        {
            auto* Copy=DuplicateObject<USkeletalMeshSocket>(Socket,Mesh);
            MeshSockets.Add(Copy);ExistingNames.Add(Socket->SocketName);Mesh->MarkPackageDirty();
        }
    }
    Mesh->RebuildSocketMap();
    if(Mesh->GetPhysicsAsset())return true;
    const FString Name=bWoman?TEXT("PA_ChWoman_UE5"):TEXT("PA_ChMan_UE5");
    const FString Package=(bWoman?TEXT("/Game/jiwon/Characters/ChWomanUE5/"):TEXT("/Game/jiwon/Characters/ChManUE5/"))+Name;
    auto* PA=LoadObject<UPhysicsAsset>(nullptr,*(Package+TEXT(".")+Name));
    if(!PA)
    {
        PA=NewObject<UPhysicsAsset>(CreatePackage(*Package),FName(*Name),RF_Public|RF_Standalone|RF_Transactional);
        FPhysAssetCreateParams Params;Params.MinBoneSize=12.f;FText Error;
        if(!FPhysicsAssetUtils::CreateFromSkeletalMesh(PA,Mesh,Params,Error,true,false))
        {UE_LOG(LogTemp,Error,TEXT("[ChManRig] Physics fit: %s"),*Error.ToString());return false;}
        FAssetRegistryModule::AssetCreated(PA);PA->MarkPackageDirty();
    }
    Mesh->SetPhysicsAsset(PA);Mesh->MarkPackageDirty();return true;
}

bool USWCharacterRigValidationLibrary::ConfigureCharacter(UBlueprint* BP,USkeletalMesh* Mesh,UAnimBlueprint* Animation)
{
    if(!BP||!Mesh||!Animation||!BP->GeneratedClass||!Animation->GeneratedClass)return false;
    auto* Character=Cast<ACharacter>(BP->GeneratedClass->GetDefaultObject());if(!Character)return false;
    BP->Modify();auto* C=Character->GetMesh();C->Modify();
    Animation->Modify();Animation->SetPreviewMesh(Mesh);
    C->SetSkeletalMeshAsset(Mesh);C->SetAnimInstanceClass(Animation->GeneratedClass);
    FBlueprintEditorUtils::MarkBlueprintAsModified(BP);FKismetEditorUtilities::CompileBlueprint(BP);return BP->Status!=BS_Error;
}

ACharacter* USWCharacterRigValidationLibrary::SpawnTestCharacter(UWorld* World,UBlueprint* BP,FVector Location)
{
    if(!World||World->WorldType!=EWorldType::PIE||!BP||!BP->GeneratedClass
        ||!BP->GeneratedClass->IsChildOf(ACharacter::StaticClass()))return nullptr;
    FActorSpawnParameters Params;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    return World->SpawnActor<ACharacter>(BP->GeneratedClass,Location,FRotator::ZeroRotator,Params);
}

bool USWCharacterRigValidationLibrary::QueueLocomotionInput(ABasePlayer* Player, FVector2D Axes, bool bSprint, bool bToggleWalk)
{
    UWorld* World = Player ? Player->GetWorld() : nullptr;
    if (!World || World->WorldType != EWorldType::PIE || !Player->IsLocallyControlled() || Axes.ContainsNaN())
    {
        return false;
    }
    World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(Player, [Player, Axes, bSprint, bToggleWalk]
    {
        if (bToggleWalk)
        {
            Player->ToggleWalk();
        }
        if (bSprint)
        {
            Player->StartSprint();
        }
        else
        {
            Player->StopSprint();
        }
        if (Axes.IsNearlyZero())
        {
            Player->StopMoveInput();
        }
        else
        {
            Player->DoMove(Axes.X, Axes.Y);
        }
    }));
    return true;
}

bool USWCharacterRigValidationLibrary::ConfigureTestGameMode(UBlueprint* BP)
{
    if(!BP||!BP->GeneratedClass||!BP->GetPathName().StartsWith(TEXT("/Game/Developers/ChManRigValidation/")))return false;
    auto* Mode=Cast<AGameModeBase>(BP->GeneratedClass->GetDefaultObject());if(!Mode)return false;
    auto* Controller=LoadClass<APlayerController>(nullptr,TEXT("/Game/Blueprints/Player/BP_BasePlayerController.BP_BasePlayerController_C"));
    if(!Controller||!Controller->IsChildOf(ABasePlayerController::StaticClass()))return false;
    if(Mode->PlayerControllerClass==Controller&&!Mode->DefaultPawnClass)return true;
    BP->Modify();Mode->Modify();Mode->PlayerControllerClass=Controller;Mode->DefaultPawnClass=nullptr;
    FBlueprintEditorUtils::MarkBlueprintAsModified(BP);FKismetEditorUtilities::CompileBlueprint(BP,EBlueprintCompileOptions::SkipSave);
    return BP->Status!=BS_Error;
}

bool USWCharacterRigValidationLibrary::ConfigureFinalLimbMarkers(UAnimBlueprint* BP,USkeletalMesh* Mesh)
{
    if(!BP||!Mesh||BP->TargetSkeleton!=Mesh->GetSkeleton()
        ||(!BP->GetPathName().StartsWith(TEXT("/Game/jiwon/Characters/ChManUE5/"))&&!BP->GetPathName().StartsWith(TEXT("/Game/jiwon/Characters/ChWomanUE5/"))))return false;
    UEdGraph* Graph=nullptr;
    for(UEdGraph* G:BP->FunctionGraphs)if(G->GetFName()==TEXT("AnimGraph"))Graph=G;
    if(!Graph)return false;
    int32 Copies=0;UAnimGraphNode_Root* Root=nullptr;
    for(UEdGraphNode* N:Graph->Nodes){if(N->IsA<UAnimGraphNode_CopyBone>())++Copies;if(auto* R=Cast<UAnimGraphNode_Root>(N))Root=R;}
    if(Copies!=0&&Copies!=4)return false;
    if(!Root)return false;
    if(Copies==0)
    {
        if(Graph->Nodes.Num()!=1)return false;
        BP->Modify();Graph->Modify();
        auto Finish=[&](UEdGraphNode* N,int32 X)
        {Graph->AddNode(N,false,false);N->CreateNewGuid();N->PostPlacedNewNode();N->AllocateDefaultPins();N->NodePosX=X;N->NodePosY=0;};
        auto* Input=NewObject<UAnimGraphNode_LinkedInputPose>(Graph,NAME_None,RF_Transactional);Finish(Input,-1500);
        auto* ToCS=NewObject<UAnimGraphNode_LocalToComponentSpace>(Graph,NAME_None,RF_Transactional);Finish(ToCS,-1300);
        auto Link=[&](UEdGraphPin* A,UEdGraphPin* B){return A&&B&&Graph->GetSchema()->TryCreateConnection(A,B);};
        if(!Link(Input->FindPin(TEXT("Pose"),EGPD_Output),ToCS->FindPin(TEXT("LocalPose"),EGPD_Input)))return false;
        UEdGraphPin* Previous=ToCS->FindPin(TEXT("ComponentPose"),EGPD_Output);
        const FName Sources[]={TEXT("foot_l"),TEXT("foot_r"),TEXT("hand_l"),TEXT("hand_r")};
        const FName Targets[]={TEXT("ik_foot_l"),TEXT("ik_foot_r"),TEXT("ik_hand_l"),TEXT("ik_hand_r")};
        for(int32 I=0;I<4;++I)
        {
            if(Mesh->GetRefSkeleton().FindBoneIndex(Sources[I])==INDEX_NONE||Mesh->GetRefSkeleton().FindBoneIndex(Targets[I])==INDEX_NONE)return false;
            auto* Copy=NewObject<UAnimGraphNode_CopyBone>(Graph,NAME_None,RF_Transactional);
            Copy->Node.SourceBone=FBoneReference(Sources[I]);Copy->Node.TargetBone=FBoneReference(Targets[I]);
            Copy->Node.bCopyTranslation=true;Copy->Node.bCopyRotation=true;Copy->Node.bCopyScale=false;Copy->Node.ControlSpace=BCS_ComponentSpace;
            Finish(Copy,-1100+I*220);Copy->NodeComment=TEXT("Final solved limb marker; no skin weights");
            if(!Link(Previous,Copy->FindPin(TEXT("ComponentPose"),EGPD_Input)))return false;
            Previous=Copy->FindPin(TEXT("Pose"),EGPD_Output);
        }
        auto* ToLocal=NewObject<UAnimGraphNode_ComponentToLocalSpace>(Graph,NAME_None,RF_Transactional);Finish(ToLocal,-200);
        if(!Link(Previous,ToLocal->FindPin(TEXT("ComponentPose"),EGPD_Input))||!Link(ToLocal->FindPin(TEXT("Pose"),EGPD_Output),Root->FindPin(TEXT("Result"),EGPD_Input)))return false;
        Root->NodePosX=20;FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);
    }
    FKismetEditorUtilities::CompileBlueprint(BP);if(BP->Status==BS_Error)return false;
    BP->SetPreviewMesh(Mesh);Mesh->Modify();Mesh->SetPostProcessAnimBlueprint(TSubclassOf<UAnimInstance>(BP->GeneratedClass.Get()));Mesh->MarkPackageDirty();return true;
}

bool USWCharacterRigValidationLibrary::ConfigureChWomanBraidDynamics(UAnimBlueprint* Blueprint, USkeletalMesh* Mesh)
{
    if (!Blueprint || !Mesh || Blueprint->TargetSkeleton != Mesh->GetSkeleton()
        || Blueprint->GetOutermost()->GetName() != TEXT("/Game/jiwon/Characters/ChWomanUE5/ABP_ChWoman_FinalMarkers")
        || Mesh->GetOutermost()->GetName() != TEXT("/Game/jiwon/Characters/ChWomanUE5/SKM_ChWoman_UE5"))
    {
        return false;
    }

    const FName BraidBones[] = { TEXT("hair_braid_l"), TEXT("hair_braid_r") };
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    const int32 HeadIndex = Ref.FindBoneIndex(TEXT("head"));
    for (FName Bone : BraidBones)
    {
        const int32 Index = Ref.FindBoneIndex(Bone);
        if (Index == INDEX_NONE || Ref.GetParentIndex(Index) != HeadIndex || HeadIndex == INDEX_NONE)
        {
            return false;
        }
    }

    const FName GateName(TEXT("bEnableBraidDynamics"));
    auto ConfigurePhysics = [](UAnimGraphNode_AnimDynamics* Dynamics, FName Bone)
    {
        Dynamics->Modify();
        FAnimNode_AnimDynamics& Node = Dynamics->Node;
        Node.BoundBone = FBoneReference(Bone);
        Node.AlphaInputType = EAnimAlphaInputType::Bool;
        Node.bAlphaBoolEnabled = false;
        Node.LODThreshold = 0;
        // Keep the joint target at a fixed position in the head's space even when the head changes pose.
        Node.SimulationSpace = AnimPhysSimSpaceType::BoneRelative;
        Node.RelativeSpaceBone = FBoneReference(TEXT("head"));
        Node.GravityScale = 0.015f;
        Node.bAngularSpring = true;
        Node.AngularSpringConstant = 85.0f;
        Node.bOverrideAngularDamping = true;
        Node.AngularDampingOverride = 0.90f;
        Node.bUsePlanarLimit = false;
        Node.bChain = false;
        Node.ComponentLinearAccScale = FVector(0.085f, 0.085f, 0.11f);
        Node.ComponentAppliedLinearAccClamp = FVector(55.0f, 55.0f, 68.0f);
        Node.SimSpaceSettings.SimSpaceAngularAlpha = 0.17f;
        Node.SimSpaceSettings.MaxAngularVelocity = 4.0f;
        Node.SimSpaceSettings.MaxAngularAcceleration = 22.0f;

        Node.PhysicsBodyDefinitions.SetNum(1);
        FAnimPhysBodyDefinition& Body = Node.PhysicsBodyDefinitions[0];
        Body.BoundBone = Node.BoundBone;
        // These imported bones point down local -Y along the braid.
        Body.BoxExtents = FVector(3.0f, 7.0f, 3.0f);
        Body.LocalJointOffset = FVector(0.0f, -4.8f, 0.0f);
        Body.ConstraintSetup.TwistAxis = AnimPhysTwistAxis::AxisY;
        Body.ConstraintSetup.AngularTargetAxis = AnimPhysTwistAxis::AxisY;
        Body.ConstraintSetup.AngularLimitsMin = FVector(-10.0f, -4.0f, -10.0f);
        Body.ConstraintSetup.AngularLimitsMax = FVector(10.0f, 4.0f, 10.0f);
        Body.ConstraintSetup.AngularTarget = FVector::RightVector;
    };
    UEdGraph* AnimGraph = nullptr;
    for (UEdGraph* Graph : Blueprint->FunctionGraphs)
    {
        if (Graph->GetFName() == TEXT("AnimGraph"))
        {
            AnimGraph = Graph;
            break;
        }
    }
    UEdGraph* EventGraph = FBlueprintEditorUtils::FindEventGraph(Blueprint);
    if (!AnimGraph || !EventGraph)
    {
        return false;
    }

    UAnimGraphNode_ComponentToLocalSpace* ToLocal = nullptr;
    UAnimGraphNode_Root* Root = nullptr;
    TMap<FName, UAnimGraphNode_AnimDynamics*> ExistingDynamics;
    int32 LimbMarkers = 0;
    for (UEdGraphNode* GraphNode : AnimGraph->Nodes)
    {
        if (auto* ConvertNode = Cast<UAnimGraphNode_ComponentToLocalSpace>(GraphNode))
        {
            ToLocal = ConvertNode;
        }
        else if (auto* Output = Cast<UAnimGraphNode_Root>(GraphNode))
        {
            Root = Output;
        }
        else if (auto* Dynamics = Cast<UAnimGraphNode_AnimDynamics>(GraphNode))
        {
            if (ExistingDynamics.Contains(Dynamics->Node.BoundBone.BoneName))
            {
                return false;
            }
            ExistingDynamics.Add(Dynamics->Node.BoundBone.BoneName, Dynamics);
        }
        else if (GraphNode->IsA<UAnimGraphNode_CopyBone>())
        {
            ++LimbMarkers;
        }
    }
    if (!ToLocal || !Root || LimbMarkers != 4)
    {
        return false;
    }
    const bool bHasGate = FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, GateName) != INDEX_NONE;
    if (bHasGate || !ExistingDynamics.IsEmpty())
    {
        if (!bHasGate || ExistingDynamics.Num() != 2
            || !ExistingDynamics.Contains(BraidBones[0]) || !ExistingDynamics.Contains(BraidBones[1]))
        {
            return false;
        }
        for (FName Bone : BraidBones)
        {
            ConfigurePhysics(ExistingDynamics[Bone], Bone);
        }
        FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
        FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
        return Blueprint->Status != BS_Error;
    }

    UEdGraphPin* FinalComponentInput = ToLocal->FindPin(TEXT("ComponentPose"), EGPD_Input);
    if (!FinalComponentInput || FinalComponentInput->LinkedTo.Num() != 1
        || !FinalComponentInput->LinkedTo[0]->GetOwningNode()->IsA<UAnimGraphNode_CopyBone>())
    {
        return false;
    }

    const FName InitName = GET_FUNCTION_NAME_CHECKED(UAnimInstance, BlueprintInitializeAnimation);
    auto* InitEvent = FBlueprintEditorUtils::FindOverrideForFunction(Blueprint, UAnimInstance::StaticClass(), InitName);
    if (InitEvent && (InitEvent->GetGraph() != EventGraph
        || InitEvent->FindPinChecked(UEdGraphSchema_K2::PN_Then)->HasAnyConnections()))
    {
        return false;
    }

    FEdGraphPinType GateType;
    GateType.PinCategory = UEdGraphSchema_K2::PC_Boolean;
    if (!FBlueprintEditorUtils::AddMemberVariable(Blueprint, GateName, GateType, TEXT("false")))
    {
        return false;
    }

    auto FinishNode = [](UEdGraph* Graph, UEdGraphNode* Node, int32 X, int32 Y)
    {
        Graph->AddNode(Node);
        Node->CreateNewGuid();
        Node->PostPlacedNewNode();
        Node->AllocateDefaultPins();
        Node->NodePosX = X;
        Node->NodePosY = Y;
    };
    auto Connect = [](UEdGraphPin* From, UEdGraphPin* To)
    {
        return From && To && From->GetOwningNode()->GetSchema()->TryCreateConnection(From, To);
    };

    if (!InitEvent)
    {
        InitEvent = NewObject<UK2Node_Event>(EventGraph, NAME_None, RF_Transactional);
        InitEvent->EventReference.SetExternalMember(InitName, UAnimInstance::StaticClass());
        InitEvent->bOverrideFunction = true;
        FinishNode(EventGraph, InitEvent, 0, -280);
    }
    auto* Dedicated = NewObject<UK2Node_CallFunction>(EventGraph, NAME_None, RF_Transactional);
    Dedicated->SetFromFunction(UKismetSystemLibrary::StaticClass()->FindFunctionByName(
        GET_FUNCTION_NAME_CHECKED(UKismetSystemLibrary, IsDedicatedServer)));
    FinishNode(EventGraph, Dedicated, InitEvent->NodePosX, InitEvent->NodePosY + 120);

    auto* Invert = NewObject<UK2Node_CallFunction>(EventGraph, NAME_None, RF_Transactional);
    Invert->SetFromFunction(UKismetMathLibrary::StaticClass()->FindFunctionByName(
        GET_FUNCTION_NAME_CHECKED(UKismetMathLibrary, Not_PreBool)));
    FinishNode(EventGraph, Invert, InitEvent->NodePosX + 220, InitEvent->NodePosY + 120);

    auto* SetGate = NewObject<UK2Node_VariableSet>(EventGraph, NAME_None, RF_Transactional);
    SetGate->VariableReference.SetSelfMember(GateName);
    FinishNode(EventGraph, SetGate, InitEvent->NodePosX + 410, InitEvent->NodePosY);
    if (!Connect(InitEvent->FindPin(UEdGraphSchema_K2::PN_Then), SetGate->FindPin(UEdGraphSchema_K2::PN_Execute))
        || !Connect(Dedicated->GetReturnValuePin(), Invert->FindPin(TEXT("A")))
        || !Connect(Invert->GetReturnValuePin(), SetGate->FindPin(GateName, EGPD_Input)))
    {
        return false;
    }
    InitEvent->SetEnabledState(ENodeEnabledState::Enabled);

    auto* GetGate = NewObject<UK2Node_VariableGet>(AnimGraph, NAME_None, RF_Transactional);
    GetGate->VariableReference.SetSelfMember(GateName);
    const int32 BraidStartX = ToLocal->NodePosX;
    const int32 PoseY = ToLocal->NodePosY;
    FinishNode(AnimGraph, GetGate, BraidStartX, PoseY + 190);

    UEdGraphPin* Previous = FinalComponentInput->LinkedTo[0];
    int32 PositionX = BraidStartX;
    for (const FName Bone : BraidBones)
    {
        auto* Dynamics = NewObject<UAnimGraphNode_AnimDynamics>(AnimGraph, NAME_None, RF_Transactional);
        ConfigurePhysics(Dynamics, Bone);
        FinishNode(AnimGraph, Dynamics, PositionX, PoseY);
        if (!Connect(Previous, Dynamics->FindPin(TEXT("ComponentPose"), EGPD_Input))
            || !Connect(GetGate->FindPin(GateName, EGPD_Output), Dynamics->FindPin(TEXT("bAlphaBoolEnabled"), EGPD_Input)))
        {
            return false;
        }
        Previous = Dynamics->FindPin(TEXT("Pose"), EGPD_Output);
        PositionX += 260;
    }

    if (!Connect(Previous, FinalComponentInput))
    {
        return false;
    }
    ToLocal->NodePosX += 520;
    Root->NodePosX += 520;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
    return Blueprint->Status != BS_Error;
}

bool USWCharacterRigValidationLibrary::ConfigurePlayerFaceAlignment(UAnimBlueprint* Blueprint, USkeletalMesh* Mesh)
{
    if (!Blueprint || !Mesh || Blueprint->TargetSkeleton != Mesh->GetSkeleton()
        || Mesh->GetPostProcessAnimBlueprint().Get() != Blueprint->GeneratedClass)
    {
        return false;
    }
    const FString MeshName = Mesh->GetName();
    const TCHAR* Character = nullptr;
    if (MeshName == TEXT("SKM_ChWoman_UE5"))
    {
        Character = TEXT("ChWoman");
    }
    else if (MeshName == TEXT("SKM_ChMan_UE5"))
    {
        Character = TEXT("ChMan");
    }
    if (!Character || Blueprint->GetOutermost()->GetName()
        != FString::Printf(TEXT("/Game/jiwon/Characters/%sUE5/ABP_%s_FinalMarkers"), Character, Character))
    {
        return false;
    }

    const FName FaceRoot(TEXT("cc_base_facialbone"));
    const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
    const int32 Head = Ref.FindBoneIndex(TEXT("head"));
    const int32 Face = Ref.FindBoneIndex(FaceRoot);
    if (Head == INDEX_NONE || Face == INDEX_NONE || Ref.GetParentIndex(Face) != Head)
    {
        return false;
    }

    UEdGraph* Graph = nullptr;
    for (UEdGraph* Candidate : Blueprint->FunctionGraphs)
    {
        if (Candidate->GetFName() == TEXT("AnimGraph"))
        {
            Graph = Candidate;
            break;
        }
    }
    if (!Graph)
    {
        return false;
    }

    UAnimGraphNode_ComponentToLocalSpace* ToLocal = nullptr;
    for (UEdGraphNode* GraphNode : Graph->Nodes)
    {
        if (auto* Convert = Cast<UAnimGraphNode_ComponentToLocalSpace>(GraphNode))
        {
            ToLocal = Convert;
        }
    }
    UEdGraphPin* Input = ToLocal ? ToLocal->FindPin(TEXT("ComponentPose"), EGPD_Input) : nullptr;
    if (!Input || Input->LinkedTo.Num() != 1)
    {
        return false;
    }

    UEdGraphPin* Previous = Input->LinkedTo[0];
    auto* Alignment = Cast<UAnimGraphNode_ModifyBone>(Previous->GetOwningNode());
    if (Alignment && Alignment->Node.BoneToModify.BoneName != FaceRoot)
    {
        return false;
    }
    if (!Alignment && !Previous->GetOwningNode()->IsA<UAnimGraphNode_CopyBone>()
        && !Previous->GetOwningNode()->IsA<UAnimGraphNode_AnimDynamics>())
    {
        return false;
    }
    const bool bNewAlignment = Alignment == nullptr;
    if (bNewAlignment)
    {
        Blueprint->Modify();
        Graph->Modify();
        Alignment = NewObject<UAnimGraphNode_ModifyBone>(Graph, NAME_None, RF_Transactional);
    }
    Alignment->Modify();
    Alignment->Node.BoneToModify = FBoneReference(FaceRoot);
    Alignment->Node.TranslationMode = BMM_Ignore;
    Alignment->Node.RotationMode = BMM_Replace;
    Alignment->Node.RotationSpace = BCS_ParentBoneSpace;
    Alignment->Node.Rotation = Ref.GetRefBonePose()[Face].GetRotation().Rotator();
    Alignment->Node.ScaleMode = BMM_Ignore;
    Alignment->NodeComment = TEXT("Keep the facial root aligned to this mesh's head; leave local gaze and jaw poses intact.");
    if (bNewAlignment)
    {
        Graph->AddNode(Alignment);
        Alignment->CreateNewGuid();
        Alignment->PostPlacedNewNode();
        Alignment->AllocateDefaultPins();
        Alignment->NodePosX = ToLocal->NodePosX;
        Alignment->NodePosY = ToLocal->NodePosY;
        ToLocal->NodePosX += 260;
        for (UEdGraphNode* GraphNode : Graph->Nodes)
        {
            if (GraphNode->IsA<UAnimGraphNode_Root>())
            {
                GraphNode->NodePosX += 260;
            }
        }
        const UEdGraphSchema* Schema = Graph->GetSchema();
        if (!Schema->TryCreateConnection(Previous, Alignment->FindPinChecked(TEXT("ComponentPose"), EGPD_Input))
            || !Schema->TryCreateConnection(Alignment->FindPinChecked(TEXT("Pose"), EGPD_Output), Input))
        {
            return false;
        }
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    }
    else
    {
        // The rotation pin can keep a serialized default when this tool is rerun for a reimported mesh.
        if (UEdGraphPin* Rotation = Alignment->FindPin(TEXT("Rotation"), EGPD_Input))
        {
            const FRotator& RefRotation = Alignment->Node.Rotation;
            Graph->GetSchema()->TrySetDefaultValue(*Rotation,
                FString::Printf(TEXT("%.9f,%.9f,%.9f"), RefRotation.Pitch, RefRotation.Yaw, RefRotation.Roll));
        }
        FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
    }
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
    return Blueprint->Status != BS_Error;
}

FString USWCharacterRigValidationLibrary::DescribeBraidEvaluation(USkeletalMeshComponent* Component)
{
    auto Info = Object();
    UAnimInstance* Anim = Component ? Component->GetPostProcessInstance() : nullptr;
    if (!Anim)
    {
        return Json(Info);
    }
    Info->SetNumberField(TEXT("lod"), Anim->GetLODLevel());
    Info->SetBoolField(TEXT("allows_anim_dynamics"), Component->GetAllowAnimDynamicsAnimNode());
    Info->SetBoolField(TEXT("post_process_disabled"), Component->GetDisablePostProcessBlueprint());
    Info->SetBoolField(TEXT("pause_anims"), Component->bPauseAnims);
    TArray<TSharedPtr<FJsonValue>> Nodes;
    for (TFieldIterator<FStructProperty> It(Anim->GetClass()); It; ++It)
    {
        if (It->Struct == FAnimNode_AnimDynamics::StaticStruct())
        {
            const auto* Dynamics = It->ContainerPtrToValuePtr<FAnimNode_AnimDynamics>(Anim);
            auto Node = Object();
            Node->SetStringField(TEXT("bone"), Dynamics->BoundBone.BoneName.ToString());
            Node->SetNumberField(TEXT("bone_index"), Component->GetBoneIndex(Dynamics->BoundBone.BoneName));
            Node->SetNumberField(TEXT("alpha"), Dynamics->ActualAlpha);
            Node->SetBoolField(TEXT("bool_alpha"), Dynamics->bAlphaBoolEnabled);
            Node->SetNumberField(TEXT("bodies"), Dynamics->GetNumBodies());
            Node->SetNumberField(TEXT("lod_threshold"), Dynamics->GetLODThreshold());
            Nodes.Add(Value(Node));
        }
    }
    Info->SetArrayField(TEXT("nodes"), Nodes);
    return Json(Info);
}
