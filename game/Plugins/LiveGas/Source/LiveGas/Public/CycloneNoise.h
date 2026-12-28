#pragma once
// The one block of noise a twister and a cyclone are drawn from (CycloneLook.ush): 64 cells a side, repeating, two bytes a cell.
// x: soft lumps in four sizes; y: billows, round on top and creased between. Made once at the start, the same in the game
// (CycloneSubsystem) and in the clouds' previews (tools/cyclone).
#include <cmath>
#include <cstdint>
#include <vector>

namespace CycloneNoise
{
	constexpr int Cells = 64;

	inline float Hash(int X, int Y, int Z, int K)
	{
		uint32_t H = uint32_t(X) * 0x9E3779B1u ^ uint32_t(Y) * 0x85EBCA77u ^ uint32_t(Z) * 0xC2B2AE3Du ^ uint32_t(K) * 0x27D4EB2Fu;
		H = (H ^ (H >> 15)) * 0x2C1B3C6Du;
		H = (H ^ (H >> 12)) * 0x297A2D39u;
		return float((H ^ (H >> 15)) & 0xFFFFu) / 65535.0f;
	}

	inline float Lump(float X, float Y, float Z, int Period, int K)
	{
		const int Ix = int(std::floor(X)), Iy = int(std::floor(Y)), Iz = int(std::floor(Z));
		const auto Ease = [](float T) { return T * T * T * (T * (T * 6.0f - 15.0f) + 10.0f); };
		const float Tx = Ease(X - float(Ix)), Ty = Ease(Y - float(Iy)), Tz = Ease(Z - float(Iz));
		float Sum = 0.0f;
		for (int C = 0; C < 8; ++C)
		{
			const int Dx = C & 1, Dy = C >> 1 & 1, Dz = C >> 2;
			Sum += (Dx ? Tx : 1.0f - Tx) * (Dy ? Ty : 1.0f - Ty) * (Dz ? Tz : 1.0f - Tz) * Hash((Ix + Dx) % Period, (Iy + Dy) % Period, (Iz + Dz) % Period, K);
		}
		return Sum;
	}

	// One minus the distance to the nearest of one point in each cell.
	inline float Billow(float X, float Y, float Z, int Period, int K)
	{
		const int Ix = int(std::floor(X)), Iy = int(std::floor(Y)), Iz = int(std::floor(Z));
		float Best = 9.0f;
		for (int Dz = -1; Dz <= 1; ++Dz)
		{
			for (int Dy = -1; Dy <= 1; ++Dy)
			{
				for (int Dx = -1; Dx <= 1; ++Dx)
				{
					const int Cx = (Ix + Dx + Period) % Period, Cy = (Iy + Dy + Period) % Period, Cz = (Iz + Dz + Period) % Period;
					const float Ax = float(Ix + Dx) + Hash(Cx, Cy, Cz, K) - X, Ay = float(Iy + Dy) + Hash(Cx, Cy, Cz, K + 1) - Y, Az = float(Iz + Dz) + Hash(Cx, Cy, Cz, K + 2) - Z;
					const float D = Ax * Ax + Ay * Ay + Az * Az;
					Best = D < Best ? D : Best;
				}
			}
		}
		const float R = 1.0f - std::sqrt(Best);
		return R < 0.0f ? 0.0f : R;
	}

	inline std::vector<uint8_t> Make()
	{
		std::vector<uint8_t> Out(size_t(Cells) * Cells * Cells * 2);
		size_t At = 0;
		for (int Z = 0; Z < Cells; ++Z)
		{
			for (int Y = 0; Y < Cells; ++Y)
			{
				for (int X = 0; X < Cells; ++X)
				{
					const float U = float(X) / Cells, V = float(Y) / Cells, W = float(Z) / Cells;
					float Soft = 0.0f, Round = 0.0f, Part = 0.5f;
					for (int O = 0; O < 4; ++O, Part *= 0.5f)
					{
						const int P = 4 << O;
						Soft += Part * Lump(U * float(P), V * float(P), W * float(P), P, 11 * O);
						if (O < 3)
						{
							Round += Part * Billow(U * float(P), V * float(P), W * float(P), P, 101 + 7 * O);
						}
					}
					const auto Byte = [](float F) { return uint8_t(F <= 0.0f ? 0.0f : F >= 1.0f ? 255.0f : F * 255.0f + 0.5f); };
					Out[At++] = Byte((Soft / 0.9375f - 0.5f) * 1.7f + 0.5f);
					Out[At++] = Byte(Round / 0.875f * 1.25f);
				}
			}
		}
		return Out;
	}
}
