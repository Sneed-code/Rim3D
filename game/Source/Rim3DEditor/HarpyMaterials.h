#pragma once

#include "CoreMinimal.h"
#include "HarpyArt.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "SceneTypes.h"

#include <initializer_list>

/**
 * The harpy's part of the materials every pawn shares (docs/design/harpies.md): the skin turning to scales, and the one rule
 * for clothes, that nothing worn is drawn below the height the scales start at. Off (and nearly free) on everyone else: the
 * line is custom primitive data, 0 unless the pawn is a harpy. Heights are the rest pose's (pre-skinned), so they hold in
 * any pose. Used by the MakeHumanArt, SuitArt and HarpyArt commandlets.
 */
namespace HarpyMaterials
{
	/** Value noise (0 to 1) and a random number, for the custom nodes below: a struct, as HLSL has no functions in functions. */
	inline const TCHAR* const NoiseCode = TEXT(
		"struct FHarpyNoise {\n"
		"  float r(float3 p) { p = frac(p * float3(0.1031, 0.1030, 0.0973)); p += dot(p, p.yxz + 33.33); return frac((p.x + p.y) * p.z); }\n"
		"  float n(float3 p) {\n"
		"    float3 i = floor(p); float3 f = frac(p); f = f * f * (3.0 - 2.0 * f);\n"
		"    return lerp(lerp(lerp(r(i), r(i + float3(1, 0, 0)), f.x), lerp(r(i + float3(0, 1, 0)), r(i + float3(1, 1, 0)), f.x), f.y),\n"
		"      lerp(lerp(r(i + float3(0, 0, 1)), r(i + float3(1, 0, 1)), f.x), lerp(r(i + float3(0, 1, 1)), r(i + float3(1, 1, 1)), f.x), f.y), f.z);\n"
		"  }\n"
		"} H;\n");

	template <typename T>
	T* Make(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	struct FPin
	{
		const TCHAR* Name;
		UMaterialExpression* From;
		int32 Output = 0;
	};

	inline UMaterialExpressionCustom* Custom(UMaterial* Material, const TCHAR* Description, const FString& Code, ECustomMaterialOutputType Type, int32 X, int32 Y,
		std::initializer_list<FPin> Pins)
	{
		auto* Node = Make<UMaterialExpressionCustom>(Material, X, Y);
		Node->Description = Description;
		Node->OutputType = Type;
		Node->Code = Code;
		Node->Inputs.Reset();
		for (const FPin& Pin : Pins)
		{
			FCustomInput& Input = Node->Inputs.AddDefaulted_GetRef();
			Input.InputName = Pin.Name;
			Input.Input.Connect(Pin.Output, Pin.From);
		}
		return Node;
	}

	inline UMaterialExpressionScalarParameter* Number(UMaterial* Material, const TCHAR* Name, int32 Index, int32 X, int32 Y)
	{
		auto* Node = Make<UMaterialExpressionScalarParameter>(Material, X, Y);
		Node->ParameterName = Name;
		Node->DefaultValue = 0.0f;
		Node->bUseCustomPrimitiveData = true;
		Node->PrimitiveDataIndex = static_cast<uint8>(Index);
		return Node;
	}

	inline UMaterialExpressionVectorParameter* Colour(UMaterial* Material, const TCHAR* Name, int32 Index, int32 X, int32 Y)
	{
		auto* Node = Make<UMaterialExpressionVectorParameter>(Material, X, Y);
		Node->ParameterName = Name;
		Node->DefaultValue = FLinearColor(0.5f, 0.5f, 0.5f);
		Node->bUseCustomPrimitiveData = true;
		Node->PrimitiveDataIndex = static_cast<uint8>(Index);
		return Node;
	}

	/** The body's rest pose position (cm) in the pixel shader. */
	inline UMaterialExpression* RestPosition(UMaterial* Material, int32 X, int32 Y)
	{
		auto* Rest = Make<UMaterialExpressionPreSkinnedPosition>(Material, X, Y);
		auto* ToPixel = Make<UMaterialExpressionVertexInterpolator>(Material, X + 200, Y);
		ToPixel->Input.Connect(0, Rest);
		return ToPixel;
	}

	/** What goes into a property now, as a pin (From null when nothing does). */
	inline FPin Into(UMaterial* Material, EMaterialProperty Property, const TCHAR* Name)
	{
		FExpressionInput* Input = Material->GetExpressionInputForProperty(Property);
		return {Name, Input ? Input->Expression.Get() : nullptr, Input ? Input->OutputIndex : 0};
	}

	inline void Connect(UMaterialExpression* From, EMaterialProperty Property)
	{
		UMaterialEditingLibrary::ConnectMaterialProperty(From, TEXT(""), Property);
	}

	inline bool Has(const UMaterial* Material, const TCHAR* Description)
	{
		for (const UMaterialExpression* Expression : Material->GetExpressions())
		{
			const auto* Node = Cast<UMaterialExpressionCustom>(Expression);
			if (Node && Node->Description == Description)
			{
				return true;
			}
		}
		return false;
	}

	/** The rule for clothes on a garment's or suit's material: cut off at the scale line with a ragged, dark hem. */
	inline void AddWornCut(UMaterial* Material)
	{
		UMaterialExpression* Rest = RestPosition(Material, -1400, 5000);
		UMaterialExpression* Line = Number(Material, TEXT("HarpyLine"), HarpyWornLineIndex, -1400, 5100);
		// Kept (1) or cut (0), and how dark the frayed edge is there.
		auto* Hem = Custom(Material, TEXT("HarpyHem"), FString(NoiseCode) + TEXT(
			"if (Line < 1.0) return float2(1.0, 0.0);\n"
			"float d = Rest.z - (Line + 1.2 + 4.5 * H.n(Rest * 0.22) + 1.8 * H.n(Rest * 1.6));\n"
			"return float2(d > 0.0 ? 1.0 : 0.0, 0.75 * saturate(1.0 - d * 0.5));"),
			CMOT_Float2, -900, 5000, {{TEXT("Rest"), Rest}, {TEXT("Line"), Line}});
		const FPin Colour = Into(Material, MP_BaseColor, TEXT("Base"));
		if (Colour.From)
		{
			Connect(Custom(Material, TEXT("HarpyHemColour"), TEXT("return lerp(Base, float3(0.05, 0.04, 0.03), Hem.y);"), CMOT_Float3, -500, 4900, {Colour, {TEXT("Hem"), Hem}}), MP_BaseColor);
		}
		const FPin Mask = Into(Material, MP_OpacityMask, TEXT("Base"));
		Connect(Mask.From ? Custom(Material, TEXT("HarpyHemMask"), TEXT("return Base * Hem.x;"), CMOT_Float1, -500, 5100, {Mask, {TEXT("Hem"), Hem}})
			: Custom(Material, TEXT("HarpyHemMask"), TEXT("return Hem.x;"), CMOT_Float1, -500, 5100, {{TEXT("Hem"), Hem}}), MP_OpacityMask);
		if (Material->BlendMode == BLEND_Opaque)
		{
			Material->BlendMode = BLEND_Masked;
			Material->OpacityMaskClipValue = 0.5f;
		}
	}

	/** The skin of the shin: scales, thick at the line and fewer and fewer up towards the knee, in the skin itself. True if the
	 *  material changed. The foot below the line is hidden by the garment cover's cut (MhAddGarmentCover), which reads the line. */
	inline bool AddSkin(UMaterial* Material)
	{
		if (!Material || Has(Material, TEXT("HarpySkinCells")))
		{
			return false;
		}
		UMaterialExpression* Rest = RestPosition(Material, -1400, 5000);
		UMaterialExpression* Line = Number(Material, TEXT("HarpyLine"), HarpyBodyLineIndex, -1400, 5100);
		UMaterialExpression* Scales = Colour(Material, TEXT("HarpyScaleColour"), HarpyBodyColourIndex, -1400, 5200);
		// How much of a scale is here, its own tone, and how dark the skin between them is.
		auto* Cells = Custom(Material, TEXT("HarpySkinCells"), FString(NoiseCode) + TEXT(
			"float up = (Rest.z - Line + 3.5) / 11.5;\n"
			"if (Line < 1.0 || up > 2.0 || Rest.z < Line - 6.0) return float3(0.0, 0.0, 0.0);\n"
			"float3 p = Rest * float3(1.0, 1.0, 0.72) / 0.62;\n"
			"float3 cell = floor(p); float3 at = 0; float3 best = 0; float near = 99.0;\n"
			"for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; ++y) for (int z = -1; z <= 1; ++z)\n"
			"{\n"
			"  float3 c = cell + float3(x, y, z); float3 q = c + float3(H.r(c), H.r(c + 17.3), H.r(c + 41.7)); float d = dot(q - p, q - p);\n"
			"  if (d < near) { near = d; at = q; best = c; }\n"
			"}\n"
			"float edge = 99.0;\n"
			"for (int i = -1; i <= 1; ++i) for (int j = -1; j <= 1; ++j) for (int k = -1; k <= 1; ++k)\n"
			"{\n"
			"  float3 c = cell + float3(i, j, k); float3 q = c + float3(H.r(c), H.r(c + 17.3), H.r(c + 41.7)); float3 v = q - at;\n"
			"  if (dot(v, v) > 0.0001) edge = min(edge, dot(0.5 * (at + q) - p, normalize(v)));\n"
			"}\n"
			"up += (H.n(Rest * 0.28) - 0.5) * 0.9;\n"
			"float keep = saturate(1.0 + 0.55 * H.r(best + 5.1) - 1.5 * up) * saturate((Line + 15.0 - Rest.z) * 0.6);\n"
			"return float3(keep * smoothstep(0.02, 0.13, edge), H.r(best + 9.7), keep);"),
			CMOT_Float3, -900, 5000, {{TEXT("Rest"), Rest}, {TEXT("Line"), Line}});
		const FPin Base = Into(Material, MP_BaseColor, TEXT("Base"));
		if (Base.From)
		{
			Connect(Custom(Material, TEXT("HarpySkinColour"), TEXT("float3 c = lerp(Base, Scales * 0.35, Cells.z * 0.55); return lerp(c, Scales * lerp(0.8, 1.7, Cells.y), Cells.x);"),
				CMOT_Float3, -500, 4900, {Base, {TEXT("Scales"), Scales}, {TEXT("Cells"), Cells}}), MP_BaseColor);
		}
		const FPin Rough = Into(Material, MP_Roughness, TEXT("Base"));
		if (Rough.From)
		{
			Connect(Custom(Material, TEXT("HarpySkinRough"), TEXT("return lerp(Base, 0.45, Cells.x);"), CMOT_Float1, -500, 5100, {Rough, {TEXT("Cells"), Cells}}), MP_Roughness);
		}
		const FPin Normal = Into(Material, MP_Normal, TEXT("Base"));
		if (Normal.From)
		{
			// The scales stand a millimetre up: their height's slope across the screen, turned into the skin's own tangents.
			auto* World = Make<UMaterialExpressionWorldPosition>(Material, -900, 5400);
			World->WorldPositionShaderOffset = WPT_CameraRelative;
			auto* Out = Make<UMaterialExpressionVertexNormalWS>(Material, -900, 5500);
			Connect(Custom(Material, TEXT("HarpySkinNormal"), TEXT(
				"float h = Cells.x * 0.11; float3 px = ddx(P); float3 py = ddy(P); float hx = ddx(h); float hy = ddy(h);\n"
				"if (abs(hx) + abs(hy) < 1e-6) return Base;\n"
				"float3 n = normalize(N); float3 rx = cross(py, n); float3 ry = cross(n, px); float det = dot(px, rx);\n"
				"float3 slope = sign(det) * (hx * rx + hy * ry) / max(abs(det), 1e-6);\n"
				"float3 t = mul(Parameters.TangentToWorld, -slope);\n"
				"return normalize(float3(Base.xy + clamp(t.xy, -1.5, 1.5), Base.z));"),
				CMOT_Float3, -500, 5400, {Normal, {TEXT("Cells"), Cells}, {TEXT("P"), World}, {TEXT("N"), Out}}), MP_Normal);
		}
		return true;
	}
}
