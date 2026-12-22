#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Things.h"

class USimSubsystem;

/** What a grave, pod, workshop or other building with an effect of its own says and offers in the inspect box
 *  (docs/design/facilities.md). The sim gives the lines and the orders (colony::Facilities); this only draws them. */
namespace FacilityPanel
{
	/** Draws nothing for a building without such an effect or fuel. Call inside the inspect window. */
	void Draw(USimSubsystem& Bridge, colony::Entity Building, float Scale);
}
