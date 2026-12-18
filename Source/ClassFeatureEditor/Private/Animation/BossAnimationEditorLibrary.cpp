#include "Animation/BossAnimationEditorLibrary.h"

#include "Animation/AnimBlueprint.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "UObject/UnrealType.h"
#include "AnimationStateMachineGraph.h"
#include "AnimGraphNode_Inertialization.h"
#include "AnimGraphNode_SaveCachedPose.h"
#include "AnimGraphNode_StateMachine.h"
#include "AnimStateNodeBase.h"
#include "AnimStateTransitionNode.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphSchema.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"

bool UBossAnimationEditorLibrary::ConfigureDeckPatternMontage(UAnimMontage* Montage, UAnimSequence* Sequence,
	FName Slot, float StrikeStart, float StrikeContact, FName SingleSection, float SingleDuration)
{
	if (!Montage || !Sequence || !Sequence->GetSkeleton() || Slot.IsNone()) return false;
	if (StrikeStart <= 0.f && (SingleSection.IsNone() || SingleDuration <= 0.f)) return false;
	auto* Length = FindFProperty<FFloatProperty>(UAnimSequenceBase::StaticClass(), TEXT("SequenceLength"));
	const float Duration = Sequence->GetPlayLength();
	if (!Length || Duration <= 0.f || (StrikeStart > 0.f && (StrikeContact <= StrikeStart || StrikeContact >= 1.f))) return false;
	Sequence->Modify();
	Sequence->bEnableRootMotion = false;
	Sequence->bForceRootLock = true;
	Sequence->Notifies.Reset();
	Sequence->PostEditChange();
	Sequence->MarkPackageDirty();

	Montage->Modify();
	Montage->SetSkeleton(Sequence->GetSkeleton());
	Montage->SlotAnimTracks.Reset();
	Montage->CompositeSections.Reset();
	Montage->Notifies.Reset();
	auto& Track = Montage->SlotAnimTracks.AddDefaulted_GetRef();
	Track.SlotName = Slot;
	TArray<TPair<FName, float>> SectionTimes;
	float StartTime = 0.f;
	const auto AddSegment = [&](FName Name, float From, float To, float LengthSeconds, bool bReverse = false)
	{
		SectionTimes.Emplace(Name, StartTime);
		FAnimSegment Segment;
		Segment.SetAnimReference(Sequence, true);
		Segment.StartPos = StartTime;
		Segment.AnimStartTime = From * Duration;
		Segment.AnimEndTime = To * Duration;
		Segment.AnimPlayRate = (Segment.AnimEndTime - Segment.AnimStartTime) / LengthSeconds * (bReverse ? -1.f : 1.f);
		Segment.LoopingCount = 1;
		Track.AnimTrack.AnimSegments.Add(Segment);
		StartTime += LengthSeconds;
	};
	if (StrikeStart > 0.f)
	{
		const float HoldStart = FMath::Max(0.01f, StrikeStart - 0.025f);
		AddSegment(TEXT("Windup"), 0.f, HoldStart, 0.31f);
		// Cover the longest guard + counter with a single continuous anticipation.
		// The ability exits at 0.99 s for ring or no later than 1.60 s for counter.
		AddSegment(TEXT("Hold"), HoldStart, StrikeStart, 1.38f);
		AddSegment(TEXT("Strike"), StrikeStart, StrikeContact, 0.16f);
		AddSegment(TEXT("Recover"), StrikeContact, 1.f, 0.69f);
		AddSegment(TEXT("Release"), 0.f, StrikeStart, 0.34f, true);
	}
	else AddSegment(SingleSection, 0.f, 1.f, SingleDuration);
	Length->SetPropertyValue_InContainer(Montage, StartTime);
	for (const auto& Section : SectionTimes) Montage->AddAnimCompositeSection(Section.Key, Section.Value);
	if (StrikeStart > 0.f)
	{
		Montage->CompositeSections[0].NextSectionName = TEXT("Hold");
		Montage->CompositeSections[1].NextSectionName = TEXT("Hold");
		Montage->CompositeSections[2].NextSectionName = TEXT("Recover");
		Montage->CompositeSections[3].NextSectionName = NAME_None;
		Montage->CompositeSections[4].NextSectionName = NAME_None;
	}
	Montage->BlendIn.SetBlendTime(0.13f);
	Montage->BlendOut.SetBlendTime(0.16f);
	Montage->UpdateLinkableElements();
	Montage->PostEditChange();
	Montage->MarkPackageDirty();
	return FMath::IsNearlyEqual(Montage->GetPlayLength(), StartTime);
}

bool UBossAnimationEditorLibrary::ConfigureGroundTransitions(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->TargetSkeleton) return false;
	TArray<UEdGraph*> Graphs;
	Blueprint->GetAllGraphs(Graphs);
	UAnimGraphNode_StateMachine* GroundMachine = nullptr;
	for (const UEdGraph* Graph : Graphs)
	{
		if (Graph->GetFName() != TEXT("AnimGraph")) continue;
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			auto* Machine = Cast<UAnimGraphNode_StateMachine>(Node);
			if (Machine && Machine->GetStateMachineName() == TEXT("Locomotion"))
			{
				if (GroundMachine) return false;
				GroundMachine = Machine;
			}
		}
	}
	UEdGraphPin* GroundPose = GroundMachine ? GroundMachine->FindPin(TEXT("Pose"), EGPD_Output) : nullptr;
	if (!GroundPose || GroundPose->LinkedTo.Num() != 1 || !GroundMachine->EditorStateMachineGraph) return false;

	UAnimStateTransitionNode* Start = nullptr;
	UAnimStateTransitionNode* Stop = nullptr;
	for (UEdGraphNode* Node : GroundMachine->EditorStateMachineGraph->Nodes)
	{
		auto* Transition = Cast<UAnimStateTransitionNode>(Node);
		if (!Transition || !Transition->GetPreviousState() || !Transition->GetNextState()) continue;
		const FString From = Transition->GetPreviousState()->GetStateName();
		const FString To = Transition->GetNextState()->GetStateName();
		if (From == TEXT("Idle") && To == TEXT("Walk / Run")) Start = Transition;
		if (From == TEXT("Walk / Run") && To == TEXT("Idle")) Stop = Transition;
	}
	if (!Start || !Stop) return false;

	UEdGraphPin* Next = GroundPose->LinkedTo[0];
	if (auto* Existing = Cast<UAnimGraphNode_Inertialization>(Next->GetOwningNode()))
	{
		const UEdGraphPin* Output = Existing->FindPin(TEXT("Pose"), EGPD_Output);
		if (!Output || Output->LinkedTo.Num() != 1
			|| !Output->LinkedTo[0]->GetOwningNode()->IsA<UAnimGraphNode_SaveCachedPose>()) return false;
	}
	else
	{
		if (!Next->GetOwningNode()->IsA<UAnimGraphNode_SaveCachedPose>()) return false;
		UEdGraph* Graph = GroundMachine->GetGraph();
		const UEdGraphSchema* Schema = Graph->GetSchema();
		auto* Inertia = NewObject<UAnimGraphNode_Inertialization>(Graph, NAME_None, RF_Transactional);
		Graph->AddNode(Inertia, true, false);
		Inertia->CreateNewGuid();
		Inertia->AllocateDefaultPins();
		Inertia->NodePosX = GroundMachine->NodePosX + 215;
		Inertia->NodePosY = GroundMachine->NodePosY + 90;
		UEdGraphPin* Source = Inertia->FindPin(TEXT("Source"), EGPD_Input);
		UEdGraphPin* Output = Inertia->FindPin(TEXT("Pose"), EGPD_Output);
		if (!Source || !Output || !Schema->TryCreateConnection(GroundPose, Source)
			|| !Schema->TryCreateConnection(Output, Next))
		{
			Graph->RemoveNode(Inertia);
			Schema->TryCreateConnection(GroundPose, Next);
			return false;
		}
	}

	Start->Modify();
	Stop->Modify();
	Start->LogicType = ETransitionLogicType::TLT_Inertialization;
	Stop->LogicType = ETransitionLogicType::TLT_Inertialization;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
	return Blueprint->Status != BS_Error;
}
