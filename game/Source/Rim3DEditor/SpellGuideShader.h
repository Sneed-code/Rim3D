#pragma once

#include "CoreMinimal.h"

/**
 * What the aim guide of a spell looks like (USpellGuideSubsystem, docs/design/abilities.md), as the code of one material.
 * Everything fine is drawn here; the mesh is only a ribbon along the way it will fly, a sheet over the ground where it comes
 * down and a pane round whoever it will strike. tools/spellguide/preview.js draws the same code in a browser: keep to plain
 * floats, float2/3/4, and one function a line start, or it can't read it.
 *
 * Part 0 the way (P.x metres from the hand, P.y -1..1 across), 1 where it lands (P from -1 to 1), 2 round a person (the same).
 * Look 0 the mind, 1 fire, 2 storm, 3 a plain throw (grenades), 4 frost, 5 a starless maw (the ground only), 6 a blink, 7 a knell, 8 a dimensional door, 9 a shadowbolt. Colours are premultiplied: rgb is added, a is how much of what lies behind goes.
 */
inline const TCHAR* const SpellGuideFunctions = TEXT(
	"float Hash(float2 p) { float3 q = frac(float3(p.x, p.y, p.x) * 0.1031); q += dot(q, float3(q.y, q.z, q.x) + 33.33); return frac((q.x + q.y) * q.z); }\n"
	"float Soft(float2 p) { float2 i = floor(p); float2 f = frac(p); f = f * f * (3.0 - 2.0 * f); return lerp(lerp(Hash(i), Hash(i + float2(1.0, 0.0)), f.x), lerp(Hash(i + float2(0.0, 1.0)), Hash(i + float2(1.0, 1.0)), f.x), f.y); }\n"
	"float Cloud(float2 p) { float s = 0.0; float a = 0.5; for (int i = 0; i < 4; ++i) { s += a * Soft(p); p = float2(p.x * 1.6 + p.y * 1.2, p.y * 1.6 - p.x * 1.2) + 3.7; a *= 0.5; } return s; }\n"
	// How big a pixel is in the piece's own measure: no thread is drawn thinner, or far off they would crumble to dots.
	"float Px;\n"
	"float Grain(float Part, float2 P) { float2 w = fwidth(P); return Part < 0.5 ? w.y * 0.75 : min(w.x, w.y) * 0.8 + max(w.x, w.y) * 0.12; }\n"
	// A thread: a bright core as wide as w and a faint glow round it.
	"float Thread(float d, float w) { d = abs(d) / max(w, Px); return exp(-d * d) + 0.10 / (1.0 + d * d * 0.35); }\n"
	"float Zig(float x, float s) { float i = floor(x); return lerp(Hash(float2(i, s)), Hash(float2(i + 1.0, s)), frac(x)) * 2.0 - 1.0; }\n"
	// The colour of something that hot, 0 to 1: soot red, orange, straw, white.
	"float3 Heat(float t) { return float3(smoothstep(0.02, 0.42, t) * 1.7, smoothstep(0.22, 0.85, t) * 1.05, smoothstep(0.62, 1.15, t) * 0.8); }\n"
	// One nerve of the braid: how far across it runs and (z) whether it passes in front or behind.
	"float2 Nerve(float u, float k, float T, float room) { float s = u * (1.15 + 0.23 * k) + k * 2.39 - T * (1.5 + 0.35 * k); float stray = Soft(float2(u * 1.9 - T * 1.3, k * 7.0)) - 0.5; return float2((sin(s) * (0.42 + 0.09 * k) + stray * 0.8) * room, 0.55 + 0.45 * cos(s)); }\n"
	"float4 MindWay(float u, float v, float share, float T, float Charge) {\n"
	"  float room = lerp(0.95, 0.40, smoothstep(0.0, 0.9, share)) * (0.88 + 0.12 * sin(u * 3.1 - T * 4.0));\n"
	"  float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	"  float3 deep = float3(0.30, 0.10, 1.0); float3 ice = float3(0.78, 0.86, 1.0); float3 rose = float3(0.95, 0.35, 0.85);\n"
	"  for (int i = 0; i < 6; ++i) {\n"
	"    float k = float(i); float2 n = Nerve(u, k, T, room); float w = lerp(0.013, 0.030, n.y);\n"
	"    float d = v - n.x; float on = Thread(d, w) * (0.25 + 0.75 * n.y);\n"
	// Knots of light run down it, each nerve at its own pace; between them it thins to almost nothing.
	"    float run = frac(u * 0.42 - T * (1.05 + 0.13 * k) + Hash(float2(k, 3.0))); float knot = exp(-run * 9.0) * smoothstep(0.0, 0.035, run);\n"
	"    float thin = smoothstep(0.18, 0.62, Soft(float2(u * 4.3 - T * 2.0, k * 11.0 + 2.0)));\n"
	"    c += lerp(deep, k > 3.5 ? rose : ice, 0.25 + 0.75 * knot) * on * (0.42 * thin + 2.3 * knot);\n"
	"    cover += on * (0.42 * thin + 0.6 * knot);\n"
	// Finer hairs that split off a nerve and fray out.
	"    float cell = floor(u * 2.6 - k * 0.37); float in1 = frac(u * 2.6 - k * 0.37); float r = Hash(float2(cell, k + 20.0)) - 0.5;\n"
	"    float hair = v - n.x - r * 1.5 * in1 * in1 * room - 0.05 * (Soft(float2(u * 21.0, k)) - 0.5);\n"
	"    c += lerp(deep, ice, 0.4) * Thread(hair, 0.009) * (1.0 - in1) * (1.0 - in1) * 0.55 * step(0.12, abs(r));\n"
	"  }\n"
	// Dust drawn along between them.
	"  float2 g = float2(u * 7.0 - T * 4.4, v * 6.0); float2 gi = floor(g); float h = Hash(gi); float2 gp = frac(g) - 0.5 - 0.7 * (float2(h, Hash(gi + 9.0)) - 0.5);\n"
	"  float grain = exp(-dot(gp * float2(0.55, 1.0), gp * float2(0.55, 1.0)) * 420.0) * step(0.72, h) * step(abs(v), room);\n"
	"  c += ice * grain * 1.6; cover += grain;\n"
	// The air itself, veined and drifting.
	"  float2 q = float2(u * 1.3 - T * 1.2, v * 1.6); float warp = Cloud(q * 1.7 + 4.0); float veil = Cloud(q + warp * 1.8); float vein = pow(saturate(1.0 - abs(veil - 0.47) * 9.0), 3.0);\n"
	"  float body = exp(-v * v / (room * room) * 2.6);\n"
	"  c += deep * body * (0.12 * veil + 0.34 * vein); cover += body * (0.62 * veil + 0.10 * vein);\n"
	"  return float4(c, saturate(cover * 0.75));\n"
	"}\n"
	"float4 FireWay(float u, float v, float share, float T, float Charge) {\n"
	"  float room = lerp(0.42, 0.95, Charge) * lerp(0.75, 1.0, share);\n"
	"  float2 q = float2(u * 1.7 - T * 2.6, v * 1.5 - 0.35 * T); float warp = Cloud(q * 1.3); float n = Cloud(float2(q.x * 1.6 + warp * 1.4, q.y * 2.1 + warp * 2.0));\n"
	// Tongues that lean back along the way and tear off at the edges, not a filled band.
	"  float edge = abs(v) / room; float hot = saturate((n * 1.75 - 0.42 - edge * edge * 0.75) * 1.7); float tear = smoothstep(0.35, 0.75, Cloud(float2(u * 0.9 - T * 1.1, 8.0)));\n"
	"  hot *= lerp(0.45, 1.0, tear); float3 c = Heat(hot) * hot * 1.5;\n"
	"  float cover = smoothstep(0.05, 0.5, hot) * 0.55;\n"
	// Two hot threads that wind through it.
	"  for (int i = 0; i < 3; ++i) { float k = float(i); float at = room * 0.42 * sin(u * (1.7 + 0.5 * k) - T * 2.6 + k * 2.1) + 0.24 * (Soft(float2(u * 3.4 - T * 3.0, k * 5.0)) - 0.5); float gap = smoothstep(0.30, 0.65, Soft(float2(u * 2.3 - T * 3.3, k * 9.0 + 1.0))); float on = Thread(v - at + 0.03 * (Soft(float2(u * 17.0 - T * 6.0, k)) - 0.5), 0.012) * gap * gap; c += float3(1.5, 0.55, 0.12) * on * 0.8; cover += on * 0.3; }\n"
	// Embers, streaked along the way they go, winking.
	"  for (int j = 0; j < 2; ++j) { float k = float(j); float2 g = float2(u * (4.0 + 2.5 * k) - T * (3.1 + k), v * (4.0 + 2.0 * k) - T * 0.4); float2 gi = floor(g); float h = Hash(gi + k * 17.0); float2 gp = frac(g) - 0.5 - 0.7 * (float2(h, Hash(gi + 5.0)) - 0.5); float on = exp(-dot(gp * float2(0.45, 1.0), gp * float2(0.45, 1.0)) * 330.0) * step(0.62, h) * (0.4 + 0.6 * sin(T * 19.0 + h * 40.0) * sin(T * 7.0 + h * 90.0)); c += float3(2.4, 0.95, 0.25) * max(on, 0.0); }\n"
	// Smoke in the gaps, thin and brown.
	"  float smoke = Cloud(float2(u * 1.1 - T * 1.0, v * 1.8 + 3.0)) * exp(-edge * edge * 1.4) * 0.30; c += float3(0.10, 0.07, 0.05) * smoke; cover += smoke;\n"
	"  return float4(c, saturate(cover));\n"
	"}\n"
	"float4 StormWay(float u, float v, float share, float T, float Charge) {\n"
	"  float beat = floor(T * 13.0); float age = frac(T * 13.0); float room = 0.8; float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	"  float3 blue = float3(0.32, 0.46, 1.0); float3 white = float3(0.92, 0.95, 1.0);\n"
	"  for (int i = 0; i < 4; ++i) {\n"
	"    float k = float(i); float s = beat - k * 3.0 + k * 57.0; s = floor(s / (1.0 + k)) + k * 91.0;\n"
	"    float at = (Zig(u * 0.9, s) * 0.42 + Zig(u * 2.7, s + 5.0) * 0.22 + Zig(u * 8.0, s + 9.0) * 0.085 + Zig(u * 23.0, s + 13.0) * 0.03) * room;\n"
	"    float lit = step(0.25 + 0.12 * k, Hash(float2(s, floor(u * 0.6) + k))) * (1.0 - 0.6 * age); float on = Thread(v - at, k < 0.5 ? 0.020 : 0.010) * lit * (k < 0.5 ? 1.0 : 0.5);\n"
	"    c += lerp(blue, white, saturate(on * 1.3)) * on * (1.3 + Charge); cover += on * 0.5;\n"
	"    float cell = floor(u * 1.8); float in1 = frac(u * 1.8); float r = Hash(float2(cell, s)) - 0.5; float fork = v - at - r * 1.6 * in1 - Zig(u * 15.0, s + 3.0) * 0.06; float f = Thread(fork, 0.009) * (1.0 - in1) * lit * step(0.18, abs(r)); c += blue * f * 1.1; cover += f * 0.3;\n"
	"  }\n"
	"  float2 g = float2(u * 9.0, v * 7.0); float2 gi = floor(g); float h = Hash(gi + beat * 0.37); float2 gp = frac(g) - 0.5; c += white * exp(-dot(gp, gp) * 500.0) * step(0.94, h) * 1.5;\n"
	"  float air = Cloud(float2(u * 1.6 - T * 0.7, v * 2.0)) * exp(-v * v * 4.5); c += blue * air * 0.16; cover += air * 0.24;\n"
	"  return float4(c, saturate(cover));\n"
	"}\n"
	"float4 MindSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float a = atan2(p.y, p.x); float2 d = p / max(r, 0.001); float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	"  float3 deep = float3(0.30, 0.10, 1.0); float3 ice = float3(0.78, 0.86, 1.0); float3 rose = float3(0.95, 0.35, 0.85);\n"
	// The rim: threads that wander in and out and cross, none of them a circle.
	"  for (int i = 0; i < 5; ++i) {\n"
	"    float k = float(i); float way = i == 1 || i == 3 ? -1.0 : 1.0; float turn = a + way * T * (0.35 + 0.1 * k); float2 e = float2(cos(turn), sin(turn));\n"
	"    float at = 0.72 - 0.035 * k + 0.17 * (Cloud(e * (1.6 + 0.5 * k) + k * 9.0 + T * 0.12) - 0.47) + 0.022 * sin(turn * 9.0 + k); float run = frac(turn * 0.15915 * 2.0 + k * 0.3); float knot = exp(-run * 7.0) * smoothstep(0.0, 0.05, run);\n"
	"    float on = Thread(r - at, 0.011 + 0.008 * knot); c += lerp(deep, i == 4 ? rose : ice, 0.3 + 0.7 * knot) * on * (0.25 + 1.5 * knot); cover += on * (0.25 + 0.5 * knot);\n"
	"  }\n"
	// The fibres of an iris, pulled to the middle, forking as they go out.
	"  float2 s = d * 13.0 + float2(3.0, 7.0); float twist = r * 1.3 - T * 0.25; s = float2(s.x * cos(twist) - s.y * sin(twist), s.x * sin(twist) + s.y * cos(twist)); float fine = Soft(s + 0.9 * Soft(d * 4.0 + r * 5.0)); float finer = Soft(s * 2.3 + r * 1.5);\n"
	"  float fibre = pow(saturate(1.0 - abs(fine - 0.5) * 5.0), 4.0) + 0.6 * pow(saturate(1.0 - abs(finer - 0.5) * 5.0), 4.0); float band = smoothstep(0.22, 0.36, r) * smoothstep(0.76, 0.45, r) * round; float draw1 = 0.35 + 0.65 * pow(0.5 + 0.5 * sin(r * 16.0 + T * 5.0 + fine * 5.0), 3.0);\n"
	"  c += lerp(deep, ice, 0.55 * draw1) * fibre * band * draw1 * 0.85; cover += fibre * band * 0.35;\n"
	// Outside it roots creep off over the ground.
	"  float root = pow(saturate(1.0 - abs(Cloud(d * 3.6 + r * 1.1 + 20.0) - 0.47) * 13.0), 3.0) * smoothstep(0.66, 0.74, r) * smoothstep(1.0, 0.72, r); c += deep * root * 1.0; cover += root * 0.25;\n"
	// A dark, still middle with a rim of light.
	"  float pupil = smoothstep(0.27, 0.17, r) * round; cover += pupil * 0.50; c += ice * Thread(r - 0.235 - 0.03 * (Soft(d * 3.0 + T) - 0.5), 0.010) * round * (0.5 + 0.5 * Soft(d * 2.0 - T * 1.5));\n"
	"  float haze = exp(-(r - 0.62) * (r - 0.62) * 26.0) * Cloud(p * 3.0 + T * 0.3); c += deep * haze * 0.30; cover += haze * 0.75;\n"
	"  return float4(c, saturate(cover)) * smoothstep(1.0, 0.86, r);\n"
	"}\n"
	"float4 FireSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float2 d = p / max(r, 0.001); float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	// Earth baked black with fire in the cracks.
	"  float2 q = p * 4.2; float w = Cloud(q * 1.4); float crack = pow(saturate(1.0 - abs(Cloud(q + w * 1.3) - 0.46) * 11.0), 3.0); float inside = smoothstep(0.74, 0.50, r) * round; float pulse = 0.55 + 0.45 * sin(T * 3.0 - r * 9.0 + w * 6.0);\n"
	"  c += Heat(0.35 + 0.65 * crack * pulse) * crack * inside * (0.5 + 0.9 * Charge); cover += inside * (0.42 + 0.25 * w);\n"
	// A wall of small flames round it, licking outward.
	"  float n = Cloud(float2(d.x * 3.4 + 5.0, d.y * 3.4) + d * (r * 2.6 - T * 1.5)); float n2 = Cloud(d * 8.0 + r * 5.0 - T * 2.4); float lick = saturate((n * 0.8 + n2 * 0.75 - 0.36 - abs(r - 0.70) * (r > 0.70 ? 3.0 : 6.5)) * 2.4);\n"
	"  c += Heat(lick) * lick * 1.7; cover += smoothstep(0.0, 0.5, lick) * 0.45;\n"
	"  float2 g = d * 9.0 + p * 6.0 - d * T * 1.6; float2 gi = floor(g); float h = Hash(gi); float2 gp = frac(g) - 0.5; c += float3(2.4, 0.9, 0.22) * exp(-dot(gp, gp) * 160.0) * step(0.86, h) * smoothstep(0.5, 0.75, r) * (0.5 + 0.5 * sin(T * 13.0 + h * 60.0));\n"
	"  return float4(c, saturate(cover)) * smoothstep(1.0, 0.84, r);\n"
	"}\n"
	"float4 StormSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float2 d = p / max(r, 0.001); float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0; float3 blue = float3(0.32, 0.46, 1.0); float3 white = float3(0.92, 0.95, 1.0);\n"
	"  float beat = floor(T * 11.0); float age = frac(T * 11.0);\n"
	// Sparks that creep over the ground to the middle, never twice the same way; the ring closes as it charges.
	"  for (int i = 0; i < 3; ++i) { float k = float(i); float s = floor((beat + k) / (1.0 + k)) * 7.3 + k * 31.0; float2 q = p * (2.1 + 1.3 * k) + s; float x = Cloud(q + 0.35 * Soft(q * 5.0)) - 0.47; float arc = Thread(x, 0.010 + 0.004 * k) * smoothstep(0.98, 0.3, r) * step(0.35, Hash(float2(s, floor(atan2(p.y, p.x) * 1.3)))); c += lerp(blue, white, saturate(arc)) * arc * (1.3 - 0.35 * k) * (1.0 - 0.5 * age); cover += arc * 0.35; }\n"
	"  float ring = lerp(0.80, 0.30, Charge); float a = atan2(p.y, p.x) * 0.15915; float at = ring + 0.05 * Zig(a * 16.0 + 40.0, beat) * smoothstep(0.5, 0.42, abs(a)) + 0.022 * Zig(a * 60.0 + 90.0, beat + 3.0) * smoothstep(0.5, 0.47, abs(a)); float on = Thread(r - at, 0.013) * (0.45 + 0.55 * step(0.3, Hash(float2(floor(a * 12.0), beat)))); c += lerp(blue, white, saturate(on)) * on * 1.7; cover += on * 0.5;\n"
	"  float glow = exp(-r * r * 5.0) * (0.10 + 0.5 * Charge * Charge) * round; c += blue * glow; cover += 0.28 * smoothstep(0.95, 0.2, r) * Cloud(p * 4.0 + 2.0);\n"
	"  return float4(c, saturate(cover)) * smoothstep(1.0, 0.88, r);\n"
	"}\n"
	// A thing thrown by hand or lobbed from a gun, no magic in it: dashes of chalk along the way, rubbed thin here and there.
	"float4 ThrowWay(float u, float v, float share, float T, float Charge) {\n"
	"  float g = u * 2.1 - T * 0.9; float cell = floor(g); float x = frac(g); float along = smoothstep(0.02, 0.10, x) * smoothstep(0.64, 0.52, x);\n"
	"  float grain = Soft(float2(u * 60.0, v * 5.0 + cell)); float rub = Soft(float2(u * 13.0, v * 2.0 + 7.0)); float w = max(0.21 - 0.05 * rub, Px * 1.2); float d = abs(v + 0.05 * (rub - 0.5)) / w;\n"
	"  float core = smoothstep(1.0, 0.55, d) * along; float wear = lerp(1.0, 0.45 + 0.55 * smoothstep(0.18, 0.62, grain), saturate(1.2 - Px * 4.0)); float shade = smoothstep(2.9, 0.7, d) * smoothstep(0.0, 0.08, x) * smoothstep(0.70, 0.52, x);\n"
	"  return float4(float3(1.0, 0.93, 0.80) * core * wear * 1.15, saturate(core * wear * 0.9 + shade * 0.38));\n"
	"}\n"
	// Where it goes off: a ring scuffed onto the ground as wide as the blast reaches, short strokes inward, a small cross in the middle.
	"float4 ThrowSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float a = atan2(p.y, p.x) * 0.15915; float rub = Cloud(p * 6.0 + 3.0); float grain = Soft(p * 90.0); float wear = lerp(1.0, 0.35 + 0.65 * smoothstep(0.2, 0.65, grain), saturate(1.2 - Px * 60.0)) * lerp(0.6, 1.0, smoothstep(0.30, 0.55, rub));\n"
	"  float w = max(0.017, Px * 0.8); float rim = smoothstep(w * 1.6, w * 0.6, abs(r - 0.90 - 0.012 * (rub - 0.47)));\n"
	"  float turn = frac(a * 24.0 + T * 0.10) - 0.5; float stroke = smoothstep(max(0.013, Px * 0.7) * 1.5, max(0.013, Px * 0.7) * 0.5, abs(turn) * r * 0.2618) * smoothstep(0.77, 0.79, r) * smoothstep(0.86, 0.84, r) * round;\n"
	"  float bar = max(0.012, Px * 0.7); float mid = max(smoothstep(bar * 1.5, bar * 0.5, abs(p.x)) * step(abs(p.y), 0.09), smoothstep(bar * 1.5, bar * 0.5, abs(p.y)) * step(abs(p.x), 0.09)) * round;\n"
	"  float on = max(rim, max(stroke * 0.8, mid)) * wear; float dark = 0.30 * smoothstep(w * 6.0, w, abs(r - 0.90)) + 0.10 * smoothstep(0.90, 0.80, r) * (0.7 + 0.6 * rub) * round;\n"
	"  return float4(float3(1.0, 0.93, 0.80) * on * 1.05, saturate(on * 0.85 + dark)) * smoothstep(1.0, 0.98, r);\n"
	"}\n"
	// Frostbolt: a straight, still line of rime. Needles stand off it aslant, all pointing the way it will go; cold breath sinks from it.
	"float4 FrostWay(float u, float v, float share, float T, float Charge) {\n"
	"  float3 deep = float3(0.10, 0.42, 0.85); float3 ice = float3(0.80, 0.95, 1.0); float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0; float room = lerp(0.35, 0.85, Charge);\n"
	"  float core = Thread(v + 0.02 * (Soft(float2(u * 24.0, 1.0)) - 0.5), 0.022); float run = frac(u * 0.30 - T * 1.7); float lit = 0.40 + 1.4 * exp(-run * 6.0) * smoothstep(0.0, 0.03, run); c += lerp(deep, ice, 0.75) * core * lit; cover += core * 0.6;\n"
	"  for (int i = 0; i < 3; ++i) {\n"
	"    float k = float(i); float many = 3.4 + 2.3 * k; float side = v < 0.0 ? 1.0 : 2.0; float g = u * many + abs(v) * many * (1.1 + 0.3 * k) + k * 0.37 + side * 0.5; float cell = floor(g); float h = Hash(float2(cell, k * 7.0 + side));\n"
	"    float long1 = room * (0.25 + 0.75 * h) * (0.55 + 0.45 * Charge); float in1 = abs(v) / max(long1, 0.01); float w = 0.05 * (1.0 - in1); float on = Thread((frac(g) - 0.5) / many * 1.6, max(w * 0.35, 0.004)) * smoothstep(1.0, 0.75, in1) * step(0.25, h);\n"
	"    c += lerp(ice, deep, in1) * on * (0.55 + 0.7 * lit * (1.0 - in1)); cover += on * 0.35;\n"
	"  }\n"
	"  float2 g2 = float2(u * 9.0 - T * 1.5, v * 7.0); float2 gi = floor(g2); float h2 = Hash(gi); float2 gp = frac(g2) - 0.5 - 0.6 * (float2(h2, Hash(gi + 5.0)) - 0.5); c += ice * exp(-dot(gp, gp) * 420.0) * step(0.82, h2) * (0.5 + 0.5 * sin(T * 6.0 + h2 * 80.0)) * 1.6;\n"
	"  float mist = Cloud(float2(u * 1.2 - T * 0.5, v * 1.9 + 3.0)) * exp(-v * v * 3.4); c += deep * mist * 0.20; cover += mist * 0.30;\n"
	"  return float4(c, saturate(cover));\n"
	"}\n"
	"float4 FrostSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float a = atan2(p.y, p.x) * 0.15915; float2 d = p / max(r, 0.001); float3 deep = float3(0.10, 0.42, 0.85); float3 ice = float3(0.80, 0.95, 1.0); float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	// Rime that has grown over the ground from the middle: feathers, thicker the more it is charged.
	"  for (int i = 0; i < 2; ++i) { float k = float(i); float g = (a + 0.5) * (6.0 + 6.0 * k) + 0.25 * k + 0.05 * sin(T * 0.4); float x = frac(g) - 0.5; float way = r * (0.78 - 0.18 * k); float at = x * 6.2832 * r / (6.0 + 6.0 * k); float ends = lerp(0.62, 0.86, Charge) * (0.8 + 0.2 * Hash(float2(floor(g), k))); float spine = Thread(at, 0.010) * smoothstep(ends, ends - 0.12, r) * smoothstep(0.03, 0.09, r); float barb = frac(r * 15.0 - abs(at) * 15.0) - 0.5; float feather = Thread(barb * 0.066, 0.007) * smoothstep(0.17 * way + 0.02, 0.0, abs(at)) * smoothstep(ends, ends - 0.2, r); c += lerp(deep, ice, 0.7) * (spine * 1.1 + feather * 0.65); cover += spine * 0.5 + feather * 0.35; }\n"
	"  c *= lerp(0.0, 1.0, round); cover *= round; float n = Cloud(d * 5.0 + r * 3.0); float at2 = 0.88 + 0.05 * (n - 0.47); float rim = Thread(r - at2, 0.012); c += ice * rim * 0.9; cover += rim * 0.5;\n"
	"  float frost = Cloud(p * 9.0 + 4.0) * smoothstep(0.95, 0.25, r) * round; c += deep * frost * 0.22; cover += frost * 0.35;\n"
	"  return float4(c, saturate(cover)) * smoothstep(1.0, 0.94, r);\n"
	"}\n"
	// A starless maw: the light goes out of the ground there, in arms that grope round and out; a thin cold rim shows how far.
	"float4 MawSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float2 d = p / max(r, 0.001); float twist = r * 2.6 - T * 0.45; float2 s = float2(d.x * cos(twist) - d.y * sin(twist), d.x * sin(twist) + d.y * cos(twist)); float w = Cloud(s * 1.7 + 3.0 + r); float arm = Cloud(s * 2.6 + float2(w, r * 1.4 - T * 0.2) * 1.6);\n"
	"  float reach = 0.78 + 0.34 * (arm - 0.47); float dark = smoothstep(reach + 0.10, reach - 0.22, r) * (0.62 + 0.5 * arm); float vein = pow(saturate(1.0 - abs(arm - 0.47) * 10.0), 3.0) * smoothstep(0.95, 0.5, r) * smoothstep(0.05, 0.3, r);\n"
	"  float3 c = float3(0.10, 0.12, 0.32) * vein * 0.9; float rim = Thread(r - 0.95 - 0.02 * (Cloud(d * 6.0 + T * 0.2) - 0.47), 0.008); c += float3(0.42, 0.55, 0.95) * rim * 0.9;\n"
	"  return float4(c, saturate(dark * 0.92 + rim * 0.4)) * smoothstep(1.0, 0.97, r);\n"
	"}\n"
	// Blink: threads of light that run ahead over the floor the way feet would go.
	"float4 BlinkWay(float u, float v, float share, float T, float Charge) {\n"
	"  float3 lilac = float3(0.62, 0.40, 1.0); float3 sky = float3(0.32, 0.70, 1.0); float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	"  for (int i = 0; i < 5; ++i) { float k = float(i); float at = 0.62 * (Soft(float2(u * 0.7 - T * 0.5, k * 13.0)) - 0.5) + 0.26 * (Soft(float2(u * 2.3 - T * 1.1, k * 7.0)) - 0.5) + (k - 2.0) * 0.13; float run = frac(u * 0.16 - T * (0.9 + 0.11 * k) + Hash(float2(k, 5.0))); float lit = exp(-run * 5.0) * smoothstep(0.0, 0.04, run); float on = Thread(v - at, 0.012 + 0.012 * lit); c += lerp(lilac, sky, frac(k * 0.37)) * on * (0.16 + 2.2 * lit); cover += on * (0.12 + 0.5 * lit); }\n"
	"  float2 g = float2(u * 6.0 - T * 5.0, v * 6.0); float2 gi = floor(g); float h = Hash(gi); float2 gp = frac(g) - 0.5 - 0.6 * (float2(h, Hash(gi + 5.0)) - 0.5); c += float3(0.9, 0.85, 1.0) * exp(-dot(gp * float2(0.5, 1.0), gp * float2(0.5, 1.0)) * 360.0) * step(0.80, h) * 1.5;\n"
	"  return float4(c, saturate(cover * 0.8));\n"
	"}\n"
	"float4 BlinkSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float a = atan2(p.y, p.x); float2 d = p / max(r, 0.001); float3 lilac = float3(0.62, 0.40, 1.0); float3 sky = float3(0.32, 0.70, 1.0); float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	// Threads drawn in from all round to the two places where feet will stand.
	"  for (int i = 0; i < 4; ++i) { float k = float(i); float turn = a + r * (1.8 + 0.4 * k) - T * (1.3 + 0.2 * k); float2 e = float2(cos(turn), sin(turn)); float x = Soft(e * (3.0 + 1.6 * k) + k * 11.0) - 0.5; float on = Thread(x * r, 0.012) * smoothstep(0.98, 0.7, r) * smoothstep(0.10, 0.28, r); float run = 0.35 + 0.65 * pow(0.5 + 0.5 * sin(r * 11.0 + T * 7.0 + k * 1.9), 4.0); c += lerp(lilac, sky, k / 3.0) * on * run * 0.95; cover += on * run * 0.35; }\n"
	"  float rim = Thread(r - 0.90 - 0.03 * (Cloud(d * 3.0 + T * 0.4) - 0.47), 0.012); c += lerp(lilac, sky, 0.5 + 0.5 * d.x) * rim * 0.9; cover += rim * 0.4;\n"
	"  float feet = (exp(-dot((p - float2(0.0, 0.13)) * float2(4.2, 9.5), (p - float2(0.0, 0.13)) * float2(4.2, 9.5))) + exp(-dot((p + float2(0.0, 0.13)) * float2(4.2, 9.5), (p + float2(0.0, 0.13)) * float2(4.2, 9.5)))) * round; c += float3(0.80, 0.74, 1.0) * feet * (0.8 + 0.2 * sin(T * 5.0)); cover += feet * 0.5;\n"
	"  return float4(c, saturate(cover)) * smoothstep(1.0, 0.96, r);\n"
	"}\n"
	// Knell: nothing burns; the air trembles in bows that run on along the way, like the wall of a struck bell.
	"float4 KnellWay(float u, float v, float share, float T, float Charge) {\n"
	"  float3 sea = float3(0.14, 1.0, 0.50); float3 pale = float3(0.82, 1.0, 0.91); float bend = u + v * v * 0.30; float g = bend * 1.25 - T * 2.6; float cell = floor(g); float x = frac(g) - 0.5; float room = 0.55 + 0.25 * Hash(float2(cell, 2.0)); float in1 = smoothstep(room, room - 0.35, abs(v)); float rub = Soft(float2(v * 9.0, cell * 3.0));\n"
	"  float bow = Thread(x * 0.8, 0.018) * in1 * (0.45 + 0.8 * rub); float after = (Thread(x * 0.8 + 0.09, 0.012) * 0.4 + Thread(x * 0.8 + 0.17, 0.010) * 0.2) * in1; float mid = Thread(v + 0.03 * (Soft(float2(u * 6.0 - T * 8.0, 4.0)) - 0.5), 0.014) * 0.45;\n"
	"  float3 c = lerp(sea, pale, saturate(bow)) * (bow + after) + sea * mid; return float4(c, saturate((bow + after) * 0.45 + mid * 0.3));\n"
	"}\n"
	"float4 KnellSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float a = atan2(p.y, p.x); float2 d = p / max(r, 0.001); float3 sea = float3(0.14, 1.0, 0.50); float3 pale = float3(0.82, 1.0, 0.91); float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	// Rings that ring: each with its own number of nodes, trembling where it is free and still at them.
	"  for (int i = 0; i < 3; ++i) { float k = float(i); float at = 0.84 - 0.13 * k + 0.022 * sin(a * (4.0 + 2.0 * k) + k) * sin(T * (21.0 + 7.0 * k)); float on = Thread(r - at, 0.014 - 0.003 * k) * (0.45 + 0.75 * Soft(d * 5.0 + k * 9.0)); c += lerp(sea, pale, 0.3) * on * (1.1 - 0.3 * k); cover += on * 0.45; }\n"
	"  float haze = exp(-(r - 0.72) * (r - 0.72) * 40.0) * Cloud(p * 5.0 - d * T); c += sea * haze * 0.25; cover += haze * 0.25;\n"
	"  return float4(c, saturate(cover)) * smoothstep(1.0, 0.94, r);\n"
	"}\n"
	// Dimensional door: a cord laid of three strands that runs off to where it will open, with a loop drawn tight at every metre, a bigger one
	// at every fifth and a double one at every tenth, so the way can be counted.
	"float3 DoorTint(float x) { return lerp(float3(0.30, 0.62, 1.0), float3(0.70, 0.90, 1.0), saturate(x)) + float3(0.30, -0.10, 0.10) * (0.5 + 0.5 * sin(x * 7.0)) * 0.6; }\n"
	"float DoorLoop(float u, float v, float step1, float tall, float thin) { float near = floor(u / step1 + 0.5) * step1; float on = near > 0.5 ? 1.0 : 0.0; float x = (u - near) / tall; float r = length(float2(x * 2.6, v / tall)); return Thread((r - 0.86) * tall, thin) * smoothstep(1.35, 1.0, r) * on; }\n"
	"float4 DoorWay(float u, float v, float share, float T, float Charge) {\n"
	"  float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	"  for (int i = 0; i < 3; ++i) { float k = float(i); float s = u * 3.6 + k * 2.0944 - T * 1.6; float at = sin(s) * (0.15 + 0.03 * sin(u * 0.7 + T)); float front = 0.5 + 0.5 * cos(s); float run = frac(u * 0.11 - T * (0.75 + 0.09 * k) + Hash(float2(k, 6.0))); float lit = exp(-run * 6.0) * smoothstep(0.0, 0.03, run); float fibre = 0.65 + 0.7 * Soft(float2(u * 17.0 + s * 2.0, (v - at) * 40.0 + k * 9.0)); float on = Thread(v - at, 0.022 + 0.018 * front) * (0.30 + 0.70 * front) * fibre; c += DoorTint(frac(s * 0.16 + k * 0.3)) * on * (0.62 + 2.4 * lit); cover += on * (0.35 + 0.4 * lit); }\n"
	// Loose ends that fray off the cord and are drawn along.
	"  for (int j = 0; j < 2; ++j) { float k = float(j); float g = u * 1.7 - T * 0.9 + k * 0.5; float cell = floor(g); float in1 = frac(g); float side = Hash(float2(cell, k + 31.0)) - 0.5; float at = side * 1.5 * in1 * in1 + 0.08 * (Soft(float2(u * 9.0, k + cell)) - 0.5); float on = Thread(v - at, 0.010) * (1.0 - in1) * smoothstep(0.0, 0.15, in1) * step(0.10, abs(side)); c += DoorTint(0.7) * on * 0.55; cover += on * 0.2; }\n"
	"  float loops = DoorLoop(u, v, 1.0, 0.30, 0.018) * 0.75 + DoorLoop(u, v, 5.0, 0.56, 0.022) * 1.2 + DoorLoop(u, v, 10.0, 0.82, 0.026) * 1.5; float glint = 0.75 + 0.5 * Soft(float2(v * 9.0, floor(u + 0.5) * 3.0 + T * 2.0)); c += float3(0.80, 0.93, 1.0) * loops * glint; cover += loops * 0.5;\n"
	"  float2 g2 = float2(u * 5.0 - T * 3.4, v * 5.0); float2 gi = floor(g2); float h = Hash(gi); float2 gp = frac(g2) - 0.5 - 0.6 * (float2(h, Hash(gi + 5.0)) - 0.5); c += float3(0.85, 0.94, 1.0) * exp(-dot(gp * float2(0.5, 1.0), gp * float2(0.5, 1.0)) * 380.0) * step(0.80, h) * 1.5;\n"
	"  float air = Cloud(float2(u * 0.9 - T * 0.6, v * 1.7)) * exp(-v * v * 5.0); c += float3(0.10, 0.26, 0.60) * air * 0.35; cover += air * 0.25;\n"
	"  return float4(c, saturate(cover * 0.8));\n"
	"}\n"
	"float4 DoorSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float a = atan2(p.y, p.x); float2 d = p / max(r, 0.001); float3 c = float3(0.0, 0.0, 0.0); float cover = 0.0;\n"
	// In the air: the edge the ball will have, of threads that run round it. On the ground: only where it hangs over.
	"  for (int i = 0; i < 5; ++i) { float k = float(i); float turn = k > 2.5 ? -1.0 : 1.0; float2 e = float2(cos(a - T * turn * (0.5 + 0.12 * k)), sin(a - T * turn * (0.5 + 0.12 * k))); float at = 0.88 + 0.075 * (Soft(e * (1.6 + 0.5 * k) + k * 7.0) - 0.5) + 0.02 * (Soft(e * 7.0 + k * 3.0) - 0.5); float run = pow(0.5 + 0.5 * dot(e, float2(cos(k * 1.9), sin(k * 1.9))), 6.0); float on = Thread(r - at, 0.008 + 0.006 * run); c += DoorTint(frac(k * 0.31 + 0.2 * e.x)) * on * (0.40 + 1.7 * run); cover += on * (0.20 + 0.3 * run); }\n"
	"  float film = smoothstep(0.55, 0.88, r) * smoothstep(0.90, 0.86, r); float swirl = Cloud(d * 2.6 + float2(r * 5.0 - T * 0.4, T * 0.2)); c += DoorTint(swirl) * film * swirl * 0.40; cover += film * swirl * 0.25;\n"
	"  float cut = Thread(p.x, 0.010) * smoothstep(0.30, 0.10, abs(p.y)) + Thread(p.y, 0.010) * smoothstep(0.30, 0.10, abs(p.x)); c += float3(0.75, 0.9, 1.0) * cut * 0.5 * round; cover += cut * 0.3 * round;\n"
	"  return float4(c, saturate(cover)) * smoothstep(1.0, 0.95, r) * lerp(1.0, 0.65, round);\n"
	"}\n"
	// Shadowbolt: ink drawn out along the way, torn to threads at its edges, with violet light in its cracks that runs ahead.
	"float4 ShadowWay(float u, float v, float share, float T, float Charge) {\n"
	"  float3 violet = float3(0.42, 0.15, 1.0); float3 c = float3(0.0, 0.0, 0.0); float2 q = float2(u * 0.9 - T * 1.5, v * 2.6); float w = Cloud(q + 3.0); float ink = Cloud(q * float2(1.7, 1.3) + w * 1.3 - float2(T * 0.8, 0.0)); float room = 0.30 + 0.22 * Charge;\n"
	"  float body = smoothstep(room + 0.16, room - 0.22, abs(v) + (ink - 0.47) * 0.75); float cover = body * (0.62 + 0.4 * w);\n"
	"  float run = frac(u * 0.22 - T * 1.35); float lit = 0.30 + 1.9 * exp(-run * 5.5) * smoothstep(0.0, 0.03, run); float crack = pow(saturate(1.0 - abs(ink - 0.47) * 13.0), 3.0) * smoothstep(room, 0.0, abs(v)); c += violet * crack * lit * 0.95;\n"
	"  float mid = Thread(v + 0.07 * (Soft(float2(u * 3.0 - T * 4.0, 2.0)) - 0.5) + 0.03 * (Soft(float2(u * 11.0 - T * 9.0, 5.0)) - 0.5), 0.014); c += lerp(violet, float3(0.80, 0.68, 1.0), 0.55) * mid * lit * 0.85; cover += mid * 0.3;\n"
	"  for (int i = 0; i < 3; ++i) { float k = float(i); float g = u * (1.1 + 0.3 * k) - T * (1.2 + 0.2 * k) + k * 0.4; float cell = floor(g); float x = frac(g); float side = Hash(float2(cell, k + 11.0)) - 0.5; float at = side * (0.35 + 1.3 * (1.0 - x) * (1.0 - x)) + 0.10 * (Soft(float2(u * 6.0, k * 5.0 + cell)) - 0.5); float on = Thread(v - at, 0.020) * smoothstep(0.0, 0.3, x) * smoothstep(1.0, 0.7, x); cover += on * 0.55; }\n"
	"  return float4(c, saturate(cover));\n"
	"}\n"
	"float4 ShadowSeal(float2 p, float T, float Charge, float round) {\n"
	"  float r = length(p); float2 d = p / max(r, 0.001); float3 violet = float3(0.42, 0.15, 1.0); float w = Cloud(p * 2.3 + float2(T * 0.16, 3.0)); float arm = Cloud(d * 2.7 + float2(w * 1.5, r * 1.6 - T * 0.3)); float reach = lerp(0.60, 0.74, Charge) + 0.52 * (arm - 0.47);\n"
	"  float dark = smoothstep(reach + 0.05, reach - 0.20, r) * (0.60 + 0.45 * w) * lerp(0.35 * smoothstep(0.35, 0.60, r), 1.0, round);\n"
	"  float crack = pow(saturate(1.0 - abs(Cloud(p * 3.6 + w * 1.6) - 0.47) * 12.0), 3.0) * smoothstep(reach, reach - 0.35, r) * smoothstep(0.02, 0.2, r); float3 c = violet * crack * round * (0.45 + 0.6 * (0.5 + 0.5 * sin(T * 4.0 - r * 10.0))) * 0.9;\n"
	"  float rim = Thread(r - 0.92 - 0.035 * (Cloud(d * 5.0 + T * 0.25) - 0.47), 0.011) * (0.35 + 0.65 * Soft(d * 4.0 - T * 0.8)); c += lerp(violet, float3(0.8, 0.7, 1.0), 0.35) * rim * 1.0; float spot = exp(-r * r * 260.0) * round; c += float3(0.7, 0.55, 1.0) * spot;\n"
	"  return float4(c, saturate(dark + rim * 0.45)) * smoothstep(1.0, 0.95, r);\n"
	"}\n"
	"float4 Draw(float Part, float Look, float2 P, float Share, float T, float Charge, float Reach, float Fade) {\n"
	"  float4 o = float4(0.0, 0.0, 0.0, 0.0);\n"
	"  if (Part < 0.5) { float v = P.y; if (Look < 0.5) { o = MindWay(P.x, v, Share, T, Charge); } else if (Look < 1.5) { o = FireWay(P.x, v, Share, T, Charge); } else if (Look < 2.5) { o = StormWay(P.x, v, Share, T, Charge); } else if (Look < 3.5) { o = ThrowWay(P.x, v, Share, T, Charge); } else if (Look < 5.5) { o = FrostWay(P.x, v, Share, T, Charge); } else if (Look < 6.5) { o = BlinkWay(P.x, v, Share, T, Charge); } else if (Look < 7.5) { o = KnellWay(P.x, v, Share, T, Charge); } else if (Look < 8.5) { o = DoorWay(P.x, v, Share, T, Charge); } else { o = ShadowWay(P.x, v, Share, T, Charge); }\n"
	"    o *= smoothstep(1.0, 0.72, abs(v)) * smoothstep(0.0, 0.7, P.x) * lerp(0.55, 1.0, Share) * smoothstep(1.0, 0.93, Share + 0.05 * abs(v)); }\n"
	"  else { float round = Part < 1.5 ? 1.0 : 0.0; if (Look < 0.5) { o = MindSeal(P, T, Charge, round); } else if (Look < 1.5) { o = FireSeal(P, T, Charge, round); } else if (Look < 2.5) { o = StormSeal(P, T, Charge, round); } else if (Look < 3.5) { o = ThrowSeal(P, T, Charge, round); } else if (Look < 4.5) { o = FrostSeal(P, T, Charge, round); } else if (Look < 5.5) { o = MawSeal(P, T, Charge, round); } else if (Look < 6.5) { o = BlinkSeal(P, T, Charge, round); } else if (Look < 7.5) { o = KnellSeal(P, T, Charge, round); } else if (Look < 8.5) { o = DoorSeal(P, T, Charge, round); } else { o = ShadowSeal(P, T, Charge, round); } }\n"
	// Out of reach: the colour goes out of it and it gutters.
	"  float grey = dot(o.xyz, float3(0.3, 0.5, 0.2)); float3 dead = grey * float3(1.0, 0.22, 0.16); o.xyz = lerp(dead * (0.45 + 0.3 * Soft(float2(T * 9.0, 1.0))), o.xyz, Reach);\n"
	"  return o * Fade;\n"
	"}\n");
