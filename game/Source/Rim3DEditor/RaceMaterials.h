#pragma once

#include "CoreMinimal.h"
#include "HarpyMaterials.h"
#include "KinMaterials.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "PawnLooks.h"
#include "SceneTypes.h"

/**
 * A race's skin over the pawn's own (docs/design/races.md "The looks"): dark, blood and pale places and the height of its folds, plates
 * and furrows, from one sheet of masks (tools/races/skin.py). Off, and one branch dear, on everyone else (RaceOn is 0). skin.py's seen() is
 * the same maths, for pictures without Unreal: change both. Goes in before the kin's coat (KinMaterials::AddFur), which lies over it.
 */
namespace RaceMaterials
{
	/** True if the material changed. Its sheet uses the engine's shared sampler: a material may have 16 of its own. */
	inline bool AddSkin(UMaterial* Material)
	{
		using namespace HarpyMaterials;
		if (!Material || Has(Material, TEXT("RaceMasks")))
		{
			return false;
		}
		UMaterialExpression* On = KinMaterials::Setting(Material, TEXT("RaceOn"), 0.0f, -1400, 7600);
		UMaterialExpression* Sheet = KinMaterials::Sheet(Material, TEXT("RaceSheet"), -1400, 7700);
		UMaterialExpression* UV = Make<UMaterialExpressionTextureCoordinate>(Material, -1400, 7800);
		UMaterialExpression* Feel = KinMaterials::Tone(Material, TEXT("RaceFeel"), -1400, 7900);  // relief, roughness, a relief of its own
		UMaterialExpression* Relief = KinMaterials::Sheet(Material, TEXT("RaceRelief"), -1400, 8400);
		auto* Masks = Custom(Material, TEXT("RaceMasks"), TEXT(
			"if (On < 0.5) return float4(0.0, 0.0, 0.0, 0.5);\n"
			"return Sheet.SampleGrad(View.MaterialTextureBilinearClampedSampler, UV, ddx(UV), ddy(UV));"),
			CMOT_Float4, -900, 7600, {{TEXT("On"), On}, {TEXT("UV"), UV}, {TEXT("Sheet"), Sheet}});
		const FPin Base = Into(Material, MP_BaseColor, TEXT("Skin"));
		if (Base.From)
		{
			// The pores and blotches of the scan stay: the race's colours are as much lighter or darker as the skin is there.
			Connect(Custom(Material, TEXT("RaceSkinColour"), TEXT(
				"if (On < 0.5) return Skin;\n"
				"const float3 lum = float3(0.3, 0.59, 0.11);\n"
				"float detail = clamp(dot(Skin, lum) / max(dot(Own, lum), 0.01), 0.35, 1.9);\n"
				"float3 c = Skin;\n"
				"c += (Pale * detail - c) * M.b * 0.85;\n"
				"c += (Dark * detail - c) * M.r * 0.90;\n"
				"c *= 1.0 + (Blood - 1.0) * M.g;\n"
				"return max(c * (1.0 + clamp((M.a - 0.5) * 1.5, -0.55, 0.22)), 0.001);"),
				CMOT_Float3, -500, 7600, {Base, {TEXT("On"), On}, {TEXT("M"), Masks}, {TEXT("Own"), Colour(Material, TEXT("RaceOwnSkin"), PawnLooksSkinDataIndex, -1400, 8000)},
					{TEXT("Dark"), KinMaterials::Tone(Material, TEXT("RaceDark"), -1400, 8100)}, {TEXT("Pale"), KinMaterials::Tone(Material, TEXT("RacePale"), -1400, 8200)},
					{TEXT("Blood"), KinMaterials::Tone(Material, TEXT("RaceBlood"), -1400, 8300)}}), MP_BaseColor);
		}
		const FPin Rough = Into(Material, MP_Roughness, TEXT("Skin"));
		if (Rough.From)
		{
			Connect(Custom(Material, TEXT("RaceSkinRough"), TEXT("return On < 0.5 ? Skin : saturate(Skin * Feel.y + 0.10 * M.r);"),
				CMOT_Float1, -500, 7800, {Rough, {TEXT("On"), On}, {TEXT("M"), Masks}, {TEXT("Feel"), Feel}}), MP_Roughness);
		}
		const FPin Normal = Into(Material, MP_Normal, TEXT("Skin"));
		if (Normal.From)
		{
			auto* World = Make<UMaterialExpressionWorldPosition>(Material, -900, 8000);
			World->WorldPositionShaderOffset = WPT_CameraRelative;
			// The height as a slope across the screen, in the skin's own tangents (as KinSkinNormal), gone when a fold is smaller than a pixel.
			Connect(Custom(Material, TEXT("RaceSkinNormal"), TEXT(
				"if (On < 0.5) return Skin;\n"
				"if (Feel.z > 0.5)\n"  // a painted hide: its folds are a normal map, green down
				"{\n"
				"	float2 r = Relief.SampleGrad(View.MaterialTextureBilinearClampedSampler, UV, ddx(UV), ddy(UV)).xy * 2.0 - 1.0;\n"
				"	r *= Feel.x / sqrt(max(1.0 - dot(r, r), 0.05));\n"
				"	return normalize(float3(Skin.xy + clamp(r, -1.6, 1.6), Skin.z));\n"
				"}\n"
				"float3 px = ddx(P); float3 py = ddy(P); float h = M.a * 0.42 * Feel.x; float hx = ddx(h); float hy = ddy(h);\n"
				"float3 n = normalize(N); float3 rx = cross(py, n); float3 ry = cross(n, px); float det = dot(px, rx);\n"
				"float3 slope = sign(det) * (hx * rx + hy * ry) / max(abs(det), 1e-6);\n"
				"float3 t = mul(Parameters.TangentToWorld, -slope) * saturate(1.0 - 1.5 * max(length(px), length(py)));\n"
				"return normalize(float3(Skin.xy + clamp(t.xy, -1.2, 1.2), Skin.z));"),
				CMOT_Float3, -500, 8000, {Normal, {TEXT("On"), On}, {TEXT("M"), Masks}, {TEXT("Feel"), Feel}, {TEXT("UV"), UV}, {TEXT("Relief"), Relief}, {TEXT("P"), World},
					{TEXT("N"), Make<UMaterialExpressionVertexNormalWS>(Material, -900, 8100)}}), MP_Normal);
		}
		return true;
	}
}
