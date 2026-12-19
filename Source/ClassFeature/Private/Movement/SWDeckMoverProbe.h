#pragma once

#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

class UMoverComponent;
class UCapsuleComponent;
class UCommonLegacyMovementSettings;
class UPrimitiveComponent;
struct FSimulationTickParams;
struct FMoverTimeStep;
struct FMoverSyncState;
struct FMoverInputCmdContext;

namespace SWDeckMover
{
inline bool Enabled()
{
#if UE_BUILD_DEVELOPMENT || WITH_EDITOR
	static const bool bEnabled = FParse::Param(FCommandLine::Get(), TEXT("SWDeckContactProbe"));
	return bEnabled && IsInGameThread();
#else
	return false;
#endif
}

void SampleFloor(const FSimulationTickParams& Params, const UCommonLegacyMovementSettings& Settings,
	UPrimitiveComponent& Base, const UCapsuleComponent& Capsule, const FVector& Up);

void Snapshot(const UMoverComponent& Mover, const TCHAR* Event, const FMoverTimeStep& Step,
	const FMoverSyncState& Sync, const FMoverInputCmdContext* Input = nullptr, const FString& Detail = FString());
}
