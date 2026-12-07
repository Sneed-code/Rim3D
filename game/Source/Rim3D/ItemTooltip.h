#pragma once

// Item tooltips like an MMO's (sneed 2026-12-04, docs/design/item-tooltips.md): the name in its quality's colour (awful
// grey, poor and normal white, good green, excellent blue, masterwork purple, legendary orange), then white facts, green
// equip and use effects, and the market value in silver at the bottom. The sim writes every line (colony::describeItem);
// this only draws them in the Canopy tooltip box.

#include "CoreMinimal.h"

#include <imgui.h>

#include "ColonySim/Entity.h"

class UWorld;

namespace colony
{
	class Sim;
}

namespace ItemTooltip
{
	/** The colour of a quality level (0 awful .. 6 legendary); white for -1 (no quality). */
	ImVec4 QualityColor(int32 Quality);

	/** The quality's border colour for an item box, or 0 when the box keeps its plain edge (no quality, poor, normal). */
	ImU32 QualityEdge(int32 Quality);

	/** Draws the tooltip of a thing now (call while its box is hovered). `Hint` (the clicks it takes) goes under it in
	 *  grey; `Heading` (e.g. "Primary", "Torso") above the title. Falls back to the hint alone for a dead id. */
	void Show(UWorld* World, const colony::Sim& Sim, colony::Entity Thing, const FString& Hint = FString(), const FString& Heading = FString());

	/** How many item tooltips have been drawn since the game started (smoke tests). */
	int64 Shown();
}
