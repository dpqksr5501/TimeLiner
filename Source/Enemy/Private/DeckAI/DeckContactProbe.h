#pragma once

#include "CoreMinimal.h"

namespace SWDeckContact
{
#if UE_BUILD_DEVELOPMENT || WITH_EDITOR
	bool Enabled();
	void Sample(AActor* Actor, const TCHAR* Event, const FHitResult* Hit = nullptr,
		const FVector& Delta = FVector::ZeroVector, int32 Result = INDEX_NONE);
#else
	inline bool Enabled() { return false; }
	inline void Sample(AActor*, const TCHAR*, const FHitResult* = nullptr,
		const FVector& = FVector::ZeroVector, int32 = INDEX_NONE) {}
#endif
}
