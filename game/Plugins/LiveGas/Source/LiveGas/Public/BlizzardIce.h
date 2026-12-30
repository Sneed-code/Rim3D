#pragma once

// The ice a blizzard throws down (docs/design/abilities.md "Blizzard"): splinters and small lumps that come slanting out of the wind, strike,
// skip, slide on with it and lie. Where each one is can be worked out from the time alone, so nothing is remembered from frame to frame, it
// costs a thousand short sums and one instanced mesh, and tools/blizzard shows the very same ice in the cloud. Metres and seconds from the
// middle of the storm on the ground, z up. The flakes that only streak by are BlizzardLook.ush's.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace BlizzardIce
{
	inline constexpr int Many = 1300;     // for a storm of five metres
	inline constexpr int Shapes = 6;      // how many different lumps it is drawn with
	inline constexpr float Fall = 0.42f;  // seconds one is seen before it strikes
	inline constexpr float Rest = 1.15f;  // and moves on after

	struct FBit
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;  // over the ground at the place (GX, GY)
		float GX = 0.0f, GY = 0.0f;          // where the ground under it is wanted
		float AX = 0.0f, AY = 0.0f, AZ = 1.0f, Turn = 0.0f;
		float Size = 0.0f;                   // half its length; 0: it isn't there
		float Slim = 0.5f;                   // half its width, share of that
		int Shape = 0;
	};

	inline float Dice(uint32_t A, uint32_t B, uint32_t C)
	{
		uint32_t H = A * 0x9E3779B1u ^ (B + 0x7F4A7C15u) * 0x85EBCA77u ^ (C + 0x165667B1u) * 0xC2B2AE3Du;
		H = (H ^ (H >> 15)) * 0x2C1B3C6Du;
		H = (H ^ (H >> 12)) * 0x297A2D39u;
		return float((H ^ (H >> 15)) & 0xFFFFFFu) / 16777216.0f;
	}

	/** Every second one falls once and lies until the thaw; the others come again and again, and break up where they land. */
	inline FBit At(int I, float Clock, float Radius, float Life, float Thaw, uint32_t Seed)
	{
		FBit B;
		const uint32_t Me = uint32_t(I);
		const bool bStays = (I & 1) == 0;
		uint32_t Round = 0;
		float Strikes;  // when it lands
		float Lies;     // seconds after that until it is gone
		if (bStays)
		{
			Strikes = 0.45f + (Life - 0.8f) * Dice(Me, 0, Seed);
			// It goes with the frost round it, the small ones first.
			Lies = Life + Thaw * (0.25f + 0.65f * Dice(Me, 1, Seed)) - Strikes;
		}
		else
		{
			const float Every = 1.3f + 0.9f * Dice(Me, 2, Seed);
			const float From = 0.35f + Every * Dice(Me, 3, Seed);
			const float K = std::floor((Clock - From + Fall) / Every);
			if (K < 0.0f)
			{
				return B;
			}
			Round = uint32_t(K) + 1u;
			Strikes = From + K * Every;
			Lies = std::min(Every - Fall, Rest) - 0.02f;
		}
		const float T = Clock - Strikes;
		if (T < -Fall || T > Lies || Strikes > Life - 0.3f)
		{
			return B;
		}
		const auto D = [&](uint32_t What) { return Dice(Me, 16u * Round + What, Seed + 77u); };
		const float R = Radius * 1.02f * std::sqrt(D(0));
		const float A = 6.2831853f * D(1);
		const float UX = std::cos(A), UY = std::sin(A);
		const float LX = UX * R, LY = UY * R;
		// Round with the wind, and a little outwards.
		const float S = R / Radius;
		const float Blows = 24.0f * (0.25f + 0.75f * std::clamp(S / 0.55f, 0.0f, 1.0f)) * (1.0f - std::clamp((S - 0.85f) / 0.4f, 0.0f, 1.0f));
		const float Out = 0.15f + 0.25f * D(2);
		const float WX = -UY + UX * Out, WY = UX + UY * Out;
		const float Big = D(3);
		B.Size = Big < 0.62f ? 0.005f + 0.007f * D(4) : Big < 0.94f ? 0.011f + 0.011f * D(4) : 0.022f + 0.018f * D(4);
		B.Slim = Big < 0.62f ? 0.30f + 0.35f * D(5) : 0.55f + 0.35f * D(5);
		B.Shape = std::min(int(D(6) * float(Shapes)), Shapes - 1);
		B.AX = D(7) - 0.5f;
		B.AY = D(8) - 0.5f;
		B.AZ = 0.35f * (D(9) - 0.5f);
		const float L = std::sqrt(B.AX * B.AX + B.AY * B.AY + B.AZ * B.AZ) + 0.0001f;
		B.AX /= L;
		B.AY /= L;
		B.AZ /= L;
		const float Down = 11.0f + 5.0f * D(10);
		const float In = Blows * (0.42f + 0.20f * D(11));
		const float Spin = (D(12) - 0.5f) * 60.0f;
		const float Lie = B.Size * B.Slim * 0.75f;
		B.GX = LX;
		B.GY = LY;
		if (T < 0.0f)
		{
			B.X = LX + WX * In * T;
			B.Y = LY + WY * In * T;
			B.Z = Lie - Down * T;
			B.Turn = Spin * T;
			return B;
		}
		// Two skips, each lower, then a slide.
		const float Up = Down * (0.10f + 0.12f * D(13));
		const float Air1 = 2.0f * Up / 9.81f, Air2 = 0.42f * Air1;
		const float V = In * (0.16f + 0.16f * D(14));
		const float Stop = 0.25f;
		float Far, High = 0.0f, Rolls;
		if (T < Air1)
		{
			Far = V * T;
			High = Up * T - 4.905f * T * T;
			Rolls = T;
		}
		else if (T < Air1 + Air2)
		{
			const float T2 = T - Air1;
			Far = V * (Air1 + 0.7f * T2);
			High = 0.42f * Up * T2 - 4.905f * T2 * T2;
			Rolls = T;
		}
		else
		{
			const float T3 = std::min(T - Air1 - Air2, Stop);
			Far = V * (Air1 + 0.7f * Air2 + 0.5f * (T3 - 0.5f * T3 * T3 / Stop));
			Rolls = Air1 + Air2 + 0.35f * (T3 - 0.5f * T3 * T3 / Stop);
		}
		B.X = LX + WX * Far;
		B.Y = LY + WY * Far;
		B.Z = Lie + std::max(High, 0.0f);
		B.GX = B.X;
		B.GY = B.Y;
		B.Turn = Spin * Rolls;
		// Melts away, the ones that come again quickly.
		const float Goes = bStays ? 2.2f : 0.30f;
		const float Left = std::clamp((Lies - T) / Goes, 0.0f, 1.0f);
		B.Size *= std::cbrt(Left);
		return B;
	}
}
