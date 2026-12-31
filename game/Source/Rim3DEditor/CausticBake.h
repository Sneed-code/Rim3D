#pragma once

// The light that ripples gather on the bed of clear water (docs/design/water.md "Caustics"), as a block of brightness that repeats in
// x, y and time. Not a drawn pattern: a small sea of real water waves is lit from above, and where its light comes down is counted, so
// it has the bright net, the cusps and the doubled lines of a real pool. Plain C++: UWaterArtCommandlet makes the game's texture of it,
// tools/water/caustics.cpp the previews.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace CausticBake
{
	inline constexpr int Cells = 128;         // each way
	inline constexpr int Frames = 128;        // of the loop: enough that a line moves less than its own width from one to the next, or they would fade over instead of moving
	inline constexpr int Depths = 3;          // each its own channel
	inline constexpr double TileM = 1.7;      // metres it repeats over
	inline constexpr double LoopSeconds = 6.4;
	inline constexpr double Pace = 0.26;      // of real waves of that length: a calm pool, not a hectic one
	inline constexpr double DepthM[Depths] = {0.25, 0.8, 2.0};  // water over the bed
	inline constexpr float Most = 5.0f;       // times the even light that a byte of 255 is
	inline constexpr int Photons = 384;       // rows of light

	struct Wave
	{
		int Kx = 0;
		int Ky = 0;
		int Turns = 0;  // in the loop
		double Slope = 0.0;
		double Phase = 0.0;
	};

	inline std::vector<Wave> Waves()
	{
		std::vector<Wave> Out;
		uint32_t Seed = 0x3A17u;
		const auto Unit = [&Seed]()
		{
			Seed = Seed * 1664525u + 1013904223u;
			return static_cast<double>(Seed >> 8) / 16777216.0;
		};
		constexpr double Pi = 3.14159265358979;
		for (int Kx = -7; Kx <= 7; ++Kx)
		{
			for (int Ky = -7; Ky <= 7; ++Ky)
			{
				const double K = std::sqrt(static_cast<double>(Kx * Kx + Ky * Ky));
				const double Pick = Unit();
				const double Phase = Unit() * 2.0 * Pi;
				const double Vary = 0.6 + 0.8 * Unit();
				if (K < 1.5 || K > 7.2 || Pick > 0.42)
				{
					continue;
				}
				Wave W;
				W.Kx = Kx;
				W.Ky = Ky;
				// Water's own pace for that length (gravity and the skin's pull), to the nearest whole turn of the loop.
				const double PerM = 2.0 * Pi * K / TileM;
				const double Omega = std::sqrt(9.81 * PerM + 7.3e-5 * PerM * PerM * PerM);
				W.Turns = static_cast<int>(std::lround(Pace * Omega * LoopSeconds / (2.0 * Pi)));
				W.Slope = Vary * std::exp(-0.5 * (K - 3.0) * (K - 3.0) / 5.0);
				W.Phase = Phase;
				Out.push_back(W);
			}
		}
		double Sum = 0.0;
		for (const Wave& W : Out)
		{
			Sum += 0.5 * W.Slope * W.Slope;
		}
		for (Wave& W : Out)
		{
			W.Slope *= 0.13 / std::sqrt(Sum);  // how steep the ripples are, root mean square
		}
		return Out;
	}

	/** Cells x Cells x Frames x Depths brightnesses, 1 on average: [((Frame * Cells + Y) * Cells + X) * Depths + Depth]. */
	inline std::vector<float> Light()
	{
		constexpr double Pi = 3.14159265358979;
		const std::vector<Wave> Sea = Waves();
		std::vector<float> Out(static_cast<size_t>(Cells) * Cells * Frames * Depths, 0.0f);
		std::vector<double> SlopeX(static_cast<size_t>(Photons) * Photons);
		std::vector<double> SlopeY(static_cast<size_t>(Photons) * Photons);
		const double Even = static_cast<double>(Cells) * Cells / (static_cast<double>(Photons) * Photons);
		for (int Frame = 0; Frame < Frames; ++Frame)
		{
			std::fill(SlopeX.begin(), SlopeX.end(), 0.0);
			std::fill(SlopeY.begin(), SlopeY.end(), 0.0);
			for (const Wave& W : Sea)
			{
				const double K = std::sqrt(static_cast<double>(W.Kx * W.Kx + W.Ky * W.Ky));
				const double Ax = W.Slope * W.Kx / K;
				const double Ay = W.Slope * W.Ky / K;
				const double Dx = 2.0 * Pi * W.Kx / Photons;
				const double Cd = std::cos(Dx);
				const double Sd = std::sin(Dx);
				for (int Y = 0; Y < Photons; ++Y)
				{
					const double At = 2.0 * Pi * (static_cast<double>(W.Ky * Y) / Photons - static_cast<double>(W.Turns * Frame) / Frames) + W.Phase;
					double C = std::cos(At);
					double S = std::sin(At);
					const size_t Row = static_cast<size_t>(Y) * Photons;
					for (int X = 0; X < Photons; ++X)
					{
						SlopeX[Row + static_cast<size_t>(X)] += Ax * C;
						SlopeY[Row + static_cast<size_t>(X)] += Ay * C;
						const double Next = C * Cd - S * Sd;
						S = S * Cd + C * Sd;
						C = Next;
					}
				}
			}
			for (int D = 0; D < Depths; ++D)
			{
				// Light that comes down on a slope is bent by a quarter of it (1 - 1 / 1.33).
				const double Bend = 0.248 * DepthM[D] / TileM * Cells;
				float* Bed = &Out[static_cast<size_t>(Frame) * Cells * Cells * Depths];
				for (int Y = 0; Y < Photons; ++Y)
				{
					for (int X = 0; X < Photons; ++X)
					{
						const size_t At = static_cast<size_t>(Y) * Photons + static_cast<size_t>(X);
						const double Px = (X + 0.5) * Cells / Photons - Bend * SlopeX[At] - 0.5;
						const double Py = (Y + 0.5) * Cells / Photons - Bend * SlopeY[At] - 0.5;
						const int Ix = static_cast<int>(std::floor(Px));
						const int Iy = static_cast<int>(std::floor(Py));
						const double Fx = Px - Ix;
						const double Fy = Py - Iy;
						for (int J = 0; J < 2; ++J)
						{
							for (int I = 0; I < 2; ++I)
							{
								const int Cx = ((Ix + I) % Cells + Cells) % Cells;
								const int Cy = ((Iy + J) % Cells + Cells) % Cells;
								Bed[(static_cast<size_t>(Cy) * Cells + static_cast<size_t>(Cx)) * Depths + static_cast<size_t>(D)] +=
									static_cast<float>(Even * (I ? Fx : 1.0 - Fx) * (J ? Fy : 1.0 - Fy));
							}
						}
					}
				}
			}
		}
		return Out;
	}

	inline uint8_t Byte(float Light)
	{
		return static_cast<uint8_t>(std::lround(std::clamp(Light / Most, 0.0f, 1.0f) * 255.0f));
	}
}
