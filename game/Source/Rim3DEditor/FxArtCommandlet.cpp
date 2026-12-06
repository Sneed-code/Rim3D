#include "FxArtCommandlet.h"

#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "ImageUtils.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "MaterialShared.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "FxArtData.h"

DEFINE_LOG_CATEGORY_STATIC(LogFxArt, Log, All);

namespace
{
	template <typename T>
	T* FxArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	bool FxArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogFxArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	void FxArtDeleteOld(const FString& Name)
	{
		const FString Package = FString(FxArtData::Folder) / Name;
		if (FPackageName::DoesPackageExist(Package))
		{
			IFileManager::Get().Delete(*FPackageName::LongPackageNameToFilename(Package, FPackageName::GetAssetPackageExtension()), false, true);
		}
	}

	UTexture2D* FxArtTexture(const FString& Name, int32& Failures)
	{
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/raw/codex") / Name / (TEXT("T_") + Name + TEXT("_Flipbook.png")));
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogFxArt, Display, TEXT("%s: no %s yet (codex-models art step), skipped"), *Name, *File);
			return nullptr;
		}
		TArray64<uint8> Bytes;
		FImage Image;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogFxArt, Error, TEXT("Could not read %s"), *File);
			++Failures;
			return nullptr;
		}
		const FString TexName = TEXT("T_") + Name;
		FxArtDeleteOld(TexName);
		UPackage* Package = CreatePackage(*(FString(FxArtData::Folder) / TexName));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *TexName, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SRGB = true;
		Texture->CompressionSettings = TC_BC7;
		Texture->LODGroup = TEXTUREGROUP_Effects;
		// Always the full picture (a 1 m plane scaled up many times fooled the streamer into a small mip for the blasts).
		Texture->NeverStream = true;
		Texture->MipGenSettings = TMGS_FromTextureGroup;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->PostEditChange();
		if (!FxArtSave(Texture))
		{
			++Failures;
			return nullptr;
		}
		return Texture;
	}

	UMaterialExpression* FxArtSlot(UMaterial* Material, int32 Index, float Default, int32 X, int32 Y)
	{
		auto* Node = FxArtNode<UMaterialExpressionPerInstanceCustomData>(Material, X, Y);
		Node->DataIndex = Index;
		Node->ConstDefaultValue = Default;
		return Node;
	}

	void FxArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(0, From);
	}

	/**
	 * M_<Name>: a camera-facing additive flipbook sprite. It only adds light, so the premultiplied colour on black needs no
	 * opacity; it is tinted and brightened per instance, through the inverse of the camera's exposure (as M_BlastSpark) so a
	 * brightness of 1 reads as bright at noon and at night.
	 */
	bool FxArtMaterial(IAssetTools& Tools, const FString& Name, UTexture2D* Texture)
	{
		const FString MatName = TEXT("M_") + Name;
		FxArtDeleteOld(MatName);
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(MatName, FxArtData::Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogFxArt, Error, TEXT("Could not create %s/%s"), FxArtData::Folder, *MatName);
			return false;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->bEnableResponsiveAA = true;
		bool bNeedsRecompile = false;
		Material->SetMaterialUsage(bNeedsRecompile, MATUSAGE_InstancedStaticMeshes);

		auto* UV = FxArtNode<UMaterialExpressionTextureCoordinate>(Material, -1400, -200);
		auto* Tex = FxArtNode<UMaterialExpressionTextureObject>(Material, -1400, -80);
		Tex->Texture = Texture;
		Tex->SamplerType = SAMPLERTYPE_Color;
		auto* Glow = FxArtNode<UMaterialExpressionCustom>(Material, -800, -100);
		Glow->Description = TEXT("FxGlow");
		Glow->OutputType = CMOT_Float3;
		Glow->Inputs.Reset();
		// The frame blended with the next, so a slow effect plays smoothly.
		Glow->Code = TEXT(
			"float f = clamp(Frame, 0.0, 62.999);\n"
			"float i0 = floor(f);\n"
			"float i1 = i0 + 1.0;\n"
			"float2 c0 = float2(fmod(i0, 8.0), floor(i0 / 8.0));\n"
			"float2 c1 = float2(fmod(i1, 8.0), floor(i1 / 8.0));\n"
			"float3 a = Texture2DSample(Tex, TexSampler, (c0 + UV) / 8.0).rgb;\n"
			"float3 b = Texture2DSample(Tex, TexSampler, (c1 + UV) / 8.0).rgb;\n"
			"return lerp(a, b, f - i0) * float3(TintR, TintG, TintB) * Bright * Opacity;\n");
		FxArtInput(Glow, TEXT("UV"), UV);
		FxArtInput(Glow, TEXT("Tex"), Tex);
		FxArtInput(Glow, TEXT("Frame"), FxArtSlot(Material, FxArtData::DataFrame, 0.0f, -1400, 40));
		FxArtInput(Glow, TEXT("Opacity"), FxArtSlot(Material, FxArtData::DataOpacity, 1.0f, -1400, 140));
		FxArtInput(Glow, TEXT("TintR"), FxArtSlot(Material, FxArtData::DataTintR, 1.0f, -1400, 240));
		FxArtInput(Glow, TEXT("TintG"), FxArtSlot(Material, FxArtData::DataTintG, 1.0f, -1400, 340));
		FxArtInput(Glow, TEXT("TintB"), FxArtSlot(Material, FxArtData::DataTintB, 1.0f, -1400, 440));
		FxArtInput(Glow, TEXT("Bright"), FxArtSlot(Material, FxArtData::DataBright, 1.0f, -1400, 540));
		auto* Unexposed = FxArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, -450, -100);
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Glow);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);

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
				UE_LOG(LogFxArt, Error, TEXT("%s: %s"), *MatName, *Error);
				bErrors = true;
			}
		}
		return FxArtSave(Material) && !bErrors;
	}
}

UFxArtCommandlet::UFxArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UFxArtCommandlet::Main(const FString& Params)
{
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Failures = 0;
	int32 Made = 0;
	for (const TCHAR* Name : FxArtData::Names)
	{
		if (UTexture2D* Texture = FxArtTexture(Name, Failures))
		{
			const bool bOk = FxArtMaterial(Tools, Name, Texture);
			Failures += bOk ? 0 : 1;
			Made += bOk ? 1 : 0;
		}
	}
	UE_LOG(LogFxArt, Display, TEXT("Codex effects: %d of %d made, %d failures"), Made, FxArtData::Count, Failures);
	return Failures == 0 ? 0 : 1;
}
