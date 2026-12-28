#include "WildFireArtCommandlet.h"

#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTransformPosition.h"
#include "Materials/MaterialExpressionTwoSidedSign.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "RHIGlobals.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "WildFireArtPaths.h"

DEFINE_LOG_CATEGORY_STATIC(LogWildFireArt, Log, All);

namespace
{
	const TCHAR* const WildFireArtShader = TEXT("/Plugin/WildFire/Private/WildFireLook.ush");

	// The far sides of the box are drawn, whatever stands before them: so the fire is there from inside as well, once for every pixel. Where the
	// ray comes in and what it ends on is worked out in the fire's own metres.
	const TCHAR* const WildFireArtFireCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = Low + (Eye / 100.0 + 0.5) * (High - Low);\n"
		"float3 way = Low + (Out / 100.0 + 0.5) * (High - Low) - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return WildFire(NearCells, NearCellsSampler, StockCells, StockCellsSampler, SmokeCells, SmokeCellsSampler, MapCells, MapCellsSampler, ReachCells, ReachCellsSampler,\n"
		"  GroundCells, GroundCellsSampler, eye, way / far1, stop, Low, High, NearLow.xy, NearOn, SmokeLow.xy, MapLow.xy, Moment, Windy, Clock, Steps, Bright, Clear, SunLight, SkyLight, Smoke, SunLow);\n");

	const TCHAR* const WildFireArtFlameCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 size = float3(2.0 * Wide + abs(Lean.x), 2.0 * Wide + abs(Lean.y), Tall); float3 mid = float3(Lean.x * 0.5, Lean.y * 0.5, 0.0);\n"
		"float3 eye = float3(Eye.x, Eye.y, Eye.z + 50.0) / 100.0 * size + mid;\n"
		"float3 way = float3(Out.x, Out.y, Out.z + 50.0) / 100.0 * size + mid - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return WildFlame(StockCells, StockCellsSampler, eye, way / far1, stop, Wide, Tall, Stretch, Kind, Back, Moment, Clock, Bright, Lean.xy, There, Loose);\n");

	const TCHAR* const WildFireArtEmberCode = TEXT("return float4(WfGlow(0.25 + 1.35 * saturate(Heat)) * saturate(Heat * 3.0) * Bright, 1.0);\n");

	template <typename T>
	T* WildFireArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	void WildFireArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(0, From);
	}

	void WildFireArtScalar(UMaterial* Material, UMaterialExpressionCustom* Custom, const TCHAR* Name, float Value)
	{
		auto* Node = WildFireArtNode<UMaterialExpressionScalarParameter>(Material, -900, 80 * Custom->Inputs.Num());
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		WildFireArtInput(Custom, Name, Node);
	}

	void WildFireArtVector(UMaterial* Material, UMaterialExpressionCustom* Custom, const TCHAR* Name, const FLinearColor& Value)
	{
		auto* Node = WildFireArtNode<UMaterialExpressionVectorParameter>(Material, -1200, 80 * Custom->Inputs.Num());
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		WildFireArtInput(Custom, Name, Node);
	}

	void WildFireArtTexture(UMaterial* Material, UMaterialExpressionCustom* Custom, const TCHAR* Name, UTexture* Stand)
	{
		auto* Cells = WildFireArtNode<UMaterialExpressionTextureObjectParameter>(Material, -1500, 100 * Custom->Inputs.Num());
		Cells->ParameterName = Name;
		Cells->Texture = Stand;
		Cells->SamplerType = SAMPLERTYPE_LinearColor;
		WildFireArtInput(Custom, Name, Cells);
	}

	/** What a march through a box needs to know of its ray: where the eye is and where it leaves the box, both the box's own. */
	void WildFireArtRay(UMaterial* Material, UMaterialExpressionCustom* Custom)
	{
		Material->TwoSided = true;
		Material->bDisableDepthTest = true;  // the march ends each ray on what stands in the fire itself
		const auto InBox = [Material, Custom](const TCHAR* InputName, UMaterialExpression* World, int32 Y)
		{
			auto* Local = WildFireArtNode<UMaterialExpressionTransformPosition>(Material, -900, Y);
			Local->TransformSourceType = TRANSFORMPOSSOURCE_World;
			Local->TransformType = TRANSFORMPOSSOURCE_Local;
			Local->Input.Connect(0, World);
			WildFireArtInput(Custom, InputName, Local);
		};
		InBox(TEXT("Eye"), WildFireArtNode<UMaterialExpressionCameraPositionWS>(Material, -1200, -700), -700);
		InBox(TEXT("Out"), WildFireArtNode<UMaterialExpressionWorldPosition>(Material, -1200, -600), -600);
		WildFireArtInput(Custom, TEXT("Side"), WildFireArtNode<UMaterialExpressionTwoSidedSign>(Material, -900, -500));
		WildFireArtInput(Custom, TEXT("Depth"), WildFireArtNode<UMaterialExpressionPixelDepth>(Material, -900, -400));
		WildFireArtInput(Custom, TEXT("Behind"), WildFireArtNode<UMaterialExpressionSceneDepth>(Material, -900, -300));
	}

	UMaterial* WildFireArtNew(const TCHAR* Name, EBlendMode Blend)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, WildFireArtPaths::Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (Material)
		{
			Material->MaterialDomain = MD_Surface;
			Material->BlendMode = Blend;
			Material->SetShadingModel(MSM_Unlit);
		}
		return Material;
	}

	UMaterialExpressionCustom* WildFireArtCustom(UMaterial* Material, const TCHAR* Name, const TCHAR* Code)
	{
		auto* Custom = WildFireArtNode<UMaterialExpressionCustom>(Material, -400, 0);
		Custom->Description = Name;
		Custom->OutputType = CMOT_Float4;
		Custom->IncludeFilePaths.Add(WildFireArtShader);
		Custom->Code = Code;
		Custom->Inputs.Reset();
		return Custom;
	}

	/** Its colour through the inverse of the camera's exposure (or it can't be seen at noon), its fourth number as what it hides. */
	void WildFireArtOut(UMaterial* Material, UMaterialExpressionCustom* Custom, bool bOpacity)
	{
		const auto Mask = [Material, Custom](bool bColor, int32 Y)
		{
			auto* Node = WildFireArtNode<UMaterialExpressionComponentMask>(Material, -200, Y);
			Node->Input.Connect(0, Custom);
			Node->R = Node->G = Node->B = bColor ? 1 : 0;
			Node->A = bColor ? 0 : 1;
			return Node;
		};
		auto* Unexposed = WildFireArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, 0, 0);
		Unexposed->LightValueInput.Connect(0, Mask(true, 0));
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
		if (bOpacity)
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(Mask(false, 200), TEXT(""), MP_Opacity);
		}
	}

	bool WildFireArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogWildFireArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *Asset->GetName());
		return bSaved;
	}

	/** Compiled, checked for shader errors and saved. */
	bool WildFireArtFinish(UMaterial* Material)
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
				UE_LOG(LogWildFireArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		return WildFireArtSave(Material) && !bErrors;
	}

	/** Nothing at all, in a texture: it holds a place in the materials till the game sets its own. */
	UTexture* WildFireArtEmptyVolume()
	{
		const TCHAR* const Name = TEXT("T_WildFireNoCells");
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/%s"), WildFireArtPaths::Folder, Name));
		UVolumeTexture* Texture = NewObject<UVolumeTexture>(Package, Name, RF_Public | RF_Standalone);
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_VectorDisplacementmap;  // plain bytes
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->NeverStream = true;
		Texture->AddressMode = TA_Clamp;
		const bool bFilled = Texture->UpdateSourceFromFunction([](int32, int32, int32, void* Out)
		{
			uint8* To = static_cast<uint8*>(Out);
			To[0] = To[1] = To[2] = To[3] = 0;
		}, 4, 4, 4, TSF_BGRA8);
		return bFilled && WildFireArtSave(Texture) ? Texture : nullptr;
	}

	UTexture* WildFireArtEmptyFlat()
	{
		const TCHAR* const Name = TEXT("T_WildFireNoMap");
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/%s"), WildFireArtPaths::Folder, Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, Name, RF_Public | RF_Standalone);
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_VectorDisplacementmap;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->NeverStream = true;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		const TArray<uint8> None = [] { TArray<uint8> Bytes; Bytes.SetNumZeroed(4 * 4 * 4); return Bytes; }();
		Texture->Source.Init(4, 4, 1, 1, TSF_BGRA8, None.GetData());
		Texture->PostEditChange();
		return WildFireArtSave(Texture) ? Texture : nullptr;
	}

	bool WildFireArtFire(UTexture* Volume, UTexture* Flat)
	{
		UMaterial* Material = WildFireArtNew(TEXT("M_WildFire"), BLEND_AlphaComposite);
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = WildFireArtCustom(Material, TEXT("WildFire"), WildFireArtFireCode);
		WildFireArtRay(Material, Custom);
		for (const TCHAR* Name : {TEXT("NearCells"), TEXT("StockCells"), TEXT("SmokeCells")})
		{
			WildFireArtTexture(Material, Custom, Name, Volume);
		}
		for (const TCHAR* Name : {TEXT("MapCells"), TEXT("ReachCells"), TEXT("GroundCells")})
		{
			WildFireArtTexture(Material, Custom, Name, Flat);
		}
		WildFireArtVector(Material, Custom, TEXT("Low"), FLinearColor(-5.0f, -5.0f, -1.0f));
		WildFireArtVector(Material, Custom, TEXT("High"), FLinearColor(5.0f, 5.0f, 9.0f));
		WildFireArtVector(Material, Custom, TEXT("NearLow"), FLinearColor(0.0f, 0.0f, 0.0f));
		WildFireArtVector(Material, Custom, TEXT("SmokeLow"), FLinearColor(0.0f, 0.0f, 0.0f));
		WildFireArtVector(Material, Custom, TEXT("MapLow"), FLinearColor(-256.0f, -256.0f, 0.0f));
		WildFireArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(0.0f, 0.0f, 0.0f));
		WildFireArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.03f, 0.034f, 0.042f));
		WildFireArtVector(Material, Custom, TEXT("Smoke"), FLinearColor(0.16f, 0.15f, 0.145f));
		WildFireArtScalar(Material, Custom, TEXT("NearOn"), 0.0f);
		WildFireArtScalar(Material, Custom, TEXT("Moment"), 0.0f);
		WildFireArtScalar(Material, Custom, TEXT("Windy"), 0.0f);
		WildFireArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		WildFireArtScalar(Material, Custom, TEXT("Steps"), 160.0f);
		WildFireArtScalar(Material, Custom, TEXT("Bright"), 2.2f);
		WildFireArtScalar(Material, Custom, TEXT("Clear"), 1.0f);
		WildFireArtScalar(Material, Custom, TEXT("SunLow"), 0.0f);
		WildFireArtOut(Material, Custom, true);
		return WildFireArtFinish(Material);
	}

	bool WildFireArtFlame(UTexture* Volume)
	{
		UMaterial* Material = WildFireArtNew(TEXT("M_WildFlame"), BLEND_AlphaComposite);
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = WildFireArtCustom(Material, TEXT("WildFlame"), WildFireArtFlameCode);
		WildFireArtRay(Material, Custom);
		WildFireArtTexture(Material, Custom, TEXT("StockCells"), Volume);
		WildFireArtScalar(Material, Custom, TEXT("Wide"), 0.25f);
		WildFireArtScalar(Material, Custom, TEXT("Tall"), 1.0f);
		WildFireArtScalar(Material, Custom, TEXT("Stretch"), 1.0f);
		WildFireArtScalar(Material, Custom, TEXT("Kind"), 0.0f);
		WildFireArtScalar(Material, Custom, TEXT("Back"), 0.0f);
		WildFireArtScalar(Material, Custom, TEXT("Moment"), 0.0f);
		WildFireArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		WildFireArtScalar(Material, Custom, TEXT("Bright"), 2.2f);
		WildFireArtVector(Material, Custom, TEXT("Lean"), FLinearColor(0.0f, 0.0f, 0.0f));
		WildFireArtScalar(Material, Custom, TEXT("There"), 1.0f);
		WildFireArtScalar(Material, Custom, TEXT("Loose"), 0.0f);
		WildFireArtOut(Material, Custom, true);
		return WildFireArtFinish(Material);
	}

	bool WildFireArtEmber()
	{
		UMaterial* Material = WildFireArtNew(TEXT("M_WildFireEmber"), BLEND_Additive);
		if (!Material)
		{
			return false;
		}
		Material->bUsedWithInstancedStaticMeshes = true;
		UMaterialExpressionCustom* Custom = WildFireArtCustom(Material, TEXT("WildFireEmber"), WildFireArtEmberCode);
		auto* Heat = WildFireArtNode<UMaterialExpressionPerInstanceCustomData>(Material, -900, 0);
		Heat->DataIndex = 0;
		Heat->ConstDefaultValue = 0.5f;
		WildFireArtInput(Custom, TEXT("Heat"), Heat);
		WildFireArtScalar(Material, Custom, TEXT("Bright"), 1.6f);
		WildFireArtOut(Material, Custom, false);
		return WildFireArtFinish(Material);
	}
}

UWildFireArtCommandlet::UWildFireArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UWildFireArtCommandlet::Main(const FString& Params)
{
	for (const TCHAR* Name : {TEXT("T_WildFireNoCells"), TEXT("T_WildFireNoMap"), TEXT("M_WildFire"), TEXT("M_WildFlame"), TEXT("M_WildFireEmber")})
	{
		IFileManager::Get().Delete(*FPackageName::LongPackageNameToFilename(FString::Printf(TEXT("%s/%s"), WildFireArtPaths::Folder, Name), FPackageName::GetAssetPackageExtension()), false, true, true);
	}
	UTexture* Volume = WildFireArtEmptyVolume();
	UTexture* Flat = WildFireArtEmptyFlat();
	if (!Volume || !Flat)
	{
		UE_LOG(LogWildFireArt, Error, TEXT("The empty textures could not be made"));
		return 1;
	}
	int32 Failures = 0;
	Failures += WildFireArtFire(Volume, Flat) ? 0 : 1;
	Failures += WildFireArtFlame(Volume) ? 0 : 1;
	Failures += WildFireArtEmber() ? 0 : 1;
	UE_LOG(LogWildFireArt, Display, TEXT("Wild fire art done, %d failures"), Failures);
	return Failures == 0 ? 0 : 1;
}
