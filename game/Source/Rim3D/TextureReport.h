#pragma once

#include "CoreMinimal.h"

/**
 * What the textures take of the graphics memory (docs/design/clean-shade.md). Unreal keeps streamed textures inside a pool of a
 * set size; when more is wanted than fits, everything on screen gets blurry. `Perf.Textures` writes the figures and the largest
 * textures to the log.
 */
namespace TextureReport
{
	struct FFigures
	{
		/** The pool, what the picture asks of it now, and the most it ever asked (MB). */
		double PoolMB = 0.0;
		double WantedMB = 0.0;
		double MostWantedMB = 0.0;
		/** Everything loaded, and how much of that never makes room for anything else (MB). */
		double LoadedMB = 0.0;
		double FixedMB = 0.0;
		int32 Textures = 0;
		bool Fits() const { return PoolMB <= 0.0 || MostWantedMB <= PoolMB; }
	};

	/** Adds everything up; the largest go to the log if Largest is over 0. Slow (every texture is looked at): not for every frame. */
	FFigures Measure(int32 Largest);

	/** The pool for this graphics card: what the quality step asks for, but never more than a quarter of the card's memory. */
	float PoolFor(float WantedMB);
}
