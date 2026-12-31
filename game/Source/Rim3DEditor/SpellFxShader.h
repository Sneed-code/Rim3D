#pragma once

#include "CoreMinimal.h"

/**
 * What the spells themselves look like (USpellSubsystem, ULightningBoltSubsystem; docs/design/abilities.md "Spells"), as the code
 * of a few materials: a ball of living fire, marched through step by step inside a sphere, the channel of a lightning bolt on
 * strips that face the eye. tools/spellfx/preview.js draws the same code in a browser: keep to plain floats, float2/3/4, and one
 * function a line start, or it can't read it.
 *
 * Fire(eye, look, stop, clock, power, drift, seed): everything in fire's own radii, its middle at 0. drift is where its flames
 * stream to, and how hard. Bolt(p, width, lit, cooling, clock, hue): p.x -1..1 across, p.y metres along.
 * Gas: simulated gas out of a volume texture; GAS_ARGS and GAS_AT are the texture's reading, left open here (SpellArtCommandlet
 * and the preview fill them in). Colours are premultiplied.
 */
inline const TCHAR* const SpellFxFunctions = TEXT(
	"float Hash1(float3 p) { p = frac(p * 0.1031); p += dot(p, float3(p.z, p.y, p.x) + 31.32); return frac((p.x + p.y) * p.z); }\n"
	"float Lump(float3 x) { float3 i = floor(x); float3 f = frac(x); f = f * f * (3.0 - 2.0 * f); return lerp(lerp(lerp(Hash1(i), Hash1(i + float3(1.0, 0.0, 0.0)), f.x), lerp(Hash1(i + float3(0.0, 1.0, 0.0)), Hash1(i + float3(1.0, 1.0, 0.0)), f.x), f.y), lerp(lerp(Hash1(i + float3(0.0, 0.0, 1.0)), Hash1(i + float3(1.0, 0.0, 1.0)), f.x), lerp(Hash1(i + float3(0.0, 1.0, 1.0)), Hash1(i + float3(1.0, 1.0, 1.0)), f.x), f.y), f.z); }\n"
	// The colour of something that hot, 0 to 1: soot red, orange, straw, white.
	"float3 Glow(float t) { return float3(smoothstep(0.0, 0.40, t) * 1.6, smoothstep(0.16, 0.86, t) * 1.0, smoothstep(0.58, 1.12, t) * 0.75); }\n"
	"float4 Fire(float3 eye, float3 look, float stop, float T, float Power, float3 Drift, float Seed) {\n"
	"  float b = dot(eye, look); float away = dot(eye, eye) - 5.76; float s = b * b - away; if (s <= 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
	"  s = sqrt(s); float from = max(0.0, -b - s); float to = min(-b + s, stop); if (to <= from) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
	"  float strong = length(Drift); float3 up = strong > 0.001 ? Drift / strong : float3(0.0, 0.0, 1.0);\n"
	"  float pace = (to - from) / 30.0; float at = from + pace * Hash1(look * 913.0 + frac(T) * 7.0); float3 light = float3(0.0, 0.0, 0.0); float left = 1.0;\n"
	"  float pixel = length(eye) * 0.0009; float dimFine = smoothstep(0.03, 0.12, pixel); float dimHair = smoothstep(0.012, 0.05, pixel);\n"
	"  for (int i = 0; i < 30; ++i) {\n"
	"    float3 p = eye + look * at; at += pace; float h = dot(p, up); float3 side = p - up * h; float wide = length(side);\n"
	// Round below, drawn out into tongues the way it streams.
	"    float tall = h > 0.0 ? h / (1.0 + 0.55 * strong) : h * 1.12; float taper = 1.0 + 0.22 * strong * max(h, 0.0); float r = sqrt(wide * wide * taper * taper + tall * tall);\n"
	"    if (r > 1.62) { continue; }\n"
	// It turns on itself, its heart and its skin now ahead of each other, now behind (never wound up tighter and tighter), while its surface is dragged off along the stream.
	"    float turn = T * 1.3 + 0.55 * sin(T * 0.8 + r * 2.4) + h * 0.7; float3 q = p * cos(turn) + cross(up, p) * sin(turn) + up * h * (1.0 - cos(turn)); q = q * 1.55 - up * (T * (1.5 + 0.9 * strong)) + Seed * 7.0;\n"
	"    float big = Lump(q); float mid = Lump(q * 2.13 + big * 1.7 + 5.0); float fine = Lump(q * 4.7 + mid * 1.9 + 11.0); float hair = Lump(q * 10.1 + fine * 1.6 + 3.0);\n"
	// Far away the finest curls are smaller than a pixel and would only crawl: they even out.
	"    fine = lerp(fine, 0.5, dimFine); hair = lerp(hair, 0.5, dimHair);\n"
	"    float n = big * 0.46 + mid * 0.28 + fine * 0.17 + hair * 0.09;\n"
	"    float body = 1.0 - r + (n - 0.47) * (1.5 + 0.9 * r); if (body <= 0.0) { continue; }\n"
	// Sheets of flame folded into each other, with darker, sootier gas between them.
	"    float sheet = pow(saturate(1.0 - abs(mid * 0.62 + fine * 0.38 - 0.5) * 3.6), 2.0); float thread = pow(saturate(1.0 - abs(fine * 0.6 + hair * 0.4 - 0.5) * 5.5), 3.0); thread = lerp(thread, 0.22, dimHair);\n"
	"    float hot = saturate(body * 0.62 + (sheet * 0.55 + thread * 0.35) * smoothstep(0.0, 0.35, body) - 0.13); float heart = smoothstep(0.62, 0.0, r);\n"
	"    hot = saturate(hot * (0.80 + 0.26 * Power) + heart * 0.16 * sheet) * (0.62 + 0.38 * smoothstep(0.30, 0.52, mid));\n"
	"    float thick = smoothstep(0.0, 0.30, body) * (1.0 + 2.6 * sheet) * pace * 2.1;\n"
	"    light += left * Glow(hot) * hot * hot * (1.5 + 4.2 * thread * hot) * thick; left *= exp(-thick * (0.55 + 0.75 * (1.0 - hot)));\n"
	"    if (left < 0.02) { break; }\n"
	"  }\n"
	"  return float4(light, 1.0 - left);\n"
	"}\n"
	// Simulated gas (tools/spellfx/gas.cpp), marched through: heat, soot, how much sky each spot sees and how the flames near it
	// light it. Metres; the gas's own box is Half wide each way and Tall high with its foot at 0, BoxHalf is what is marched.
	// GAS_AT reads the frame before and the one after, Mix of the way between. Trail: x, y bend it sideways by the square of the way
	// behind z (a thrown ball's own curve), w how far back it reaches. Electric 1: plasma in place of fire.
	"float4 Gas(GAS_ARGS float3 eye, float3 look, float stop, float BoxHalf, float Half, float Tall, float Mix, float T, float Steps, float Hot, float Sooty, float Ground, float4 Trail, float3 Sun, float3 SunLight, float3 SkyLight, float3 Smoke, float Electric, float Bright) {\n"
	"  float3 inv = 1.0 / (look + float3(0.00001, 0.00001, 0.00001)); float3 a = (float3(-BoxHalf, -BoxHalf, 0.0) - eye) * inv; float3 b = (float3(BoxHalf, BoxHalf, Tall) - eye) * inv;\n"
	"  float3 lo = min(a, b); float3 hi = max(a, b); float from = max(max(max(lo.x, lo.y), lo.z), 0.0); float to = min(min(min(hi.x, hi.y), hi.z), stop); if (to <= from) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
	"  float cell = Tall / 100.0; float pace = max((to - from) / Steps, cell * 0.7); float at = from + pace * Hash1(look * 913.0 + frac(T) * 7.0); float3 light = float3(0.0, 0.0, 0.0); float left = 1.0;\n"
	"  for (int i = 0; i < 128; ++i) {\n"
	"    if (at >= to || left < 0.015) { break; }\n"
	"    float3 p = eye + look * at; at += pace; float back = max(0.0, Trail.z - p.z); if (back > Trail.w) { continue; } p.x -= Trail.x * back * back; p.y -= Trail.y * back * back;\n"
	"    float3 uvw = float3(p.x / Half * 0.5 + 0.5, p.y / Half * 0.5 + 0.5, p.z / Tall); float3 rim = min(uvw, 1.0 - uvw); if (min(rim.x, rim.y) <= 0.0) { continue; }\n"
	"    float4 g = GAS_AT(uvw, Mix); if (g.y < 0.02) { at += pace * 0.6; continue; }\n"
	// Curls smaller than the cells it was worked out in: the place it reads is pushed about a little.
	"    float3 q = p / (cell * 3.2) - float3(0.0, 0.0, T * 1.3); float3 push = float3(Lump(q) - 0.5, Lump(q + 17.3) - 0.5, Lump(q + 41.7) - 0.5) + 0.5 * float3(Lump(q * 2.3 + 5.0) - 0.5, Lump(q * 2.3 + 23.0) - 0.5, Lump(q * 2.3 + 47.0) - 0.5);\n"
	"    float fold = abs(push.x) + 0.6 * abs(push.y); push *= cell; g = GAS_AT(uvw + float3(push.x / Half * 0.5, push.y / Half * 0.5, push.z / Tall), Mix);\n"
	"    float heat = g.x * g.x * 1.6 * Hot; float soot = g.y * g.y * 2.0 * smoothstep(0.0, 0.08, min(rim.x, rim.y)) * smoothstep(0.0, 0.10, rim.z + step(0.0, 0.5 - uvw.z) * Ground) * smoothstep(0.0, 0.7, Trail.w - back); if (soot < 0.002) { continue; }\n"
	// The skin of a fuel fire: where its folds meet and in whole patches the soot has cooled first, black beside the brightest flame. The hottest burns through.
	"    float cooled = Lump(p / (Half * 0.27) + float3(9.0, 4.0, 2.0 - T * 0.2)); heat = max(0.0, heat - Sooty * (0.85 * smoothstep(0.42, 0.80, cooled) + 0.38 * (1.0 - smoothstep(0.0, 0.45, fold))) * saturate(1.62 - heat));\n"
	"    float thick = soot * lerp(lerp(1.7, 5.5, Ground), 2.6, Electric); float through = exp(-thick * pace); float lit = left * (1.0 - through); left *= through;\n"
	// Hot soot glows as any hot body does: twice the heat, far more light, from dull red through orange to straw. Plasma is blue-white, violet as it dies.
	"    float glow = heat * heat * heat; float3 color = lerp(Glow(heat * 0.70), float3(0.34, 0.36, 1.0) + float3(0.75, 0.70, 0.35) * saturate(heat * 0.9 - 0.25), Electric); light += lit * color * glow / (1.0 + 0.7 * glow) * Bright;\n"
	// What has cooled is smoke: lit by the sun through what lies before it, by the sky it sees, and from within by the flames.
	"    float near = GAS_AT(uvw + float3(Sun.x / Half * 0.5, Sun.y / Half * 0.5, Sun.z / Tall) * cell * 4.0, Mix).y; float sun = exp(-near * near * 2.0 * 2.6 * cell * 7.0) * g.z;\n"
	"    light += lit * Smoke * (0.45 + 1.9 * fold) * (SunLight * sun + SkyLight * (0.25 + 0.75 * g.z)); light += lit * lerp(float3(1.0, 0.36, 0.09), float3(0.45, 0.45, 1.0), Electric) * g.w * g.w * Hot * Hot * Hot * Bright * lerp(0.07, 0.22, Electric);\n"
	"  }\n"
	"  return float4(light, 1.0 - left);\n"
	"}\n"
	// A burning crumb: a point of light drawn out along its way while the shutter was open, white-hot, then orange, then red and out.
	"float4 Cinder(float2 p, float Heat, float Thin) {\n"
	"  float d = p.x * p.x + p.y * p.y; float core = exp(-d * 9.0); float halo = exp(-d * 2.6) * smoothstep(1.0, 0.5, d); float beat = 0.8 + 0.2 * sin(Heat * 61.0);\n"
	"  return float4(Glow(Heat * 1.05) * (core * 9.0 + halo * 0.7) * Heat * (0.35 + 0.65 * Heat) * beat * Thin, 0.0);\n"
	"}\n"
	"float4 Bolt(float2 p, float Width, float Lit, float Cool, float T, float Hue) {\n"
	"  float d = abs(p.x); float beads = 0.35 + 0.65 * Lump(float3(p.y * 1.7, 3.0, 5.0)) * Lump(float3(p.y * 5.0, 9.0, T * 3.0)) * 2.2;\n"
	// White right through, as the eye and every camera sees it, then a thin violet skin of air that glows with it.
	"  float core = smoothstep(0.24, 0.10, d); float skin = exp(-d * d * 14.0); float air = exp(-d * 5.2) * smoothstep(1.0, 0.7, d);\n"
	"  float3 lit = (float3(1.0, 0.97, 1.0) * core * 26.0 + float3(0.62, 0.66, 1.0) * skin * 3.2 + float3(0.36, 0.40, 1.0) * air * 0.75) * Lit;\n"
	// No two alike: blue-white, violet or, through wet air, rosy.
	"  lit *= lerp(lerp(float3(0.86, 0.97, 1.08), float3(1.0, 0.92, 1.08), saturate(Hue * 2.0)), float3(1.12, 0.86, 0.98), saturate(Hue * 2.0 - 1.0));\n"
	// What is left when the current stops: gas that cools from straw to a dull red, breaking up into beads.
	"  float ember = smoothstep(0.20, 0.04, d) * smoothstep(1.0 - Cool, 1.25 - Cool, beads); lit += lerp(float3(1.5, 0.28, 0.12), float3(2.4, 1.5, 1.1), Cool) * ember * Cool * 1.4;\n"
	"  return float4(lit * Width, 0.0);\n"
	"}\n"
	// A look that hurts (docs/design/onlooker.md): p.x -1..1 across, p.y metres from the eye. Kind 0 fire, 1 cold, 2 a shove, 3 rot; ten
	// more and it is the eye itself filling up, p -1..1 both ways. Each streams out of the eye in its own manner.
	"float4 Ray(float2 p, float Bright, float Kind, float T) {\n"
	"  float eye = step(9.5, Kind); float k = Kind - eye * 10.0; float cold = step(0.5, k) * step(k, 1.5); float shove = step(1.5, k) * step(k, 2.5); float rot = step(2.5, k); float fire = 1.0 - cold - shove - rot;\n"
	"  float3 tone = float3(1.0, 0.27, 0.045) * fire + float3(0.20, 0.55, 1.0) * cold + float3(0.50, 0.26, 1.0) * shove + float3(0.30, 0.95, 0.07) * rot;\n"
	"  float3 pale = float3(1.0, 0.86, 0.56) * fire + float3(0.86, 0.97, 1.0) * cold + float3(0.93, 0.86, 1.0) * shove + float3(0.88, 1.0, 0.52) * rot;\n"
	"  float r = length(p); float turn = r * 5.0 - T * 7.0; float iris = Lump(float3(p.x * 6.0 + sin(turn) * 0.4, p.y * 6.0 + cos(turn) * 0.4, T * 3.0 + k * 9.0));\n"
	"  float3 filled = pale * exp(-r * r * 46.0) * 14.0 + tone * (exp(-r * r * 13.0) * 3.0 + exp(-r * r * 3.4) * 0.55 * (0.5 + iris)) * smoothstep(1.0, 0.55, r);\n"
	// The line wanders a little, as anything does that is held by a muscle; rot is two ropes wound round each other.
	"  float at = p.y; float way = (Lump(float3(at * 1.3 - T * 9.0, 2.0, T * 2.0)) - 0.5) * 0.22 * smoothstep(0.1, 1.4, at); float wind = sin(at * 5.2 - T * 13.0) * 0.24 * rot * smoothstep(0.0, 0.9, at); float d = min(abs(p.x - way - wind), abs(p.x - way + wind) + (1.0 - rot) * 9.0);\n"
	"  float run = at * lerp(3.4, 1.9, shove) - T * lerp(17.0, 26.0, shove); float big = Lump(float3(run, p.x * 2.4 + 3.0, k * 7.0)); float fine = Lump(float3(run * 3.1, p.x * 7.0, T * 4.0 + k * 3.0));\n"
	"  float thick = 0.45 + 1.1 * Lump(float3(at * 2.6 - T * 15.0, 6.0, T * 3.0)); float core = smoothstep(0.17, 0.03, d / thick) * (0.6 + 0.8 * fine); float skin = exp(-d * d * 34.0) * (0.45 + 1.1 * big);\n"
	// Flames lick off a hot one, frost hangs and glitters round a cold one, a shove goes out in rings, and rot sheds drops.
	"  float lick = Lump(float3(at * 2.2 - T * 11.0, p.x * 4.5 + sin(at * 3.0) * 0.6, T * 5.0)) * 0.6 + Lump(float3(at * 6.5 - T * 15.0, p.x * 10.0, T * 8.0)) * 0.4; float licks = exp(-d * 3.0) * pow(saturate(lick * 1.9 - 0.45 - d * 0.55), 1.6) * 2.4;\n"
	"  float glitter = pow(saturate(Lump(float3(at * 46.0 - T * 30.0, p.x * 24.0, T * 9.0)) * 1.5 - 0.74), 3.0) * exp(-d * 3.6) * 9.0;\n"
	"  float ring = saturate(sin(at * 8.0 + p.x * p.x * 1.5 - T * 38.0) * 0.5 + 0.5); float rings = (pow(ring, 22.0) * 1.6 + pow(ring, 5.0) * 0.35) * smoothstep(0.98, 0.45, abs(p.x)); float drops = smoothstep(0.62, 0.90, Lump(float3(at * 6.0 - T * 5.0, p.x * 5.0, 4.0))) * exp(-d * 3.0);\n"
	"  float mist = exp(-d * 3.1) * (0.35 + 0.65 * big); float rim = smoothstep(1.0, 0.72, abs(p.x));\n"
	"  float3 line1 = pale * core * (13.0 - 7.0 * shove) + tone * (skin * 3.2 + mist * (0.30 + 0.35 * cold) + licks * 2.4 * fire + rings * 1.5 * shove + drops * 2.6 * rot) + pale * glitter * 3.2 * cold;\n"
	"  return float4(lerp(line1 * rim, filled, eye) * Bright, 0.0);\n"
	"}\n");
