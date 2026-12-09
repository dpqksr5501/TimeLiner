#pragma once

#include "Components/PrimitiveComponent.h"
#include "Interfaces/MovementBaseInterface.h"

namespace SWMovementBase
{
	// Deck and test callers have a primitive component. Route both character and
	// movement-component calls through the engine's movement-base interface.
	template <typename TargetType>
	void Set(TargetType& Target, UPrimitiveComponent* Component)
	{
		FMovementBaseInterfaceData Base(Component);
		Target.SetBase(Component ? &Base : nullptr);
	}
}
