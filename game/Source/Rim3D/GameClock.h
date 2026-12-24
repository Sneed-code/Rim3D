#pragma once

#include "CoreMinimal.h"

/**
 * The clock for game timers that count seconds of play (how long a pressed attack is kept, an alert's age, a falling pod).
 * In play it is exactly FPlatformTime::Seconds(). A smoke test with the steady clock on (docs/setup/steady-clock.md) lets
 * no frame count for more than MaxStep seconds of game time, however long it took to draw; this clock then runs with the
 * game, so a timer lasts as many frames and sim steps as it would on a fast PC.
 *
 * Stopwatches (how long a build took) and anything that waits for the PC itself keep FPlatformTime. Game thread only.
 */
namespace GameClock
{
	/** Seconds, only good for differences. Never goes back when the steady clock starts or stops. */
	RIM3D_API double Seconds();

	/** No frame counts for more than MaxStep seconds from now on (Unreal's own UGameEngine::MaxDeltaTime): frames that are
	 *  shorter are untouched. False when the engine can't do it (not a game). Again with another MaxStep changes it. */
	RIM3D_API bool StartSteady(double MaxStep);

	/** Back to real time. */
	RIM3D_API void StopSteady();

	RIM3D_API bool IsSteady();
}
