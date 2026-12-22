// How bases age (docs/design/base-wear.md): the body of the WetLookWear node that -run=WetLook puts into every building
// material. tools/wear_preview runs this same file, so keep it to what HLSL and GLSL ES share (no functions, no implicit
// casts, the WEAR_ macros for textures).
//
// In: Base, Rough, Metal (the material as it is), P world position cm, N vertex normal, Eye camera position cm,
//   Map (xyz world cm of cell (0,0), w 1/1024), WearMap (x strength, y cells between levels in the state textures),
//   On (1 for a piece of a base), Pieces (R stain, G moss, B touch, A soot), Ground (R worn floor, G damp of open cells,
//   B soot, A roof age), Height (ground height, metres), Layers (moss 0-3, rust 4-9, earth 10-11; height in alpha),
//   Masks (0-1 streaks, 2 drips, 3 splashes, 4-5 grime, 6 handling, 7 scratches).
// Out: the colour, OutRough, OutMetal.
OutRough = Rough;
OutMetal = Metal;
float wearOn = saturate(On) * WearMap.x;
if (wearOn <= 0.0) { return Base; }

float3 wn = normalize(N);
float3 wm = (P - Map.xyz) * 0.01;
float wearSide = 1.0 - smoothstep(0.45, 0.75, abs(wn.z));
float wearUp = saturate(wn.z);
bool wearFaceX = abs(wn.x) > abs(wn.y);
float2 wearDir = float2(0.0, 0.0);
if (wearSide > 0.0) { wearDir = wearFaceX ? float2(sign(wn.x), 0.0) : float2(0.0, sign(wn.y)); }

// The cell this belongs to, blended along the wall but not through it, and the cell in front of it.
float2 wearOwn = wm.xy - wearDir * 0.05;
if (wearSide > 0.0)
{
    if (wearFaceX) { wearOwn.x = floor(wearOwn.x) + 0.5; } else { wearOwn.y = floor(wearOwn.y) + 0.5; }
}
float wearGround = WEAR_POINT(Height, (floor(wearOwn) + 0.5) * Map.w).r;
// A wall's top edge is still its own storey, a floor's top already the one it belongs to.
float wearNudge = wearSide > 0.0 ? -0.06 : 0.08;
float wearZ = wm.z - wearGround + wearNudge;
float wearLevel = clamp(floor(wearZ / 3.0), 0.0, 3.0);
if (WearMap.y <= 0.0) { wearLevel = 0.0; }
float wh = wearZ - wearNudge - wearLevel * 3.0;
float2 wearLift = float2(wearLevel - 2.0 * floor(wearLevel * 0.5), floor(wearLevel * 0.5)) * WearMap.y;
float4 wearMarks = WEAR_STATE(Pieces, (wearOwn + wearLift) * Map.w) * wearOn;
float4 wearHere = WEAR_STATE(Ground, (wearOwn + wearLift) * Map.w);
float4 wearFront = wearHere;
if (wearSide > 0.0) { wearFront = WEAR_STATE(Ground, (wearOwn + wearDir + wearLift) * Map.w); }

// A roof: the storey under it holds its age.
float wearRoof = 0.0;
if (wn.z > 0.25)
{
    float below = wh > 2.0 ? wearLevel : wearLevel - 1.0;
    if (below >= 0.0)
    {
        float2 lift = float2(below - 2.0 * floor(below * 0.5), floor(below * 0.5)) * WearMap.y;
        wearRoof = saturate(WEAR_STATE(Ground, (wm.xy + lift) * Map.w).a * wearOn);
    }
}
float wearFloor = wearRoof <= 0.0 && wn.z > 0.7 && wh < 0.35 ? saturate(wearHere.r * wearOn) : 0.0;
float wearFloorSoot = wn.z > 0.7 && wh < 0.35 ? saturate(wearHere.b * wearOn) : 0.0;
float wearOut = saturate(wearFront.g * 255.0);
if (wearSide <= 0.0) { wearOut = max(wearOut, step(0.35, wh)); }
float wearDamp = wearFront.g;
float wearStain = max(saturate(wearMarks.r) * wearOut, wearRoof);
float wearMoss = max(saturate(wearMarks.g) * max(wearOut, 0.15), wearRoof * wearRoof * 0.55);
float wearTouch = saturate(wearMarks.b);
float wearSoot = saturate(wearMarks.a);
wearMoss *= 1.0 - 0.85 * wearTouch;  // nothing grows where hands and boots keep rubbing
if (wearStain + wearMoss + wearTouch + wearSoot + wearFloor + wearFloorSoot < 0.004) { return Base; }

// Across and down the face, metres; how blurred the scans may be at this distance.
float2 wuv = wearSide > 0.5 ? float2(wearFaceX ? wm.y : wm.x, -wm.z) : wm.xy;
if (wearSide > 0.5) { wuv.x += wearFaceX ? 13.7 : 0.0; }
float wearMip = max(0.0, log2(max(length(P - Eye), 1.0) * 0.0075));

// Slow patches: which of a layer's four scans shows where, so no two stretches of wall look alike.
float4 wearSlow = saturate((WEAR_SCAN(Masks, wuv * float2(0.071, 0.093) + 0.31, 4.0, max(wearMip, 5.0)) - 0.42) * 2.6 + 0.5);
float4 wearPick = wearSlow * wearSlow;
wearPick = wearPick * wearPick * wearSlow + 0.003;
wearPick /= dot(wearPick, float4(1.0, 1.0, 1.0, 1.0));
float wearBlot = dot(WEAR_SCAN(Masks, wuv * 0.46, 4.0, wearMip), wearPick);

float3 colour = Base;
float rough = Rough;
float metal = Metal;
float wearStreak = 0.0;

if (wearStain > 0.004)
{
    // Rain runs down from the top edge of the wall: long at first in a few places, everywhere in the end.
    if (wearSide > 0.0)
    {
        float top = clamp((2.75 - wh) / 2.5, 0.004, 0.996);
        float short_ = clamp((2.75 - wh) / 1.3, 0.004, 0.996);
        float a = dot(WEAR_SCAN(Masks, float2(wuv.x * 0.31, top), 0.0, wearMip), wearPick);
        float b = dot(WEAR_SCAN(Masks, float2(wuv.x * 0.47 + 0.37, short_), 1.0, wearMip), wearPick.yzwx);
        float c = dot(WEAR_SCAN(Masks, wuv * float2(0.37, 0.29), 2.0, wearMip), wearPick.zwxy);
        wearStreak = saturate(max(a, b * 0.9) * 1.15 + c * 0.55 * (0.4 + 0.6 * saturate(wh * 0.5)));
        float run = saturate(wearStreak * 1.5 - (1.0 - wearStain) * 0.85) * wearSide;
        float3 tone = lerp(float3(0.34, 0.31, 0.27), float3(0.27, 0.32, 0.19), saturate(wearDamp * 1.6));
        tone = lerp(tone, float3(0.55, 0.27, 0.12), saturate(metal * 1.3) * 0.75);
        colour *= lerp(float3(1.0, 1.0, 1.0), tone, run * 0.9);
        rough = lerp(rough, max(rough, 0.72), run);
    }
    // Dust and old water marks all over.
    float film = saturate(wearStain * 1.2 * (0.35 + 1.1 * wearBlot) - 0.08);
    float grey = dot(colour, float3(0.3, 0.59, 0.11));
    colour = lerp(colour, lerp(colour, float3(grey, grey, grey), 0.5) * float3(0.70, 0.66, 0.57), film * 0.75);
    rough = lerp(rough, max(rough, 0.8), film * 0.8);
}

// Rust, where it is metal: in patches that spread and join, bleeding down the streaks.
float wearRustable = saturate(metal * 1.4) * wearStain;
if (wearRustable > 0.02)
{
    float4 rust = WEAR_SCAN(Layers, wuv * 0.83, 5.0, wearMip);
    rust = lerp(rust, WEAR_SCAN(Layers, wuv * 0.57 + 0.21, 9.0, wearMip), saturate(wearSlow.g * 2.4 - 0.7));
    rust = lerp(rust, WEAR_SCAN(Layers, wuv * 0.66 + 0.57, 4.0, wearMip), saturate(wearSlow.r * 2.4 - 1.0));
    rust = lerp(rust, WEAR_SCAN(Layers, wuv * 0.71 + 0.13, 6.0, wearMip), saturate(wearSlow.a * 2.4 - 1.2));
    float edge = wearSide > 0.0 ? max(saturate(1.0 - wh * 2.2), saturate(wh * 3.0 - 7.4)) : 0.2;
    float field = wearStain * 0.78 + (wearSlow.b - 0.5) * 0.55 + (rust.a - 0.5) * 0.5 + wearStreak * 0.22 + edge * 0.25;
    float amount = saturate((field - 0.66) * 3.5) * saturate(metal * 1.4);
    colour = lerp(colour, rust.rgb * float3(0.62, 0.66, 0.7), amount);
    rough = lerp(rough, 0.88, amount);
    metal *= 1.0 - amount;
}

// Mud the rain splashes up from the ground.
if (wearSide > 0.0 && wearStain > 0.02 && wh < 1.0)
{
    float rise = clamp(1.0 - (wh + 0.02) / 0.85, 0.004, 0.996);
    float3 sp = WEAR_SCAN(Masks, float2(wuv.x * 0.36 + 0.11, rise), 3.0, wearMip).rgb;
    float drops = dot(WEAR_SCAN(Masks, wuv * 0.9, 5.0, wearMip).rg, float2(0.7, 0.5)) * saturate(1.0 - wh * 1.1);
    float splash = dot(sp, wearPick.xyz / (wearPick.x + wearPick.y + wearPick.z)) + drops * 0.5 + saturate(0.12 - wh) * 2.5 * (0.5 + wearBlot);
    float amount = saturate(splash * 1.3 - (1.0 - saturate(wearStain * 1.5)) * 0.95) * wearSide * (wearLevel > 0.0 ? 0.3 : 1.0);
    float3 earth = WEAR_SCAN(Layers, wuv * 0.71, 10.0, wearMip).rgb * float3(1.05, 1.12, 0.98);
    earth = lerp(earth, WEAR_SCAN(Layers, wuv * 0.53, 11.0, wearMip).rgb * 0.45, 0.3 + 0.4 * wearSlow.g);
    colour = lerp(colour, earth, amount * 0.72);
    rough = lerp(rough, 0.95, amount);
    metal *= 1.0 - amount * 0.8;
}

// Algae first, a green cast where it stays damp, then cushions of moss from the ground up, on ledges and along the runs.
if (wearMoss > 0.01)
{
    float foot = wearSide > 0.0 ? saturate(1.0 - wh * 0.95) : saturate(wearUp * 0.55);
    float grows = wearMoss * (0.42 + 0.75 * foot + 0.4 * wearStreak) + (wearSlow.a - 0.5) * 0.45;
    float algae = saturate(grows * 1.25 - 0.12 + (wearBlot - 0.4) * 0.35) * saturate(wearMoss * 3.0);
    float light = dot(colour, float3(0.3, 0.59, 0.11));
    colour = lerp(colour, light * float3(0.78, 0.92, 0.42), algae * 0.55);
    float4 moss = WEAR_SCAN(Layers, wuv * 1.05, 1.0, wearMip);
    moss = lerp(moss, WEAR_SCAN(Layers, wuv * 0.93 + 0.29, 3.0, wearMip), saturate(wearSlow.r * 3.0 - 1.0));
    moss = lerp(moss, WEAR_SCAN(Layers, wuv * 0.74 + 0.43, 2.0, wearMip), saturate(wearSlow.g * 3.0 - 1.0));
    moss = lerp(moss, WEAR_SCAN(Layers, wuv * 0.9 + 0.17, 0.0, wearMip), saturate(wearSlow.b * 3.0 - 1.3));
    moss.rgb = lerp(dot(moss.rgb, float3(0.3, 0.59, 0.11)) * float3(1.05, 1.0, 0.55), moss.rgb, 0.6);
    float cover = saturate((grows + (moss.a - 0.5) * 0.42 + (wearBlot - 0.4) * 0.35 - 0.54) * 4.5) * saturate(wearMoss * 4.0);
    colour = lerp(colour * (1.0 - 0.35 * saturate(cover * 4.0) * (1.0 - cover)), moss.rgb * (0.35 + 0.5 * moss.a), cover);
    rough = lerp(rough, 0.97, max(cover, algae * 0.4));
    metal *= 1.0 - cover;
}

// Hands, shoulders and boots: grease at hand height, black marks low down, scratches.
if (wearTouch > 0.004)
{
    float smear = dot(WEAR_SCAN(Masks, wuv * 1.15, 6.0, wearMip), wearPick);
    float scratch = dot(WEAR_SCAN(Masks, wuv * 1.3, 7.0, wearMip), wearPick);
    float hand = wearSide > 0.0 ? saturate(1.0 - abs(wh - 1.12) * 2.1) : 0.6;
    float boot = wearSide > 0.0 ? saturate(1.0 - wh * 2.4) : 0.0;
    float grease = saturate(wearTouch * 1.3 * (hand * (0.45 + 0.8 * smear) + boot * (0.35 + 0.9 * wearBlot)));
    colour *= lerp(float3(1.0, 1.0, 1.0), float3(0.40, 0.35, 0.28), grease * 0.8);
    rough = lerp(rough, 0.5, grease * hand * 0.6);
    float cut = saturate(scratch * 1.6 - (1.0 - wearTouch) * 0.75) * max(hand * 0.7, boot);
    colour = lerp(colour, wearSlow.g > 0.5 ? colour * 0.35 : colour * 1.5 + 0.05, cut * 0.6);
}

// Floors people walk: a dull, dirty track with the fine grit ground in.
if (wearFloor > 0.004)
{
    float grit = dot(WEAR_SCAN(Masks, wuv * 0.85, 7.0, wearMip), wearPick);
    float spots = dot(WEAR_SCAN(Masks, wuv * 0.33 + 0.5, 5.0, wearMip), wearPick);
    float worn = saturate(wearFloor * (0.45 + 0.8 * wearBlot + 0.35 * spots));
    colour *= lerp(float3(1.0, 1.0, 1.0), float3(0.50, 0.44, 0.36), worn * 0.85);
    colour = lerp(colour, colour * 1.45 + 0.03, saturate(grit * 1.5 - 0.5) * wearFloor * 0.5);
    rough = lerp(rough, 0.82, worn * 0.7);
}

// Soot rises: thickest over head height by a torch, all over beside a fire.
float wearBlack = max(wearSoot * (wearSide > 0.0 ? 0.45 + 0.55 * saturate(wh * 0.55) : 0.7), wearFloorSoot);
if (wearBlack > 0.004)
{
    float black = saturate(wearBlack * (0.55 + 1.0 * wearBlot));
    colour = lerp(colour, float3(0.018, 0.016, 0.014), black * 0.9);
    rough = lerp(rough, 0.96, black);
    metal *= 1.0 - black * 0.8;
}

OutRough = rough;
OutMetal = metal;
return colour;
