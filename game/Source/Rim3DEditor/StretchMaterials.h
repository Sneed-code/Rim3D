#pragma once

#include "CoreMinimal.h"
#include "Engine/Texture2D.h"
#include "HarpyMaterials.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "SceneTypes.h"
#include "StretchShared.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "ColonySim/StretchTable.h"

/**
 * The stretching skin (docs/design/skin-stretch.md) in a material: the points move by ColonySim/SkinStretch.hlsl and the light follows.
 * On skins and on everything worn over them, so clothes go along by the same sum. With nothing under the skin (custom primitive data
 * StretchShared::RowDataIndex is 0) it is one comparison a point. Used by the MakeHumanArt and SuitArt commandlets.
 */
namespace StretchMaterials
{
	/** The picture USkinStretchSubsystem writes its rows in: float texels, no filtering, no mips, never streamed. */
	inline UTexture2D* Table()
	{
		if (UTexture2D* Known = LoadObject<UTexture2D>(nullptr, StretchShared::TablePath, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			if (Known->Source.GetSizeX() == colony::stretch::kTexels && Known->Source.GetSizeY() == colony::stretch::kRows)
			{
				return Known;
			}
		}
		const FString PackageName = FString(StretchShared::Folder) / StretchShared::TableName;
		UPackage* Package = CreatePackage(*PackageName);
		UTexture2D* Texture = FindObject<UTexture2D>(Package, StretchShared::TableName);
		if (!Texture)
		{
			Texture = NewObject<UTexture2D>(Package, StretchShared::TableName, RF_Public | RF_Standalone);
		}
		Texture->PreEditChange(nullptr);
		TArray<FLinearColor> Zeros;
		Zeros.SetNumZeroed(colony::stretch::kTexels * colony::stretch::kRows);
		Texture->Source.Init(colony::stretch::kTexels, colony::stretch::kRows, 1, 1, TSF_RGBA32F, reinterpret_cast<const uint8*>(Zeros.GetData()));
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_HDR_F32;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->Filter = TF_Nearest;
		Texture->NeverStream = true;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->LODGroup = TEXTUREGROUP_Pixels2D;
		Texture->PostEditChange();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		const FString File = FPackageName::LongPackageNameToFilename(PackageName, FPackageName::GetAssetPackageExtension());
		if (!UPackage::SavePackage(Package, Texture, *File, Args))
		{
			UE_LOG(LogTemp, Error, TEXT("FAILED to save %s"), *File);
		}
		return Texture;
	}

	/** The rule on a skin's or a garment's points. True if the material changed. */
	inline bool Add(UMaterial* Material)
	{
		using namespace HarpyMaterials;
		if (!Material)
		{
			return false;
		}
		FString Shader;
		FFileHelper::LoadFileToString(Shader, *FPaths::Combine(FPaths::ProjectPluginsDir(), TEXT("ColonySim/Source/ColonySim/Public/ColonySim/SkinStretch.hlsl")));
		const FString Code = UTF8_TO_TCHAR(colony::stretch::pointCode(std::string(TCHAR_TO_UTF8(*Shader))).c_str());
		if (Code.IsEmpty())
		{
			UE_LOG(LogTemp, Error, TEXT("SkinStretch.hlsl cannot be read"));
			return false;
		}
		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			auto* Known = Cast<UMaterialExpressionCustom>(Expression);
			if (Known && Known->Description == TEXT("SkinStretch"))
			{
				const bool bOld = Known->Code != Code;
				Known->Code = Code;
				return bOld;
			}
		}
		auto* Tab = Make<UMaterialExpressionTextureObjectParameter>(Material, -1800, 7800);
		Tab->ParameterName = TEXT("StretchTable");
		Tab->Texture = Table();
		Tab->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Tab->Texture);
		auto* World = Make<UMaterialExpressionWorldPosition>(Material, -1800, 7900);
		World->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		UMaterialExpressionCustom* Points = Custom(Material, TEXT("SkinStretch"), Code, CMOT_Float3, -1400, 7800,
			{{TEXT("Row"), Number(Material, TEXT("StretchRow"), StretchShared::RowDataIndex, -1800, 7700)}, {TEXT("Rest"), Make<UMaterialExpressionPreSkinnedPosition>(Material, -1800, 8000)},
				{TEXT("P"), World}, {TEXT("N"), Make<UMaterialExpressionVertexNormalWS>(Material, -1800, 8100)}, {TEXT("Tab"), Tab}});
		FCustomOutput& Turn = Points->AdditionalOutputs.AddDefaulted_GetRef();
		Turn.OutputName = TEXT("Turn");
		Turn.OutputType = CMOT_Float3;
		Points->RebuildOutputs();
		const FPin Moves = Into(Material, MP_WorldPositionOffset, TEXT("Base"));
		if (Moves.From)
		{
			auto* Both = Make<UMaterialExpressionAdd>(Material, -900, 7800);
			Both->A.Connect(Moves.Output, Moves.From);
			Both->B.Connect(0, Points);
			Connect(Both, MP_WorldPositionOffset);
		}
		else
		{
			Connect(Points, MP_WorldPositionOffset);
		}
		// Moving the points leaves the light as it was: the turn of the normal goes on to the pixels.
		const FPin Normal = Into(Material, MP_Normal, TEXT("Base"));
		if (Normal.From && Material->bTangentSpaceNormal)
		{
			auto* ToPixel = Make<UMaterialExpressionVertexInterpolator>(Material, -900, 8000);
			ToPixel->Input.Connect(1, Points);
			auto* ToTangent = Make<UMaterialExpressionTransform>(Material, -700, 8000);
			ToTangent->TransformSourceType = TRANSFORMSOURCE_World;
			ToTangent->TransformType = TRANSFORM_Tangent;
			ToTangent->Input.Connect(0, ToPixel);
			Connect(Custom(Material, TEXT("SkinStretchNormal"), TEXT("return normalize(float3(Base.xy + T.xy, Base.z));"), CMOT_Float3, -500, 8000, {Normal, {TEXT("T"), ToTangent}}), MP_Normal);
		}
		return true;
	}
}
