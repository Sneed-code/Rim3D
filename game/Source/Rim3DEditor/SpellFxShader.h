#pragma once

#include "CoreMinimal.h"

/**
 * What the spells themselves look like (USpellSubsystem, ULightningBoltSubsystem; docs/design/abilities.md "Spells"), as the code
 * of two materials: a ball of living fire, marched through step by step inside a sphere, and the channel of a lightning bolt on
 * strips that face the eye. tools/spellfx/preview.js draws the same code in a browser: keep to plain floats, float2/3/4, and one
 * function a line start, or it can't read it.
 *
 * Fire(eye, look, stop, clock, power, drift, seed): everything in fire's own radii, its middle at 0. drift is where its flames
 * stream to, and how hard. Bolt(p, width, lit, cooling, clock): p.x -1..1 across, p.y metres along. Colours are premultiplied.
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
	"float4 Bolt(float2 p, float Width, float Lit, float Cool, float T) {\n"
	"  float d = abs(p.x); float beads = 0.35 + 0.65 * Lump(float3(p.y * 1.7, 3.0, 5.0)) * Lump(float3(p.y * 5.0, 9.0, T * 3.0)) * 2.2;\n"
	// White right through, as the eye and every camera sees it, then a thin violet skin of air that glows with it.
	"  float core = smoothstep(0.24, 0.10, d); float skin = exp(-d * d * 14.0); float air = exp(-d * 5.2) * smoothstep(1.0, 0.7, d);\n"
	"  float3 lit = (float3(1.0, 0.97, 1.0) * core * 26.0 + float3(0.62, 0.66, 1.0) * skin * 3.2 + float3(0.36, 0.40, 1.0) * air * 0.75) * Lit;\n"
	// What is left when the current stops: gas that cools from straw to a dull red, breaking up into beads.
	"  float ember = smoothstep(0.20, 0.04, d) * smoothstep(1.0 - Cool, 1.25 - Cool, beads); lit += lerp(float3(1.5, 0.28, 0.12), float3(2.4, 1.5, 1.1), Cool) * ember * Cool * 1.4;\n"
	"  return float4(lit * Width, 0.0);\n"
	"}\n");
