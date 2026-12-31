#pragma once

#include "CoreMinimal.h"
#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionVertexTangentWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "UObject/UObjectGlobals.h"
#include "WetnessShared.h"

/**
 * The surfaces of furniture, machines and litter (docs/design/prop-surfaces.md), made and used by the GunArt commandlet for
 * assets/codex_art.json's buildings: their own textures with shared scanned wear laid over by world position (two sheets for
 * all of them, tools/prop_detail.py), and see-through versions for what the model says is glass, mesh, liquid or a flat mark.
 * The parameters are named as M_GunPBR's, so an instance can take any of them as its parent. The base wear's node (WetLook) leaves out its own
 * detail where a material's name has "M_PropPBR" in it: keep the names.
 */
namespace PropMaterials
{
	enum class ELook : uint8
	{
		Solid,   // M_PropPBR: opaque
		Cutout,  // M_PropPBR_Cutout: opaque with holes (a rack's mesh door)
		Glass,   // M_PropGlass: see-through, with smears, drips and scratches that catch the light
		Fluid,   // M_PropFluid: the cloudy liquid of a vat, thick through the middle and glowing a little
		Decal,   // M_PropDecal: a flat mark just above a surface, blended into it (dirt, puddles, cracks)
		Count
	};

	inline const TCHAR* NameOf(ELook Look)
	{
		static const TCHAR* const Names[] = {TEXT("M_PropPBR"), TEXT("M_PropPBR_Cutout"), TEXT("M_PropGlass"), TEXT("M_PropFluid"), TEXT("M_PropDecal")};
		return Names[static_cast<int32>(Look)];
	}

	/** What tools/codex_prep.py wrote in T_<slot>_Look.txt. */
	inline ELook LookFrom(const FString& Word)
	{
		const FString W = Word.TrimStartAndEnd();
		return W == TEXT("Glass") ? ELook::Glass : W == TEXT("Cutout") ? ELook::Cutout : W == TEXT("Fluid") ? ELook::Fluid : W == TEXT("Decal") ? ELook::Decal : ELook::Solid;
	}

	// Shared by all: where on the wear sheets a point lies. The face's main direction picks two of the three world axes, "up"
	// staying up on walls. The slopes of the point are taken first, so the switch between two faces leaves no seam line.
	inline const TCHAR* const PlaceCode = TEXT(
		"float3 q = P * 0.01;\n"
		"float3 a = abs(N);\n"
		"float2 m = a.z > max(a.x, a.y) ? q.xy : (a.x > a.y ? float2(q.y, -q.z) : float2(q.x, -q.z));\n"
		// None in shaders that have no pixel quads (ray tracing).
		"#if PIXELSHADER\n"
		"float3 dx = ddx(q), dy = ddy(q), turn = fwidth(N);\n"
		"#else\n"
		"float3 dx = 0.0, dy = 0.0, turn = 0.0;\n"
		"#endif\n"
		"float2 mx = a.z > max(a.x, a.y) ? dx.xy : (a.x > a.y ? float2(dx.y, -dx.z) : float2(dx.x, -dx.z));\n"
		"float2 my = a.z > max(a.x, a.y) ? dy.xy : (a.x > a.y ? float2(dy.y, -dy.z) : float2(dy.x, -dy.z));\n"
		"float4 w = Wear.SampleGrad(WearSampler, m / 1.1, mx / 1.1, my / 1.1);\n"
		"float hand = Wear.SampleGrad(WearSampler, m / 0.31 + 0.37, mx / 0.31, my / 0.31).g;\n"
		"float4 g = Grain.SampleGrad(GrainSampler, m / 0.7 + 0.13, mx / 0.7, my / 0.7);\n");

	// How well kept this copy is (docs/design/condition.md, assets/condition.json): well kept, lightly used, worn or damaged. Shares:
	// how many of a place's copies are at most well kept, used, worn (1, 1, 1 = all well kept, as everything the player builds: that
	// ages by its causes). Real damage (Hurt, the structure's own number) wears a thing too. Copy: another for every placed copy.
	inline const TCHAR* const ConditionCode = TEXT(
		"float lot = frac(Copy * 97.31), within = frac(Copy * 41.7);\n"
		"float kept = lot <= Shares.x ? 0.0 : lot <= Shares.y ? lerp(0.18, 0.34, within) : lot <= Shares.z ? lerp(0.52, 0.72, within) : lerp(0.88, 1.0, within);\n"
		// Above 1 the number means a building site, not damage.
		"kept = max(kept, Hurt > 1.0 ? 0.0 : 0.9 * smoothstep(0.1, 0.9, Hurt));\n"
		"Amount = saturate(Amount + (1.0 - Amount) * kept);\n"
		"Dirt = saturate(Dirt + (0.8 - Dirt) * kept * step(Dirt, 0.8));\n");

	// Solid things: c colour, r roughness, metalOut, bump (tangent space normal). Each output is a node of its own with the same
	// code (the compiler keeps one copy), as everywhere else in these commandlets.
	inline const TCHAR* const SolidCode = TEXT(
		// Many machines came with rust in their own paint. Where one is kept clean (OldRust 0), that rust turns into bare grey metal.
		"float rusty = smoothstep(1.2, 1.5, Base.r / max(Base.g, 0.004)) * smoothstep(1.05, 1.25, Base.g / max(Base.b, 0.004));\n"
		"rusty *= (1.0 - smoothstep(0.26, 0.4, Base.r)) * smoothstep(0.3, 0.45, Rough) * (1.0 - max(OldRust, smoothstep(0.35, 0.65, kept)));\n"
		"float3 paint = lerp(Base, float3(0.22, 0.22, 0.214) * (0.55 + 1.6 * Base.r), rusty);\n"
		"float shine = lerp(Rough, 0.42, rusty);\n"
		"float metal = saturate(max(Metal, rusty * 0.7));\n"
		"float wall = 1.0 - smoothstep(0.5, 0.8, N.z);\n"
		// Outer edges: how fast the mesh's own normal turns along the surface (rounded corners only, never on flat faces).
		"float bend = saturate((length(turn) / max(length(abs(dx) + abs(dy)), 1e-4) - 25.0) / 90.0);\n"
		"float dirt = saturate((1.0 - AO) * 2.2) * (0.45 + 0.55 * w.b) + w.b * w.b * 0.3 + (1.0 - wall) * step(0.0, N.z) * (0.18 + 0.3 * g.a) + wall * g.b * 0.22;\n"
		"dirt = saturate(dirt * Dirt);\n"
		"float chip = smoothstep(0.62, 0.72, w.a * 0.62 + bend * 0.5 + g.a * 0.12) * saturate(Amount * 1.6) * saturate(metal * 1.4 + 0.25);\n"
		"float rust = chip * smoothstep(0.35, 0.65, g.a) * saturate(metal * 1.4) * saturate(Dirt * 1.6);\n"
		"float cut = w.r * saturate(Amount * 1.5);\n"
		"float grease = smoothstep(0.25, 0.9, hand) * smoothstep(0.2, 0.7, w.b) * wall * Amount;\n"
		// Nothing is one even tone, however clean: soft patches as wide as a hand, a little lighter or darker, duller or shinier.
		"float patchy = clamp((w.b - 0.28) * 1.2 + (g.a - 0.5), -0.6, 0.6);\n"
		"float3 c = paint * (1.0 + 0.16 * patchy);\n"
		"c = lerp(c, float3(0.33, 0.33, 0.32), cut * 0.3 * (0.4 + 0.6 * metal));\n"
		"c = lerp(c, float3(0.36, 0.35, 0.335) * (0.8 + 0.4 * g.a), chip * 0.8);\n"
		"c = lerp(c, lerp(float3(0.13, 0.045, 0.016), float3(0.30, 0.115, 0.038), g.a), rust * 0.85);\n"
		"c = lerp(c, float3(0.085, 0.07, 0.052) * (0.75 + 0.5 * g.a), dirt * 0.62);\n"
		"c *= 1.0 - 0.14 * grease;\n"
		"float r = shine + 0.12 * patchy;\n"
		"r = lerp(r, 0.34, cut * 0.35 * metal);\n"
		"r = lerp(r, 0.36, chip * 0.6);\n"
		"r = lerp(r, 0.88, max(rust, dirt * 0.85));\n"
		"r = clamp(r + (grease * 0.24 - 0.06 * w.b) * (r < 0.5 ? 1.0 : -0.8), 0.06, 1.0);\n"
		"float metalOut = saturate(lerp(metal, 0.9, chip * step(0.25, metal)) * (1.0 - rust * 0.85) * (1.0 - dirt * 0.6));\n"
		// The grain never goes away, however well kept: only the marks of use follow Amount.
		// The bump leans the normal along the surface; put into the mesh's own tangent frame.
		"float2 s = (g.rg * 2.0 - 1.0) * 0.55 * max(Amount, 0.4);\n"
		"float3 lean = a.z > max(a.x, a.y) ? float3(s.x, s.y, 0) : (a.x > a.y ? float3(0, s.x, s.y) : float3(s.x, 0, s.y));\n"
		"float3 bi = cross(N, T);\n"
		"float3 bump = normalize(float3(Nm.xy + float2(dot(lean, T), dot(lean, bi)), max(Nm.z, 0.05)));\n");

	// Glass. Clean it is nearly not there; what shows is what lies on it. o opacity, r roughness, c colour.
	inline const TCHAR* const GlassCode = TEXT(
		"float rim = pow(1.0 - saturate(abs(dot(normalize(Eye - P), N))), 3.0);\n"
		"float smear = smoothstep(0.2, 0.9, hand) * (0.35 + 0.65 * smoothstep(0.3, 0.7, w.b));\n"
		"float film = saturate(w.b * 0.7 + g.a * 0.25 - 0.14);\n"
		"float drip = g.b;\n"
		"float dirt = saturate((smear * 0.3 + w.r * 0.4) * Amount * 1.6 + (film + drip) * 0.4 * Dirt * 1.6);\n"
		"float o = saturate(max(Alpha * 0.45, 0.05) + dirt * 0.55 + rim * 0.45);\n"
		"float r = saturate(0.04 + (smear * 0.3 + w.r * 0.2) * saturate(Amount * 1.3) + (film * 0.35 - drip * 0.03) * saturate(Dirt * 1.3));\n"
		"float3 c = lerp(Base, float3(0.42, 0.43, 0.39), dirt);\n");

	// A vat's liquid: it thickens where the eye looks through more of it, is darker low down, and carries drifting matter.
	inline const TCHAR* const FluidCode = TEXT(
		"float through = saturate(abs(dot(normalize(Eye - P), N)));\n"
		"float2 far = m * 0.45 + float2(0.0, View.GameTime * 0.004);\n"
		"float cloud = Wear.SampleGrad(WearSampler, far, mx * 0.45, my * 0.45).b * 0.6 + w.b * 0.4;\n"
		"float motes = smoothstep(0.82, 0.97, Grain.SampleGrad(GrainSampler, m / 0.5 - float2(0.0, View.GameTime * 0.012), mx / 0.5, my / 0.5).a);\n"
		"float thick = lerp(0.35, 0.93, through * (0.72 + 0.28 * cloud));\n"
		"float o = thick;\n"
		"float r = 0.06;\n"
		"float3 c = Base * lerp(0.55, 1.25, cloud) + motes * 0.12;\n"
		"float3 e = Glow * (0.25 + 0.75 * cloud) * (0.4 + 0.6 * through);\n");

	template <typename T>
	T* Node(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	inline void Input(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& In = Custom->Inputs.AddDefaulted_GetRef();
		In.InputName = Name;
		In.Input.Connect(Output, From);
	}

	/** The defaults each master starts from: white, flat normal, white and black masks, and the two wear sheets. */
	struct FTextures
	{
		UTexture2D* White = nullptr;
		UTexture2D* Black = nullptr;
		UTexture2D* FlatNormal = nullptr;
		UTexture2D* MaskWhite = nullptr;
		UTexture2D* Wear = nullptr;
		UTexture2D* Grain = nullptr;
	};

	/** One master, built again on every run (an older one is emptied first). Null if it could not be made. */
	inline UMaterial* Make(IAssetTools& Tools, const TCHAR* Folder, ELook Look, const FTextures& Tex)
	{
		const FString Name = NameOf(Look);
		UMaterial* Material = LoadObject<UMaterial>(nullptr, *(FString(Folder) / Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Material)
		{
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
			// What WetLook left behind goes too, as for M_GunPBR.
			for (int32 Left = Material->GetExpressions().Num(); Left > 0 && Material->GetExpressions().Num() > 0; --Left)
			{
				UMaterialEditingLibrary::DeleteMaterialExpression(Material, Material->GetExpressions().Last().Get());
			}
		}
		else
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(Name, Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (!Material || !Tex.Wear || !Tex.Grain)
		{
			return nullptr;
		}
		Material->bUsedWithInstancedStaticMeshes = true;

		const auto Sample = [Material](const TCHAR* Param, int32 Y, UTexture2D* Default, EMaterialSamplerType Type)
		{
			auto* S = Node<UMaterialExpressionTextureSampleParameter2D>(Material, -1100, Y);
			S->ParameterName = Param;
			S->Texture = Default;
			S->SamplerType = Type;
			return S;
		};
		const auto Sheet = [Material](const TCHAR* Param, int32 Y, UTexture2D* Texture)
		{
			auto* S = Node<UMaterialExpressionTextureObjectParameter>(Material, -1100, Y);
			S->ParameterName = Param;
			S->Texture = Texture;
			S->SamplerType = SAMPLERTYPE_Masks;
			return S;
		};
		const auto Number = [Material](const TCHAR* Param, float Value, int32 Y)
		{
			auto* S = Node<UMaterialExpressionScalarParameter>(Material, -1100, Y);
			S->ParameterName = Param;
			S->DefaultValue = Value;
			return S;
		};
		// The outputs of a texture sample: 0 RGB, 1 R, 2 G, 3 B, 4 A.
		auto* Base = Sample(TEXT("BaseColorMap"), -400, Tex.White, SAMPLERTYPE_Color);
		auto* Normal = Sample(TEXT("NormalMap"), -150, Tex.FlatNormal, SAMPLERTYPE_Normal);
		auto* Orm = Sample(TEXT("ORMMap"), 100, Tex.MaskWhite, SAMPLERTYPE_Masks);
		auto* Glow = Sample(TEXT("EmissiveMap"), 350, Tex.Black, SAMPLERTYPE_Color);
		auto* GlowStrength = Number(TEXT("EmissiveStrength"), 0.0f, 600);

		if (Look == ELook::Decal)
		{
			// The mesh itself is the decal: drawn into the surface behind it, whatever that is, for one draw call a sheet.
			Material->MaterialDomain = MD_DeferredDecal;
			Material->BlendMode = BLEND_Translucent;
			UMaterialEditingLibrary::ConnectMaterialProperty(Base, TEXT("RGB"), MP_BaseColor);
			UMaterialEditingLibrary::ConnectMaterialProperty(Base, TEXT("A"), MP_Opacity);
			UMaterialEditingLibrary::ConnectMaterialProperty(Normal, TEXT("RGB"), MP_Normal);
			UMaterialEditingLibrary::ConnectMaterialProperty(Orm, TEXT("G"), MP_Roughness);
			UMaterialEditingLibrary::ConnectMaterialProperty(Orm, TEXT("B"), MP_Metallic);
			UMaterialEditingLibrary::RecompileMaterial(Material);
			return Material;
		}

		auto* Place = Node<UMaterialExpressionWorldPosition>(Material, -1100, 800);
		auto* Facing = Node<UMaterialExpressionVertexNormalWS>(Material, -1100, 900);
		auto* Wear = Sheet(TEXT("WearSheet"), 1000, Tex.Wear);
		auto* Grain = Sheet(TEXT("GrainSheet"), 1200, Tex.Grain);
		const bool bSolid = Look == ELook::Solid || Look == ELook::Cutout;
		// Two things apart: what use leaves (scratches, dents, chips, finger marks) and dirt. Both are near zero unless something
		// caused them: assets/micro_surfaces.json ("age") says which models are born old or stand in old places, real damage adds
		// its own (ConditionCode), and the base wear adds the rest as time passes.
		auto* Amount = Number(TEXT("WearAmount"), 0.06f, 1400);
		auto* Dirt = Number(TEXT("DirtAmount"), 0.03f, 1450);
		auto* OldRust = bSolid ? Number(TEXT("OldRust"), 0.15f, 1475) : nullptr;
		auto* Shares = Node<UMaterialExpressionVectorParameter>(Material, -1100, 1550);
		Shares->ParameterName = TEXT("WearShares");
		Shares->DefaultValue = FLinearColor(1.0f, 1.0f, 1.0f, 1.0f);
		auto* Copy = Node<UMaterialExpressionPerInstanceRandom>(Material, -1100, 1650);
		auto* Hurt = Node<UMaterialExpressionPerInstanceCustomData>(Material, -1100, 1700);
		Hurt->DataIndex = WetnessShared::DamageDataIndex;
		Hurt->ConstDefaultValue = 0.0f;
		UMaterialExpression* Tangent = bSolid ? static_cast<UMaterialExpression*>(Node<UMaterialExpressionVertexTangentWS>(Material, -1100, 1500))
			: static_cast<UMaterialExpression*>(Node<UMaterialExpressionCameraPositionWS>(Material, -1100, 1500));
		const FString Body = FString(PlaceCode) + ConditionCode + (bSolid ? SolidCode : Look == ELook::Glass ? GlassCode : FluidCode);
		int32 AtY = 0;
		const auto Out = [&](const TCHAR* Result, ECustomMaterialOutputType Type, EMaterialProperty Property)
		{
			auto* Custom = Node<UMaterialExpressionCustom>(Material, -400, AtY);
			AtY += 250;
			Custom->Description = FString::Printf(TEXT("%s_%s"), *Name, Result);
			Custom->OutputType = Type;
			Custom->Code = Body + TEXT("return ") + Result + TEXT(";\n");
			Custom->Inputs.Reset();
			Input(Custom, TEXT("P"), Place);
			Input(Custom, TEXT("N"), Facing);
			Input(Custom, TEXT("Wear"), Wear);
			Input(Custom, TEXT("Grain"), Grain);
			Input(Custom, TEXT("Base"), Base);
			Input(Custom, TEXT("Amount"), Amount);
			Input(Custom, TEXT("Dirt"), Dirt);
			Input(Custom, TEXT("Shares"), Shares);
			Input(Custom, TEXT("Copy"), Copy);
			Input(Custom, TEXT("Hurt"), Hurt);
			Input(Custom, bSolid ? TEXT("T") : TEXT("Eye"), Tangent);
			if (bSolid)
			{
				Input(Custom, TEXT("OldRust"), OldRust);
				Input(Custom, TEXT("Nm"), Normal);
				Input(Custom, TEXT("AO"), Orm, 1);
				Input(Custom, TEXT("Rough"), Orm, 2);
				Input(Custom, TEXT("Metal"), Orm, 3);
			}
			else if (Look == ELook::Glass)
			{
				Input(Custom, TEXT("Alpha"), Base, 4);
			}
			else
			{
				Input(Custom, TEXT("Glow"), Glow);
			}
			UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), Property);
		};
		Out(TEXT("c"), CMOT_Float3, MP_BaseColor);
		Out(TEXT("r"), CMOT_Float1, MP_Roughness);
		if (bSolid)
		{
			Out(TEXT("metalOut"), CMOT_Float1, MP_Metallic);
			Out(TEXT("bump"), CMOT_Float3, MP_Normal);
			UMaterialEditingLibrary::ConnectMaterialProperty(Orm, TEXT("R"), MP_AmbientOcclusion);
			auto* Lit = Node<UMaterialExpressionMultiply>(Material, -400, AtY);
			UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT("RGB"), Lit, TEXT("A"));
			UMaterialEditingLibrary::ConnectMaterialExpressions(GlowStrength, TEXT(""), Lit, TEXT("B"));
			UMaterialEditingLibrary::ConnectMaterialProperty(Lit, TEXT(""), MP_EmissiveColor);
			if (Look == ELook::Cutout)
			{
				Material->BlendMode = BLEND_Masked;
				Material->TwoSided = true;
				UMaterialEditingLibrary::ConnectMaterialProperty(Base, TEXT("A"), MP_OpacityMask);
			}
		}
		else
		{
			Material->BlendMode = BLEND_Translucent;
			// Lit per pixel, so lamps draw highlights on the glass and in the smears.
			Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
			Out(TEXT("o"), CMOT_Float1, MP_Opacity);
			if (Look == ELook::Fluid)
			{
				Out(TEXT("e"), CMOT_Float3, MP_EmissiveColor);
			}
			else
			{
				UMaterialEditingLibrary::ConnectMaterialProperty(Normal, TEXT("RGB"), MP_Normal);
			}
		}
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}
}
