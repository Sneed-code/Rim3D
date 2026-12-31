#pragma once

// The organs and guts of a burst trunk (M_Organ, BloodArtCommandlet.cpp; the shapes are GoreOrganShapes.h's), worked out per pixel
// like the torn flesh (GoreCutShader.h), so they are as sharp beside it (sneed 2026-12-24: "its kinda low res"; the old bump was no
// finer than 4 mm, the skin's texture holds about 25 points a centimetre). Inputs: R, where the point lies on the organ as it was made,
// in cm (UV1 and UV2.x; on a gut round its own tube, so nothing swims while it slithers); K, what it is (UV2.y: 0 a smooth capsule,
// 1 gut, 2 liver, 3 lung, 4 fat, 5 bone); VC the colour, D how dry (its alpha); RX and RY, R one pixel to the side and one down; Px, a
// pixel's size in cm; Out: 0 the colour, 1 roughness, the wet coat and its roughness, 2 the height (cm) here, to the side and down.
//
// Written in the part of HLSL that is also C++, like GoreCutShader.h, so the previews run the same code.

static const TCHAR* const GoreOrganShaderCode = TEXT(R"HLSL(
struct GoreOrganFns
{
	float Hash(float3 p)
	{
		float3 q = float3(frac(p.x * 0.1031), frac(p.y * 0.1030), frac(p.z * 0.0973));
		float d = q.x * (q.y + 33.33) + q.y * (q.z + 33.33) + q.z * (q.x + 33.33);
		q = float3(q.x + d, q.y + d, q.z + d);
		return frac((q.x + q.y) * q.z);
	}
	float Noise(float3 p)
	{
		float3 i = floor(p);
		float3 f = frac(p);
		float3 u = f * f * (float3(3.0, 3.0, 3.0) - f * 2.0);
		float a = lerp(lerp(Hash(i), Hash(i + float3(1.0, 0.0, 0.0)), u.x), lerp(Hash(i + float3(0.0, 1.0, 0.0)), Hash(i + float3(1.0, 1.0, 0.0)), u.x), u.y);
		float b = lerp(lerp(Hash(i + float3(0.0, 0.0, 1.0)), Hash(i + float3(1.0, 0.0, 1.0)), u.x), lerp(Hash(i + float3(0.0, 1.0, 1.0)), Hash(i + float3(1.0, 1.0, 1.0)), u.x), u.y);
		return lerp(a, b, u.z) * 2.0 - 1.0;
	}
	float Fbm(float3 p)
	{
		return 0.6 * Noise(p) + 0.4 * Noise(p * 2.13 + float3(3.1, 1.7, 5.3));
	}
	// Nearest point of one a cell and how much further the second is: x, y.
	float2 Cells(float3 p)
	{
		float3 i = floor(p);
		float3 f = frac(p);
		float first = 9.0;
		float second = 9.0;
		for (int x = -1; x <= 1; x++)
		{
			for (int y = -1; y <= 1; y++)
			{
				for (int z = -1; z <= 1; z++)
				{
					float3 c = float3((float)x, (float)y, (float)z);
					float h = Hash(i + c);
					float3 o = float3(0.15 + 0.7 * h, 0.15 + 0.7 * frac(h * 17.31), 0.15 + 0.7 * frac(h * 91.7));
					float3 r = c + o - f;
					float d = dot(r, r);
					if (d < first)
					{
						second = first;
						first = d;
					}
					else if (d < second)
					{
						second = d;
					}
				}
			}
		}
		return float2(sqrt(first), sqrt(second) - sqrt(first));
	}
	// Fine: how much of the finest grain a pixel can still show.
	void Organ(float3 R, float K, float3 VC, float Fine, out float3 Col, out float H, out float Rough)
	{
		float2 fineCell = Cells(R * 13.0);
		float stipple = 1.0 - smoothstep(0.05, 0.6, fineCell.x);
		float grain = Noise(R * 34.0);
		float tone = Fbm(R * 0.55);
		// Vessels under the capsule: trunks and twigs, only in places.
		float wide = 1.0 - smoothstep(0.0, 0.055, abs(Fbm(R * 0.42 + float3(4.0, 0.0, 2.0))));
		float twig = (1.0 - smoothstep(0.0, 0.075, abs(Fbm(R * 1.5 + float3(1.0, 7.0, 2.0))))) * smoothstep(-0.15, 0.25, Noise(R * 0.6 + float3(8.0, 1.0, 1.0)));
		float3 vessel = float3(0.17, 0.012, 0.016);
		Rough = 0.42;
		Col = VC * (1.0 + 0.22 * tone + 0.08 * grain * Fine);
		H = 0.05 * tone;
		if (K < 0.5)
		{
			Col = lerp(Col, vessel, max(0.45 * wide, 0.35 * twig)) * (1.0 - 0.10 * stipple * Fine);
			H += 0.012 * wide + 0.006 * twig + (0.004 * stipple + 0.002 * grain) * Fine;
		}
		else if (K < 1.5)
		{
			// Gut: the rings of muscle round it, a few lengthwise folds, twigs of vessel.
			float ring = Noise(float3(R.x * 1.2, R.y * 1.2, R.z * 16.0)) + 0.6 * Noise(float3(R.x * 3.0, R.y * 3.0, R.z * 43.0)) * Fine;
			float fold = Noise(float3(R.x * 3.1, R.y * 3.1, R.z * 0.6));
			Col = lerp(Col * (1.0 + 0.10 * ring), vessel, max(0.40 * wide, 0.42 * twig)) * (1.0 - 0.08 * stipple * Fine);
			H += 0.010 * ring + 0.016 * fold + 0.010 * wide + 0.005 * twig + 0.003 * stipple * Fine;
		}
		else if (K < 2.5)
		{
			// Liver: lobules of a millimetre or two under a tight capsule.
			float2 c = Cells(R * 6.0);
			float edge = 1.0 - smoothstep(0.02, 0.16, c.y);
			Col = lerp(Col * (0.88 + 0.30 * saturate(1.0 - c.x)), float3(0.26, 0.09, 0.055), 0.30 * edge * Fine);
			Col = lerp(Col, vessel, 0.25 * wide);
			H += (0.007 * (1.0 - c.x) - 0.004 * edge + 0.0025 * grain) * Fine;
			Rough = 0.38;
		}
		else if (K < 3.5)
		{
			// Lung: a mosaic of lobules with soot-dark seams, and the sponge of air cells.
			float2 c = Cells(R * 0.95 + float3(0.12, 0.12, 0.12) * Noise(R * 2.0));
			float seam = 1.0 - smoothstep(0.0, 0.09, c.y);
			float2 a = Cells(R * 9.0);
			float air = smoothstep(0.15, 0.65, a.x);
			Col = lerp(Col * (0.84 + 0.26 * air), float3(0.10, 0.045, 0.045), 0.55 * seam);
			Col = lerp(Col, vessel, 0.30 * twig);
			H += 0.030 * smoothstep(0.0, 0.35, c.y) + 0.011 * air + 0.003 * stipple * Fine;
			Rough = 0.52;
		}
		else if (K < 4.5)
		{
			// Fat: grapes of it, small ones in big ones, with threads of vessel between.
			float2 c = Cells(R * 1.9);
			float2 d = Cells(R * 6.3);
			float gap = 1.0 - smoothstep(0.0, 0.14, c.y);
			Col = lerp(Col * (0.90 + 0.22 * (1.0 - d.x)), float3(0.30, 0.055, 0.030), 0.5 * gap);
			H += 0.050 * (1.0 - c.x) + 0.015 * (1.0 - d.x) + 0.003 * stipple * Fine;
			Rough = 0.36;
		}
		else
		{
			// Bone, gristle and what clings to it: pores, streaks, shreds of red.
			float pore = 1.0 - smoothstep(0.10, 0.34, Cells(R * 11.0).x);
			float streak = Noise(float3(R.x * 4.0, R.y * 4.0, R.z * 22.0));
			float shred = smoothstep(0.05, 0.32, Fbm(R * 1.2 + float3(2.0, 2.0, 9.0)) + 0.18 * Noise(R * 9.0));
			Col = lerp(Col * (1.0 + 0.09 * streak - 0.45 * pore * Fine), float3(0.24, 0.018, 0.013) * (1.0 + 0.3 * streak), 0.7 * shred);
			H += (0.006 * streak - 0.018 * pore) * Fine + 0.022 * shred * (1.0 + 0.4 * Noise(R * 14.0));
			Rough = 0.55;
		}
		// Blood on it: a thin film, thick in places, running into drops.
		float blot = Fbm(R * 0.5 + float3(6.0, 2.0, 4.0)) + 0.25 * Noise(R * 2.4) + 0.10 * Noise(R * 8.0);
		float film = smoothstep(0.05, 0.42, blot);
		Col = lerp(Col, float3(0.10, 0.005, 0.004), 0.72 * film);
		H = H * (1.0 - 0.5 * film) + 0.012 * film;
		Rough = lerp(Rough, 0.22, film);
	}
};
GoreOrganFns g;
float fine = saturate(0.05 / max(Px, 0.001));
float3 col0 = float3(0.0, 0.0, 0.0);
float h0 = 0.0;
float r0 = 0.0;
g.Organ(R, K, VC, fine, col0, h0, r0);
if (Out < 0.5)
{
	return col0;
}
if (Out < 1.5)
{
	// Wet: a glass-smooth coat, broken up a little by the grain under it; softer when too far to see that.
	float wet = 1.0 - D;
	return float3(lerp(r0, 0.7, D), lerp(0.15, 1.0, wet), lerp(0.45, lerp(0.16, 0.07 + 0.10 * r0, fine), wet));
}
float3 col1 = col0;
float h1 = 0.0;
float h2 = 0.0;
g.Organ(RX, K, VC, fine, col1, h1, r0);
g.Organ(RY, K, VC, fine, col1, h2, r0);
return float3(h0, h1, h2);
)HLSL");
