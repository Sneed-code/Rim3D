#pragma once

// The pictures a breath of smoke is drawn with (docs/design/smoking.md): sixteen soft rounds full of threads, as smoke looks that
// has been stirred: each point is followed back through a few turns of swirling air to where its smoke came from. Plain C++, so
// that tools/smoking/preview.cpp makes exactly the same ones without Unreal.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace BreathPicture
{
	constexpr int Across = 4;      // pictures in a row, and rows
	constexpr int Pixels = 256;    // of one picture, each way

	inline float Hash(int X, int Y, int Seed)
	{
		uint32_t H = static_cast<uint32_t>(X) * 374761393u + static_cast<uint32_t>(Y) * 668265263u + static_cast<uint32_t>(Seed) * 2246822519u;
		H = (H ^ (H >> 13)) * 1274126177u;
		return static_cast<float>((H ^ (H >> 16)) & 0xFFFFu) / 65535.0f;
	}

	inline float Noise(float X, float Y, int Seed)
	{
		const float Fx = std::floor(X);
		const float Fy = std::floor(Y);
		const int Ix = static_cast<int>(Fx);
		const int Iy = static_cast<int>(Fy);
		const auto Ease = [](float T) { return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f); };
		const float U = Ease(X - Fx);
		const float V = Ease(Y - Fy);
		const float A = Hash(Ix, Iy, Seed) * (1.0f - U) + Hash(Ix + 1, Iy, Seed) * U;
		const float B = Hash(Ix, Iy + 1, Seed) * (1.0f - U) + Hash(Ix + 1, Iy + 1, Seed) * U;
		return A * (1.0f - V) + B * V;
	}

	/** How thick the smoke is at U, V (-1 to 1) of picture `Seed`, 0 to 1. */
	inline float Thick(float U, float V, int Seed)
	{
		float X = U;
		float Y = V;
		// Back along the swirls: big slow ones carry the small ones.
		for (int Step = 0; Step < 26; ++Step)
		{
			const float E = 0.02f;
			float Vx = 0.0f;
			float Vy = 0.0f;
			float Scale = 1.5f;
			float Strong = 1.0f;
			for (int Octave = 0; Octave < 3; ++Octave)
			{
				const int S = Seed * 31 + Octave * 7;
				Vx += Strong * (Noise(X * Scale + 9.0f, (Y + E) * Scale + 9.0f, S) - Noise(X * Scale + 9.0f, (Y - E) * Scale + 9.0f, S)) / (2.0f * E * Scale);
				Vy -= Strong * (Noise((X + E) * Scale + 9.0f, Y * Scale + 9.0f, S) - Noise((X - E) * Scale + 9.0f, Y * Scale + 9.0f, S)) / (2.0f * E * Scale);
				Scale *= 2.3f;
				Strong *= 0.55f;
			}
			X -= Vx * 0.026f;
			Y -= Vy * 0.026f;
		}
		const float From = std::sqrt(X * X + Y * Y);
		const float Round = std::exp(-From * From * 2.6f);
		// What it was made of before it was stirred: streaks of thick and thin.
		float Streaks = 0.0f;
		float Scale = 3.1f;
		float Strong = 0.55f;
		for (int Octave = 0; Octave < 4; ++Octave)
		{
			Streaks += Strong * Noise(X * Scale + 40.0f, Y * Scale + 40.0f, Seed * 131 + Octave);
			Scale *= 2.1f;
			Strong *= 0.55f;
		}
		Streaks = std::clamp((Streaks - 0.30f) * 1.9f, 0.0f, 1.0f);
		// Nothing of it at the picture's edge.
		const float Edge = std::sqrt(U * U + V * V);
		const float Fades = std::clamp((1.0f - Edge) / 0.45f, 0.0f, 1.0f);
		return std::clamp(Round * (0.30f + 1.05f * Streaks) * Fades * Fades * (3.0f - 2.0f * Fades), 0.0f, 1.0f);
	}

	/** The whole sheet, one byte a pixel: how thick. */
	inline std::vector<uint8_t> Sheet()
	{
		const int Side = Across * Pixels;
		std::vector<uint8_t> Out(static_cast<size_t>(Side) * static_cast<size_t>(Side));
		for (int Y = 0; Y < Side; ++Y)
		{
			for (int X = 0; X < Side; ++X)
			{
				const int Picture = (Y / Pixels) * Across + X / Pixels;
				const float U = (static_cast<float>(X % Pixels) + 0.5f) / static_cast<float>(Pixels) * 2.0f - 1.0f;
				const float V = (static_cast<float>(Y % Pixels) + 0.5f) / static_cast<float>(Pixels) * 2.0f - 1.0f;
				Out[static_cast<size_t>(Y) * static_cast<size_t>(Side) + static_cast<size_t>(X)] = static_cast<uint8_t>(Thick(U, V, Picture + 1) * 255.0f + 0.5f);
			}
		}
		return Out;
	}
}
