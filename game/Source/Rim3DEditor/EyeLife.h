#pragma once

#include "CoreMinimal.h"

/**
 * What a person's eye looks like (docs/design/eyes.md "The lifelike eye"): shader code for Custom nodes, a struct with the
 * functions, `L`. tools/makehuman/eye_preview.py runs this very text in the cloud, so keep it plain HLSL without Unreal's own calls.
 *
 * q is a place in the iris in iris radii (0 the middle, 1 the rim), Dx and Dy how far it moves per pixel. The two pictures come from
 * tools/makehuman/eye_sheet.py: the iris unrolled (across: round the eye; down: from the pupil to the rim), and the white's vessels.
 */
inline const TCHAR* const EyeLifeCode = TEXT(R"HLSL(
struct FEyeLife {
  float lum(float3 c) { return dot(c, float3(0.3, 0.59, 0.11)); }
  // How far the pupil reaches towards q. Shape: half its height and half its width in iris radii, how far it leans (radians), 1 to use them; else it is round.
  float reach(float2 q, float pupil, float4 Shape) {
    if (Shape.w < 0.5) return pupil;
    float2 o = q / max(length(q), 1e-4); o = float2(o.x * cos(Shape.z) + o.y * sin(Shape.z), o.y * cos(Shape.z) - o.x * sin(Shape.z));
    float sharp = lerp(2.0, 1.15, saturate((max(Shape.x, Shape.y) / max(min(Shape.x, Shape.y), 0.02) - 1.0) * 0.5));   // the longer, the more pointed
    return min(pow(pow(abs(o.y) / max(Shape.x, 0.02), sharp) + pow(abs(o.x) / max(Shape.y, 0.02), sharp), -1.0 / sharp), 0.93);
  }
  // The unrolled iris at q. Everybody's is turned by their own number, and half of them mirrored, so one picture serves all.
  float4 ring(Texture2D Sheet, SamplerState Smp, float2 q, float pupil, float seed, float2 Dx, float2 Dy) {
    float r = max(length(q), 1e-4); float2 o = q / r; float2 w = float2(-o.y, o.x); float flip = frac(seed * 7.31) < 0.5 ? 1.0 : -1.0;
    float2 k = float2(flip / (6.2831853 * max(r, 0.12)), 1.0 / (1.0 - pupil));
    float2 at = float2(flip * atan2(q.y, q.x) / 6.2831853 + seed * 3.7, clamp((r - pupil) / (1.0 - pupil), 0.004, 0.996));
    return Sheet.SampleGrad(Smp, at, float2(dot(w, Dx), dot(o, Dx)) * k, float2(dot(w, Dy), dot(o, Dy)) * k);
  }
  // The iris: rgb its colour, a how high it stands there (0.5 the middle). See: the way to the eye, sideways per unit of depth.
  float4 iris(Texture2D Sheet, SamplerState Smp, float2 q, float2 See, float pupil, float seed, float3 Colour, float3 Inner, float Brightest, float Warm, float Limbus, float Shy, float2 Dx, float2 Dy) {
    float4 s = ring(Sheet, Smp, q, pupil, seed, Dx, Dy);
    // Its fibres stand up from it: looked at from the side, the near ones cover the hollows behind them.
    float2 on = q - See * (s.b - 0.5) * 0.10; s = ring(Sheet, Smp, on, pupil, seed, Dx, Dy); float r = length(on);
    Colour = lerp(Colour, lum(Colour), Shy);                                                            // a real iris is mostly grey threads over brown
    float bright = max(lum(Colour), 1e-3); float3 own = Colour * clamp(bright, 0.022, Brightest) / bright; bright = lum(own);
    float fibre = lerp(0.08, 1.98, s.r); float3 c = own * fibre;
    c = lerp(c, lum(c) * float3(1.12, 1.02, 0.86) * 1.12, 0.38 * smoothstep(0.55, 0.92, s.r));        // the pale threads have no colour of their own
    float3 amber = lerp(bright * float3(1.75, 0.95, 0.34), Inner, step(1e-5, lum(Inner))); c = lerp(c, amber * fibre * 0.92, s.g * Warm * (0.25 + 0.75 * frac(seed * 2.7)) * (1.0 - smoothstep(pupil, 0.80, r)));   // the warm zone round the pupil, more on some people than on others
    c *= lerp(0.52, 1.0, smoothstep(0.10, 0.50, s.b));                                                  // the hollows
    c *= lerp(float3(1.0, 1.0, 1.0), float3(0.52, 0.34, 0.24), s.a);
    // A dark soft ring at the rim, never the same width all the way round.
    float4 soft = Sheet.SampleLevel(Smp, float2(atan2(q.y, q.x) / 6.2831853 + seed * 3.7, 0.7), 6.0);
    float edge = smoothstep(0.62 + 0.22 * (soft.r - 0.4), 1.0, r); c *= lerp(1.0, 0.62, smoothstep(0.45, 0.95, r)); c = lerp(c, own * 0.07 + 0.0012, edge * Limbus);
    // The pupil: a thin dark ruff with small uneven teeth, then black.
    float hole = pupil * (1.0 + 0.05 * (s.r - 0.5)); float ruff = (r - hole) / 0.035; c *= 1.0 - 0.72 * exp(-ruff * ruff);
    c = lerp(float3(0.0008, 0.0007, 0.0007), c, smoothstep(hole - 0.012, hole + 0.018, r));
    return float4(max(c, 0.0006), s.b);
  }
  // The white: never white. Out: rgb, a how strong the vessels are there. Way: from the eye's middle outwards (x sideways, y forwards, z up).
  float4 white(float4 v, float3 Way, float r, float3 Tone, float Veins, float Limbus) {
    float side = smoothstep(0.42, 0.92, abs(Way.x)); float3 c = Tone;
    c *= lerp(float3(1.0, 1.0, 1.0), float3(0.98, 0.78, 0.71), side * 0.75);                          // pinker into the corners
    float patch_ = (abs(Way.x) - 0.55) / 0.16; c *= 1.0 - 0.7 * exp(-patch_ * patch_) * exp(-Way.z * Way.z * 40.0) * float3(0.01, 0.04, 0.15);   // a little yellow beside the iris
    c *= lerp(float3(0.80, 0.87, 0.93), float3(1.0, 1.0, 1.0), smoothstep(1.0, 1.42, r));              // bluish where it thins into the iris
    float thick = saturate(v.r * Veins * (0.45 + 0.75 * side)); float thin = saturate(v.g * Veins * (0.55 + 0.75 * side));
    c *= lerp(float3(1.0, 1.0, 1.0), float3(0.80, 0.30, 0.25), thick * 0.85); c *= lerp(float3(1.0, 1.0, 1.0), float3(0.90, 0.52, 0.45), thin * 0.80);
    float ring_ = (r - 1.02) / 0.09; c *= 1.0 - Limbus * 0.42 * exp(-ring_ * ring_);
    return float4(c, thick);
  }
  float seam(float r) { return 1.0 - smoothstep(0.955, 1.055, r); }
  // How much of the sky the lids and lashes leave: least under the upper lid. z up, x sideways, on the still eye.
  float open(float3 Way, float Lid) {
    float up = smoothstep(0.02, 0.44, Way.z); float low = smoothstep(0.22, 0.58, -Way.z); float side = smoothstep(0.50, 0.95, abs(Way.x));
    return (1.0 - 0.86 * Lid * up) * (1.0 - 0.38 * Lid * low) * (1.0 - 0.50 * Lid * side);
  }
  // Which way the iris leans at q, across the picture (its relief), for a light from the side to show the fibres.
  float2 lean(Texture2D Sheet, SamplerState Smp, float2 q, float pupil, float seed, float2 Dx, float2 Dy) {
    float2 h = float2(0.020, 0.0);
    float a = ring(Sheet, Smp, q + h.xy, pupil, seed, Dx, Dy).b - ring(Sheet, Smp, q - h.xy, pupil, seed, Dx, Dy).b;
    float b = ring(Sheet, Smp, q + h.yx, pupil, seed, Dx, Dy).b - ring(Sheet, Smp, q - h.yx, pupil, seed, Dx, Dy).b;
    return float2(a, b) * smoothstep(pupil, pupil + 0.08, length(q)) * (1.0 - smoothstep(0.85, 1.0, length(q)));
  }
} L;
)HLSL");
