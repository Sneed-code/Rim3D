#pragma once

// The one tiling 3D noise the tropical clouds are carved from (M_TropicalSky, SkyArtCommandlet.cpp), as plain C++ so
// tools/sky_preview renders the same clouds without Unreal. R: billowing cloud shapes (Perlin noise swollen by cells),
// G, B, A: puffy cells at 4, 8 and 16 to a side (inverted Worley noise), for eating away the edges. 0 to 1.

#include <cmath>
#include <cstdint>
#include <vector>

namespace CloudNoise
{
	constexpr int Size = 96;

	inline uint32_t Hash(int X, int Y, int Z, uint32_t Salt)
	{
		uint32_t H = Salt * 0x9E3779B9u ^ static_cast<uint32_t>(X) * 0x8DA6B343u ^ static_cast<uint32_t>(Y) * 0xD8163841u ^ static_cast<uint32_t>(Z) * 0xCB1AB31Fu;
		H ^= H >> 15;
		H *= 0x2C1B3C6Du;
		H ^= H >> 12;
		H *= 0x297A2D39u;
		H ^= H >> 15;
		return H;
	}

	inline float Unit(uint32_t H) { return static_cast<float>(H & 0xFFFFFFu) / 16777216.0f; }
	inline int Wrap(int V, int N) { return ((V % N) + N) % N; }
	inline float Clamp01(float V) { return V < 0.0f ? 0.0f : (V > 1.0f ? 1.0f : V); }

	// Inverted distance to the nearest of one random point a cell: round puffs. U, V, W 0 to 1, tiling, N cells to a side.
	inline float Puffs(float U, float V, float W, int N, uint32_t Salt)
	{
		const float X = U * N;
		const float Y = V * N;
		const float Z = W * N;
		const int IX = static_cast<int>(std::floor(X));
		const int IY = static_cast<int>(std::floor(Y));
		const int IZ = static_cast<int>(std::floor(Z));
		float Best = 4.0f;
		for (int DZ = -1; DZ <= 1; ++DZ)
		{
			for (int DY = -1; DY <= 1; ++DY)
			{
				for (int DX = -1; DX <= 1; ++DX)
				{
					const int CX = Wrap(IX + DX, N);
					const int CY = Wrap(IY + DY, N);
					const int CZ = Wrap(IZ + DZ, N);
					const float PX = static_cast<float>(IX + DX) + Unit(Hash(CX, CY, CZ, Salt)) - X;
					const float PY = static_cast<float>(IY + DY) + Unit(Hash(CX, CY, CZ, Salt + 1u)) - Y;
					const float PZ = static_cast<float>(IZ + DZ) + Unit(Hash(CX, CY, CZ, Salt + 2u)) - Z;
					const float D = PX * PX + PY * PY + PZ * PZ;
					Best = D < Best ? D : Best;
				}
			}
		}
		return Clamp01(1.0f - std::sqrt(Best));
	}

	inline float Slope(uint32_t H, float X, float Y, float Z)
	{
		// The twelve edge directions of a cube (Perlin's own set).
		const uint32_t K = H % 12u;
		const float A = K < 8u ? X : Y;
		const float B = K < 4u ? Y : Z;
		return ((H & 256u) != 0u ? -A : A) + ((H & 512u) != 0u ? -B : B);
	}

	inline float Fade(float T) { return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f); }

	inline float Perlin(float U, float V, float W, int N, uint32_t Salt)
	{
		const float X = U * N;
		const float Y = V * N;
		const float Z = W * N;
		const int IX = static_cast<int>(std::floor(X));
		const int IY = static_cast<int>(std::floor(Y));
		const int IZ = static_cast<int>(std::floor(Z));
		const float FX = X - IX;
		const float FY = Y - IY;
		const float FZ = Z - IZ;
		float Sum = 0.0f;
		for (int C = 0; C < 8; ++C)
		{
			const int OX = C & 1;
			const int OY = (C >> 1) & 1;
			const int OZ = (C >> 2) & 1;
			const float Weight = (OX != 0 ? Fade(FX) : 1.0f - Fade(FX)) * (OY != 0 ? Fade(FY) : 1.0f - Fade(FY)) * (OZ != 0 ? Fade(FZ) : 1.0f - Fade(FZ));
			Sum += Weight * Slope(Hash(Wrap(IX + OX, N), Wrap(IY + OY, N), Wrap(IZ + OZ, N), Salt), FX - OX, FY - OY, FZ - OZ);
		}
		return Sum;
	}

	// One voxel's four channels, 0 to 255 each.
	inline void Voxel(int X, int Y, int Z, uint8_t Out[4])
	{
		const float U = (X + 0.5f) / Size;
		const float V = (Y + 0.5f) / Size;
		const float W = (Z + 0.5f) / Size;
		float Billow = 0.0f;
		float Weight = 0.5f;
		for (int Octave = 0; Octave < 4; ++Octave)
		{
			Billow += Weight * Perlin(U, V, W, 4 << Octave, 11u + static_cast<uint32_t>(Octave));
			Weight *= 0.5f;
		}
		const float P0 = Puffs(U, V, W, 4, 101u);
		const float P1 = Puffs(U, V, W, 8, 211u);
		const float P2 = Puffs(U, V, W, 16, 307u);
		const float P3 = Puffs(U, V, W, 32, 401u);
		const float Cells = P0 * 0.625f + P1 * 0.25f + P2 * 0.125f;
		// The gradient noise says where, the cells round it off into heaps.
		const float Shape = Clamp01(0.5f + Billow * 0.75f) * 0.55f + Cells * 0.75f - 0.12f;
		Out[0] = static_cast<uint8_t>(Clamp01(Shape) * 255.0f + 0.5f);
		Out[1] = static_cast<uint8_t>(Clamp01(P1) * 255.0f + 0.5f);
		Out[2] = static_cast<uint8_t>(Clamp01(P2) * 255.0f + 0.5f);
		Out[3] = static_cast<uint8_t>(Clamp01(P3) * 255.0f + 0.5f);
	}
}
