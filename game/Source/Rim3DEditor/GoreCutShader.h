#pragma once

// The cut surface of a stump (M_GoreCut, BloodArtCommandlet.cpp; the mesh is GoreStump.cpp's): worked out per pixel, so it
// stays sharp however close the camera comes (sneed 2026-11-30: the old vertex colours and blocky bump read as low-res
// pixels). Inputs: P, the point on the cut in centimetres (UV0, the cut's own plane); T, the tissue (UV1: x the part, y
// how far out across the cut face, 0 the middle .. 1 the skin's edge); VC, the vertex colour (the bone's, the cloth's);
// SK, the body's skin colour (UV2 and UV3), for the skin's own cut edge; Out, which result: 0 the colour, 1 the roughness (in x), 2 the tangent-space normal.
//
// Parts (T.x): 0 the cut face through the limb (muscle in bundles with pale fascia between them, a ring of yellow fat in
// lobules, the dermis, the skin), -1 cloth soaked in blood (next to 0, so a face blending into cloth never passes through
// another part), 1 bone (dense, porous, pale), 2 marrow (spongy, dark red), 3 cartilage or the spinal cord, 5 a dark hole. Fresh blood lies in a wet film over all of it.
//
// Written in the part of HLSL that is also C++ (float2/float3 constructors, .x/.y/.z, no swizzles), so
// tools/gore_cut_preview.cpp renders the same code to a PNG without Unreal.

static const TCHAR* const GoreCutShaderCode = TEXT(R"HLSL(
struct GoreCutFns
{
	float Hash(float2 p)
	{
		float h = dot(p, float2(127.1, 311.7));
		return frac(sin(h) * 43758.5453);
	}
	float2 Hash2(float2 p)
	{
		return float2(Hash(p), Hash(float2(p.y + 19.19, p.x - 7.31)));
	}
	// Smooth gradient noise, about -1 .. 1, no cell edges.
	float Noise(float2 p)
	{
		float2 i = floor(p);
		float2 f = frac(p);
		float2 u = f * f * f * (f * (f * 6.0 - float2(15.0, 15.0)) + float2(10.0, 10.0));
		float2 g00 = Hash2(i) * 2.0 - float2(1.0, 1.0);
		float2 g10 = Hash2(i + float2(1.0, 0.0)) * 2.0 - float2(1.0, 1.0);
		float2 g01 = Hash2(i + float2(0.0, 1.0)) * 2.0 - float2(1.0, 1.0);
		float2 g11 = Hash2(i + float2(1.0, 1.0)) * 2.0 - float2(1.0, 1.0);
		float a = dot(g00, f);
		float b = dot(g10, f - float2(1.0, 0.0));
		float c = dot(g01, f - float2(0.0, 1.0));
		float d = dot(g11, f - float2(1.0, 1.0));
		return 1.4 * lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y);
	}
	float Fbm(float2 p)
	{
		float s = 0.0;
		float a = 0.5;
		for (int k = 0; k < 4; k++)
		{
			s += a * Noise(p);
			p = float2(p.x * 2.03 + 1.7, p.y * 2.03 - 3.1);
			a *= 0.5;
		}
		return s;
	}
	// Cells (bundles, lobules, pores): x the distance to the nearest cell's middle, y to its edge, z the cell's own random.
	float3 Cells(float2 p)
	{
		float2 i = floor(p);
		float2 f = frac(p);
		float best = 8.0;
		float second = 8.0;
		float id = 0.0;
		for (int y = -1; y <= 1; y++)
		{
			for (int x = -1; x <= 1; x++)
			{
				float2 o = float2((float)x, (float)y);
				float2 c = o + Hash2(i + o) * 0.85 + float2(0.075, 0.075) - f;
				float d = dot(c, c);
				if (d < best)
				{
					second = best;
					best = d;
					id = Hash(i + o + float2(3.3, 1.1));
				}
				else if (d < second)
				{
					second = d;
				}
			}
		}
		best = sqrt(best);
		second = sqrt(second);
		return float3(best, second - best, id);
	}

	// What lies at P: colour (rgb), and the height of the surface there (for the bump) and the roughness.
	void Tissue(float2 P, float Part, float F, float3 VC, float3 SK, out float3 Col, out float H, out float R)
	{
		float3 blood = float3(0.10, 0.005, 0.004);
		float3 bloodDark = float3(0.028, 0.002, 0.0015);
		float wob = 0.09 * Fbm(P * 0.38) + 0.035 * Noise(P * 2.3);
		Col = VC;
		H = 0.0;
		R = 0.4;
		if (Part < -0.5)
		{
			// Cloth soaked in blood (a sleeve or trouser leg cut with the limb): a weave.
			float weave = 0.5 + 0.25 * (sin(P.x * 28.0) + sin(P.y * 28.0));
			Col = VC * (0.75 + 0.35 * weave);
			H = 0.15 * weave;
			R = 0.6;
		}
		else if (Part < 0.5)
		{
			float g = F + wob;
			if (g < 0.72)
			{
				// Muscle cut across: the colour of raw meat, marbled darker and lighter, a fine grain of fibre bundles
				// (fascicles, about 2 mm) barely showing, the muscles parted by thin translucent sheets of fascia.
				float2 warp = float2(Fbm(P * 0.3), Fbm(P * 0.3 + float2(5.2, 1.3))) * 0.9;
				float3 small = Cells(P * 4.6 + warp * 2.0);
				float3 big = Cells(P * 0.36 + warp);
				float tone = 0.5 + 1.1 * Fbm(P * 0.55 + float2(big.z * 17.0, big.z * 3.0)) + 0.25 * (big.z - 0.5);
				float3 dark = float3(0.09, 0.006, 0.007);
				float3 light = float3(0.40, 0.040, 0.030);
				Col = lerp(dark, light, saturate(tone * 0.85 + small.z * 0.18));
				float septum = 1.0 - smoothstep(0.015, 0.06, small.y);
				float fascia = (1.0 - smoothstep(0.006, 0.03, big.y)) * smoothstep(-0.2, 0.3, Noise(P * 0.8 + float2(1.0, 7.0)));
				Col = lerp(Col, float3(0.40, 0.12, 0.10), septum * 0.12);
				Col = lerp(Col, float3(0.55, 0.36, 0.31), fascia * 0.55);
				H = 0.12 * (1.0 - smoothstep(0.0, 0.4, small.x)) - 0.06 * septum - 0.3 * fascia + 0.35 * Fbm(P * 0.7) + 0.15 * Noise(P * 2.6);
				R = 0.3;
			}
			else if (g < 0.885)
			{
				// Fat under the skin: lumpy yellow lobules, uneven, with fine red vessels and smears between them.
				float3 lob = Cells(P * 2.2 + float2(Fbm(P * 0.9), Fbm(P * 0.9 + float2(3.0, 3.0))) * 1.2 + float2(9.1, 4.4));
				float3 fat = lerp(float3(0.62, 0.40, 0.17), float3(0.82, 0.64, 0.36), saturate(lob.z * 0.6 + 0.4 + 0.3 * Noise(P * 1.3)));
				float vein = 1.0 - smoothstep(0.01, 0.05, lob.y);
				Col = lerp(fat, float3(0.45, 0.10, 0.05), vein * 0.3);
				H = 0.4 * (1.0 - smoothstep(0.0, 0.55, lob.x)) - 0.15 * vein + 0.2 + 0.1 * Noise(P * 3.0);
				R = 0.34;
			}
			else if (g < 0.955)
			{
				// The dermis: a thin band, pale and pinkish, under the skin.
				Col = lerp(float3(0.58, 0.32, 0.26), float3(0.76, 0.50, 0.42), 0.5 + 0.5 * Noise(P * 4.0));
				H = 0.25;
				R = 0.42;
			}
			else
			{
				// The skin's own cut edge, its colour from the body.
				Col = SK * (0.85 + 0.15 * Noise(P * 6.0));
				H = 0.3;
				R = 0.5;
			}
		}
		else if (Part < 1.5)
		{
			// Bone: dense cortical bone, ivory with a fine grain and pores, stained with blood in places.
			float3 pore = Cells(P * 11.0);
			Col = VC * (0.82 + 0.25 * Noise(P * 5.0)) * (1.0 - 0.25 * (1.0 - smoothstep(0.02, 0.08, pore.x)));
			Col = lerp(Col, float3(0.30, 0.05, 0.035), smoothstep(-0.1, 0.3, Fbm(P * 1.1 + float2(4.0, 2.0))) * 0.7);
			H = 0.15 * smoothstep(0.02, 0.08, pore.x) + 0.15 * Noise(P * 4.0);
			R = 0.5;
		}
		else if (Part < 2.5)
		{
			// Marrow: spongy bone soaked in dark red marrow, the struts hardly showing.
			float3 sp = Cells(P * 7.5 + float2(Fbm(P * 2.0), Fbm(P * 2.0 + float2(1.0, 1.0))));
			float strut = 1.0 - smoothstep(0.02, 0.09, sp.y);
			Col = lerp(float3(0.22, 0.025, 0.018) * (0.75 + 0.5 * sp.z), float3(0.55, 0.30, 0.20), strut * 0.45);
			H = 0.3 * strut + 0.1 * Noise(P * 3.0);
			R = lerp(0.15, 0.4, strut);
		}
		else if (Part < 3.5)
		{
			// Cartilage, the cord: smooth, pale, glistening.
			Col = VC * (0.92 + 0.12 * Noise(P * 3.0));
			H = 0.1 * Noise(P * 2.0);
			R = 0.22;
		}
		else
		{
			Col = float3(0.025, 0.004, 0.003);
			H = -0.5;
			R = 0.3;
		}
		// A wet film of fresh blood over the cut, pooled thick and dark in patches, thin and glossy elsewhere; less on the
		// bone end and the skin.
		float blot = Fbm(P * 0.28 + float2(2.7, 8.1)) + 0.3 * Noise(P * 1.4);
		float film = smoothstep(-0.15, 0.35, blot);
		if (Part > 0.5 && Part < 1.5)
		{
			film *= 0.5;
		}
		if (Part > -0.5 && Part < 0.5 && F + wob > 0.955)
		{
			film *= 0.6;
		}
		if (Part < -0.5)
		{
			film = max(film, 0.6);
		}
		float pool = smoothstep(0.2, 0.6, blot);
		Col = lerp(Col, lerp(blood, bloodDark, pool), film * (0.45 + 0.45 * pool));
		H += film * 0.2;
		R = lerp(R, 0.06, film * 0.85);
	}
};
GoreCutFns g;
float3 col0 = float3(0.0, 0.0, 0.0);
float h0 = 0.0;
float r0 = 0.0;
g.Tissue(P, T.x, T.y, VC, SK, col0, h0, r0);
if (Out < 0.5)
{
	return col0;
}
if (Out < 1.5)
{
	return float3(r0, r0, r0);
}
// The bump: the height's slope across the cut (cm), from two more samples.
float e = 0.025;
float3 col1 = col0;
float h1 = 0.0;
float h2 = 0.0;
float r1 = 0.0;
g.Tissue(P + float2(e, 0.0), T.x, T.y, VC, SK, col1, h1, r1);
g.Tissue(P + float2(0.0, e), T.x, T.y, VC, SK, col1, h2, r1);
float k = 0.045;
return normalize(float3(-(h1 - h0) / e * k, -(h2 - h0) / e * k, 1.0));
)HLSL");
