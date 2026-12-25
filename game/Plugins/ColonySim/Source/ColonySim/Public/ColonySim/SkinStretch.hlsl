// Skin that stretches over something moving under it: the drawing side (docs/design/skin-stretch.md). The numbers of the tube come
// from SkinStretch.cpp once a frame; here each point of the body is moved as Tube::move does it, and each pixel lets the scales
// apart as tools/stretch/rule.py does it. Change them together.
// It needs, before this file: STRETCH_NODES, STRETCH_PIECES and the readers (StretchTable.h writes them round it for a material's node)
//   float4 StretchNode(int i)     x swell, y slip (metres), z how much the body gives there
//   float4 StretchPath(int i)     xyz a point of the path in the body's own space, w its place along (metres)

struct FStretchSkin
{
	float Length;    // of the path at rest: places on it are shares of this
	float Keep;      // share of the flesh's volume kept
	float Most;      // the most a scale's surroundings may open (2 to 3)
};

float StretchEase(float a, float b, float x)
{
	float t = saturate((x - a) / (b - a));
	return t * t * (3.0f - 2.0f * t);
}

// A smooth curve through the few dozen numbers, so that no ring of them shows on the skin.
float3 StretchRead(float place, float len)
{
	float u = saturate(place / len) * float(STRETCH_NODES - 1);
	int i = min(int(u), STRETCH_NODES - 2);
	float t = u - float(i);
	float3 a = StretchNode(max(i - 1, 0)).xyz;
	float3 b = StretchNode(i).xyz;
	float3 c = StretchNode(i + 1).xyz;
	float3 d = StretchNode(min(i + 2, STRETCH_NODES - 1)).xyz;
	return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
}

// Where a point of the body goes. `soft` 0 to 1 is painted on the body: how much it gives there.
float3 StretchMove(float3 p, float soft, FStretchSkin skin)
{
	if (soft <= 0.0f)
	{
		return p;
	}
	float nearest = 1e9f;
	float3 on = p;
	float3 way = float3(0.0f, 0.0f, 1.0f);
	float place = 0.0f;
	float past = 0.0f;
	for (int k = 0; k < STRETCH_PIECES; ++k)
	{
		float4 a = StretchPath(k);
		float4 b = StretchPath(k + 1);
		float3 d = b.xyz - a.xyz;
		float len2 = max(dot(d, d), 1e-12f);
		float raw = dot(p - a.xyz, d) / len2;
		float t = saturate(raw);
		float3 q = a.xyz + d * t;
		float far2 = dot(p - q, p - q);
		if (far2 < nearest)
		{
			nearest = far2;
			on = q;
			place = lerp(a.w, b.w, t);
			// The way turns evenly from piece to piece, or the pieces would show.
			float3 before = k > 0 ? a.xyz - StretchPath(k - 1).xyz : d;
			float3 after = k + 2 <= STRETCH_PIECES ? StretchPath(k + 2).xyz - b.xyz : d;
			way = normalize(lerp(before + d, d + after, t));
			past = k == 0 && raw < 0.0f ? -raw * sqrt(len2) : (k == STRETCH_PIECES - 1 && raw > 1.0f ? (raw - 1.0f) * sqrt(len2) : 0.0f);
		}
	}
	float3 off = p - on;
	off -= way * dot(off, way);
	float away = max(length(off), 1e-4f);
	float3 now = StretchRead(place * skin.Length / max(StretchPath(STRETCH_PIECES).w, 1e-4f), skin.Length);
	float size = abs(now.x);
	// What was a disc of flesh is now a ring round the thing.
	float kept = 1.0f - (1.0f - skin.Keep) * StretchEase(size, 3.0f * size + 1e-4f, away);
	float ringed = sqrt(max(away * away + kept * now.x * size, 0.36f * away * away)) - away;
	float gives = soft * saturate(now.z) * (1.0f - StretchEase(0.0f, 0.06f, past));
	return p + off * (ringed * gives / away) + way * (now.y * gives);
}

// ---- Pixels ----

// One pixel's stretch, in the terms of the scale sheet: what a step from the middle of a scale was before the skin was stretched.
// `before` and `after`: the pixel's place on the body as posed, without and with the stretch (metres). Area: how much wider the skin is.
float2x2 StretchSpread(float2 uv, float3 before, float3 after, float most, out float area)
{
	area = 1.0f;
	float2 ux = ddx(uv);
	float2 uy = ddy(uv);
	float turn = ux.x * uy.y - uy.x * ux.y;
	float2x2 none = float2x2(1.0f, 0.0f, 0.0f, 1.0f);
	if (abs(turn) < 1e-14f)
	{
		return none;
	}
	// Metres for a step along the sheet, before and now.
	float3 bu = (ddx(before) * uy.y - ddy(before) * ux.y) / turn;
	float3 bv = (ddy(before) * ux.x - ddx(before) * uy.x) / turn;
	float3 au = (ddx(after) * uy.y - ddy(after) * ux.y) / turn;
	float3 av = (ddy(after) * ux.x - ddx(after) * uy.x) / turn;
	float3 g = float3(dot(bu, bu), dot(bu, bv), dot(bv, bv));
	float3 h = float3(dot(au, au), dot(au, av), dot(av, av));
	// Root of the first (2 by 2, even on both sides), and one over it.
	float s = sqrt(max(g.x * g.z - g.y * g.y, 1e-18f));
	float t = 1.0f / sqrt(max(g.x + g.z + 2.0f * s, 1e-12f));
	float3 half_ = float3(g.x + s, g.y, g.z + s) * t;
	float under = 1.0f / max(half_.x * half_.z - half_.y * half_.y, 1e-18f);
	float3 less = float3(half_.z, -half_.y, half_.x) * under;
	// How the new skin measures against the old, in metres both ways.
	float2 r0 = float2(less.x * h.x + less.y * h.y, less.x * h.y + less.y * h.z);
	float2 r1 = float2(less.y * h.x + less.z * h.y, less.y * h.y + less.z * h.z);
	float3 m = float3(r0.x * less.x + r0.y * less.y, r0.x * less.y + r0.y * less.z, r1.x * less.y + r1.y * less.z);
	float mid = 0.5f * (m.x + m.z);
	float apart = sqrt(max(0.25f * (m.x - m.z) * (m.x - m.z) + m.y * m.y, 0.0f));
	float big = clamp(sqrt(max(mid + apart, 0.0f)), 1.0f, most);
	float small_ = clamp(sqrt(max(mid - apart, 0.0f)), 1.0f, most);
	area = big * small_;
	// Same directions, with the limits: skin pressed together leaves scales as they are.
	float3 e = float3(small_, 0.0f, small_);
	if (apart > 1e-6f)
	{
		float2 dir = m.x >= m.z ? float2(0.5f * (m.x - m.z) + apart, m.y) : float2(m.y, 0.5f * (m.z - m.x) + apart);
		dir = normalize(dir);
		e += (big - small_) * float3(dir.x * dir.x, dir.x * dir.y, dir.y * dir.y);
	}
	float2 q0 = float2(e.x * half_.x + e.y * half_.y, e.x * half_.y + e.y * half_.z);
	float2 q1 = float2(e.y * half_.x + e.z * half_.y, e.y * half_.y + e.z * half_.z);
	return float2x2(less.x * q0.x + less.y * q1.x, less.x * q0.y + less.y * q1.y, less.y * q0.x + less.z * q1.x, less.y * q0.y + less.z * q1.y);
}

// The sheet of ways to each scale's middle (tools/stretch/scale_sheet.py), as read without smoothing: a step on the scale sheet.
float2 StretchWay(float3 seen, float sheet)
{
	return (seen.xy * 255.0f - 128.0f) / sheet;
}

// Where on the scale sheet this pixel's scale lies once it has kept its size.
float2 StretchThere(float2 uv, float2 toMiddle, float2x2 spread)
{
	float2 was = float2(dot(spread[0], toMiddle), dot(spread[1], toMiddle));
	return uv + toMiddle - was;
}

// 1 where the skin between the scales shows. `rim` is the sheet's third picture, read smoothly: 0.2 at a scale's rim, 1 well inside, 0 where there is no scale.
float StretchBare(float2 uv, float2 toMiddle, float2 there, float2 thereToMiddle, float rim, float hasScale, float area, float sheet)
{
	float2 miss = (there + thereToMiddle) - (uv + toMiddle);
	float same = length(miss) < 4.2f / sheet ? 1.0f : 0.0f;
	float inside = same * smoothstep(0.22f, 0.36f, rim);
	return hasScale * (1.0f - inside) * StretchEase(1.02f, 1.12f, area);
}
