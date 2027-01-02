#pragma once

#include "CoreMinimal.h"

#include "ColonySim/Things.h"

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

	/**
	 * Time stopped (docs/design/abilities.md "Time stop"): everything on the world's clock stands still, water, leaves and flames too, and only
	 * `Free` goes on in its own seconds. UTimeStopSubsystem calls this every frame; `Pace` is what the world still has, easing down and up.
	 */
	RIM3D_API void SetStop(UWorld* World, bool bStopped, colony::Entity Free, float Pace);
	RIM3D_API bool IsStopped(const UWorld* World);
	/** For whom time goes on while it is stopped; nobody otherwise. */
	RIM3D_API colony::Entity GetFree(const UWorld* World);
	/** Whether this one goes on while all else stands still. */
	RIM3D_API bool IsFree(const UWorld* World, colony::Entity Thing);
	/** A frame's seconds for one body, what it wears and holds: its own while time is stopped for it, else the world's. */
	RIM3D_API float BodySeconds(const UWorld* World, colony::Entity Thing, float DeltaTime);
	/** The same for what is the player's alone (recoil, keys held, the view's own shake): the world's seconds, or real ones in stopped time. */
	RIM3D_API float PlayerSeconds(const UWorld* World, float DeltaTime);
	/**
	 * A frame's seconds for one piece of an effect this old. While time is stopped only the free one's doings begin anything, and what they
	 * begin gets no further than its beginning: it runs down in its first quarter of a second and hangs there until time goes on.
	 */
	RIM3D_API float EffectSeconds(const UWorld* World, float Age, float DeltaTime);
}
