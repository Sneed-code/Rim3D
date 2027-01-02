#include "SkinRulesCommandlet.h"

#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "HAL/FileManager.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDDX.h"
#include "Materials/MaterialExpressionDDY.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "MakeHumanArt.h"
#include "PawnLooks.h"
#include "SkinDetailSubsystem.h"
#include "LifelikePeople.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkinRules, Log, All);

namespace
{
	const TCHAR* const SkinRulesTag = TEXT("SkinRules");
	const TCHAR* const SkinRulesMaterialName = TEXT("M_MH_SkinDetail");

	// The rules, once per pixel. Everything here is a ratio or a mask on the person's own skin colour, so one set of
	// textures serves everybody. Areas and mirrors: tools/makehuman/skin_rules.py (HAND, FOOT, *_MIRROR).
	const TCHAR* const SkinRulesCode = TEXT("#define SKIN_RIM (1.0 - saturate(abs(dot(normalize(Parameters.TangentToWorld[2]), Parameters.CameraVector))))")
TEXT(R"HLSL(
OutNormal = N;
if (Muscle > 0.001) OutNormal = normalize(float3(N.xy + MuscleN.xy * Muscle, N.z));
OutRough = R;
OutSpec = S;
// "New skin detail" unticked: the old skin exactly.
[branch] if (On < 0.5) return Base;
// No doll: real skin never reflects more than about half the light, and the palest is still a warm pink. Light skin is
// held under that, softly; darker skin is not touched. At every distance, or people would change as you walk up.
#define SKIN_LUM(x) dot((x), float3(0.3, 0.59, 0.11))
#define SKIN_MAP(x) lerp((x), float3(pow(SKIN_LUM(x), 0.6), SKIN_LUM(x), pow(SKIN_LUM(x), 1.25)), 0.7)
#define SKIN_WARM(x) lerp(float3(1.0, 1.0, 1.0), float3(1.07, 0.97, 0.90), saturate((SKIN_LUM(x) - 0.32) * 4.0))
#define SKIN_CAP(x) min(1.0, (0.34 + (max(SKIN_LUM(x), 0.34) - 0.34) * 0.45) / max(SKIN_LUM(x), 0.34))
#define SKIN_LIGHT(x) ((x) * SKIN_WARM(x) * SKIN_CAP(x))
// No bare scalp under a hairstyle: the skin carries the dense roots a groom has no strands for, and fine baby hairs over
// the hairline (tools/makehuman/scalp_sheet.py: AREA, MIRROR). At every distance, or partings would open as you walk away.
[branch] if (Lifelike > 0.5 && Scalp + Stubble > 0.01 && UV.x > 0.60)
{
  float2 half1 = (float2(UV.x, UV.y < 0.5166 ? 1.0332 - UV.y : UV.y) - float2(0.6000, 0.5166)) / 0.4000;
  [branch] if (half1.y < 1.0)
  {
    float4 roots = Texture2DSampleGrad(ScalpMap, View.MaterialTextureBilinearClampedSampler, half1, DX / 0.4000, DY / 0.4000);
    float dense = saturate(roots.r * 0.92 + roots.g * 0.75) * Scalp;
    Base = lerp(Base, lerp(HairColour * 0.55, Base * HairColour * 1.5, 0.25), dense);
    Skin = lerp(Skin, HairColour * 0.6, roots.r * 0.92 * Scalp);
    OutRough = R = lerp(R, 0.62, dense);
    // A shaved beard's shadow: the roots under the skin, cooler than it, and specks of them close up.
    float beard = roots.b * Stubble;
    float speck = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 31.0, DX * 31.0, DY * 31.0).r;
    Base = lerp(Base, lerp(Base * float3(0.60, 0.66, 0.74), HairColour, 0.18), beard * (0.55 + 0.75 * saturate(speck * 1.6 - 0.2)));
  }
}
// Livelier skin (SkinClose 2, Pawns.SkinLively; skin-rules.md "Livelier skin"): more shine where a face is moist, deeper pores, more blood and unevenness.
float Lively = saturate(Close - 1.0);
Close = saturate(Close);
Gloss = max(Gloss, 0.5 * Lively);
// Makeup and lips (tools/makehuman/makeup_sheet.py: AREA): where each colour goes is one sheet, which colour and how much is
// the person's own. Lips are never dry skin: everybody's hold a little shine.
float lips = 0.0, sheen = 0.0;
[branch] if (Lifelike > 0.5 && UV.x > 0.78 && UV.x < 0.93)
{
  float2 face = (float2(UV.x, UV.y < 0.5166 ? 1.0332 - UV.y : UV.y) - float2(0.7800, 0.5166)) / 0.1500;
  [branch] if (face.y < 0.995)
  {
    // The outer corner of the eye: skin pictures carry a painted or baked shadow there that reads as a smudge. What is darker
    // than the temple beside it is brought most of the way up to it; the lids' own fold still shades it.
    float2 beside = (face * 0.1500 + float2(0.7800, 0.5166) - float2(0.8382, 0.5672)) / float2(0.0062, 0.0090);
    float heal = saturate(1.25 - dot(beside, beside) * 1.25);
    [branch] if (heal > 0.0)
    {
      float2 temple = float2(0.8377, UV.y < 0.5166 ? 0.4532 : 0.5800);
      float3 clear = Texture2DSampleLevel(LipTex, View.MaterialTextureBilinearClampedSampler, temple, 6).rgb;
      float3 here = Texture2DSampleLevel(LipTex, View.MaterialTextureBilinearClampedSampler, UV, 4).rgb;
      Base *= lerp(1.0, clamp(clear / max(here, 0.001), 1.0, 2.5), heal * 0.8);
    }
    // And under the inner corner, where the scan's own lid line landed on the cheek as a brown smudge. The cheek below sets the tone.
    float2 inner = (float2(UV.x, face.y * 0.1500 + 0.5166) - float2(0.8495, 0.5385)) / float2(0.0082, 0.0125);
    float mend = smoothstep(0.0, 1.0, saturate(1.25 - dot(inner, inner) * 1.25));
    [branch] if (mend > 0.0)
    {
      // The cheek's picture in the person's own tone, as the tint makes it: the raw picture alone is a pale patch on dark skin.
      float2 cheek = float2(0.8690, UV.y < 0.5166 ? 0.4862 : 0.5470);
      float3 clear = Texture2DSampleLevel(LipTex, View.MaterialTextureBilinearClampedSampler, cheek, 6).rgb / max(LipAvg.rgb, 0.0001);
      float3 here = Texture2DSampleGrad(LipTex, View.MaterialTextureBilinearClampedSampler, UV, DX, DY).rgb;
      float3 round1 = Texture2DSampleLevel(LipTex, View.MaterialTextureBilinearClampedSampler, UV, 3).rgb;
      Base = lerp(Base, SKIN_MAP(clear) * Skin * 0.96 * clamp(SKIN_LUM(here) / max(SKIN_LUM(round1), 0.001), 0.92, 1.08), mend);
    }
    float4 paint = Texture2DSampleGrad(MakeupMap, View.MaterialTextureBilinearClampedSampler, face, DX / 0.1500, DY / 0.1500);
    // Powder lets the skin through; pencil and lipstick cover it.
    Base = lerp(Base, lerp(ShadowColour.rgb, Base * ShadowColour.rgb * 2.0, 0.35), paint.r * ShadowColour.a * 0.85);
    Base = lerp(Base, ShadowColour.rgb * 0.12 + 0.004, paint.g * Liner * 0.92);
    Base *= 1.0 + paint.b * Blush * (float3(1.03, 0.60, 0.62) - 1.0);
    lips = paint.a;
    float light = SKIN_LUM(Base) / max(SKIN_LUM(Skin), 0.02);
    // On dark skin the lower lip is often a good deal pinker than the upper one; lipstick (a high alpha) evens that out.
    float dark = saturate((0.42 - SKIN_LUM(Skin)) / 0.30) * saturate((0.90 - LipColour.a) * 10.0);
    LipColour.rgb *= lerp(1.0, float3(1.34, 1.02, 1.08), smoothstep(0.9060, 0.9140, UV.x) * dark);
    Base = lerp(Base, LipColour.rgb * lerp(1.0, saturate(light), 0.6), lips * LipColour.a);
    Skin = lerp(Skin, LipColour.rgb, lips * LipColour.a);
    sheen = lips * Gloss;
    OutRough = R = lerp(lerp(R, 0.50, 0.5 * paint.r * ShadowColour.a), lerp(0.42, 0.24, Gloss), lips);
    OutSpec = S = lerp(S, 0.5, lips);
  }
}
)HLSL")
TEXT(R"HLSL(// Fine detail only close up: how much of the texture one pixel spans (0.002 is about 2 m away, 0.005 about 5 m).
float span = max(length(DX), length(DY));
float shown = span > 0.0 ? 1.0 - smoothstep(0.002, 0.005, span) : 0.0;
[branch] if (shown < 0.004) return SKIN_LIGHT(Base);

float deep = saturate((0.60 - dot(Skin, float3(0.3, 0.59, 0.11))) / 0.52);
float4 body = Texture2DSampleGrad(BodyMap, View.MaterialTextureBilinearClampedSampler, UV, DX, DY);
float flush = (body.r - 0.2) / 0.8;

// Hands and feet have their own finer sheet, drawn for the left ones; the right ones read it mirrored.
bool foot = UV.y > 0.828 && UV.x < (UV.y < 0.905 ? 0.359 : 0.372);
float2 at = UV;
float side = 1.0;
if (foot) { if (at.x < 0.194723) { at.x = 0.389446 - at.x; side = -1.0; } }
else if (at.x < 0.562205) { at.x = 1.12441 - at.x; side = -1.0; }
float4 area = foot ? float4(0.1950, 0.8100, 0.1900, 0.1900) : float4(0.5650, 0.7900, 0.2100, 0.2100);
float2 sheet = (at - area.xy) / area.zw;
float own = 0.0, nail = 0.0, white = 0.0, grime = 0.0, palm = 0.0;
float2 bump = 0.0;
[branch] if (UV.y > 0.80 && all(sheet > 0.002) && all(sheet < 0.998))
{
  float2 suv = float2(sheet.x * 0.5 + (foot ? 0.5 : 0.0), sheet.y);
  float2 k = float2(0.5, 1.0) / area.zw;
  float4 hn = Texture2DSampleGrad(HandN, View.MaterialTextureBilinearClampedSampler, suv, DX * k, DY * k);
  float4 hm = Texture2DSampleGrad(HandM, View.MaterialTextureBilinearClampedSampler, suv, DX * k, DY * k);
  own = hm.a; nail = hm.r * own; white = hm.g * own; grime = hm.b * own; palm = hn.a * own;
  bump = (hn.rg * 2.0 - 1.0) * float2(side, 1.0) * own;
  flush = lerp(flush, (hn.b - 0.2) / 0.8, own);
}

// Uneven tone, sharp up close: patches where the blood shows, smaller ones over them, and slow warm and cool shifts. On
// hands and feet the old blurred paint makes way for the person's own skin and keeps only a hint of its colours.
float2 spot = float2(Seed, Seed * 1.7);
float big = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 5.0 + spot, DX * 5.0, DY * 5.0).a * 2.0 - 1.0;
float little = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 14.0 + spot * 2.3, DX * 14.0, DY * 14.0).a * 2.0 - 1.0;
float slow = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 1.3 + spot * 4.1, DX * 1.3, DY * 1.3).a * 2.0 - 1.0;
float mottle = (big * 0.6 + little * 0.4) * (1.0 - 0.35 * deep);
float3 clean = Skin * lerp(float3(1.0, 1.0, 1.0), clamp(Base / max(Skin, 0.01), 0.6, 1.25), 0.25);
clean *= 1.0 + palm * (1.0 - deep) * float3(0.03, -0.03, -0.17);
clean = lerp(clean, Skin * 0.4 + float3(0.40, 0.235, 0.17) * 0.6, palm * deep * 0.75);
float3 c = lerp(Base, clean, own * 0.88);
c *= 1.0 - mottle * lerp(lerp(0.45, 0.60, Lively), 1.0, own) * float3(0.09, 0.38, 0.34);
c *= 1.0 + slow * (1.0 + 0.8 * Lively) * float3(0.03, 0.0, -0.07);
// A face is not one colour or one shine: yellower and drier over the forehead, cooler round the mouth and jaw, thin bluish skin
// under the eyes, red wings of the nose; moist on top of the cheekbones, down the nose and on the lids. Soft, and broken up by
// the same mottling, so no area has an edge. Measured on the shared sheet; x runs down the face, y out from its middle.
float moist = 0.0, thin = 0.0, temple = 0.0;
[branch] if (Lifelike > 0.5 && UV.x > 0.76 && UV.x < 0.96 && abs(UV.y - 0.5166) < 0.12)
{
  float2 f = float2(UV.x, abs(UV.y - 0.5166));
  float brow = saturate(1.0 - smoothstep(0.800, 0.822, f.x)) * (1.0 - smoothstep(0.050, 0.095, f.y));
  float jaw = smoothstep(0.885, 0.915, f.x) * (1.0 - smoothstep(0.050, 0.100, f.y));
  float2 u = (f - float2(0.8470, 0.0300)) / float2(0.0075, 0.0170);
  thin = saturate(1.0 - dot(u, u));
  float2 w = (f - float2(0.8830, 0.0135)) / float2(0.0085, 0.0085);
  float wing = saturate(1.0 - dot(w, w));
  temple = smoothstep(0.055, 0.100, f.y) * (1.0 - smoothstep(0.900, 0.930, f.x)) * (1.0 - smoothstep(0.108, 0.120, f.y));
  float broken = 1.0 + 0.6 * big + 0.4 * little;
  float pale = 1.0 - 0.55 * deep;
  c *= 1.0 + brow * broken * pale * (float3(1.012, 1.005, 0.930) - 1.0);
  c *= 1.0 + jaw * broken * pale * (1.0 - lips) * (float3(0.965, 0.985, 0.985) - 1.0);
  c *= 1.0 + thin * broken * pale * (float3(0.950, 0.915, 0.950) - 1.0);
  // The lids are the thinnest skin of all: a shade darker and rosier than the face, never paler.
  float2 lid = (f - float2(0.8325, 0.0427)) / float2(0.0125, 0.0220);
  c *= 1.0 + Close * saturate(1.6 - 1.6 * dot(lid, lid)) * broken * pale * (float3(0.93, 0.82, 0.82) - 1.0);
  c *= 1.0 + wing * broken * pale * Flush * (float3(1.00, 0.80, 0.78) - 1.0);
  float2 h = (f - float2(0.8530, 0.0520)) / float2(0.0110, 0.0210);
  float2 n = (f - float2(0.8640, 0.0000)) / float2(0.0220, 0.0050);
  moist = max(saturate(1.0 - dot(h, h)), 0.8 * saturate(1.0 - dot(n, n))) * (1.0 - lips);
  // The lids, the middle of the forehead and the chin shine a little too.
  float2 top = (f - float2(0.8020, 0.0000)) / float2(0.0170, 0.0380);
  float2 chin = (f - float2(0.9420, 0.0000)) / float2(0.0100, 0.0180);
  moist = max(moist, Lively * (1.0 - lips) * max(0.6 * saturate(1.6 - 1.6 * dot(lid, lid)), 0.5 * max(saturate(1.0 - dot(top, top)), saturate(1.0 - dot(chin, chin)))));
}
// The last step to skin: a grain of tiny colour differences between the pores, and the pores themselves, each a dark
// reddish dot, large and many on the nose and inner cheeks, small elsewhere. Only within about a metre.
float near = shown * (span > 0.0 ? 1.0 - smoothstep(0.0004, 0.0012, span) : 0.0);
float pore = 0.0, cave = 0.0;
[branch] if (near > 0.01 && Lifelike > 0.5)
{
  float grain = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 37.0 + spot * 3.3, DX * 37.0, DY * 37.0).a * 2.0 - 1.0;
  float dot1 = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 19.0 + spot * 1.9, DX * 19.0, DY * 19.0).r;
  pore = saturate((dot1 - 0.62 + 0.45 * body.b) * 2.6) * (0.30 + 0.70 * body.b) * (1.0 - nail) * (1.0 - palm) * near;
  c *= 1.0 + grain * near * (1.0 - 0.4 * deep) * float3(0.045, 0.085, 0.080);
  c *= 1.0 + pore * lerp(0.55, 0.40, deep) * (float3(0.74, 0.52, 0.46) - 1.0);
  // Within arm's length: the net of fine furrows and the pores in it (tools/makehuman/skin_micro.py), six times finer than any picture of a
  // whole face holds. Laid twice, the second turned a quarter and larger, so no repeat shows. face_preview.py does the same.
  float close = Close * (1.0 - smoothstep(0.00025, 0.00070, span));
  [branch] if (close > 0.01)
  {
    float4 m1 = Texture2DSampleGrad(MicroMap, View.MaterialTextureBilinearWrapedSampler, UV * 50.0, DX * 50.0, DY * 50.0);
    float4 m2 = Texture2DSampleGrad(MicroMap, View.MaterialTextureBilinearWrapedSampler, UV.yx * 31.0, DX.yx * 31.0, DY.yx * 31.0);
    float micro = close * (1.0 + 0.35 * Lively) * (0.62 + 0.45 * body.b) * (1.0 - 0.45 * thin) * (1.0 - 0.55 * lips) * (1.0 - nail) * (1.0 - 0.5 * own);
    bump += ((m1.rg * 2.0 - 1.0) * 0.75 + (m2.gr * 2.0 - 1.0) * 0.55) * micro;
    cave = ((m1.b - 0.5) * 0.75 + (m2.b - 0.5) * 0.55) * micro;
    c *= 1.0 + cave * float3(0.50, 0.85, 0.90) * (1.0 - 0.35 * deep);
  }
  // A real face's own relief: pores, the creases of the lips, the lines beside nose and mouth (tools/makehuman/face_relief.py).
  float2 real = (float2(UV.x, UV.y < 0.5166 ? 1.0332 - UV.y : UV.y) - float2(0.7000, 0.5166)) / 0.2600;
  [branch] if (all(real > 0.0) && all(real < 0.995))
  {
    float4 fine = Texture2DSampleGrad(ReliefMap, View.MaterialTextureBilinearClampedSampler, real, DX / 0.2600, DY / 0.2600);
    float much = near * (1.0 - 0.35 * deep * (1.0 - lips) * (1.0 - 0.7 * Lively)) * lerp(lerp(lerp(1.0, 0.7, Close), 1.25, Lively) * (0.75 + 0.35 * Age) * (1.0 - 0.45 * thin) * (1.0 + 0.30 * body.b), 1.25, lips);
    bump += (fine.rg * 2.0 - 1.0) * float2(1.0, UV.y < 0.5166 ? -1.0 : 1.0) * much;
    // Wet lips shine on the ridges between the creases, not in them: many small glints, never one smooth blob.
    float ridge = saturate((fine.b - 0.40) * 5.0);
    R = lerp(R, lerp(0.42, lerp(0.46, 0.17, ridge), Gloss), lips * near);
    c *= 1.0 + saturate((0.5 - fine.b) * 2.4) * much * lerp(0.50, 0.35, deep) * (float3(0.70, 0.50, 0.45) - 1.0);
  }
}

// Blood near the surface: fingertips, knuckles, elbows, knees, ears, nose, cheeks; and the veins, faint and blue.
float3 red = lerp(float3(1.0, 0.62, 0.60), lerp(float3(0.70, 0.54, 0.50), float3(0.90, 0.68, 0.66), palm), deep);
c *= 1.0 + clamp(flush * Flush * (1.0 + 0.45 * Lively) * (1.0 + 0.5 * mottle) * (1.0 + 0.25 * own), -0.25, 1.1) * (red - 1.0);
c *= 1.0 + body.g * Veins * (1.0 - nail) * (1.0 - palm) * (1.0 - 0.6 * deep) * (float3(0.60, 0.84, 1.02) - 1.0);

// Freckles where the sun gets, moles anywhere but palms, soles and nails; the ranked dots appear one by one.
[branch] if (Freckles > 0.01 && body.b > 0.01)
{
  float2 o1 = float2(Seed, Seed * 1.7) * 3.1;
  float2 o2 = float2(Seed, Seed * 1.7) * 5.3;
  float f1 = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 4.0 + o1, DX * 4.0, DY * 4.0).r;
  float f2 = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 6.7 + o2, DX * 6.7, DY * 6.7).r;
  float dots = max(saturate((f1 - 1.0 + Freckles) * 3.2), 0.7 * saturate((f2 - 1.0 + Freckles * 0.8) * 3.2));
  c *= 1.0 + dots * body.b * (1.0 - palm) * (1.0 - nail) * (1.0 - 0.5 * deep) * 0.9 * (float3(0.66, 0.45, 0.32) - 1.0);
}
float mole = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 2.3 + float2(Seed, Seed * 1.7) * 7.7, DX * 2.3, DY * 2.3).g;
c *= 1.0 + saturate((mole - 1.0 + Moles) * 5.0) * step(0.01, Moles) * (1.0 - nail) * (1.0 - palm) * 0.9 * (float3(0.42, 0.27, 0.20) - 1.0);

// Short hairs on forearms and shins, along the limb (the arms lie across the texture, the legs down it).
bool mouth = all(abs(UV - float2(0.9100, 0.5175)) < float2(0.0300, 0.0425));
[branch] if (!mouth && Hair * body.a > 0.01)
{
  bool leg = UV.y >= 0.27;
  float h = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, (leg ? UV.yx : UV) * 13.0 + float2(Seed, 0.0),
    (leg ? DX.yx : DX) * 13.0, (leg ? DY.yx : DY) * 13.0).b;
  c = lerp(c, HairColour, saturate(saturate(h * 1.4) * body.a * Hair * (1.0 - own)) * 0.85);
}

)HLSL")
TEXT(R"HLSL(// Creases hold a little shade, more with age and dirt; then the nails, each person's a little different: how pink the
// bed is, how white the tip, how shiny. Dirt goes under their edges.
float own1 = frac(Seed * 7.31);
float own2 = frac(Seed * 13.73);
c *= 1.0 + saturate(grime * (1.0 - nail) * (0.36 + 0.20 * palm + 0.25 * Age + 0.5 * Dirt)) * (float3(0.72, 0.52, 0.46) - 1.0);
float3 bed = lerp(Skin * float3(1.0, 0.66 + 0.10 * own2, 0.68 + 0.08 * own2), Skin * 0.75 + float3(0.46, 0.25, 0.21) * 0.20, deep);
bed *= 1.0 - mottle * float3(0.03, 0.09, 0.08);
bed = lerp(bed, float3(0.72, 0.63, 0.52) * (1.0 - 0.45 * deep), white * (0.45 + 0.30 * own1) * (1.0 - 0.2 * deep));
c = lerp(c, bed, nail * 0.92);
c *= 1.0 + saturate(nail * grime * (0.30 + Dirt)) * (lerp(float3(0.62, 0.42, 0.36), float3(0.30, 0.22, 0.16), saturate(Dirt * 1.5)) - 1.0);

// Lips: their own colour runs on over the inner edge, then darkens into wet gum. The scan leaves a pale ring there.
float wet = 0.0;
[branch] if (mouth && body.a > 0.02)
{
  float3 at0 = Texture2DSampleLevel(LipTex, View.MaterialTextureBilinearClampedSampler, float2(0.8997, 0.5170), 3).rgb;
  float3 at1 = Texture2DSampleLevel(LipTex, View.MaterialTextureBilinearClampedSampler, float2(0.9204, 0.5170), 3).rgb;
  float3 lip = (at0 + at1) * 0.5 / max(LipAvg.rgb, 0.0001);
  float l = max(dot(lip, float3(0.3, 0.59, 0.11)), 0.0001);
  lip = lerp(lip, float3(pow(l, 0.6), l, pow(l, 1.25)), 0.7) * Skin * float3(0.94, 0.82, 0.83) * (1.0 - mottle * float3(0.03, 0.08, 0.07));
  float3 gum = lerp(lip * float3(0.62, 0.50, 0.50), float3(0.20, 0.085, 0.080), 0.40);
  c *= lerp(float3(1.0, 1.0, 1.0), float3(1.0, 0.89, 0.90), smoothstep(0.02, 0.35, body.a) * (1.0 - 0.6 * deep));
  c = lerp(c, lip, smoothstep(0.45, 0.64, body.a));
  c = lerp(c, gum, smoothstep(0.74, 0.96, body.a));
  wet = smoothstep(0.50, 0.85, body.a);
}

float keep = 1.0 - own * (0.55 + 0.4 * nail) * shown;
OutNormal = normalize(float3(OutNormal.xy * keep + bump * (1.0 + 0.45 * Age * (1.0 - nail)) * shown, OutNormal.z));
// Shine is uneven too: oil on the nose, forehead and cheeks, dry palms, smooth nails, wet inner lips.
float rough = R - Oil * 0.12 * body.b * (1.0 - own) * (1.0 - lips) + (0.03 * palm + 0.07 * deep) * own - little * 0.05 + slow * 0.04;
rough += 0.09 * Close * (1.0 - 0.7 * Lively) * temple - 0.45 * cave + pore * 0.10 - moist * lerp(0.13, 0.32, Lively) * (0.8 + 0.4 * little);
rough = lerp(lerp(rough, 0.28 + 0.12 * own2, nail), 0.24, wet * (1.0 - sheen));
OutRough = lerp(R, rough, shown);
OutSpec = lerp(S, 0.5, max(max(nail, wet), 0.8 * moist * Lively) * shown);
// Down too fine to see one by one lights up where skin turns away from the eye: the soft edge a face has and a doll hasn't.
if (Lifelike > 0.5)
{
  float rim = SKIN_RIM;
  c *= 1.0 + rim * rim * rim * 0.30 * (1.0 - lips) * (1.0 - nail) * (1.0 - 0.4 * deep);
}
c = lerp(Base, c, shown);
return SKIN_LIGHT(c);
)HLSL");

	// The creases of the face are there at rest too on an older face (forehead, brow furrow, smile, nose).
	const TCHAR* const SkinRulesAgeCode = TEXT("return max(Weights, saturate(Age) * On * float4(0.35, 0.25, 0.45, 0.10));");

	template <typename T>
	T* SkinRulesNode(UMaterial* Material, const TCHAR* Name, int32 X, int32 Y)
	{
		T* Node = Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
		Node->Desc = FString(SkinRulesTag) + Name;
		return Node;
	}

	bool SkinRulesTagged(const UMaterialExpression* Expression)
	{
		return Expression && Expression->Desc.StartsWith(SkinRulesTag);
	}

	UMaterialExpressionCustom* SkinRulesFind(UMaterial* Material, const TCHAR* Description)
	{
		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			auto* Custom = Cast<UMaterialExpressionCustom>(Expression);
			if (Custom && Custom->Description == Description)
			{
				return Custom;
			}
		}
		return nullptr;
	}

	FExpressionInput* SkinRulesInput(UMaterialExpressionCustom* Custom, const TCHAR* Name)
	{
		for (FCustomInput& Input : Custom->Inputs)
		{
			if (Input.InputName == Name)
			{
				return &Input.Input;
			}
		}
		return nullptr;
	}

	void SkinRulesAdd(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(Output, From);
	}

	/** One place where the rules go into the skin's own chain: they read what fed it, and it reads them. */
	struct FSkinRulesJoint
	{
		const TCHAR* Name;      // our node there, and the rules' input that takes what was there before
		const TCHAR* Consumer;  // MakeHumanArt's node (its Description) and which of its inputs
		const TCHAR* Input;
	};
	// The colour and bumps go under the tattoos and scars, the sheen under the wetness: those, dents and blood lie on top.
	const FSkinRulesJoint SkinRulesJoints[] = {
		{TEXT("Base"), TEXT("SkinMarkings"), TEXT("Base")},
		{TEXT("N"), TEXT("SkinMarkingsNormal"), TEXT("Base")},
		{TEXT("R"), TEXT("WetRoughness"), TEXT("Base")},
	};

	/** Takes the rules out again, every joint back to what fed it before. */
	void SkinRulesStrip(UMaterial* Material)
	{
		UMaterialExpressionCustom* Main = SkinRulesFind(Material, SkinRulesTag);
		if (Main)
		{
			for (const FSkinRulesJoint& Joint : SkinRulesJoints)
			{
				UMaterialExpressionCustom* Consumer = SkinRulesFind(Material, Joint.Consumer);
				FExpressionInput* Into = Consumer ? SkinRulesInput(Consumer, Joint.Input) : nullptr;
				const FExpressionInput* Before = SkinRulesInput(Main, Joint.Name);
				if (Into && Before && SkinRulesTagged(Into->Expression))
				{
					Into->Connect(Before->OutputIndex, Before->Expression);
				}
			}
			FExpressionInput& Specular = Material->GetEditorOnlyData()->Specular;
			const FExpressionInput* SpecularBefore = SkinRulesInput(Main, TEXT("S"));
			if (SpecularBefore && SkinRulesTagged(Specular.Expression))
			{
				Specular.Connect(SpecularBefore->OutputIndex, SpecularBefore->Expression);
			}
		}
		UMaterialExpressionCustom* AgeLines = SkinRulesFind(Material, TEXT("SkinRulesAgeLines"));
		UMaterialExpressionCustom* Wrinkles = SkinRulesFind(Material, TEXT("SkinWrinkles"));
		if (AgeLines && Wrinkles)
		{
			FExpressionInput* Into = SkinRulesInput(Wrinkles, TEXT("Weights"));
			const FExpressionInput* Before = SkinRulesInput(AgeLines, TEXT("Weights"));
			if (Into && Before && Into->Expression == AgeLines)
			{
				Into->Connect(Before->OutputIndex, Before->Expression);
			}
		}
		TArray<UMaterialExpression*> Gone;
		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			if (SkinRulesTagged(Expression))
			{
				Gone.Add(Expression);
			}
		}
		for (UMaterialExpression* Expression : Gone)
		{
			UMaterialEditingLibrary::DeleteMaterialExpression(Material, Expression);
		}
	}

	/** A node that hands one of the rules' results on, so everything after it reads a plain first output. */
	UMaterialExpressionCustom* SkinRulesPass(UMaterial* Material, UMaterialExpressionCustom* Main, const TCHAR* Name, int32 Output, ECustomMaterialOutputType Type, int32 Y)
	{
		auto* Pass = SkinRulesNode<UMaterialExpressionCustom>(Material, Name, -2200, Y);
		Pass->Description = FString(SkinRulesTag) + TEXT("Out") + Name;
		Pass->OutputType = Type;
		Pass->Code = TEXT("return V;");
		Pass->Inputs.Reset();
		SkinRulesAdd(Pass, TEXT("V"), Main, Output);
		return Pass;
	}

	struct FSkinRulesTextures
	{
		UTexture2D* HandN = nullptr;
		UTexture2D* HandM = nullptr;
		UTexture2D* Body = nullptr;
		UTexture2D* Tile = nullptr;
		UTexture2D* Scalp = nullptr;
		UTexture2D* Makeup = nullptr;
		UTexture2D* Relief = nullptr;
		UTexture2D* Micro = nullptr;
		UMaterialParameterCollection* Switch = nullptr;
	};

	bool SkinRulesAddTo(UMaterial* Material, const FSkinRulesTextures& Textures)
	{
		FExpressionInput* Into[UE_ARRAY_COUNT(SkinRulesJoints)] = {};
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(SkinRulesJoints)); ++i)
		{
			UMaterialExpressionCustom* Consumer = SkinRulesFind(Material, SkinRulesJoints[i].Consumer);
			Into[i] = Consumer ? SkinRulesInput(Consumer, SkinRulesJoints[i].Input) : nullptr;
			if (!Into[i] || !Into[i]->Expression)
			{
				UE_LOG(LogSkinRules, Error, TEXT("%s has no %s with its %s connected"), *Material->GetName(), SkinRulesJoints[i].Consumer, SkinRulesJoints[i].Input);
				return false;
			}
		}
		FExpressionInput& Specular = Material->GetEditorOnlyData()->Specular;
		UMaterialExpression* SkinColour = nullptr;
		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			auto* Vector = Cast<UMaterialExpressionVectorParameter>(Expression);
			if (Vector && Vector->ParameterName == PawnLooksParamSkinColor)
			{
				SkinColour = Vector;
			}
		}
		if (!SkinColour || !Specular.Expression)
		{
			UE_LOG(LogSkinRules, Error, TEXT("%s has no skin colour or specular"), *Material->GetName());
			return false;
		}

		auto* Main = SkinRulesNode<UMaterialExpressionCustom>(Material, TEXT(""), -2600, 5000);
		Main->Description = SkinRulesTag;
		Main->OutputType = CMOT_Float3;
		Main->Code = SkinRulesCode;
		Main->Inputs.Reset();
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(SkinRulesJoints)); ++i)
		{
			SkinRulesAdd(Main, SkinRulesJoints[i].Name, Into[i]->Expression, Into[i]->OutputIndex);
		}
		SkinRulesAdd(Main, TEXT("S"), Specular.Expression, Specular.OutputIndex);
		SkinRulesAdd(Main, TEXT("Skin"), SkinColour);
		// The lips' own colour, read from the skin picture as the mouth fix (SkinMouthChin) does.
		UMaterialExpressionCustom* Mouth = SkinRulesFind(Material, TEXT("SkinMouthChin"));
		const FExpressionInput* LipTexture = Mouth ? SkinRulesInput(Mouth, TEXT("Tex")) : nullptr;
		const FExpressionInput* LipAverage = Mouth ? SkinRulesInput(Mouth, TEXT("Avg")) : nullptr;
		if (!LipTexture || !LipTexture->Expression || !LipAverage || !LipAverage->Expression)
		{
			UE_LOG(LogSkinRules, Error, TEXT("%s has no SkinMouthChin with its picture connected"), *Material->GetName());
			return false;
		}
		SkinRulesAdd(Main, TEXT("LipTex"), LipTexture->Expression, LipTexture->OutputIndex);
		SkinRulesAdd(Main, TEXT("LipAvg"), LipAverage->Expression, LipAverage->OutputIndex);
		auto* UV = SkinRulesNode<UMaterialExpressionTextureCoordinate>(Material, TEXT("UV"), -3300, 5000);
		auto* AcrossX = SkinRulesNode<UMaterialExpressionDDX>(Material, TEXT("DX"), -3000, 5050);
		AcrossX->Value.Connect(0, UV);
		auto* AcrossY = SkinRulesNode<UMaterialExpressionDDY>(Material, TEXT("DY"), -3000, 5100);
		AcrossY->Value.Connect(0, UV);
		SkinRulesAdd(Main, TEXT("UV"), UV);
		SkinRulesAdd(Main, TEXT("DX"), AcrossX);
		SkinRulesAdd(Main, TEXT("DY"), AcrossY);
		auto* Switch = SkinRulesNode<UMaterialExpressionCollectionParameter>(Material, TEXT("On"), -3000, 4900);
		Switch->Collection = Textures.Switch;
		Switch->ParameterName = SkinDetailOnParam;
		Switch->ParameterId = Textures.Switch->GetParameterId(SkinDetailOnParam);
		SkinRulesAdd(Main, TEXT("On"), Switch);
		auto* Lifelike = SkinRulesNode<UMaterialExpressionCollectionParameter>(Material, TEXT("Lifelike"), -3000, 4800);
		Lifelike->Collection = Textures.Switch;
		Lifelike->ParameterName = LifelikeOnParam;
		Lifelike->ParameterId = Textures.Switch->GetParameterId(LifelikeOnParam);
		SkinRulesAdd(Main, TEXT("Lifelike"), Lifelike);
		int32 Y = 5150;
		const auto AddMap = [&](const TCHAR* Input, const TCHAR* Parameter, UTexture2D* Texture)
		{
			auto* Map = SkinRulesNode<UMaterialExpressionTextureObjectParameter>(Material, Input, -3000, Y);
			Map->ParameterName = Parameter;
			Map->Texture = Texture;
			Map->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Texture);
			SkinRulesAdd(Main, Input, Map);
			Y += 120;
		};
		AddMap(TEXT("HandN"), TEXT("SkinHandNormal"), Textures.HandN);
		AddMap(TEXT("HandM"), TEXT("SkinHandMasks"), Textures.HandM);
		AddMap(TEXT("BodyMap"), TEXT("SkinBodyMasks"), Textures.Body);
		AddMap(TEXT("TileMap"), TEXT("SkinTile"), Textures.Tile);
		AddMap(TEXT("ScalpMap"), TEXT("SkinScalpRoots"), Textures.Scalp);
		AddMap(TEXT("MakeupMap"), TEXT("SkinMakeup"), Textures.Makeup);
		AddMap(TEXT("ReliefMap"), TEXT("SkinRelief"), Textures.Relief);
		AddMap(TEXT("MicroMap"), TEXT("SkinMicro"), Textures.Micro);
		// Per person, set on the pawn's own skin instance by CreatorApply (SmokeTestCreator.cpp). These are for anyone else.
		UMaterialExpressionScalarParameter* AgeParameter = nullptr;
		const FString LifelikeScalpName = LifelikeScalpParam.ToString();
		const FString LifelikeStubbleName = LifelikeStubbleParam.ToString();
		const FString LifelikeLinerName = LifelikeLinerParam.ToString();
		const FString LifelikeBlushName = LifelikeBlushParam.ToString();
		const FString LifelikeGlossName = LifelikeGlossParam.ToString();
		const struct { const TCHAR* Input; const TCHAR* Parameter; float Default; } Scalars[] = {
			{TEXT("Freckles"), TEXT("SkinFreckles"), 0.10f}, {TEXT("Moles"), TEXT("SkinMoles"), 0.30f}, {TEXT("Veins"), TEXT("SkinVeins"), 0.40f},
			{TEXT("Hair"), TEXT("SkinBodyHair"), 0.15f}, {TEXT("Flush"), TEXT("SkinFlush"), 0.90f}, {TEXT("Dirt"), TEXT("SkinNailDirt"), 0.15f},
			{TEXT("Age"), TEXT("SkinAge"), 0.0f}, {TEXT("Seed"), TEXT("SkinSeed"), 0.37f}, {TEXT("Close"), TEXT("SkinClose"), 0.0f}, {TEXT("Oil"), TEXT("SkinOil"), 0.40f},
			{TEXT("Muscle"), TEXT("MuscleDefinition"), 0.0f}, {TEXT("Scalp"), *LifelikeScalpName, 0.0f},
			{TEXT("Stubble"), *LifelikeStubbleName, 0.0f},
			{TEXT("Liner"), *LifelikeLinerName, 0.0f}, {TEXT("Blush"), *LifelikeBlushName, 0.0f}, {TEXT("Gloss"), *LifelikeGlossName, 0.35f}};
		for (const auto& Scalar : Scalars)
		{
			auto* Parameter = SkinRulesNode<UMaterialExpressionScalarParameter>(Material, Scalar.Input, -3000, Y);
			Parameter->ParameterName = Scalar.Parameter;
			Parameter->DefaultValue = Scalar.Default;
			SkinRulesAdd(Main, Scalar.Input, Parameter);
			if (FCString::Strcmp(Scalar.Input, TEXT("Age")) == 0)
			{
				AgeParameter = Parameter;
			}
			Y += 80;
		}
		auto* HairColour = SkinRulesNode<UMaterialExpressionVectorParameter>(Material, TEXT("HairColour"), -3000, Y);
		HairColour->ParameterName = TEXT("SkinHairColour");
		HairColour->DefaultValue = FLinearColor(0.045f, 0.027f, 0.016f);
		SkinRulesAdd(Main, TEXT("HairColour"), HairColour);
		// Makeup: a colour each, and how much of it in the alpha (none until somebody wears it). The whole colour goes in.
		for (const auto& Paint : {TPair<const TCHAR*, FName>(TEXT("ShadowColour"), LifelikeShadowParam), TPair<const TCHAR*, FName>(TEXT("LipColour"), LifelikeLipParam)})
		{
			Y += 160;
			auto* Colour = SkinRulesNode<UMaterialExpressionVectorParameter>(Material, Paint.Key, -3000, Y);
			Colour->ParameterName = Paint.Value;
			Colour->DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
			SkinRulesAdd(Main, Paint.Key, Colour, 5);  // RGBA, after RGB, R, G, B and A
		}
		// Muscle relief by body (docs/design/skin-rules.md "Muscle relief"): flat until a base brings its own.
		auto* Muscle = SkinRulesNode<UMaterialExpressionTextureSampleParameter2D>(Material, TEXT("MuscleN"), -3000, Y + 200);
		Muscle->ParameterName = TEXT("MuscleNormal");
		Muscle->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineMaterials/FlatNormal.FlatNormal"));
		Muscle->SamplerType = SAMPLERTYPE_Normal;
		Muscle->SamplerSource = SSM_Clamp_WorldGroupSettings;  // shares a sampler: a material may have 16 of its own
		SkinRulesAdd(Main, TEXT("MuscleN"), Muscle);

		const struct { const TCHAR* Name; ECustomMaterialOutputType Type; } Outputs[] = {
			{TEXT("OutNormal"), CMOT_Float3}, {TEXT("OutRough"), CMOT_Float1}, {TEXT("OutSpec"), CMOT_Float1}};
		for (const auto& Output : Outputs)
		{
			FCustomOutput& Out = Main->AdditionalOutputs.AddDefaulted_GetRef();
			Out.OutputName = Output.Name;
			Out.OutputType = Output.Type;
		}
		Main->RebuildOutputs();

		Into[0]->Connect(0, SkinRulesPass(Material, Main, TEXT("Colour"), 0, CMOT_Float3, 5000));
		Into[1]->Connect(0, SkinRulesPass(Material, Main, TEXT("Normal"), 1, CMOT_Float3, 5200));
		Into[2]->Connect(0, SkinRulesPass(Material, Main, TEXT("Rough"), 2, CMOT_Float1, 5400));
		Specular.Connect(0, SkinRulesPass(Material, Main, TEXT("Spec"), 3, CMOT_Float1, 5600));

		if (UMaterialExpressionCustom* Wrinkles = SkinRulesFind(Material, TEXT("SkinWrinkles")))
		{
			if (FExpressionInput* Weights = SkinRulesInput(Wrinkles, TEXT("Weights")); Weights && Weights->Expression)
			{
				auto* AgeLines = SkinRulesNode<UMaterialExpressionCustom>(Material, TEXT("AgeLines"), -2600, 4700);
				AgeLines->Description = TEXT("SkinRulesAgeLines");
				AgeLines->OutputType = CMOT_Float4;
				AgeLines->Code = SkinRulesAgeCode;
				AgeLines->Inputs.Reset();
				SkinRulesAdd(AgeLines, TEXT("Weights"), Weights->Expression, Weights->OutputIndex);
				SkinRulesAdd(AgeLines, TEXT("Age"), AgeParameter);
				SkinRulesAdd(AgeLines, TEXT("On"), Switch);
				Weights->Connect(0, AgeLines);
			}
		}
		return true;
	}

	bool SkinRulesSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		if (!bSaved)
		{
			UE_LOG(LogSkinRules, Error, TEXT("Could not save %s"), *Package->GetName());
		}
		return bSaved;
	}

	/** The "New skin detail" and "Lifelike people" tick boxes as the material reads them (USkinDetailSubsystem sets them): on unless
	 *  told otherwise. */
	UMaterialParameterCollection* SkinRulesSwitch()
	{
		auto* Collection = LoadObject<UMaterialParameterCollection>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, SkinDetailCollectionName), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Collection)
		{
			UPackage* Package = CreatePackage(*(FString(MakeHumanFolder) / SkinDetailCollectionName));
			Collection = NewObject<UMaterialParameterCollection>(Package, SkinDetailCollectionName, RF_Public | RF_Standalone);
		}
		for (const FName& Box : {SkinDetailOnParam, LifelikeOnParam})
		{
			if (!Collection->GetParameterId(Box).IsValid())
			{
				FCollectionScalarParameter& Parameter = Collection->ScalarParameters.AddDefaulted_GetRef();
				Parameter.ParameterName = Box;
				Parameter.DefaultValue = 1.0f;
				Collection->PostEditChange();
			}
		}
		return SkinRulesSave(Collection) ? Collection : nullptr;
	}

	UTexture2D* SkinRulesTexture(const FString& File, const FString& Name, TextureCompressionSettings Compression, TextureGroup Group, bool bColour = false)
	{
		TArray64<uint8> Bytes;
		FImage Image;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogSkinRules, Error, TEXT("Could not read %s (python tools/makehuman/skin_rules.py makes it)"), *File);
			return nullptr;
		}
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Texture)
		{
			UPackage* Package = CreatePackage(*(FString(MakeHumanFolder) / Name));
			Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		}
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = bColour;
		Texture->CompressionSettings = Compression;
		Texture->LODGroup = Group;
		Texture->PostEditChange();
		return SkinRulesSave(Texture) ? Texture : nullptr;
	}
}

USkinRulesCommandlet::USkinRulesCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USkinRulesCommandlet::Main(const FString& Params)
{
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MakeHuman"));
	// Not in the MakeHuman folder: a new file there would make the art updater bring every body in again.
	const FString Drawn = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SkinRules"));
	FSkinRulesTextures Textures;
	Textures.HandN = SkinRulesTexture(Drawn / TEXT("hand_n.png"), TEXT("T_MH_SkinRules_HandN"), TC_BC7, TEXTUREGROUP_Character);
	Textures.HandM = SkinRulesTexture(Drawn / TEXT("hand_m.png"), TEXT("T_MH_SkinRules_HandM"), TC_BC7, TEXTUREGROUP_Character);
	Textures.Body = SkinRulesTexture(Drawn / TEXT("body.png"), TEXT("T_MH_SkinRules_Body"), TC_BC7, TEXTUREGROUP_Character);
	Textures.Tile = SkinRulesTexture(Drawn / TEXT("tile.png"), TEXT("T_MH_SkinRules_Tile"), TC_BC7, TEXTUREGROUP_Character);
	Textures.Scalp = SkinRulesTexture(Drawn / TEXT("scalp.png"), TEXT("T_MH_SkinRules_Scalp"), TC_BC7, TEXTUREGROUP_Character);
	Textures.Makeup = SkinRulesTexture(Drawn / TEXT("makeup.png"), TEXT("T_MH_SkinRules_Makeup"), TC_BC7, TEXTUREGROUP_Character);
	Textures.Micro = SkinRulesTexture(FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../assets/people_skin/micro.png"))), TEXT("T_MH_SkinRules_Micro"), TC_BC7, TEXTUREGROUP_Character);
	Textures.Relief = SkinRulesTexture(FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../assets/people_skin/relief.png"))),
		TEXT("T_MH_SkinRules_Relief"), TC_BC7, TEXTUREGROUP_Character);
	Textures.Switch = SkinRulesSwitch();
	if (!Textures.Scalp || !Textures.Makeup || !Textures.Relief || !Textures.Micro || !Textures.Switch || !Textures.HandN || !Textures.HandM || !Textures.Body || !Textures.Tile)
	{
		return 1;
	}
	UMaterial* Material = LoadObject<UMaterial>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, SkinRulesMaterialName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Material)
	{
		UE_LOG(LogSkinRules, Error, TEXT("No %s yet (run -run=MakeHumanArt first)"), SkinRulesMaterialName);
		return 1;
	}
	SkinRulesStrip(Material);
	if (!SkinRulesAddTo(Material, Textures))
	{
		return 1;  // not saved: the skin on disk stays as it was
	}
	Material->PostEditChange();
	UMaterialEditingLibrary::RecompileMaterial(Material);
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform); Resource && Resource->GetCompileErrors().Num() > 0)
	{
		for (const FString& Error : Resource->GetCompileErrors())
		{
			UE_LOG(LogSkinRules, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
		}
		return 1;
	}
	int32 Failures = SkinRulesSave(Material) ? 0 : 1;
	for (const TCHAR* Base : {TEXT("CreatorFemale"), TEXT("CreatorMale")})
	{
		const FString Relief = Folder / Base / TEXT("muscle_normal.png");
		if (!FPaths::FileExists(Relief))
		{
			continue;
		}
		UTexture2D* Normal = SkinRulesTexture(Relief, FString(TEXT("T_")) + Base + TEXT("_MuscleNormal"), TC_Normalmap, TEXTUREGROUP_CharacterNormalMap);
		Failures += Normal ? 0 : 1;
		for (const TCHAR* Suffix : {TEXT(""), TEXT("4K"), TEXT("4KMH")})
		{
			const FString SkinName = MakeHumanSkinName(Base) + Suffix;
			auto* Skin = LoadObject<UMaterialInstanceConstant>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, SkinName), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Skin && Normal)
			{
				Skin->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MuscleNormal")), Normal);
				Skin->PostEditChange();
				Failures += SkinRulesSave(Skin) ? 0 : 1;
				UE_LOG(LogSkinRules, Display, TEXT("Muscle relief on %s"), *SkinName);
			}
		}
	}
	// Other people's scanned skins (tools/makehuman/scan_skin_blend.py, "skins" in assets/scan_skin.json): the base's 4K skin with
	// another colour picture. They are brought to the same tone when baked, so everything else holds, the average too.
	for (const TCHAR* ScanBase : {TEXT("CreatorFemale"), TEXT("CreatorMale")})
	{
		auto* Whole = LoadObject<UMaterialInstanceConstant>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanSkinName(ScanBase) + TEXT("4K")), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const FString ScanDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("ScanSkin/skins") / ScanBase);
		TArray<FString> Scans;
		IFileManager::Get().FindFiles(Scans, *(ScanDir / TEXT("*.png")), true, false);
		if (!Whole || Scans.IsEmpty())
		{
			UE_LOG(LogSkinRules, Warning, TEXT("%s: no other people's skins (the art step scan-skin-bake makes them); everybody wears the one"), ScanBase);
			continue;
		}
		for (const FString& ScanFile : Scans)
		{
			const FString ScanName = FPaths::GetBaseFilename(ScanFile);
			const FString InstanceName = MakeHumanSkinName(ScanBase) + LifelikeSkinSuffix(ScanName);
			UTexture2D* ScanColour = SkinRulesTexture(ScanDir / ScanFile, FString::Printf(TEXT("T_%s_Skin4K_%s"), ScanBase, *ScanName), TC_Default, TEXTUREGROUP_Character, true);
			auto* Scanned = LoadObject<UMaterialInstanceConstant>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, InstanceName), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Scanned)
			{
				Scanned = NewObject<UMaterialInstanceConstant>(CreatePackage(*(FString(MakeHumanFolder) / InstanceName)), *InstanceName, RF_Public | RF_Standalone);
			}
			if (!ScanColour || !Scanned)
			{
				++Failures;
				continue;
			}
			Scanned->SetParentEditorOnly(Whole);
			Scanned->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamBaseColor), ScanColour);
			Scanned->PostEditChange();
			Failures += SkinRulesSave(Scanned) ? 0 : 1;
			UE_LOG(LogSkinRules, Display, TEXT("Scanned skin %s"), *InstanceName);
		}
	}
	UE_LOG(LogSkinRules, Display, TEXT("Skin rules in %s, %d failure(s)"), *Material->GetName(), Failures);
	return Failures == 0 ? 0 : 1;
}
