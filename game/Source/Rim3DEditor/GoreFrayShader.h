#pragma once

// Torn clothes (M_ClothFray, BloodArtCommandlet.cpp; the shapes are GoreClothTear.h's): loose threads, the torn cloth of a cuff,
// blood soaked into cloth, the raw thickness of leather and the broken edge of a plate, worked out per pixel like the flesh
// beside them (GoreCutShader.h), so they need no pictures. Inputs: P, a place in the cloth in cm (UV0); T (UV1), which part (x: 0
// fringe, 10 sheet, 20 soak, 30 raw edge, 40 one thread; plus 0 woven, 1 knit, 2 leather, 3 plate) and its share (y); VC the
// colour; Px a pixel's size in cm; Out: 0 the colour, 1 roughness, metal and the mask, 2 the tangent-space normal, 3 the height (cm).
//
// Written in the part of HLSL that is also C++, like GoreCutShader.h, so the previews run the same code.

static const TCHAR* const GoreFrayShaderCode = TEXT(R"HLSL(
struct GoreFrayFns
{
	float Hash(float2 p)
	{
		float3 q = float3(frac(p.x * 0.1031), frac(p.y * 0.1031), frac(p.x * 0.1031));
		float d = q.x * (q.y + 33.33) + q.y * (q.z + 33.33) + q.z * (q.x + 33.33);
		q = float3(q.x + d, q.y + d, q.z + d);
		return frac((q.x + q.y) * q.z);
	}
	float Noise(float2 p)
	{
		float2 i = floor(p);
		float2 f = frac(p);
		float2 u = f * f * (float2(3.0, 3.0) - f * 2.0);
		float a = Hash(i);
		float b = Hash(i + float2(1.0, 0.0));
		float c = Hash(i + float2(0.0, 1.0));
		float d = Hash(i + float2(1.0, 1.0));
		return lerp(lerp(a, b, u.x), lerp(c, d, u.x), u.y) * 2.0 - 1.0;
	}
	float Fbm(float2 p)
	{
		return 0.55 * Noise(p) + 0.28 * Noise(p * 2.07 + float2(3.1, 1.7)) + 0.17 * Noise(p * 4.3 + float2(7.7, 5.3));
	}
	// A yarn across x (0 its middle, 1 its side): rounded, twisted.
	float Yarn(float x, float along)
	{
		return sqrt(max(0.0, 1.0 - x * x)) * (0.82 + 0.18 * sin(along * 55.0 + x * 2.6));
	}
	// The cloth's own surface: height 0 to 1.
	float Weave(float2 P, float Kind)
	{
		if (Kind < 0.5)
		{
			// Plain weave, 12 threads to the cm, over and under.
			float2 q = P * 12.0 + float2(0.25 * Noise(P * 1.3), 0.25 * Noise(P * 1.3 + float2(4.0, 4.0)));
			float2 i = floor(q);
			float over = abs(frac((i.x + i.y) * 0.5) * 2.0 - 1.0);
			float2 f = (frac(q) - float2(0.5, 0.5)) * 2.0;
			return lerp(Yarn(f.x, P.y), Yarn(f.y, P.x), over);
		}
		if (Kind < 1.5)
		{
			// Rows of stitches: little Vs, 7 to the cm.
			float2 q = P * 7.0;
			float col = frac(q.x) - 0.5;
			float y = frac(q.y + abs(col) * 1.1) - 0.5;
			float leg = 1.0 - smoothstep(0.10, 0.27, abs(abs(col) - 0.25));
			return leg * (0.55 + 0.45 * (1.0 - smoothstep(0.1, 0.5, abs(y))));
		}
		if (Kind < 2.5)
		{
			// Grain: pebbles with creases between them.
			float n = abs(Noise(P * 5.0)) + 0.6 * abs(Noise(P * 11.0 + float2(2.0, 9.0)));
			return saturate(0.25 + n);
		}
		return 0.5 + 0.10 * Noise(float2(P.x * 26.0, P.y * 2.0)) + 0.12 * Noise(P * 1.5);
	}
	// Col, H the height (cm), S roughness, metal, mask.
	void Cloth(float2 P, float2 T, float3 VC, out float3 Col, out float H, out float3 S)
	{
		float part = floor((T.x + 0.5) / 10.0);
		float kind = floor(T.x + 0.5 - part * 10.0);
		float3 blood = float3(0.085, 0.004, 0.003);
		Col = VC;
		H = 0.0;
		S = float3(0.8, 0.0, 1.0);
		if (part < 0.5)
		{
			// Loose threads out from the edge (V), each its own length, bent, thinner to the end; some cross threads left near the cloth.
			float per = kind < 0.5 ? 11.0 : (kind < 1.5 ? 6.0 : 26.0);
			float mask = 0.0;
			float light = 0.0;
			float id = 0.0;
			for (int k = 0; k < 3; k++)
			{
				float layer = (float)k;
				float lane = P.x * per * (1.0 - 0.17 * layer) + layer * 7.37;
				float at = floor(lane);
				float own = Hash(float2(at, 3.0 + layer));
				float bend = (Noise(float2(at * 3.1, P.y * 2.1 + own * 9.0)) * 1.1 + (own - 0.5) * 1.3) * P.y;
				// (Bent into its neighbour's lane: looked up from there too.)
				float x = lane + bend * (1.0 + layer);
				float lane2 = floor(x);
				float own2 = Hash(float2(lane2, 5.0 + layer));
				float reach = T.y * (0.12 + 0.88 * own2 * own2 * (0.55 + 0.45 * Noise(float2(lane2 * 0.13, layer))));
				if (kind > 0.5 && kind < 1.5)
				{
					reach *= 0.75;
				}
				float tip = P.y / max(reach, 0.02);
				float wide = 0.62 * (1.0 - 0.45 * saturate(tip));
				float across = (frac(x) - 0.5) * 2.0 / max(wide, 0.05);
				float there = step(tip, 1.0) * step(abs(across), 1.0);
				float shade = Yarn(clamp(across, -1.0, 1.0), P.y);
				if (there > 0.5 && shade > light)
				{
					mask = 1.0;
					light = shade;
					id = own2;
				}
			}
			float loose = step(P.y, T.y * 0.16 * (0.6 + 0.8 * Noise(float2(P.x * 1.7, 1.0))));
			if (kind < 0.5 && loose > 0.5)
			{
				float across = (frac(P.y * 12.0 + 0.5 * Noise(float2(P.x * 3.0, 9.0))) - 0.5) * 2.0;
				float shade = Yarn(across, P.x) * step(abs(across), 0.8);
				if (shade > light)
				{
					mask = 1.0;
					light = shade;
				}
			}
			if (kind > 0.5 && kind < 1.5)
			{
				// A knit's own edge: open loops.
				float2 q = float2(frac(P.x * 3.4) - 0.5, P.y * 3.4 - 0.35);
				float ring = abs(sqrt(q.x * q.x + q.y * q.y) - 0.33);
				if (ring < 0.10 && Hash(float2(floor(P.x * 3.4), 8.0)) > 0.25)
				{
					mask = 1.0;
					light = max(light, 1.0 - ring * 6.0);
				}
			}
			Col = VC * (0.55 + 0.65 * light) * (0.75 + 0.5 * id);
			if (kind > 1.5)
			{
				Col = lerp(float3(0.36, 0.24, 0.15), VC, 0.45) * (0.5 + 0.7 * light);
			}
			Col = lerp(Col, blood * (0.7 + 0.8 * light), 0.75 * smoothstep(-0.1, 0.3, Fbm(float2(P.x * 0.8, 2.0))));
			H = 0.03 * light;
			S = float3(0.7, 0.0, mask);
		}
		else if (part < 1.5)
		{
			// The cloth of a torn cuff, soaked towards its edge.
			float w = Weave(P, kind);
			Col = VC * (0.62 + 0.55 * w) * (0.9 + 0.25 * Fbm(P * 0.6));
			H = (kind < 0.5 ? 0.018 : (kind < 1.5 ? 0.05 : 0.02)) * w;
			S.x = kind < 1.5 ? 0.88 : (kind < 2.5 ? 0.55 : 0.42);
			if (kind > 2.5)
			{
				// A plate: scratched, its paint flaked off towards the crack.
				float bare = smoothstep(0.98, 1.16, T.y + 0.35 * Fbm(P * 1.8) + 0.2 * Noise(P * 7.0));
				float scratch = smoothstep(0.62, 0.72, Noise(float2(P.x * 1.3 + P.y * 0.8, (P.y - P.x) * 14.0)));
				Col = lerp(Col, float3(0.42, 0.41, 0.39) * (0.8 + 0.4 * w), max(bare, scratch * 0.7));
				S.x = lerp(S.x, 0.34, bare);
				S.y = max(bare, scratch * 0.6);
				H = 0.01 * w - 0.012 * bare;
			}
			float wet = smoothstep(0.30, 0.52, T.y * 0.9 + 0.42 * Fbm(P * 1.1) + 0.16 * Noise(P * 5.0));
			if (kind > 2.5)
			{
				wet = wet * smoothstep(-0.22, -0.05, Fbm(P * 1.6 + float2(9.0, 2.0)));
			}
			// (Bright as the stain on the garment above it, darker towards the edge.)
			Col = lerp(Col, lerp(float3(0.17, 0.008, 0.007), blood, smoothstep(0.55, 1.0, T.y + 0.3 * Fbm(P * 1.7))) * (0.45 + 0.75 * w), wet * 0.95);
			S.x = lerp(S.x, kind < 1.5 ? 0.86 : 0.5, wet * 0.8);
			S.y = S.y * (1.0 - wet);
		}
		else if (part < 2.5)
		{
			// Blood in the cloth, its border a stain's: it creeps along the threads, with drops off it.
			float w = Weave(P, kind);
			float creep = 0.45 * Fbm(P * 0.7) + 0.35 * Noise(P * 2.6) + 0.35 * Noise(float2(P.x * 14.0, P.y * 1.5)) + 0.35 * Noise(float2(P.x * 1.5, P.y * 14.0));
			float in0 = T.y + creep * 0.8;
			// (Thread by thread at the border: the high ones stay dry longest.)
			float full = saturate((in0 - 0.1) * 0.55 + (0.5 - w) * 0.5);
			Col = lerp(lerp(VC, blood * 2.4, 0.72), blood, full) * (0.35 + 1.0 * w) * (0.9 + 0.3 * Fbm(P * 1.7));
			H = 0.018 * w;
			S = float3(lerp(0.88, 0.58, smoothstep(0.6, 2.6, in0 + 0.8 * Fbm(P * 1.1))), 0.0, step(0.12 + 0.55 * w, in0));
		}
		else if (part < 3.5)
		{
			if (kind < 2.5)
			{
				// Raw hide: pale, fibrous, layered along the tear.
				float fibre = Noise(float2(P.x * 9.0, P.y * 40.0)) + 0.6 * Noise(float2(P.x * 34.0, P.y * 16.0));
				Col = float3(0.50, 0.35, 0.23) * (0.78 + 0.3 * fibre);
				Col = lerp(Col, VC, smoothstep(0.80, 0.98, T.y) * 0.55);
				H = 0.035 * fibre;
				S.x = 0.93;
			}
			else
			{
				// A plate broken through: bright grainy metal with the crack's steps in it.
				float grain = Noise(P * 26.0) + 0.7 * Noise(float2(P.x * 5.0, P.y * 30.0));
				Col = float3(0.47, 0.46, 0.44) * (0.85 + 0.28 * grain);
				Col = lerp(Col, VC, smoothstep(0.85, 1.0, T.y) * 0.7);
				H = 0.02 * grain;
				S = float3(0.40 + 0.12 * grain, 0.9, 1.0);
			}
			float wet = smoothstep(0.02, 0.22, Fbm(float2(P.x * 0.9, P.y * 2.0 + 4.0)));
			Col = lerp(Col, blood, wet * 0.85);
			S.x = lerp(S.x, 0.3, wet);
			S.y = S.y * (1.0 - wet);
		}
		else
		{
			float ply = 0.5 + 0.5 * sin(P.x * 48.0 + P.y * 40.0);
			Col = VC * (0.7 + 0.5 * ply);
			H = 0.006 * ply;
			S.x = 0.8;
		}
	}
};
GoreFrayFns g;
float3 col0 = float3(0.0, 0.0, 0.0);
float3 s0 = float3(0.0, 0.0, 0.0);
float h0 = 0.0;
g.Cloth(P, T, VC, col0, h0, s0);
if (Out < 0.5)
{
	return col0;
}
if (Out < 1.5)
{
	return s0;
}
if (Out > 2.5)
{
	return float3(h0, h0, h0);
}
float fine = saturate(0.05 / max(Px, 0.001));
float e = 0.01;
float3 col1 = col0;
float3 s1 = s0;
float h1 = 0.0;
float h2 = 0.0;
g.Cloth(P + float2(e, 0.0), T, VC, col1, h1, s1);
g.Cloth(P + float2(0.0, e), T, VC, col1, h2, s1);
return normalize(float3(-(h1 - h0) / e * fine * 0.6, -(h2 - h0) / e * fine * 0.6, 1.0));
)HLSL");
