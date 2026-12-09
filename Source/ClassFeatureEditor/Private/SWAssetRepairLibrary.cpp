#include "SWAssetRepairLibrary.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMesh.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/ObjectRedirector.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"
#include "EdGraph/EdGraph.h"
#include "K2Node_CallFunction.h"
#include "K2Node_InputAction.h"
#include "K2Node_InputAxisEvent.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Movement/SWNavigationBlueprintLibrary.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"

bool USWAssetRepairLibrary::ReplaceMontageSequence(UAnimMontage* Montage, UAnimSequence* Previous, UAnimSequence* Replacement)
{
    if (!Montage || !Previous || !Replacement || (GEditor && GEditor->PlayWorld)
        || Previous->GetSkeleton() != Replacement->GetSkeleton()
        || !FMath::IsNearlyEqual(Previous->GetPlayLength(), Replacement->GetPlayLength()))
    {
        return false;
    }

    TArray<FAnimSegment*> Segments;
    for (FSlotAnimationTrack& Track : Montage->SlotAnimTracks)
    {
        for (FAnimSegment& Segment : Track.AnimTrack.AnimSegments)
        {
            if (Segment.GetAnimReference() == Previous) Segments.Add(&Segment);
        }
    }
    if (Segments.IsEmpty()) return false;

    Montage->Modify();
    for (FAnimSegment* Segment : Segments) Segment->SetAnimReference(Replacement);
    Montage->PostEditChange();
    Montage->MarkPackageDirty();
    return true;
}

TArray<int32> USWAssetRepairLibrary::RepairInvalidConvexCollision(UStaticMesh* Mesh, bool bApply)
{
    TArray<int32> Invalid;
    UBodySetup* Body = Mesh ? Mesh->GetBodySetup() : nullptr;
    if (!Body || (GEditor && GEditor->PlayWorld)) return Invalid;

    Body->CreatePhysicsMeshes();
    TArray<FKConvexElem>& Hulls = Body->AggGeom.ConvexElems;
    for (int32 Index = 0; Index < Hulls.Num(); ++Index)
    {
        if (!Hulls[Index].GetChaosConvexMesh()) Invalid.Add(Index);
    }

    if (bApply && !Invalid.IsEmpty() && Invalid.Num() < Hulls.Num())
    {
        Mesh->Modify();
        Body->Modify();
        for (int32 Index = Invalid.Num() - 1; Index >= 0; --Index)
        {
            Hulls.RemoveAt(Invalid[Index]);
        }
        Body->InvalidatePhysicsData();
        Body->CreatePhysicsMeshes();
        Mesh->MarkPackageDirty();
    }
    return Invalid;
}

int32 USWAssetRepairLibrary::MigrateWeatherDemoInput(UBlueprint* Blueprint)
{
    if (!Blueprint || (GEditor && GEditor->PlayWorld)) return 0;
    const TSet<FName> Axes = {TEXT("LookUp"), TEXT("LookUpRate"), TEXT("MoveForward"), TEXT("MoveRight"), TEXT("Turn"), TEXT("TurnRate")};
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    int32 Migrated = 0;
    for (UEdGraph* Graph : Graphs)
    {
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            FName* InputName = nullptr;
            if (UK2Node_InputAxisEvent* Axis = Cast<UK2Node_InputAxisEvent>(Node); Axis && Axes.Contains(Axis->InputAxisName))
                InputName = &Axis->InputAxisName;
            if (UK2Node_InputAction* Action = Cast<UK2Node_InputAction>(Node); Action && Action->InputActionName == TEXT("Jump"))
                InputName = &Action->InputActionName;
            if (!InputName) continue;
            Node->Modify();
            *InputName = FName(*(TEXT("StylizedWeatherDemo_") + InputName->ToString()));
            Node->ReconstructNode();
            ++Migrated;
        }
    }
    if (Migrated)
    {
        FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
        FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
    }
    return Blueprint->Status == BS_Error ? -1 : Migrated;
}

bool USWAssetRepairLibrary::MigrateRandomNavigationCall(UBlueprint* Blueprint)
{
    if (!Blueprint || (GEditor && GEditor->PlayWorld)) return false;
    UFunction* Replacement = USWNavigationBlueprintLibrary::StaticClass()->FindFunctionByName(
        GET_FUNCTION_NAME_CHECKED(USWNavigationBlueprintLibrary, SampleNavigableLocation));
    if (!Replacement) return false;

    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    TArray<UK2Node_CallFunction*> LegacyCalls;
    for (UEdGraph* Graph : Graphs)
    {
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            UK2Node_CallFunction* Call = Cast<UK2Node_CallFunction>(Node);
            if (!Call || Call->FunctionReference.GetMemberName() != TEXT("K2_GetRandomPointInNavigableRadius")) continue;
            LegacyCalls.Add(Call);
        }
    }
    if (LegacyCalls.IsEmpty()) return false;
    for (UK2Node_CallFunction* Call : LegacyCalls)
    {
        Call->Modify();
        Call->SetFromFunction(Replacement);
        Call->ReconstructNode();
        for (const UEdGraphPin* Pin : Call->Pins)
        {
            if (Pin->bOrphanedPin && !Pin->LinkedTo.IsEmpty()) return false;
        }
    }
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(Blueprint);
    FKismetEditorUtilities::CompileBlueprint(Blueprint, EBlueprintCompileOptions::SkipSave);
    return Blueprint->Status != BS_Error;
}

FString USWAssetRepairLibrary::DescribeBlueprintState(UBlueprint* Blueprint)
{
    if (!Blueprint || !Blueprint->GeneratedClass) return TEXT("{}");
    auto Result = MakeShared<FJsonObject>();
    Result->SetStringField(TEXT("parent"), GetPathNameSafe(Blueprint->ParentClass));
    TArray<UEdGraph*> Graphs; Blueprint->GetAllGraphs(Graphs);
    TArray<TSharedPtr<FJsonValue>> Nodes;
    for (const UEdGraph* Graph : Graphs) for (const UEdGraphNode* Node : Graph->Nodes)
        if (Node) Nodes.Add(MakeShared<FJsonValueString>(Graph->GetName() + TEXT("|") + Node->GetName() + TEXT("|") + Node->GetClass()->GetPathName() + TEXT("|") + Node->NodeGuid.ToString()));
    Result->SetArrayField(TEXT("nodes"), Nodes);
    auto Defaults = MakeShared<FJsonObject>();
    UObject* CDO = Blueprint->GeneratedClass->GetDefaultObject();
    for (TFieldIterator<FProperty> It(Blueprint->GeneratedClass); It; ++It)
    {
        if (!It->HasAnyPropertyFlags(CPF_Edit | CPF_BlueprintVisible) || It->HasAnyPropertyFlags(CPF_Transient | CPF_Deprecated)) continue;
        FString Value; It->ExportText_InContainer(0, Value, CDO, nullptr, CDO, PPF_None);
        Defaults->SetStringField(It->GetName(), Value);
    }
    Result->SetObjectField(TEXT("defaults"), Defaults);
    FString Text; FJsonSerializer::Serialize(Result, TJsonWriterFactory<>::Create(&Text)); return Text;
}

bool USWAssetRepairLibrary::CreateHistoricalRedirector(const FString& PackageName, UObject* Destination)
{
    if (!GIsEditor || (GEditor && GEditor->PlayWorld) || !Destination
        || !PackageName.StartsWith(TEXT("/Game/")) || !FPackageName::IsValidLongPackageName(PackageName)
        || PackageName == Destination->GetOutermost()->GetName() || FPackageName::DoesPackageExist(PackageName)) return false;
    UBlueprint* Blueprint = Cast<UBlueprint>(Destination);
    if (Blueprint && (!Blueprint->GeneratedClass || Blueprint->Status == BS_Error)) return false;
    const FString AssetName = FPackageName::GetLongPackageAssetName(PackageName);
    UPackage* Package = CreatePackage(*PackageName);
    if (FindObject<UObject>(Package, *AssetName)) return false;
    auto Alias = [&](const FString& Name, UObject* Target, bool bAsset)
    {
        auto* Redirector = NewObject<UObjectRedirector>(Package, FName(*Name), RF_Public | (bAsset ? RF_Standalone : RF_NoFlags));
        Redirector->DestinationObject = Target;
        if (bAsset) FAssetRegistryModule::AssetCreated(Redirector);
        return Redirector;
    };
    UObjectRedirector* Redirector = Alias(AssetName, Destination, true);
    if (Blueprint)
    {
        // Historical maps and class soft references also address the generated class/CDO.
        Alias(AssetName + TEXT("_C"), Blueprint->GeneratedClass, false);
        Alias(TEXT("Default__") + AssetName + TEXT("_C"), Blueprint->GeneratedClass->GetDefaultObject(), false);
    }
    Package->MarkPackageDirty();
    const FString Filename = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    return UPackage::SavePackage(Package, Redirector, *Filename, Args);
}
