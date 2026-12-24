#pragma once

#include "CoreMinimal.h"

/**
 * What the aim guide of a spell looks like (USpellGuideSubsystem, docs/design/abilities.md), as the code of one material.
 * Everything fine is drawn here; the mesh is only a ribbon along the way it will fly, a sheet over the ground where it comes
 * down and a pane round whoever it will strike. tools/spellguide/preview.js draws the same code in a browser: keep to plain
 * floats, float2/3/4, and one function a line start, or it can't read it.
 *
 * Part 0 the way (P.x metres from the hand, P.y -1..1 across), 1 where it lands (P from -1 to 1), 2 round a person (the same).
 * Look 0 the mind, 1 fire, 2 storm, 3 a plain throw (grenades). Colours are premultiplied: rgb is added, a is how much of what lies behind goes.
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
	"float4 Draw(float Part, float Look, float2 P, float Share, float T, float Charge, float Reach, float Fade) {\n"
	"  float4 o = float4(0.0, 0.0, 0.0, 0.0);\n"
	"  if (Part < 0.5) { float v = P.y; if (Look < 0.5) { o = MindWay(P.x, v, Share, T, Charge); } else if (Look < 1.5) { o = FireWay(P.x, v, Share, T, Charge); } else if (Look < 2.5) { o = StormWay(P.x, v, Share, T, Charge); } else { o = ThrowWay(P.x, v, Share, T, Charge); }\n"
	"    o *= smoothstep(1.0, 0.72, abs(v)) * smoothstep(0.0, 0.7, P.x) * lerp(0.55, 1.0, Share) * smoothstep(1.0, 0.93, Share + 0.05 * abs(v)); }\n"
	"  else { float round = Part < 1.5 ? 1.0 : 0.0; if (Look < 0.5) { o = MindSeal(P, T, Charge, round); } else if (Look < 1.5) { o = FireSeal(P, T, Charge, round); } else if (Look < 2.5) { o = StormSeal(P, T, Charge, round); } else { o = ThrowSeal(P, T, Charge, round); } }\n"
	// Out of reach: the colour goes out of it and it gutters.
	"  float grey = dot(o.xyz, float3(0.3, 0.5, 0.2)); float3 dead = grey * float3(1.0, 0.22, 0.16); o.xyz = lerp(dead * (0.45 + 0.3 * Soft(float2(T * 9.0, 1.0))), o.xyz, Reach);\n"
	"  return o * Fade;\n"
	"}\n");
