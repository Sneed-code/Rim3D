#include "LairHideCommandlet.h"

#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "HarpyMaterials.h"
#include "IAssetTools.h"
#include "ImageUtils.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Misc/FeedbackContext.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogLairHide, Log, All);

namespace
{
	const TCHAR* const LairHideFolder = TEXT("/Game/Rim3D/Generated/Lair");

	bool LairHideSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.Error = GWarn;  // says why, if it can't
		const bool bSaved = UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogLairHide, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *Package->GetName());
		return bSaved;
	}

	UTexture2D* LairHideTexture(const FString& Folder, const TCHAR* Kind, bool bColour)
	{
		FImage Image;
		TArray64<uint8> Bytes;
		const FString File = Folder / FString::Printf(TEXT("Hide_%s.png"), Kind);
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogLairHide, Error, TEXT("No picture %s"), *File);
			return nullptr;
		}
		Image.GammaSpace = bColour ? EGammaSpace::sRGB : EGammaSpace::Linear;
		const FString Name = FString::Printf(TEXT("T_LairHide_%s"), Kind);
		UPackage* Package = CreatePackage(*(FString(LairHideFolder) / Name));
		Package->FullyLoad();  // on a second run its file is there: one not loaded whole can't be saved over
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		// Its settings before its pixels: the texture is built on another thread as soon as it has them.
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = bColour;
		// The normal goes through a custom node, which reads plain numbers: not a normal map to the engine.
		Texture->CompressionSettings = bColour ? TC_Default : TC_Masks;
		Texture->LODGroup = TEXTUREGROUP_World;
		Texture->Source.Init(Image);
		Texture->PostEditChange();
		return LairHideSave(Texture) ? Texture : nullptr;
	}

	struct FLairHidePictures
	{
		UTexture2D* Color = nullptr;
		UTexture2D* Normal = nullptr;
		UTexture2D* Data = nullptr;
	};

	// Where a point lies on the square from three sides, and how much each side counts. Pictures have their rows running down.
	const TCHAR* const LairHidePlaces = TEXT(
		"float3 W = pow(abs(normalize(N)), 5.0); W /= W.x + W.y + W.z;\n"
		"float3 Q = float3(At, Up) / 2.4;\n"
		"float2 X = float2(Q.y, -Q.z); float2 Y = float2(Q.x, -Q.z); float2 Z = float2(Q.x, -Q.y);\n");

	bool LairHideMaterial(IAssetTools& Tools, const FLairHidePictures& Pictures, bool bFilm)
	{
		using namespace HarpyMaterials;
		const TCHAR* Name = bFilm ? TEXT("M_LairFilm") : TEXT("M_LairHide");
		const FString Path = FString::Printf(TEXT("%s/%s.%s"), LairHideFolder, Name, Name);
		UMaterial* Material = LoadObject<UMaterial>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Material)
		{
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
		}
		else
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(Name, LairHideFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (!Material)
		{
			UE_LOG(LogLairHide, Error, TEXT("Could not create %s"), Name);
			return false;
		}
		Material->bTangentSpaceNormal = false;
		if (bFilm)
		{
			Material->BlendMode = BLEND_Masked;
			Material->TwoSided = true;
			Material->SetShadingModel(MSM_TwoSidedFoliage);
			Material->OpacityMaskClipValue = 0.5f;
		}
		const auto Picture = [Material](UTexture2D* Texture, int32 Y)
		{
			auto* Node = Make<UMaterialExpressionTextureObject>(Material, -1500, Y);
			Node->Texture = Texture;
			Node->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Texture);
			return Node;
		};
		auto* Flat = Make<UMaterialExpressionTextureCoordinate>(Material, -1500, 0);
		auto* Second = Make<UMaterialExpressionTextureCoordinate>(Material, -1500, 100);
		Second->CoordinateIndex = 1;
		auto* Up = Custom(Material, TEXT("LairHideUp"), TEXT("return UV.x;"), CMOT_Float1, -1250, 100, {{TEXT("UV"), Second}});
		auto* Facing = Make<UMaterialExpressionVertexNormalWS>(Material, -1500, 200);
		auto* Grown = Make<UMaterialExpressionVertexColor>(Material, -1500, 300);
		auto* Data = Custom(Material, TEXT("LairHideData"), FString(LairHidePlaces) + TEXT(
			"return Texture2DSample(Tex, TexSampler, X).rgb * W.x + Texture2DSample(Tex, TexSampler, Y).rgb * W.y + Texture2DSample(Tex, TexSampler, Z).rgb * W.z;"),
			CMOT_Float3, -950, 500, {{TEXT("Tex"), Picture(Pictures.Data, 500)}, {TEXT("At"), Flat}, {TEXT("Up"), Up}, {TEXT("N"), Facing}});
		// The same grain again, small: pores and threads for somebody close by.
		auto* Fine = Custom(Material, TEXT("LairHideFine"), FString(LairHidePlaces) + TEXT(
			"X *= 4.3; Y *= 4.3; Z *= 4.3;\n"
			"return Texture2DSample(Tex, TexSampler, X).g * W.x + Texture2DSample(Tex, TexSampler, Y).g * W.y + Texture2DSample(Tex, TexSampler, Z).g * W.z;"),
			CMOT_Float1, -950, 650, {{TEXT("Tex"), Picture(Pictures.Data, 650)}, {TEXT("At"), Flat}, {TEXT("Up"), Up}, {TEXT("N"), Facing}});
		// Where it runs out it is thin, torn and full of earth, so it has no edge.
		auto* End = Custom(Material, TEXT("LairHideEnd"), TEXT("return saturate(saturate(1.0 - Grown.r / 0.10) * 1.9 - Data.g * 0.9);"), CMOT_Float1, -800, 600,
			{{TEXT("Grown"), Grown}, {TEXT("Data"), Data}});
		// Slime lies in the hollows; the cords stand out of it.
		auto* Pool = Custom(Material, TEXT("LairHidePool"), TEXT("return saturate(Grown.b * (1.35 - Data.g)) * (1.0 - End);"), CMOT_Float1, -650, 500, {{TEXT("Grown"), Grown}, {TEXT("Data"), Data}, {TEXT("End"), End}});
		auto* Colour = Custom(Material, TEXT("LairHideColour"), FString(LairHidePlaces) + TEXT(
			"float3 c = Texture2DSample(Tex, TexSampler, X).rgb * W.x + Texture2DSample(Tex, TexSampler, Y).rgb * W.y + Texture2DSample(Tex, TexSampler, Z).rgb * W.z;\n"
			"c *= lerp(1.0, lerp(0.53, 1.42, Fine), 0.75);\n"
			"c = lerp(c, c * float3(2.0, 1.55, 1.35), Grown.g * 0.45);\n"
			"c = lerp(c, float3(0.115, 0.128, 0.040), Pool * 0.62);\n"
			"return lerp(c, lerp(float3(0.040, 0.024, 0.014), float3(0.130, 0.082, 0.050), Data.g), End);"),
			CMOT_Float3, -650, 0, {{TEXT("Tex"), Picture(Pictures.Color, 0)}, {TEXT("At"), Flat}, {TEXT("Up"), Up}, {TEXT("N"), Facing}, {TEXT("Grown"), Grown}, {TEXT("Pool"), Pool}, {TEXT("Fine"), Fine}, {TEXT("Data"), Data}, {TEXT("End"), End}});
		auto* Relief = Custom(Material, TEXT("LairHideRelief"), FString(LairHidePlaces) + TEXT(
			"float2 a = Texture2DSample(Tex, TexSampler, X).rg * 2.0 - 1.0; float2 b = Texture2DSample(Tex, TexSampler, Y).rg * 2.0 - 1.0; float2 c = Texture2DSample(Tex, TexSampler, Z).rg * 2.0 - 1.0;\n"
			"float3 bend = float3(0.0, a.x, a.y) * W.x + float3(b.x, 0.0, b.y) * W.y + float3(c.x, c.y, 0.0) * W.z;\n"
			"X *= 4.3; Y *= 4.3; Z *= 4.3;\n"
			"a = Texture2DSample(Tex, TexSampler, X).rg * 2.0 - 1.0; b = Texture2DSample(Tex, TexSampler, Y).rg * 2.0 - 1.0; c = Texture2DSample(Tex, TexSampler, Z).rg * 2.0 - 1.0;\n"
			"bend += 0.55 * (float3(0.0, a.x, a.y) * W.x + float3(b.x, 0.0, b.y) * W.y + float3(c.x, c.y, 0.0) * W.z);\n"
			"return normalize(normalize(N) + bend * lerp(1.25, 0.40, Pool));"),
			CMOT_Float3, -650, 250, {{TEXT("Tex"), Picture(Pictures.Normal, 250)}, {TEXT("At"), Flat}, {TEXT("Up"), Up}, {TEXT("N"), Facing}, {TEXT("Pool"), Pool}});
		auto* Rough = Custom(Material, TEXT("LairHideRough"), TEXT("return saturate(lerp(Data.r, 0.07, Pool) + End * 0.40);"), CMOT_Float1, -350, 500, {{TEXT("Data"), Data}, {TEXT("Pool"), Pool}, {TEXT("End"), End}});
		auto* Shine = Make<UMaterialExpressionConstant>(Material, -350, 650);
		Shine->R = 0.65f;
		Connect(Colour, MP_BaseColor);
		Connect(Relief, MP_Normal);
		Connect(Rough, MP_Roughness);
		Connect(Shine, MP_Specular);
		if (bFilm)
		{
			Connect(Custom(Material, TEXT("LairHideThrough"), TEXT("return saturate(Colour * float3(5.0, 2.6, 1.7)) * 0.8;"), CMOT_Float3, -350, 750, {{TEXT("Colour"), Colour}}), MP_SubsurfaceColor);
			Connect(Custom(Material, TEXT("LairHideHoles"), FString(LairHidePlaces) + TEXT(
				"X *= 1.667; Y *= 1.667; Z *= 1.667;\n"
				"float h = Texture2DSample(Tex, TexSampler, X).g * W.x + Texture2DSample(Tex, TexSampler, Y).g * W.y + Texture2DSample(Tex, TexSampler, Z).g * W.z;\n"
				"return saturate((h + 0.5 * Grown.g - 0.30) * 12.0 + 0.5);"),
				CMOT_Float1, -350, 900, {{TEXT("Tex"), Picture(Pictures.Data, 900)}, {TEXT("At"), Flat}, {TEXT("Up"), Up}, {TEXT("N"), Facing}, {TEXT("Grown"), Grown}}), MP_OpacityMask);
		}
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return LairHideSave(Material);
	}
}

ULairHideCommandlet::ULairHideCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 ULairHideCommandlet::Main(const FString& Params)
{
	FString Folder = TEXT("assets/raw/lairhide");
	FParse::Value(*Params, TEXT("In="), Folder);
	if (FPaths::IsRelative(Folder))
	{
		Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("..") / Folder);
	}
	FLairHidePictures Pictures;
	Pictures.Color = LairHideTexture(Folder, TEXT("Color"), true);
	Pictures.Normal = LairHideTexture(Folder, TEXT("Normal"), false);
	Pictures.Data = LairHideTexture(Folder, TEXT("Data"), false);
	if (!Pictures.Color || !Pictures.Normal || !Pictures.Data)
	{
		return 1;
	}
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	const bool bHide = LairHideMaterial(Tools, Pictures, false);
	const bool bFilm = LairHideMaterial(Tools, Pictures, true);
	return bHide && bFilm ? 0 : 1;
}
