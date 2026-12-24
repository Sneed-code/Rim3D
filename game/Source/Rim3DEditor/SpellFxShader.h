#pragma once

#include "CoreMinimal.h"

/**
 * What the spells themselves look like (USpellSubsystem, ULightningBoltSubsystem; docs/design/abilities.md "Spells"), as the code
 * of a few materials: a ball of living fire, marched through step by step inside a sphere, the channel of a lightning bolt on
 * strips that face the eye. tools/spellfx/preview.js draws the same code in a browser: keep to plain floats, float2/3/4, and one
 * function a line start, or it can't read it.
 *
 * Fire(eye, look, stop, clock, power, drift, seed): everything in fire's own radii, its middle at 0. drift is where its flames
 * stream to, and how hard. Bolt(p, width, lit, cooling, clock, hue): p.x -1..1 across, p.y metres along. Column: the same places.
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
	// The air over a spot lightning is being called down on: a faint shaft, brightest at its foot, with threads of light running up it.
	"float4 Column(float2 p, float Lit, float Near, float T) {\n"
	"  float d = abs(p.x); float up = p.y; float wave = (Lump(float3(up * 0.45, T * 1.6, 3.0)) - 0.5) * 0.7; float thin = 0.0;\n"
	"  for (int i = 0; i < 5; ++i) {\n"
	"    float k = float(i); float go = (Lump(float3(up * (0.7 + k * 0.23) - T * (5.0 + k * 1.7), k * 9.1, T * 0.9)) - 0.5) * 1.5 + (Lump(float3(up * 3.1 - T * 9.0, k * 5.3, 7.0)) - 0.5) * 0.35;\n"
	"    float gap = abs(p.x - go * (0.35 + 0.65 * Near) - wave * 0.3); float beat = smoothstep(0.66 - 0.32 * Near, 0.84 - 0.06 * Near, Lump(float3(T * 7.0, k * 13.0, up * 0.35 - T * 4.0)));\n"
	"    thin += exp(-gap * gap * 1600.0) * beat * 2.4 + exp(-gap * gap * 90.0) * beat * 0.30;\n"
	"  }\n"
	"  float air = exp(-d * d * 5.0) * smoothstep(1.0, 0.6, d) * (0.45 + 0.55 * Lump(float3(p.x * 2.0, up * 0.8 - T * 3.0, T)));\n"
	"  float3 lit = float3(0.42, 0.40, 1.0) * air * (0.10 + 0.34 * Near * Near) + float3(0.72, 0.70, 1.0) * thin * (0.10 + 0.75 * Near * Near) * smoothstep(1.0, 0.7, d);\n"
	"  return float4(lit * Lit * exp(-up * 0.055), 0.0);\n"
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
	"}\n");
