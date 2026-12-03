#pragma once

// Item pictures in the ImGui screens (sneed 2026-12-03: "icons for all items, e.g. the packaged survival meal, in storage
// and on the character screen with the starting items"). The picture is the thing's own model photographed in a small
// studio far under the map (UInventoryPanelSubsystem::GetItemIcon, made one a frame on first ask); until it is ready, or
// for a thing with no model, the tile shows the thing's initials on its category colour, so every item has a tile.

#include "CoreMinimal.h"

#include "ColonySim/Defs.h"

class UTexture;
class UWorld;

namespace ItemIconTile
{
	/** The picture of a thing, or null while it is being made (or there is no model). */
	UTexture* Get(UWorld* World, colony::DefId Def);

	/** A square tile of side `Size` at the cursor (it takes the space): the picture or the initials, a count in the
	 *  bottom right corner when `Count` > 1, the label as a tooltip. True if clicked. */
	bool Tile(UWorld* World, colony::DefId Def, const FString& Label, int32 Count, float Size);

	/** A small picture at the cursor on the text line (a table row's thing), `Size` high; nothing drawn while it has none. */
	void Inline(UWorld* World, colony::DefId Def, const FString& Label, float Size);

	/** How many tiles were drawn since the game started, and how many of them had a picture (smoke tests). */
	int64 TilesDrawn();
	int64 TilesWithPicture();
}
