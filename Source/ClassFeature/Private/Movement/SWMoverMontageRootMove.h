#pragma once

#include "DefaultMovementSet/LayeredMoves/AnimRootMotionLayeredMove.h"
#include "DefaultMovementSet/LayeredMoves/BasicLayeredMoves.h"
#include "SWMoverMontageRootMove.generated.h"

/** Applies gameplay-facing rules to the authored montage root motion. */
USTRUCT()
struct FSWMoverMontageRootMove : public FLayeredMove_AnimRootMotion
{
	GENERATED_BODY()

	FVector TranslationDirection = FVector::ZeroVector;
	bool bPreserveFacing = false;

	virtual bool GenerateMove(const FMoverTickStartData& StartState, const FMoverTimeStep& TimeStep,
		const UMoverComponent* Mover, UMoverBlackboard* Blackboard, FProposedMove& Proposed) override;
	virtual FLayeredMoveBase* Clone() const override;
	virtual void NetSerialize(FArchive& Ar) override;
	virtual UScriptStruct* GetScriptStruct() const override;
};

template<>
struct TStructOpsTypeTraits<FSWMoverMontageRootMove> : public TStructOpsTypeTraitsBase2<FSWMoverMontageRootMove>
{
	enum { WithCopy = true };
};

USTRUCT()
struct FSWMoverHitReactionPush : public FLayeredMove_LinearVelocity
{
	GENERATED_BODY()

	FSWMoverHitReactionPush();
	virtual void NetSerialize(FArchive& Ar) override;
	virtual bool GenerateMove_Async(const FMoverTickStartData& StartState, const FMoverTimeStep& TimeStep,
		UMoverBlackboard* Blackboard, FProposedMove& Proposed) override;
	virtual bool HasGameplayTag(FGameplayTag TagToFind, bool bExactMatch) const override;
	virtual FLayeredMoveBase* Clone() const override { return new FSWMoverHitReactionPush(*this); }
	virtual UScriptStruct* GetScriptStruct() const override { return StaticStruct(); }

private:
	void ApplyFinishVelocityClamp();
};

template<>
struct TStructOpsTypeTraits<FSWMoverHitReactionPush> : public TStructOpsTypeTraitsBase2<FSWMoverHitReactionPush>
{
	enum { WithCopy = true };
};
