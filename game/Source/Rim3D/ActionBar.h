#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"

#include "KeyBindings.h"

namespace colony
{
	class DefDatabase;
}

/**
 * The action bar's slots (docs/design/controls.md, "The action bar"; sneed 2026-12-26): nineteen, the first on 1 to 9, 0, -, =, [, ] and / until
 * changed. An ability or a talent that is used with a key sits in a slot and answers to that slot's key; the Settings window's
 * Controls page changes the keys and what sits where. Both are the player's settings (GameUserSettings.ini, [Rim3D.Keys]), not a save's.
 *
 * Things are named "ability:Fireball" and "talent:FocusedAim". Who sits where is worked out by the sim's ColonySim/ActionBar.h.
 */
namespace Rim3DBar
{
	/** Reads what can sit on the bar. Until the first call nothing has a slot; cheap when they are the same defs as before. */
	RIM3D_API void Use(const colony::DefDatabase& Defs);
	/** The slot it sits in, 0-based, or INDEX_NONE. */
	RIM3D_API int32 SlotOf(const FString& Thing);
	/** The key action of the slot it sits in; ERim3DAction::Count, which is never pressed, when it has none. */
	RIM3D_API ERim3DAction ActionOf(const FString& Thing);
	RIM3D_API ERim3DAction SlotAction(int32 Slot);
	/** "1", "]": the key it answers to, empty without a slot. */
	RIM3D_API FString KeyLabel(const FString& Thing);
	/** Puts it into a slot; what was there takes its old one. Saved at once. */
	RIM3D_API void Place(int32 Slot, const FString& Thing);
	RIM3D_API void ResetPlaces();
	/** The slots, their keys and what sits in them, with ImGui inside a window someone else began. */
	RIM3D_API void DrawPage(float Scale);
}
