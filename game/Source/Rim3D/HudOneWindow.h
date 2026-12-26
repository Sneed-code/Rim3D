#pragma once

#include "CoreMinimal.h"

/**
 * Keeps the whole interface inside the game's own window (docs/design/frame-cost.md). The ImGui plugin turns ImGui's
 * "multi-viewports" on: a panel that reaches past the game's edge becomes a Windows window of its own, with its own
 * drawing surface that is shown again every frame. The bottom bar runs 4 pixels past the screen's bottom, so the colony
 * view always had one, and it took it from about 60 fps to 18 (sneed 2026-12-25). Off, every panel is drawn in the one
 * picture and is cut off at its edge.
 */
namespace HudOneWindow
{
	/** Called at each frame's start by the game module: the game's ImGui, once there is a game window. */
	void EveryFrame();

	/** Windows of their own that ImGui has open now, for the smokes: must be 0. */
	int32 ExtraWindows();

	/** Draw commands and points of the last frame's interface, before and after they were cut up (HudDrawSplit.h). */
	struct FDrawn
	{
		int32 Commands = 0;
		int32 Points = 0;
		int32 PointsHanded = 0;     // what the overlay copies now
		int64 PointsHandedOld = 0;  // what it would have copied
	};
	FDrawn LastDrawn();
}
