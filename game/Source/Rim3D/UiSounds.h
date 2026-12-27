#pragma once

// What the menus sound like (docs/design/sound.md "Menus"). One hook on ImGui sees every click, tab, slider, tick box, window and
// dragged item of every panel, so no panel plays its own. It only notes which cue is due; UWorldSoundsSubsystem plays them.
// Console: Sound.Menus 0 turns them off (the mixer's "Menus and letters" slider sets how loud).

#include "CoreMinimal.h"

namespace UiSounds
{
	/** Hooks into the current ImGui context, once (ColonyHud::ApplyFrameStyle calls it). */
	RIM3D_API void Install();

	/** A cue for the ear is due: a menu's, or an order's. The same one again within a moment is dropped. */
	RIM3D_API void Say(const TCHAR* Cue);

	/** What is due since last asked. */
	RIM3D_API TArray<FString> Take();
}
