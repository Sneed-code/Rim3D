#pragma once

// The build-into bar (sneed 2026-12-04, after RimWorld's wall gizmos): click a finished wall, fence or other building and
// a row of big icon tiles shows above the bottom bar, bottom left: "Build copy" of it, and everything that can be built
// into it (a door, autodoor, cooler or vent in a wall, a window cut in it, a gate in a fence; Construction::canReplace).
// Selecting such a building closes any open bar window (the Build menu, Work...), and a tile puts that building in hand,
// made of the clicked one's stuff where it can be, ready to place.

#include "CoreMinimal.h"

#include "ColonySim/Entity.h"

class UWorld;
class USimSubsystem;

namespace BuildIntoBar
{
	/** Draws the bar for the one selected building (call every frame from the overseer's panels with what is selected,
	 *  kNoEntity for nothing or more than a building). */
	void Draw(UWorld* World, USimSubsystem& Bridge, colony::Entity Selected, float Scale);

	/** The Allow tile (a hand: green tick allowed, red cross forbidden) for selected items and bodies, and the Haul things
	 *  tile (a blue ring once marked) for selected chunks, in the same corner (sneed 2026-12-06, RimWorld's forbid and haul
	 *  gizmos). Only in the overseer view. Sends colony::ThingMarkCommand. */
	void DrawMarks(UWorld* World, USimSubsystem& Bridge, const TArray<colony::Entity>& Selected, float Scale);
	int64 MarkFramesDrawn();

	/** How many frames the bar has been drawn, and how many tiles it showed last (smoke tests). */
	int64 FramesDrawn();
	int32 LastTileCount();
}
