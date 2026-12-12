#pragma once

// The animal command tiles of the overseer view (sneed 2026-12-10): click an animal and its orders show up as icon tiles
// beside the inspect box, the same row as BuildIntoBar's tiles.
// - A wild living animal: Tame and Hunt (a lit border once marked).
// - A tame living one: Slaughter.
// - A dead animal: Butcher, a 3 second cut on the spot that puts its meat and leather in the cutter's bag
//   (docs/design/hunting.md, "Butchering in the field"). Hunters do this to their own kills without the mark.
// Every tile sends colony::MarkAnimalCommand for each selected animal it fits.

#include "CoreMinimal.h"

#include "ColonySim/Entity.h"

class UWorld;
class USimSubsystem;

namespace AnimalGizmos
{
	/** Draws the tiles that fit the selected animals, after `Count` tiles already in the row. */
	void Draw(UWorld* World, USimSubsystem& Bridge, const TArray<colony::Entity>& Selected, float Size, float Scale, int32& Count);

	/** How many frames the animal tiles have been drawn (smoke tests). */
	int64 FramesDrawn();
}
