#pragma once

#include "CoreMinimal.h"

/**
 * How much of a frame Unreal's physics lives through. A frame longer than MaxPhysicsDeltaTime (Config/DefaultEngine.ini) moves
 * falling things on by that much only, so on a slow PC they fall in slow motion. Unset it is 1/30 s: at 10 frames a second
 * everything fell at a third of its speed while our own clocks ran on, and dead machines were put to sleep standing, pieces of
 * a broken building frozen in the air (found 2026-12-26). Now it is 0.1 s, six substeps of 1/60 s.
 * A clock that gives falling things their time counts with FrameSeconds, never with the plain frame.
 */
namespace RimPhysics
{
	/** The same number as MaxPhysicsDeltaTime in DefaultEngine.ini (tools/check_lessons.py compares them). */
	constexpr float MaxFrameSeconds = 0.1f;

	/** The physics' share of a frame of DeltaTime seconds. */
	inline float FrameSeconds(float DeltaTime)
	{
		return FMath::Min(DeltaTime, MaxFrameSeconds);
	}
}
