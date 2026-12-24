#include "SpellArtCommandlet.h"

#include "AssetToolsModule.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Misc/PackageName.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "SpellFxData.h"
#include "SpellFxShader.h"

DEFINE_LOG_CATEGORY_STATIC(LogSpellArt, Log, All);

namespace
{
	// On the near side of the sphere, in the fire's own radii: the normal says where, so no world place is needed. What stands
	// in the fire ends the march there.
	const TCHAR* const SpellArtFireCode = TEXT(
		"float3 look = -normalize(Eye);\n"
		"float straight = max(dot(look, View.ViewForward), 0.05);\n"
		"float stop = max(0.0, Behind - Depth) / straight / max(Radius, 1.0);\n"
		"return Fx.Fire(normalize(Out) * 2.4, look, stop, Clock, Power, Drift, Seed) * Fade;\n");

	const TCHAR* const SpellArtBoltCode = TEXT("return Fx.Bolt(Place, Share.x, lerp(Branch, Lit, Share.y), Cool * Share.y, Clock);\n");

	template <typename T>
	T* SpellArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	void SpellArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(0, From);
	}

	void SpellArtScalar(UMaterial* Material, UMaterialExpressionCustom* Custom, const TCHAR* Name, float Value)
	{
		auto* Node = SpellArtNode<UMaterialExpressionScalarParameter>(Material, -900, 80 * Custom->Inputs.Num());
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		SpellArtInput(Custom, Name, Node);
	}

	UMaterial* SpellArtNew(const TCHAR* Name, EBlendMode Blend)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, SpellFxData::Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (Material)
		{
			Material->MaterialDomain = MD_Surface;
			Material->BlendMode = Blend;
			Material->SetShadingModel(MSM_Unlit);
		}
		return Material;
	}

	UMaterialExpressionCustom* SpellArtCustom(UMaterial* Material, const TCHAR* Name, const TCHAR* Body)
	{
		auto* Custom = SpellArtNode<UMaterialExpressionCustom>(Material, -400, 0);
		Custom->Description = Name;
		Custom->OutputType = CMOT_Float4;
		Custom->Code = FString(TEXT("struct FSpellFx\n{\n")) + SpellFxFunctions + TEXT("};\nFSpellFx Fx;\n") + Body;
		Custom->Inputs.Reset();
		return Custom;
	}

	/** Its colour through the inverse of the camera's exposure (or it can't be seen at noon), its fourth number as what it hides. */
	void SpellArtOut(UMaterial* Material, UMaterialExpressionCustom* Custom, bool bOpacity)
	{
		const auto Mask = [Material, Custom](bool bColor, int32 Y)
		{
			auto* Node = SpellArtNode<UMaterialExpressionComponentMask>(Material, -200, Y);
			Node->Input.Connect(0, Custom);
			Node->R = Node->G = Node->B = bColor ? 1 : 0;
			Node->A = bColor ? 0 : 1;
			return Node;
		};
		auto* Unexposed = SpellArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, 0, 0);
		UMaterialExpression* Glow = Mask(true, 0);
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Glow);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
		if (bOpacity)
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(Mask(false, 200), TEXT(""), MP_Opacity);
		}
	}

	/** Compiled, checked for shader errors and saved. */
	bool SpellArtFinish(UMaterial* Material)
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
				UE_LOG(LogSpellArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		UPackage* Package = Material->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Material, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogSpellArt, Display, TEXT("%s %s%s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *Material->GetName(), bErrors ? TEXT(" (with errors)") : TEXT(""));
		return bSaved && !bErrors;
	}

	bool SpellArtFire()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_SpellFire"), BLEND_AlphaComposite);
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtCustom(Material, TEXT("SpellFire"), SpellArtFireCode);
		SpellArtInput(Custom, TEXT("Eye"), SpellArtNode<UMaterialExpressionCameraVectorWS>(Material, -900, -400));
		SpellArtInput(Custom, TEXT("Out"), SpellArtNode<UMaterialExpressionVertexNormalWS>(Material, -900, -320));
		SpellArtInput(Custom, TEXT("Depth"), SpellArtNode<UMaterialExpressionPixelDepth>(Material, -900, -240));
		SpellArtInput(Custom, TEXT("Behind"), SpellArtNode<UMaterialExpressionSceneDepth>(Material, -900, -160));
		auto* Drift = SpellArtNode<UMaterialExpressionVectorParameter>(Material, -900, -80);
		Drift->ParameterName = TEXT("Drift");
		Drift->DefaultValue = FLinearColor(0.0f, 0.0f, 1.0f, 0.0f);
		SpellArtInput(Custom, TEXT("Drift"), Drift);
		SpellArtScalar(Material, Custom, TEXT("Radius"), 20.0f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Power"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Fade"), 1.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	bool SpellArtBolt()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_SpellBolt"), BLEND_Additive);
		if (!Material)
		{
			return false;
		}
		Material->TwoSided = true;
		UMaterialExpressionCustom* Custom = SpellArtCustom(Material, TEXT("SpellBolt"), SpellArtBoltCode);
		auto* Place = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -400);
		auto* Share = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -320);
		Share->CoordinateIndex = 1;
		SpellArtInput(Custom, TEXT("Place"), Place);
		SpellArtInput(Custom, TEXT("Share"), Share);
		SpellArtScalar(Material, Custom, TEXT("Lit"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Branch"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Cool"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtOut(Material, Custom, false);
		return SpellArtFinish(Material);
	}
}

USpellArtCommandlet::USpellArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USpellArtCommandlet::Main(const FString& Params)
{
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::Folder), false, true);
	int32 Failures = 0;
	Failures += SpellArtFire() ? 0 : 1;
	Failures += SpellArtBolt() ? 0 : 1;
	UE_LOG(LogSpellArt, Display, TEXT("Spell art done, %d failures"), Failures);
	return Failures == 0 ? 0 : 1;
}
