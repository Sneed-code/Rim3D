#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture.h"
#include "HarpyMaterials.h"
#include "KinArt.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "SceneTypes.h"

/**
 * The kin's coat in the pawn's own skin material (docs/design/kin.md): short fur lying the way a real coat does, its markings from
 * masks and every colour a setting. Off, and one branch dear, on everyone else (KinOn is 0 unless the pawn is a kin). Where the coat
 * is bare the pawn's own skin shows, in the kin's skin colour. tools/kin/gameview.py is the same maths, for pictures without Unreal:
 * change both. KinScales is 1 on a kin
 * with scales (the lizard-kin): each scale is on its body's own sheet. Used by the MakeHumanArt and KinArt commandlets.
 */
namespace KinMaterials
{
	/** The coat's colour from its masks (R spots or dark hairs, G second colour, B pale, A dark marks) and one hair's own number. */
	inline const TCHAR* const CoatCode = TEXT(
		"struct FKinCoat {\n"
		"  float3 colour(float4 m, float own, float guard, float3 amount, float3 base, float3 spot, float3 fill, float3 light, float3 mark) {\n"
		"    float3 c = lerp(base, light, saturate(m.b * amount.y));\n"
		"    c = lerp(c, fill, m.g * lerp(0.75, 1.0, guard) * amount.x);\n"
		"    float s = guard > 0.5 ? 0.85 * smoothstep(own - 0.12, own + 0.12, m.r) : smoothstep(0.3, 0.7, m.r);\n"
		"    c = lerp(c, spot, s * amount.x);\n"
		"    return lerp(c, mark, m.a * lerp(1.0, 0.5, guard) * amount.z);\n"
		"  }\n"
		"  float tip(float4 m) { return smoothstep(0.6, 0.95, min(min(m.r, m.b), min(m.g, m.a))); }\n"
		"} K;\n");

	inline UMaterialExpressionScalarParameter* Setting(UMaterial* Material, const TCHAR* Name, float Default, int32 X, int32 Y)
	{
		auto* Node = HarpyMaterials::Make<UMaterialExpressionScalarParameter>(Material, X, Y);
		Node->ParameterName = Name;
		Node->DefaultValue = Default;
		return Node;
	}

	/** One of FKinLook's colours, by its material parameter's name. */
	inline UMaterialExpressionVectorParameter* Tone(UMaterial* Material, const TCHAR* Name, int32 X, int32 Y)
	{
		auto* Node = HarpyMaterials::Make<UMaterialExpressionVectorParameter>(Material, X, Y);
		Node->ParameterName = Name;
		Node->DefaultValue = FLinearColor(0.3f, 0.2f, 0.1f);
		return Node;
	}

	inline UMaterialExpressionTextureObjectParameter* Sheet(UMaterial* Material, const TCHAR* Name, int32 X, int32 Y)
	{
		auto* Node = HarpyMaterials::Make<UMaterialExpressionTextureObjectParameter>(Material, X, Y);
		Node->ParameterName = Name;
		Node->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
		Node->SamplerType = SAMPLERTYPE_LinearColor;
		return Node;
	}

	/** The coat on a body's skin. True if the material changed. Its pictures use the engine's shared samplers: a material may have 16
	 *  of its own, and the skin, its rules (SkinRulesCommandlet) and the harpy's scales are in this one too. */
	inline bool AddFur(UMaterial* Material)
	{
		using namespace HarpyMaterials;
		if (!Material || Has(Material, TEXT("KinHair")))
		{
			return false;
		}
		UMaterialExpression* On = Setting(Material, TEXT("KinOn"), 0.0f, -1400, 6000);
		UMaterialExpression* Guard = Setting(Material, TEXT("KinGuardHairs"), 0.0f, -1400, 6100);
		UMaterialExpression* Scales = Setting(Material, TEXT("KinScales"), 0.0f, -1400, 6150);
		UMaterialExpression* Tufts = Setting(Material, TEXT("KinTufts"), 1.0f, -1400, 6200);
		UMaterialExpression* Amount = Tone(Material, TEXT("KinAmount"), -1400, 6300);  // markings, pale, dark
		UMaterialExpression* Coat = Sheet(Material, TEXT("KinCoat"), -1400, 6400);
		UMaterialExpression* Fur = Sheet(Material, TEXT("KinFur"), -1400, 6500);
		UMaterialExpression* Hairs = Sheet(Material, TEXT("KinHairs"), -1400, 6600);
		UMaterialExpression* UV = Make<UMaterialExpressionTextureCoordinate>(Material, -1400, 6700);
		UMaterialExpression* Wet = Number(Material, TEXT("Wetness"), 12, -1400, 6800);
		// Scales: KinHairs is then this body's own sheet, laid scale by scale (tools/kin/lizard.py), and is read as it is. Else
		// the hairs, from a tile turned the way the coat lies: the sheet in small squares, each with its own direction, crossfaded.
		auto* Hair = Custom(Material, TEXT("KinHair"), TEXT(
			"if (On < 0.5) return float3(0.5, 0.5, 0.5);\n"
			"if (Scales > 0.5) return Hairs.SampleGrad(View.MaterialTextureBilinearClampedSampler, UV, ddx(UV), ddy(UV)).rgb;\n"
			"const float cells = 110.0; const float tiles = 34.0;\n"
			"float2 dx = ddx(UV) * tiles; float2 dy = ddy(UV) * tiles;\n"
			"float2 own = Fur.SampleLevel(View.MaterialTextureBilinearClampedSampler, UV, 0).rg * 2.0 - 1.0; own.y = -own.y;\n"
			"float2 c = UV * cells - 0.5; float2 b = floor(c); float2 f = saturate((c - b - 0.2) / 0.6); f = f * f * (3.0 - 2.0 * f);\n"
			"float3 h = 0;\n"
			"for (int i = 0; i < 2; ++i) for (int j = 0; j < 2; ++j)\n"
			"{\n"
			"  float2 q = b + float2(i, j); float2 at = (q + 0.5) / cells;\n"
			"  float2 d = Fur.SampleLevel(View.MaterialTextureBilinearClampedSampler, at, 0).rg * 2.0 - 1.0; d.y = -d.y;\n"
			"  d = dot(d, d) < 0.25 ? own : d; d /= max(length(d), 0.001);\n"
			"  float2 p = (UV - at) * tiles; float2 r = float2(frac(sin(dot(q, float2(127.1, 311.7))) * 43758.5453), frac(sin(dot(q.yx, float2(127.1, 311.7)) + 3.0) * 43758.5453));\n"
			"  float2 s = float2(dot(p, float2(-d.y, d.x)), dot(p, d)) + r * float2(7.0, 5.0);\n"
			"  float2 gx = float2(dot(dx, float2(-d.y, d.x)), dot(dx, d)); float2 gy = float2(dot(dy, float2(-d.y, d.x)), dot(dy, d));\n"
			"  h += Hairs.SampleGrad(View.MaterialTextureBilinearWrapedSampler, s, gx, gy).rgb * (i ? f.x : 1.0 - f.x) * (j ? f.y : 1.0 - f.y);\n"
			"}\n"
			"return h;"),
			CMOT_Float3, -900, 6000, {{TEXT("On"), On}, {TEXT("Scales"), Scales}, {TEXT("UV"), UV}, {TEXT("Fur"), Fur}, {TEXT("Hairs"), Hairs}});
		// How much fur is here (the rest is bare skin), its colour and the skin's under it.
		auto* Look = Custom(Material, TEXT("KinCover"), TEXT(
			"if (On < 0.5) return float2(0.0, 1.0);\n"
			"float4 f = Fur.SampleGrad(View.MaterialTextureBilinearClampedSampler, UV, ddx(UV), ddy(UV));\n"
			"return float2(1.0 - smoothstep(0.3, 0.7, f.b + (Scales > 0.5 ? 0.0 : (Hair.r - 0.5) * 0.4)), f.a);"),
			CMOT_Float2, -900, 6200, {{TEXT("On"), On}, {TEXT("Scales"), Scales}, {TEXT("UV"), UV}, {TEXT("Fur"), Fur}, {TEXT("Hair"), Hair}});
		auto* Colour = Custom(Material, TEXT("KinFurColour"), FString(CoatCode) + TEXT(
			"if (On < 0.5) return float3(0.0, 0.0, 0.0);\n"
			"float2 d = Fur.SampleLevel(View.MaterialTextureBilinearClampedSampler, UV, 0).rg * 2.0 - 1.0; d.y = -d.y; d /= max(length(d), 0.001);\n"
			"float4 m = Coat.SampleGrad(View.MaterialTextureBilinearClampedSampler, UV + d * (Scales > 0.5 ? 0.0 : (Hair.r - 0.5) * 0.004), ddx(UV), ddy(UV));\n"  // a hair carries the colour of its root
			"float3 c = K.colour(m, Hair.r, Guard, Amount, Base, Spot, Fill, Light, Mark);\n"
			"if (Scales > 0.5) c *= Hair.b / 0.62 * (1.0 + (Hair.r - 0.5) * (0.44 - 0.26 * m.b) * Tufts);\n"
			"else c *= (0.36 + 1.05 * Hair.g) * (0.80 + 0.40 * Hair.r) * lerp(1.0, 0.72 + 0.56 * Hair.b, Tufts);\n"
			"return c * lerp(1.0, Scales > 0.5 ? 0.75 : 0.55, saturate(Wet));"),
			CMOT_Float3, -900, 6400, {{TEXT("On"), On}, {TEXT("Scales"), Scales}, {TEXT("UV"), UV}, {TEXT("Fur"), Fur}, {TEXT("Coat"), Coat}, {TEXT("Hair"), Hair}, {TEXT("Guard"), Guard}, {TEXT("Amount"), Amount},
				{TEXT("Tufts"), Tufts}, {TEXT("Wet"), Wet}, {TEXT("Base"), Tone(Material, TEXT("KinBase"), -1400, 6900)}, {TEXT("Spot"), Tone(Material, TEXT("KinSpot"), -1400, 7000)},
				{TEXT("Fill"), Tone(Material, TEXT("KinFill"), -1400, 7100)}, {TEXT("Light"), Tone(Material, TEXT("KinLight"), -1400, 7200)}, {TEXT("Mark"), Tone(Material, TEXT("KinMark"), -1400, 7300)}});
		auto* World = Make<UMaterialExpressionWorldPosition>(Material, -900, 6800);
		World->WorldPositionShaderOffset = WPT_CameraRelative;
		auto* Out = Make<UMaterialExpressionVertexNormalWS>(Material, -900, 6900);
		const FPin Base = Into(Material, MP_BaseColor, TEXT("Skin"));
		if (Base.From)
		{
			// Seen along the surface a coat is lighter: the light in the hairs' tips.
			Connect(Custom(Material, TEXT("KinSkinColour"), TEXT(
				"if (On < 0.5) return Skin;\n"
				"float3 bare = lerp(lerp(float3(0.002, 0.002, 0.002), Nose, saturate(Cover.y * 2.0)), Skin, saturate(Cover.y * 2.0 - 1.0));\n"
				"float rim = Scales > 0.5 ? 0.0 : pow(1.0 - saturate(abs(dot(normalize(N), normalize(P)))), 3.0);\n"
				"return lerp(bare, Fur * (1.0 + 0.7 * rim) + 0.012 * rim, Cover.x);"),
				CMOT_Float3, -500, 6000, {Base, {TEXT("On"), On}, {TEXT("Scales"), Scales}, {TEXT("Fur"), Colour}, {TEXT("Cover"), Look}, {TEXT("Nose"), Tone(Material, TEXT("KinNose"), -1400, 7400)},
					{TEXT("P"), World}, {TEXT("N"), Out}}), MP_BaseColor);
		}
		const FPin Rough = Into(Material, MP_Roughness, TEXT("Skin"));
		if (Rough.From)
		{
			Connect(Custom(Material, TEXT("KinSkinRough"), TEXT(
				"if (On < 0.5) return Skin;\n"
				"float bare = lerp(Scales > 0.5 ? lerp(0.95, 0.18, smoothstep(0.05, 0.14, Cover.y) * (1.0 - smoothstep(0.3, 0.5, Cover.y))) : 0.34, Skin, saturate(Cover.y * 2.0 - 1.0));\n"  // a wet nose; a lizard's nostril is a dull dark hole, its lids are wet
				"return lerp(bare, Scales > 0.5 ? lerp((Scales > 1.5 ? 0.54 : 0.41) - 0.12 * Hair.g, 0.22, saturate(Wet)) : lerp(0.68 - 0.12 * Hair.g, 0.42, saturate(Wet)), Cover.x);"),
				CMOT_Float1, -500, 6200, {Rough, {TEXT("On"), On}, {TEXT("Scales"), Scales}, {TEXT("Cover"), Look}, {TEXT("Hair"), Hair}, {TEXT("Wet"), Wet}}), MP_Roughness);
		}
		const FPin Scatter = Into(Material, MP_Opacity, TEXT("Skin"));
		if (Scatter.From)
		{
			Connect(Custom(Material, TEXT("KinSkinScatter"), TEXT("return On < 0.5 ? Skin : Skin * (1.0 - 0.9 * Cover.x);"), CMOT_Float1, -500, 6300, {Scatter, {TEXT("On"), On}, {TEXT("Cover"), Look}}), MP_Opacity);
		}
		const FPin Normal = Into(Material, MP_Normal, TEXT("Skin"));
		if (Normal.From)
		{
			// The hairs' height as a slope across the screen, in the skin's own tangents (as the harpy's scales), gone when a hair is
			// smaller than a pixel. The skin's own pores and creases go under the coat; the shape of the face stays.
			Connect(Custom(Material, TEXT("KinSkinNormal"), TEXT(
				"if (On < 0.5) return Skin;\n"
				"float3 px = ddx(P); float3 py = ddy(P); float h = (Scales > 0.5 ? Hair.g * 0.2 : (Hair.g * 0.7 + Hair.b * 0.3) * 0.09) * Cover.x; float hx = ddx(h); float hy = ddy(h);\n"
				"float3 n = normalize(N); float3 rx = cross(py, n); float3 ry = cross(n, px); float det = dot(px, rx);\n"
				"float3 slope = sign(det) * (hx * rx + hy * ry) / max(abs(det), 1e-6);\n"
				"float3 t = mul(Parameters.TangentToWorld, -slope) * saturate(1.0 - (Scales > 0.5 ? 2.5 : 6.0) * max(length(px), length(py)));\n"
				"return normalize(float3(Skin.xy * (1.0 - 0.6 * Cover.x) + clamp(t.xy, -1.2, 1.2), Skin.z));"),
				CMOT_Float3, -500, 6500, {Normal, {TEXT("On"), On}, {TEXT("Scales"), Scales}, {TEXT("Cover"), Look}, {TEXT("Hair"), Hair}, {TEXT("P"), World}, {TEXT("N"), Out}}), MP_Normal);
		}
		return true;
	}
}
