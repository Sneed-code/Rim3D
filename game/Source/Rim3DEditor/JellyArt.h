#pragma once

#include "AssetToolsModule.h"
#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture.h"
#include "Factories/MaterialFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"
#include "UObject/UnrealType.h"

/**
 * Slime (docs/design/dungeon-monsters.md): the skin of a creature one can see into, with whatever hangs inside it drawn behind. An
 * import's `jelly` in assets/animal_art.json asks for it: `take`, how much of the light a metre of it keeps, `cloud`, how much of what is
 * behind even its thinnest edge hides, and `bend`, its index of refraction. Its sheets are the ones the import brought.
 */
namespace JellyArt
{
	template <typename T>
	T* Node(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	/** The see-through material of `Mesh`'s first slot, made from what the import put there; null if it can't be. */
	inline UMaterial* Make(const USkeletalMesh& Mesh, const FString& Folder, const FJsonObject& Jelly)
	{
		const UMaterialInterface* Was = Mesh.GetMaterials().Num() > 0 ? Mesh.GetMaterials()[0].MaterialInterface.Get() : nullptr;
		if (!Was)
		{
			return nullptr;
		}
		UTexture* Colour = nullptr;
		UTexture* Bumps = nullptr;
		UTexture* Rough = nullptr;
		TArray<FMaterialParameterInfo> Infos;
		TArray<FGuid> Ids;
		Was->GetAllTextureParameterInfo(Infos, Ids);
		for (const FMaterialParameterInfo& One : Infos)
		{
			UTexture* Sheet = nullptr;
			const FString Name = One.Name.ToString();
			if (!Was->GetTextureParameterValue(One, Sheet) || !Sheet)
			{
				continue;
			}
			if (Name.Contains(TEXT("BaseColor")))
			{
				Colour = Sheet;
			}
			else if (Name.Contains(TEXT("Normal")) && !Name.Contains(TEXT("Coat")))
			{
				Bumps = Sheet;
			}
			else if (Name.Contains(TEXT("Roughness")) && !Name.Contains(TEXT("Coat")))
			{
				Rough = Sheet;
			}
		}
		if (!Colour || !Bumps || !Rough)
		{
			return nullptr;
		}
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		const FString Name = TEXT("M_") + Mesh.GetName() + TEXT("_Jelly");
		UMaterial* Material = LoadObject<UMaterial>(nullptr, *(Folder / Name + TEXT(".") + Name), nullptr, LOAD_Quiet | LOAD_NoWarn);
		if (Material)
		{
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
		}
		else
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(Name, Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (!Material)
		{
			return nullptr;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		Material->bUsedWithSkeletalMesh = true;
		Material->bUsedWithMorphTargets = true;
		// Set by name: a new material's own choice may be none at all, which bends nothing.
		if (const FByteProperty* Method = FindFProperty<FByteProperty>(UMaterial::StaticClass(), TEXT("RefractionMethod")))
		{
			const int64 Index = Method->Enum ? Method->Enum->GetValueByNameString(TEXT("RM_IndexOfRefraction")) : INDEX_NONE;
			Method->SetPropertyValue_InContainer(Material, Index != INDEX_NONE ? static_cast<uint8>(Index) : uint8(1));
		}
		const auto Sample = [Material](UTexture* Sheet, int32 Y)
		{
			auto* Reads = Node<UMaterialExpressionTextureSample>(Material, -900, Y);
			Reads->Texture = Sheet;
			Reads->AutoSetSampleType();
			return Reads;
		};
		const auto Number = [Material, &Jelly](const TCHAR* Key, double Usual, int32 Y)
		{
			double Value = Usual;
			Jelly.TryGetNumberField(Key, Value);
			auto* Holds = Node<UMaterialExpressionConstant>(Material, -900, Y);
			Holds->R = static_cast<float>(Value);
			return Holds;
		};
		UMaterialExpressionTextureSample* Paint = Sample(Colour, -400);
		// One slime is greener than the next: `vary.tint` turns this, as it does on every other skin (AnimalActorVary.cpp).
		auto* Tint = Node<UMaterialExpressionVectorParameter>(Material, -900, -650);
		Tint->ParameterName = TEXT("BaseColorFactor");
		Tint->DefaultValue = FLinearColor::White;
		auto* Tinted = Node<UMaterialExpressionMultiply>(Material, -550, -450);
		Tinted->A.Connect(0, Paint);
		Tinted->B.Connect(0, Tint);
		UMaterialEditingLibrary::ConnectMaterialProperty(Tinted, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Sample(Bumps, -100), TEXT("RGB"), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(Sample(Rough, 200), TEXT("G"), MP_Roughness);
		const auto Works = [Material](const TCHAR* Title, const TCHAR* Code, int32 Y)
		{
			auto* Custom = Node<UMaterialExpressionCustom>(Material, -400, Y);
			Custom->Description = Title;
			Custom->OutputType = CMOT_Float1;
			Custom->Code = Code;
			Custom->Inputs.Reset();
			return Custom;
		};
		const auto Feed = [](UMaterialExpressionCustom* Custom, const TCHAR* Input, UMaterialExpression* From)
		{
			FCustomInput& In = Custom->Inputs.AddDefaulted_GetRef();
			In.InputName = Input;
			In.Input.Connect(0, From);
		};
		// It is as thick as what stands behind its skin is far, and hides that as deep water does; at its rim one looks along it.
		UMaterialExpressionCustom* Hides = Works(TEXT("JellyHides"), TEXT(
			"float deep = clamp((Behind - Here) / 100.0, 0.0, 2.5);\n"
			"float rim = pow(1.0 - saturate(abs(dot(normalize(Eye), normalize(Out)))), 3.0);\n"
			"return saturate(1.0 - (1.0 - Cloud) * exp(-Take * deep) * (1.0 - 0.55 * rim));\n"), 400);
		auto* Eye = Node<UMaterialExpressionCameraVectorWS>(Material, -900, 700);
		auto* Out = Node<UMaterialExpressionVertexNormalWS>(Material, -900, 800);
		Feed(Hides, TEXT("Behind"), Node<UMaterialExpressionSceneDepth>(Material, -900, 500));
		Feed(Hides, TEXT("Here"), Node<UMaterialExpressionPixelDepth>(Material, -900, 600));
		Feed(Hides, TEXT("Eye"), Eye);
		Feed(Hides, TEXT("Out"), Out);
		Feed(Hides, TEXT("Take"), Number(TEXT("take"), 0.7, 900));
		Feed(Hides, TEXT("Cloud"), Number(TEXT("cloud"), 0.12, 1000));
		UMaterialEditingLibrary::ConnectMaterialProperty(Hides, TEXT(""), MP_Opacity);
		UMaterialEditingLibrary::ConnectMaterialProperty(Number(TEXT("bend"), 1.06, 1100), TEXT(""), MP_Refraction);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}
}
