#include "RockKitArtCommandlet.h"

#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogRockKitArt, Log, All);

namespace
{
	const TCHAR* const RockKitFolder = TEXT("/Game/Rim3D/Generated/RockKit");
	const TCHAR* const RockKitMaterials = TEXT("/Game/Rim3D/Generated/RockKit/Materials");
	const TCHAR* const RockKitCliffs = TEXT("/Game/Rim3D/Generated/RockKit/Cliffs");

	bool RockKitSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogRockKitArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	bool RockKitConnect(UMaterialExpression* From, const TCHAR* FromPin, UMaterialExpression* To, const TCHAR* ToPin)
	{
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(From, FromPin, To, ToPin))
		{
			UE_LOG(LogRockKitArt, Error, TEXT("Could not connect %s to %s pin '%s'"), *From->GetName(), *To->GetName(), ToPin);
			return false;
		}
		return true;
	}

	bool RockKitOutput(UMaterialExpression* From, const TCHAR* FromPin, EMaterialProperty Property)
	{
		if (!UMaterialEditingLibrary::ConnectMaterialProperty(From, FromPin, Property))
		{
			UE_LOG(LogRockKitArt, Error, TEXT("Could not connect %s to a material output"), *From->GetName());
			return false;
		}
		return true;
	}

	template <typename T>
	T* RockKitNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	UMaterialExpressionConstant* RockKitConstant(UMaterial* Material, float Value, int32 X, int32 Y)
	{
		auto* Node = RockKitNode<UMaterialExpressionConstant>(Material, X, Y);
		Node->R = Value;
		return Node;
	}

	UMaterialExpressionScalarParameter* RockKitScalar(UMaterial* Material, const TCHAR* Name, float Value, int32 X, int32 Y)
	{
		auto* Node = RockKitNode<UMaterialExpressionScalarParameter>(Material, X, Y);
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		return Node;
	}

	/** A Lerp node with its three inputs connected. */
	UMaterialExpressionLinearInterpolate* RockKitLerp(UMaterial* Material, UMaterialExpression* A, UMaterialExpression* B, UMaterialExpression* Alpha, int32 X, int32 Y)
	{
		auto* Node = RockKitNode<UMaterialExpressionLinearInterpolate>(Material, X, Y);
		RockKitConnect(A, TEXT(""), Node, TEXT("A"));
		RockKitConnect(B, TEXT(""), Node, TEXT("B"));
		RockKitConnect(Alpha, TEXT(""), Node, TEXT("Alpha"));
		return Node;
	}

	UMaterialExpressionMultiply* RockKitMultiply(UMaterial* Material, UMaterialExpression* A, const TCHAR* APin, UMaterialExpression* B, int32 X, int32 Y)
	{
		auto* Node = RockKitNode<UMaterialExpressionMultiply>(Material, X, Y);
		RockKitConnect(A, APin, Node, TEXT("A"));
		RockKitConnect(B, TEXT(""), Node, TEXT("B"));
		return Node;
	}

	// Photo detail: a scanned rock texture (the terrain's own rock layer) laid on in world space from three
	// sides, so every kit piece gets fine grain that never lines up with its neighbours' (no repeated seams).
	// Against tiling: a second, coarser and turned sampling is mixed in by a slow world-space noise, which also
	// lightens and darkens the rock in broad patches; strata are faint level bands, warped by the same noise.
	// Astra's baked maps stay the base; the detail only modulates them.
	const TCHAR* const RockKitDetailColour = TEXT(
		"float3 w = pow(abs(N), 4.0); w /= max(w.x + w.y + w.z, 1e-4);\n"
		"float3 p = WP * Scale;\n"
		"float3 q = WP * (Scale * 0.37) + float3(17.3, 5.1, 11.7);\n"
		"float3 c1 = Texture2DSample(Tex, TexSampler, p.yz).rgb * w.x + Texture2DSample(Tex, TexSampler, p.xz).rgb * w.y + Texture2DSample(Tex, TexSampler, p.xy).rgb * w.z;\n"
		"float3 c2 = Texture2DSample(Tex, TexSampler, q.zy).rgb * w.x + Texture2DSample(Tex, TexSampler, q.zx).rgb * w.y + Texture2DSample(Tex, TexSampler, q.yx).rgb * w.z;\n"
		"float3 g = WP * MacroScale; float3 i = floor(g); float3 u = frac(g); u = u * u * (3.0 - 2.0 * u);\n"
		"float4 k = float4(12.9898, 78.233, 37.719, 43758.5453);\n"
		"float n000 = frac(sin(dot(i, k.xyz)) * k.w), n100 = frac(sin(dot(i + float3(1, 0, 0), k.xyz)) * k.w);\n"
		"float n010 = frac(sin(dot(i + float3(0, 1, 0), k.xyz)) * k.w), n110 = frac(sin(dot(i + float3(1, 1, 0), k.xyz)) * k.w);\n"
		"float n001 = frac(sin(dot(i + float3(0, 0, 1), k.xyz)) * k.w), n101 = frac(sin(dot(i + float3(1, 0, 1), k.xyz)) * k.w);\n"
		"float n011 = frac(sin(dot(i + float3(0, 1, 1), k.xyz)) * k.w), n111 = frac(sin(dot(i + float3(1, 1, 1), k.xyz)) * k.w);\n"
		"float n = lerp(lerp(lerp(n000, n100, u.x), lerp(n010, n110, u.x), u.y), lerp(lerp(n001, n101, u.x), lerp(n011, n111, u.x), u.y), u.z);\n"
		"float3 c = lerp(c1, c2, smoothstep(0.3, 0.7, n));\n"
		"float band = sin((WP.z + (n - 0.5) * StrataWarp) * StrataFreq) * sin((WP.z + 37.0) * StrataFreq * 0.43);\n"
		"float tone = (1.0 + MacroAmount * (n - 0.5) * 2.0) * (1.0 + StrataAmount * band);\n"
		"float lum = dot(c, float3(0.3, 0.59, 0.11));\n"
		"float3 f = lerp(clamp(lum / Mean, 0.35, 1.9).xxx, clamp(c / Mean, 0.3, 2.0), ColourMix) * tone;\n"
		"return float4(lerp(float3(1, 1, 1), f, Strength), (Mean - lum) * RoughVar * Strength);\n");
	const TCHAR* const RockKitDetailNormal = TEXT(
		"float3 w = pow(abs(N), 4.0); w /= max(w.x + w.y + w.z, 1e-4);\n"
		"float3 p = WP * Scale;\n"
		"float2 d = (Texture2DSample(Tex, TexSampler, p.yz).rg * 2 - 1) * w.x + (Texture2DSample(Tex, TexSampler, p.xz).rg * 2 - 1) * w.y + (Texture2DSample(Tex, TexSampler, p.xy).rg * 2 - 1) * w.z;\n"
		"return normalize(float3(K.xy + d * Strength, K.z));\n");

	// The scanned cliffs' shared look (docs/design/natural-cliffs.md; tools/terrain_preview/cliffs_textured.py rock_finish is
	// the same recipe): every scan pulled to the map's one rock, broad light and dark, rust and dark water streaks, moss
	// where it faces up (not by the salt water), the tide's dark band. Returns the colour, and in w how wet it is.
	const TCHAR* const RockKitCliffLook = TEXT(
		"if (On < 0.5) return float4(Base, 0);\n"
		"struct FNoise {\n"
		"  float Hash(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17.0; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }\n"
		"  float At(float3 x) { float3 i = floor(x), f = frac(x); f = f * f * (3.0 - 2.0 * f);\n"
		"    return lerp(lerp(lerp(Hash(i), Hash(i + float3(1, 0, 0)), f.x), lerp(Hash(i + float3(0, 1, 0)), Hash(i + float3(1, 1, 0)), f.x), f.y),\n"
		"      lerp(lerp(Hash(i + float3(0, 0, 1)), Hash(i + float3(1, 0, 1)), f.x), lerp(Hash(i + float3(0, 1, 1)), Hash(i + float3(1, 1, 1)), f.x), f.y), f.z); }\n"
		"  float Fbm(float3 x) { return 0.533 * At(x) + 0.267 * At(x * 2.03 + 7.1) + 0.133 * At(x * 4.01 + 3.7) + 0.067 * At(x * 8.05 + 1.3); }\n"
		"} Fn;\n"
		"float3 m = fmod(WP * 0.01, 4096.0) + 8192.0;\n"
		"float3 c = Base * clamp(1.0 + Pull * (Rock / max(Mean, 0.01) - 1.0), 0.35, 3.5);\n"
		"float lum = dot(c, float3(0.2126, 0.7152, 0.0722));\n"
		"c = lerp(c, lum * Rock / max(dot(Rock, float3(0.2126, 0.7152, 0.0722)), 0.01), 0.85 * Pull);\n"
		"c = lerp(c, c * float3(1.25, 0.84, 0.5), 0.55 * smoothstep(0.5, 0.66, Fn.Fbm(m * 0.11)));\n"
		"c *= lerp(0.7, 1.2, Fn.Fbm(m * 0.06 + 31.0));\n"
		"c = lerp(c, c * 0.3, 0.75 * smoothstep(0.54, 0.68, Fn.Fbm(m * float3(0.9, 0.9, 0.05))));\n"
		"float over = (WP.z - WaterZ) * 0.01;\n"
		"float moss = smoothstep(0.35, 0.85, N.z + (Fn.Fbm(m * 0.9) - 0.5) * 0.9) * smoothstep(2.5, 8.0, over);\n"
		"c = lerp(c, lerp(float3(0.035, 0.05, 0.012), float3(0.085, 0.095, 0.028), Fn.Fbm(m * 2.5)), 0.72 * moss);\n"
		"float tide = 1.0 - smoothstep(0.9, 2.3, over + (Fn.Fbm(m * 0.5) - 0.5) * 1.6);\n"
		"return float4(lerp(c, c * float3(0.24, 0.23, 0.2), tide), tide);\n");

	void RockKitInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(0, From);
	}

	UMaterialExpressionCustom* RockKitCustom(UMaterial* Material, const TCHAR* Description, const TCHAR* Code, ECustomMaterialOutputType Type, int32 X, int32 Y)
	{
		auto* Node = RockKitNode<UMaterialExpressionCustom>(Material, X, Y);
		Node->Description = Description;
		Node->Code = Code;
		Node->OutputType = Type;
		Node->Inputs.Reset();
		return Node;
	}

	UMaterialExpressionTextureObjectParameter* RockKitTextureObject(UMaterial* Material, const TCHAR* Name, const TCHAR* Path, const TCHAR* Fallback, EMaterialSamplerType Type, int32 X, int32 Y)
	{
		auto* Node = RockKitNode<UMaterialExpressionTextureObjectParameter>(Material, X, Y);
		Node->ParameterName = Name;
		Node->Texture = LoadObject<UTexture2D>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Node->Texture)
		{
			UE_LOG(LogRockKitArt, Warning, TEXT("No %s (run the terrain-materials art step); rock detail uses a flat stand-in"), Path);
			Node->Texture = LoadObject<UTexture2D>(nullptr, Fallback, nullptr, LOAD_NoWarn | LOAD_Quiet);
		}
		Node->SamplerType = Type;
		return Node;
	}

	UMaterial* RockKitMaster(IAssetTools& Tools)
	{
		const FString Name = TEXT("M_RockPBR");
		UMaterial* Material = LoadObject<UMaterial>(nullptr, *(FString(RockKitFolder) / Name + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Material)
		{
			// Built again on every run, so a fix here reaches the saved material.
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
		}
		else
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(Name, RockKitFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (!Material)
		{
			return nullptr;
		}
		Material->bUsedWithInstancedStaticMeshes = true;
		Material->bUsedWithNanite = true;

		// Which UV set the maps read.
		auto* Uv0 = RockKitNode<UMaterialExpressionTextureCoordinate>(Material, -1500, -200);
		Uv0->CoordinateIndex = 0;
		auto* Uv1 = RockKitNode<UMaterialExpressionTextureCoordinate>(Material, -1500, -100);
		Uv1->CoordinateIndex = 1;
		auto* UvPick = RockKitLerp(Material, Uv0, Uv1, RockKitScalar(Material, TEXT("UseUV1"), 0.0f, -1500, 0), -1200, -100);

		const auto Sample = [Material, UvPick](const TCHAR* Param, int32 Y, const TCHAR* DefaultPath, EMaterialSamplerType Type)
		{
			auto* Node = RockKitNode<UMaterialExpressionTextureSampleParameter2D>(Material, -900, Y);
			Node->ParameterName = Param;
			Node->Texture = LoadObject<UTexture2D>(nullptr, DefaultPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			Node->SamplerType = Type;
			RockKitConnect(UvPick, TEXT(""), Node, TEXT("UVs"));
			return Node;
		};
		// The grey maps are masks (linear); GunArt made T_GunMaskWhite for M_GunPBR's mask defaults.
		auto* Base = Sample(TEXT("BaseColorMap"), -400, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"), SAMPLERTYPE_Color);
		auto* Normal = Sample(TEXT("NormalMap"), -100, TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal"), SAMPLERTYPE_Normal);
		auto* Orm = Sample(TEXT("ORMMap"), 300, TEXT("/Game/Rim3D/Generated/Guns/T_GunMaskWhite.T_GunMaskWhite"), SAMPLERTYPE_Masks);
		const auto Channel = [Material, Orm](bool R, bool G, bool B, int32 Y)
		{
			auto* Mask = RockKitNode<UMaterialExpressionComponentMask>(Material, -600, Y);
			Mask->R = R;
			Mask->G = G;
			Mask->B = B;
			Mask->A = false;
			RockKitConnect(Orm, TEXT("RGB"), Mask, TEXT(""));
			return Mask;
		};
		auto* Occlusion = Channel(true, false, false, 300);
		auto* Roughness = Channel(false, true, false, 400);
		auto* Metallic = Channel(false, false, true, 500);

		// The kit's own staining (vertex colour), by VertexTint.
		auto* Paint = RockKitNode<UMaterialExpressionVertexColor>(Material, -900, -700);
		auto* PaintMix = RockKitLerp(Material, RockKitConstant(Material, 1.0f, -900, -600), Paint, RockKitScalar(Material, TEXT("VertexTint"), 1.0f, -900, -500), -600, -650);
		// The scanned cliffs' look (CliffLook 1): see RockKitCliffLook.
		const auto Data = [Material](int32 Index, int32 Y)
		{
			auto* Node = RockKitNode<UMaterialExpressionPerInstanceCustomData>(Material, -1800, Y);
			Node->DataIndex = Index;
			return Node;
		};
		const auto Join = [Material](UMaterialExpression* A, UMaterialExpression* B, int32 X, int32 Y)
		{
			auto* Node = RockKitNode<UMaterialExpressionAppendVector>(Material, X, Y);
			RockKitConnect(A, TEXT(""), Node, TEXT("A"));
			RockKitConnect(B, TEXT(""), Node, TEXT("B"));
			return Node;
		};
		auto* CliffPos = RockKitNode<UMaterialExpressionWorldPosition>(Material, -1800, -1500);
		CliffPos->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		auto* CliffMean = RockKitNode<UMaterialExpressionVectorParameter>(Material, -1800, -1700);
		CliffMean->ParameterName = TEXT("MeanColor");
		CliffMean->DefaultValue = FLinearColor(0.2f, 0.2f, 0.2f);
		auto* CliffMeanRgb = RockKitNode<UMaterialExpressionComponentMask>(Material, -1600, -1700);
		CliffMeanRgb->R = CliffMeanRgb->G = CliffMeanRgb->B = true;
		CliffMeanRgb->A = false;
		RockKitConnect(CliffMean, TEXT(""), CliffMeanRgb, TEXT(""));
		auto* CliffBase = RockKitNode<UMaterialExpressionComponentMask>(Material, -700, -450);
		CliffBase->R = CliffBase->G = CliffBase->B = true;
		CliffBase->A = false;
		RockKitConnect(Base, TEXT("RGB"), CliffBase, TEXT(""));
		auto* CliffLook = RockKitCustom(Material, TEXT("CliffLook"), RockKitCliffLook, CMOT_Float4, -1300, -1400);
		RockKitInput(CliffLook, TEXT("Base"), CliffBase);
		RockKitInput(CliffLook, TEXT("On"), RockKitScalar(Material, TEXT("CliffLook"), 0.0f, -1600, -1800));
		RockKitInput(CliffLook, TEXT("Mean"), CliffMeanRgb);
		RockKitInput(CliffLook, TEXT("Rock"), Join(Join(Data(2, -1400), Data(3, -1300), -1600, -1400), Data(4, -1200), -1500, -1300));
		RockKitInput(CliffLook, TEXT("Pull"), Data(5, -1100));
		RockKitInput(CliffLook, TEXT("WaterZ"), Data(6, -1000));
		RockKitInput(CliffLook, TEXT("WP"), CliffPos);
		RockKitInput(CliffLook, TEXT("N"), RockKitNode<UMaterialExpressionVertexNormalWS>(Material, -1800, -900));
		auto* CliffRgb = RockKitNode<UMaterialExpressionComponentMask>(Material, -1000, -1400);
		CliffRgb->R = CliffRgb->G = CliffRgb->B = true;
		CliffRgb->A = false;
		RockKitConnect(CliffLook, TEXT(""), CliffRgb, TEXT(""));
		auto* CliffTide = RockKitNode<UMaterialExpressionComponentMask>(Material, -1000, -1300);
		CliffTide->R = CliffTide->G = CliffTide->B = false;
		CliffTide->A = true;
		RockKitConnect(CliffLook, TEXT(""), CliffTide, TEXT(""));
		auto* Painted0 = RockKitMultiply(Material, CliffRgb, TEXT(""), PaintMix, -400, -500);

		// Photo detail (see RockKitDetailColour): DetailStrength 0 turns it off.
		auto* WorldPos = RockKitNode<UMaterialExpressionWorldPosition>(Material, -1500, 1300);
		WorldPos->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		auto* WorldNormal = RockKitNode<UMaterialExpressionVertexNormalWS>(Material, -1500, 1400);
		auto* DetailScale = RockKitScalar(Material, TEXT("DetailScale"), 1.0f / 160.0f, -1500, 1500);
		auto* DetailColour = RockKitCustom(Material, TEXT("RockDetailColour"), RockKitDetailColour, CMOT_Float4, -900, 1300);
		RockKitInput(DetailColour, TEXT("Tex"), RockKitTextureObject(Material, TEXT("DetailColorMap"), TEXT("/Game/Rim3D/Generated/Terrain/Textures/T_rock_color.T_rock_color"), TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"), SAMPLERTYPE_Color, -1200, 1300));
		RockKitInput(DetailColour, TEXT("WP"), WorldPos);
		RockKitInput(DetailColour, TEXT("N"), WorldNormal);
		RockKitInput(DetailColour, TEXT("Scale"), DetailScale);
		RockKitInput(DetailColour, TEXT("Mean"), RockKitScalar(Material, TEXT("DetailMean"), 0.3f, -1200, 1600));
		RockKitInput(DetailColour, TEXT("ColourMix"), RockKitScalar(Material, TEXT("DetailColourMix"), 0.2f, -1200, 1700));
		RockKitInput(DetailColour, TEXT("RoughVar"), RockKitScalar(Material, TEXT("DetailRoughVar"), 0.5f, -1200, 1800));
		RockKitInput(DetailColour, TEXT("Strength"), RockKitScalar(Material, TEXT("DetailStrength"), 0.4f, -1200, 1900));
		// Broad patches about 15 m across (world units are cm); strata about every 2.5 m, warped up to 3 m.
		RockKitInput(DetailColour, TEXT("MacroScale"), RockKitScalar(Material, TEXT("MacroScale"), 1.0f / 1500.0f, -1500, 2200));
		RockKitInput(DetailColour, TEXT("MacroAmount"), RockKitScalar(Material, TEXT("MacroAmount"), 0.15f, -1500, 2300));
		RockKitInput(DetailColour, TEXT("StrataFreq"), RockKitScalar(Material, TEXT("StrataFreq"), 0.025f, -1500, 2400));
		RockKitInput(DetailColour, TEXT("StrataAmount"), RockKitScalar(Material, TEXT("StrataAmount"), 0.08f, -1500, 2500));
		RockKitInput(DetailColour, TEXT("StrataWarp"), RockKitScalar(Material, TEXT("StrataWarp"), 300.0f, -1500, 2600));
		auto* DetailRgb = RockKitNode<UMaterialExpressionComponentMask>(Material, -600, 1300);
		DetailRgb->R = DetailRgb->G = DetailRgb->B = true;
		DetailRgb->A = false;
		RockKitConnect(DetailColour, TEXT(""), DetailRgb, TEXT(""));
		auto* DetailRough = RockKitNode<UMaterialExpressionComponentMask>(Material, -600, 1400);
		DetailRough->R = DetailRough->G = DetailRough->B = false;
		DetailRough->A = true;
		RockKitConnect(DetailColour, TEXT(""), DetailRough, TEXT(""));
		auto* Painted = RockKitMultiply(Material, Painted0, TEXT(""), DetailRgb, -300, -500);

		auto* DetailNormal = RockKitCustom(Material, TEXT("RockDetailNormal"), RockKitDetailNormal, CMOT_Float3, -600, 0);
		RockKitInput(DetailNormal, TEXT("Tex"), RockKitTextureObject(Material, TEXT("DetailNormalMap"), TEXT("/Game/Rim3D/Generated/Terrain/Textures/T_rock_normal.T_rock_normal"), TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal"), SAMPLERTYPE_Normal, -1200, 2000));
		RockKitInput(DetailNormal, TEXT("K"), Normal);
		RockKitInput(DetailNormal, TEXT("WP"), WorldPos);
		RockKitInput(DetailNormal, TEXT("N"), WorldNormal);
		RockKitInput(DetailNormal, TEXT("Scale"), DetailScale);
		RockKitInput(DetailNormal, TEXT("Strength"), RockKitScalar(Material, TEXT("DetailNormalStrength"), 0.4f, -1200, 2100));

		// Moss (custom data 0): towards MossColor by MossStrength.
		auto* Moss = RockKitNode<UMaterialExpressionPerInstanceCustomData>(Material, -900, -1000);
		Moss->DataIndex = 0;
		auto* MossColor = RockKitNode<UMaterialExpressionVectorParameter>(Material, -900, -1200);
		MossColor->ParameterName = TEXT("MossColor");
		MossColor->DefaultValue = FLinearColor(0.11f, 0.16f, 0.05f);
		auto* MossAmount = RockKitMultiply(Material, Moss, TEXT(""), RockKitScalar(Material, TEXT("MossStrength"), 0.7f, -900, -900), -600, -950);
		auto* Mossed = RockKitLerp(Material, Painted, MossColor, MossAmount, -250, -800);

		// Wet (custom data 1): darker (x WetDarken) and glossier (roughness x WetGloss) at 1.
		auto* Wet = RockKitNode<UMaterialExpressionPerInstanceCustomData>(Material, -900, 700);
		Wet->DataIndex = 1;
		auto* Dry = RockKitConstant(Material, 1.0f, -900, 800);
		auto* DarkMix = RockKitLerp(Material, Dry, RockKitScalar(Material, TEXT("WetDarken"), 0.6f, -900, 900), Wet, -600, 850);
		auto* GlossMix = RockKitLerp(Material, Dry, RockKitScalar(Material, TEXT("WetGloss"), 0.35f, -900, 1000), Wet, -600, 950);
		auto* BaseOut = RockKitMultiply(Material, Mossed, TEXT(""), DarkMix, -100, -700);
		auto* RoughDetailed = RockKitNode<UMaterialExpressionAdd>(Material, -300, 400);
		RockKitConnect(Roughness, TEXT(""), RoughDetailed, TEXT("A"));
		RockKitConnect(DetailRough, TEXT(""), RoughDetailed, TEXT("B"));
		auto* RoughGloss = RockKitMultiply(Material, RoughDetailed, TEXT(""), GlossMix, -200, 400);
		auto* TideGloss = RockKitLerp(Material, Dry, RockKitScalar(Material, TEXT("TideGloss"), 0.5f, -900, 1100), CliffTide, -400, 1050);
		auto* RoughOut = RockKitMultiply(Material, RoughGloss, TEXT(""), TideGloss, -100, 400);

		bool bOk = RockKitOutput(BaseOut, TEXT(""), MP_BaseColor);
		bOk &= RockKitOutput(DetailNormal, TEXT(""), MP_Normal);
		bOk &= RockKitOutput(RoughOut, TEXT(""), MP_Roughness);
		bOk &= RockKitOutput(Metallic, TEXT(""), MP_Metallic);
		bOk &= RockKitOutput(Occlusion, TEXT(""), MP_AmbientOcclusion);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		RockKitSave(Material);
		return bOk ? Material : nullptr;
	}
}

namespace
{
	/** data/defs/Rules/CliffScans.json: each scan's mean colour (linear), by name. */
	TMap<FString, FLinearColor> RockKitScanColours()
	{
		TMap<FString, FLinearColor> Colours;
		FString Text;
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../data/defs/Rules/CliffScans.json"));
		TArray<TSharedPtr<FJsonValue>> Defs;
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Defs) || Defs.Num() == 0)
		{
			UE_LOG(LogRockKitArt, Warning, TEXT("Could not read %s"), *File);
			return Colours;
		}
		const TSharedPtr<FJsonObject>* Def = nullptr;
		const TSharedPtr<FJsonObject>* Scans = nullptr;
		if (!Defs[0]->TryGetObject(Def) || !(*Def)->TryGetObjectField(TEXT("scans"), Scans))
		{
			return Colours;
		}
		for (const auto& Entry : (*Scans)->Values)
		{
			const TSharedPtr<FJsonObject>* Scan = nullptr;
			const TArray<TSharedPtr<FJsonValue>>* Mean = nullptr;
			if (Entry.Value->TryGetObject(Scan) && (*Scan)->TryGetArrayField(TEXT("meanColor"), Mean) && Mean->Num() == 3)
			{
				Colours.Add(FString(Entry.Key), FLinearColor(static_cast<float>((*Mean)[0]->AsNumber()), static_cast<float>((*Mean)[1]->AsNumber()), static_cast<float>((*Mean)[2]->AsNumber())));
			}
		}
		// The cave kit's plain rock (docs/design/cave-kit.md) wears the map's rock colour too.
		FString KitText;
		TSharedPtr<FJsonObject> Kit;
		const FString KitFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/cave_kit_art.json"));
		const TSharedPtr<FJsonObject>* Means = nullptr;
		if (FFileHelper::LoadFileToString(KitText, *KitFile) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(KitText), Kit) && Kit.IsValid() && Kit->TryGetObjectField(TEXT("means"), Means))
		{
			for (const auto& Entry : (*Means)->Values)
			{
				const TArray<TSharedPtr<FJsonValue>>* Mean = nullptr;
				if (Entry.Value->TryGetArray(Mean) && Mean->Num() == 3)
				{
					Colours.Add(FString(Entry.Key), FLinearColor(static_cast<float>((*Mean)[0]->AsNumber()), static_cast<float>((*Mean)[1]->AsNumber()), static_cast<float>((*Mean)[2]->AsNumber())));
				}
			}
		}
		return Colours;
	}
}

URockKitArtCommandlet::URockKitArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 URockKitArtCommandlet::Main(const FString& Params)
{
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	UMaterial* Master = RockKitMaster(Tools);
	if (!Master)
	{
		UE_LOG(LogRockKitArt, Error, TEXT("M_RockPBR was not made"));
		return 1;
	}
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.ScanPathsSynchronous({FString(RockKitMaterials), FString(RockKitCliffs)}, true);
	TArray<FAssetData> Found;
	Registry.GetAssetsByPath(FName(RockKitMaterials), Found, true);
	Registry.GetAssetsByPath(FName(RockKitCliffs), Found, true);
	const TMap<FString, FLinearColor> ScanColours = RockKitScanColours();
	int32 Moved = 0;
	for (const FAssetData& Data : Found)
	{
		UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Data.GetAsset());
		if (!Instance)
		{
			continue;
		}
		// GunArt set UseORM on M_GunPBR; M_RockPBR always reads the ORM map, and the parameter names of the maps are the same.
		Instance->SetParentEditorOnly(Master);
		const bool bWaterfall = Instance->GetName().StartsWith(TEXT("MI_WF_"));
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseUV1")), bWaterfall ? 1.0f : 0.0f);
		// MI_<scan>: the scan's own colour and the cliffs' shared look; its map is 4K, so the kit's added grain stays off.
		if (Data.PackagePath.ToString().StartsWith(RockKitCliffs))
		{
			const FLinearColor* Mean = ScanColours.Find(Instance->GetName().RightChop(3));
			Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MeanColor")), Mean ? *Mean : FLinearColor(0.2f, 0.2f, 0.2f));
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("CliffLook")), 1.0f);
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("DetailStrength")), 0.0f);
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("DetailNormalStrength")), 0.0f);
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("VertexTint")), 0.0f);
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MossStrength")), 0.25f);
		}
		Instance->PostEditChange();
		RockKitSave(Instance);
		++Moved;
	}
	UE_LOG(LogRockKitArt, Display, TEXT("RockKitArt: M_RockPBR made, %d kit material(s) moved onto it"), Moved);
	return Moved > 0 ? 0 : 1;
}
