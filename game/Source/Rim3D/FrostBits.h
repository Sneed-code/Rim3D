#pragma once

// Splinters and lumps of ice that fly in an icy wind and off breaking ice (docs/design/abilities.md "Cone of cold"): each a small hard
// thing with a way and a spin of its own. They are thrown with the wind, come back off what they strike, break there if they strike it
// hard, skip over the ground, lie and melt. Plain C++, so tools/coldfx shows the same flight in the cloud. Metres, seconds, z up. All of
// them are one loop and one instanced mesh: a few hundred cost less than one person's skeleton.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace frostbits
{
	struct FBit
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
		float VX = 0.0f, VY = 0.0f, VZ = 0.0f;
		float AX = 0.0f, AY = 0.0f, AZ = 1.0f;  // it spins about this
		float Turn = 0.0f, Spin = 0.0f;         // radians, and a second
		float Size = 0.01f;                     // half as long as it is
		float Slim = 0.4f;                      // half as wide, share of its length
		float Age = 0.0f;
		float Lasts = 6.0f;                     // then it has melted
		uint32_t Shape = 0;                     // which of the shapes it is drawn with
		int Breaks = 1;                         // how often it can still break
		bool bLies = false;
	};

	struct FDice
	{
		uint32_t State = 1;
		float Next()
		{
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return static_cast<float>(State & 0xffffffu) / 16777216.0f;
		}
		float Between(float A, float B) { return A + (B - A) * Next(); }
	};

	inline constexpr size_t Most = 900;

	inline void SpinBy(FBit& B, FDice& Luck, float Fast)
	{
		B.AX = Luck.Between(-1.0f, 1.0f);
		B.AY = Luck.Between(-1.0f, 1.0f);
		B.AZ = Luck.Between(-1.0f, 1.0f);
		const float L = std::sqrt(B.AX * B.AX + B.AY * B.AY + B.AZ * B.AZ) + 0.0001f;
		B.AX /= L;
		B.AY /= L;
		B.AZ /= L;
		B.Spin = Luck.Between(-Fast, Fast);
	}

	/** Out of the mouth of the wind: `Mouth` how wide it is, `Way` one long, `Speed` of the air. Splinters, chips, and lumps from a fist to a head. */
	inline void Blow(std::vector<FBit>& Out, float X, float Y, float Z, float WX, float WY, float WZ, float Mouth, float Speed, int Count, FDice& Luck)
	{
		for (int I = 0; I < Count && Out.size() < Most; ++I)
		{
			FBit B;
			const float R = Mouth * std::sqrt(Luck.Next());
			const float T = Luck.Between(0.0f, 6.2831853f);
			// Two ways square to the wind.
			const float L = std::sqrt(WX * WX + WY * WY) + 0.0001f;
			const float SX = -WY / L, SY = WX / L;
			const float UX = -SY * WZ, UY = SX * WZ, UZ = L;
			const float C = R * std::cos(T), S = R * std::sin(T);
			const float On = Luck.Between(0.0f, 0.5f);
			B.X = X + SX * C + UX * S + WX * On;
			B.Y = Y + SY * C + UY * S + WY * On;
			B.Z = Z + UZ * S + WZ * On;
			const float Big = Luck.Next();
			const bool bLump = Big >= 0.82f;
			B.Size = Big < 0.55f ? Luck.Between(0.005f, 0.014f) : !bLump ? Luck.Between(0.015f, 0.034f) : Big < 0.96f ? Luck.Between(0.035f, 0.065f) : Luck.Between(0.07f, 0.12f);
			B.Slim = Big < 0.55f ? Luck.Between(0.22f, 0.5f) : Luck.Between(0.50f, 0.90f);
			B.Breaks = Big < 0.55f ? 0 : !bLump ? 1 : 2;
			// Small things are as fast as the air, lumps lag behind it.
			const float Fast = Speed * Luck.Between(0.62f, 1.02f) * (!bLump ? 1.0f : Big < 0.96f ? 0.62f : 0.45f);
			const float Wide = 0.05f + 0.10f * (R / std::max(Mouth, 0.01f));
			B.VX = (WX + SX * std::cos(T) * Wide + UX * std::sin(T) * Wide) * Fast;
			B.VY = (WY + SY * std::cos(T) * Wide + UY * std::sin(T) * Wide) * Fast;
			B.VZ = (WZ + UZ * std::sin(T) * Wide) * Fast;
			B.Turn = Luck.Between(0.0f, 6.28f);
			SpinBy(B, Luck, 40.0f);
			B.Shape = static_cast<uint32_t>(Luck.Next() * 1000.0f);
			B.Lasts = Luck.Between(3.5f, 9.0f) + (bLump ? 4.0f : 0.0f);
			Out.push_back(B);
		}
	}

	/** Off ice that breaks: every way out, most of all on the way the blow went. */
	inline void Burst(std::vector<FBit>& Out, float X, float Y, float Z, float WX, float WY, float WZ, float Fast, int Count, FDice& Luck)
	{
		for (int I = 0; I < Count && Out.size() < Most; ++I)
		{
			FBit B;
			const float Up = Luck.Between(-0.6f, 1.3f);
			const float T = Luck.Between(0.0f, 6.2831853f);
			const float Go = Fast * Luck.Between(0.25f, 1.0f);
			B.X = X + Luck.Between(-0.12f, 0.12f);
			B.Y = Y + Luck.Between(-0.12f, 0.12f);
			B.Z = Z + Luck.Between(-0.12f, 0.12f);
			B.VX = (std::cos(T) * std::cos(Up) * 0.7f + WX) * Go;
			B.VY = (std::sin(T) * std::cos(Up) * 0.7f + WY) * Go;
			B.VZ = (std::sin(Up) * 0.8f + WZ) * Go;
			B.Size = Luck.Next() < 0.7f ? Luck.Between(0.004f, 0.014f) : Luck.Between(0.014f, 0.034f);
			B.Slim = Luck.Between(0.3f, 0.9f);
			B.Breaks = 0;
			SpinBy(B, Luck, 30.0f);
			B.Shape = static_cast<uint32_t>(Luck.Next() * 1000.0f);
			B.Lasts = Luck.Between(3.0f, 8.0f);
			Out.push_back(B);
		}
	}

	/** 1 whole, 0 melted. */
	inline float Left(const FBit& B)
	{
		return std::clamp((B.Lasts - B.Age) / 1.6f, 0.0f, 1.0f);
	}

	/** Moves them on. Ground(x, y): how high it is there; Solid(x, y, z): something stands there. The melted are taken away. */
	template <typename TGround, typename TSolid>
	void Step(std::vector<FBit>& All, float Dt, const TGround& Ground, const TSolid& Solid, FDice& Luck)
	{
		std::vector<FBit> New;
		size_t Kept = 0;
		for (size_t I = 0; I < All.size(); ++I)
		{
			FBit B = All[I];
			B.Age += Dt;
			if (B.Age >= B.Lasts)
			{
				continue;
			}
			if (!B.bLies)
			{
				// What is small is stopped by the air within metres.
				const float Fast = std::sqrt(B.VX * B.VX + B.VY * B.VY + B.VZ * B.VZ);
				const float Slow = std::exp(-Dt * (0.35f + 0.0011f * Fast / std::max(B.Size, 0.004f)));
				B.VX *= Slow;
				B.VY *= Slow;
				B.VZ = B.VZ * Slow - 9.81f * Dt;
				B.Turn += B.Spin * Dt;
				float Struck = 0.0f;
				const int Bits = std::clamp(static_cast<int>(Fast * Dt / 0.08f) + 1, 1, 12);
				const float H = Dt / static_cast<float>(Bits);
				const bool bIn = Solid(B.X, B.Y, B.Z);
				for (int K = 0; K < Bits; ++K)
				{
					const float Rough = Luck.Between(0.6f, 1.0f);
					if (!bIn && Solid(B.X + B.VX * H, B.Y, B.Z))
					{
						Struck = std::max(Struck, std::fabs(B.VX));
						B.VY += Luck.Between(-0.35f, 0.35f) * std::fabs(B.VX);
						B.VZ += Luck.Between(-0.15f, 0.40f) * std::fabs(B.VX);
						B.VX *= -0.30f * Rough;
					}
					else { B.X += B.VX * H; }
					if (!bIn && Solid(B.X, B.Y + B.VY * H, B.Z))
					{
						Struck = std::max(Struck, std::fabs(B.VY));
						B.VX += Luck.Between(-0.35f, 0.35f) * std::fabs(B.VY);
						B.VZ += Luck.Between(-0.15f, 0.40f) * std::fabs(B.VY);
						B.VY *= -0.30f * Rough;
					}
					else { B.Y += B.VY * H; }
					if (!bIn && Solid(B.X, B.Y, B.Z + B.VZ * H))
					{
						Struck = std::max(Struck, std::fabs(B.VZ));
						B.VZ *= -0.30f * Rough;
						B.VX *= 0.7f;
						B.VY *= 0.7f;
					}
					else { B.Z += B.VZ * H; }
				}
				const float Floor = Ground(B.X, B.Y) + B.Size * B.Slim * 0.8f;
				if (B.Z < Floor)
				{
					Struck = std::max(Struck, -B.VZ);
					B.Z = Floor;
					B.VZ = std::fabs(B.VZ) * 0.33f;
					// Ice slides: it keeps most of its way.
					B.VX *= 0.82f;
					B.VY *= 0.82f;
					B.Spin *= 0.6f;
					if (B.VZ < 0.35f)
					{
						B.VZ = 0.0f;
						const float Skids = std::sqrt(B.VX * B.VX + B.VY * B.VY);
						if (B.AZ != 0.0f)
						{
							// It comes down on its long side, across the way it slides, and stays on it.
							B.AX = Skids > 0.01f ? B.VX / Skids : 1.0f;
							B.AY = Skids > 0.01f ? B.VY / Skids : 0.0f;
							B.AZ = 0.0f;
							B.Turn = 1.5708f + Luck.Between(-0.12f, 0.12f);
							B.Spin = 0.0f;
						}
						const float Keep = std::max(0.0f, Skids - 2.2f * Dt) / std::max(Skids, 0.001f);
						B.VX *= Keep;
						B.VY *= Keep;
						B.bLies = Skids < 0.12f;
					}
				}
				if (Struck > 7.0f)
				{
					SpinBy(B, Luck, std::min(60.0f, Struck * 3.0f));
					if (B.Breaks > 0 && All.size() + New.size() + 3 < Most)
					{
						--B.Breaks;
						for (int K = 0; K < 3; ++K)
						{
							FBit C = B;
							C.Breaks = std::max(0, B.Breaks - 1);
							C.Size = B.Size * Luck.Between(0.28f, 0.55f);
							C.VX += Luck.Between(-0.2f, 0.2f) * Struck;
							C.VY += Luck.Between(-0.2f, 0.2f) * Struck;
							C.VZ += Luck.Between(0.0f, 0.25f) * Struck;
							C.Shape = static_cast<uint32_t>(Luck.Next() * 1000.0f);
							SpinBy(C, Luck, 50.0f);
							New.push_back(C);
						}
						B.Size *= 0.6f;
					}
				}
			}
			All[Kept++] = B;
		}
		All.resize(Kept);
		All.insert(All.end(), New.begin(), New.end());
	}
}
