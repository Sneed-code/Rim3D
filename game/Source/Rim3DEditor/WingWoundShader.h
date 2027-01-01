#pragma once

#include "CoreMinimal.h"

/**
 * What a blow does to a wing, for every winged race (docs/design/flight.md, "A hurt wing"): a struct for the wings' material nodes
 * (HarpyArtCommandlet.cpp), as HLSL has no functions in functions. `Hurt` is 0 for a whole wing to 1 for a broken one, `Seed` the
 * pawn's own number, so no two wings tear alike. Nothing is painted or saved: the tears close again as the sim heals the wing.
 */
inline const TCHAR* const WingWoundCode = TEXT(R"HLSL(
struct FWingWound
{
	float R(float2 p)
	{
		float3 q = frac(float3(p.x, p.y, p.x) * float3(0.1031, 0.1030, 0.0973));
		q += dot(q, float3(q.y, q.z, q.x) + 33.33);
		return frac((q.x + q.y) * q.z);
	}
	float N(float2 p)
	{
		float2 i = floor(p);
		float2 f = p - i;
		f = f * f * (3.0 - 2.0 * f);
		return lerp(lerp(R(i), R(i + float2(1.0, 0.0)), f.x), lerp(R(i + float2(0.0, 1.0)), R(i + float2(1.0, 1.0)), f.x), f.y);
	}
	// The skin between the fingers: how far a place on the spread wing (cm on its sheet, the wrist at 80, 7) is from the nearest tear,
	// below 0 in one. Skin splits along the fingers, so holes are pulled long that way and rips run from the wrist outward.
	float Tear(float2 P, float Hurt, float Seed)
	{
		float best = 99.0;
		if (Hurt < 0.02) return best;
		float2 bent = P + (float2(N(P * 0.31 + Seed), N(P * 0.31 + Seed + 41.0)) - 0.5) * 3.2 + (float2(N(P * 1.7), N(P * 1.7 + 17.0)) - 0.5) * 0.9;
		for (int i = 0; i < 9; ++i)
		{
			float grown = saturate(Hurt * 9.0 * 0.92 - i * 0.92 + 0.35);
			if (grown <= 0.0) break;
			float2 k = float2(i * 7.31 + Seed * 3.7, Seed * 1.9 + 5.0);
			// Never two in one place: each takes its own share of the way round.
			float bear = 0.18 + 2.15 * frac(i * 0.382 + 0.11 * R(k) + Seed * 0.37);
			float2 way = float2(cos(bear), sin(bear));
			// Now and then one is ripped right out through the skin's free edge.
			bool through = i % 4 == 1;
			float end = lerp(108.0, 70.0, saturate((bear - 0.5) / 1.5));
			float2 d = bent - (float2(80.0, 7.0) + way * (through ? end : lerp(26.0, end - 14.0, R(k + 1.3))));
			float along = dot(d, way);
			float across = dot(d, float2(-way.y, way.x));
			float field = 0.0;
			if (!through && R(k + 2.6) < 0.45)
			{
				// Shot through: a round hole with short splits.
				float turn = atan2(across, along);
				float size = lerp(1.0, 2.1, R(k + 3.9)) * (0.55 + 0.45 * grown);
				field = length(float2(along * 0.72, across)) - size * (1.0 + 0.55 * pow(abs(cos(turn * 2.5 + Seed)), 9.0) + 0.9 * pow(abs(cos(turn)), 24.0));
			}
			else
			{
				// Ripped: a long split, open in the middle.
				float far = lerp(through ? 20.0 : 7.0, 27.0, R(k + 3.9)) * (0.35 + 0.65 * grown);
				float open = lerp(1.0, 2.7, R(k + 5.2)) * (0.4 + 0.6 * grown);
				float t = saturate(abs(along) / far);
				field = max(abs(across) - open * pow(1.0 - t * t, 0.8), abs(along) - far);
			}
			best = min(best, field);
		}
		return best;
	}
	// The skin's colour round a tear: its raw wet edge, then blood soaked in and dried, thinning out. x raw, y blood.
	float2 Round(float2 P, float D)
	{
		float rim = 0.42 + 0.4 * N(P * 1.3 + 3.0);
		float stain = 0.8 + 9.0 * N(P * 0.19 + 9.0) * N(P * 0.45 + 2.0) + 1.8 * (N(P * 1.1 + 5.0) - 0.5) + 0.8 * (N(P * 4.7) - 0.5);
		return float2(1.0 - smoothstep(rim * 0.6, rim, D), 1.0 - smoothstep(stain * 0.35, max(stain, 0.5), D));
	}
	// Feathers shot away: how far (cm) a place on the spread wing (cm out from its root, cm back) is from the nearest gap, below 0 in
	// one. A gap runs from where the blow went in back through the edge, as what lies beyond a broken quill falls; each feather
	// (`Own` its number) breaks at its own length, so the gap has no line.
	float Gap(float2 P, float Own, float Hurt, float Seed)
	{
		float best = 99.0;
		if (Hurt < 0.02) return best;
		float lot = R(float2(floor(Own * 255.0 + 0.5) * 1.93 + 4.0, Seed * 5.3 + 7.0));
		for (int i = 0; i < 6; ++i)
		{
			float grown = saturate(Hurt * 6.0 * 0.9 - i * 0.9 + 0.3);
			if (grown <= 0.0) break;
			float2 k = float2(i * 5.17 + Seed * 2.9, Seed * 2.3 + 11.0);
			float2 at = float2(lerp(24.0, 150.0, frac(i * 0.382 + 0.2 * R(k) + Seed * 0.29)), lerp(16.0, 44.0, R(k + 1.3)));
			// The quills fan out from the hand past the wrist, and stand straight back before it.
			float turn = saturate((at.x - 70.0) / 90.0) * 0.95;
			float2 way = float2(sin(turn), cos(turn));
			float2 d = P - at;
			float along = dot(d, way);
			float across = abs(dot(d, float2(way.y, -way.x)));
			float wide = lerp(3.5, 8.5, R(k + 2.6)) * (0.45 + 0.55 * grown) * (0.75 + 0.25 * saturate(along / 30.0));
			best = min(best, max(across - wide + (lot - 0.5) * 7.0, (lot - 0.2) * 26.0 - along));
		}
		return best;
	}
	// One feather: x how far out it is broken off (2 whole, 0 gone), y how bloody at its root. `Own` its own number, V 0 root to 1 end.
	float2 Feather(float Own, float Hurt, float Seed)
	{
		float lot = R(float2(floor(Own * 255.0 + 0.5) * 1.37 + 2.0, Seed * 7.1 + 3.0));
		float also = R(float2(floor(Own * 255.0 + 0.5) * 2.71 + 9.0, Seed * 3.3 + 1.0));
		float whole = lot < Hurt * 0.10 ? 0.0 : (lot < Hurt * 0.25 ? 0.32 + 0.5 * also : 2.0);
		return float2(whole, whole < 1.5 ? 1.0 : saturate((Hurt * 0.35 - also) * 4.0));
	}
} Wound;
)HLSL");
