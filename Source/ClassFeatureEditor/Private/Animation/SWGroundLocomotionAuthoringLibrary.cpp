#include "Animation/SWGroundLocomotionAuthoringLibrary.h"

#include "Algo/AllOf.h"
#include "Animation/AnimBlueprint.h"
#include "AnimationBlueprintLibrary.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"
#include "Animation/Skeleton.h"
#include "Animation/MotionMatchingAnimInstance.h"
#include "Animation/SWAnimNotifyState_GroundTransition.h"
#include "Animation/SWMoverGroundAnimInstance.h"
#include "AnimGraphNode_Base.h"
#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_BlendListByInt.h"
#include "AnimGraphNode_BlendSpacePlayer.h"
#include "AnimGraphNode_ComponentToLocalSpace.h"
#include "AnimGraphNode_CopyBone.h"
#include "AnimGraphNode_LayeredBoneBlend.h"
#include "AnimGraphNode_LegIK.h"
#include "AnimGraphNode_LinkedAnimGraph.h"
#include "AnimGraphNode_LinkedAnimLayer.h"
#include "AnimGraphNode_LocalToComponentSpace.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_SaveCachedPose.h"
#include "AnimGraphNode_SequenceEvaluator.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_StateMachineBase.h"
#include "AnimGraphNode_TransitionResult.h"
#include "AnimGraphNode_TwoWayBlend.h"
#include "AnimGraphNode_UseCachedPose.h"
#include "AnimPose.h"
#include "AnimationStateMachineGraph.h"
#include "AnimStateTransitionNode.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BlendStack/AnimNode_BlendStack.h"
#include "BoneControllers/AnimNode_FootPlacement.h"
#include "CollisionChannels.h"
#include "Chooser.h"
#include "EdGraphSchema_K2.h"
#include "EdGraphUtilities.h"
#include "EnumColumn.h"
#include "Kismet/KismetMathLibrary.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "K2Node_CallFunction.h"
#include "K2Node_FunctionEntry.h"
#include "K2Node_FunctionResult.h"
#include "K2Node_Event.h"
#include "K2Node_Variable.h"
#include "K2Node_MakeStruct.h"
#include "Misc/PackageName.h"
#include "ObjectChooser_Asset.h"
#include "OutputStructColumn.h"
#include "PoseSearch/AnimNode_PoseSearchHistoryCollector.h"
#include "PoseSearch/Chooser/PoseSearchChooserColumn.h"
#include "PoseSearch/PoseSearchDerivedData.h"
#include "PoseSearch/PoseSearchIndex.h"
#include "PoseSearch/PoseSearchAnimNotifies.h"
#include "PoseSearch/PoseSearchDatabase.h"
#include "PoseSearch/PoseSearchTrajectoryLibrary.h"
#include "PoseSearch/PoseSearchSchema.h"
#include "Serialization/ArchiveReplaceObjectRef.h"
#include "Serialization/JsonSerializer.h"

namespace
{
bool ConfigureGroundRootYaw(UAnimBlueprint* Blueprint);
bool BindNativeGraphValue(UEdGraph& Graph, UEdGraphNode& Node, FName PinName, FName Function);
bool BindMoverEvaluatorSequence(UAnimBlueprint* Blueprint, FName Tag, FName Method);
bool MakeMoverLandingVariant(const USkeleton& Skeleton, UAnimSequence* Sequence, bool bMoving,
	FSWMovingLandingVariant& Out);

bool CanCreateGroundAsset(const FString& PackageName)
{
	return PackageName.StartsWith(TEXT("/Game/Locomotion/Ground/")) &&
		FPackageName::IsValidLongPackageName(PackageName) && !FindPackage(nullptr, *PackageName) &&
		!FPackageName::DoesPackageExist(PackageName);
}

template<typename Enum>
void AddEnumBinding(UChooserTable& Table, FName Name, Enum FSWGroundLocomotionQuery::*Member,
	const TArray<FSWGroundDatabaseRow>& Rows)
{
	FEnumColumn& Column = Table.ColumnsStructs.AddDefaulted_GetRef().InitializeAs<FEnumColumn>();
	FEnumContextProperty& Input = Column.InputValue.InitializeAs<FEnumContextProperty>();
	Input.Binding.Enum = StaticEnum<Enum>();
	Input.Binding.PropertyBindingChain.Add(Name);
	for (const auto& Row : Rows)
	{
		FChooserEnumRowData& Cell = Column.RowValues.AddDefaulted_GetRef();
		Cell.Value = uint8(Row.Query.*Member);
		Cell.ValueName = Input.Binding.Enum->GetNameByValue(Cell.Value);
		if (Name == GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, Gait) &&
			(Row.Query.Phase == ESWGroundLocomotionPhase::Idle || Row.Query.Phase == ESWGroundLocomotionPhase::TurnInPlace))
		{
			Cell.Comparison = EEnumColumnCellValueComparison::MatchAny;
		}
	}
}

void SetGroundChooserRows(UChooserTable& Table, const TArray<FSWGroundDatabaseRow>& Rows)
{
	Table.ResultsStructs.Reset();
	Table.DisabledRows.Reset();
	Table.ColumnsStructs.Reset();
	for (const auto& Row : Rows)
	{
		Table.ResultsStructs.AddDefaulted_GetRef().InitializeAs<FAssetChooser>().Asset = Row.Database;
	}
	AddEnumBinding(Table, GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, Style), &FSWGroundLocomotionQuery::Style, Rows);
	AddEnumBinding(Table, GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, Gait), &FSWGroundLocomotionQuery::Gait, Rows);
	AddEnumBinding(Table, GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, Phase), &FSWGroundLocomotionQuery::Phase, Rows);
	AddEnumBinding(Table, GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, SourceGait), &FSWGroundLocomotionQuery::SourceGait, Rows);
	Table.Compile(true);
	Table.MarkPackageDirty();
}

bool IsValidGroundChooserRow(const FSWGroundDatabaseRow& Row)
{
	const FSWGroundLocomotionQuery& Query = Row.Query;
	const TCHAR* StyleRoot = Query.Style == ESWGroundLocomotionStyle::Neutral
		? TEXT("/Game/Locomotion/Ground/Neutral/") : TEXT("/Game/Locomotion/Ground/Relaxed/");
	return IsValid(Row.Database) && Row.Database->GetPackage()->GetName().StartsWith(StyleRoot)
		&& (Query.SourceGait == ESWGroundSourceGait::Unspecified ||
			(Query.Phase == ESWGroundLocomotionPhase::GaitTransition && uint8(Query.SourceGait) != uint8(Query.Gait)));
}
}

UPoseSearchDatabase* USWGroundLocomotionAuthoringLibrary::CreateGroundDatabase(const FString& PackageName,
	UPoseSearchSchema* Schema, const TArray<UAnimSequence*>& Clips)
{
	if (!IsValid(Schema) || Clips.IsEmpty() || !CanCreateGroundAsset(PackageName))
	{
		return nullptr;
	}

	const FString StyleRoot = FPackageName::GetLongPackagePath(FPackageName::GetLongPackagePath(PackageName)) + TEXT("/");
	const USkeleton* Skeleton = Schema->GetSkeleton(UE::PoseSearch::DefaultRole);
	TSet<const UAnimSequence*> Seen;
	for (const UAnimSequence* Clip : Clips)
	{
		if (!IsValid(Clip) || !Skeleton || Clip->GetSkeleton() != Skeleton || Seen.Contains(Clip) ||
			!Clip->GetPackage()->GetName().StartsWith(StyleRoot))
		{
			return nullptr;
		}
		Seen.Add(Clip);
	}

	UPackage* Package = CreatePackage(*PackageName);
	auto* Database = NewObject<UPoseSearchDatabase>(Package, FName(FPackageName::GetShortName(PackageName)),
		RF_Public | RF_Standalone | RF_Transactional);
	Database->Schema = Schema;
	for (UAnimSequence* Clip : Clips)
	{
		FPoseSearchDatabaseAnimationAsset Entry;
		Entry.AnimAsset = Clip;
		Database->AddAnimationAsset(Entry);
	}
	FAssetRegistryModule::AssetCreated(Database);
	Database->PostEditChange();
	Database->MarkPackageDirty();
	return Database;
}

UChooserTable* USWGroundLocomotionAuthoringLibrary::CreateGroundChooser(const FString& PackageName,
	const TArray<FSWGroundDatabaseRow>& Rows)
{
	if (Rows.IsEmpty() || !CanCreateGroundAsset(PackageName))
	{
		return nullptr;
	}

	TSet<uint32> Keys;
	for (const auto& Row : Rows)
	{
		const bool bStationary = Row.Query.Phase == ESWGroundLocomotionPhase::Idle || Row.Query.Phase == ESWGroundLocomotionPhase::TurnInPlace;
		const uint32 Key = uint32(Row.Query.Style) << 24 | uint32(Row.Query.Phase) << 16 |
			uint32(Row.Query.SourceGait) << 8 | (bStationary ? 0u : uint32(Row.Query.Gait));
		if (!IsValidGroundChooserRow(Row) || Keys.Contains(Key))
		{
			return nullptr;
		}
		Keys.Add(Key);
	}

	UPackage* Package = CreatePackage(*PackageName);
	auto* Table = NewObject<UChooserTable>(Package, FName(FPackageName::GetShortName(PackageName)), RF_Public | RF_Standalone | RF_Transactional);
	Table->OutputObjectType = UPoseSearchDatabase::StaticClass();
	Table->ContextData.AddDefaulted_GetRef().InitializeAs<FContextObjectTypeStruct>().Struct = FSWGroundLocomotionQuery::StaticStruct();
	SetGroundChooserRows(*Table, Rows);
	FAssetRegistryModule::AssetCreated(Table);
	return Table;
}

namespace
{
bool UpsertGroundChooserRows(UChooserTable* Chooser, const TArray<FSWGroundDatabaseRow>& Rows,
	ESWGroundLocomotionPhase Phase)
{
	if (!Chooser || Chooser->OutputObjectType != UPoseSearchDatabase::StaticClass() || Rows.IsEmpty()
		|| Chooser->DisabledRows.Contains(true))
	{
		return false;
	}
	TSet<uint32> NewKeys;
	for (const auto& Row : Rows)
	{
		const auto& Query = Row.Query;
		const uint32 Key = uint32(Query.Style) << 16 | uint32(Query.Gait) << 8 | uint32(Query.SourceGait);
		if (Query.Phase != Phase || !IsValidGroundChooserRow(Row) || NewKeys.Contains(Key) ||
			(Phase == ESWGroundLocomotionPhase::GaitTransition && Query.SourceGait == ESWGroundSourceGait::Unspecified))
		{
			return false;
		}
		NewKeys.Add(Key);
	}

	const bool bKnownColumns = Algo::AllOf(Chooser->ColumnsStructs, [](const FInstancedStruct& Column)
	{
		const auto* EnumColumn = Column.GetPtr<FEnumColumn>();
		const auto* Input = EnumColumn ? EnumColumn->InputValue.GetPtr<FEnumContextProperty>() : nullptr;
		return Input && Input->Binding.PropertyBindingChain.Num() == 1 && (
			Input->Binding.PropertyBindingChain[0] == GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, Style) ||
			Input->Binding.PropertyBindingChain[0] == GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, Gait) ||
			Input->Binding.PropertyBindingChain[0] == GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, Phase) ||
			Input->Binding.PropertyBindingChain[0] == GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, SourceGait));
	});
	if (!bKnownColumns)
	{
		return false;
	}

	const bool bHasSourceGaitColumn = Chooser->ColumnsStructs.ContainsByPredicate([](const FInstancedStruct& Column)
	{
		const auto* EnumColumn = Column.GetPtr<FEnumColumn>();
		const auto* Input = EnumColumn ? EnumColumn->InputValue.GetPtr<FEnumContextProperty>() : nullptr;
		return Input && Input->Binding.PropertyBindingChain.Contains(GET_MEMBER_NAME_CHECKED(FSWGroundLocomotionQuery, SourceGait));
	});

	TArray<FSWGroundDatabaseRow> AllRows;
	for (const ESWGroundLocomotionStyle Style : {ESWGroundLocomotionStyle::Neutral, ESWGroundLocomotionStyle::Relaxed})
	{
		for (const ESWGroundLocomotionPhase GroundPhase : {ESWGroundLocomotionPhase::Idle, ESWGroundLocomotionPhase::Loop,
			ESWGroundLocomotionPhase::Start, ESWGroundLocomotionPhase::Stop, ESWGroundLocomotionPhase::Pivot,
			ESWGroundLocomotionPhase::MovingTurn, ESWGroundLocomotionPhase::GaitTransition, ESWGroundLocomotionPhase::TurnInPlace,
			ESWGroundLocomotionPhase::LateralCycle})
		{
			for (const ESWPlayerGait Gait : {ESWPlayerGait::Walk, ESWPlayerGait::Run, ESWPlayerGait::Sprint})
			{
				if (Gait != ESWPlayerGait::Run && (GroundPhase == ESWGroundLocomotionPhase::Idle || GroundPhase == ESWGroundLocomotionPhase::TurnInPlace))
				{
					continue;
				}
				for (const ESWGroundSourceGait SourceGait : {ESWGroundSourceGait::Unspecified, ESWGroundSourceGait::Walk,
					ESWGroundSourceGait::Run, ESWGroundSourceGait::Sprint})
				{
					const bool bSpecific = SourceGait != ESWGroundSourceGait::Unspecified;
					if (bSpecific && (GroundPhase != ESWGroundLocomotionPhase::GaitTransition || uint8(SourceGait) == uint8(Gait)))
					{
						continue;
					}
					FSWGroundLocomotionQuery Query;
					Query.Style = Style;
					Query.Gait = Gait;
					Query.Phase = GroundPhase;
					Query.SourceGait = SourceGait;
					const auto* Added = Rows.FindByPredicate([&Query](const FSWGroundDatabaseRow& Row)
					{
						return Row.Query.Style == Query.Style && Row.Query.Gait == Query.Gait &&
							Row.Query.Phase == Query.Phase && Row.Query.SourceGait == Query.SourceGait;
					});
					UPoseSearchDatabase* Database = Added ? Added->Database.Get() : nullptr;
					if (!Added && (!bSpecific || bHasSourceGaitColumn))
					{
						Database = USWGroundLocomotionLibrary::SelectDatabase(Chooser, Query);
					}
					if (Database)
					{
						auto& Row = AllRows.AddDefaulted_GetRef();
						Row.Query = Query;
						Row.Database = Database;
					}
				}
			}
		}
	}

	Chooser->Modify();
	SetGroundChooserRows(*Chooser, AllRows);
	return true;
}
}

bool USWGroundLocomotionAuthoringLibrary::AddLateralCycleDatabases(UChooserTable* Chooser,
	const TArray<FSWGroundDatabaseRow>& Rows)
{
	TArray<TPair<UPoseSearchDatabase*, TArray<FPoseSearchDatabaseAnimationAsset>>> Prepared;
	for (const FSWGroundDatabaseRow& Row : Rows)
	{
		UPoseSearchDatabase* Database = Row.Database;
		const TCHAR* DatabaseName = Row.Query.Gait == ESWPlayerGait::Walk ? TEXT("PSD_Walk_LateralCycle") : TEXT("PSD_Run_LateralCycle");
		if (!Database || Row.Query.Gait == ESWPlayerGait::Sprint || Database->GetFName() != DatabaseName)
		{
			return false;
		}
		auto& Entries = Prepared.Emplace_GetRef(Database, TArray<FPoseSearchDatabaseAnimationAsset>()).Value;
		for (int32 Index = 0; Index < Database->GetNumAnimationAssets(); ++Index)
		{
			const auto* Entry = Database->GetDatabaseAnimationAsset(Index);
			const auto* Clip = Entry ? Cast<UAnimSequence>(Entry->GetAnimationAsset()) : nullptr;
			const auto* Block = Clip ? Clip->Notifies.FindByPredicate([](const FAnimNotifyEvent& Event)
			{
				return Event.NotifyStateClass && Event.NotifyStateClass->IsA<UAnimNotifyState_PoseSearchBlockTransition>();
			}) : nullptr;
			constexpr float Window = 0.25f;
			if (!Clip || Clip->GetPlayLength() <= 4.f * Window)
			{
				return false;
			}
			const float Length = Clip->GetPlayLength();
			const auto VelocityOver = [Clip](float Begin, float End)
			{
				return (Clip->ExtractRootTrackTransform(FAnimExtractContext(double(End)), nullptr).GetLocation()
					- Clip->ExtractRootTrackTransform(FAnimExtractContext(double(Begin)), nullptr).GetLocation()) / (End - Begin);
			};
			float TurnStart = Block ? Block->GetTriggerTime() : Window;
			if (!Block)
			{
				const FVector Approach = VelocityOver(0.f, 2.f * Window).GetSafeNormal2D();
				for (float At = Window; At + Window < Length; At += 0.05f)
				{
					if (VelocityOver(At, At + Window).GetSafeNormal2D().Dot(Approach) < 0.95)
					{
						TurnStart = At;
						break;
					}
				}
			}
			const FVector TerminalVelocity = VelocityOver(Length - 2.f * Window, Length);
			const FVector TerminalDirection = TerminalVelocity.GetSafeNormal2D();
			const double TerminalSpeed = TerminalVelocity.Size2D();
			float TailStart = Length;
			for (float At = Length - Window; At > TurnStart; At -= 0.05f)
			{
				const FVector Velocity = VelocityOver(At, At + Window);
				if (FMath::Abs(Velocity.Dot(TerminalDirection) - TerminalSpeed) > 0.2 * TerminalSpeed ||
					Velocity.GetSafeNormal2D().Dot(TerminalDirection) < 0.95)
				{
					break;
				}
				TailStart = At;
			}
			const float Begin = FMath::Max(0.f, TurnStart - Window);
			const float End = FMath::Min(Length, FMath::Max(TailStart + Window, Begin + 2.f * Window));
			Entries.Add_GetRef(*Entry).SetSamplingRange(FFloatInterval(Begin, End));
		}
		if (Entries.IsEmpty())
		{
			return false;
		}
	}
	if (!UpsertGroundChooserRows(Chooser, Rows, ESWGroundLocomotionPhase::LateralCycle))
	{
		return false;
	}
	for (auto& [Database, Entries] : Prepared)
	{
		Database->Modify();
		for (int32 Index = Database->GetNumAnimationAssets() - 1; Index >= 0; --Index)
		{
			Database->RemoveAnimationAssetAt(Index);
		}
		for (const FPoseSearchDatabaseAnimationAsset& Entry : Entries)
		{
			Database->AddAnimationAsset(Entry);
		}
		Database->PostEditChange();
		Database->MarkPackageDirty();
	}
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::AddGroundTurnDatabases(UChooserTable* Chooser,
	const TArray<FSWGroundDatabaseRow>& Rows)
{
	return UpsertGroundChooserRows(Chooser, Rows, ESWGroundLocomotionPhase::MovingTurn);
}

bool USWGroundLocomotionAuthoringLibrary::AddGroundGaitTransitionDatabases(UChooserTable* Chooser,
	const TArray<FSWGroundDatabaseRow>& Rows)
{
	return UpsertGroundChooserRows(Chooser, Rows, ESWGroundLocomotionPhase::GaitTransition);
}

bool USWGroundLocomotionAuthoringLibrary::RestoreEarlyGroundTransition(UAnimSequenceBase* Sequence, int32 EventIndex,
	FName NotifyName, float TriggerTime, float Duration, ESWPlayerGait ReferenceGait)
{
	if (!IsValid(Sequence) || !Sequence->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/")) ||
		!Sequence->Notifies.IsValidIndex(EventIndex) || Duration <= 0.f)
	{
		return false;
	}

	FAnimNotifyEvent& Event = Sequence->Notifies[EventIndex];
	const bool bKnownState = !Event.NotifyStateClass || Event.NotifyStateClass->IsA<USWAnimNotifyState_GroundTransition>() ||
		Event.NotifyStateClass->GetClass()->GetName() == TEXT("BP_NotifyState_EarlyTransition_C");
	if (Event.Notify || !bKnownState || Event.NotifyName != NotifyName ||
		!FMath::IsNearlyEqual(Event.GetTriggerTime(), TriggerTime, 1.e-4f) ||
		!FMath::IsNearlyEqual(Event.Duration, Duration, 1.e-4f))
	{
		return false;
	}

	Sequence->Modify();
	auto* State = NewObject<USWAnimNotifyState_GroundTransition>(Sequence, NAME_None, RF_Transactional);
	State->ReferenceGait = ReferenceGait;
	Event.NotifyStateClass = State;
	Event.NotifyName = FName(*State->GetNotifyName());
	Sequence->RefreshCacheData();
	Sequence->MarkPackageDirty();
	return true;
}

int32 USWGroundLocomotionAuthoringLibrary::RestoreTransitionNotifies(UAnimSequenceBase* Target,
	const UAnimSequenceBase* Original)
{
	if (!IsValid(Target) || !IsValid(Original) || Target == Original
		|| (!Target->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/Strafe/Sequences/"))
			&& !Target->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/Gasp58/Sequences/")))
		|| !Original->GetPackage()->GetName().StartsWith(TEXT("/Game/Characters/UEFN_Mannequin/Animations/"))
		|| Target->GetFName() != Original->GetFName()
		|| !FMath::IsNearlyEqual(Target->GetPlayLength(), Original->GetPlayLength(), 1.e-4f))
	{
		return INDEX_NONE;
	}

	const FName NotifyName(TEXT("BP_NotifyState_EarlyTransition_C"));
	TArray<TPair<FAnimNotifyEvent*, const FAnimNotifyEvent*>> Missing;
	for (const FAnimNotifyEvent& SourceEvent : Original->Notifies)
	{
		if (SourceEvent.NotifyName != NotifyName)
		{
			continue;
		}

		FAnimNotifyEvent* TargetEvent = Target->Notifies.FindByPredicate([&SourceEvent](const FAnimNotifyEvent& Event)
		{
			return Event.Guid == SourceEvent.Guid;
		});
		if (!SourceEvent.Guid.IsValid() || !SourceEvent.NotifyStateClass
			|| SourceEvent.NotifyStateClass->GetClass()->GetFName() != NotifyName
			|| !TargetEvent || TargetEvent->NotifyName != NotifyName || TargetEvent->Notify
			|| !FMath::IsNearlyEqual(TargetEvent->GetTriggerTime(), SourceEvent.GetTriggerTime(), 1.e-4f)
			|| !FMath::IsNearlyEqual(TargetEvent->Duration, SourceEvent.Duration, 1.e-4f))
		{
			return INDEX_NONE;
		}
		if (!TargetEvent->NotifyStateClass)
		{
			Missing.Emplace(TargetEvent, &SourceEvent);
		}
	}

	if (!Missing.IsEmpty())
	{
		Target->Modify();
		for (const auto& Pair : Missing)
		{
			Pair.Key->NotifyStateClass = DuplicateObject<UAnimNotifyState>(Pair.Value->NotifyStateClass, Target);
		}
		Target->RefreshCacheData();
		Target->MarkPackageDirty();
	}
	return Missing.Num();
}

bool USWGroundLocomotionAuthoringLibrary::AddGroundClips(UPoseSearchDatabase* Database, const TArray<UAnimSequence*>& Clips)
{
	if (!IsValid(Database) || !IsValid(Database->Schema) || Clips.IsEmpty())
	{
		return false;
	}
	const FString DatabasePackage = Database->GetPackage()->GetName();
	if (!DatabasePackage.StartsWith(TEXT("/Game/Locomotion/Ground/")))
	{
		return false;
	}

	const FString StyleRoot = FPackageName::GetLongPackagePath(FPackageName::GetLongPackagePath(DatabasePackage)) + TEXT("/");
	const USkeleton* Skeleton = Database->Schema->GetSkeleton(UE::PoseSearch::DefaultRole);
	for (const UAnimSequence* Clip : Clips)
	{
		if (!IsValid(Clip) || !Skeleton || Clip->GetSkeleton() != Skeleton ||
			!Clip->GetPackage()->GetName().StartsWith(StyleRoot))
		{
			return false;
		}
	}

	TSet<const UObject*> IndexedClips;
	for (int32 Index = 0; Index < Database->GetNumAnimationAssets(); ++Index)
	{
		IndexedClips.Add(Database->GetAnimationAsset(Index));
	}

	bool bChanged = false;
	for (UAnimSequence* Clip : Clips)
	{
		if (IndexedClips.Contains(Clip))
		{
			continue;
		}
		if (!bChanged)
		{
			Database->Modify();
			bChanged = true;
		}
		FPoseSearchDatabaseAnimationAsset Entry;
		Entry.AnimAsset = Clip;
		Database->AddAnimationAsset(Entry);
		IndexedClips.Add(Clip);
	}
	if (bChanged)
	{
		Database->PostEditChange();
		Database->MarkPackageDirty();
	}
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigurePlayerGroundGraph(UAnimBlueprint* Blueprint, UChooserTable* Chooser,
	ESWGroundLocomotionStyle Style)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<UMotionMatchingAnimInstance>() ||
		!Chooser || Chooser->OutputObjectType != UPoseSearchDatabase::StaticClass())
	{
		return false;
	}

	TArray<UEdGraph*> Graphs;
	Blueprint->GetAllGraphs(Graphs);
	UAnimGraphNode_Base* HistoryNode = nullptr;
	for (UEdGraph* Graph : Graphs)
	{
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			if (Node && Node->GetClass()->GetFName() == TEXT("AnimGraphNode_PoseSearchHistoryCollector"))
			{
				if (HistoryNode)
				{
					return false;
				}
				HistoryNode = Cast<UAnimGraphNode_Base>(Node);
			}
		}
	}
	if (!HistoryNode)
	{
		return false;
	}

	const FStructProperty* CollectorProperty = FindFProperty<FStructProperty>(HistoryNode->GetClass(), TEXT("Node"));
	if (!CollectorProperty || CollectorProperty->Struct != FAnimNode_PoseSearchHistoryCollector::StaticStruct())
	{
		return false;
	}
	auto* Collector = CollectorProperty->ContainerPtrToValuePtr<FAnimNode_PoseSearchHistoryCollector>(HistoryNode);
	TArray<FName> RequiredCurves = Collector->CollectedCurves;
	for (const FInstancedStruct& Entry : Chooser->ResultsStructs)
	{
		const FAssetChooser* DatabaseChoice = Entry.GetPtr<FAssetChooser>();
		const auto* Database = DatabaseChoice ? Cast<UPoseSearchDatabase>(DatabaseChoice->Asset) : nullptr;
		const auto* Role = Database && Database->Schema ? Database->Schema->GetRoledSkeleton(UE::PoseSearch::DefaultRole) : nullptr;
		if (!Role)
		{
			return false;
		}
		for (FName Curve : Role->RequiredCurves)
		{
			RequiredCurves.AddUnique(Curve);
		}
	}

	Blueprint->Modify();
	const FName HistoryTag = HistoryNode->GetTag().IsNone() ? FName(TEXT("GroundPoseHistory")) : HistoryNode->GetTag();
	if (HistoryNode->GetTag() != HistoryTag || Collector->CollectedCurves != RequiredCurves)
	{
		HistoryNode->Modify();
		HistoryNode->SetTag(HistoryTag);
		Collector->CollectedCurves = MoveTemp(RequiredCurves);
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
	}
	if (!Blueprint->GeneratedClass || Blueprint->Status == BS_Error)
	{
		return false;
	}
	auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject<UMotionMatchingAnimInstance>();
	Defaults->Modify();
	Defaults->GroundDatabaseChooser = Chooser;
	Defaults->GroundLocomotionStyle = Style;
	Defaults->GroundPoseHistoryTag = HistoryTag;
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	Blueprint->MarkPackageDirty();
	return true;
}

namespace
{
TSharedRef<FJsonObject> DescribeAnimationField(const FProperty& Property)
{
	auto Result = MakeShared<FJsonObject>();
	Result->SetStringField(TEXT("name"), Property.GetName());
	Result->SetStringField(TEXT("authored_name"), Property.GetAuthoredName());
	Result->SetStringField(TEXT("type"), Property.GetCPPType());

	const FEnumProperty* EnumProperty = CastField<FEnumProperty>(&Property);
	const FByteProperty* ByteProperty = CastField<FByteProperty>(&Property);
	const UEnum* Enum = EnumProperty ? EnumProperty->GetEnum() : ByteProperty ? ByteProperty->Enum.Get() : nullptr;
	if (Enum)
	{
		TArray<TSharedPtr<FJsonValue>> Values;
		for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
		{
			auto Value = MakeShared<FJsonObject>();
			Value->SetStringField(TEXT("name"), Enum->GetNameStringByIndex(Index));
			Value->SetStringField(TEXT("display"), Enum->GetDisplayNameTextByIndex(Index).ToString());
			Value->SetNumberField(TEXT("value"), Enum->GetValueByIndex(Index));
			Values.Add(MakeShared<FJsonValueObject>(Value));
		}
		Result->SetArrayField(TEXT("values"), MoveTemp(Values));
	}

	if (const auto* StructProperty = CastField<FStructProperty>(&Property); StructProperty && StructProperty->Struct)
	{
		Result->SetStringField(TEXT("struct"), StructProperty->Struct->GetPathName());
		if (StructProperty->Struct->GetOutermost()->GetName().StartsWith(TEXT("/Game/")))
		{
			TArray<TSharedPtr<FJsonValue>> Fields;
			for (TFieldIterator<FProperty> It(StructProperty->Struct); It; ++It)
			{
				Fields.Add(MakeShared<FJsonValueObject>(DescribeAnimationField(**It)));
			}
			Result->SetArrayField(TEXT("fields"), MoveTemp(Fields));
		}
	}
	return Result;
}
}

FString USWGroundLocomotionAuthoringLibrary::DescribeGroundAnimationContract(
	UAnimBlueprint* Blueprint, const TArray<FName>& Members)
{
	if (!Blueprint || !Blueprint->GeneratedClass)
	{
		return {};
	}

	auto Report = MakeShared<FJsonObject>();
	for (const FName Name : Members)
	{
		if (const FProperty* Property = FindFProperty<FProperty>(Blueprint->GeneratedClass, Name))
		{
			Report->SetObjectField(Name.ToString(), DescribeAnimationField(*Property));
		}
	}
	FString Result;
	FJsonSerializer::Serialize(Report, TJsonWriterFactory<>::Create(&Result));
	return Result;
}

namespace
{
UK2Node_CallFunction* AddGroundNativeCall(UEdGraph& Graph, FName FunctionName, int32 X, int32 Y)
{
	const UFunction* Function = USWMoverGroundAnimInstance::StaticClass()->FindFunctionByName(FunctionName);
	if (!Function)
	{
		return nullptr;
	}
	Graph.Modify();
	auto* Node = NewObject<UK2Node_CallFunction>(&Graph, NAME_None, RF_Transactional);
	Node->SetFromFunction(Function);
	Node->CreateNewGuid();
	Node->NodePosX = X;
	Node->NodePosY = Y;
	Graph.AddNode(Node, false, false);
	Node->AllocateDefaultPins();
	return Node;
}

bool MoveGroundPin(UEdGraphPin* OldPin, UEdGraphPin* NewPin)
{
	return OldPin && NewPin && !OldPin->LinkedTo.IsEmpty() &&
		GetDefault<UEdGraphSchema_K2>()->MovePinLinks(*OldPin, *NewPin).Response != CONNECT_RESPONSE_DISALLOW;
}

bool ConnectGroundPins(UEdGraphPin* From, UEdGraphPin* To)
{
	return From && To && GetDefault<UEdGraphSchema_K2>()->TryCreateConnection(From, To);
}

UK2Node_CallFunction* FindGroundNativeCall(const UEdGraph& Graph, FName FunctionName)
{
	for (UEdGraphNode* Node : Graph.Nodes)
	{
		auto* Call = Cast<UK2Node_CallFunction>(Node);
		if (Call && Call->FunctionReference.GetMemberName() == FunctionName)
		{
			return Call;
		}
	}
	return nullptr;
}

bool ReplaceGroundChooserCalls(UEdGraphNode& OldChooser, UK2Node_CallFunction& NewCall)
{
	UEdGraphPin* OldThen = OldChooser.FindPin(UEdGraphSchema_K2::PN_Then, EGPD_Output);
	return MoveGroundPin(OldChooser.FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input),
			NewCall.FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input)) &&
		MoveGroundPin(OldThen ? OldThen : OldChooser.FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Output),
			NewCall.FindPin(UEdGraphSchema_K2::PN_Then, EGPD_Output)) &&
		MoveGroundPin(OldChooser.FindPin(TEXT("Result"), EGPD_Output), NewCall.FindPin(TEXT("Result"), EGPD_Output));
}

bool BindMatchingGroundChooser(UEdGraph& Graph)
{
	const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundLoopDatabases);
	if (FindGroundNativeCall(Graph, Method))
	{
		return true;
	}
	auto* Old = FindObject<UEdGraphNode>(&Graph, TEXT("K2Node_EvaluateChooser2_0"));
	if (!Old || Old->GetClass()->GetFName() != TEXT("K2Node_EvaluateChooser2"))
	{
		return false;
	}
	auto* Call = AddGroundNativeCall(Graph, Method, Old->NodePosX, Old->NodePosY);
	if (!Call || !ReplaceGroundChooserCalls(*Old, *Call))
	{
		return false;
	}
	Old->DestroyNode();
	return true;
}

bool BindGroundGraphBranch(UEdGraph& Graph)
{
	const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundGraphBranch);
	if (FindGroundNativeCall(Graph, Method))
	{
		return true;
	}
	auto* Branch = FindObject<UAnimGraphNode_Base>(&Graph, TEXT("AnimGraphNode_BlendListByInt_0"));
	UEdGraphPin* Index = Branch ? Branch->FindPin(TEXT("ActiveChildIndex"), EGPD_Input) : nullptr;
	if (!Index)
	{
		return false;
	}
	auto* Call = AddGroundNativeCall(Graph, Method, Branch->NodePosX - 260, Branch->NodePosY + 225);
	if (!Call)
	{
		return false;
	}
	Branch->Modify();
	Branch->RemoveBindings(Index->PinName);
	Index->BreakAllPinLinks();
	return ConnectGroundPins(Call->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), Index);
}

bool BindMatchingInterrupt(UEdGraph& Graph)
{
	const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, ResolveGroundInterrupt);
	if (FindGroundNativeCall(Graph, Method))
	{
		return true;
	}
	auto* SetDatabases = FindGroundNativeCall(Graph, TEXT("SetDatabasesToSearch"));
	UEdGraphPin* Interrupt = SetDatabases ? SetDatabases->FindPin(TEXT("InterruptMode"), EGPD_Input) : nullptr;
	if (!Interrupt || Interrupt->LinkedTo.Num() != 1)
	{
		return false;
	}
	auto* Call = AddGroundNativeCall(Graph, Method, SetDatabases->NodePosX - 260, SetDatabases->NodePosY + 225);
	return Call && MoveGroundPin(Interrupt, Call->FindPin(TEXT("Original"), EGPD_Input)) &&
		ConnectGroundPins(Call->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), Interrupt);
}

UEdGraphPin* FindStructMemberPin(UK2Node_MakeStruct& Node, const TCHAR* AuthoredName)
{
	for (TFieldIterator<FProperty> It(Node.StructType); It; ++It)
	{
		FString FieldName = It->GetAuthoredName();
		FieldName.ReplaceInline(TEXT(" "), TEXT(""));
		if (FieldName == AuthoredName)
		{
			return Node.FindPin(It->GetFName(), EGPD_Input);
		}
	}
	return nullptr;
}

bool BindStateControllerChooser(UEdGraph& Graph)
{
	const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, MatchGroundStatePose);
	if (FindGroundNativeCall(Graph, Method))
	{
		return true;
	}
	auto* Old = FindObject<UEdGraphNode>(&Graph, TEXT("K2Node_EvaluateChooser2_3"));
	auto* Entry = FindObject<UK2Node_FunctionEntry>(&Graph, TEXT("K2Node_FunctionEntry_0"));
	UEdGraphPin* OldOutputs = Old ? Old->FindPin(TEXT("S_CHT_MoverCharacterAnimations_OUT"), EGPD_Output) : nullptr;
	UScriptStruct* OutputType = OldOutputs ? Cast<UScriptStruct>(OldOutputs->PinType.PinSubCategoryObject.Get()) : nullptr;
	UEdGraphPin* State = Entry ? Entry->FindPin(TEXT("StateMachineState"), EGPD_Output) : nullptr;
	if (!Old || Old->GetClass()->GetFName() != TEXT("K2Node_EvaluateChooser2") || !OutputType || !State)
	{
		UE_LOG(LogTemp, Error, TEXT("Ground State Controller pins present: chooser=%s output struct=%s state=%d"),
			*GetNameSafe(Old), *GetNameSafe(OutputType), State != nullptr);
		return false;
	}

	auto* Call = AddGroundNativeCall(Graph, Method, Old->NodePosX, Old->NodePosY);
	auto* Outputs = NewObject<UK2Node_MakeStruct>(&Graph, NAME_None, RF_Transactional);
	Outputs->StructType = OutputType;
	Outputs->bMadeAfterOverridePinRemoval = true;
	Outputs->CreateNewGuid();
	Outputs->NodePosX = Old->NodePosX + 260;
	Outputs->NodePosY = Old->NodePosY + 150;
	Graph.AddNode(Outputs, false, false);
	Outputs->AllocateDefaultPins();

	if (!Call)
	{
		return false;
	}
	const bool bState = ConnectGroundPins(State, Call->FindPin(TEXT("State"), EGPD_Input));
	const bool bHistory = MoveGroundPin(Old->FindPin(TEXT("PoseHistoryReference"), EGPD_Input), Call->FindPin(TEXT("PoseHistory"), EGPD_Input));
	const bool bStart = ConnectGroundPins(Call->FindPin(TEXT("StartTime"), EGPD_Output), FindStructMemberPin(*Outputs, TEXT("StartTime")));
	const bool bBlend = ConnectGroundPins(Call->FindPin(TEXT("BlendTime"), EGPD_Output), FindStructMemberPin(*Outputs, TEXT("BlendTime")));
	const bool bOutput = MoveGroundPin(OldOutputs, Outputs->FindPin(OutputType->GetFName(), EGPD_Output));
	const bool bReplace = ReplaceGroundChooserCalls(*Old, *Call);
	if (!bState || !bHistory || !bStart || !bBlend || !bOutput || !bReplace)
	{
		UE_LOG(LogTemp, Error, TEXT("Ground State Controller wiring: state=%d history=%d start=%d blend=%d output=%d chooser=%d"),
			bState, bHistory, bStart, bBlend, bOutput, bReplace);
		return false;
	}
	Old->DestroyNode();
	return true;
}

bool BindGroundStopTransition(UEdGraph& AnimGraph, const TCHAR* StopState = TEXT("Idle Transition"))
{
	const auto* Machine = FindObject<UAnimGraphNode_StateMachineBase>(&AnimGraph, TEXT("AnimGraphNode_StateMachine_2"));
	if (!Machine || !Machine->EditorStateMachineGraph)
	{
		return false;
	}
	for (UEdGraphNode* Node : Machine->EditorStateMachineGraph->Nodes)
	{
		auto* Edge = Cast<UAnimStateTransitionNode>(Node);
		const UAnimStateNodeBase* From = Edge ? Edge->GetPreviousState() : nullptr;
		const UAnimStateNodeBase* To = Edge ? Edge->GetNextState() : nullptr;
		if (!From || !To || From->GetStateName() != StopState || To->GetStateName() != TEXT("Idle Loop"))
		{
			continue;
		}
		UEdGraph* Rule = Edge->GetBoundGraph();
		if (!Rule || Edge->bAutomaticRuleBasedOnSequencePlayerInState)
		{
			return false;
		}
		const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, ResolveGroundStopTransition);
		if (FindGroundNativeCall(*Rule, Method))
		{
			return true;
		}
		for (UEdGraphNode* RuleNode : Rule->Nodes)
		{
			if (auto* Result = Cast<UAnimGraphNode_TransitionResult>(RuleNode))
			{
				UEdGraphPin* CanEnter = Result->FindPin(TEXT("bCanEnterTransition"), EGPD_Input);
				auto* Call = AddGroundNativeCall(*Rule, Method, Result->NodePosX - 260, Result->NodePosY + 150);
				return Call && MoveGroundPin(CanEnter, Call->FindPin(TEXT("Original"), EGPD_Input)) &&
					ConnectGroundPins(Call->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), CanEnter);
			}
		}
	}
	return false;
}

template<typename T>
void PlaceGroundAnimNode(T& Node, UEdGraph& Graph, int32 X, int32 Y)
{
	Node.CreateNewGuid();
	Node.NodePosX = X;
	Node.NodePosY = Y;
	Graph.AddNode(&Node, false, false);
	Node.AllocateDefaultPins();
}

bool BindGroundUpperBodySlot(UEdGraph& Graph, USkeleton& Skeleton)
{
	const FName SlotName(TEXT("UpperBody"));
	const FName SpineBone(TEXT("spine_01"));
	for (UEdGraphNode* Node : Graph.Nodes)
	{
		if (const auto* Slot = Cast<UAnimGraphNode_Slot>(Node); Slot && Slot->Node.SlotName == SlotName)
		{
			return true;
		}
	}

	auto* Root = FindObject<UAnimGraphNode_Root>(&Graph, TEXT("AnimGraphNode_Root_0"));
	UEdGraphPin* Result = Root ? Root->FindPin(TEXT("Result"), EGPD_Input) : nullptr;
	if (!Result || Result->LinkedTo.Num() != 1 || Skeleton.GetReferenceSkeleton().FindBoneIndex(SpineBone) == INDEX_NONE ||
		!Skeleton.ContainsSlotName(SlotName))
	{
		return false;
	}

	Graph.Modify();
	const int32 X = Root->NodePosX;
	const int32 Y = Root->NodePosY;
	auto* Cache = NewObject<UAnimGraphNode_SaveCachedPose>(&Graph, NAME_None, RF_Transactional);
	Cache->CacheName = TEXT("Ground Before Upper Body Montage");
	PlaceGroundAnimNode(*Cache, Graph, X, Y + 190);
	auto* BasePose = NewObject<UAnimGraphNode_UseCachedPose>(&Graph, NAME_None, RF_Transactional);
	BasePose->SaveCachedPoseNode = Cache;
	PlaceGroundAnimNode(*BasePose, Graph, X + 245, Y - 130);
	auto* UpperPose = NewObject<UAnimGraphNode_UseCachedPose>(&Graph, NAME_None, RF_Transactional);
	UpperPose->SaveCachedPoseNode = Cache;
	PlaceGroundAnimNode(*UpperPose, Graph, X + 245, Y + 70);
	auto* UpperSlot = NewObject<UAnimGraphNode_Slot>(&Graph, NAME_None, RF_Transactional);
	UpperSlot->Node.SlotName = SlotName;
	PlaceGroundAnimNode(*UpperSlot, Graph, X + 475, Y + 70);
	auto* Blend = NewObject<UAnimGraphNode_LayeredBoneBlend>(&Graph, NAME_None, RF_Transactional);
	FBranchFilter& Filter = Blend->Node.LayerSetup[0].BranchFilters.AddDefaulted_GetRef();
	Filter.BoneName = SpineBone;
	Filter.BlendDepth = 1;
	Blend->Node.bMeshSpaceRotationBlend = true;
	PlaceGroundAnimNode(*Blend, Graph, X + 690, Y - 60);
	Root->Modify();
	Root->NodePosX = X + 945;

	UEdGraphPin* GroundPose = Result->LinkedTo[0];
	Result->BreakAllPinLinks();
	const UEdGraphSchema* Schema = Graph.GetSchema();
	return Schema->TryCreateConnection(GroundPose, Cache->FindPin(TEXT("Pose"), EGPD_Input)) &&
		Schema->TryCreateConnection(BasePose->FindPin(TEXT("Pose"), EGPD_Output), Blend->FindPin(TEXT("BasePose"), EGPD_Input)) &&
		Schema->TryCreateConnection(UpperPose->FindPin(TEXT("Pose"), EGPD_Output), UpperSlot->FindPin(TEXT("Source"), EGPD_Input)) &&
		Schema->TryCreateConnection(UpperSlot->FindPin(TEXT("Pose"), EGPD_Output), Blend->FindPin(TEXT("BlendPoses_0"), EGPD_Input)) &&
		Schema->TryCreateConnection(Blend->FindPin(TEXT("Pose"), EGPD_Output), Result);
}
}

int32 USWGroundLocomotionAuthoringLibrary::RemapLocomotionChooser(UChooserTable* Chooser,
	const TMap<UObject*, UObject*>& Replacements)
{
	if (!Chooser || Replacements.IsEmpty() ||
		(!Chooser->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/Strafe/"))
			&& !Chooser->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/Gasp58/"))))
	{
		return INDEX_NONE;
	}
	for (const TPair<UObject*, UObject*>& Mapping : Replacements)
	{
		if (!Mapping.Key || !Mapping.Value || Mapping.Key == Mapping.Value
			|| Mapping.Key->GetClass() != Mapping.Value->GetClass())
		{
			return INDEX_NONE;
		}
	}

	Chooser->Modify();
	FArchiveReplaceObjectRef<UObject> Replace(Chooser, Replacements,
		EArchiveReplaceObjectFlags::IgnoreOuterRef | EArchiveReplaceObjectFlags::IgnoreArchetypeRef);
	Chooser->Compile(true);
	Chooser->MarkPackageDirty();
	return Replace.GetCount();
}

bool USWGroundLocomotionAuthoringLibrary::ReadUnindexedPoseRows(UPoseSearchDatabase* Database, TArray<int32>& UnindexedRows)
{
	using namespace UE::PoseSearch;
	UnindexedRows.Reset();
	if (!Database || (!Database->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/Strafe/Choosers/"))
			&& !Database->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/Gasp58/Choosers/")))
		|| FAsyncPoseSearchDatabasesManagement::RequestAsyncBuildIndex(Database,
			ERequestAsyncBuildFlag::ContinueRequest) != EAsyncBuildIndexResult::Success)
	{
		return false;
	}

	TBitArray<> HasSamples(false, Database->GetNumAnimationAssets());
	for (const FSearchIndexAsset& IndexedAsset : Database->GetSearchIndex().Assets)
	{
		HasSamples[IndexedAsset.GetSourceAssetIdx()] = true;
	}
	for (int32 Row = 0; Row < HasSamples.Num(); ++Row)
	{
		if (!HasSamples[Row])
		{
			UnindexedRows.Add(Row);
		}
	}
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::BindMoverLocomotionSnapshot(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->TargetSkeleton
		|| (Blueprint->GetPackage()->GetName() != TEXT("/Game/Locomotion/Ground/Animation/Authoring/ABP_StrafeMoverReference")
			&& Blueprint->GetPackage()->GetName() != TEXT("/Game/Locomotion/Ground/Animation/ABP_Gasp58MoverMannyStage")))
	{
		return false;
	}
	UEdGraph* Snapshot = FindObject<UEdGraph>(Blueprint, TEXT("Update_PropertiesFromCharacter"));
	const FStructProperty* Properties = FindFProperty<FStructProperty>(Blueprint->GeneratedClass, TEXT("CharacterProperties"));
	const UClass* NativeClass = USWMoverGroundAnimInstance::StaticClass();
	if (!Snapshot || !Properties || !Properties->Struct || Properties->Struct->GetFName() != TEXT("S_CharacterPropertiesForAnimation"))
	{
		return false;
	}
	if (Blueprint->ParentClass == NativeClass)
	{
		return Blueprint->Status != BS_Error;
	}
	if (Blueprint->ParentClass != UAnimInstance::StaticClass())
	{
		return false;
	}

	Blueprint->Modify();
	Snapshot->Modify();
	Blueprint->ParentClass = USWMoverGroundAnimInstance::StaticClass();
	// The sample's interface messages write to the same fields as the project
	// Mover snapshot. Give the native publisher exclusive ownership.
	const auto Nodes = Snapshot->Nodes;
	for (UEdGraphNode* Node : Nodes)
	{
		if (Node && !Node->IsA<UK2Node_FunctionEntry>() && !Node->IsA<UK2Node_FunctionResult>())
		{
			Node->DestroyNode();
		}
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
	return Blueprint->GeneratedClass && Blueprint->Status != BS_Error;
}

bool USWGroundLocomotionAuthoringLibrary::BindMoverGroundGraph(UAnimBlueprint* Blueprint, UChooserTable* Chooser,
	ESWGroundLocomotionStyle Style)
{
	UClass* NativeClass = USWMoverGroundAnimInstance::StaticClass();
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->TargetSkeleton ||
		(Blueprint->ParentClass != UAnimInstance::StaticClass() && Blueprint->ParentClass != NativeClass) ||
		!Blueprint->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/Animation/")) ||
		!Chooser || Chooser->OutputObjectType != UPoseSearchDatabase::StaticClass())
	{
		return false;
	}

	UEdGraph* SnapshotGraph = FindObject<UEdGraph>(Blueprint, TEXT("Update_PropertiesFromCharacter"));
	UEdGraph* MatchingGraph = FindObject<UEdGraph>(Blueprint, TEXT("Update_MotionMatching"));
	UEdGraph* StateGraph = FindObject<UEdGraph>(Blueprint, TEXT("SetBlendStackAnimFromChooser"));
	UEdGraph* AnimGraph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	if (!SnapshotGraph || !MatchingGraph || !StateGraph || !AnimGraph ||
		!FindFProperty<FStructProperty>(Blueprint->GeneratedClass, TEXT("CharacterProperties")))
	{
		return false;
	}

	Blueprint->Modify();
	Blueprint->ParentClass = NativeClass;
	if (!BindGroundGraphBranch(*AnimGraph))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not bind the ground graph branch on %s"), *Blueprint->GetPathName());
		return false;
	}
	if (!BindMatchingGroundChooser(*MatchingGraph))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not bind Motion Matching chooser on %s"), *Blueprint->GetPathName());
		return false;
	}
	if (!BindMatchingInterrupt(*MatchingGraph))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not bind Motion Matching interrupt on %s"), *Blueprint->GetPathName());
		return false;
	}
	if (!BindStateControllerChooser(*StateGraph))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not bind State Controller chooser on %s"), *Blueprint->GetPathName());
		return false;
	}
	if (!BindGroundStopTransition(*AnimGraph))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not bind the Idle Transition completion on %s"), *Blueprint->GetPathName());
		return false;
	}
	if (!BindGroundUpperBodySlot(*AnimGraph, *Blueprint->TargetSkeleton))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not bind the UpperBody montage slot on %s"), *Blueprint->GetPathName());
		return false;
	}

	// The previous getter required the sample Pawn interface. NativeUpdateAnimation
	// has already published CharacterProperties before Blueprint graph update.
	SnapshotGraph->Modify();
	const auto SnapshotNodes = SnapshotGraph->Nodes;
	for (UEdGraphNode* Node : SnapshotNodes)
	{
		if (Node && !Node->IsA<UK2Node_FunctionEntry>() && !Node->IsA<UK2Node_FunctionResult>())
		{
			Node->DestroyNode();
		}
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	if (!Blueprint->GeneratedClass || Blueprint->Status == BS_Error)
	{
		return false;
	}
	auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	Defaults->Modify();
	Defaults->GroundDatabaseChooser = Chooser;
	Defaults->GroundLocomotionStyle = Style;
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	Blueprint->MarkPackageDirty();
	return true;
}

namespace
{
UK2Node* FindCmcChooser(UEdGraph& Graph)
{
	UK2Node* Found = nullptr;
	for (UEdGraphNode* Node : Graph.Nodes)
	{
		if (Node && Node->GetClass()->GetFName() == TEXT("K2Node_EvaluateChooser2"))
		{
			if (Found)
			{
				return nullptr;
			}
			Found = Cast<UK2Node>(Node);
		}
	}
	return Found;
}

UK2Node_CallFunction* BindCmcChooserQuery(UEdGraph& Graph, UK2Node& Chooser, UChooserTable& Table, FName Method)
{
	auto* Property = FindFProperty<FObjectPropertyBase>(Chooser.GetClass(), TEXT("Chooser"));
	if (!Property)
	{
		return nullptr;
	}
	Chooser.Modify();
	// The donor context fed Self into a sample AnimBP class pin. The replacement
	// table reads the native query struct, so the old consumer must not survive as an orphan.
	for (UEdGraphPin* Pin : Chooser.Pins)
	{
		if (Pin && Pin->Direction == EGPD_Input && Pin->PinType.PinCategory == UEdGraphSchema_K2::PC_Object)
		{
			Pin->BreakAllPinLinks();
		}
	}
	Property->SetObjectPropertyValue_InContainer(&Chooser, &Table);
	FPropertyChangedEvent Event(Property);
	Chooser.PostEditChangeProperty(Event);

	auto* Read = FindGroundNativeCall(Graph, Method);
	if (!Read)
	{
		Read = AddGroundNativeCall(Graph, Method, Chooser.NodePosX - 260, Chooser.NodePosY + 145);
	}
	const FName QueryPin = FSWGroundLocomotionQuery::StaticStruct()->GetFName();
	UEdGraphPin* ActualInput = Chooser.FindPin(QueryPin, EGPD_Input);
	UEdGraphPin* BoundOutput = Read ? Read->GetReturnValuePin() : nullptr;
	return ActualInput && BoundOutput && (ActualInput->LinkedTo.Contains(BoundOutput) ||
		ConnectGroundPins(BoundOutput, ActualInput)) ? Read : nullptr;
}

FProperty* FindCmcOutputMember(const UScriptStruct& Struct, const TCHAR* Name)
{
	for (TFieldIterator<FProperty> It(&Struct); It; ++It)
	{
		if (It->GetAuthoredName() == Name || It->GetName().StartsWith(FString(Name) + TEXT("_")))
		{
			return *It;
		}
	}
	return nullptr;
}
bool ConfigureCmcFootPlacement(UEdGraph& Graph)
{
	auto* Placement = FindObject<UAnimGraphNode_Base>(&Graph, TEXT("AnimGraphNode_FootPlacement_0"));
	const auto* Property = Placement ? FindFProperty<FStructProperty>(Placement->GetClass(), TEXT("Node")) : nullptr;
	if (!Property || Property->Struct != FAnimNode_FootPlacement::StaticStruct())
	{
		return false;
	}

	Placement->Modify();
	auto* Node = Property->ContainerPtrToValuePtr<FAnimNode_FootPlacement>(Placement);
	Node->PelvisSettings.ActorMovementCompensationMode = EActorMovementCompensationMode::ComponentSpace;
	Node->TraceSettings.SimpleTraceChannel = UEngineTypes::ConvertToTraceType(ECC_FootPlacement);
	Node->TraceSettings.ComplexTraceChannel = UEngineTypes::ConvertToTraceType(ECC_FootPlacement);
	return true;
}

bool BindCmcTrajectoryPredictor(UAnimBlueprint& Blueprint)
{
	auto* Graph = FindObject<UEdGraph>(&Blueprint, TEXT("Update_Trajectory"));
	if (!Graph)
	{
		return false;
	}
	const FName ReadMethod = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundTrajectoryPredictor);
	if (FindGroundNativeCall(*Graph, ReadMethod))
	{
		return true;
	}
	auto* Generator = FindObject<UK2Node_CallFunction>(Graph, TEXT("K2Node_CallFunction_4"));
	if (!Generator || !Generator->FindPin(TEXT("InAnimInstance")) || !Generator->FindPin(TEXT("InTrajectoryData")))
	{
		return false;
	}

	Graph->Modify();
	Generator->Modify();
	for (const FName Obsolete : {FName(TEXT("InAnimInstance")), FName(TEXT("InTrajectoryData"))})
	{
		Generator->FindPin(Obsolete)->BreakAllPinLinks();
	}
	const FName GenerateMethod = GET_FUNCTION_NAME_CHECKED(UPoseSearchTrajectoryLibrary, PoseSearchGenerateTransformTrajectoryWithPredictor);
	Generator->SetFromFunction(UPoseSearchTrajectoryLibrary::StaticClass()->FindFunctionByName(GenerateMethod));
	Generator->ReconstructNode();
	auto* Read = AddGroundNativeCall(*Graph, ReadMethod, Generator->NodePosX - 250, Generator->NodePosY + 125);
	return Read && ConnectGroundPins(Read->GetReturnValuePin(), Generator->FindPin(TEXT("InPredictor"), EGPD_Input))
		&& Generator->GetExecPin() && !Generator->GetExecPin()->LinkedTo.IsEmpty()
		&& Generator->GetThenPin() && !Generator->GetThenPin()->LinkedTo.IsEmpty()
		&& Generator->FindPin(TEXT("OutTrajectory"), EGPD_Output)
		&& !Generator->FindPin(TEXT("OutTrajectory"), EGPD_Output)->LinkedTo.IsEmpty();
}

bool BindCmcLocomotionSetup(UAnimBlueprint& Blueprint)
{
	auto* Graph = FindObject<UEdGraph>(&Blueprint, TEXT("Update_CVarDrivenVariables"));
	const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundGraphBranch);
	if (!Graph)
	{
		return false;
	}
	if (FindGroundNativeCall(*Graph, Method))
	{
		return true;
	}
	auto* SampleSetup = FindObject<UK2Node_CallFunction>(Graph, TEXT("K2Node_CallFunction_8"));
	const auto* CVar = SampleSetup ? SampleSetup->FindPin(TEXT("VariableName"), EGPD_Input) : nullptr;
	auto* Exec = SampleSetup ? SampleSetup->GetExecPin() : nullptr;
	auto* Then = SampleSetup ? SampleSetup->GetThenPin() : nullptr;
	auto* Value = SampleSetup ? SampleSetup->GetReturnValuePin() : nullptr;
	if (!CVar || CVar->DefaultValue != TEXT("DDCVar.LocomotionSetupCMC") ||
		!Exec || Exec->LinkedTo.Num() != 1 || !Then || Then->LinkedTo.Num() != 1 || !Value || Value->LinkedTo.Num() != 1)
	{
		return false;
	}

	// The pose branch and the sample's state-facing/foot behavior must read the same setup.
	Graph->Modify();
	auto* Read = AddGroundNativeCall(*Graph, Method, SampleSetup->NodePosX, SampleSetup->NodePosY + 90);
	UEdGraphPin* Upstream = Exec->LinkedTo[0];
	UEdGraphPin* Downstream = Then->LinkedTo[0];
	UEdGraphPin* Setup = Value->LinkedTo[0];
	SampleSetup->DestroyNode();
	if (!Read || !ConnectGroundPins(Upstream, Downstream) || !ConnectGroundPins(Read->GetReturnValuePin(), Setup))
	{
		return false;
	}

	// Sample-only debug reads are obsolete in this player and otherwise warn every update.
	const auto Nodes = Graph->Nodes;
	for (UEdGraphNode* Node : Nodes)
	{
		auto* Call = Cast<UK2Node_CallFunction>(Node);
		const auto* Name = Call ? Call->FindPin(TEXT("VariableName"), EGPD_Input) : nullptr;
		if (Name && (Name->DefaultValue == TEXT("DDCvar.DrawCharacterDebugShapes") ||
			Name->DefaultValue == TEXT("DDCVar.ExperimentalStateMachine.Enable")))
		{
			Call->DestroyNode();
		}
	}
	return true;
}

bool BindCmcPlaybackRange(UEdGraph& Graph, UEdGraphPin& State)
{
	const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, PrepareCmcGroundPlayback);
	if (FindGroundNativeCall(Graph, Method))
	{
		return true;
	}

	auto* Write = FindObject<UEdGraphNode>(&Graph, TEXT("K2Node_SetFieldsInStruct_1"));
	UEdGraphPin* Exec = Write ? Write->FindPin(UEdGraphSchema_K2::PN_Execute, EGPD_Input) : nullptr;
	if (!Exec || Exec->LinkedTo.Num() != 1)
	{
		return false;
	}
	UEdGraphPin* Asset = nullptr;
	UEdGraphPin* Time = nullptr;
	for (UEdGraphPin* Pin : Write->Pins)
	{
		if (Pin && Pin->Direction == EGPD_Input && Pin->LinkedTo.Num() == 1)
		{
			const FString Name = Pin->PinName.ToString();
			if (Name.StartsWith(TEXT("Anim_")))
			{
				Asset = Pin;
			}
			else if (Name.StartsWith(TEXT("StartTime_")))
			{
				Time = Pin;
			}
		}
	}
	if (!Asset || !Time)
	{
		return false;
	}

	auto* Prepare = AddGroundNativeCall(Graph, Method, Write->NodePosX - 240, Write->NodePosY + 180);
	return Prepare && MoveGroundPin(Exec, Prepare->GetExecPin())
		&& MoveGroundPin(Asset, Prepare->FindPin(TEXT("SelectedAnimation"), EGPD_Input))
		&& MoveGroundPin(Time, Prepare->FindPin(TEXT("SelectedTime"), EGPD_Input))
		&& ConnectGroundPins(&State, Prepare->FindPin(TEXT("State"), EGPD_Input))
		&& ConnectGroundPins(Prepare->FindPin(TEXT("Animation"), EGPD_Output), Asset)
		&& ConnectGroundPins(Prepare->FindPin(TEXT("StartTime"), EGPD_Output), Time)
		&& ConnectGroundPins(Prepare->GetThenPin(), Exec);
}

bool SetCmcStateChooserSource(UChooserTable& StateTable, UChooserTable& GroundTable)
{
	const FContextObjectTypeStruct* OutputContext = StateTable.ContextData.Num() == 2
		? StateTable.ContextData[1].GetPtr<FContextObjectTypeStruct>() : nullptr;
	UScriptStruct* Type = OutputContext ? OutputContext->Struct.Get() : nullptr;
	const auto* UseSearch = Type ? CastField<FBoolProperty>(FindCmcOutputMember(*Type, TEXT("UseMM"))) : nullptr;
	const auto* BlendTime = Type ? CastField<FNumericProperty>(FindCmcOutputMember(*Type, TEXT("BlendTime"))) : nullptr;
	if (!UseSearch || !BlendTime || !BlendTime->IsFloatingPoint())
	{
		UE_LOG(LogTemp, Error, TEXT("CMC state output %s: %d contexts, type %s, UseMM %s, BlendTime %s"),
			*StateTable.GetPathName(), StateTable.ContextData.Num(), *GetNameSafe(Type), UseSearch ? *UseSearch->GetName() : TEXT("None"), BlendTime ? *BlendTime->GetName() : TEXT("None"));
		return false;
	}
	StateTable.Modify();
	StateTable.ResultsStructs.Reset();
	StateTable.DisabledRows.Reset();
	StateTable.ColumnsStructs.Reset();
	StateTable.ResultsStructs.AddDefaulted_GetRef().InitializeAs<FEvaluateChooser>().Chooser = &GroundTable;
	auto& Output = StateTable.ColumnsStructs.AddDefaulted_GetRef().InitializeAs<FOutputStructColumn>();
	auto& Binding = Output.InputValue.InitializeAs<FStructContextProperty>().Binding;
	Binding.StructType = Type;
	Binding.ContextIndex = 1;
	Binding.IsBoundToRoot = true;
	auto& Row = Output.RowValues.AddDefaulted_GetRef();
	Row.InitializeAs(Type);
	UseSearch->SetPropertyValue_InContainer(Row.GetMutableMemory(), true);
	BlendTime->SetFloatingPointPropertyValue(BlendTime->ContainerPtrToValuePtr<void>(Row.GetMutableMemory()), 0.2);
	StateTable.Compile(true);
	return true;
}

bool BindCmcStateSearchInputs(UEdGraph& Graph, UK2Node& Chooser, UChooserTable& Table)
{
	const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, ResolveCmcStateSearchInputs);
	if (FindGroundNativeCall(Graph, Method))
	{
		return Table.OutputObjectType == UPoseSearchDatabase::StaticClass();
	}
	UEdGraphPin* Result = Chooser.FindPin(TEXT("Result"), EGPD_Output);
	auto* Search = FindObject<UK2Node_CallFunction>(&Graph, TEXT("K2Node_CallFunction_0"));
	UEdGraphPin* SearchAssets = Search ? Search->FindPin(TEXT("AssetsToSearch"), EGPD_Input) : nullptr;
	if (!Result || Result->LinkedTo.Num() != 1 || !SearchAssets)
	{
		return false;
	}

	// The sample Result returned animations. Project rows return databases,
	// which the stock Pose Search call accepts, while its fallback still plays an animation.
	UEdGraphPin* Fallback = Result->LinkedTo[0];
	Chooser.Modify();
	Result->BreakAllPinLinks();
	Table.OutputObjectType = UPoseSearchDatabase::StaticClass();
	Table.Compile(true);
	Chooser.ReconstructNode();

	auto* Adapt = AddGroundNativeCall(Graph, Method, Chooser.NodePosX + 240, Chooser.NodePosY + 195);
	if (!Adapt ||
		!ConnectGroundPins(Chooser.FindPin(TEXT("Result"), EGPD_Output), Adapt->FindPin(TEXT("Databases"), EGPD_Input)) ||
		!ConnectGroundPins(Adapt->FindPin(TEXT("FallbackClips"), EGPD_Output), Fallback))
	{
		return false;
	}

	Search->Modify();
	SearchAssets->BreakAllPinLinks();
	return ConnectGroundPins(Adapt->FindPin(TEXT("SearchAssets"), EGPD_Output), SearchAssets);
}

}

bool USWGroundLocomotionAuthoringLibrary::ConfigurePlayerCmcRuntime(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->ParentClass || !Blueprint->ParentClass->IsChildOf(USWMoverGroundAnimInstance::StaticClass())
		|| !Blueprint->TargetSkeleton
		|| (Blueprint->GetPackage()->GetName() != TEXT("/Game/Anim_Logic/ABP_Player_Woman")
			&& Blueprint->GetPackage()->GetName() != TEXT("/Game/Anim_Logic/ABP_Player_Man")))
	{
		return false;
	}
	auto* Anim = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	auto* Settings = FindObject<UEdGraph>(Blueprint, TEXT("Update_CVarDrivenVariables"));
	auto* Entry = Settings ? FindObject<UK2Node_FunctionEntry>(Settings, TEXT("K2Node_FunctionEntry_0")) : nullptr;
	auto* Placement = Anim ? FindObject<UAnimGraphNode_Base>(Anim, TEXT("AnimGraphNode_FootPlacement_0")) : nullptr;
	auto* LegIK = Anim ? FindObject<UAnimGraphNode_LegIK>(Anim, TEXT("AnimGraphNode_LegIK_1")) : nullptr;
	const FName ComponentPoseName(TEXT("ComponentPose"));
	const FName EnabledName(TEXT("bAlphaBoolEnabled"));
	auto* PlacementInput = Placement ? Placement->FindPin(ComponentPoseName, EGPD_Input) : nullptr;
	auto* FootEnabled = Placement ? Placement->FindPin(EnabledName, EGPD_Input) : nullptr;
	auto* LegEnabled = LegIK ? LegIK->FindPin(EnabledName, EGPD_Input) : nullptr;
	auto* EntryExec = Entry ? Entry->FindPin(UEdGraphSchema_K2::PN_Then, EGPD_Output) : nullptr;
	if (!PlacementInput || PlacementInput->LinkedTo.Num() != 1 || !FootEnabled || !LegEnabled || !EntryExec)
	{
		return false;
	}
	const FName Refresh = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, RefreshCmcRuntimeSettings);
	const FName FootIK = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, UseGroundFootIK);
	if (FindGroundNativeCall(*Settings, Refresh) && FindGroundNativeCall(*Anim, FootIK))
	{
		return true;
	}
	UEdGraphPin* Pose = PlacementInput->LinkedTo[0];
	if (Pose->GetOwningNode()->GetFName() != TEXT("AnimGraphNode_LocalToComponentSpace_0")
		|| EntryExec->LinkedTo.Num() != 1
		|| EntryExec->LinkedTo[0]->GetOwningNode()->GetFName() != TEXT("K2Node_ExecutionSequence_0"))
	{
		return false;
	}
	const FName FootBones[] = {TEXT("foot_l"), TEXT("foot_r")};
	const FName TargetBones[] = {TEXT("ik_foot_l"), TEXT("ik_foot_r")};
	const FReferenceSkeleton& Skeleton = Blueprint->TargetSkeleton->GetReferenceSkeleton();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(FootBones); ++Index)
	{
		if (Skeleton.FindBoneIndex(FootBones[Index]) == INDEX_NONE || Skeleton.FindBoneIndex(TargetBones[Index]) == INDEX_NONE)
		{
			return false;
		}
	}

	Blueprint->Modify();
	Anim->Modify();
	Settings->Modify();
	const auto OldSettingsNodes = Settings->Nodes;
	auto* RefreshCall = AddGroundNativeCall(*Settings, Refresh, Entry->NodePosX + 350, Entry->NodePosY);
	auto* FootIKCall = AddGroundNativeCall(*Anim, FootIK, Placement->NodePosX - 300, Placement->NodePosY + 240);
	if (!RefreshCall || !FootIKCall)
	{
		return false;
	}
	for (UEdGraphNode* OldNode : OldSettingsNodes)
	{
		if (OldNode != Entry)
		{
			OldNode->DestroyNode();
		}
	}

	// Project retargeted poses guarantee the deform feet. Rebuild the IK targets
	// from the evaluated pose before the sample projects them onto the ground.
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(FootBones); ++Index)
	{
		auto* Copy = NewObject<UAnimGraphNode_CopyBone>(Anim, NAME_None, RF_Transactional);
		Copy->Node.SourceBone = FBoneReference(FootBones[Index]);
		Copy->Node.TargetBone = FBoneReference(TargetBones[Index]);
		Copy->Node.bCopyTranslation = true;
		Copy->Node.bCopyRotation = true;
		Copy->Node.ControlSpace = BCS_ComponentSpace;
		Anim->AddNode(Copy, false, false);
		Copy->CreateNewGuid();
		Copy->PostPlacedNewNode();
		Copy->AllocateDefaultPins();
		Copy->NodePosX = Placement->NodePosX - 500 + Index * 240;
		Copy->NodePosY = Placement->NodePosY - 220;
		if (!ConnectGroundPins(Pose, Copy->FindPin(ComponentPoseName, EGPD_Input)))
		{
			return false;
		}
		Pose = Copy->FindPin(TEXT("Pose"), EGPD_Output);
	}
	PlacementInput->BreakAllPinLinks();
	Placement->RemoveBindings(EnabledName);
	LegIK->RemoveBindings(EnabledName);
	FootEnabled->BreakAllPinLinks();
	LegEnabled->BreakAllPinLinks();
	if (!ConnectGroundPins(EntryExec, RefreshCall->GetExecPin()) || !ConnectGroundPins(Pose, PlacementInput)
		|| !ConnectGroundPins(FootIKCall->GetReturnValuePin(), FootEnabled)
		|| !ConnectGroundPins(FootIKCall->GetReturnValuePin(), LegEnabled))
	{
		return false;
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
	return Blueprint->Status != BS_Error;
}

bool USWGroundLocomotionAuthoringLibrary::BindCmcGroundChooserNodes(UAnimBlueprint* Blueprint,
	UChooserTable* GroundTable, ESWGroundLocomotionStyle Style)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->TargetSkeleton || !GroundTable ||
		GroundTable->ContextData.Num() != 1 || GroundTable->OutputObjectType != UPoseSearchDatabase::StaticClass() ||
		(!Blueprint->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/Animation/"))
			&& Blueprint->GetPackage()->GetName() != TEXT("/Game/Anim_Logic/ABP_Player_Woman")
			&& Blueprint->GetPackage()->GetName() != TEXT("/Game/Anim_Logic/ABP_Player_Man")))
	{
		return false;
	}

	auto* Snapshot = FindObject<UEdGraph>(Blueprint, TEXT("Update_PropertiesFromCharacter"));
	auto* Matching = FindObject<UEdGraph>(Blueprint, TEXT("Update_MotionMatching"));
	auto* State = FindObject<UEdGraph>(Blueprint, TEXT("SetBlendStackAnimFromChooser"));
	auto* Anim = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	auto* LoopChooser = Matching ? FindCmcChooser(*Matching) : nullptr;
	auto* StateChooser = State ? FindCmcChooser(*State) : nullptr;
	const auto* StateResult = StateChooser ? StateChooser->FindPin(TEXT("Result"), EGPD_Output) : nullptr;
	const auto* LoopResult = LoopChooser ? LoopChooser->FindPin(TEXT("Result"), EGPD_Output) : nullptr;
	auto* StateResultClass = StateResult ? Cast<UClass>(StateResult->PinType.PinSubCategoryObject.Get()) : nullptr;
	auto* LoopResultClass = LoopResult ? Cast<UClass>(LoopResult->PinType.PinSubCategoryObject.Get()) : nullptr;
	auto* Entry = State ? FindObject<UK2Node_FunctionEntry>(State, TEXT("K2Node_FunctionEntry_0")) : nullptr;
	auto* StateInput = Entry ? Entry->FindPin(TEXT("StateMachineState"), EGPD_Output) : nullptr;
	auto* OutputPin = StateChooser ? StateChooser->FindPin(TEXT("S_ChooserOutputs"), EGPD_Output) : nullptr;
	auto* OutputType = OutputPin ? Cast<UScriptStruct>(OutputPin->PinType.PinSubCategoryObject.Get()) : nullptr;
	auto* UseSearch = OutputType ? CastField<FBoolProperty>(FindCmcOutputMember(*OutputType, TEXT("UseMM"))) : nullptr;
	if (!Snapshot || !Anim || !StateInput || !StateResultClass || !LoopResultClass || !UseSearch ||
		!FindFProperty<FStructProperty>(Blueprint->GeneratedClass, TEXT("CharacterProperties")))
	{
		UE_LOG(LogTemp, Error, TEXT("Missing CMC Chooser contract on %s. State=%s Loop=%s Output=%s"),
			*Blueprint->GetPathName(), *GetNameSafe(StateResultClass), *GetNameSafe(LoopResultClass), *GetNameSafe(OutputType));
		return false;
	}

	if (auto* ExistingTable = FindObject<UChooserTable>(Blueprint, TEXT("GroundStateChoices")))
	{
		if (!BindCmcChooserQuery(*Matching, *LoopChooser, *GroundTable,
				GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundLoopChooserInput)))
		{
			UE_LOG(LogTemp, Error, TEXT("Could not share the CMC Motion Matching chooser on %s"), *Blueprint->GetPathName());
			return false;
		}
		if (!BindCmcStateSearchInputs(*State, *StateChooser, *ExistingTable)
			|| !SetCmcStateChooserSource(*ExistingTable, *GroundTable))
		{
			UE_LOG(LogTemp, Error, TEXT("Could not share the CMC State Controller chooser on %s"), *Blueprint->GetPathName());
			return false;
		}
		if (!BindCmcPlaybackRange(*State, *StateInput))
		{
			UE_LOG(LogTemp, Error, TEXT("Could not connect CMC Blend Stack playback on %s"), *Blueprint->GetPathName());
			return false;
		}
		if (!BindMatchingInterrupt(*Matching) || !BindCmcLocomotionSetup(*Blueprint) || !BindCmcTrajectoryPredictor(*Blueprint)
			|| !ConfigureGroundRootYaw(Blueprint) || !ConfigureCmcFootPlacement(*Anim)
			|| !BindGroundStopTransition(*Anim, TEXT("Transition to Idle")))
		{
			return false;
		}
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		return Blueprint->Status != BS_Error;
	}

	Blueprint->Modify();
	Blueprint->ParentClass = USWMoverGroundAnimInstance::StaticClass();
	auto* StateTable = NewObject<UChooserTable>(Blueprint, TEXT("GroundStateChoices"), RF_Transactional);
	StateTable->ContextData = GroundTable->ContextData;
	StateTable->OutputObjectType = StateResultClass;
	auto& Context = StateTable->ContextData.AddDefaulted_GetRef().InitializeAs<FContextObjectTypeStruct>();
	Context.Struct = OutputType;
	Context.Direction = EContextObjectDirection::Write;
	if (!SetCmcStateChooserSource(*StateTable, *GroundTable))
	{
		return false;
	}

	if (!BindCmcChooserQuery(*Matching, *LoopChooser, *GroundTable,
			GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundLoopChooserInput)))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not connect CMC Motion Matching query on %s"), *Blueprint->GetPathName());
		return false;
	}
	auto* ReadState = BindCmcChooserQuery(*State, *StateChooser, *StateTable,
		GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundStateChooserInput));
	if (!ReadState || !ConnectGroundPins(StateInput, ReadState->FindPin(TEXT("State"), EGPD_Input)))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not connect CMC State Controller query on %s"), *Blueprint->GetPathName());
		return false;
	}

	auto* OffsetRoot = FindObject<UAnimGraphNode_Base>(Anim, TEXT("AnimGraphNode_OffsetRootBone_0"));
	auto* StateStack = FindObject<UAnimGraphNode_Base>(Anim, TEXT("AnimGraphNode_BlendStack_3"));
	if (!OffsetRoot || !StateStack)
	{
		return false;
	}
	OffsetRoot->Modify();
	OffsetRoot->SetTag(TEXT("OffsetRoot"));
	StateStack->Modify();
	StateStack->SetTag(TEXT("State Machine Blend Stack"));

	// The project supplies CharacterProperties natively. The sample-only debug
	// function used a Drawer overload whose pins differ in this engine build.
	for (UEdGraph* Graph : { Snapshot, FindObject<UEdGraph>(Blueprint, TEXT("Debug_ExperimentalStateMachine")) })
	{
		if (!Graph)
		{
			continue;
		}
		Graph->Modify();
		const auto Nodes = Graph->Nodes;
		for (UEdGraphNode* Node : Nodes)
		{
			if (Node && !Node->IsA<UK2Node_FunctionEntry>() && !Node->IsA<UK2Node_FunctionResult>())
			{
				Node->DestroyNode();
			}
		}
	}
	if (!BindCmcStateSearchInputs(*State, *StateChooser, *StateTable)
		|| !BindCmcPlaybackRange(*State, *StateInput) || !BindMatchingInterrupt(*Matching)
		|| !BindCmcLocomotionSetup(*Blueprint) || !BindCmcTrajectoryPredictor(*Blueprint)
			|| !ConfigureGroundRootYaw(Blueprint) || !ConfigureCmcFootPlacement(*Anim)
			|| !BindGroundStopTransition(*Anim, TEXT("Transition to Idle")))
	{
		return false;
	}

	if (!BindGroundGraphBranch(*Anim))
	{
		return false;
	}

	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	if (!Blueprint->GeneratedClass || Blueprint->Status == BS_Error)
	{
		TArray<UEdGraph*> Graphs;
		Blueprint->GetAllGraphs(Graphs);
		for (const UEdGraph* Graph : Graphs)
		{
			for (const UEdGraphNode* Node : Graph->Nodes)
			{
				if (Node && Node->bHasCompilerMessage && Node->ErrorType == EMessageSeverity::Error)
				{
					UE_LOG(LogTemp, Error, TEXT("CMC compile error on %s/%s: %s"),
						*Graph->GetName(), *Node->GetName(), *Node->ErrorMsg);
				}
			}
		}
		return false;
	}
	auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	Defaults->Modify();
	Defaults->GroundDatabaseChooser = GroundTable;
	Defaults->GroundLocomotionStyle = Style;
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	Blueprint->MarkPackageDirty();
	return true;
}

namespace
{
bool InstallProjectPoseLink(UAnimBlueprint* Ground, UAnimBlueprint* ProjectPose, FName ProjectPoseTag, FName Condition)
{
	for (UEdGraph* Graph : Ground->FunctionGraphs)
	{
		if (!Graph || Graph->GetFName() != TEXT("AnimGraph"))
		{
			continue;
		}
		UAnimGraphNode_Root* Root = nullptr;
		for (UEdGraphNode* GraphNode : Graph->Nodes)
		{
			if (const auto* Linked = Cast<UAnimGraphNode_LinkedAnimGraph>(GraphNode); Linked && Linked->GetTag() == ProjectPoseTag)
			{
				return Linked->Node.InstanceClass == ProjectPose->GeneratedClass && FindGroundNativeCall(*Graph, Condition);
			}
			if (auto* GraphRoot = Cast<UAnimGraphNode_Root>(GraphNode))
			{
				Root = GraphRoot;
			}
		}
		UEdGraphPin* Result = Root ? Root->FindPin(TEXT("Result"), EGPD_Input) : nullptr;
		if (!Result || Result->LinkedTo.Num() != 1)
		{
			return false;
		}

		Ground->Modify();
		Graph->Modify();
		Root->Modify();
		const int32 X = Root->NodePosX;
		const int32 Y = Root->NodePosY;
		FGraphNodeCreator<UAnimGraphNode_LinkedAnimGraph> LinkCreator(*Graph);
		auto* Link = LinkCreator.CreateNode(false);
		Link->Node.InstanceClass = ProjectPose->GeneratedClass;
		Link->Node.bPropagateNotifiesToLinkedInstances = true;
		Link->NodePosX = X - 580;
		Link->NodePosY = Y - 270;
		LinkCreator.Finalize();
		Link->SetTag(ProjectPoseTag);

		FGraphNodeCreator<UAnimGraphNode_BlendListByBool> BlendCreator(*Graph);
		auto* Blend = BlendCreator.CreateNode(false);
		Blend->NodePosX = X - 280;
		Blend->NodePosY = Y;
		BlendCreator.Finalize();
		UK2Node_CallFunction* UseProject = AddGroundNativeCall(*Graph, Condition, X - 540, Y + 240);
		if (!UseProject || !ConnectGroundPins(UseProject->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output),
			Blend->FindPin(TEXT("bActiveValue"), EGPD_Input))
			|| !ConnectGroundPins(Link->FindPin(TEXT("Pose"), EGPD_Output), Blend->FindPin(TEXT("BlendPose_0"), EGPD_Input))
			|| !MoveGroundPin(Result, Blend->FindPin(TEXT("BlendPose_1"), EGPD_Input))
			|| !ConnectGroundPins(Blend->FindPin(TEXT("Pose"), EGPD_Output), Result))
		{
			return false;
		}
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Ground);
		FKismetEditorUtilities::CompileBlueprint(Ground);
		return Ground->GeneratedClass && Ground->Status != BS_Error;
	}
	return false;
}

}

bool USWGroundLocomotionAuthoringLibrary::InstallProjectAirAndWaterGraph(UAnimBlueprint* Ground, UAnimBlueprint* AirAndWater)
{
	if (!Ground || !AirAndWater || Ground == AirAndWater || !Ground->GeneratedClass || !AirAndWater->GeneratedClass
		|| !Ground->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>()
		|| !AirAndWater->GeneratedClass->IsChildOf<UMotionMatchingAnimInstance>()
		|| Ground->TargetSkeleton != AirAndWater->TargetSkeleton)
	{
		return false;
	}
	return InstallProjectPoseLink(Ground, AirAndWater, USWMoverGroundAnimInstance::ProjectAirAndWaterGraphTag,
		GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, UseProjectAirAndWaterPose));
}

bool USWGroundLocomotionAuthoringLibrary::InstallCmcMountedPose(UAnimBlueprint* Cmc, UAnimBlueprint* ProjectGround)
{
	if (!Cmc || !ProjectGround || Cmc == ProjectGround || !Cmc->TargetSkeleton
		|| Cmc->TargetSkeleton != ProjectGround->TargetSkeleton || !Cmc->GeneratedClass || !ProjectGround->GeneratedClass
		|| !Cmc->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>()
		|| !ProjectGround->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}
	return InstallProjectPoseLink(Cmc, ProjectGround, TEXT("SW Mounted Pose"),
		GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, UseProjectMountedPose));
}

bool USWGroundLocomotionAuthoringLibrary::InstallCmcProjectPoseBranches(UAnimBlueprint* Cmc,
	UAnimBlueprint* ProjectGround, UAnimBlueprint* ProjectSwim)
{
	if (!Cmc || !ProjectGround || !ProjectSwim || Cmc == ProjectGround || Cmc == ProjectSwim
		|| !Cmc->TargetSkeleton || Cmc->TargetSkeleton != ProjectGround->TargetSkeleton
		|| Cmc->TargetSkeleton != ProjectSwim->TargetSkeleton || !Cmc->GeneratedClass || !ProjectGround->GeneratedClass
		|| !Cmc->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>()
		|| !ProjectGround->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}

	auto* Target = FindObject<UEdGraph>(Cmc, TEXT("AnimGraph"));
	const auto* Source = FindObject<UEdGraph>(ProjectGround, TEXT("AnimGraph"));
	const FName ReadAirBranch = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetAirbornePoseBranch);
	if (!Target || !Source)
	{
		return false;
	}
	if (FindGroundNativeCall(*Target, ReadAirBranch))
	{
		return InstallProjectAirAndWaterGraph(Cmc, ProjectSwim);
	}
	const auto* Read = FindGroundNativeCall(*Source, ReadAirBranch);
	const UEdGraphPin* Choice = Read ? Read->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output) : nullptr;
	auto* SourceBlend = Choice && Choice->LinkedTo.Num() == 1
		? Cast<UAnimGraphNode_BlendListByInt>(Choice->LinkedTo[0]->GetOwningNode()) : nullptr;
	auto* FullBodySlot = FindObject<UAnimGraphNode_Slot>(Target, TEXT("AnimGraphNode_Slot_0"));
	UEdGraphPin* SlotSource = FullBodySlot ? FullBodySlot->FindPin(TEXT("Source"), EGPD_Input) : nullptr;
	if (!SourceBlend || !SlotSource || SlotSource->LinkedTo.Num() != 1 || FullBodySlot->Node.SlotName != TEXT("DefaultSlot"))
	{
		return false;
	}

	// Follow the existing airborne branch upstream, excluding its ground source.
	// This copies the authored distance/time sampling, evaluator tags and blends.
	TSet<UObject*> Nodes;
	TArray<UEdGraphNode*> Pending = {SourceBlend};
	while (!Pending.IsEmpty())
	{
		auto* Node = Pending.Pop(EAllowShrinking::No);
		bool bAlreadyVisited = false;
		Nodes.Add(Node, &bAlreadyVisited);
		if (bAlreadyVisited)
		{
			continue;
		}
		for (const UEdGraphPin* Pin : Node->Pins)
		{
			if (Pin && Pin->Direction == EGPD_Input && (Node != SourceBlend || Pin->PinName != TEXT("BlendPose_0")))
			{
				for (const UEdGraphPin* Link : Pin->LinkedTo)
				{
					Pending.Add(Link->GetOwningNode());
				}
			}
		}
	}
	FString Text;
	FEdGraphUtilities::ExportNodesToText(Nodes, Text);
	if (!FEdGraphUtilities::CanImportNodesFromText(Target, Text))
	{
		return false;
	}

	Cmc->Modify();
	Target->Modify();
	TSet<UEdGraphNode*> Imported;
	FEdGraphUtilities::ImportNodesFromText(Target, Text, Imported);
	UAnimGraphNode_BlendListByInt* Air = nullptr;
	const int32 OffsetX = FullBodySlot->NodePosX - 480 - SourceBlend->NodePosX;
	const int32 OffsetY = FullBodySlot->NodePosY + 460 - SourceBlend->NodePosY;
	for (UEdGraphNode* Node : Imported)
	{
		Node->CreateNewGuid();
		Node->NodePosX += OffsetX;
		Node->NodePosY += OffsetY;
		if (auto* Blend = Cast<UAnimGraphNode_BlendListByInt>(Node))
		{
			Air = Blend;
		}
	}
	if (Imported.Num() != Nodes.Num() || !Air || !FindGroundNativeCall(*Target, ReadAirBranch)
		|| !MoveGroundPin(SlotSource, Air->FindPin(TEXT("BlendPose_0"), EGPD_Input))
		|| !ConnectGroundPins(Air->FindPin(TEXT("Pose"), EGPD_Output), SlotSource)
		|| !BindGroundUpperBodySlot(*Target, *Cmc->TargetSkeleton)
		|| !InstallProjectAirAndWaterGraph(Cmc, ProjectSwim))
	{
		return false;
	}

	auto* Defaults = Cmc->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	const auto* SourceDefaults = ProjectGround->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	Defaults->Modify();
	Defaults->LandingRecoveryEnd = SourceDefaults->LandingRecoveryEnd;
	Defaults->ForwardLandingVariants = SourceDefaults->ForwardLandingVariants;
	Defaults->ForwardHeavyLandingVariants = SourceDefaults->ForwardHeavyLandingVariants;
	Defaults->StandingHeavyLanding = SourceDefaults->StandingHeavyLanding;
	Defaults->DirectionalLandingVariants = SourceDefaults->DirectionalLandingVariants;
	Defaults->HeavyLandingSpeedThreshold = SourceDefaults->HeavyLandingSpeedThreshold;
	FBlueprintEditorUtils::MarkBlueprintAsModified(Cmc);
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::UsePlayerMeshForProceduralRigs(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}
	TArray<TPair<UEdGraphNode*, const FStructProperty*>> RigNodes;
	TArray<UEdGraph*> Graphs;
	Blueprint->GetAllGraphs(Graphs);
	for (const FName Layer : {FName(TEXT("Procedural_Feet")), FName(TEXT("Procedural_FullBody"))})
	{
		UEdGraph* const* Graph = Graphs.FindByPredicate([Layer](const UEdGraph* Candidate) { return Candidate->GetFName() == Layer; });
		if (!Graph)
		{
			return false;
		}
		const auto* Rig = (*Graph)->Nodes.FindByPredicate([](const UEdGraphNode* Node)
		{
			return Node->GetClass()->GetFName() == TEXT("AnimGraphNode_ControlRig");
		});
		const auto* Pose = Rig ? FindFProperty<FStructProperty>((*Rig)->GetClass(), TEXT("Node")) : nullptr;
		if (!Pose || !FindFProperty<FBoolProperty>(Pose->Struct, TEXT("bSetRefPoseFromSkeleton")))
		{
			return false;
		}
		RigNodes.Emplace(*Rig, Pose);
	}
	Blueprint->Modify();
	for (const auto& [Rig, Pose] : RigNodes)
	{
		Rig->Modify();
		const auto* FromMesh = FindFProperty<FBoolProperty>(Pose->Struct, TEXT("bSetRefPoseFromSkeleton"));
		FromMesh->SetPropertyValue_InContainer(Pose->ContainerPtrToValuePtr<void>(Rig), true);
	}
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}

namespace
{
bool BindMoverStateTransition(UAnimBlueprint* Blueprint, const TCHAR* From, const TCHAR* To, FName Method)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}
	UEdGraph* AnimGraph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	const auto* Machine = AnimGraph ? FindObject<UAnimGraphNode_StateMachineBase>(AnimGraph, TEXT("AnimGraphNode_StateMachine_2")) : nullptr;
	UEdGraph* StateGraph = Machine ? Machine->EditorStateMachineGraph : nullptr;
	if (!StateGraph)
	{
		return false;
	}
	UAnimStateNodeBase* Loop = nullptr;
	UAnimStateNodeBase* Transition = nullptr;
	for (UEdGraphNode* Node : StateGraph->Nodes)
	{
		if (const auto* Edge = Cast<UAnimStateTransitionNode>(Node); Edge && Edge->GetBoundGraph()
			&& FindGroundNativeCall(*Edge->GetBoundGraph(), Method))
		{
			return true;
		}
		if (auto* State = Cast<UAnimStateNodeBase>(Node))
		{
			const FString StateName = State->GetStateName();
			if (StateName == From)
			{
				Loop = State;
			}
			else if (StateName == To)
			{
				Transition = State;
			}
		}
	}
	if (!Loop || !Transition)
	{
		return false;
	}

	Blueprint->Modify();
	StateGraph->Modify();
	FGraphNodeCreator<UAnimStateTransitionNode> Creator(*StateGraph);
	auto* Edge = Creator.CreateNode(false);
	Edge->PriorityOrder = 0;
	Edge->CrossfadeDuration = 0.1f;
	Creator.Finalize();
	Edge->CreateConnections(Loop, Transition);
	UEdGraph* Rule = Edge->GetBoundGraph();
	if (!Rule)
	{
		return false;
	}
	for (UEdGraphNode* Node : Rule->Nodes)
	{
		if (auto* Result = Cast<UAnimGraphNode_TransitionResult>(Node))
		{
			UK2Node_CallFunction* Call = AddGroundNativeCall(*Rule, Method, Result->NodePosX - 260, Result->NodePosY);
			if (!Call || !ConnectGroundPins(Call->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output),
				Result->FindPin(TEXT("bCanEnterTransition"), EGPD_Input)))
			{
				return false;
			}
			return true;
		}
	}
	return false;
}
}

bool USWGroundLocomotionAuthoringLibrary::ConfigurePlayerCmcStrafe(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || (Blueprint->GetPackage()->GetName() != TEXT("/Game/Anim_Logic/ABP_Player_Woman")
		&& Blueprint->GetPackage()->GetName() != TEXT("/Game/Anim_Logic/ABP_Player_Man")))
	{
		return false;
	}
	auto* Graph = FindObject<UEdGraph>(Blueprint, TEXT("Update_Trajectory"));
	if (!Graph || !BindMoverStateTransition(Blueprint, TEXT("Locomotion Loop"), TEXT("Transition to Locomotion"),
		GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, WantsMovingTurn)))
	{
		return false;
	}
	const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, PredictGroundStrafeTrajectory);
	if (!FindGroundNativeCall(*Graph, Method))
	{
		auto* Collision = FindObject<UK2Node_CallFunction>(Graph, TEXT("K2Node_CallFunction_7"));
		auto* Input = Collision ? Collision->FindPin(TEXT("InTrajectory"), EGPD_Input) : nullptr;
		if (!Input || Input->LinkedTo.Num() != 1)
		{
			return false;
		}
		Graph->Modify();
		auto* Predict = AddGroundNativeCall(*Graph, Method, Collision->NodePosX - 280, Collision->NodePosY + 180);
		if (!Predict || !MoveGroundPin(Input, Predict->FindPin(TEXT("Trajectory"), EGPD_Input))
			|| !ConnectGroundPins(Predict->GetReturnValuePin(), Input))
		{
			return false;
		}
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
	return Blueprint->Status != BS_Error;
}

bool USWGroundLocomotionAuthoringLibrary::BindPlayerGroundPivot(UAnimBlueprint* Blueprint)
{
	if (!BindMoverStateTransition(Blueprint, TEXT("Locomotion Loop"), TEXT("Locomotion Transition"),
		GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, WantsGroundPivot)))
	{
		return false;
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}

bool USWGroundLocomotionAuthoringLibrary::BakeRollRootRotationIntoPose(UAnimSequence* Sequence)
{
	const auto* Model = Sequence ? Sequence->GetDataModel() : nullptr;
	const auto* Skeleton = Sequence ? Sequence->GetSkeleton() : nullptr;
	if (!Model || !Skeleton || !Sequence->HasRootMotion()
		|| !Sequence->GetPackage()->GetName().StartsWith(TEXT("/Game/Anim_Logic/Anim_Assets/Dodge/")))
	{
		return false;
	}

	const FReferenceSkeleton& Ref = Skeleton->GetReferenceSkeleton();
	const FName RootBone(TEXT("root"));
	const int32 RootIndex = Ref.FindBoneIndex(RootBone);
	TArray<FTransform> SourceRoot;
	if (RootIndex != 0 || !Model->IsValidBoneTrackName(RootBone))
	{
		return false;
	}
	Model->GetBoneTrackTransforms(RootBone, SourceRoot);
	if (SourceRoot.Num() != Model->GetNumberOfKeys() || SourceRoot.Num() < 2)
	{
		return false;
	}

	FQuat LockedRootRotation = FQuat::Identity;
	if (Sequence->RootMotionRootLock == ERootMotionRootLock::RefPose)
	{
		LockedRootRotation = Ref.GetRawRefBonePose()[RootIndex].GetRotation();
	}
	else if (Sequence->RootMotionRootLock == ERootMotionRootLock::AnimFirstFrame)
	{
		LockedRootRotation = SourceRoot[0].GetRotation();
	}
	TArray<FTransform> BakedRoot = SourceRoot;
	for (FTransform& Key : BakedRoot)
	{
		Key.SetRotation(LockedRootRotation);
	}

	struct FChildTrack
	{
		FName Bone;
		TArray<FTransform> Keys;
		bool bNewTrack = false;
	};
	TArray<FChildTrack> Children;
	for (int32 Index = RootIndex + 1; Index < Ref.GetRawBoneNum(); ++Index)
	{
		if (Ref.GetRawParentIndex(Index) != RootIndex)
		{
			continue;
		}
		auto& Child = Children.AddDefaulted_GetRef();
		Child.Bone = Ref.GetBoneName(Index);
		Child.bNewTrack = !Model->IsValidBoneTrackName(Child.Bone);
		if (Child.bNewTrack)
		{
			Child.Keys.Init(Ref.GetRawRefBonePose()[Index], SourceRoot.Num());
		}
		else
		{
			Model->GetBoneTrackTransforms(Child.Bone, Child.Keys);
			if (Child.Keys.Num() != SourceRoot.Num())
			{
				return false;
			}
		}

		// Re-express the authored component pose under the fixed root basis.
		for (int32 Frame = 0; Frame < SourceRoot.Num(); ++Frame)
		{
			Child.Keys[Frame] = (Child.Keys[Frame] * SourceRoot[Frame]).GetRelativeTransform(BakedRoot[Frame]);
		}
	}
	if (Children.IsEmpty())
	{
		return false;
	}

	IAnimationDataController& Controller = Sequence->GetController();
	IAnimationDataController::FScopedBracket Bracket(Controller, NSLOCTEXT("Retarget", "BakeRollRotation", "Bake roll rotation into pose"), false);
	auto SetKeys = [&Controller](FName Bone, const TArray<FTransform>& Keys)
	{
		TArray<FVector> Positions, Scales;
		TArray<FQuat> Rotations;
		Positions.Reserve(Keys.Num());
		Scales.Reserve(Keys.Num());
		Rotations.Reserve(Keys.Num());
		for (const FTransform& Key : Keys)
		{
			Positions.Add(Key.GetTranslation());
			Rotations.Add(Key.GetRotation());
			Scales.Add(Key.GetScale3D());
		}
		return Controller.SetBoneTrackKeys(Bone, Positions, Rotations, Scales, false);
	};
	for (const FChildTrack& Child : Children)
	{
		if ((Child.bNewTrack && !Controller.AddBoneCurve(Child.Bone, false)) || !SetKeys(Child.Bone, Child.Keys))
		{
			return false;
		}
	}
	return SetKeys(RootBone, BakedRoot);
}

bool USWGroundLocomotionAuthoringLibrary::ReplaceRetargetedBoneTracks(UAnimSequence* Sequence, UAnimSequence* Corrected)
{
	const IAnimationDataModel* Original = Sequence ? Sequence->GetDataModel() : nullptr;
	const IAnimationDataModel* Source = Corrected ? Corrected->GetDataModel() : nullptr;
	if (!Original || !Source || Sequence == Corrected || Sequence->GetSkeleton() != Corrected->GetSkeleton()
		|| Original->GetNumberOfKeys() != Source->GetNumberOfKeys() || Original->GetFrameRate() != Source->GetFrameRate())
	{
		return false;
	}
	TArray<FName> Tracks;
	Original->GetBoneTrackNames(Tracks);
	TArray<FName> SourceTracks;
	Source->GetBoneTrackNames(SourceTracks);
	if (Tracks.IsEmpty() || Tracks.Num() != SourceTracks.Num())
	{
		return false;
	}
	struct FBoneKeys
	{
		FName Name;
		TArray<FTransform> Transforms;
	};
	TArray<FBoneKeys> Keys;
	for (const FName Bone : Tracks)
	{
		if (!SourceTracks.Contains(Bone))
		{
			return false;
		}
		FBoneKeys& Track = Keys.AddDefaulted_GetRef();
		Track.Name = Bone;
		Source->GetBoneTrackTransforms(Bone, Track.Transforms);
		if (Track.Transforms.Num() != Source->GetNumberOfKeys())
		{
			return false;
		}
	}

	IAnimationDataController& Controller = Sequence->GetController();
	IAnimationDataController::FScopedBracket Bracket(Controller, NSLOCTEXT("Retarget", "CorrectPlayerTracks", "Correct retargeted bone tracks"), false);
	for (const FBoneKeys& Track : Keys)
	{
		TArray<FVector3f> Positions, Scales;
		TArray<FQuat4f> Rotations;
		Positions.Reserve(Track.Transforms.Num());
		Rotations.Reserve(Track.Transforms.Num());
		Scales.Reserve(Track.Transforms.Num());
		for (const FTransform& Transform : Track.Transforms)
		{
			Positions.Emplace(Transform.GetTranslation());
			Rotations.Emplace(Transform.GetRotation());
			Scales.Emplace(Transform.GetScale3D());
		}
		if (!Controller.SetBoneTrackKeys(Track.Name, Positions, Rotations, Scales, false))
		{
			return false;
		}
	}
	Sequence->MarkPackageDirty();
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::InstallAirbornePoses(UAnimBlueprint* Blueprint, const TArray<UAnimSequence*>& Clips)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>()
		|| Clips.Num() != 5)
	{
		return false;
	}
	for (const UAnimSequence* Clip : Clips)
	{
		if (!Clip || Clip->GetSkeleton() != Blueprint->TargetSkeleton)
		{
			return false;
		}
	}
	UEdGraph* Graph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	const FName Method = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetAirbornePoseBranch);
	if (!Graph || FindGroundNativeCall(*Graph, Method))
	{
		return Graph != nullptr;
	}
	UAnimGraphNode_Slot* FullBodySlot = nullptr;
	for (UEdGraphNode* Node : Graph->Nodes)
	{
		if (auto* Slot = Cast<UAnimGraphNode_Slot>(Node); Slot && Slot->Node.SlotName == TEXT("DefaultSlot"))
		{
			FullBodySlot = Slot;
			break;
		}
	}
	UEdGraphPin* SlotSource = FullBodySlot ? FullBodySlot->FindPin(TEXT("Source"), EGPD_Input) : nullptr;
	if (!SlotSource || SlotSource->LinkedTo.Num() != 1)
	{
		return false;
	}

	Blueprint->Modify();
	Graph->Modify();
	const int32 X = FullBodySlot->NodePosX;
	const int32 Y = FullBodySlot->NodePosY;
	FGraphNodeCreator<UAnimGraphNode_BlendListByInt> BlendCreator(*Graph);
	auto* Blend = BlendCreator.CreateNode(false);
	const auto* ResetProperty = FindFProperty<FEnumProperty>(FAnimNode_BlendListBase::StaticStruct(), TEXT("ChildUpateMode"));
	if (!ResetProperty)
	{
		BlendCreator.Finalize();
		return false;
	}
	ResetProperty->GetUnderlyingProperty()->SetIntPropertyValue(
		ResetProperty->ContainerPtrToValuePtr<void>(&Blend->Node), uint64(EBlendListChildUpdateMode::ResetChildOnActivate));
	Blend->NodePosX = X - 280;
	Blend->NodePosY = Y;
	BlendCreator.Finalize();
	for (int32 Index = 1; Index <= Clips.Num(); ++Index)
	{
		const FName PosePin(*FString::Printf(TEXT("BlendPose_%d"), Index));
		if (!Blend->FindPin(PosePin, EGPD_Input))
		{
			Blend->AddPinToBlendList();
		}
		FGraphNodeCreator<UAnimGraphNode_SequencePlayer> PlayerCreator(*Graph);
		auto* Player = PlayerCreator.CreateNode(false);
		Player->Node.SetSequence(Clips[Index - 1]);
		Player->Node.SetLoopAnimation(Index == 3);
		Player->NodePosX = X - 570;
		Player->NodePosY = Y + Index * 150;
		PlayerCreator.Finalize();
		if (!ConnectGroundPins(Player->FindPin(TEXT("Pose"), EGPD_Output), Blend->FindPin(PosePin, EGPD_Input)))
		{
			return false;
		}
	}
	UK2Node_CallFunction* Choice = AddGroundNativeCall(*Graph, Method, X - 580, Y - 160);
	if (!Choice || !ConnectGroundPins(Choice->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output),
		Blend->FindPin(TEXT("ActiveChildIndex"), EGPD_Input))
		|| !MoveGroundPin(SlotSource, Blend->FindPin(TEXT("BlendPose_0"), EGPD_Input))
		|| !ConnectGroundPins(Blend->FindPin(TEXT("Pose"), EGPD_Output), SlotSource))
	{
		return false;
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}

namespace
{
bool ConfigureGroundRootYaw(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}
	UEdGraph* Graph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	auto* Offset = Graph ? FindObject<UAnimGraphNode_Base>(Graph, TEXT("AnimGraphNode_OffsetRootBone_0")) : nullptr;
	const auto* Node = Offset ? FindFProperty<FStructProperty>(Offset->GetClass(), TEXT("Node")) : nullptr;
	if (!Node)
	{
		return false;
	}
	const auto* RotationMode = FindFProperty<FEnumProperty>(Node->Struct, TEXT("RotationMode"));
	const auto* HalfLife = FindFProperty<FFloatProperty>(Node->Struct, TEXT("RotationHalfLife"));
	const auto* ErrorLimit = FindFProperty<FFloatProperty>(Node->Struct, TEXT("MaxRotationError"));
	const auto* ClampToClip = FindFProperty<FBoolProperty>(Node->Struct, TEXT("bClampToRotationVelocity"));
	UEdGraphPin* ModePin = Offset->FindPin(TEXT("RotationMode"), EGPD_Input);
	const int64 ModeValue = RotationMode ? RotationMode->GetEnum()->GetValueByNameString(TEXT("Release")) : INDEX_NONE;
	if (ModeValue == INDEX_NONE || !HalfLife || !ErrorLimit || !ClampToClip || !ModePin)
	{
		return false;
	}

	const FName Function = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundRootRotationMode);
	constexpr float MaxLoopSteeringError = 20.f;
	void* Settings = Node->ContainerPtrToValuePtr<void>(Offset);
	if (const auto* Existing = FindGroundNativeCall(*Graph, Function))
	{
		return ModePin->LinkedTo.Num() == 1 && ModePin->LinkedTo[0]->GetOwningNode() == Existing
			&& ErrorLimit->GetPropertyValue_InContainer(Settings) == MaxLoopSteeringError;
	}
	if (!ModePin->LinkedTo.IsEmpty())
	{
		return false;
	}

	// BlendStack Steering writes the graphical root delta. Bound the mesh's
	// deviation from the authoritative Mover facing while that delta is consumed.
	Blueprint->Modify();
	Graph->Modify();
	Offset->Modify();
	RotationMode->GetUnderlyingProperty()->SetIntPropertyValue(RotationMode->ContainerPtrToValuePtr<void>(Settings), ModeValue);
	HalfLife->SetPropertyValue_InContainer(Settings, 0.12f);
	ErrorLimit->SetPropertyValue_InContainer(Settings, MaxLoopSteeringError);
	ClampToClip->SetPropertyValue_InContainer(Settings, false);
	for (const TPair<FName, FString>& Setting : {TPair<FName, FString>{TEXT("RotationMode"), TEXT("Release")},
		{TEXT("RotationHalfLife"), TEXT("0.12")}, {TEXT("MaxRotationError"), FString::SanitizeFloat(MaxLoopSteeringError)},
		{TEXT("bClampToRotationVelocity"), TEXT("false")}})
	{
		if (UEdGraphPin* Pin = Offset->FindPin(Setting.Key, EGPD_Input))
		{
			Pin->BreakAllPinLinks();
			Graph->GetSchema()->TrySetDefaultValue(*Pin, Setting.Value);
		}
	}
	return BindNativeGraphValue(*Graph, *Offset, ModePin->PinName, Function);
}
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureMoverRootYaw(UAnimBlueprint* Blueprint)
{
	if (!ConfigureGroundRootYaw(Blueprint)
		|| !BindMoverStateTransition(Blueprint, TEXT("Idle Loop"), TEXT("Idle Transition"),
			GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, WantsIdleTurn)))
	{
		return false;
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}

namespace
{
FVector2D FindAirbornePlaybackRange(const UAnimSequence& Sequence, int32 Branch)
{
	const double Length = Sequence.GetPlayLength();
	if (Branch == 3)
	{
		return FVector2D(0.0, Length);
	}

	const auto Height = [&Sequence](double Time)
	{
		return Sequence.ExtractRootTrackTransform(FAnimExtractContext(Time), nullptr).GetTranslation().Z;
	};
	constexpr double SampleInterval = 1.0 / 60.0;
	const double GroundHeight = Height(Branch < 3 ? 0.0 : Length);
	if (Branch < 3)
	{
		double Start = 0.0;
		double Apex = 0.0;
		double PeakHeight = GroundHeight;
		bool bHasStarted = false;
		for (double Time = SampleInterval; Time < Length; Time += SampleInterval)
		{
			const double Z = Height(Time);
			if (!bHasStarted && Z > GroundHeight + 1.0)
			{
				Start = FMath::Max(0.0, Time - 2.0 * SampleInterval);
				bHasStarted = true;
			}
			if (Z > PeakHeight)
			{
				Apex = Time;
				PeakHeight = Z;
			}
		}
		return Apex > Start ? FVector2D(Start, Apex) : FVector2D(0.0, Length);
	}

	// A landing source includes falling frames before its recorded ground contact.
	for (double Time = 0.0; Time < Length; Time += SampleInterval)
	{
		if (Height(Time) <= GroundHeight + 1.0)
		{
			return FVector2D(Time, Length);
		}
	}
	return FVector2D(0.0, Length);
}

UAnimSequenceBase* FindMoverEvaluatorDefaultSequence(const UAnimGraphNode_SequenceEvaluator* Evaluator)
{
	const UEdGraphPin* Input = Evaluator ? Evaluator->FindPin(TEXT("Sequence"), EGPD_Input) : nullptr;
	if (Input && Input->LinkedTo.Num() == 1)
	{
		const auto* Call = Cast<UK2Node_CallFunction>(Input->LinkedTo[0]->GetOwningNode());
		const FName Getter = Call ? Call->FunctionReference.GetMemberName() : NAME_None;
		const UEdGraphPin* Default = (Getter == GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetMovingLandingSequence)
			|| Getter == GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetStandingLandingSequence)
			|| Getter == GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetMovingJumpSequence))
			? Call->FindPin(TEXT("DefaultSequence"), EGPD_Input) : nullptr;
		return Default ? Cast<UAnimSequenceBase>(Default->DefaultObject) : nullptr;
	}
	return Evaluator ? Evaluator->Node.GetSequence() : nullptr;
}

double FindLandingRecoveryEnd(const UAnimSequence& Clip, int32 Pelvis, double Start, double End)
{
	const auto PelvisHeight = [&Clip, Pelvis](double At)
	{
		FTransform Local;
		Clip.GetBoneTransform(Local, FSkeletonPoseBoneIndex(Pelvis), FAnimExtractContext(At), false);
		return Local.GetTranslation().Z;
	};
	constexpr double Step = 1.0 / 60.0;
	const double HeightAtContact = PelvisHeight(Start);
	double LowPoint = Start;
	double LowHeight = HeightAtContact;
	for (double At = Start + Step; At <= FMath::Min(End, Start + 0.32); At += Step)
	{
		const double Height = PelvisHeight(At);
		if (Height < LowHeight)
		{
			LowPoint = At;
			LowHeight = Height;
		}
	}

	// Hand off only after the impact section has released most of the
	// compression. Stop before the sequence's subsequent idle or travel cycles.
	const double TargetHeight = FMath::Lerp(LowHeight, HeightAtContact, 0.65);
	double At = LowPoint + Step;
	const double Limit = FMath::Min(End, Start + 0.85);
	for (; At <= Limit && PelvisHeight(At) < TargetHeight; At += Step)
	{
	}
	if (Start < 0. || HeightAtContact - LowHeight < 5. || At > Limit)
	{
		return 0.;
	}
	return At;
}

bool BindNativeGraphValue(UEdGraph& Graph, UEdGraphNode& Node, FName PinName, FName Function)
{
	UEdGraphPin* Pin = Node.FindPin(PinName, EGPD_Input);
	if (!Pin)
	{
		return false;
	}
	if (auto* AnimNode = Cast<UAnimGraphNode_Base>(&Node))
	{
		AnimNode->RemoveBindings(PinName);
	}
	Pin->BreakAllPinLinks();
	auto* Call = AddGroundNativeCall(Graph, Function, Node.NodePosX - 285, Node.NodePosY + 130);
	return Call && ConnectGroundPins(Call->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output), Pin);
}

bool BindPlanarMovingTest(UAnimBlueprint& Blueprint)
{
	UEdGraph* Graph = FindObject<UEdGraph>(&Blueprint, TEXT("IsMoving"));
	auto* Velocity = Graph ? FindObject<UK2Node_CallFunction>(Graph, TEXT("K2Node_CallFunction_1")) : nullptr;
	auto* Output = Velocity ? Velocity->FindPin(TEXT("OutVelocity"), EGPD_Output) : nullptr;
	if (!Output || Output->LinkedTo.Num() != 1)
	{
		return false;
	}
	const auto* Current = Cast<UK2Node_CallFunction>(Output->LinkedTo[0]->GetOwningNode());
	const FName Function = GET_FUNCTION_NAME_CHECKED(UKismetMathLibrary, Multiply_VectorVector);
	if (Current && Current->FunctionReference.GetMemberName() == Function)
	{
		return true;
	}
	const auto* Multiply = UKismetMathLibrary::StaticClass()->FindFunctionByName(Function);
	if (!Multiply)
	{
		return false;
	}
	Graph->Modify();
	FGraphNodeCreator<UK2Node_CallFunction> Creator(*Graph);
	auto* Planar = Creator.CreateNode(false);
	Planar->SetFromFunction(Multiply);
	Planar->NodePosX = Velocity->NodePosX + 240;
	Planar->NodePosY = Velocity->NodePosY + 210;
	Creator.Finalize();
	auto* Value = Planar->FindPin(TEXT("A"), EGPD_Input);
	auto* Mask = Planar->FindPin(TEXT("B"), EGPD_Input);
	auto* IsMoving = Output->LinkedTo[0];
	if (!Value || !Mask)
	{
		return false;
	}
	// Keep the GASP predictor and its threshold, with only planar motion contributing to the ground state.
	Graph->GetSchema()->TrySetDefaultValue(*Mask, TEXT("1, 1, 0"));
	IsMoving->BreakAllPinLinks();
	return ConnectGroundPins(Output, Value) && ConnectGroundPins(Planar->GetReturnValuePin(), IsMoving);
}

bool BindGroundFootPlacementTargets(UAnimBlueprint& Blueprint)
{
	UEdGraph* Graph = FindObject<UEdGraph>(&Blueprint, TEXT("Procedural_Feet"));
	if (!Graph || !Blueprint.TargetSkeleton)
	{
		return false;
	}
	const FName Feet[] = {TEXT("foot_l"), TEXT("foot_r")};
	const FName Goals[] = {TEXT("ik_foot_l"), TEXT("ik_foot_r")};
	const FReferenceSkeleton& Skeleton = Blueprint.TargetSkeleton->GetReferenceSkeleton();
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Feet); ++Index)
	{
		if (Skeleton.FindBoneIndex(Feet[Index]) == INDEX_NONE || Skeleton.FindBoneIndex(Goals[Index]) == INDEX_NONE)
		{
			return false;
		}
	}
	auto* Rig = FindObject<UAnimGraphNode_Base>(Graph, TEXT("AnimGraphNode_ControlRig_0"));
	auto* RigInput = Rig ? Rig->FindPin(TEXT("Source"), EGPD_Input) : nullptr;
	if (!RigInput || RigInput->LinkedTo.Num() != 1 || Rig->GetClass()->GetFName() != TEXT("AnimGraphNode_ControlRig"))
	{
		return false;
	}
	auto* LegIK = FindObject<UAnimGraphNode_LegIK>(Graph, TEXT("AnimGraphNode_LegIK_2"));
	if (!LegIK)
	{
		return RigInput->LinkedTo[0]->GetOwningNode()->IsA<UAnimGraphNode_ComponentToLocalSpace>();
	}
	auto* LegInput = LegIK->FindPin(TEXT("ComponentPose"), EGPD_Input);
	auto* LegOutput = LegIK->FindPin(TEXT("Pose"), EGPD_Output);
	if (!LegInput || LegInput->LinkedTo.Num() != 1 || !LegOutput || LegOutput->LinkedTo.Num() != 1)
	{
		return false;
	}
	auto* IntoLegIK = Cast<UAnimGraphNode_LocalToComponentSpace>(LegInput->LinkedTo[0]->GetOwningNode());
	auto* OutOfLegIK = Cast<UAnimGraphNode_ComponentToLocalSpace>(LegOutput->LinkedTo[0]->GetOwningNode());
	auto* RawPose = IntoLegIK ? IntoLegIK->FindPin(TEXT("LocalPose"), EGPD_Input) : nullptr;
	auto* LegacyPose = OutOfLegIK ? OutOfLegIK->FindPin(TEXT("Pose"), EGPD_Output) : nullptr;
	if (!RawPose || RawPose->LinkedTo.Num() != 1 || !LegacyPose || LegacyPose->LinkedTo.Num() != 1)
	{
		return false;
	}

	Graph->Modify();
	Rig->Modify();
	UEdGraphPin* LegacyConsumer = LegacyPose->LinkedTo[0];
	UEdGraphPin* LegacySource = RawPose->LinkedTo[0];
	LegacyPose->BreakAllPinLinks();
	if (!ConnectGroundPins(LegacySource, LegacyConsumer))
	{
		return false;
	}
	// This sample path only solves against the incoming IK tracks. Ground projection is handled by the rig.
	LegIK->DestroyNode();
	IntoLegIK->DestroyNode();
	OutOfLegIK->DestroyNode();

	auto* FromLocal = NewObject<UAnimGraphNode_LocalToComponentSpace>(Graph, NAME_None, RF_Transactional);
	auto* ToLocal = NewObject<UAnimGraphNode_ComponentToLocalSpace>(Graph, NAME_None, RF_Transactional);
	const int32 X = Rig->NodePosX;
	const int32 Y = Rig->NodePosY - 240;
	PlaceGroundAnimNode(*FromLocal, *Graph, X - 835, Y);
	PlaceGroundAnimNode(*ToLocal, *Graph, X - 205, Y);
	if (!MoveGroundPin(RigInput, FromLocal->FindPin(TEXT("LocalPose"), EGPD_Input)))
	{
		return false;
	}
	UEdGraphPin* Pose = FromLocal->FindPin(TEXT("ComponentPose"), EGPD_Output);
	// Retargeted clips can carry source proportions in the marker tracks. Start the ground solver from the deform pose.
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Feet); ++Index)
	{
		auto* Copy = NewObject<UAnimGraphNode_CopyBone>(Graph, NAME_None, RF_Transactional);
		Copy->Node.SourceBone = FBoneReference(Feet[Index]);
		Copy->Node.TargetBone = FBoneReference(Goals[Index]);
		Copy->Node.bCopyTranslation = true;
		Copy->Node.bCopyRotation = true;
		Copy->Node.ControlSpace = BCS_ComponentSpace;
		PlaceGroundAnimNode(*Copy, *Graph, X - 640 + Index * 220, Y);
		if (!ConnectGroundPins(Pose, Copy->FindPin(TEXT("ComponentPose"), EGPD_Input)))
		{
			return false;
		}
		Pose = Copy->FindPin(TEXT("Pose"), EGPD_Output);
	}
	return ConnectGroundPins(Pose, ToLocal->FindPin(TEXT("ComponentPose"), EGPD_Input))
		&& ConnectGroundPins(ToLocal->FindPin(TEXT("Pose"), EGPD_Output), RigInput);
}

bool BindGroundPoseCorrections(UEdGraph& Graph)
{
	const FName Condition = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, UseGroundPoseCorrections);
	if (FindGroundNativeCall(Graph, Condition))
	{
		return true;
	}
	UAnimGraphNode_LinkedAnimLayer* Feet = nullptr;
	UAnimGraphNode_LinkedAnimLayer* Body = nullptr;
	for (UEdGraphNode* Node : Graph.Nodes)
	{
		if (auto* Layer = Cast<UAnimGraphNode_LinkedAnimLayer>(Node))
		{
			if (Layer->Node.Layer == TEXT("Procedural_Feet"))
			{
				Feet = Layer;
			}
			else if (Layer->Node.Layer == TEXT("Procedural_FullBody"))
			{
				Body = Layer;
			}
		}
	}
	UEdGraphPin* Input = Feet ? Feet->FindPin(TEXT("InPose"), EGPD_Input) : nullptr;
	UEdGraphPin* Output = Body ? Body->FindPin(TEXT("Pose"), EGPD_Output) : nullptr;
	if (!Input || Input->LinkedTo.Num() != 1 || !Output || Output->LinkedTo.Num() != 1)
	{
		return false;
	}

	const int32 X = Feet->NodePosX;
	const int32 Y = Feet->NodePosY;
	auto* Cache = NewObject<UAnimGraphNode_SaveCachedPose>(&Graph, NAME_None, RF_Transactional);
	Cache->CacheName = TEXT("Before Ground Pose Corrections");
	PlaceGroundAnimNode(*Cache, Graph, X - 30, Y + 270);
	auto* CorrectedSource = NewObject<UAnimGraphNode_UseCachedPose>(&Graph, NAME_None, RF_Transactional);
	CorrectedSource->SaveCachedPoseNode = Cache;
	PlaceGroundAnimNode(*CorrectedSource, Graph, X - 240, Y - 70);
	auto* Uncorrected = NewObject<UAnimGraphNode_UseCachedPose>(&Graph, NAME_None, RF_Transactional);
	Uncorrected->SaveCachedPoseNode = Cache;
	PlaceGroundAnimNode(*Uncorrected, Graph, X + 260, Y + 120);
	FGraphNodeCreator<UAnimGraphNode_BlendListByBool> Creator(Graph);
	auto* Blend = Creator.CreateNode(false);
	Blend->NodePosX = Body->NodePosX + 250;
	Blend->NodePosY = Body->NodePosY;
	Creator.Finalize();

	UEdGraphPin* Downstream = Output->LinkedTo[0];
	Output->BreakAllPinLinks();
	return MoveGroundPin(Input, Cache->FindPin(TEXT("Pose"), EGPD_Input))
		&& ConnectGroundPins(CorrectedSource->FindPin(TEXT("Pose"), EGPD_Output), Input)
		&& ConnectGroundPins(Output, Blend->FindPin(TEXT("BlendPose_0"), EGPD_Input))
		&& ConnectGroundPins(Uncorrected->FindPin(TEXT("Pose"), EGPD_Output), Blend->FindPin(TEXT("BlendPose_1"), EGPD_Input))
		&& ConnectGroundPins(Blend->FindPin(TEXT("Pose"), EGPD_Output), Downstream)
		&& BindNativeGraphValue(Graph, *Blend, TEXT("bActiveValue"), Condition);
}
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureMoverGroundPoseCorrections(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>()
		|| (!Blueprint->GetPackage()->GetName().StartsWith(TEXT("/Game/Anim_Logic/Locomotion/"))
			&& !Blueprint->GetPackage()->GetName().StartsWith(TEXT("/Game/Anim_Logic/Gasp58/"))))
	{
		return false;
	}
	UEdGraph* Graph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	if (!Graph)
	{
		return false;
	}
	Blueprint->Modify();
	Graph->Modify();
	if (!BindGroundPoseCorrections(*Graph) || !BindGroundFootPlacementTargets(*Blueprint) || !BindPlanarMovingTest(*Blueprint))
	{
		return false;
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
	return Blueprint->Status != BS_Error;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureMoverStrideWarping(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}
	UEdGraph* AnimGraph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	auto* GroundStack = AnimGraph ? FindObject<UAnimGraphNode_Base>(AnimGraph, TEXT("AnimGraphNode_BlendStack_3")) : nullptr;
	if (!GroundStack || GroundStack->GetTag() != USWMoverGroundAnimInstance::GroundBlendStackTag)
	{
		return false;
	}
	UEdGraph* SampleGraph = FindObject<UEdGraph>(GroundStack, TEXT("AnimationBlendStackGraph_0"));
	auto* Stride = SampleGraph ? FindObject<UAnimGraphNode_Base>(SampleGraph, TEXT("AnimGraphNode_StrideWarping_2")) : nullptr;
	UEdGraphPin* Speed = Stride ? Stride->FindPin(TEXT("LocomotionSpeed"), EGPD_Input) : nullptr;
	const auto* Node = Stride ? FindFProperty<FStructProperty>(Stride->GetClass(), TEXT("Node")) : nullptr;
	const auto* Modifier = Node ? FindFProperty<FStructProperty>(Node->Struct, TEXT("StrideScaleModifier")) : nullptr;
	const auto* Clamp = Modifier ? FindFProperty<FFloatProperty>(Modifier->Struct, TEXT("ClampMax")) : nullptr;
	if (!Speed || !Clamp)
	{
		return false;
	}

	const FName Function = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundStrideSpeed);
	void* StrideSettings = Node->ContainerPtrToValuePtr<void>(Stride);
	void* ScaleModifier = Modifier->ContainerPtrToValuePtr<void>(StrideSettings);
	constexpr float MaxStrideScale = 1.5f;
	if (const auto* Existing = FindGroundNativeCall(*SampleGraph, Function))
	{
		return Speed->LinkedTo.Num() == 1 && Speed->LinkedTo[0]->GetOwningNode() == Existing
			&& Clamp->GetPropertyValue_InContainer(ScaleModifier) == MaxStrideScale;
	}
	if (!Speed->LinkedTo.IsEmpty())
	{
		return false;
	}

	Blueprint->Modify();
	SampleGraph->Modify();
	Stride->Modify();
	if (!BindNativeGraphValue(*SampleGraph, *Stride, Speed->PinName, Function))
	{
		return false;
	}
	Clamp->SetPropertyValue_InContainer(ScaleModifier, MaxStrideScale);
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureForwardSlopeBlendSpace(UBlendSpace* BlendSpace,
	UAnimSequence* Down, UAnimSequence* Flat, UAnimSequence* Up)
{
	if (!BlendSpace || BlendSpace->GetBlendSamples().Num() != 3 || BlendSpace->IsValidAdditive()
		|| !Down || !Flat || !Up || !Down->HasRootMotion() || !Flat->HasRootMotion() || !Up->HasRootMotion()
		|| Down->GetSkeleton() != BlendSpace->GetSkeleton() || Flat->GetSkeleton() != BlendSpace->GetSkeleton()
		|| Up->GetSkeleton() != BlendSpace->GetSkeleton())
	{
		return false;
	}

	UAnimSequence* Sequences[] = {Down, Flat, Up};
	int32 SampleIndices[] = {INDEX_NONE, INDEX_NONE, INDEX_NONE};
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FVector Position = BlendSpace->GetBlendSample(Index).SampleValue;
		const int32 Slot = FMath::RoundToInt(Position.X) + 1;
		if (Slot < 0 || Slot >= 3 || SampleIndices[Slot] != INDEX_NONE
			|| !Position.Equals(FVector(Slot - 1, 0., 0.)))
		{
			return false;
		}
		SampleIndices[Slot] = Index;
	}

	BlendSpace->Modify();
	for (int32 Slot = 0; Slot < 3; ++Slot)
	{
		const int32 Index = SampleIndices[Slot];
		if (BlendSpace->GetBlendSample(Index).Animation != Sequences[Slot]
			&& !BlendSpace->ReplaceSampleAnimation(Index, Sequences[Slot]))
		{
			return false;
		}
	}
	BlendSpace->bLoop = true;
	// Keep the samples on normalized time. Marker phase resets in UE 5.8 can
	// zero the leader's PreviousTime, starving Steering of root motion.
	BlendSpace->bAllowMarkerBasedSync = false;
	BlendSpace->bShouldMatchSyncPhases = true;
	BlendSpace->NotifyTriggerMode = ENotifyTriggerMode::HighestWeightedAnimation;
	BlendSpace->ValidateSampleData();
	BlendSpace->ResampleData();
	BlendSpace->PostEditChange();
	BlendSpace->MarkPackageDirty();
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureMoverSlopeLoops(UAnimBlueprint* Blueprint, UBlendSpace* Walk, UBlendSpace* Run)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>()
		|| !Walk || !Run || Walk == Run)
	{
		return false;
	}

	UEdGraph* Graph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	auto* Stack = Graph ? FindObject<UAnimGraphNode_Base>(Graph, TEXT("AnimGraphNode_BlendStack_3")) : nullptr;
	const auto* Node = Stack ? FindFProperty<FStructProperty>(Stack->GetClass(), TEXT("Node")) : nullptr;
	UEdGraphPin* SlopePin = Stack ? Stack->FindPin(TEXT("BlendParameters"), EGPD_Input) : nullptr;
	if (!Node || Node->Struct != FAnimNode_BlendStack::StaticStruct() || !SlopePin
		|| Stack->GetTag() != USWMoverGroundAnimInstance::GroundBlendStackTag)
	{
		return false;
	}

	auto* Settings = Node->ContainerPtrToValuePtr<FAnimNode_BlendStack>(Stack);
	const FName Function = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundSlopeBlendInput);
	// The full parameter span is two units. Update the current player without
	// letting the parameter comparison request new blends or restart its clock.
	constexpr float SlopeParameterSpan = 2.f;
	if (const auto* Existing = FindGroundNativeCall(*Graph, Function))
	{
		const auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
		return SlopePin->LinkedTo.Num() == 1 && SlopePin->LinkedTo[0]->GetOwningNode() == Existing
			&& Settings->BlendspaceUpdateMode == EBlendStack_BlendspaceUpdateMode::UpdateActiveOnly
			&& Settings->BlendParametersDeltaThreshold == SlopeParameterSpan
			&& Defaults->ForwardSlopeLoops.Num() == 2 && Defaults->ForwardSlopeLoops[0] == Walk
			&& Defaults->ForwardSlopeLoops[1] == Run;
	}
	if (!SlopePin->LinkedTo.IsEmpty())
	{
		return false;
	}

	Blueprint->Modify();
	Graph->Modify();
	Stack->Modify();
	if (!BindNativeGraphValue(*Graph, *Stack, SlopePin->PinName, Function))
	{
		return false;
	}
	Settings->BlendspaceUpdateMode = EBlendStack_BlendspaceUpdateMode::UpdateActiveOnly;
	Settings->BlendParametersDeltaThreshold = SlopeParameterSpan;
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	if (!Blueprint->GeneratedClass || Blueprint->Status == BS_Error)
	{
		return false;
	}

	auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	Defaults->Modify();
	Defaults->ForwardSlopeLoops = {Walk, Run};
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	Blueprint->MarkPackageDirty();
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureForwardWalkTransitionSource(UChooserTable* WalkTransitions)
{
	const UEnum* GaitEnum = StaticEnum<ESWPlayerGait>();
	if (!WalkTransitions || WalkTransitions == WalkTransitions->GetRootChooser())
	{
		return false;
	}

	auto& Columns = WalkTransitions->ColumnsStructs;
	const int32 PoseColumnIndex = Columns.IndexOfByPredicate([](const FInstancedStruct& Column)
	{
		return Column.GetPtr<FPoseSearchColumn>() != nullptr;
	});
	if (PoseColumnIndex == INDEX_NONE)
	{
		return false;
	}

	const FName PreviousGait(TEXT("PreviousTravelGait"));
	const FName OldGait(TEXT("Gait_LastFrame"));
	const int32 Existing = Columns.IndexOfByPredicate([PreviousGait, OldGait](const FInstancedStruct& Column)
	{
		const auto* EnumColumn = Column.GetPtr<FEnumColumn>();
		const auto* Input = EnumColumn ? EnumColumn->InputValue.GetPtr<FEnumContextProperty>() : nullptr;
		return Input && Input->Binding.PropertyBindingChain.Num() == 1 &&
			(Input->Binding.PropertyBindingChain[0] == PreviousGait || Input->Binding.PropertyBindingChain[0] == OldGait);
	});

	const auto* RowsProperty = FindFProperty<FArrayProperty>(FPoseSearchColumn::StaticStruct(), TEXT("RowValues"));
	const auto* RowProperty = RowsProperty ? CastField<FStructProperty>(RowsProperty->Inner) : nullptr;
	if (!RowProperty || RowProperty->Struct != FPoseSearchColumnRow::StaticStruct())
	{
		return false;
	}
	FScriptArrayHelper PoseRows(RowsProperty,
		RowsProperty->ContainerPtrToValuePtr<void>(Columns[PoseColumnIndex].GetMutableMemory()));
	const int32 NumRows = WalkTransitions->ResultsStructs.Num();
	if (PoseRows.Num() != NumRows)
	{
		return false;
	}
	TArray<FChooserEnumRowData> Cells;
	Cells.SetNum(NumRows);
	int32 NumRun = 0;
	int32 NumSprint = 0;
	for (int32 Row = 0; Row < NumRows; ++Row)
	{
		const auto* PoseRow = reinterpret_cast<const FPoseSearchColumnRow*>(PoseRows.GetRawPtr(Row));
		const FString Name = GetNameSafe(PoseRow->Data.GetAnimationAsset());
		FChooserEnumRowData& Cell = Cells[Row];
		if (Name.Contains(TEXT("_Transition_Run_to_Walk_")))
		{
			Cell.Value = uint8(ESWPlayerGait::Run);
			++NumRun;
		}
		else if (Name.Contains(TEXT("_Transition_Sprint_to_Walk_")))
		{
			Cell.Value = uint8(ESWPlayerGait::Sprint);
			++NumSprint;
		}
		else
		{
			Cell.Comparison = EEnumColumnCellValueComparison::MatchAny;
		}
		Cell.ValueName = GaitEnum->GetNameByValue(Cell.Value);
	}
	if (NumRun != 2 || NumSprint != 2)
	{
		return false;
	}

	WalkTransitions->GetRootChooser()->Modify();
	WalkTransitions->Modify();
	if (Existing == INDEX_NONE)
	{
		Columns.InsertDefaulted(PoseColumnIndex);
	}
	auto& Column = Columns[Existing == INDEX_NONE ? PoseColumnIndex : Existing].InitializeAs<FEnumColumn>();
	auto& Input = Column.InputValue.InitializeAs<FEnumContextProperty>();
	Input.Binding.Enum = GaitEnum;
	Input.Binding.PropertyBindingChain.Add(PreviousGait);
	Column.DefaultRowValue.Comparison = EEnumColumnCellValueComparison::MatchAny;
	Column.RowValues = MoveTemp(Cells);
	WalkTransitions->Compile(true);
	WalkTransitions->GetRootChooser()->Compile(true);
	WalkTransitions->MarkPackageDirty();
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::BindNativePlayerLocomotion(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass ||
		!Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}

	auto* Anim = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	auto* Matching = FindObject<UEdGraph>(Blueprint, TEXT("Update_MotionMatching"));
	if (!Anim || !Matching || !BindGroundGraphBranch(*Anim) || !BindMatchingGroundChooser(*Matching)
		|| !BindGroundStopTransition(*Anim))
	{
		return false;
	}

	auto* Trajectory = FindObject<UEdGraph>(Blueprint, TEXT("Update_Trajectory"));
	const FName PredictorMethod = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundTrajectoryPredictor);
	if (!Trajectory)
	{
		return false;
	}
	if (!FindGroundNativeCall(*Trajectory, PredictorMethod))
	{
		const FName GenerateMethod = GET_FUNCTION_NAME_CHECKED(UPoseSearchTrajectoryLibrary, PoseSearchGenerateTransformTrajectoryWithPredictor);
		auto* Generate = FindGroundNativeCall(*Trajectory, GenerateMethod);
		auto* Input = Generate ? Generate->FindPin(TEXT("InPredictor"), EGPD_Input) : nullptr;
		auto* Previous = Input && Input->LinkedTo.Num() == 1
			? Cast<UK2Node_Variable>(Input->LinkedTo[0]->GetOwningNode()) : nullptr;
		if (!Previous || Previous->VariableReference.GetMemberName() != TEXT("Predictor"))
		{
			return false;
		}
		auto* Read = AddGroundNativeCall(*Trajectory, PredictorMethod, Previous->NodePosX, Previous->NodePosY);
		Input->BreakAllPinLinks();
		if (!Read || !ConnectGroundPins(Read->GetReturnValuePin(), Input))
		{
			return false;
		}
		FBlueprintEditorUtils::RemoveNode(Blueprint, Previous, true);
	}

	const FName CallbackName(TEXT("Update_PropertiesFromCharacter"));
	UEdGraph* Callback = FindObject<UEdGraph>(Blueprint, *CallbackName.ToString());
	if (Callback && !Algo::AllOf(Callback->Nodes, [](const UEdGraphNode* Node)
	{
		return Node && (Node->IsA<UK2Node_FunctionEntry>() || Node->IsA<UK2Node_FunctionResult>());
	}))
	{
		return false;
	}

	const FName CVarCallback(TEXT("Update_CVarDrivenVariables"));
	const FName InitPredictor(TEXT("InitializeMoverPredictor"));
	UEdGraph* CVarGraph = FindObject<UEdGraph>(Blueprint, *CVarCallback.ToString());
	UEdGraph* InitGraph = FindObject<UEdGraph>(Blueprint, *InitPredictor.ToString());
	TArray<UEdGraph*> Graphs;
	Blueprint->GetAllGraphs(Graphs);
	TArray<UK2Node_CallFunction*> Calls;
	for (const UEdGraph* Graph : Graphs)
	{
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			auto* Call = Cast<UK2Node_CallFunction>(Node);
			const FName Method = Call ? Call->FunctionReference.GetMemberName() : NAME_None;
			if (Method != CallbackName && Method != CVarCallback && Method != InitPredictor)
			{
				continue;
			}
			const UEdGraphPin* Exec = Call->GetExecPin();
			const UEdGraphPin* Then = Call->GetThenPin();
			const int32 Outputs = Method == InitPredictor ? 0 : 1;
			if (!Exec || !Then || Exec->LinkedTo.Num() != 1 || Then->LinkedTo.Num() != Outputs)
			{
				return false;
			}
			Calls.Add(Call);
		}
	}

	Blueprint->Modify();
	for (UK2Node_CallFunction* Call : Calls)
	{
		UEdGraph* Graph = Call->GetGraph();
		Graph->Modify();
		UEdGraphPin* Before = Call->GetExecPin()->LinkedTo[0];
		UEdGraphPin* After = Call->GetThenPin()->LinkedTo.IsEmpty() ? nullptr : Call->GetThenPin()->LinkedTo[0];
		auto* Delay = After ? nullptr : Cast<UK2Node_CallFunction>(Before->GetOwningNode());
		Call->BreakAllNodeLinks();
		if (After && !Graph->GetSchema()->TryCreateConnection(Before, After))
		{
			return false;
		}
		FBlueprintEditorUtils::RemoveNode(Blueprint, Call, true);
		if (Delay && Delay->FunctionReference.GetMemberName() == TEXT("DelayUntilNextTick")
			&& Delay->GetThenPin() && Delay->GetThenPin()->LinkedTo.IsEmpty())
		{
			FBlueprintEditorUtils::RemoveNode(Blueprint, Delay, true);
		}
	}
	for (UEdGraph* Obsolete : {Callback, CVarGraph, InitGraph})
	{
		if (Obsolete)
		{
			FBlueprintEditorUtils::RemoveGraph(Blueprint, Obsolete, EGraphRemoveFlags::None);
		}
	}
	for (const FName Obsolete : {FName(TEXT("Predictor")), FName(TEXT("Mover"))})
	{
		if (!FBlueprintEditorUtils::IsVariableUsed(Blueprint, Obsolete))
		{
			FBlueprintEditorUtils::RemoveMemberVariable(Blueprint, Obsolete);
		}
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}

bool USWGroundLocomotionAuthoringLibrary::RemoveUnusedPlayerBlueprintNodes(UBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GetPackage()->GetName().StartsWith(TEXT("/Game/Blueprints/Player/BP_Player_")))
	{
		return false;
	}

	UEdGraph* Events = FindObject<UEdGraph>(Blueprint, TEXT("EventGraph"));
	if (!Events)
	{
		return false;
	}
	Blueprint->Modify();
	const auto Nodes = Events->Nodes;
	for (UEdGraphNode* Node : Nodes)
	{
		if (Node->IsA<UK2Node_Event>() && Algo::AllOf(Node->Pins,
			[](const UEdGraphPin* Pin) { return Pin->LinkedTo.IsEmpty(); }))
		{
			FBlueprintEditorUtils::RemoveNode(Blueprint, Node, true);
		}
	}
	const FName DeltaSeconds(TEXT("Delta Seconds"));
	if (FBlueprintEditorUtils::FindNewVariableIndex(Blueprint, DeltaSeconds) != INDEX_NONE
		&& !FBlueprintEditorUtils::IsVariableUsed(Blueprint, DeltaSeconds))
	{
		FBlueprintEditorUtils::RemoveMemberVariable(Blueprint, DeltaSeconds);
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureStopCompletion(UAnimSequence* Clip)
{
	if (!Clip || !Clip->GetPackage()->GetName().StartsWith(TEXT("/Game/Locomotion/Ground/Strafe/"))
		|| !Clip->GetName().Contains(TEXT("_Stop_")))
	{
		return false;
	}
	for (const FAnimNotifyEvent& Event : Clip->Notifies)
	{
		if (const auto* Existing = Cast<USWAnimNotifyState_GroundTransition>(Event.NotifyStateClass);
			Existing && !Existing->bRequireDifferentGait && Existing->Request == ESWGroundTransitionRequest::ToLoop)
		{
			return true;
		}
	}

	float StartTime = 0.f;
	float HoldDuration = 0.f;
	USWGroundLocomotionLibrary::ResolveTransitionPlaybackRange(*Clip, ESWGroundLocomotionPhase::Stop,
		0.f, StartTime, HoldDuration);
	const float Frame = Clip->GetSamplingFrameRate().AsInterval();
	const float Length = Clip->GetPlayLength();
	if (Length <= Frame * 2.f || HoldDuration <= 0.f)
	{
		return false;
	}

	const FName Track(TEXT("Locomotion Transition"));
	Clip->Modify();
	if (!UAnimationBlueprintLibrary::IsValidAnimNotifyTrackName(Clip, Track))
	{
		UAnimationBlueprintLibrary::AddAnimationNotifyTrack(Clip, Track);
	}
	const float Handoff = FMath::Min(StartTime + HoldDuration, Length - Frame * 2.f);
	auto* Notify = Cast<USWAnimNotifyState_GroundTransition>(UAnimationBlueprintLibrary::AddAnimationNotifyStateEvent(
		Clip, Track, Handoff, Length - Handoff, USWAnimNotifyState_GroundTransition::StaticClass()));
	if (!Notify)
	{
		return false;
	}
	Notify->bRequireDifferentGait = false;
	Notify->Request = ESWGroundTransitionRequest::ToLoop;
	Clip->MarkPackageDirty();
	return true;
}

namespace
{
void ConfigureNativeAlternateJumpEvaluator(UEdGraph& Graph, UAnimGraphNode_SequenceEvaluator& Evaluator)
{
	Evaluator.Modify();
	Evaluator.SetTag(USWMoverGroundAnimInstance::AlternateJumpEvaluatorTag);
	const auto MakeDynamic = [&Graph, &Evaluator](FName Property, FName Getter)
	{
		Evaluator.AlwaysDynamicProperties.Add(Property);
		if (auto* Pin = Evaluator.FindPin(Property, EGPD_Input))
		{
			Pin->BreakAllPinLinks();
			Evaluator.RemoveBindings(Property);
		}
		if (auto* Call = FindGroundNativeCall(Graph, Getter); Call && Call->GetReturnValuePin()->LinkedTo.IsEmpty())
		{
			Call->DestroyNode();
		}
	};
	MakeDynamic(TEXT("Sequence"), GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetAlternateMovingJumpSequence));
	MakeDynamic(TEXT("ExplicitTime"), GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetAlternateMovingJumpTime));
}

bool BindDirectionalJumpBlend(UEdGraph& Graph, UEdGraphPin& MovingPose, UAnimGraphNode_SequenceEvaluator& Primary)
{
	const auto AlphaMethod = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetAirRedirectAlpha);
	if (MovingPose.LinkedTo.Num() != 1)
	{
		return false;
	}

	Graph.Modify();
	auto* Source = MovingPose.LinkedTo[0]->GetOwningNode();
	if (auto* Existing = Cast<UAnimGraphNode_TwoWayBlend>(Source))
	{
		auto* Alpha = Existing->FindPin(TEXT("Alpha"), EGPD_Input);
		auto* B = Existing->FindPin(TEXT("B"), EGPD_Input);
		if (!Alpha || !B || B->LinkedTo.Num() != 1)
		{
			return false;
		}
		auto* Alternate = Cast<UAnimGraphNode_SequenceEvaluator>(B->LinkedTo[0]->GetOwningNode());
		if (!Alternate)
		{
			return false;
		}
		Existing->Modify();
		Existing->SetTag(USWMoverGroundAnimInstance::MovingJumpBlendTag);
		ConfigureNativeAlternateJumpEvaluator(Graph, *Alternate);
		Alpha->BreakAllPinLinks();
		Existing->RemoveBindings(Alpha->PinName);
		if (auto* Call = FindGroundNativeCall(Graph, AlphaMethod); Call && Call->GetReturnValuePin()->LinkedTo.IsEmpty())
		{
			Call->DestroyNode();
		}
		return true;
	}
	auto* PreviousBlend = Cast<UAnimGraphNode_BlendListByBool>(Source);
	auto* PrimaryPose = Primary.FindPin(TEXT("Pose"), EGPD_Output);
	UEdGraphPin* SecondaryPose = nullptr;
	if (PreviousBlend)
	{
		const auto* Pin = PreviousBlend->FindPin(TEXT("BlendPose_0"), EGPD_Input);
		if (!Pin || Pin->LinkedTo.Num() != 1)
		{
			return false;
		}
		SecondaryPose = Pin->LinkedTo[0];
	}
	else
	{
		auto* Secondary = NewObject<UAnimGraphNode_SequenceEvaluator>(&Graph, NAME_None, RF_Transactional);
		PlaceGroundAnimNode(*Secondary, Graph, Primary.NodePosX, Primary.NodePosY + 210);
		SecondaryPose = Secondary->FindPin(TEXT("Pose"), EGPD_Output);
	}

	auto* Alternate = SecondaryPose ? Cast<UAnimGraphNode_SequenceEvaluator>(SecondaryPose->GetOwningNode()) : nullptr;
	if (!Alternate)
	{
		return false;
	}
	ConfigureNativeAlternateJumpEvaluator(Graph, *Alternate);
	auto* Blend = NewObject<UAnimGraphNode_TwoWayBlend>(&Graph, NAME_None, RF_Transactional);
	PlaceGroundAnimNode(*Blend, Graph, Primary.NodePosX + 340, Primary.NodePosY + 70);
	Blend->SetTag(USWMoverGroundAnimInstance::MovingJumpBlendTag);
	MovingPose.BreakAllPinLinks();
	if (!ConnectGroundPins(PrimaryPose, Blend->FindPin(TEXT("A"), EGPD_Input))
		|| !ConnectGroundPins(SecondaryPose, Blend->FindPin(TEXT("B"), EGPD_Input))
		|| !ConnectGroundPins(Blend->FindPin(TEXT("Pose"), EGPD_Output), &MovingPose))
	{
		return false;
	}
	if (PreviousBlend)
	{
		PreviousBlend->DestroyNode();
		for (const FName Obsolete : {GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, UsesAlternateJumpPose),
			GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetAirRedirectBlendTime)})
		{
			auto* Call = FindGroundNativeCall(Graph, Obsolete);
			const auto* Result = Call ? Call->GetReturnValuePin() : nullptr;
			if (Result && Result->LinkedTo.IsEmpty())
			{
				Call->DestroyNode();
			}
		}
	}
	return true;
}
}

bool USWGroundLocomotionAuthoringLibrary::ConfigurePlayerJumpContinuity(UAnimBlueprint* Blueprint,
	UAnimSequence* Walk, UAnimSequence* Sprint, UAnimSequence* RunLandingAlternative, UAnimSequence* Left,
	UAnimSequence* Right, UAnimSequence* Backward)
{
	UClass* Class = Blueprint ? Blueprint->GeneratedClass.Get() : nullptr;
	auto* Defaults = Class ? Cast<USWMoverGroundAnimInstance>(Class->GetDefaultObject()) : nullptr;
	UEdGraph* Graph = Blueprint ? FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph")) : nullptr;
	const FName BranchGetter = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetAirbornePoseBranch);
	const auto* Selector = Graph ? FindGroundNativeCall(*Graph, BranchGetter) : nullptr;
	const auto* Branch = Selector ? Selector->GetReturnValuePin() : nullptr;
	auto* Blend = Branch && Branch->LinkedTo.Num() == 1
		? Cast<UAnimGraphNode_BlendListByInt>(Branch->LinkedTo[0]->GetOwningNode()) : nullptr;
	if (!Defaults || !Blend)
	{
		return false;
	}

	const auto FindEvaluator = [Blend](FName PinName)
	{
		const auto* Pin = Blend->FindPin(PinName, EGPD_Input);
		return Pin && Pin->LinkedTo.Num() == 1
			? Cast<UAnimGraphNode_SequenceEvaluator>(Pin->LinkedTo[0]->GetOwningNode()) : nullptr;
	};
	auto* MovingTakeoff = FindEvaluator(TEXT("BlendPose_2"));
	if (!MovingTakeoff)
	{
		for (UEdGraphNode* Node : Graph->Nodes)
		{
			auto* Evaluator = Cast<UAnimGraphNode_SequenceEvaluator>(Node);
			if (Evaluator && Evaluator->GetTag() == USWMoverGroundAnimInstance::MovingTakeoffEvaluatorTag)
			{
				MovingTakeoff = Evaluator;
				break;
			}
		}
	}
	const UAnimSequence* Fall = Cast<UAnimSequence>(FindMoverEvaluatorDefaultSequence(FindEvaluator(TEXT("BlendPose_3"))));
	UAnimSequence* Takeoffs[] =
	{
		Cast<UAnimSequence>(FindMoverEvaluatorDefaultSequence(FindEvaluator(TEXT("BlendPose_1")))),
		Cast<UAnimSequence>(FindMoverEvaluatorDefaultSequence(MovingTakeoff))
	};
	if (!Fall || !Takeoffs[0] || !Takeoffs[1])
	{
		return false;
	}

	const FName Bones[] = {TEXT("pelvis"), TEXT("foot_l"), TEXT("foot_r"), TEXT("spine_05"), TEXT("hand_l"), TEXT("hand_r")};
	const FName Root(TEXT("root"));
	using FSample = TStaticArray<FVector, UE_ARRAY_COUNT(Bones)>;
	const auto Sample = [&Bones, Root](const UAnimSequence* Sequence, double Time)
	{
		FAnimPoseEvaluationOptions Options;
		Options.bIncorporateRootMotionIntoPose = true;
		FAnimPose Pose;
		UAnimPoseExtensions::GetAnimPoseAtTime(Sequence, Time, Options, Pose);
		const FTransform& RootWorld = UAnimPoseExtensions::GetBonePose(Pose, Root, EAnimPoseSpaces::World);
		FSample Result;
		for (int32 Index = 0; Index < UE_ARRAY_COUNT(Bones); ++Index)
		{
			Result[Index] = RootWorld.InverseTransformPosition(
				UAnimPoseExtensions::GetBonePose(Pose, Bones[Index], EAnimPoseSpaces::World).GetTranslation());
		}
		return Result;
	};
	const double FallStep = Fall->GetSamplingFrameRate().AsInterval();
	TArray<FSample> FallSamples;
	for (double At = 0.; At < Fall->GetPlayLength(); At += FallStep)
	{
		FallSamples.Add(Sample(Fall, At));
	}

	const auto ReadJump = [&Sample, &FallSamples, FallStep, Blueprint](UAnimSequence* Sequence, FSWJumpVariant& Out)
	{
		if (!Sequence || Sequence->GetSkeleton() != Blueprint->TargetSkeleton || Sequence->HasRootMotion())
		{
			return false;
		}
		const UAnimSequence& Jump = *Sequence;
		const auto Height = [&Jump](double At)
		{
			return Jump.ExtractRootTrackTransform(FAnimExtractContext(At), nullptr).GetTranslation().Z;
		};
		Out.AscentRange = FindAirbornePlaybackRange(Jump, 1);
		const double Apex = Out.AscentRange.Y;
		const double Step = Jump.GetSamplingFrameRate().AsInterval();
		const double GroundHeight = Height(0.);
		double End = Apex + Step;
		while (End < Jump.GetPlayLength() && Height(End) > GroundHeight)
		{
			End += Step;
		}
		if (End >= Jump.GetPlayLength() || Height(Apex) <= GroundHeight || FallSamples.IsEmpty())
		{
			return false;
		}
		const double Above = Height(End - Step) - GroundHeight;
		const double Below = GroundHeight - Height(End);
		Out.Sequence = Sequence;
		Out.FlightEnd = (End - Step) + Step * Above / (Above + Below);

		const FSample Exit = Sample(&Jump, Out.FlightEnd);
		double BestCost = TNumericLimits<double>::Max();
		for (int32 Candidate = 0; Candidate < FallSamples.Num(); ++Candidate)
		{
			double Cost = 0.;
			for (int32 Bone = 0; Bone < UE_ARRAY_COUNT(Bones); ++Bone)
			{
				Cost += FVector::DistSquared(Exit[Bone], FallSamples[Candidate][Bone]);
			}
			if (Cost < BestCost)
			{
				BestCost = Cost;
				Out.FallLoopEntry = Candidate * FallStep;
			}
		}
		return true;
	};

	FSWJumpVariant Standing, Running;
	if (!ReadJump(Takeoffs[0], Standing) || !ReadJump(Takeoffs[1], Running))
	{
		return false;
	}
	TMap<ESWPlayerGait, FSWJumpVariant> Variants;
	for (const auto& Source : {TPair<ESWPlayerGait, UAnimSequence*>{ESWPlayerGait::Walk, Walk},
		TPair<ESWPlayerGait, UAnimSequence*>{ESWPlayerGait::Sprint, Sprint}})
	{
		if (Source.Value && !ReadJump(Source.Value, Variants.Add(Source.Key)))
		{
			return false;
		}
	}
	if (RunLandingAlternative)
	{
		const auto* Primary = Defaults->ForwardLandingVariants.Find(ESWPlayerGait::Run);
		FSWMovingLandingVariant Alternate;
		if (!Primary || !Primary->Sequence ||
			!MakeMoverLandingVariant(*Blueprint->TargetSkeleton, RunLandingAlternative, true, Alternate))
		{
			return false;
		}
		const FSample PrimaryPose = Sample(Primary->Sequence, Primary->PlaybackRange.X);
		const FSample AlternatePose = Sample(Alternate.Sequence, Alternate.PlaybackRange.X);
		for (auto& Pair : Variants)
		{
			const FSample Exit = Sample(Pair.Value.Sequence, Pair.Value.FlightEnd);
			double PrimaryCost = 0.;
			double AlternateCost = 0.;
			for (int32 Bone = 0; Bone < UE_ARRAY_COUNT(Bones); ++Bone)
			{
				PrimaryCost += FVector::DistSquared(Exit[Bone], PrimaryPose[Bone]);
				AlternateCost += FVector::DistSquared(Exit[Bone], AlternatePose[Bone]);
			}
			if (AlternateCost < PrimaryCost)
			{
				Pair.Value.LightLandingOverrides.Add(ESWPlayerGait::Run, Alternate);
			}
		}
	}
	TMap<ESWLandingDirection, FSWJumpVariant> Directions;
	for (const auto& Row : {TPair<ESWLandingDirection, UAnimSequence*>{ESWLandingDirection::Left, Left},
		TPair<ESWLandingDirection, UAnimSequence*>{ESWLandingDirection::Right, Right},
		TPair<ESWLandingDirection, UAnimSequence*>{ESWLandingDirection::Backward, Backward}})
	{
		if (Row.Value && !ReadJump(Row.Value, Directions.Add(Row.Key)))
		{
			return false;
		}
	}
	if (!Directions.IsEmpty())
	{
		Variants.Add(ESWPlayerGait::Run, Running);
		auto* Offset = FindObject<UAnimGraphNode_Base>(Graph, TEXT("AnimGraphNode_OffsetRootBone_0"));
		const FName RotationMode(TEXT("RotationMode"));
		const auto RootMode = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetPlayerRootRotationMode);
		if (!Offset || !Offset->FindPin(RotationMode, EGPD_Input))
		{
			return false;
		}
		if (!FindGroundNativeCall(*Graph, RootMode))
		{
			Offset->Modify();
			Offset->RemoveBindings(RotationMode);
			if (!BindNativeGraphValue(*Graph, *Offset, RotationMode, RootMode))
			{
				return false;
			}
		}
		auto* MovingPose = Blend->FindPin(TEXT("BlendPose_2"), EGPD_Input);
		if (!MovingPose || !BindDirectionalJumpBlend(*Graph, *MovingPose, *MovingTakeoff))
		{
			return false;
		}
	}
	if (!Variants.IsEmpty())
	{
		Blueprint->Modify();
		MovingTakeoff->Modify();
		MovingTakeoff->SetTag(USWMoverGroundAnimInstance::MovingTakeoffEvaluatorTag);
		if (!BindMoverEvaluatorSequence(Blueprint, USWMoverGroundAnimInstance::MovingTakeoffEvaluatorTag,
			GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetMovingJumpSequence)))
		{
			return false;
		}
		if (!Directions.IsEmpty())
		{
			FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
			FKismetEditorUtilities::CompileBlueprint(Blueprint);
			if (Blueprint->Status == BS_Error)
			{
				return false;
			}
		}
		Defaults = Blueprint->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	}
	Defaults->Modify();
	if (!Directions.IsEmpty())
	{
		Defaults->DirectionalJumpVariants = MoveTemp(Directions);
	}
	Defaults->JumpFlightEnd = FVector2D(Standing.FlightEnd, Running.FlightEnd);
	Defaults->FallLoopEntryFromJump = FVector2D(Standing.FallLoopEntry, Running.FallLoopEntry);
	if (!Variants.IsEmpty())
	{
		Defaults->ForwardJumpVariants = MoveTemp(Variants);
	}
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	Blueprint->MarkPackageDirty();
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureMoverLandingRecovery(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}

	UEdGraph* Graph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	auto* AirBlend = Graph ? FindObject<UAnimGraphNode_BlendListByInt>(Graph, TEXT("AnimGraphNode_BlendListByInt_1")) : nullptr;
	UEdGraphPin* ReturnBlendTime = AirBlend ? AirBlend->FindPin(TEXT("BlendTime_0"), EGPD_Input) : nullptr;
	if (!ReturnBlendTime || !ReturnBlendTime->LinkedTo.IsEmpty() || AirBlend->Node.GetBlendTimes().IsEmpty())
	{
		return false;
	}

	FVector2D RecoveryEnd;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FName Tag = Index == 0 ? USWMoverGroundAnimInstance::StandingLandingEvaluatorTag
			: USWMoverGroundAnimInstance::MovingLandingEvaluatorTag;
		const auto* Found = Graph ? Graph->Nodes.FindByPredicate([Tag](const UEdGraphNode* Node)
		{
			const auto* Evaluator = Cast<UAnimGraphNode_SequenceEvaluator>(Node);
			return Evaluator && Evaluator->GetTag() == Tag;
		}) : nullptr;
		const auto* Evaluator = Found ? CastChecked<UAnimGraphNode_SequenceEvaluator>(*Found) : nullptr;
		const auto* Sequence = Cast<UAnimSequence>(FindMoverEvaluatorDefaultSequence(Evaluator));
		const UEdGraphPin* Time = Evaluator ? Evaluator->FindPin(TEXT("ExplicitTime"), EGPD_Input) : nullptr;
		const auto* Clock = Time && Time->LinkedTo.Num() == 1 ? Cast<UK2Node_CallFunction>(Time->LinkedTo[0]->GetOwningNode()) : nullptr;
		const UEdGraphPin* StartPin = Clock ? Clock->FindPin(TEXT("RangeStart"), EGPD_Input) : nullptr;
		const UEdGraphPin* EndPin = Clock ? Clock->FindPin(TEXT("RangeEnd"), EGPD_Input) : nullptr;
		const auto* Skeleton = Sequence ? Sequence->GetSkeleton() : nullptr;
		const int32 Pelvis = Skeleton ? Skeleton->GetReferenceSkeleton().FindBoneIndex(TEXT("pelvis")) : INDEX_NONE;
		if (!StartPin || !EndPin || Pelvis == INDEX_NONE || !StartPin->LinkedTo.IsEmpty() || !EndPin->LinkedTo.IsEmpty())
		{
			return false;
		}

		const double Start = FCString::Atod(*StartPin->DefaultValue);
		const double End = FMath::Min(FCString::Atod(*EndPin->DefaultValue), double(Sequence->GetPlayLength()));
		RecoveryEnd[Index] = FindLandingRecoveryEnd(*Sequence, Pelvis, Start, End);
		if (RecoveryEnd[Index] <= Start)
		{
			return false;
		}
	}

	auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	if (!Defaults->LandingRecoveryEnd.Equals(RecoveryEnd, UE_KINDA_SMALL_NUMBER))
	{
		Blueprint->Modify();
		Defaults->Modify();
		Defaults->LandingRecoveryEnd = RecoveryEnd;
		FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
		Blueprint->MarkPackageDirty();
	}
	return true;
}

namespace
{
bool BindMoverEvaluatorSequence(UAnimBlueprint* Blueprint, FName Tag, FName Method)
{
	UEdGraph* Graph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	const auto* Found = Graph ? Graph->Nodes.FindByPredicate([Tag](const UEdGraphNode* Node)
	{
		const auto* Eval = Cast<UAnimGraphNode_SequenceEvaluator>(Node);
		return Eval && Eval->GetTag() == Tag;
	}) : nullptr;
	auto* Evaluator = Found ? CastChecked<UAnimGraphNode_SequenceEvaluator>(*Found) : nullptr;
	UAnimSequenceBase* DefaultSequence = FindMoverEvaluatorDefaultSequence(Evaluator);
	if (!DefaultSequence)
	{
		return false;
	}

	const FName SequenceName(TEXT("Sequence"));
	const UEdGraphPin* Input = Evaluator->FindPin(SequenceName, EGPD_Input);
	const UEdGraphNode* ExistingGetter = FindGroundNativeCall(*Graph, Method);
	if (!Input || Input->LinkedTo.Num() != 1 || !ExistingGetter || Input->LinkedTo[0]->GetOwningNode() != ExistingGetter)
	{
		const int32 OptionalIndex = Evaluator->ShowPinForProperties.IndexOfByPredicate([SequenceName](const FOptionalPinFromProperty& Pin)
		{
			return Pin.PropertyName == SequenceName;
		});
		if (!Evaluator->FindPin(SequenceName, EGPD_Input) && OptionalIndex == INDEX_NONE)
		{
			return false;
		}
		Blueprint->Modify();
		Graph->Modify();
		Evaluator->Modify();
		if (OptionalIndex != INDEX_NONE)
		{
			Evaluator->SetPinVisibility(true, OptionalIndex);
		}
		if (!BindNativeGraphValue(*Graph, *Evaluator, SequenceName, Method))
		{
			return false;
		}
		auto* Call = FindGroundNativeCall(*Graph, Method);
		UEdGraphPin* DefaultPin = Call ? Call->FindPin(TEXT("DefaultSequence"), EGPD_Input) : nullptr;
		if (!DefaultPin)
		{
			return false;
		}
		Graph->GetSchema()->TrySetDefaultObject(*DefaultPin, DefaultSequence);
		FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
		FKismetEditorUtilities::CompileBlueprint(Blueprint);
		if (!Blueprint->GeneratedClass || Blueprint->Status == BS_Error)
		{
			return false;
		}
	}
	return true;
}

bool MakeMoverLandingVariant(const USkeleton& Skeleton, UAnimSequence* Sequence, bool bMoving,
	FSWMovingLandingVariant& Out)
{
	if (!Sequence || Sequence->GetSkeleton() != &Skeleton || Sequence->HasRootMotion())
	{
		return false;
	}
	const int32 Pelvis = Skeleton.GetReferenceSkeleton().FindBoneIndex(TEXT("pelvis"));
	if (Pelvis == INDEX_NONE)
	{
		return false;
	}
	const FVector2D Range = FindAirbornePlaybackRange(*Sequence, bMoving ? 5 : 4);
	const double End = FindLandingRecoveryEnd(*Sequence, Pelvis, Range.X, Range.Y);
	if (End <= Range.X)
	{
		UE_LOG(LogTemp, Warning, TEXT("Missing authored impact recovery for %s at %.3f"), *Sequence->GetPathName(), Range.X);
		return false;
	}
	Out.Sequence = Sequence;
	Out.PlaybackRange = FVector2D(Range.X, End);
	return true;
}
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureMoverForwardLandingVariants(UAnimBlueprint* Blueprint,
	UAnimSequence* Walk, UAnimSequence* Sprint, UAnimSequence* Run)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>()
		|| !Blueprint->TargetSkeleton || Walk == Sprint)
	{
		return false;
	}
	TMap<ESWPlayerGait, FSWMovingLandingVariant> Variants;
	if (!MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Walk, true, Variants.FindOrAdd(ESWPlayerGait::Walk))
		|| !MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Sprint, true, Variants.FindOrAdd(ESWPlayerGait::Sprint))
		|| (Run && !MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Run, true, Variants.FindOrAdd(ESWPlayerGait::Run)))
		|| !BindMoverEvaluatorSequence(Blueprint, USWMoverGroundAnimInstance::MovingLandingEvaluatorTag,
			GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetMovingLandingSequence)))
	{
		return false;
	}
	auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	Defaults->Modify();
	Defaults->ForwardLandingVariants = MoveTemp(Variants);
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	Blueprint->MarkPackageDirty();
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureMoverHeavyLandingVariants(UAnimBlueprint* Blueprint,
	UAnimSequence* Stand, UAnimSequence* Walk, UAnimSequence* Run, UAnimSequence* Sprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>()
		|| !Blueprint->TargetSkeleton)
	{
		return false;
	}
	TMap<ESWPlayerGait, FSWMovingLandingVariant> Variants;
	FSWMovingLandingVariant StandingVariant;
	if (!MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Stand, false, StandingVariant)
		|| !MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Walk, true, Variants.FindOrAdd(ESWPlayerGait::Walk))
		|| !MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Run, true, Variants.FindOrAdd(ESWPlayerGait::Run))
		|| !MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Sprint, true, Variants.FindOrAdd(ESWPlayerGait::Sprint))
		|| !BindMoverEvaluatorSequence(Blueprint, USWMoverGroundAnimInstance::StandingLandingEvaluatorTag,
			GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetStandingLandingSequence))
		|| !BindMoverEvaluatorSequence(Blueprint, USWMoverGroundAnimInstance::MovingLandingEvaluatorTag,
			GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetMovingLandingSequence)))
	{
		return false;
	}
	auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	Defaults->Modify();
	Defaults->StandingHeavyLanding = StandingVariant;
	Defaults->ForwardHeavyLandingVariants = MoveTemp(Variants);
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	Blueprint->MarkPackageDirty();
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureMoverDirectionalLandingVariants(UAnimBlueprint* Blueprint,
	const TMap<ESWLandingDirection, FSWDirectionalLandingVariants>& Sources)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>()
		|| !Blueprint->TargetSkeleton || Sources.Num() != 3)
	{
		return false;
	}
	TMap<ESWLandingDirection, FSWDirectionalLandingVariants> Authored;
	for (const auto Direction : {ESWLandingDirection::Backward, ESWLandingDirection::Left, ESWLandingDirection::Right})
	{
		const auto* Source = Sources.Find(Direction);
		auto& Target = Authored.FindOrAdd(Direction);
		if (!Source
			|| !MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Source->WalkLight.Sequence, true, Target.WalkLight)
			|| !MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Source->RunLight.Sequence, true, Target.RunLight)
			|| !MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Source->WalkHeavy.Sequence, true, Target.WalkHeavy)
			|| !MakeMoverLandingVariant(*Blueprint->TargetSkeleton, Source->RunHeavy.Sequence, true, Target.RunHeavy))
		{
			return false;
		}
	}
	if (!BindMoverEvaluatorSequence(Blueprint, USWMoverGroundAnimInstance::MovingLandingEvaluatorTag,
		GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetMovingLandingSequence)))
	{
		return false;
	}
	auto* Defaults = Blueprint->GeneratedClass->GetDefaultObject<USWMoverGroundAnimInstance>();
	Defaults->Modify();
	Defaults->DirectionalLandingVariants = MoveTemp(Authored);
	FBlueprintEditorUtils::MarkBlueprintAsModified(Blueprint);
	Blueprint->MarkPackageDirty();
	return true;
}

bool USWGroundLocomotionAuthoringLibrary::BindMoverLandingHandoff(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}
	auto* Graph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	auto* AirBlend = Graph ? FindObject<UAnimGraphNode_BlendListByInt>(Graph, TEXT("AnimGraphNode_BlendListByInt_1")) : nullptr;
	if (!AirBlend)
	{
		return false;
	}

	TArray<TPair<UAnimGraphNode_SequenceEvaluator*, FName>, TInlineAllocator<2>> Landings;
	for (const auto& Branch : {
		TPair<FName, FName>{TEXT("BlendPose_4"), USWMoverGroundAnimInstance::StandingLandingEvaluatorTag},
		TPair<FName, FName>{TEXT("BlendPose_5"), USWMoverGroundAnimInstance::MovingLandingEvaluatorTag}})
	{
		const UEdGraphPin* Input = AirBlend->FindPin(Branch.Key, EGPD_Input);
		auto* Evaluator = Input && Input->LinkedTo.Num() == 1
			? Cast<UAnimGraphNode_SequenceEvaluator>(Input->LinkedTo[0]->GetOwningNode()) : nullptr;
		if (!Evaluator || !Evaluator->Node.GetSequence() ||
			(!Evaluator->GetTag().IsNone() && Evaluator->GetTag() != Branch.Value))
		{
			return false;
		}
		if (Evaluator->GetTag() != Branch.Value)
		{
			Landings.Emplace(Evaluator, Branch.Value);
		}
	}
	if (Landings.IsEmpty())
	{
		return true;
	}

	Blueprint->Modify();
	Graph->Modify();
	for (const auto& Landing : Landings)
	{
		Landing.Key->Modify();
		Landing.Key->SetTag(Landing.Value);
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}

bool USWGroundLocomotionAuthoringLibrary::ConfigureMoverPosePlayback(UAnimBlueprint* Blueprint)
{
	if (!Blueprint || !Blueprint->GeneratedClass || !Blueprint->GeneratedClass->IsChildOf<USWMoverGroundAnimInstance>())
	{
		return false;
	}
	UEdGraph* Graph = FindObject<UEdGraph>(Blueprint, TEXT("AnimGraph"));
	UEdGraph* Leans = FindObject<UEdGraph>(Blueprint, TEXT("AdditiveLeans"));
	if (!Graph || !Leans)
	{
		return false;
	}
	auto* AirBlend = FindObject<UAnimGraphNode_BlendListByInt>(Graph, TEXT("AnimGraphNode_BlendListByInt_1"));
	auto* GroundStack = FindObject<UAnimGraphNode_Base>(Graph, TEXT("AnimGraphNode_BlendStack_3"));
	if (!AirBlend || !GroundStack || GroundStack->GetTag() != USWMoverGroundAnimInstance::GroundBlendStackTag)
	{
		return false;
	}

	Blueprint->Modify();
	Graph->Modify();
	Leans->Modify();
	AirBlend->Modify();
	if (!BindGroundPoseCorrections(*Graph))
	{
		return false;
	}
	if (!BindMoverStateTransition(Blueprint, TEXT("Locomotion Loop"), TEXT("Locomotion Transition"),
		GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, WantsMovingTurn)))
	{
		return false;
	}
	const FName SampleTime = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetAirborneSampleTime);
	const UEdGraphSchema* Schema = Graph->GetSchema();
	for (int32 Branch = 1; Branch <= 5; ++Branch)
	{
		UEdGraphPin* Input = AirBlend->FindPin(*FString::Printf(TEXT("BlendPose_%d"), Branch), EGPD_Input);
		UEdGraphNode* PriorNode = Input && Input->LinkedTo.Num() == 1 ? Input->LinkedTo[0]->GetOwningNode() : nullptr;
		if (Cast<UAnimGraphNode_SequenceEvaluator>(PriorNode))
		{
			continue;
		}
		const auto* Player = Cast<UAnimGraphNode_SequencePlayer>(PriorNode);
		auto* Sequence = Player ? Cast<UAnimSequence>(Player->Node.GetSequence()) : nullptr;
		if (!Sequence)
		{
			return false;
		}
		FGraphNodeCreator<UAnimGraphNode_SequenceEvaluator> Creator(*Graph);
		auto* Evaluator = Creator.CreateNode(false);
		Evaluator->Node.SetSequence(Sequence);
		Evaluator->NodePosX = Player->NodePosX;
		Evaluator->NodePosY = Player->NodePosY;
		Creator.Finalize();
		const FVector2D Range = FindAirbornePlaybackRange(*Sequence, Branch);
		auto* Call = AddGroundNativeCall(*Graph, SampleTime, Evaluator->NodePosX - 290, Evaluator->NodePosY);
		if (!Call)
		{
			return false;
		}
		Schema->TrySetDefaultValue(*Call->FindPinChecked(TEXT("Branch"), EGPD_Input), LexToString(Branch));
		Schema->TrySetDefaultValue(*Call->FindPinChecked(TEXT("RangeStart"), EGPD_Input), LexToString(Range.X));
		Schema->TrySetDefaultValue(*Call->FindPinChecked(TEXT("RangeEnd"), EGPD_Input), LexToString(Range.Y));
		Schema->TrySetDefaultValue(*Call->FindPinChecked(TEXT("bLoop"), EGPD_Input), Branch == 3 ? TEXT("true") : TEXT("false"));
		Input->BreakAllPinLinks();
		if (!ConnectGroundPins(Call->FindPin(UEdGraphSchema_K2::PN_ReturnValue, EGPD_Output),
				Evaluator->FindPin(TEXT("ExplicitTime"), EGPD_Input))
			|| !ConnectGroundPins(Evaluator->FindPin(TEXT("Pose"), EGPD_Output), Input))
		{
			return false;
		}
		FBlueprintEditorUtils::RemoveNode(Blueprint, PriorNode, true);
	}

	const FName LeanX = GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundLeanX);
	if (!FindGroundNativeCall(*Leans, LeanX))
	{
		for (const FName Name : {FName(TEXT("AnimGraphNode_BlendSpacePlayer_2")), FName(TEXT("AnimGraphNode_BlendSpacePlayer_4"))})
		{
			auto* LeanPlayer = FindObject<UAnimGraphNode_BlendSpacePlayer>(Leans, *Name.ToString());
			if (!LeanPlayer || !BindNativeGraphValue(*Leans, *LeanPlayer, TEXT("X"), LeanX)
				|| !BindNativeGraphValue(*Leans, *LeanPlayer, TEXT("Y"), GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetGroundLeanY)))
			{
				return false;
			}
		}
		auto* GaitBlend = FindObject<UAnimGraphNode_Base>(Leans, TEXT("AnimGraphNode_TwoWayBlend_1"));
		if (!GaitBlend || !BindNativeGraphValue(*Leans, *GaitBlend, TEXT("Alpha"),
			GET_FUNCTION_NAME_CHECKED(USWMoverGroundAnimInstance, GetRunLeanWeight)))
		{
			return false;
		}
	}
	FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
	FKismetEditorUtilities::CompileBlueprint(Blueprint);
	return Blueprint->Status != BS_Error;
}
