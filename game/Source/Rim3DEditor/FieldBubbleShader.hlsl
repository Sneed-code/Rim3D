// The force field bubble (docs/design/field-bubble.md), the whole code of M_FieldBubble: shield belts, war machines' and
// buildings' domes, the seraph's field. A round shell of light, nearly clear, that gathers itself where something strikes it.
// Added light only. tools/fieldbubble compiles this same file for films: plain floats, float3/4, no swizzles.
//
// D: from the bubble's middle to here, one long, z up. Facing: how squarely the shell faces the eye, 0 at its rim to 1.
// Radius: metres. Px: metres one pixel covers here. HitA to HitD: where the last four hits struck (as D) and how long ago (w,
// seconds; 9: none). Life: seconds since it came up, since it broke (9: neither), how full it is (0 to 1), a number of its own.
// On: 0 gone to 1 up. Tint: its colour. Front: a wall before somebody instead of a ball (martial-arts.md "Guard"): the way it faces, and
// (w) the cosine of how far to each side it reaches; w -2: all round.
const float PI2 = 6.2831853;
float rim = pow(saturate(1.0 - Facing), 3.4);
// The shell is made of six-sided cells about 12 cm wide, laid out from the corners of an icosahedron so that they close round
// the ball without a seam (as a geodesic dome's do): which one this is in, and how far it is to its border, metres.
float lon = atan2(D.y, D.x);
float dz = clamp(D.z, -0.9999, 0.9999);
float3 ca = float3(0.0, 0.0, 1.0);
float3 cb = ca;
float3 cc = ca;
float da = -2.0;
float db = -2.0;
float dc = -2.0;
for (int i = 0; i < 12; ++i)
{
	float one = (i % 2) == 0 ? 0.5257311 : -0.5257311;
	float two = (i % 4) < 2 ? 0.8506508 : -0.8506508;
	float3 v = i < 4 ? float3(0.0, one, two) : (i < 8 ? float3(one, two, 0.0) : float3(two, 0.0, one));
	float d = dot(D, v);
	if (d > da)
	{
		dc = db; cc = cb; db = da; cb = ca; da = d; ca = v;
	}
	else if (d > db)
	{
		dc = db; cc = cb; db = d; cb = v;
	}
	else if (d > dc)
	{
		dc = d; cc = v;
	}
}
float many = clamp(floor(1.107 * Radius / 0.12 + 0.5), 5.0, 26.0);
float wa = dot(D, cross(cb, cc));
float wb = dot(D, cross(cc, ca));
float wc = dot(D, cross(ca, cb));
float whole = many / (wa + wb + wc);
float ha = wa * whole;
float hb = wb * whole;
float hc = wc * whole;
float ra = floor(ha + 0.5);
float rb = floor(hb + 0.5);
float rc = floor(hc + 0.5);
float ea = abs(ra - ha);
float eb = abs(rb - hb);
float ec = abs(rc - hc);
if (ea > eb && ea > ec) { ra = many - rb - rc; }
else if (eb > ec) { rb = many - ra - rc; }
else { rc = many - ra - rb; }
float oa = ha - ra;
float ob = hb - rb;
float oc = hc - rc;
float inner = max(abs(oa - ob), max(abs(ob - oc), abs(oc - oa)));  // 0 in a cell's middle to 1 at its border
float3 middle = normalize(ca * ra + cb * rb + cc * rc);
float who = frac(sin(dot(floor(middle * 61.0 + float3(0.5, 0.5, 0.5)), float3(12.9898, 78.233, 37.719)) + Life.w) * 43758.547);
float fine = max(0.0036, Px * 0.8);
float edge = (1.0 - inner) * 0.5535 * Radius / many / fine;
float border = exp(-edge * edge) * 0.0036 / fine;
// A wall of breath and light: it wells out from its middle in slow turning streams and frays at its edge.
float walls = step(-1.5, Front.w);
float inside = 9.0;
float away = 0.0;
float streams = 0.0;
float frayed = 0.0;
if (walls > 0.5)
{
	float3 F = float3(Front.x, Front.y, Front.z);
	float3 sideways = normalize(cross(float3(0.0, 0.0, 1.0), F));
	float3 upward = cross(F, sideways);
	float phi = atan2(dot(D, upward), dot(D, sideways));
	away = acos(clamp(dot(D, F), -1.0, 1.0));
	float reachOf = acos(clamp(Front.w, -1.0, 1.0));
	float bent = 0.9 * sin(phi * 3.0 - away * 4.0 + T * 1.9 + Life.w) + 0.5 * sin(phi * 7.0 + away * 9.0 - T * 2.7);
	float flow = 0.5 + 0.5 * sin(phi * 5.0 + away * 6.5 - T * 4.2 + bent);
	float flow2 = 0.5 + 0.5 * sin(phi * 8.0 - away * 11.0 + T * 3.1 + bent * 1.7);
	streams = flow * flow * flow * flow * 0.7 + flow2 * flow2 * flow2 * flow2 * flow2 * flow2 * 0.5;
	inside = (reachOf - away) * Radius - 0.035 * (1.0 + sin(phi * 9.0 + T * 5.0 + bent)) - 0.02 * (1.0 + sin(phi * 23.0 - T * 8.0));
	frayed = exp(-inside * inside * 330.0) * (0.5 + 0.5 * flow) + 0.35 * exp(-max(inside, 0.0) * 9.0);
	border = border * 0.40;
}
// Lines of force from pole to pole, wavering, with a pulse running along each.
float lat = asin(dz);
float u = lon * 2.5465 + 0.30 * sin(lat * 2.3 + T * 0.35 + Life.w) + 0.12 * sin(lat * 7.0 - T * 0.6);
float thread = floor(u + 0.5);
float off = abs(u - thread) * 0.3927 * cos(lat) * Radius / max(0.0034, Px * 0.7);
float run = 0.5 + 0.5 * sin(lat * 5.0 - T * 2.4 + frac(sin(thread * 78.233) * 4375.85) * PI2);
float strand = exp(-off * off) * (0.25 + 0.75 * run * run * run) * saturate(cos(lat) * 2.0) * 0.0034 / max(0.0034, Px * 0.7);
// Calm: clear to look through, a soft round rim.
float low = 1.0 - saturate(Life.z);
float unsteady = 1.0 - low * 0.35 * (0.5 + 0.5 * sin(T * 23.0 + who * 6.0)) * step(0.55, low);
float light = (0.004 + rim * 0.36 + border * (0.022 + 0.60 * rim) + strand * (0.05 + 0.55 * rim)) * unsteady;
if (walls > 0.5)
{
	light = (0.035 + rim * 0.30 + border * (0.12 + 0.60 * rim) + streams * (0.10 + 0.22 * saturate(away)) + frayed * 0.55) * unsteady;
}
float hot = 0.0;
// A hit: the field runs together to that point (streaks and cells drawn in from half a metre round), holds there white hot
// for a moment, and lets go in a ring that dies on its way out.
for (int k = 0; k < 4; ++k)
{
	float4 hit = HitA;
	if (k == 1) { hit = HitB; }
	if (k == 2) { hit = HitC; }
	if (k == 3) { hit = HitD; }
	float age = hit.w;
	if (age < 0.9)
	{
		float3 h = float3(hit.x, hit.y, hit.z);
		float far = Radius * acos(clamp(dot(D, h), -1.0, 1.0));
		float3 side = normalize(cross(h, float3(0.12, 0.05, 0.99)));
		float3 over = cross(h, side);
		float turn = atan2(dot(D, over), dot(D, side));
		float hold = saturate(1.0 - age / 0.34);
		hold = hold * hold;
		float wob = turn * 1.7507 + 0.35 * sin(far * 21.0 + Life.w) + 0.18 * sin(far * 47.0 - T * 30.0);
		float ray = abs(frac(wob) - 0.5) * 2.0;
		float way2 = turn * 3.0239 - 0.4 * sin(far * 16.0 + Life.w * 3.0) + 2.0;
		float ray2 = abs(frac(way2) - 0.5) * 2.0;
		float thin = far * 0.45 / max(0.004, Px * 0.7);
		float streaks = exp(-(1.0 - ray) * (1.0 - ray) * thin * thin) + 0.6 * exp(-(1.0 - ray2) * (1.0 - ray2) * thin * thin * 0.5);
		float reach = 0.10 + 0.42 * saturate(1.0 - age / 0.16);
		light += streaks * hold * exp(-far * far / (reach * reach)) * 1.5;
		float gather = (far - 0.50 * saturate(1.0 - age / 0.10)) / 0.05;
		light += exp(-gather * gather) * step(age, 0.10) * (0.20 + 0.9 * border + 0.6 * streaks);
		light += exp(-far * far * 26.0) * hold * 0.75 + exp(-far * 4.2) * border * exp(-age * 5.5) * 2.4;
		hot += exp(-far * far * 420.0) * hold * 5.0 + exp(-far * far * 70.0) * hold * 1.1;
		float ring = (far - max(0.0, age - 0.07) * 2.1) / (0.022 + age * 0.10);
		light += exp(-ring * ring) * exp(-age * 5.0) * step(0.07, age) * (0.45 + 1.6 * border) * exp(-far * 0.9);
		light += rim * 0.45 * exp(-age * 7.0);
	}
}
light *= On;
hot *= On;
// Coming up: it closes over from the ground to the top, a bright edge ahead of it.
float up = Life.x;
if (up < 0.9)
{
	float front = up / 0.6 * 2.3 - 1.1;
	float at = (front - D.z) * Radius;
	if (walls > 0.5)
	{
		at = (up / 0.24 * 1.7 - away) * Radius;  // a wall opens from its middle
	}
	light = light * smoothstep(0.0, 0.10, at) + exp(-at * at * 160.0) * (0.55 + 1.8 * border) + step(0.0, at) * exp(-at * 2.6) * (0.10 + 1.0 * border) * saturate(1.0 - up / 0.9);
	hot += exp(-at * at * 1600.0) * 0.8;
}
// Breaking: all of it flares, then lets go cell by cell from where it was struck last, each one flashing as it goes.
float gone = Life.y;
if (gone < 1.1)
{
	float far = acos(clamp(dot(D, float3(HitA.x, HitA.y, HitA.z)), -1.0, 1.0)) / 3.1416;
	float when = 0.06 + far * 0.30 + who * 0.38;
	float still = 1.0 - smoothstep(when, when + 0.07, gone);
	float flare = exp(-gone * 8.0);
	float crack = exp(-abs(gone - when) * 22.0);
	float cell = inner * inner;
	light += still * (0.05 + 1.3 * border + 0.5 * rim) * (0.30 + 1.7 * flare) + flare * (0.06 + 0.4 * rim) + crack * (0.07 + 0.30 * cell);
	hot += crack * border * 1.2 + flare * border * 0.4;
}
float hue = 0.5 + 0.5 * sin(lat * 2.6 + lon * 1.0 + T * 0.25 + Life.w);
float3 cool = lerp(Tint, float3(Tint.y * 0.90, Tint.x * 1.25, Tint.z), saturate(hue * 0.45 + low * 0.35));
float3 white = float3(0.80, 0.92, 1.0);
if (walls > 0.5)
{
	float held = smoothstep(0.0, 0.05, inside);
	light *= held;
	hot *= held;
	cool = lerp(Tint, float3(Tint.x * 1.5, Tint.y, Tint.z * 0.8), saturate(hue * 0.5 + low * 0.3));
	white = float3(0.86, 1.0, 0.90);
}
return (cool * light + white * (hot + light * light * 0.22)) * Gain;
