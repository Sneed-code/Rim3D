// A shield belt's field (docs/design/shield-belts.md), the whole code of M_BeltField. Added light only; nothing at all while
// nothing happens. tools/shieldbelt/field.cpp compiles this same file for previews: plain floats, float2/3/4, no swizzles.
//
// P where on the shell, from its middle, metres; N its normal; V towards the eye, both in the same frame. HitA, HitB: where the
// last two hits struck (xyz, as P) and how long ago (w, seconds; 9 or more: none). Life: seconds since it came up, since it
// broke (9 or more: neither), how full it is (0 to 1), a number of its own. Belt: the belt's height, as P.
float rim = pow(saturate(1.0 - abs(dot(N, V))), 2.6);
// The field is made of cells a hand wide, no two alike: how near P is to a border between two, and which cell it is in.
float3 g = P * 9.0 + Life.w;
float3 gi = floor(g);
float near1 = 9.0;
float near2 = 9.0;
float who = 0.0;
for (int x = -1; x <= 1; ++x)
{
	for (int y = -1; y <= 1; ++y)
	{
		for (int z = -1; z <= 1; ++z)
		{
			float3 c = gi + float3(float(x), float(y), float(z));
			float h1 = frac(sin(dot(c, float3(127.1, 311.7, 74.7))) * 43758.5);
			float h2 = frac(sin(dot(c, float3(269.5, 183.3, 246.1))) * 43758.5);
			float h3 = frac(sin(dot(c, float3(113.5, 271.9, 124.6))) * 43758.5);
			float3 to = c + float3(h1, h2, h3) * 0.8 + 0.1 - g;
			float d = length(to);
			near2 = d < near1 ? near1 : min(near2, d);
			who = d < near1 ? h2 : who;
			near1 = min(near1, d);
		}
	}
}
float border = exp(-(near2 - near1) * 15.0);
float inside = saturate(1.0 - near1 * 0.9);
float light = 0.0;
float hot = 0.0;
// A hit: a bright spot, and a ring that runs out from it over the shell and dies within half a metre, lighting the cells it crosses.
for (int k = 0; k < 2; ++k)
{
	float3 at = k == 0 ? float3(HitA.x, HitA.y, HitA.z) : float3(HitB.x, HitB.y, HitB.z);
	float age = k == 0 ? HitA.w : HitB.w;
	if (age < 0.7)
	{
		float far = length(P - at);
		float ring = (far - age * 1.5 - 0.03) / (0.035 + age * 0.14);
		float die = exp(-age * 6.5) * saturate(1.0 - age / 0.7);
		float wave = exp(-ring * ring) * exp(-far * 1.6);
		float spot = exp(-far * far * 90.0) * exp(-age * 16.0);
		float lit = exp(-far * far * 7.0);
		light += die * (wave * (0.55 + 1.5 * border) + lit * (0.10 + 0.75 * border + 0.12 * step(0.72, who)) + rim * 0.30);
		hot += spot * 1.4 + die * wave * border * 0.5;
	}
}
// Coming up: it spreads from the belt both ways and settles.
float up = Life.x;
if (up < 0.8)
{
	float far = abs(P.z - Belt);
	float front = (far - up * 2.4) / 0.10;
	light += exp(-front * front) * (0.25 + 0.9 * border) * saturate(1.0 - up / 0.8) + step(far, up * 2.4) * rim * 0.35 * saturate(1.0 - up / 0.8);
}
// Breaking: the whole shell flares once, then goes cell by cell, the borders last, like glass that lets go.
float gone = Life.y;
if (gone < 0.9)
{
	float when = 0.08 + who * 0.55;
	float still = 1.0 - smoothstep(when, when + 0.10, gone);
	float flare = exp(-gone * 9.0);
	float crack = exp(-abs(gone - when) * 16.0);
	light += still * (0.10 + 1.1 * border + 0.5 * rim) * (0.35 + 1.6 * flare) + flare * 0.18;
	hot += crack * border * 0.9 + flare * border * 0.5;
}
float low = 1.0 - saturate(Life.z);
float3 cool = lerp(float3(0.16, 0.42, 0.95), float3(0.42, 0.34, 0.85), low * 0.6);
float shimmer = 0.85 + 0.15 * sin(T * 31.0 + near1 * 9.0 + P.z * 14.0);
return (cool * light * shimmer + float3(0.75, 0.90, 1.0) * (hot + light * light * 0.35)) * Gain;
