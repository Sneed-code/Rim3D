#pragma once

// The simulated gas of the spells' fires (tools/spellfx/gas.cpp works it out in the cloud) made ready to draw: plain C++, used by
// SpellArtCommandlet for the game's textures and by tools/spellfx/gas_look.cpp for the previews, so both show the same thing.
//
// A file: magic "GAS1", cells across, deep and tall, frames; then each frame's own box (half its width, its foot and its top, in
// metres), its time in seconds; then the cells, zlib-packed: heat of every cell of every frame, then soot, a byte each, as the root.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace spellgas
{
	struct Head
	{
		char Magic[4];
		int32_t X, Y, Z, Frames;
	};
	struct Box
	{
		float Half, Low, High, Time;
	};

	/** How much a metre of soot of that density takes out of the light going through it (SpellFxShader.h, Gas, has the same for fire). */
	constexpr float Thick = 5.5f;

	/**
	 * One frame's cells as four bytes: heat and soot as they come, how much of the sky each still sees through the smoke, and how
	 * strongly the flames around light it. Working the last two out while drawing would cost more than all the rest.
	 */
	inline void Light(const Head& Size, const Box& Where, const uint8_t* Heat, const uint8_t* Soot, std::vector<uint8_t>& Out)
	{
		const int X = Size.X, Y = Size.Y, Z = Size.Z;
		const size_t N = static_cast<size_t>(X) * static_cast<size_t>(Y) * static_cast<size_t>(Z);
		const size_t SY = static_cast<size_t>(X), SZ = SY * static_cast<size_t>(Y);
		const float Wide = 2.0f * Where.Half / static_cast<float>(X), Tall = (Where.High - Where.Low) / static_cast<float>(Z);
		std::vector<float> Dense(N), Sky(N, 0.0f), Glow(N), Next(N);
		for (size_t I = 0; I < N; ++I)
		{
			const float T = static_cast<float>(Heat[I]) / 255.0f, S = static_cast<float>(Soot[I]) / 255.0f;
			Dense[I] = S * S * 2.0f * Thick;
			const float Hot = T * T * 1.6f;
			Glow[I] = std::pow(Hot, 3.0f) * std::min(1.0f, S * S * 6.0f);
		}
		// The sky, seen five ways: straight up and slanting. Layer by layer from the top, each cell from what is above it.
		const int Ways[5][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1}};
		for (int W = 0; W < 5; ++W)
		{
			const float Step = W == 0 ? Tall : std::sqrt(Tall * Tall + Wide * Wide);
			std::fill(Next.begin(), Next.end(), 1.0f);
			for (int K = Z - 2; K >= 0; --K)
			{
				for (int J = 0; J < Y; ++J)
				{
					for (int I = 0; I < X; ++I)
					{
						const int A = I + Ways[W][0], B = J + Ways[W][1];
						if (A < 0 || B < 0 || A >= X || B >= Y)
						{
							continue;
						}
						const size_t Above = static_cast<size_t>(K + 1) * SZ + static_cast<size_t>(B) * SY + static_cast<size_t>(A);
						Next[static_cast<size_t>(K) * SZ + static_cast<size_t>(J) * SY + static_cast<size_t>(I)] = Next[Above] * std::exp(-Dense[Above] * Step * 0.7f);
					}
				}
			}
			for (size_t I = 0; I < N; ++I)
			{
				Sky[I] += Next[I] * (W == 0 ? 0.36f : 0.16f);
			}
		}
		// The flames' light, spread out about half a metre of the way: three boxes one after the other are nearly a bell.
		const auto Blur = [&](size_t Stride, int Count, const auto& Start, int Lines, int Reach)
		{
			std::vector<float> Line(static_cast<size_t>(Count));
			for (int L = 0; L < Lines; ++L)
			{
				float* At = Glow.data() + Start(L);
				for (int I = 0; I < Count; ++I)
				{
					Line[static_cast<size_t>(I)] = At[static_cast<size_t>(I) * Stride];
				}
				float Sum = 0.0f;
				for (int I = 0; I < std::min(Reach, Count); ++I)
				{
					Sum += Line[static_cast<size_t>(I)];
				}
				for (int I = 0; I < Count; ++I)
				{
					if (I + Reach < Count) { Sum += Line[static_cast<size_t>(I + Reach)]; }
					if (I - Reach - 1 >= 0) { Sum -= Line[static_cast<size_t>(I - Reach - 1)]; }
					At[static_cast<size_t>(I) * Stride] = std::max(0.0f, Sum) / static_cast<float>(2 * Reach + 1);
				}
			}
		};
		const int RX = std::clamp(static_cast<int>(0.05f * static_cast<float>(X)), 1, 8), RZ = std::clamp(static_cast<int>(0.05f * static_cast<float>(Z)), 1, 8);
		for (int Time = 0; Time < 3; ++Time)
		{
			Blur(1, X, [&](int L) { return static_cast<size_t>(L) * SY; }, Y * Z, RX);
			Blur(SY, Y, [&](int L) { return static_cast<size_t>(L / X) * SZ + static_cast<size_t>(L % X); }, X * Z, RX);
			Blur(SZ, Z, [&](int L) { return static_cast<size_t>(L); }, X * Y, RZ);
		}
		Out.resize(N * 4);
		for (size_t I = 0; I < N; ++I)
		{
			Out[I * 4] = Heat[I];
			Out[I * 4 + 1] = Soot[I];
			Out[I * 4 + 2] = static_cast<uint8_t>(std::lround(255.0f * std::clamp(Sky[I], 0.0f, 1.0f)));
			Out[I * 4 + 3] = static_cast<uint8_t>(std::lround(255.0f * std::sqrt(std::clamp(Glow[I] * 0.8f, 0.0f, 1.0f))));
		}
	}
}
