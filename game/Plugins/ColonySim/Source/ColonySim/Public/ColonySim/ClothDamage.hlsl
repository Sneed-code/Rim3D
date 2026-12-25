// What bullets, blades, fire and years leave in clothes (docs/design/cloth.md "Holes and fraying"), read by the garments' surface node
// (ClothText.h damageCode) and, as C++, by Tools/cloth and Tests/ClothTests.cpp: so it keeps to what both languages read, with no
// swizzles and no HLSL-only types. The marks come from the picture T_ClothMarks: one row a garment, two points a mark
// (ColonySim/ClothMarks.h markTexels): where it is on the unworn garment in metres and its size, then a direction and 16 * kind + a
// number of its own from 0 to 1. Nothing is ever cut through: a hole shows what lies in its shade, so no bare body needs to be there.
//
// Round it: DamageMark(row, n) -> float4, the n-th point of a row.

struct FClothDamage
{
	float3 Colour;
	float Rough;   // added to the roughness
};

float DmgFrac(float x) { return x - floor(x); }
float DmgClamp(float x) { return min(max(x, 0.0f), 1.0f); }
float DmgEase(float lo, float hi, float x)
{
	float t = DmgClamp((x - lo) / (hi - lo));
	return t * t * (3.0f - 2.0f * t);
}
float DmgHash(float x, float y, float z)
{
	float h = DmgFrac(sin(x * 12.9898f + y * 78.233f + z * 37.719f) * 43758.547f);
	return h;
}
float DmgNoise(float x, float y, float z)
{
	float i = floor(x);
	float j = floor(y);
	float k = floor(z);
	float u = x - i;
	float v = y - j;
	float w = z - k;
	u = u * u * (3.0f - 2.0f * u);
	v = v * v * (3.0f - 2.0f * v);
	w = w * w * (3.0f - 2.0f * w);
	float a = lerp(lerp(DmgHash(i, j, k), DmgHash(i + 1.0f, j, k), u), lerp(DmgHash(i, j + 1.0f, k), DmgHash(i + 1.0f, j + 1.0f, k), u), v);
	float b = lerp(lerp(DmgHash(i, j, k + 1.0f), DmgHash(i + 1.0f, j, k + 1.0f), u), lerp(DmgHash(i, j + 1.0f, k + 1.0f), DmgHash(i + 1.0f, j + 1.0f, k + 1.0f), u), v);
	return lerp(a, b, w);
}
// Threads across `x` (in threads): how much of one is here, 0 the gap between two; each its own strength.
float DmgThread(float x, float own, float share)
{
	float i = floor(x);
	float off = x - i - 0.5f;
	off = off < 0.0f ? -off : off;
	float strong = DmgHash(i, own, 3.7f);
	return strong < share ? 1.0f - DmgEase(0.18f, 0.42f, off) : 0.0f;
}

// `p` the point of the unworn garment, metres; `kind` 0 woven, 1 knit, 2 leather, 3 plate; `pixel` how many metres a pixel covers there.
FClothDamage ClothDamageAt(int row, float3 p, float3 colour, float kind, float pixel)
{
	FClothDamage mark;
	mark.Colour = colour;
	mark.Rough = 0.0f;
	bool bKnit = kind > 0.5f && kind < 1.5f;
	bool bHide = kind > 1.5f && kind < 2.5f;
	bool bPlate = kind > 2.5f;
	float bright = colour.x * 0.3f + colour.y * 0.6f + colour.z * 0.1f;
	// The inside of its threads: paler than the dyed face of a dark cloth, a little greyer than a light one.
	float3 fresh = lerp(colour, DamageRow(bright, bright, bright), 0.35f) * 1.25f + DamageRow(0.045f, 0.042f, 0.038f);
	if (bHide)
	{
		fresh = lerp(colour, DamageRow(0.42f, 0.30f, 0.19f), 0.7f);
	}
	if (bPlate)
	{
		fresh = DamageRow(0.42f, 0.42f, 0.41f);
	}
	float3 inside = DamageRow(0.020f, 0.011f, 0.009f);
	float3 black = DamageRow(0.010f, 0.009f, 0.008f);
	// Fine things melt into their mean when they get smaller than the picture's own points.
	float fine = 1.0f - DmgEase(0.0006f, 0.0030f, pixel);
	for (int n = 0; n < CLOTH_MARKS; ++n)
	{
		float4 a = DamageMark(row, n * 2);
		if (a.w <= 0.0f)
		{
			continue;
		}
		float4 b = DamageMark(row, n * 2 + 1);
		float dx = p.x - a.x;
		float dy = p.y - a.y;
		float dz = p.z - a.z;
		float what = floor(b.w / 16.0f);
		float own = b.w - what * 16.0f;
		float along = dx * b.x + dy * b.y + dz * b.z;
		float far = sqrt(dx * dx + dy * dy + dz * dz);
		if (what < 4.5f && far > a.w * 3.2f + 0.02f)
		{
			continue;
		}
		float side = sqrt(max(far * far - along * along, 0.0f));
		float seed = own * 91.7f;
		float rag = DmgNoise(p.x * 420.0f + seed, p.y * 420.0f, p.z * 420.0f) - 0.5f;
		float wide = DmgNoise(p.x * 95.0f + seed, p.y * 95.0f, p.z * 95.0f) - 0.5f;
		if (what < 0.5f)
		{
			// A bullet's hole: small, dark, its cut threads turned in and out round it. b: straight out of the cloth.
			float ux = b.y;
			float uy = -b.x;
			float size = sqrt(ux * ux + uy * uy);
			ux = size > 0.01f ? ux / size : 1.0f;
			uy = size > 0.01f ? uy / size : 0.0f;
			float turn = atan2(dz, dx * ux + dy * uy);
			float r = side / a.w + rag * 0.55f + wide * 0.45f;
			float hole = 1.0f - DmgEase(0.82f, 1.05f, r);
			float ring = DmgEase(0.80f, 1.02f, r) * (1.0f - DmgEase(1.15f, bHide ? 1.6f : 2.1f, r));
			float reach = 0.55f + 0.45f * DmgHash(floor(turn * 7.0f), seed, 1.0f);
			float thread = bPlate || bHide ? 0.0f : DmgThread(turn * 7.0f, seed, 0.75f) * DmgEase(1.0f - reach, 1.12f - reach, r) * hole;
			float soot = (1.0f - DmgEase(1.0f, 2.6f, side / a.w + wide)) * 0.35f;
			mark.Colour = lerp(mark.Colour, mark.Colour * 0.45f, soot);
			mark.Colour = lerp(mark.Colour, fresh, ring * (bPlate ? 0.85f : 0.55f) * (0.55f + 0.45f * lerp(1.0f, DmgThread(turn * 11.0f, seed + 2.0f, 0.8f), fine)));
			mark.Colour = lerp(mark.Colour, inside, hole);
			mark.Colour = lerp(mark.Colour, fresh * 0.8f, thread * 0.85f * fine);
			mark.Rough = mark.Rough + (bPlate ? -0.25f : 0.05f) * ring;
			// A knit runs: a ladder of loose loops down from the hole.
			float down = -dz;
			if (bKnit && down > 0.0f && down < a.w * 5.0f)
			{
				float run = (1.0f - DmgEase(0.25f, 0.55f, (dx * ux + dy * uy) * (dx * ux + dy * uy) / (a.w * a.w))) * (1.0f - DmgEase(1.5f, 5.0f, down / a.w));
				float rung = DmgThread(dz * 420.0f, seed, 0.95f);
				mark.Colour = lerp(mark.Colour, lerp(inside, fresh, 0.25f + 0.75f * lerp(0.5f, rung, fine)), run * 0.75f * (1.0f - hole));
			}
		}
		else if (what < 1.5f || (what > 2.5f && what < 3.5f))
		{
			// A blade's cut, or a rip: along b, `a.w` half its length. Threads still span it here and there; a rip gapes and staggers.
			bool bRip = what > 2.5f;
			float t = along / a.w;
			float gape = (1.0f - t * t) * (bRip ? 0.0135f : 0.0068f) * (0.75f + 0.8f * DmgHash(seed, 4.0f, 2.0f)) * (bPlate ? 0.45f : 1.0f);
			float stagger = (DmgNoise(along * (bRip ? 90.0f : 34.0f), seed, 0.5f) - 0.5f) * (bRip ? 0.020f : 0.005f);
			// Which side of the line: by a direction across it that stays the same for the whole cut.
			float cx = b.y * 0.36f - b.z * 0.80f;
			float cy = b.z * 0.48f - b.x * 0.36f;
			float cz = b.x * 0.80f - b.y * 0.48f;
			float sideOf = dx * cx + dy * cy + dz * cz < 0.0f ? -1.0f : 1.0f;
			float across = side * sideOf + stagger + rag * (bRip ? 0.006f : 0.0022f);
			across = across < 0.0f ? -across : across;
			if (t > -1.0f && t < 1.0f && gape > 0.0f)
			{
				float q = across / gape;
				float open = 1.0f - DmgEase(0.8f, 1.05f, q);
				float lip = DmgEase(0.75f, 1.05f, q) * (1.0f - DmgEase(1.3f, bRip ? 2.3f : 1.9f, q));
				float bridge = 0.0f;
				if (!bPlate && !bHide)
				{
					float slant = along * 900.0f + across * sideOf * 260.0f;
					bridge = DmgThread(slant * 0.5f, seed, bRip ? 0.30f : 0.22f);
					float fringe = DmgThread(slant, seed + 1.0f, 0.85f) * DmgEase(0.30f + 0.5f * DmgHash(floor(slant), seed, 8.0f), 0.95f, q);
					bridge = max(bridge, fringe);
				}
				mark.Colour = lerp(mark.Colour, fresh, lip * (bPlate ? 0.9f : 0.6f) * (0.6f + 0.4f * lerp(1.0f, DmgThread(along * 1300.0f, seed + 2.0f, 0.8f), fine)));
				mark.Colour = lerp(mark.Colour, inside, open);
				mark.Colour = lerp(mark.Colour, fresh * 0.85f, bridge * open * fine);
				mark.Rough = mark.Rough + (bPlate ? -0.3f : 0.05f) * lip;
			}
		}
		else if (what < 2.5f)
		{
			// Burnt through: a ragged hole, a crust of char, brown scorch fading out.
			float r = side / a.w + rag * 0.30f + wide * 0.75f;
			float scorch = 1.0f - DmgEase(0.9f, 2.1f, r);
			float charred = 1.0f - DmgEase(0.72f, 1.12f, r);
			float hole = bPlate ? 0.0f : 1.0f - DmgEase(0.50f, 0.58f, r);
			float ash = DmgEase(0.52f, 0.66f, r) * (1.0f - DmgEase(0.66f, 0.95f, r)) * DmgEase(-0.05f, 0.35f, DmgNoise(p.x * 210.0f, p.y * 210.0f, p.z * 210.0f + seed) - 0.45f);
			mark.Colour = lerp(mark.Colour, lerp(mark.Colour * 0.35f, DamageRow(0.055f, 0.030f, 0.014f), 0.6f), scorch * 0.9f);
			mark.Colour = lerp(mark.Colour, black, charred * 0.95f);
			mark.Colour = lerp(mark.Colour, DamageRow(0.085f, 0.078f, 0.072f), ash * (0.35f + 0.65f * DmgClamp(rag * 2.0f + 0.5f)));
			mark.Colour = lerp(mark.Colour, inside, hole);
			mark.Rough = mark.Rough + 0.12f * charred;
		}
		else if (what < 4.5f)
		{
			// Worn thin: the dye rubbed off, the pile gone, at last only the threads one way with gaps between. `own` how far.
			float r = far / a.w + wide * 0.9f;
			float thin = (1.0f - DmgEase(0.25f, 1.0f, r)) * own;
			float weft = DmgThread(p.z * 520.0f + rag * 1.2f, seed, 0.92f);
			float gap = DmgEase(0.55f, 0.95f, thin + rag * 0.35f) * (bHide || bPlate ? 0.0f : 1.0f);
			mark.Colour = lerp(mark.Colour, fresh, thin * (bHide ? 0.55f : 0.65f));
			mark.Colour = lerp(mark.Colour, lerp(inside, fresh, lerp(0.45f, weft, fine)), gap * 0.9f);
			mark.Rough = mark.Rough + (bHide ? 0.15f : 0.05f) * thin;
		}
		else if (far < a.w)
		{
			// A frayed hem: b points up from it, `own` how far. Its last centimetres come apart into threads.
			float up = along + 0.012f * wide;
			float deep = 0.010f + 0.030f * own * (0.4f + 1.2f * DmgNoise(p.x * 26.0f + seed, p.y * 26.0f, 1.0f));
			float frayed = own * (1.0f - DmgEase(0.35f * deep, deep, up));
			// (Not what hangs on below it: a shirt's hem over the trousers sewn to it.)
			frayed = frayed * DmgEase(-0.022f, -0.010f, up);
			if (frayed > 0.0f && !bPlate)
			{
				// Round the hem, whichever way the limb points.
				float ex = b.z;
				float ez = -b.x;
				float el = sqrt(ex * ex + ez * ez);
				ex = el > 0.01f ? ex / el : 1.0f;
				ez = el > 0.01f ? ez / el : 0.0f;
				float fx = b.y * ez;
				float fy = b.z * ex - b.x * ez;
				float fz = -b.y * ex;
				float round = atan2(dx * fx + dy * fy + dz * fz, dx * ex + dz * ez) * 160.0f + 3.0f * wide;
				float strand = lerp(0.55f, DmgThread(round, seed, 0.72f), fine);
				mark.Colour = lerp(mark.Colour, bHide ? lerp(mark.Colour, fresh, 0.6f) : lerp(inside, fresh, strand), frayed * (bHide ? 0.6f : 0.85f));
			}
		}
	}
	return mark;
}
