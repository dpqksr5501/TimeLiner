#include "Animation/GunnerAnimationEditorLibrary.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "EdGraph/EdGraph.h"
#include "EdGraph/EdGraphSchema.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/UnrealType.h"

namespace GunnerAnimationAuthoring
{
	const FName SlotName(TEXT("GunnerFullBody"));
	UAnimGraphNode_Root* FindRoot(UAnimBlueprint* Blueprint)
	{
		TArray<UEdGraph*> Graphs;
		Blueprint->GetAllGraphs(Graphs);
		for (UEdGraph* Graph : Graphs)
			if (Graph->GetFName() == TEXT("AnimGraph"))
				for (UEdGraphNode* Node : Graph->Nodes)
					if (auto* Root = Cast<UAnimGraphNode_Root>(Node)) return Root;
		return nullptr;
	}
}

bool UGunnerAnimationEditorLibrary::ConfigureCombatMontage(UAnimMontage* Montage, UAnimSequence* Aim, UAnimSequence* Fire, float FireDuration)
{
	using namespace GunnerAnimationAuthoring;
	if (!Montage || !Aim || !Fire || Aim->IsValidAdditive() || Fire->IsValidAdditive()
		|| Aim->GetSkeleton() != Fire->GetSkeleton()) return false;
	Montage->Modify();
	Montage->SetSkeleton(Aim->GetSkeleton());
	Montage->SlotAnimTracks.Reset();
	auto& Track = Montage->SlotAnimTracks.AddDefaulted_GetRef();
	Track.SlotName = SlotName;
	float Start = 0.f;
	for (UAnimSequence* Sequence : {Aim, Fire, Aim})
	{
		FAnimSegment Segment;
		Segment.SetAnimReference(Sequence, true);
		Segment.StartPos = Start;
		Segment.AnimStartTime = 0.f;
		Segment.AnimEndTime = Sequence->GetPlayLength();
		Segment.AnimPlayRate = Sequence == Fire && FireDuration > 0.f ? Fire->GetPlayLength() / FireDuration : 1.f;
		Segment.LoopingCount = 1;
		Track.AnimTrack.AnimSegments.Add(Segment);
		Start += Sequence->GetPlayLength() / Segment.AnimPlayRate;
	}
	Montage->CompositeSections.Reset();
	// A newly authored montage has no data model to recalculate its length from yet.
	FFloatProperty* Length = FindFProperty<FFloatProperty>(UAnimSequenceBase::StaticClass(), TEXT("SequenceLength"));
	if (!Length) return false;
	Length->SetPropertyValue_InContainer(Montage, Start);
	Montage->AddAnimCompositeSection(TEXT("Aim"), 0.f);
	Montage->AddAnimCompositeSection(TEXT("Fire"), Aim->GetPlayLength());
	Montage->AddAnimCompositeSection(TEXT("Recover"), Aim->GetPlayLength() + (FireDuration > 0.f ? FireDuration : Fire->GetPlayLength()));
	Montage->CompositeSections[0].NextSectionName = TEXT("Aim");
	Montage->CompositeSections[1].NextSectionName = TEXT("Recover");
	Montage->CompositeSections[2].NextSectionName = TEXT("Recover");
	Montage->BlendIn.SetBlendTime(0.12f);
	Montage->BlendOut.SetBlendTime(0.15f);
	Montage->Notifies.Reset(); // Gameplay timing is owned by the gun GA.
	Montage->UpdateLinkableElements();
	Montage->PostEditChange();
	Montage->MarkPackageDirty();
	return FMath::IsNearlyEqual(Montage->GetPlayLength(), Start);
}

bool UGunnerAnimationEditorLibrary::ConnectCombatSlot(UAnimBlueprint* Blueprint)
{
	using namespace GunnerAnimationAuthoring;
	if (!Blueprint || !Blueprint->TargetSkeleton) return false;
	auto* Root = FindRoot(Blueprint);
	auto* Result = Root ? Root->FindPin(TEXT("Result"), EGPD_Input) : nullptr;
	if (!Result || Result->LinkedTo.Num() != 1) return false;
	UEdGraph* Graph = Root->GetGraph();
	auto* Slot = Cast<UAnimGraphNode_Slot>(Result->LinkedTo[0]->GetOwningNode());
	if (!Slot || Slot->Node.SlotName != SlotName)
	{
		UEdGraphPin* Source = Result->LinkedTo[0];
		Slot = NewObject<UAnimGraphNode_Slot>(Graph, NAME_None, RF_Transactional);
		Slot->Node.SlotName = SlotName;
		Graph->AddNode(Slot, true, false);
		Slot->CreateNewGuid();
		Slot->AllocateDefaultPins();
		Slot->NodePosX = Root->NodePosX - 240;
		Slot->NodePosY = Root->NodePosY;
		Result->BreakAllPinLinks();
		if (!Graph->GetSchema()->TryCreateConnection(Source, Slot->FindPin(TEXT("Source"), EGPD_Input))
			|| !Graph->GetSchema()->TryCreateConnection(Slot->FindPin(TEXT("Pose"), EGPD_Output), Result)) return false;
	}
	Blueprint->TargetSkeleton->RegisterSlotNode(SlotName);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
	return Blueprint->Status != BS_Error;
}

bool UGunnerAnimationEditorLibrary::SetGunnerCarryPose(UAnimBlueprint* Blueprint, UAnimSequence* Carry, bool bAuditOnly)
{
	using namespace GunnerAnimationAuthoring;
	if (!Blueprint || !Carry || Carry->IsValidAdditive() || Blueprint->TargetSkeleton != Carry->GetSkeleton()
		|| Carry->GetSkeleton()->GetReferenceSkeleton().FindBoneIndex(TEXT("spine_01")) == INDEX_NONE) return false;
	auto* Root = FindRoot(Blueprint);
	auto* Result = Root ? Root->FindPin(TEXT("Result"), EGPD_Input) : nullptr;
	if (!Result || Result->LinkedTo.Num() != 1) return false;
	auto* Slot = Cast<UAnimGraphNode_Slot>(Result->LinkedTo[0]->GetOwningNode());
	if (!Slot || Slot->Node.SlotName != SlotName) return false;
	auto* Input = Slot->FindPin(TEXT("Source"), EGPD_Input);
	if (!Input || Input->LinkedTo.Num() != 1) return false;
	auto* Prior = Input->LinkedTo[0];
	if (auto* Existing = Cast<UAnimGraphNode_LayeredBoneBlend>(Prior->GetOwningNode()))
	{
		auto* Upper = Existing->FindPin(TEXT("BlendPoses_0"), EGPD_Input);
		auto* Base = Existing->FindPin(TEXT("BasePose"), EGPD_Input);
		auto* Player = Upper && Upper->LinkedTo.Num() == 1
			? Cast<UAnimGraphNode_SequencePlayer>(Upper->LinkedTo[0]->GetOwningNode()) : nullptr;
		return Player && Player->Node.GetSequence() == Carry && Player->Node.IsLooping()
			&& Base && Base->LinkedTo.Num() == 1 && Existing->Node.bMeshSpaceRotationBlend
			&& Existing->Node.LayerSetup.Num() == 1 && Existing->Node.LayerSetup[0].BranchFilters.Num() == 1
			&& Existing->Node.LayerSetup[0].BranchFilters[0].BoneName == TEXT("spine_01")
			&& Slot->Node.bAlwaysUpdateSourcePose;
	}
	if (bAuditOnly) return false;

	// Keep locomotion and its pelvis underneath the full-body action slot.
	auto* Graph = Slot->GetGraph();
	Graph->Modify();
	Slot->Modify();
	Root->Modify();
	Slot->Node.bAlwaysUpdateSourcePose = true;
	FGraphNodeCreator<UAnimGraphNode_SequencePlayer> PlayerCreator(*Graph);
	auto* Player = PlayerCreator.CreateNode(false);
	Player->Node.SetSequence(Carry);
	Player->Node.SetLoopAnimation(true);
	Player->NodePosX = Slot->NodePosX;
	Player->NodePosY = Slot->NodePosY + 190;
	PlayerCreator.Finalize();
	FGraphNodeCreator<UAnimGraphNode_LayeredBoneBlend> BlendCreator(*Graph);
	auto* Blend = BlendCreator.CreateNode(false);
	Blend->Node.bMeshSpaceRotationBlend = true;
	auto& Filter = Blend->Node.LayerSetup[0].BranchFilters.AddDefaulted_GetRef();
	Filter.BoneName = TEXT("spine_01");
	Filter.BlendDepth = 1;
	Blend->NodePosX = Slot->NodePosX + 360;
	Blend->NodePosY = Slot->NodePosY;
	BlendCreator.Finalize();
	Slot->NodePosX += 750;
	Root->NodePosX += 750;
	Input->BreakAllPinLinks();
	const auto* Schema = Graph->GetSchema();
	if (!Schema->TryCreateConnection(Prior, Blend->FindPin(TEXT("BasePose"), EGPD_Input))
		|| !Schema->TryCreateConnection(Player->FindPin(TEXT("Pose"), EGPD_Output), Blend->FindPin(TEXT("BlendPoses_0"), EGPD_Input))
		|| !Schema->TryCreateConnection(Blend->FindPin(TEXT("Pose"), EGPD_Output), Input)) return false;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
	return Blueprint->Status != BS_Error && SetGunnerCarryPose(Blueprint, Carry, true);
}

bool UGunnerAnimationEditorLibrary::AuditCombatAssets(UAnimBlueprint* Blueprint, UAnimMontage* Montage)
{
	using namespace GunnerAnimationAuthoring;
	if (!Blueprint || !Montage || Blueprint->Status == BS_Error || Blueprint->TargetSkeleton != Montage->GetSkeleton()
		|| Montage->SlotAnimTracks.Num() != 1 || Montage->SlotAnimTracks[0].SlotName != SlotName
		|| Montage->CompositeSections.Num() != 3) return false;
	auto* Root = FindRoot(Blueprint);
	auto* Result = Root ? Root->FindPin(TEXT("Result"), EGPD_Input) : nullptr;
	const auto* Slot = Result && Result->LinkedTo.Num() == 1 ? Cast<UAnimGraphNode_Slot>(Result->LinkedTo[0]->GetOwningNode()) : nullptr;
	if (!Slot || Slot->Node.SlotName != SlotName || Slot->FindPin(TEXT("Source"), EGPD_Input)->LinkedTo.Num() != 1) return false;
	for (const FName Section : {FName(TEXT("Aim")), FName(TEXT("Fire")), FName(TEXT("Recover"))})
		if (Montage->GetSectionIndex(Section) == INDEX_NONE) return false;
	for (const FAnimSegment& Segment : Montage->SlotAnimTracks[0].AnimTrack.AnimSegments)
		if (!Segment.GetAnimReference() || Segment.GetAnimReference()->IsValidAdditive()) return false;
	UE_LOG(LogTemp, Display, TEXT("GUNNER_ANIMATION_ASSETS_OK: montage sections, full-body slot and skeleton verified."));
	return true;
}
