// The close-up grain of every model (docs/design/micro-surfaces.md): what a surface looks like from two metres and nearer,
// where the model's own pictures have run out of pixels. The WetLook commandlet puts this into every model's material, under
// the damage, the wear and the wet. It only leans what the model already has: no colour of its own, and no dirt.
//
// Base, Rough, Metal, Nrm   the material as it is
// P, PX, PY                 the point in the model's own space (cm; people's clothes: the rest pose) and its change over a pixel
// WX, WY                    the same change in the world, for the size it is drawn at and the way the bumps lean
// Body, Bare                which grain the non-metal and the metal parts have (MICRO_...), -1: work it out from the maps
// Amount                    0 none, 1 as scanned; Quality the player's option
// Fixed                     1 where the drawn size must not be measured (skin moves, and the measure with it)
// Micro                     the layers of tools/micro_surfaces.py: slopes, gloss, light and dark, all about 0.5
//
// The commandlet writes in front: MICRO_NORMAL(lean), MICRO_SCAN(uv, layer, dx, dy), kMicroMetres[] and the MICRO_ names.

OutRough = Rough;
OutNormal = Nrm;
// Nothing real is blacker than soot (0.02): a painted black of 0 throws no light on, and shade next to it is all grain
// (docs/design/clean-shade.md). A soft toe: 0 becomes 0.015, 0.03 becomes 0.034, 0.1 stays. Colour and steps are kept.
float microDark = max(dot(Base, float3(0.2126, 0.7152, 0.0722)), 0.0);
float microLift = sqrt(microDark * microDark + 0.015 * 0.015);
float3 microColour = Base * (microLift / max(microDark, 0.005)) + max(microLift - microDark * microLift / max(microDark, 0.005), 0.0);
float microWorld = length(WX) + length(WY);
float microOwn = length(PX) + length(PY);
float microFoot = max(length(WX), length(WY));
float microFade = Amount * Quality * (1.0 - smoothstep(0.9, 2.2, microFoot));
// Nothing far off (the layers are even grey by then), and nothing where the slopes are not known (ray traced reflections).
if (microFade <= 0.001 || microOwn < 1.0e-6 || microWorld < 1.0e-6)
{
	return microColour;
}
// The size the piece is drawn at, in quarter steps so that it never flickers.
float microSize = Fixed > 0.5 ? 1.0 : exp2(round(log2(microWorld / microOwn) * 4.0) / 4.0);
float3 microP = P * 0.01 * microSize;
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

// Which way on the surface the grain's two directions run, in the world.
float microTurn = microUX.x * microUY.y - microUX.y * microUY.x;
float microSign = microTurn < 0.0 ? -1.0 : 1.0;
float3 microRight = normalize((WX * microUY.y - WY * microUX.y) * microSign + 1.0e-9);
float3 microDown = normalize((WY * microUX.x - WX * microUY.x) * microSign + 1.0e-9);
float3 microLean = microRight * microSlope.x - microDown * microSlope.y;
OutNormal = MICRO_NORMAL(microLean);
// Mirror-smooth metal is the plainest of all: it loses a little of its shine.
OutRough = clamp(Rough + (microGloss + 0.05 * microBare * (1.0 - smoothstep(0.1, 0.35, Rough))) * microFade, 0.05, 1.0);
return saturate(microColour * (1.0 + microTone * microFade) + microTone * microFade * 0.012);
