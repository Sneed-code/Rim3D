#pragma once

#include "CoreMinimal.h"

class UWorld;

/**
 * The world's pace, shared by all that slow it down (focus, the knell's marking): the slowest one asked for holds, and full pace comes
 * back when the last lets go. Whoever changes the pace without asking here (the death screen) keeps it.
 */
namespace Rim3DSlowTime
{
	/** `Who` wants the world at this share of its pace; 1 lets go. Cheap to call every frame. */
	RIM3D_API void Set(UWorld* World, FName Who, float Pace);
	/** What this has the world at now, 1 when nobody slows it. */
	RIM3D_API float GetPace(const UWorld* World);
	/**
	 * A frame's seconds for what follows the player's hand and eye (the view, the gun coming up, the body turning after the crosshair):
	 * as long as at full pace, however slow the world is.
	 */
	RIM3D_API float OwnSeconds(const UWorld* World, float DeltaTime);
}
