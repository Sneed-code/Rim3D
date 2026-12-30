#pragma once

#include "CoreMinimal.h"
#include "HarpyMaterials.h"
#include "KinMaterials.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "SceneTypes.h"

/**
 * Dirt, soot and blood on what grows on a pawn's body: locks of fur, tails, ears, feathers, scales, talons (docs/design/blood.md,
 * "Grown parts"). Skin and clothes get theirs from a painted mask and an overlay laid over the whole mesh; over cards cut into strands
 * or barbs an overlay would show the cards. So a grown part's own material wears it. It has the overlay's parameters under the same
 * names (UGrimeSubsystem hands them to any material that has DirtLegs) and the skin's blood mask (USkinBlood), read at the root of the
 * hair where the part knows its root. Every parameter is 0 until the pawn is dirty or bleeds, and then this costs one branch.
 *
 * A new race's own materials call AddGore last, before PostEditChange; nothing else is needed.
 */
namespace GrownMaterials
{
	inline UMaterialExpressionVectorParameter* Given(UMaterial* Material, const FString& Name, const FLinearColor& Default, int32 X, int32 Y)
	{
		auto* Node = HarpyMaterials::Make<UMaterialExpressionVectorParameter>(Material, X, Y);
		Node->ParameterName = *Name;
		Node->DefaultValue = Default;
		return Node;
	}

	/** `Root`: the skin's own UV where this hair grows (0,0 where it has none), or null. */
	inline void AddGore(UMaterial* Material, UMaterialExpression* Root)
	{
		using namespace HarpyMaterials;
		constexpr int32 Rgba = 5;  // a vector parameter's whole value (pin 0 has no alpha)
		if (!Material || Has(Material, TEXT("GrownGore")))
		{
			return;
		}
		UMaterialExpression* Rest = RestPosition(Material, -1400, 8000);
		TArray<UMaterialExpression*> Spots;
		for (int32 I = 0; I < 8; ++I)
		{
			Spots.Add(Given(Material, FString::Printf(TEXT("Spot%d"), I), FLinearColor::Transparent, -1400, 8800 + I * 80));
		}
		// How much dirt is here, how dark it is, and how much blood has soaked in (the wounds' patches and loose flecks).
		auto* Gore = Custom(Material, TEXT("GrownGore"), FString(NoiseCode) + TEXT(
			"float amounts = Legs + Body + Flecks + AmountA.x;\n"
			"if (amounts <= 0.001) return float3(0.0, 0.0, 0.0);\n"
			"float broad = H.n(Rest * 0.05 + 3.7) * 0.6 + H.n(Rest * 0.17 + 17.0) * 0.4; float fine = H.n(Rest * 1.3 + 7.1);\n"
			"float up = (Rest.z - MinZ) / max(Height, 1.0);\n"
			"float amount = saturate(Legs * saturate(1.35 - 2.6 * (up + (broad - 0.5) * 0.14)) + Body);\n"
			"float field = amount * 1.05 - broad * 0.85 - fine * 0.2;\n"
			"float dirt = saturate(field * 4.0) * lerp(0.7, 1.0, fine);\n"
			"float soak = saturate((Flecks * 0.34 - H.n(Rest * 0.3 + 37.1)) * 9.0);\n"
			"float4 S[8] = {Spot0, Spot1, Spot2, Spot3, Spot4, Spot5, Spot6, Spot7};\n"
			"float A[8] = {AmountA.x, AmountA.y, AmountA.z, AmountA.w, AmountB.x, AmountB.y, AmountB.z, AmountB.w};\n"
			"float n = H.n(Rest * 0.22) * 0.65 + H.n(Rest * 0.7 + 13.1) * 0.35;\n"
			"for (int i = 0; i < 8; ++i)\n"
			"{\n"
			"  if (S[i].w <= 0.01) continue;\n"
			"  float r = S[i].w * (0.55 + 0.8 * n);\n"
			"  soak = max(soak, (1.0 - smoothstep(r * 0.6, r, length(Rest - S[i].xyz))) * saturate(A[i]));\n"
			"}\n"
			"return float3(dirt, saturate(field * 2.0), soak);"),
			CMOT_Float3, -900, 8000, {{TEXT("Rest"), Rest}, {TEXT("Legs"), KinMaterials::Setting(Material, TEXT("DirtLegs"), 0.0f, -1400, 8100)},
				{TEXT("Body"), KinMaterials::Setting(Material, TEXT("DirtBody"), 0.0f, -1400, 8180)}, {TEXT("Flecks"), KinMaterials::Setting(Material, TEXT("Blood"), 0.0f, -1400, 8260)},
				{TEXT("MinZ"), KinMaterials::Setting(Material, TEXT("LocalMinZ"), 0.0f, -1400, 8340)}, {TEXT("Height"), KinMaterials::Setting(Material, TEXT("LocalHeight"), 180.0f, -1400, 8420)},
				{TEXT("Spot0"), Spots[0], Rgba}, {TEXT("Spot1"), Spots[1], Rgba}, {TEXT("Spot2"), Spots[2], Rgba}, {TEXT("Spot3"), Spots[3], Rgba},
				{TEXT("Spot4"), Spots[4], Rgba}, {TEXT("Spot5"), Spots[5], Rgba}, {TEXT("Spot6"), Spots[6], Rgba}, {TEXT("Spot7"), Spots[7], Rgba},
				{TEXT("AmountA"), Given(Material, TEXT("SpotAmountA"), FLinearColor::Transparent, -1400, 9500), Rgba},
				{TEXT("AmountB"), Given(Material, TEXT("SpotAmountB"), FLinearColor::Transparent, -1400, 9580), Rgba}});
		// The blood on the skin the hair grows from: how much, how wet.
		UMaterialExpression* Painted = nullptr;
		if (Root)
		{
			Painted = Custom(Material, TEXT("GrownPainted"), TEXT(
				"if (On < 0.5 || Root.x < 0.001) return float2(0.0, 0.0);\n"
				"float4 m = Mask.SampleLevel(View.MaterialTextureBilinearClampedSampler, frac(Root), 0);\n"
				"return float2(saturate(m.r * 1.25), saturate(m.g));"),
				CMOT_Float2, -900, 8300, {{TEXT("Root"), Root}, {TEXT("On"), KinMaterials::Setting(Material, TEXT("BloodOn"), 0.0f, -1400, 8500)},
					{TEXT("Mask"), KinMaterials::Sheet(Material, TEXT("BloodMask"), -1400, 8580)}});
		}
		else
		{
			Painted = Custom(Material, TEXT("GrownPainted"), TEXT("return float2(0.0, 0.0);"), CMOT_Float2, -900, 8300, {});
		}
		UMaterialExpression* Wet = KinMaterials::Setting(Material, TEXT("BloodWet"), 0.0f, -1400, 8660);
		const FPin Base = Into(Material, MP_BaseColor, TEXT("Base"));
		if (Base.From)
		{
			// Hairs keep a little of their own light and dark under it.
			Connect(Custom(Material, TEXT("GrownColour"), TEXT(
				"float3 c = lerp(Base, Dirt * lerp(1.35, 0.55, Gore.y), Gore.x * 0.85);\n"
				"float own = lerp(0.75, 1.25, saturate(dot(Base, float3(0.3, 0.6, 0.1)) * 3.0));\n"
				"c = lerp(c, Soaked * own, Gore.z * 0.88);\n"
				"return lerp(c, lerp(Dry, Fresh, Painted.y) * own, Painted.x * 0.9);"),
				CMOT_Float3, -400, 8000, {Base, {TEXT("Gore"), Gore}, {TEXT("Painted"), Painted}, {TEXT("Dirt"), Given(Material, TEXT("DirtColor"), FLinearColor(0.11f, 0.085f, 0.06f), -1400, 9660)},
					{TEXT("Soaked"), Given(Material, TEXT("BloodColor"), FLinearColor(0.2f, 0.008f, 0.007f), -1400, 9740)},
					{TEXT("Fresh"), Given(Material, TEXT("BloodWetColor"), FLinearColor(0.32f, 0.02f, 0.016f), -1400, 9820)},
					{TEXT("Dry"), Given(Material, TEXT("BloodDryColor"), FLinearColor(0.07f, 0.018f, 0.012f), -1400, 9900)}}), MP_BaseColor);
		}
		const FPin Rough = Into(Material, MP_Roughness, TEXT("Base"));
		if (Rough.From)
		{
			Connect(Custom(Material, TEXT("GrownRough"), TEXT(
				"float r = lerp(Base, 0.88, Gore.x * 0.85);\n"
				"r = lerp(r, lerp(0.75, 0.34, Wet), Gore.z);\n"
				"return lerp(r, lerp(0.7, 0.32, Painted.y), Painted.x);"),
				CMOT_Float1, -400, 8300, {Rough, {TEXT("Gore"), Gore}, {TEXT("Painted"), Painted}, {TEXT("Wet"), Wet}}), MP_Roughness);
		}
		const FPin Through = Into(Material, MP_SubsurfaceColor, TEXT("Base"));
		if (Through.From)
		{
			Connect(Custom(Material, TEXT("GrownThrough"), TEXT("return Base * (1.0 - 0.85 * max(Gore.x, max(Gore.z, Painted.x)));"), CMOT_Float3, -400, 8500,
				{Through, {TEXT("Gore"), Gore}, {TEXT("Painted"), Painted}}), MP_SubsurfaceColor);
		}
	}
}
