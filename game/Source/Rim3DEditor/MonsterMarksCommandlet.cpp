#include "MonsterMarksCommandlet.h"

#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "HarpyMaterials.h"
#include "IAssetTools.h"
#include "ImageUtils.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogMonsterMarks, Log, All);

namespace
{
	const TCHAR* const MonsterMarksFolder = TEXT("/Game/Rim3D/Generated/Marks");

	bool MonsterMarksSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogMonsterMarks, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *Package->GetName());
		return bSaved;
	}

	UTexture2D* MonsterMarksTexture(const FString& File)
	{
		FImage Image;
		TArray64<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogMonsterMarks, Error, TEXT("No picture %s"), *File);
			return nullptr;
		}
		Image.GammaSpace = EGammaSpace::Linear;
		const FString Name = FPaths::GetBaseFilename(File);
		UPackage* Package = CreatePackage(*(FString(MonsterMarksFolder) / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		// Its settings before its pixels: the texture is built on another thread as soon as it has them. BC7 keeps the four channels apart.
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_BC7;
		Texture->CompressionNoAlpha = false;
		Texture->LODGroup = TEXTUREGROUP_Character;
		Texture->Source.Init(Image);
		Texture->PostEditChange();
		return MonsterMarksSave(Texture) ? Texture : nullptr;
	}

	bool MonsterMarksMaterial(IAssetTools& Tools, UTexture2D* Any)
	{
		using namespace HarpyMaterials;
		const TCHAR* Name = TEXT("M_BodyMarks");
		const FString Path = FString::Printf(TEXT("%s/%s.%s"), MonsterMarksFolder, Name, Name);
		UMaterial* Material = LoadObject<UMaterial>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Material)
		{
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
		}
		else
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(Name, MonsterMarksFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (!Material)
		{
			UE_LOG(LogMonsterMarks, Error, TEXT("Could not create %s"), Name);
			return false;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		bool bNeedsRecompile = false;
		Material->SetMaterialUsage(bNeedsRecompile, MATUSAGE_SkeletalMesh);

		auto* Flat = Make<UMaterialExpressionTextureCoordinate>(Material, -1400, 0);
		auto* Sheet = Make<UMaterialExpressionTextureObjectParameter>(Material, -1400, 150);
		Sheet->ParameterName = TEXT("Sheet");
		Sheet->Texture = Any;
		Sheet->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Any);
		const auto Four = [Material](const TCHAR* Of, int32 Y)
		{
			auto* Node = Make<UMaterialExpressionVectorParameter>(Material, -1400, Y);
			Node->ParameterName = Of;
			Node->DefaultValue = FLinearColor(0.5f, 0.5f, 0.5f, 0.5f);
			// Its fifth way out holds all four numbers; the first only the colour.
			return Custom(Material, TEXT("MonsterMarksFour"), TEXT("return float4(Rgb, A);"), CMOT_Float4, -1150, Y, {{TEXT("Rgb"), Node, 0}, {TEXT("A"), Node, 4}});
		};
		auto* Much = Four(TEXT("Much"), 300);
		auto* Deep = Four(TEXT("Deep"), 450);
		auto* Rough = Four(TEXT("Rough"), 600);
		auto* First = Four(TEXT("First"), 750);
		auto* Second = Four(TEXT("Second"), 900);
		auto* Third = Four(TEXT("Third"), 1050);
		auto* Fourth = Four(TEXT("Fourth"), 1200);
		// How much of each kind there is here: this one's own share of what is on the sheet. Only its skin has any: whatever else it is made
		// of lies one sheet to the left (tools/party_line/glb.py).
		auto* Here = Custom(Material, TEXT("MonsterMarksHere"), TEXT("return UV.x < 0.0 ? 0.0 : saturate(Texture2DSample(Tex, TexSampler, UV) * Much);"), CMOT_Float4, -850, 150,
			{{TEXT("Tex"), Sheet}, {TEXT("UV"), Flat}, {TEXT("Much"), Much}});
		auto* Colour = Custom(Material, TEXT("MonsterMarksColour"),
			TEXT("float4 w = Here * Here + 1e-5;\nreturn (First.rgb * w.x + Second.rgb * w.y + Third.rgb * w.z + Fourth.rgb * w.w) / dot(w, 1.0);"), CMOT_Float3, -500, 0,
			{{TEXT("Here"), Here}, {TEXT("First"), First}, {TEXT("Second"), Second}, {TEXT("Third"), Third}, {TEXT("Fourth"), Fourth}});
		auto* Cover = Custom(Material, TEXT("MonsterMarksCover"),
			TEXT("float4 a = Here * float4(First.a, Second.a, Third.a, Fourth.a);\nreturn max(max(a.x, a.y), max(a.z, a.w));"), CMOT_Float1, -500, 200,
			{{TEXT("Here"), Here}, {TEXT("First"), First}, {TEXT("Second"), Second}, {TEXT("Third"), Third}, {TEXT("Fourth"), Fourth}});
		auto* Dull = Custom(Material, TEXT("MonsterMarksRough"), TEXT("float4 w = Here * Here + 1e-5;\nreturn dot(w, Rough) / dot(w, 1.0);"), CMOT_Float1, -500, 350, {{TEXT("Here"), Here}, {TEXT("Rough"), Rough}});
		// The slope between neighbours on the sheet: what is sunk in is lit on its far side, what lies on top on its near one.
		auto* Slope = Custom(Material, TEXT("MonsterMarksSlope"), TEXT(
			"float2 step1 = 1.5 / 2048.0;\n"
			"float4 k = Much * Deep;\n"
			"float l = dot(Texture2DSample(Tex, TexSampler, UV - float2(step1.x, 0)), k), r = dot(Texture2DSample(Tex, TexSampler, UV + float2(step1.x, 0)), k);\n"
			"float u = dot(Texture2DSample(Tex, TexSampler, UV - float2(0, step1.y)), k), d = dot(Texture2DSample(Tex, TexSampler, UV + float2(0, step1.y)), k);\n"
			"return normalize(float3((r - l) * 2.2, (d - u) * 2.2, 1.0));"), CMOT_Float3, -500, 500,
			{{TEXT("Tex"), Sheet}, {TEXT("UV"), Flat}, {TEXT("Much"), Much}, {TEXT("Deep"), Deep}});
		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Cover, TEXT(""), MP_Opacity);
		UMaterialEditingLibrary::ConnectMaterialProperty(Dull, TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Slope, TEXT(""), MP_Normal);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return MonsterMarksSave(Material);
	}
}

UMonsterMarksCommandlet::UMonsterMarksCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UMonsterMarksCommandlet::Main(const FString& Params)
{
	FString Folder = TEXT("assets/raw/marks");
	FParse::Value(*Params, TEXT("In="), Folder);
	if (FPaths::IsRelative(Folder))
	{
		Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("..") / Folder);
	}
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Folder / TEXT("T_*_Marks.png")), true, false);
	Files.Sort();
	UTexture2D* Any = nullptr;
	int32 Failures = 0;
	for (const FString& File : Files)
	{
		UTexture2D* Made = MonsterMarksTexture(Folder / File);
		Failures += Made ? 0 : 1;
		Any = Made ? Made : Any;
	}
	if (!Any)
	{
		UE_LOG(LogMonsterMarks, Error, TEXT("No sheets of marks (T_*_Marks.png) in %s"), *Folder);
		return 1;
	}
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	Failures += MonsterMarksMaterial(Tools, Any) ? 0 : 1;
	UE_LOG(LogMonsterMarks, Display, TEXT("%d sheets of marks, %d failures"), Files.Num(), Failures);
	return Failures == 0 ? 0 : 1;
}
