#pragma once

// The command tiles of what is selected in the overseer view (sneed 2026-12-04, -12-07, after RimWorld's gizmos): big
// square icon tiles in a row right of the inspect box, bottom left, each with its hotkey letter in the top left corner.
// - Orders (UOrdersSubsystem::DrawSelectedGizmos): Cancel (C) a plan, Deconstruct (X), Repair (R), Move (M).
// - The build-into tiles for one finished colony building: "Build copy" (T) of it, and everything that can be built into
//   it (a door, autodoor, cooler or vent in a wall, a window cut in it, a gate in a fence; Construction::canReplace). A tile
//   puts that building in hand, made of the clicked one's stuff where it can be, ready to place.
// - Allow (a hand: green tick allowed, red cross forbidden) for items and bodies, Haul things (a blue ring once marked) for
//   chunks (sneed 2026-12-06, RimWorld's forbid and haul gizmos). Sends colony::ThingMarkCommand.
// Picking something no longer closes an open bar window (sneed 2026-12-07); while one is open the inspect box goes top right
// and these tiles wait.

#include "CoreMinimal.h"

#include "ColonySim/Entity.h"

class UTexture;
class UWorld;
class USimSubsystem;

namespace BuildIntoBar
{
	enum class EBadge : uint8
	{
		None,
		Tick,   // green tick, top right
		Cross,  // red cross
		Ring,   // blue ring
	};

	/** One command tile's look. */
	struct FGizmo
	{
		const char* Id = "";
		UTexture* Icon = nullptr;
		FString Label;
		FString Key;               // the hotkey letter shown top left, empty for none
		bool bOn = false;          // accent border (the order is on, the building in hand)
		bool bLocked = false;      // greyed, can't be clicked
		UTexture* Corner = nullptr;  // a small picture top right (the plus of "Build copy")
		EBadge Badge = EBadge::None;
	};

	/** Draws a tile at the cursor of the current window, after the ones before it in the row (`Count` counts them); true
	 *  when clicked. The caller shows the tooltip (ImGui::IsItemHovered is the tile). */
	bool GizmoTile(const FGizmo& Gizmo, float Size, float Scale, int32& Count);

	/** The tile side for the bottom-left row (the same as the colonist box's Draft tile). */
	float TileSize(float Scale);

	/** The build-into tiles for one selected finished colony building (none for anything else). */
	void DrawInto(UWorld* World, USimSubsystem& Bridge, colony::Entity Selected, float Size, float Scale, int32& Count);

	/** Allow and Haul things tiles for the selected items, bodies and chunks. */
	void DrawMarks(UWorld* World, USimSubsystem& Bridge, const TArray<colony::Entity>& Selected, float Size, float Scale, int32& Count);

	/** T (sneed 2026-12-07): another of the one selected finished colony building in hand, made of its stuff. False if
	 *  nothing fitting is selected. */
	bool BuildCopy(UWorld* World, USimSubsystem& Bridge, colony::Entity Selected);

	int64 MarkFramesDrawn();
	/** How many frames the build-into tiles have been drawn, and how many tiles they showed last (smoke tests). */
	int64 FramesDrawn();
	int32 LastTileCount();
}
