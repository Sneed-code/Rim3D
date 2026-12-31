#pragma once

// How the simulated gas of the spells' fires is laid out (docs/design/abilities.md "The gas"): plain C++, the same for the program
// that works it out (tools/spellfx/gas.cpp), the art step that makes the textures of it and the game that draws it.

#include <algorithm>
#include <cmath>

namespace spellgas
{
	// The burst: frames bunch up at the start, where it is fast, and its box grows with it. Metres and seconds, for a fire that
	// reaches 4.5 m.
	constexpr int BurstFrames = 48;
	constexpr float BurstSeconds = 4.8f;
	constexpr float BurstReach = 4.5f;
	constexpr float BurstMostHalf = 8.1f;   // the space it was worked out in
	constexpr float BurstMostTall = 19.8f;

	/** Seconds after the burst that frame shows; frames in between too. */
	inline float BurstTime(float Frame)
	{
		const float S = Frame / static_cast<float>(BurstFrames - 1);
		return BurstSeconds * (0.28f * S + 0.72f * S * S);
	}
	/** The other way round: which frame shows that moment. */
	inline float BurstFrame(float Seconds)
	{
		const float S = (-0.28f + std::sqrt(0.0784f + 2.88f * std::max(0.0f, Seconds) / BurstSeconds)) / 1.44f;
		return std::min(S, 1.0f) * static_cast<float>(BurstFrames - 1);
	}
	/** Half the width of its box, and its height. */
	inline float BurstHalf(float Seconds)
	{
		return std::min(BurstMostHalf, 3.4f + 7.0f * (1.0f - std::exp(-Seconds / 0.7f)));
	}
	inline float BurstTall(float Seconds)
	{
		return std::min(BurstMostTall, 4.5f + 6.6f * Seconds);
	}

	// The flight: a ball in the wind of its own speed, going round and round; its tail points down the box.
	/** How far the soot has cooled between the flames, by a burst's age: at first it is nearly all fire. */
	inline float BurstSooty(float T)
	{
		const float U = std::fmin(1.0f, std::fmax(0.0f, (T - 0.05f) / 1.7f));
		return 0.22f + 0.66f * U * U * (3.0f - 2.0f * U);
	}

	constexpr int FlightFrames = 32;
	constexpr float FlightRate = 30.0f;    // frames a second
	constexpr float FlightSpeed = 12.0f;   // metres a second it was worked out for
	constexpr float FlightBall = 0.40f;    // the ball's radius, metres
	constexpr float FlightAhead = 0.80f;   // of its box before the ball's middle

	constexpr float FlightHalf = 1.4222f;    // half its box's width, and its height
	constexpr float FlightTall = 7.9644f;

	// How the frames lie in their volume texture: so many side by side, deep and on top of each other.
	struct Tiles
	{
		int X, Y, Z;
	};
	constexpr Tiles BurstTiles{6, 4, 2};
	constexpr Tiles FlightTiles{4, 4, 2};
}
