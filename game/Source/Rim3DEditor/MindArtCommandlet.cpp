#include "MindArtCommandlet.h"

#include "AssetToolsModule.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/PackageName.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

#include "MindArtData.h"
#include "SpellGuideShader.h"

DEFINE_LOG_CATEGORY_STATIC(LogMindArt, Log, All);

namespace
{
	// Scene texture ids as in SeeThroughArtCommandlet.cpp: 1 scene depth, 13 custom depth, 25 custom stencil. A line two pixels
	// wide just outside a marked shape, softer where something stands before it, and a breath of its colour over the shape.
	const TCHAR* const MindArtOutlineCode = TEXT(
		"float2 uv = GetDefaultSceneTextureUV(Parameters, 1);\n"
		"float2 px = View.BufferSizeAndInvSize.zw * Thickness;\n"
		"float st = floor(SceneTextureLookup(uv, 25, false).r + 0.5);\n"
		"bool inside = st > 40.5 && st < 44.5;\n"
		"float mark = inside ? st : 0.0;\n"
		"float edge = 0.0;\n"
		"float behind = 0.0;\n"
		"if (!inside)\n"
		"{\n"
		"  for (int i = 0; i < 12; ++i)\n"
		"  {\n"
		"    float a = 6.2831853 * i / 12.0;\n"
		"    float2 nuv = uv + float2(cos(a), sin(a)) * px;\n"
		"    float nst = floor(SceneTextureLookup(nuv, 25, false).r + 0.5);\n"
		"    if (nst > 40.5 && nst < 44.5)\n"
		"    {\n"
		"      mark = max(mark, nst);\n"
		"      edge += 1.0 / 6.0;\n"
		"      behind = max(behind, step(SceneTextureLookup(nuv, 1, false).r + 20.0, SceneTextureLookup(nuv, 13, false).r));\n"
		"    }\n"
		"  }\n"
		"}\n"
		"if (mark < 1.0) { return Scene.rgb; }\n"
		"float3 tint = mark < 41.5 ? float3(0.62, 0.70, 0.86) : (mark < 42.5 ? float3(0.80, 0.86, 1.0) : (mark < 43.5 ? float3(0.95, 0.30, 0.24) : float3(1.0, 0.62, 0.22)));\n"
		"float strong = mark < 41.5 ? 0.38 : 0.9;\n"
		"float cover = inside ? (mark < 41.5 ? 0.0 : 0.05) : saturate(edge) * strong * lerp(1.0, 0.45, behind);\n"
		"return lerp(Scene.rgb, tint, cover);\n");

	// In the black of a starless maw (nothing in the scene's depth, so only solid things hide anybody): a bright line round each,
	// a glow outside it that fades, and a breath of the colour over the shape, more towards its rim.
	const TCHAR* const MindArtMawCode = TEXT(
		"float2 uv = GetDefaultSceneTextureUV(Parameters, 1);\n"
		"float2 px = View.BufferSizeAndInvSize.zw * Thickness;\n"
		"float st = floor(SceneTextureLookup(uv, 25, false).r + 0.5);\n"
		"bool inside = st > 44.5 && st < 48.5;\n"
		"float mark = inside ? st : 0.0;\n"
		"float line1 = 0.0;\n"
		"float glow = 0.0;\n"
		"float solid = step(SceneTextureLookup(uv, 1, false).r + 25.0, SceneTextureLookup(uv, 13, false).r);\n"
		"float hidden = inside ? solid : 1.0;\n"
		"for (int ring = 0; ring < 3; ++ring)\n"
		"{\n"
		"  float wide = ring == 0 ? 1.0 : (ring == 1 ? 2.6 : 5.0);\n"
		"  for (int i = 0; i < 8; ++i)\n"
		"  {\n"
		"    float a = 6.2831853 * (i + 0.33 * ring) / 8.0;\n"
		"    float2 nuv = uv + float2(cos(a), sin(a)) * px * wide;\n"
		"    float nst = floor(SceneTextureLookup(nuv, 25, false).r + 0.5);\n"
		"    bool there = nst > 44.5 && nst < 48.5;\n"
		"    if (there != inside || (there && nst != st))\n"
		"    {\n"
		"      if (ring == 0) { line1 += 0.25; } else { glow += ring == 1 ? 0.07 : 0.03; }\n"
		"    }\n"
		"    if (there && !inside)\n"
		"    {\n"
		"      mark = max(mark, nst);\n"
		"      hidden = min(hidden, step(SceneTextureLookup(nuv, 1, false).r + 25.0, SceneTextureLookup(nuv, 13, false).r));\n"
		"    }\n"
		"  }\n"
		"}\n"
		"if (mark < 1.0) { return Scene.rgb; }\n"
		"float3 tint = mark < 45.5 ? float3(1.0, 0.13, 0.08) : (mark < 46.5 ? float3(0.20, 1.0, 0.34) : (mark < 47.5 ? float3(1.0, 0.80, 0.16) : float3(0.72, 0.78, 0.84)));\n"
		"float cover = saturate(saturate(line1) * 0.95 + glow * 0.8 + (inside ? 0.05 : 0.0)) * lerp(1.0, 0.30, hidden);\n"
		"return lerp(Scene.rgb, tint, cover);\n");

	// The way the bent air's surface faces, in the world: at rest straight at the eye (no bending at all). Heat haze: soft noise in
	// three sizes, streaming slowly round and up; nothing at the rim of the sphere, so its edge never shows.
	const TCHAR* const MindArtFieldCode = TEXT(
		"struct FMind\n"
		"{\n"
		"  float Hash(float3 p) { p = frac(p * 0.3183099 + 0.1); p *= 17.0; return frac(p.x * p.y * p.z * (p.x + p.y + p.z)); }\n"
		"  float Soft(float3 x)\n"
		"  {\n"
		"    float3 i = floor(x); float3 f = frac(x); f = f * f * (3.0 - 2.0 * f);\n"
		"    return lerp(lerp(lerp(Hash(i), Hash(i + float3(1,0,0)), f.x), lerp(Hash(i + float3(0,1,0)), Hash(i + float3(1,1,0)), f.x), f.y),\n"
		"                lerp(lerp(Hash(i + float3(0,0,1)), Hash(i + float3(1,0,1)), f.x), lerp(Hash(i + float3(0,1,1)), Hash(i + float3(1,1,1)), f.x), f.y), f.z);\n"
		"  }\n"
		"  float Air(float3 p) { return Soft(p) * 0.55 + Soft(p * 2.3 + 7.1) * 0.3 + Soft(p * 5.1 + 3.7) * 0.15; }\n"
		"};\n"
		"FMind Mind;\n"
		"float3 c = normalize(Eye);\n"
		"float deep = saturate(dot(normalize(Out), c));\n"
		// Only what lies behind it is bent, the more the farther: the thing held in the middle stays sharp.
		"float body = smoothstep(0.02, 0.55, deep) * smoothstep(1.4, 3.6, Behind / max(Radius, 1.0));\n"
		"float3 p = (World - Middle) / max(Radius, 1.0) * Fine;\n"
		"float turn = T * 0.55;\n"
		"p.xy = float2(p.x * cos(turn) - p.y * sin(turn), p.x * sin(turn) + p.y * cos(turn));\n"
		"p.z -= T * 1.1;\n"
		"float3 side = normalize(cross(float3(0, 0, 1), c) + float3(1e-4, 0, 0));\n"
		"float3 up = cross(c, side);\n"
		"float e = 0.06;\n"
		"float here = Mind.Air(p);\n"
		"float gx = (Mind.Air(p + side * e) - here) / e;\n"
		"float gy = (Mind.Air(p + up * e) - here) / e;\n"
		// A slow squeeze from the rim to the middle on top: the air is drawn in, a weak lens.
		"float3 rim = normalize(Out) - c * dot(normalize(Out), c);\n"
		"float3 n = c + ((side * gx + up * gy) * 0.55 + rim * (0.35 + 0.12 * sin(T * 5.3))) * body * Strength;\n"
		"return normalize(n);\n");

	template <typename T>
	T* MindArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	void MindArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(0, From);
	}

	UMaterialExpression* MindArtScalar(UMaterial* Material, const TCHAR* Name, float Value, int32 Y)
	{
		auto* Node = MindArtNode<UMaterialExpressionScalarParameter>(Material, -900, Y);
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		return Node;
	}

	UMaterialExpression* MindArtScene(UMaterial* Material, ESceneTextureId Id, int32 Y)
	{
		auto* Node = MindArtNode<UMaterialExpressionSceneTexture>(Material, -900, Y);
		Node->SceneTextureId = Id;
		return Node;
	}

	UMaterialExpressionCustom* MindArtCustom(UMaterial* Material, const TCHAR* Name, ECustomMaterialOutputType Type, const TCHAR* Code)
	{
		auto* Custom = MindArtNode<UMaterialExpressionCustom>(Material, -400, 0);
		Custom->Description = Name;
		Custom->OutputType = Type;
		Custom->Code = Code;
		Custom->Inputs.Reset();
		return Custom;
	}

	UMaterial* MindArtNew(const TCHAR* Name)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		return Cast<UMaterial>(Tools.CreateAsset(Name, MindArtData::Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
	}

	/** Compiled, checked for shader errors and saved. */
	bool MindArtFinish(UMaterial* Material)
	{
		UMaterialEditingLibrary::RecompileMaterial(Material);
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		bool bErrors = false;
		if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
		{
			for (const FString& Error : Resource->GetCompileErrors())
			{
				UE_LOG(LogMindArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		UPackage* Package = Material->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Material, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogMindArt, Display, TEXT("%s %s%s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *Material->GetName(), bErrors ? TEXT(" (with errors)") : TEXT(""));
		return bSaved && !bErrors;
	}

	bool MindArtOutline(const TCHAR* Name, const TCHAR* Code)
	{
		UMaterial* Material = MindArtNew(Name);
		if (!Material)
		{
			return false;
		}
		Material->MaterialDomain = MD_PostProcess;
		Material->BlendableLocation = BL_SceneColorAfterTonemapping;
		UMaterialExpressionCustom* Custom = MindArtCustom(Material, TEXT("MindOutline"), CMOT_Float3, Code);
		// The scene's colour, and the other scene textures wired in so the shader binds them for SceneTextureLookup.
		MindArtInput(Custom, TEXT("Scene"), MindArtScene(Material, PPI_PostProcessInput0, -200));
		MindArtInput(Custom, TEXT("UnusedDepth"), MindArtScene(Material, PPI_SceneDepth, -100));
		MindArtInput(Custom, TEXT("UnusedCustomDepth"), MindArtScene(Material, PPI_CustomDepth, 0));
		MindArtInput(Custom, TEXT("UnusedStencil"), MindArtScene(Material, PPI_CustomStencil, 100));
		MindArtInput(Custom, TEXT("Thickness"), MindArtScalar(Material, TEXT("Thickness"), 2.0f, 200));
		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_EmissiveColor);
		return MindArtFinish(Material);
	}

	bool MindArtField()
	{
		UMaterial* Material = MindArtNew(TEXT("M_MindField"));
		if (!Material)
		{
			return false;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		Material->TranslucencyLightingMode = TLM_VolumetricNonDirectional;
		Material->bTangentSpaceNormal = false;
		// Bent by the index of refraction. Set by name: a new material's own choice may be none at all, which bends nothing.
		if (const FByteProperty* Method = FindFProperty<FByteProperty>(UMaterial::StaticClass(), TEXT("RefractionMethod")))
		{
			const int64 Index = Method->Enum ? Method->Enum->GetValueByNameString(TEXT("RM_IndexOfRefraction")) : INDEX_NONE;
			Method->SetPropertyValue_InContainer(Material, Index != INDEX_NONE ? static_cast<uint8>(Index) : uint8(1));
		}
		UMaterialExpressionCustom* Normal = MindArtCustom(Material, TEXT("MindField"), CMOT_Float3, MindArtFieldCode);
		MindArtInput(Normal, TEXT("World"), MindArtNode<UMaterialExpressionWorldPosition>(Material, -900, -300));
		MindArtInput(Normal, TEXT("Eye"), MindArtNode<UMaterialExpressionCameraVectorWS>(Material, -900, -200));
		MindArtInput(Normal, TEXT("Out"), MindArtNode<UMaterialExpressionVertexNormalWS>(Material, -900, -100));
		MindArtInput(Normal, TEXT("T"), MindArtNode<UMaterialExpressionTime>(Material, -900, 0));
		auto* Middle = MindArtNode<UMaterialExpressionVectorParameter>(Material, -900, 100);
		Middle->ParameterName = TEXT("Middle");
		Middle->DefaultValue = FLinearColor::Black;
		MindArtInput(Normal, TEXT("Middle"), Middle);
		MindArtInput(Normal, TEXT("Radius"), MindArtScalar(Material, TEXT("Radius"), 100.0f, 250));
		MindArtInput(Normal, TEXT("Fine"), MindArtScalar(Material, TEXT("Fine"), 2.6f, 330));
		MindArtInput(Normal, TEXT("Strength"), MindArtScalar(Material, TEXT("Strength"), 0.0f, 410));
		auto* Behind = MindArtNode<UMaterialExpressionSubtract>(Material, -900, 490);
		Behind->A.Connect(0, MindArtNode<UMaterialExpressionSceneDepth>(Material, -1150, 490));
		Behind->B.Connect(0, MindArtNode<UMaterialExpressionPixelDepth>(Material, -1150, 570));
		MindArtInput(Normal, TEXT("Behind"), Behind);
		UMaterialEditingLibrary::ConnectMaterialProperty(Normal, TEXT(""), MP_Normal);
		for (const EMaterialProperty Property : {MP_BaseColor, MP_Opacity, MP_Specular})
		{
			auto* None = MindArtNode<UMaterialExpressionConstant>(Material, -300, 200 + 80 * static_cast<int32>(Property == MP_Opacity) + 160 * static_cast<int32>(Property == MP_Specular));
			None->R = 0.0f;
			UMaterialEditingLibrary::ConnectMaterialProperty(None, TEXT(""), Property);
		}
		auto* Index = MindArtNode<UMaterialExpressionConstant>(Material, -300, 460);
		Index->R = 1.07f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Index, TEXT(""), MP_Refraction);
		return MindArtFinish(Material);
	}

	// Drawn over everything and then left out where something stands in front, measured here: the seal lies on ground that is never
	// quite where the sim has it, so it may be a little under it (Slack) and still show; the stream fades softly into what it meets.
	const TCHAR* const MindArtGuideCode = TEXT(
		"Guide.Px = Guide.Grain(Part, Place);\n"
		"float under = Depth - Behind;\n"
		"float seen = 1.0 - smoothstep(Part > 0.5 && Part < 1.5 ? Slack * 0.6 : -Slack, Slack, under);\n"
		"if (seen <= 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		// Never a sheet of light over the whole screen when the eye is in the middle of it.
		"seen *= smoothstep(20.0, 90.0, Depth);\n"
		"return Guide.Draw(Part, Look, Place, Share.x, Clock, Charge, Reach, Fade * seen);\n");

	bool MindArtGuide()
	{
		UMaterial* Material = MindArtNew(TEXT("M_SpellGuide"));
		if (!Material)
		{
			return false;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_AlphaComposite;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->bDisableDepthTest = true;
		const FString Code = FString(TEXT("struct FSpellGuide\n{\n")) + SpellGuideFunctions + TEXT("};\nFSpellGuide Guide;\n") + MindArtGuideCode;
		UMaterialExpressionCustom* Custom = MindArtCustom(Material, TEXT("SpellGuide"), CMOT_Float4, *Code);
		auto* Place = MindArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -400);
		auto* Share = MindArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -320);
		Share->CoordinateIndex = 1;
		MindArtInput(Custom, TEXT("Place"), Place);
		MindArtInput(Custom, TEXT("Share"), Share);
		MindArtInput(Custom, TEXT("Depth"), MindArtNode<UMaterialExpressionPixelDepth>(Material, -900, -240));
		MindArtInput(Custom, TEXT("Behind"), MindArtNode<UMaterialExpressionSceneDepth>(Material, -900, -160));
		MindArtInput(Custom, TEXT("Part"), MindArtScalar(Material, TEXT("Part"), 0.0f, -80));
		MindArtInput(Custom, TEXT("Look"), MindArtScalar(Material, TEXT("Look"), 0.0f, 0));
		MindArtInput(Custom, TEXT("Clock"), MindArtScalar(Material, TEXT("Clock"), 0.0f, 80));
		MindArtInput(Custom, TEXT("Charge"), MindArtScalar(Material, TEXT("Charge"), 1.0f, 160));
		MindArtInput(Custom, TEXT("Reach"), MindArtScalar(Material, TEXT("Reach"), 1.0f, 240));
		MindArtInput(Custom, TEXT("Fade"), MindArtScalar(Material, TEXT("Fade"), 0.0f, 320));
		MindArtInput(Custom, TEXT("Slack"), MindArtScalar(Material, TEXT("Slack"), 5.0f, 400));
		const auto Mask = [Material, Custom](bool bColor, int32 Y)
		{
			auto* Node = MindArtNode<UMaterialExpressionComponentMask>(Material, -200, Y);
			Node->Input.Connect(0, Custom);
			Node->R = Node->G = Node->B = bColor ? 1 : 0;
			Node->A = bColor ? 0 : 1;
			return Node;
		};
		// Through the inverse of the camera's exposure, or it can't be seen at noon (as BlastArtUnexposedEmissive).
		auto* Unexposed = MindArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, 0, 0);
		UMaterialExpression* Glow = Mask(true, 0);
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Glow);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Mask(false, 200), TEXT(""), MP_Opacity);
		return MindArtFinish(Material);
	}
}

UMindArtCommandlet::UMindArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UMindArtCommandlet::Main(const FString& Params)
{
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(MindArtData::Folder), false, true);
	int32 Failures = 0;
	Failures += MindArtOutline(TEXT("M_MindOutline"), MindArtOutlineCode) ? 0 : 1;
	Failures += MindArtOutline(TEXT("M_MawOutline"), MindArtMawCode) ? 0 : 1;
	Failures += MindArtField() ? 0 : 1;
	Failures += MindArtGuide() ? 0 : 1;
	UE_LOG(LogMindArt, Display, TEXT("Mind art done, %d failures"), Failures);
	return Failures == 0 ? 0 : 1;
}
