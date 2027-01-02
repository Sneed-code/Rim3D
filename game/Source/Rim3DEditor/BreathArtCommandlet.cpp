#include "BreathArtCommandlet.h"

#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Misc/PackageName.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "BreathFxData.h"
#include "BreathPicture.h"

DEFINE_LOG_CATEGORY_STATIC(LogBreathArt, Log, All);

namespace
{
	template <typename T>
	T* BreathArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	bool BreathArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogBreathArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/** True if the asset should be made: it is not there, or -force (then its file is deleted first). */
	bool BreathArtWanted(const TCHAR* Name, bool bForce)
	{
		const FString Package = FString(BreathFxData::Folder) / Name;
		if (!FPackageName::DoesPackageExist(Package))
		{
			return true;
		}
		if (bForce)
		{
			IFileManager::Get().Delete(*FPackageName::LongPackageNameToFilename(Package, FPackageName::GetAssetPackageExtension()), false, true);
		}
		return bForce;
	}

	UMaterial* BreathArtNewMaterial(IAssetTools& Tools, const TCHAR* Name)
	{
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, BreathFxData::Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogBreathArt, Error, TEXT("Could not create %s/%s"), BreathFxData::Folder, Name);
			return nullptr;
		}
		Material->MaterialDomain = MD_Surface;
		Material->TwoSided = true;
		Material->bEnableResponsiveAA = true;
		bool bNeedsRecompile = false;
		Material->SetMaterialUsage(bNeedsRecompile, MATUSAGE_InstancedStaticMeshes);
		return Material;
	}

	UMaterialExpressionCustom* BreathArtCustom(UMaterial* Material, const TCHAR* Description, ECustomMaterialOutputType Type, const TCHAR* Code, int32 X, int32 Y)
	{
		auto* Custom = BreathArtNode<UMaterialExpressionCustom>(Material, X, Y);
		Custom->Description = Description;
		Custom->OutputType = Type;
		Custom->Code = Code;
		Custom->Inputs.Reset();
		return Custom;
	}

	void BreathArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(0, From);
	}

	UMaterialExpression* BreathArtData(UMaterial* Material, int32 Index, float Default, int32 X, int32 Y)
	{
		auto* Node = BreathArtNode<UMaterialExpressionPerInstanceCustomData>(Material, X, Y);
		Node->DataIndex = Index;
		Node->ConstDefaultValue = Default;
		return Node;
	}

	void BreathArtConstant(UMaterial* Material, float Value, EMaterialProperty Property, int32 X, int32 Y)
	{
		auto* Node = BreathArtNode<UMaterialExpressionConstant>(Material, X, Y);
		Node->R = Value;
		UMaterialEditingLibrary::ConnectMaterialProperty(Node, TEXT(""), Property);
	}

	bool BreathArtFinish(UMaterial* Material)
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
				UE_LOG(LogBreathArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		return BreathArtSave(Material) && !bErrors;
	}

	UTexture2D* BreathArtPictures()
	{
		const std::vector<uint8_t> Sheet = BreathPicture::Sheet();
		const int32 Side = BreathPicture::Across * BreathPicture::Pixels;
		TArray<uint8> Bgra;
		Bgra.SetNumUninitialized(Side * Side * 4);
		for (int32 I = 0; I < Side * Side; ++I)
		{
			for (int32 C = 0; C < 4; ++C)
			{
				Bgra[I * 4 + C] = C == 3 ? 255 : Sheet[static_cast<size_t>(I)];
			}
		}
		UPackage* Package = CreatePackage(*(FString(BreathFxData::Folder) / TEXT("T_BreathSmoke")));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, TEXT("T_BreathSmoke"), RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Side, Side, 1, 1, TSF_BGRA8, Bgra.GetData());
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_BC7;
		Texture->LODGroup = TEXTUREGROUP_Effects;
		Texture->NeverStream = true;  // a small plane grown by its instance: the streamer would keep a small picture
		Texture->MipGenSettings = TMGS_FromTextureGroup;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->PostEditChange();
		return BreathArtSave(Texture) ? Texture : nullptr;
	}

	bool BreathArtSmoke(IAssetTools& Tools, UTexture2D* Pictures)
	{
		UMaterial* Material = BreathArtNewMaterial(Tools, TEXT("M_BreathSmoke"));
		if (!Material)
		{
			return false;
		}
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		Material->TranslucencyLightingMode = TLM_VolumetricNonDirectional;

		// Breathed-out smoke is grey white; straight off the ember its drops are finer and it looks blue.
		auto* Base = BreathArtCustom(Material, TEXT("BreathBase"), CMOT_Float3, TEXT("return lerp(float3(0.80, 0.79, 0.77), float3(0.50, 0.58, 0.72), saturate(Blue));\n"), -700, -300);
		BreathArtInput(Base, TEXT("Blue"), BreathArtData(Material, BreathFxData::DataBlue, 0.0f, -1000, -300));
		UMaterialEditingLibrary::ConnectMaterialProperty(Base, TEXT(""), MP_BaseColor);

		auto* Picture = BreathArtNode<UMaterialExpressionTextureObject>(Material, -1000, 0);
		Picture->Texture = Pictures;
		Picture->SamplerType = SAMPLERTYPE_LinearColor;
		auto* Opacity = BreathArtCustom(Material, TEXT("BreathOpacity"), CMOT_Float1, TEXT(
			"float i = clamp(round(Look), 0.0, 15.0);\n"
			"float2 cell = float2(fmod(i, 4.0), floor(i / 4.0));\n"
			"float2 uv = clamp(UV, 0.012, 0.988);\n"
			"float s = Texture2DSample(Tex, TexSampler, (cell + uv) / 4.0).r;\n"
			"return saturate(s * Opacity) * saturate((Depth - 12.0) / 45.0);\n"), -650, 100);
		BreathArtInput(Opacity, TEXT("UV"), BreathArtNode<UMaterialExpressionTextureCoordinate>(Material, -1000, -100));
		BreathArtInput(Opacity, TEXT("Tex"), Picture);
		BreathArtInput(Opacity, TEXT("Look"), BreathArtData(Material, BreathFxData::DataLook, 0.0f, -1000, 120));
		BreathArtInput(Opacity, TEXT("Opacity"), BreathArtData(Material, BreathFxData::DataOpacity, 0.5f, -1000, 220));
		BreathArtInput(Opacity, TEXT("Depth"), BreathArtNode<UMaterialExpressionPixelDepth>(Material, -1000, 320));
		auto* Fade = BreathArtNode<UMaterialExpressionDepthFade>(Material, -350, 150);
		Fade->FadeDistanceDefault = 8.0f;
		Fade->InOpacity.Connect(0, Opacity);
		Fade->FadeDistance.Connect(0, BreathArtData(Material, BreathFxData::DataSoft, 8.0f, -650, 320));
		UMaterialEditingLibrary::ConnectMaterialProperty(Fade, TEXT(""), MP_Opacity);
		BreathArtConstant(Material, 1.0f, MP_Roughness, -350, -100);
		BreathArtConstant(Material, 0.0f, MP_Specular, -350, -20);
		return BreathArtFinish(Material);
	}

	bool BreathArtEmber(IAssetTools& Tools)
	{
		UMaterial* Material = BreathArtNewMaterial(Tools, TEXT("M_BreathEmber"));
		if (!Material)
		{
			return false;
		}
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		// The lit ring is small and uneven; round it a faint shine.
		auto* Glow = BreathArtCustom(Material, TEXT("BreathEmber"), CMOT_Float3, TEXT(
			"float2 d = UV * 2.0 - 1.0;\n"
			"float r = length(d);\n"
			"float a = atan2(d.y, d.x);\n"
			"float edge = 0.27 + 0.03 * sin(a * 3.0 + 1.0) + 0.02 * sin(a * 7.0 + Hot * 5.0);\n"
			"float core = 1.0 - smoothstep(edge * 0.55, edge, r);\n"
			"float shine = pow(saturate(1.0 - r), 3.0) * 0.22;\n"
			"float3 c = lerp(float3(0.75, 0.08, 0.01), float3(1.0, 0.42, 0.10), saturate(Hot));\n"
			"return c * (core * (0.65 + 0.35 * Hot) + shine) * Bright;\n"), -500, -100);
		BreathArtInput(Glow, TEXT("UV"), BreathArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -100));
		BreathArtInput(Glow, TEXT("Bright"), BreathArtData(Material, 0, 1.0f, -900, 50));
		BreathArtInput(Glow, TEXT("Hot"), BreathArtData(Material, 1, 0.3f, -900, 150));
		// As bright at noon as at night to a camera set for either, as all our glows.
		auto* Unexposed = BreathArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, -250, -100);
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Glow);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
		return BreathArtFinish(Material);
	}
}

UBreathArtCommandlet::UBreathArtCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UBreathArtCommandlet::Main(const FString& Params)
{
	const bool bForce = FParse::Param(*Params, TEXT("force"));
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Failures = 0;
	const bool bPictures = BreathArtWanted(TEXT("T_BreathSmoke"), bForce);
	UTexture2D* Pictures = bPictures ? BreathArtPictures() : LoadObject<UTexture2D>(nullptr, *(FString(BreathFxData::Folder) / TEXT("T_BreathSmoke.T_BreathSmoke")));
	if (!Pictures)
	{
		UE_LOG(LogBreathArt, Error, TEXT("The smoke pictures could not be made or loaded"));
		return 1;
	}
	if (BreathArtWanted(TEXT("M_BreathSmoke"), bForce))
	{
		Failures += BreathArtSmoke(Tools, Pictures) ? 0 : 1;
	}
	if (BreathArtWanted(TEXT("M_BreathEmber"), bForce))
	{
		Failures += BreathArtEmber(Tools) ? 0 : 1;
	}
	UE_LOG(LogBreathArt, Display, TEXT("BreathArt: done, %d failures"), Failures);
	return Failures == 0 ? 0 : 1;
}
