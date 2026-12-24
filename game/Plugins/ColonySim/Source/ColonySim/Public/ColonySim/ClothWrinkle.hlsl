// The body of the garments' wrinkle node (docs/design/cloth.md "Wrinkles"): the direction of the surface with the fine folds that the
// simulated cloth is too coarse to have. Finds this point's shell as ClothWorn.hlsl does, reads how far the cloth is pushed together there
// (the last third of the live picture) and lets ClothFolds.hlsl say how high it stands. Goes in front: ClothText.h wrinkleCode.
// Inputs: Slot, Rest (cm), Near as ClothWorn.hlsl has them; P the place in the world (cm); Nrm the normal in the tangent's space; Turn the
// shell's own turn. Gives the normal in the tangent's space, and Shade: how much darker it is down in a fold.
Shade = 1.0f;
float3 facing = dot(Turn, Turn) < 0.000001f ? Nrm : normalize(mul(Parameters.TangentToWorld, mul(Nrm, Parameters.TangentToWorld) + Turn));
int first = int(fmod(Slot + 0.5f, 64.0f)) - 1;
// (Taken out here: how it changes from pixel to pixel cannot be asked for inside a branch.)
float3 px = ddx(P);
float3 py = ddy(P);
float high = 0.0f;
float wave = 0.03f;
if (first >= 0)
{
	float round8 = Near.Load(int3(first, 0, 0)).y + 0.5f;
	int count = int(fmod(round8, 8.0f));
	wave = max(floor(round8 / 8.0f), 10.0f) * 0.001f;
	// Folds smaller than a few pixels only shimmer.
	float shown = saturate(1.5f - 0.03f * length(fwidth(P)) / wave);
	float3 p = Rest * 0.01f;
	for (int s = first; s < first + min(count, 5) && shown > 0.0f; ++s)
	{
		float4 head = Near.Load(int3(s, 0, 0));
		float4 place = Near.Load(int3(s, 1, 0));
		float4 up = Near.Load(int3(s, 2, 0));
		float4 ahead = Near.Load(int3(s, 3, 0));
		float3 off = p - place.xyz;
		float x = dot(off, ahead.xyz);
		float y = dot(off, cross(up.xyz, ahead.xyz));
		float v = (place.w - dot(off, up.xyz) + (ahead.w >= 4.0f ? 0.5f * sqrt(x * x + y * y) : 0.0f)) / max(place.w - up.w, 0.01f);
		if (head.w <= 0.0f || v <= 0.0f || x * x + y * y > head.x * head.x || (ahead.w > 0.0f && ahead.w < 4.0f && p.x < ahead.w) || (ahead.w < 0.0f && p.x > ahead.w))
		{
			continue;
		}
		int rows = int(head.z + 0.5f) / 64;
		int wide = int(head.z + 0.5f) - 64 * rows;
		float u = frac(atan2(y, x) / 6.2831853f);
		float a = ahead.w >= 4.0f ? clamp((u - ahead.w + 4.0f) / (9.0f - 2.0f * ahead.w), 0.0f, 0.9999f) * (float(wide) - 1.0f) : u * float(wide);
		float b = min(v, 1.0f) * (float(rows) - 1.0f);
		int i = min(int(a), wide - 1);
		int j = min(int(b), rows - 2);
		int top = CLOTH_LIVE_TOP + s * int(CLOTH_ROWS) + j;
		float3 pushed = float3(0.0f, 0.0f, 0.0f);
		for (int k = 0; k < 4; ++k)
		{
			int right = k & 1;
			int down = k >> 1;
			float share = (right == 1 ? a - i : 1.0f - (a - i)) * (down == 1 ? b - j : 1.0f - (b - j));
			pushed += Near.Load(int3(2 * int(CLOTH_COLS) + (i + right) % wide, top + down, 0)).xyz * share;
		}
		float about = 5.0f * head.x;
		float along = v * (place.w - up.w);
		FClothFolds Folds;
		high = Folds.ClothFoldHeight(about * u, along, pushed.x, pushed.y, pushed.z, wave);
		// Where the turn starts again the folds go over into each other.
		if (u < 0.12f && ahead.w < 4.0f)
		{
			high = lerp(Folds.ClothFoldHeight(about * (u + 1.0f), along, pushed.x, pushed.y, pushed.z, wave), high, smoothstep(0.0f, 0.12f, u));
		}
		high *= shown * head.w * 100.0f;
		break;
	}
}
float hx = ddx(high);
float hy = ddy(high);
if (first < 0)
{
	return facing;
}
// The slope of the height over the surface as the picture sees it, held to what cloth can stand at. (A jump from shell to shell is no slope.)
float3 N = normalize(mul(facing, Parameters.TangentToWorld));
float3 rx = cross(py, N);
float3 ry = cross(N, px);
float area = dot(px, rx);
float3 slope = (hx * rx + hy * ry) * (area < 0.0f ? -1.0f : 1.0f) / max(abs(area), 0.000001f);
float steep = length(slope);
slope *= steep > 0.9f ? (steep > 4.0f ? 0.0f : 0.9f / steep) : 1.0f;
Shade = 1.0f - 0.22f * saturate(1.0f - high / max(18.0f * wave, 0.001f)) * saturate(steep * 2.0f);
return normalize(mul(Parameters.TangentToWorld, N - slope));
