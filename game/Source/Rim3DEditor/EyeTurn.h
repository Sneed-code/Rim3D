#pragma once

#include "CoreMinimal.h"

/**
 * How an eye turns inside its lids (docs/design/eyes.md). tools/makehuman/eye_turn.py is the same maths, with the why: change
 * both.
 *
 * The eyeball's mesh never moves, so it cannot come through a lid at any angle. MakeHuman's clear shell round the ball is drawn
 * in to the ball's size and is the eye one sees; each spot on it works out which spot of a turned eye is there now.
 *
 * Shader code for Custom nodes: a struct with the functions, `T`. Side is 1 for the person's left eye, -1 for the right one.
 * Gaze is the material's vector parameter EyeTurnGaze: yaw to the person's right, pitch up, how far each eye turns in towards the
 * nose (all radians), and how far fear has opened the pupil (0 to 1).
 */
inline const TCHAR* const EyeTurnGaze = TEXT("Gaze");

inline const TCHAR* const EyeTurnCode = TEXT(
	"struct FEyeTurn {\n"
	"  float ease(float x, float a, float b, float p, float q) { return lerp(p, q, saturate((x - a) / (b - a))); }\n"
	// The shell's rings by how far out in the texture: how far round the ball (radians), and that per unit of texture.
	"  float2 ring(float r) {\n"
	"    static const float R[10] = {0.0, 0.0029, 0.0070, 0.0127, 0.0190, 0.0269, 0.0362, 0.0452, 0.0520, 0.0564};\n"
	"    static const float A[10] = {0.0, 0.0550, 0.1309, 0.2199, 0.3403, 0.6842, 1.0821, 1.4835, 1.7802, 1.9844};\n"
	"    int i = 0; [unroll] for (int j = 1; j < 9; ++j) { i = r >= R[j] ? j : i; }\n"
	"    float slope = (A[i + 1] - A[i]) / (R[i + 1] - R[i]); return float2(A[i] + (min(r, R[9]) - R[i]) * slope, slope);\n"
	"  }\n"
	"  float lean(float r) {\n"  // how the shell's own normal leans out there
	"    if (r < 0.0127) return r < 0.0070 ? ease(r, 0.0, 0.0070, 0.0, 0.1484) : ease(r, 0.0070, 0.0127, 0.1484, 0.2618);\n"
	"    if (r < 0.0269) return r < 0.0190 ? ease(r, 0.0127, 0.0190, 0.2618, 0.2880) : ease(r, 0.0190, 0.0269, 0.2880, 0.0087);\n"
	"    return r < 0.0520 ? ease(r, 0.0269, 0.0520, 0.0087, -0.0297) : ease(r, 0.0520, 0.0564, -0.0297, -0.1606);\n"
	"  }\n"
	"  float painted(float a) {\n"  // how far out the painted eye's texture is at this angle from its middle
	"    static const float A[10] = {0.0, 0.0908, 0.1780, 0.3002, 0.3962, 0.5864, 0.7889, 1.0647, 1.5237, 1.9635};\n"
	"    static const float R[10] = {0.0, 0.020, 0.041, 0.076, 0.106, 0.161, 0.199, 0.233, 0.254, 0.280};\n"
	"    int i = 0; [unroll] for (int j = 1; j < 9; ++j) { i = a >= A[j] ? j : i; }\n"
	"    return ease(a, A[i], A[i + 1], R[i], R[i + 1]);\n"
	"  }\n"
	"  float2 flat(float2 d, float Side) { float c = 0.99182; float s = 0.12765 * Side; return float2(d.x * c - d.y * s, -d.x * s - d.y * c); }\n"
	"  float2 middle(float Side) { return Side > 0.0 ? float2(0.293, 0.713) : float2(0.707, 0.297); }\n"
	"  float2 aim(float4 Gaze, float Side) { return float2(Gaze.x + Side * Gaze.z, Gaze.y); }\n"
	"  float3 back(float3 v, float2 g) {\n"  // into the turned iris's frame: x to the person's left, y forwards, z up
	"    float2 s, c; sincos(g, s, c); float a = v.x * c.x + v.y * s.x; float b = v.y * c.x - v.x * s.x; return float3(a, b * c.y + v.z * s.y, v.z * c.y - b * s.y);\n"
	"  }\n"
	"  float3 forth(float3 v, float2 g) {\n"
	"    float2 s, c; sincos(g, s, c); float b = v.y * c.y - v.z * s.y; float z = v.z * c.y + v.y * s.y; return float3(v.x * c.x - b * s.x, b * c.x + v.x * s.x, z);\n"
	"  }\n"
	"  float3 way(float2 UV, float Side) {\n"  // the way out from the eye's middle to a spot on the shell
	"    float2 q = UV - float2(0.9353, 0.9332); float r = max(length(q), 1e-6); float2 d = q / r * 0.70711; float2 s = 0; sincos(ring(r).x, s.x, s.y);\n"
	"    return float3((d.x + d.y) * Side * s.x, s.y, (d.x - d.y) * s.x);\n"
	"  }\n"
	"  float3x3 frame(float2 UV, float Side) {\n"  // the shell's tangent, bitangent and normal in the eye's frame, as rows
	"    float2 q = UV - float2(0.9353, 0.9332); float r = max(length(q), 1e-6); float2 d = q / r; float2 a = ring(r); float2 s = 0; sincos(a.x, s.x, s.y); float2 l = 0; sincos(lean(r), l.x, l.y);\n"
	"    float2 o = float2((d.x + d.y) * Side, d.x - d.y) * 0.70711; float2 w = float2((d.x - d.y) * Side, -d.x - d.y) * 0.70711;\n"
	"    float3 n = float3(o.x * s.x, s.y, o.y * s.x); float3 e = float3(o.x * s.y, -s.x, o.y * s.y); float3 N = n * l.y + e * l.x; float3 E = e * l.y - n * l.x; float3 W = float3(w.x, 0.0, w.y);\n"
	"    float3 X = normalize(E * d.x * a.y - W * d.y * s.x / r); float3 Y = E * d.y * a.y + W * d.x * s.x / r; Y = normalize(Y - X * dot(X, Y)); return float3x3(X, Y, N);\n"
	"  }\n"
	"  float3 ball(float2 UV, float Side) {\n"  // the way out to a spot on the painted ball itself (paint, backwards)
	"    float2 q = UV - middle(Side); float r = max(length(q), 1e-6); float2 d = q / r; float c = 0.99182; float s = 0.12765 * Side;\n"
	"    float lo = 0.0; float hi = 2.0; [unroll] for (int i = 0; i < 12; ++i) { float at = 0.5 * (lo + hi); if (painted(at) < r) lo = at; else hi = at; }\n"
	"    float2 o = float2(d.x * c - d.y * s, -d.x * s - d.y * c); float2 t = 0; sincos(lo, t.x, t.y); return float3(o.x * t.x, t.y, o.y * t.x);\n"
	"  }\n"
	"  float2 paint(float3 m, float Side) { float s = max(length(m.xz), 1e-6); return middle(Side) + flat(m.xz / s, Side) * painted(acos(clamp(m.y, -1.0, 1.0))); }\n"
	"} T;\n");
