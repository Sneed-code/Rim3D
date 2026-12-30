// The close-up grain of every model (docs/design/micro-surfaces.md): what a surface looks like from two metres and nearer,
// where the model's own pictures have run out of pixels. The WetLook commandlet puts this into every model's material, under
// the damage, the wear and the wet. It only leans what the model already has: no colour of its own, and no dirt.
//
// Base, Rough, Metal, Nrm   the material as it is
// P, PX, PY                 the point in the model's own space (cm; people's clothes: the rest pose) and its change over a pixel
// WX, WY                    the same change in the world, for the size it is drawn at and the way the bumps lean
// Body, Bare                which grain the non-metal and the metal parts have (MICRO_...), -1: work it out from the maps
// Amount                    0 none, 1 as scanned; Quality the player's option
// Copy                      0 to 1, another for every placed copy (0 where there is only one): no two show the same marks in the same spot
// Fixed                     1 where the drawn size must not be measured (skin moves, and the measure with it)
// Micro                     the layers of tools/micro_surfaces.py: slopes, gloss, light and dark, all about 0.5
//
// The commandlet writes in front: MICRO_NORMAL(lean), MICRO_SCAN(uv, layer, dx, dy), kMicroMetres[] and the MICRO_ names.

OutRough = Rough;
OutNormal = Nrm;
float microWorld = length(WX) + length(WY);
float microOwn = length(PX) + length(PY);
float microFoot = max(length(WX), length(WY));
float microFade = Amount * Quality * (1.0 - smoothstep(0.9, 2.2, microFoot));
// Nothing far off (the layers are even grey by then), and nothing where the slopes are not known (ray traced reflections).
if (microFade <= 0.001 || microOwn < 1.0e-6 || microWorld < 1.0e-6)
{
	return Base;
}
// The size the piece is drawn at, in quarter steps so that it never flickers.
float microSize = Fixed > 0.5 ? 1.0 : exp2(round(log2(microWorld / microOwn) * 4.0) / 4.0);
// Every placed copy starts elsewhere in the grain.
float3 microP = P * 0.01 * microSize + float3(Copy * 7.31, frac(Copy * 13.7) * 5.3, frac(Copy * 29.3) * 3.9);
float3 microDX = PX * 0.01 * microSize;
float3 microDY = PY * 0.01 * microSize;
// Laid on from the side the face looks to most; "up" stays up.
float3 microFace = abs(cross(PX, PY));
bool microTop = microFace.z * 1.03 > max(microFace.x, microFace.y);
bool microSide = microFace.x * 1.01 > microFace.y;
float2 microUV = microTop ? microP.xy : (microSide ? float2(microP.y, -microP.z) : float2(microP.x, -microP.z));
float2 microUX = microTop ? microDX.xy : (microSide ? float2(microDX.y, -microDX.z) : float2(microDX.x, -microDX.z));
float2 microUY = microTop ? microDY.xy : (microSide ? float2(microDY.y, -microDY.z) : float2(microDY.x, -microDY.z));

// Two grains at most, by weight.
float microLight = dot(Base, float3(0.3, 0.59, 0.11));
float microBare = smoothstep(0.35, 0.65, Metal);
float2 microLayer;
float microMix;
if (microBare > 0.5)
{
	// Smooth metal was machined, rough metal was cast.
	microLayer = Bare >= 0.0 ? float2(Bare, Bare) : float2(MICRO_MACHINED, MICRO_CAST);
	microMix = Bare >= 0.0 ? 0.0 : smoothstep(0.26, 0.46, Rough);
}
else
{
	// Black and dull is rubber, the rest is paint.
	microLayer = Body >= 0.0 ? float2(Body, Body) : float2(MICRO_PAINTED, MICRO_RUBBER);
	microMix = Body >= 0.0 ? 0.0 : (1.0 - smoothstep(0.03, 0.06, microLight)) * smoothstep(0.5, 0.65, Rough);
}
float4 microFine = float4(0.5, 0.5, 0.5, 0.5);
float4 microWide = microFine;
if (microMix < 0.995)
{
	float m = kMicroMetres[int(microLayer.x + 0.5)];
	microFine = MICRO_SCAN(microUV / m, microLayer.x, microUX / m, microUY / m);
	// The same layer turned and 4.3 times larger: the cloudiness that keeps two hand-widths from looking alike.
	microWide = MICRO_SCAN(float2(-microUV.y, microUV.x) / (m * 4.3) + 0.37, microLayer.x, float2(-microUX.y, microUX.x) / (m * 4.3), float2(-microUY.y, microUY.x) / (m * 4.3));
}
if (microMix > 0.005)
{
	float m = kMicroMetres[int(microLayer.y + 0.5)];
	microFine = lerp(microFine, MICRO_SCAN(microUV / m, microLayer.y, microUX / m, microUY / m), microMix);
	microWide = lerp(microWide, MICRO_SCAN(float2(-microUV.y, microUV.x) / (m * 4.3) + 0.37, microLayer.y, float2(-microUX.y, microUX.x) / (m * 4.3), float2(-microUY.y, microUY.x) / (m * 4.3)), microMix);
}
// Weakest where metal meets paint, so the switch between two grains leaves no line.
microFade *= 0.35 + 0.65 * abs(microBare * 2.0 - 1.0);
float microTone = (microFine.a - 0.5) * 1.1 + (microWide.a - 0.5) * 0.9;
float microGloss = (microFine.b - 0.5) * 0.45 + (microWide.b - 0.5) * 0.45;
float2 microSlope = (microFine.rg * 2.0 - 1.0) * microFade;

// Metal must read as metal: its marks live in the shine, not in the colour (that looks like sand or cork), and the grain lies
// where it is left alone. Where it is rubbed it stays smooth and bright. The large copy of the grain says where.
float microDull = saturate(0.5 + (microWide.b - 0.5) * 3.0 + (microWide.a - 0.5) * 1.5);
microTone *= lerp(1.0, 0.18 + 0.17 * microDull, microBare);
microSlope *= lerp(1.0, 0.25 + 0.75 * microDull, microBare);
microGloss = lerp(microGloss, microGloss * (0.6 + 0.6 * microDull) + (microDull - 0.5) * 0.20, microBare);
// A little of its own shade for every copy.
microTone += (frac(Copy * 53.1) - 0.5) * 0.10 * step(1.0e-4, Copy);

// Which way on the surface the grain's two directions run, in the world.
float microTurn = microUX.x * microUY.y - microUX.y * microUY.x;
float microSign = microTurn < 0.0 ? -1.0 : 1.0;
float3 microRight = normalize((WX * microUY.y - WY * microUX.y) * microSign + 1.0e-9);
float3 microDown = normalize((WY * microUX.x - WX * microUY.x) * microSign + 1.0e-9);
float3 microLean = microRight * microSlope.x - microDown * microSlope.y;
OutNormal = MICRO_NORMAL(microLean);
OutRough = clamp(Rough + microGloss * microFade, 0.05, 1.0);
return saturate(Base * (1.0 + microTone * microFade) + microTone * microFade * 0.012);
