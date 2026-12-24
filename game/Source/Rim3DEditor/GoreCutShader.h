#pragma once

// The cut surface of a stump (M_GoreCut, BloodArtCommandlet.cpp; the mesh is GoreStump.cpp's): worked out per pixel, so it
// stays sharp however close the camera comes (sneed 2026-11-30: the old vertex colours and blocky bump read as low-res
// pixels). Inputs: P, the point on the cut in centimetres (UV0, the cut's own plane); T, the tissue (UV1: x the part, y
// how far out across the cut face, 0 the middle .. 1 the skin's edge); VC, the vertex colour (the bone's, the cloth's);
// SK, the body's skin colour (UV2 and UV3), for the skin's own cut edge; Out, which result: 0 the colour, 1 the roughness (in x),
// 2 the tangent-space normal, 3 the height in cm (the previews' bump);
// Px, a pixel's size there in cm; Seed, the pawn's own (0 where the mesh moves P itself).
//
// Parts (T.x): 0 the cut face through the limb (muscles standing at their own heights with pale sheaths and dark gaps between
// them, a ring of yellow fat in lobules, the dermis, the skin), -1 cloth soaked in blood (next to 0, so a face blending into
// cloth never passes through another part), 1 bone (dense, porous, pale), 2 marrow (spongy, dark red), 3 cartilage, a vessel's
// wall or the spinal cord, 4 fibres hanging out of the cut (y how pale: 0 a strip of muscle, 1 a tendon; they run along P.y),
// 5 a dark hole, 6 flesh in the vertex colour (a burst trunk's cut faces and scraps; the colour says which grain it gets).
// The muscles are the cells of GoreMuscle: GoreCutShapes.h and tools/makehuman/mh_stumps.py lift the mesh by the same cells,
// so the three must stay the same. Fresh blood lies in a wet film over all of it, deep in the gaps, with dark clots.
//
// Written in the part of HLSL that is also C++ (float2/float3 constructors, .x/.y/.z, no swizzles), so
// tools/gore_cut_preview.py renders the same code to a PNG without Unreal.

static const TCHAR* const GoreCutShaderCode = TEXT(R"HLSL(
struct GoreCutFns
{
	float Hash(float2 p)
	{
		float3 q = float3(frac(p.x * 0.1031), frac(p.y * 0.1031), frac(p.x * 0.1031));
		float d = q.x * (q.y + 33.33) + q.y * (q.z + 33.33) + q.z * (q.x + 33.33);
		q = float3(q.x + d, q.y + d, q.z + d);
		return frac((q.x + q.y) * q.z);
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

	// The muscles a limb is cut through (about 3 cm each): Cells of the warped plane.
	float3 Muscle(float2 P)
	{
		float2 w = float2(sin(P.y * 1.1 + 1.7 * sin(P.x * 0.6)), sin(P.x * 1.3 + 1.4 * sin(P.y * 0.7))) * 0.22;
		return Cells(P * 0.34 + w);
	}
	// Meat cut across the grain, a muscle's own way (Id): bundles of fibres drawn out slantwise, thin pale tissue round them.
	void Meat(float2 P, float Id, out float3 Col, out float H)
	{
		float a = Id * 6.2832;
		float2 q = float2(P.x * cos(a) + P.y * sin(a), P.y * cos(a) - P.x * sin(a));
		float2 warp = float2(Fbm(P * 0.9 + float2(Id * 9.0, 0.0)), Fbm(P * 0.9 + float2(5.2, Id * 7.0)));
		float3 bundle = Cells(float2(q.x * 2.3, q.y * 4.6) + warp * 1.1);
		float3 fibre = Cells(float2(q.x * 7.0, q.y * 15.0) + warp * 3.0);
		float tone = 0.42 + 0.9 * Fbm(P * 0.6 + float2(Id * 17.0, Id * 3.0)) + 0.5 * (Id - 0.5) + 0.3 * (bundle.z - 0.5) + 0.16 * (fibre.z - 0.5);
		Col = lerp(float3(0.075, 0.005, 0.006), float3(0.34, 0.033, 0.026), saturate(tone));
		float sheath = 1.0 - smoothstep(0.02, 0.13, bundle.y);
		Col = lerp(Col, float3(0.42, 0.15, 0.12), sheath * 0.32 * smoothstep(-0.3, 0.4, Noise(P * 1.7)));
		H = 0.045 * (1.0 - smoothstep(0.0, 0.7, bundle.x)) + 0.012 * (1.0 - smoothstep(0.0, 0.6, fibre.x)) - 0.02 * sheath;
	}
	// Fat: glistening lobules 3 to 6 mm across, deep yellow, blood in the creases.
	void Fat(float2 P, out float3 Col, out float H)
	{
		float2 w = float2(Fbm(P * 0.9), Fbm(P * 0.9 + float2(3.0, 3.0))) * 0.9;
		float3 lob = Cells(P * 2.6 + w + float2(9.1, 4.4));
		float3 fine = Cells(P * 5.5 + w * 2.0);
		Col = lerp(float3(0.36, 0.15, 0.055), float3(0.62, 0.38, 0.17), saturate(lob.z * 0.6 + 0.35 + 0.4 * Noise(P * 1.3)));
		float crease = 1.0 - smoothstep(0.0, 0.35, lob.y);
		Col = lerp(Col, float3(0.36, 0.07, 0.03), crease * crease * smoothstep(-0.4, 0.3, Noise(P * 1.9)) * 0.7);
		Col = lerp(Col, float3(0.42, 0.06, 0.03), smoothstep(-0.45, 0.35, Fbm(P * 0.8 + float2(11.0, 2.0))) * 0.8);
		H = 0.030 * (1.0 - smoothstep(0.0, 0.7, lob.x)) + 0.05 * Fbm(P * 0.8 + float2(1.0, 8.0)) + 0.010 * (1.0 - smoothstep(0.0, 0.6, fine.x)) - 0.012 * crease;
	}

	// What lies at P: colour (rgb), the height of the surface there in cm (for the bump) and the roughness.
	void Tissue(float2 M, float Seed, float Part, float F, float3 VC, float3 SK, out float3 Col, out float H, out float R)
	{
		// (Each pawn its own blood, fat and grain; only the muscles stay where the mesh has them.)
		float2 P = M + float2(Seed * 37.1, Seed * -21.7);
		float3 blood = float3(0.115, 0.004, 0.003);
		float3 clot = float3(0.020, 0.0012, 0.0010);
		float wob = 0.13 * Fbm(P * 0.33) + 0.05 * Noise(P * 1.1) + 0.022 * Noise(P * 4.5);
		float deep = 0.0;  // how deep in a gap: blood gathers there
		float dry = 0.0;   // what sheds the film of blood
		Col = VC;
		H = 0.0;
		R = 0.4;
		if (Part < -0.5)
		{
			// Cloth soaked in blood (a sleeve or trouser leg cut with the limb): a weave.
			float weave = 0.5 + 0.25 * (sin(P.x * 28.0) + sin(P.y * 28.0));
			Col = VC * (0.75 + 0.35 * weave);
			H = 0.012 * weave;
			R = 0.6;
			dry = 0.3;
		}
		else if (Part < 0.5)
		{
			float g = F + wob;
			if (g < 0.80)
			{
				float3 m = Muscle(M);
				Meat(P, m.z, Col, H);
				// Between the muscles: the pale sheath torn at the edges, a dark wet gap in the middle.
				float gap = 1.0 - smoothstep(0.02, 0.09, m.y);
				float skinOf = (1.0 - smoothstep(0.08, 0.17, m.y)) * (1.0 - gap) * smoothstep(-0.35, 0.25, Noise(P * 1.1 + float2(1.0, 7.0)));
				Col = lerp(Col, float3(0.52, 0.29, 0.25), skinOf * 0.6);
				Col = lerp(Col, float3(0.022, 0.0015, 0.0015), gap * 0.9);
				H += 0.03 * skinOf - 0.12 * gap + 0.10 * Fbm(P * 0.7);
				deep = gap;
				// The edge of the fat, where the last sheath lies.
				float edge = smoothstep(0.78, 0.80, g);
				Col = lerp(Col, float3(0.50, 0.24, 0.17), edge * 0.6);
				R = 0.34;
			}
			else if (g < 0.925)
			{
				Fat(P, Col, H);
				H += 0.05;
				R = 0.36;
				dry = 0.0;
			}
			else if (g < 0.965)
			{
				// The dermis: a thin tough band, pale pink, shredded.
				Col = lerp(float3(0.22, 0.035, 0.028), float3(0.56, 0.27, 0.21), saturate(0.45 + 0.5 * Noise(P * 5.0) + 0.6 * Noise(P * 0.9)));
				H = 0.06 + 0.02 * Noise(P * 7.0);
				R = 0.45;
				dry = 0.0;
			}
			else
			{
				// The skin's own cut edge, its colour from the body.
				Col = SK * (0.80 + 0.2 * Noise(P * 6.0));
				H = 0.07;
				R = 0.5;
				dry = 0.2;
			}
		}
		else if (Part < 1.5)
		{
			// Bone: dense, ivory, a fine grain and pores, blood dried into it, shreds of its red skin left.
			float3 pore = Cells(P * 9.0);
			float hole = 1.0 - smoothstep(0.03, 0.12, pore.x);
			Col = VC * (0.95 + 0.3 * Noise(float2(P.x * 9.0, P.y * 1.6))) * (1.0 - 0.3 * hole * smoothstep(0.0, 0.3, Noise(P * 1.6)));
			Col = lerp(Col, float3(0.26, 0.035, 0.022), smoothstep(-0.35, 0.25, Fbm(P * 1.1 + float2(4.0, 2.0))) * 0.8);
			H = 0.012 * Noise(float2(P.x * 9.0, P.y * 1.6)) - 0.02 * hole;
			R = 0.42;
			dry = 0.2;
		}
		else if (Part < 2.5)
		{
			// Marrow: a lattice of thin bone struts soaked in dark red and yellowish marrow.
			float2 w = float2(Fbm(P * 2.0), Fbm(P * 2.0 + float2(1.0, 1.0)));
			float3 sp = Cells(P * 7.0 + w);
			float strut = 1.0 - smoothstep(0.03, 0.16, sp.y);
			Col = lerp(float3(0.17, 0.012, 0.009) * (0.7 + 0.8 * sp.z), float3(0.45, 0.26, 0.15), strut * (0.35 + 0.4 * w.x));
			Col = lerp(Col, float3(0.42, 0.20, 0.06), smoothstep(0.1, 0.5, Fbm(P * 1.6 + float2(7.0, 5.0))) * 0.4);
			H = 0.05 * strut;
			R = 0.3;
			dry = 0.4;
		}
		else if (Part < 3.5)
		{
			// Cartilage, a vessel's wall, the cord: smooth, pale, glistening, stained.
			Col = VC * (0.85 + 0.25 * Noise(P * 3.0));
			Col = lerp(Col, float3(0.40, 0.06, 0.045), smoothstep(-0.05, 0.4, Fbm(P * 1.4 + float2(3.0, 9.0))) * 0.6);
			H = 0.02 * Noise(P * 3.0);
			R = 0.25;
			dry = 0.3;
		}
		else if (Part < 4.5)
		{
			// Torn fibres hanging out of the cut: strands along them.
			float strand = Noise(float2(P.x * 14.0, P.y * 0.7)) + 0.6 * Noise(float2(P.x * 31.0, P.y * 1.1 + 4.0));
			float3 meat = lerp(float3(0.08, 0.005, 0.005), float3(0.33, 0.035, 0.028), saturate(0.45 + 0.5 * strand));
			float3 tendon = lerp(float3(0.42, 0.20, 0.15), float3(0.74, 0.60, 0.50), saturate(0.5 + 0.5 * strand));
			Col = lerp(meat, tendon, saturate(F));
			H = 0.02 * strand;
			R = 0.3;
			dry = 0.2 * saturate(F);
		}
		else if (Part < 5.5)
		{
			Col = float3(0.020, 0.0015, 0.0012);
			H = -0.1;
			R = 0.2;
		}
		else
		{
			// Flesh in the vertex colour: yellow is fat, dark red muscle, pale bone, pink a smooth wet skin with fine vessels.
			float top = max(VC.x, 0.01);
			float yellow = smoothstep(0.55, 0.70, VC.y / top) * (1.0 - smoothstep(0.55, 0.68, VC.z / top));
			float pale = smoothstep(0.60, 0.68, VC.z / top);
			float meaty = 1.0 - smoothstep(0.16, 0.30, VC.y / top);
			float3 m = Muscle(M);
			float3 c1 = VC;
			float h1 = 0.0;
			Meat(P, m.z, c1, h1);
			float3 c2 = VC;
			float h2 = 0.0;
			Fat(P, c2, h2);
			float vein = 1.0 - smoothstep(0.0, 0.10, abs(Fbm(P * 0.55 + float2(2.0, 6.0))));
			float pit = 1.0 - smoothstep(0.03, 0.14, Cells(P * 6.0).x);
			// (The wet membrane of a gut: rings of muscle under it, fine branching vessels, a stipple finer than a millimetre.)
			float twig = (1.0 - smoothstep(0.0, 0.07, abs(Fbm(P * 1.9 + float2(5.0, 1.0))))) * smoothstep(-0.1, 0.25, Noise(P * 0.8 + float2(9.0, 3.0)));
			float ring = Noise(float2(P.x * 2.6, P.y * 17.0)) + 0.6 * Noise(float2(P.x * 6.0, P.y * 41.0));
			float stipple = 1.0 - smoothstep(0.02, 0.30, Cells(P * 13.0).x);
			float3 smoothSkin = lerp(VC * (0.8 + 0.4 * Noise(P * 1.1)) * (1.0 + 0.10 * ring - 0.10 * stipple), float3(0.24, 0.016, 0.014), max(vein * 0.45, twig * 0.38));
			Col = lerp(smoothSkin, lerp(VC, c1 * (0.5 + 2.0 * top), 0.85), meaty);
			Col = lerp(Col, lerp(VC, c2, 0.75), yellow);
			Col = lerp(Col, VC * (0.95 + 0.25 * Noise(P * 5.0)) * (1.0 - 0.5 * pit), pale);
			H = lerp(0.03 * Fbm(P * 1.5) - 0.008 * vein + 0.004 * twig + 0.0035 * ring + 0.003 * stipple, h1, meaty);
			H = lerp(H, h2, yellow);
			H = lerp(H, -0.03 * pit, pale);
			R = 0.34;
			dry = 0.12 * yellow + 0.4 * pale;
		}
		// Fresh blood: a thin wet film that lets the flesh show, thick and dark where it pools in the gaps and hollows, with
		// lumps of clot lying on it.
		float blot = Fbm(P * 0.30 + float2(2.7, 8.1)) + 0.3 * Noise(P * 1.4);
		float film = saturate(smoothstep(-0.38, 0.35, blot) - dry * 0.7);
		float pool = saturate(smoothstep(0.08, 0.40, blot) * (1.0 - dry) + deep * 0.6);
		float lump = smoothstep(0.22, 0.42, Fbm(P * 0.62 + float2(21.0, 3.0))) * (1.0 - dry);
		Col = lerp(Col, blood * (0.7 + 0.6 * Noise(P * 2.1 + float2(0.0, 5.0)) * 0.5), film * 0.50 + pool * 0.42);
		Col = lerp(Col, clot, lump * 0.8);
		H = H * (1.0 - 0.55 * pool) + 0.05 * lump * (1.0 + 0.4 * Noise(P * 3.0));
		R = lerp(R, 0.10, saturate(film * 0.7 + pool * 0.5));
		R = lerp(R, 0.16, lump);
	}
};
GoreCutFns g;
float3 col0 = float3(0.0, 0.0, 0.0);
float h0 = 0.0;
float r0 = 0.0;
g.Tissue(P, Seed, T.x, T.y, VC, SK, col0, h0, r0);
if (Out < 0.5)
{
	return col0;
}
// Further away than the grain can be drawn (Px, a pixel's size in cm) its bumps fade out and the gloss goes softer.
float fine = saturate(0.07 / max(Px, 0.001));
if (Out < 1.5)
{
	r0 = lerp(max(r0, 0.3), r0, fine);
	return float3(r0, r0, r0);
}
if (Out > 2.5)
{
	return float3(h0, h0, h0);
}
// The bump: the height's slope across the cut (cm), from two more samples.
float e = 0.02;
float3 col1 = col0;
float h1 = 0.0;
float h2 = 0.0;
float r1 = 0.0;
g.Tissue(P + float2(e, 0.0), Seed, T.x, T.y, VC, SK, col1, h1, r1);
g.Tissue(P + float2(0.0, e), Seed, T.x, T.y, VC, SK, col1, h2, r1);
return normalize(float3(-(h1 - h0) / e * fine, -(h2 - h0) / e * fine, 1.0));
)HLSL");
