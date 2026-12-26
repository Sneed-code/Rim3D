#include "LampArtCommandlet.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialParameterCollectionFactoryNew.h"
#include "IAssetTools.h"
#include "LampShared.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDDX.h"
#include "Materials/MaterialExpressionDDY.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogLampArt, Log, All);

namespace
{
	// What LampShader.hlsl leaves to whoever runs it: the lens's axes, what the lamp is doing, and the kit's metal.
	const TCHAR* const LampArtBefore = TEXT(
		"OutEmit = float3(0.0, 0.0, 0.0);\n"
		"OutRough = Orm.y;\n"
		"OutMetal = Orm.z;\n"
		"OutNormal = Nor;\n"
		// The kit's metal: brown and dull in the corners the sheet has dark already.
		"if (UV.x < 1.5) { return Col * lerp(0.55, 1.0, Orm.x); }\n"
		"float U = UV.x;\n"
		"float V = UV.y;\n"
		"float Px = max(max(abs(StepX.x), abs(StepX.y)), max(abs(StepY.x), abs(StepY.y)));\n"
		"float3 Eye = mul(Parameters.TangentToWorld, -Look);\n"
		"float3 Up = mul(Parameters.TangentToWorld, float3(0.0, 0.0, 1.0));\n"
		// LampShared.h: 0 after dark, 1 off, 2 to 3 on (dim to full), 4 broken.
		"float St = Inst + Prim;\n"
		"float Broken = St > 3.5 ? 1.0 : 0.0;\n"
		"float On = St < 0.5 ? saturate((Night - 0.12 - 0.70 * Seed) * 8.0) : (St < 1.5 ? 0.0 : saturate(St - 2.0));\n");

	template <typename T>
	T* LampArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	bool LampArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogLampArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	UTexture2D* LampArtTexture(IAssetTools& Tools, const FString& File, bool bNormal, bool bMasks)
	{
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogLampArt, Error, TEXT("No texture %s"), *File);
			return nullptr;
		}
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = LampShared::Folder;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		Tools.ImportAssetTasks({Task});
		for (UObject* Object : Task->GetObjects())
		{
			if (UTexture2D* Texture = Cast<UTexture2D>(Object))
			{
				if (bNormal)
				{
					Texture->CompressionSettings = TC_Normalmap;
					Texture->SRGB = false;
					Texture->LODGroup = TEXTUREGROUP_WorldNormalMap;
					Texture->bFlipGreenChannel = true;  // the kit is painted the glTF way round
				}
				else if (bMasks)
				{
					Texture->CompressionSettings = TC_Masks;
					Texture->SRGB = false;
				}
				Texture->PostEditChange();
				return LampArtSave(Texture) ? Texture : nullptr;
			}
		}
		UE_LOG(LogLampArt, Error, TEXT("Texture %s did not import"), *File);
		return nullptr;
	}

	UMaterialParameterCollection* LampArtCollection(IAssetTools& Tools)
	{
		UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, LampShared::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Collection)
		{
			Collection = Cast<UMaterialParameterCollection>(Tools.CreateAsset(LampShared::CollectionName, LampShared::Folder, UMaterialParameterCollection::StaticClass(),
				NewObject<UMaterialParameterCollectionFactoryNew>()));
		}
		if (Collection && !Collection->GetParameterId(LampShared::NightParam).IsValid())
		{
			FCollectionScalarParameter& Parameter = Collection->ScalarParameters.AddDefaulted_GetRef();
			Parameter.ParameterName = LampShared::NightParam;
			Parameter.DefaultValue = 1.0f;
			Collection->PostEditChange();
		}
		return Collection && LampArtSave(Collection) ? Collection : nullptr;
	}

	void LampArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(Output, From);
	}

	void LampArtOutput(UMaterialExpressionCustom* Custom, const TCHAR* Name, ECustomMaterialOutputType Type)
	{
		FCustomOutput& Output = Custom->AdditionalOutputs.AddDefaulted_GetRef();
		Output.OutputName = Name;
		Output.OutputType = Type;
	}

	UMaterialExpressionTextureSample* LampArtSample(UMaterial* Material, UTexture2D* Texture, EMaterialSamplerType Type, UMaterialExpression* Uv, int32 Y)
	{
		auto* Node = LampArtNode<UMaterialExpressionTextureSample>(Material, -900, Y);
		Node->Texture = Texture;
		Node->SamplerType = Type;
		Node->Coordinates.Connect(0, Uv);
		return Node;
	}

	bool LampArtMaterial(IAssetTools& Tools, UTexture2D* Colour, UTexture2D* Orm, UTexture2D* Normal, UMaterialParameterCollection* Collection)
	{
		FString Lens;
		const FString ShaderFile = FPaths::GameSourceDir() / TEXT("Rim3DEditor/LampShader.hlsl");
		if (!FFileHelper::LoadFileToString(Lens, *ShaderFile))
		{
			UE_LOG(LogLampArt, Error, TEXT("No %s"), *ShaderFile);
			return false;
		}
		UMaterial* Material = LoadObject<UMaterial>(nullptr, LampShared::MaterialPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Material)
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(LampShared::MaterialName, LampShared::Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (!Material)
		{
			return false;
		}
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
		Material->SetShadingModel(MSM_DefaultLit);
		Material->BlendMode = BLEND_Opaque;
		bool bRecompile = false;
		for (const EMaterialUsage Usage : {MATUSAGE_InstancedStaticMeshes, MATUSAGE_Nanite, MATUSAGE_SkeletalMesh, MATUSAGE_GeometryCollections})
		{
			UMaterialEditingLibrary::SetMaterialUsage(Material, Usage, bRecompile);
		}

		auto* Uv = LampArtNode<UMaterialExpressionTextureCoordinate>(Material, -1300, 0);
		auto* StepX = LampArtNode<UMaterialExpressionDDX>(Material, -1100, 500);
		StepX->Value.Connect(0, Uv);
		auto* StepY = LampArtNode<UMaterialExpressionDDY>(Material, -1100, 600);
		StepY->Value.Connect(0, Uv);
		auto* Instance = LampArtNode<UMaterialExpressionPerInstanceCustomData>(Material, -900, 700);
		Instance->DataIndex = LampShared::InstanceDataIndex;
		Instance->ConstDefaultValue = LampShared::Auto;
		auto* Primitive = LampArtNode<UMaterialExpressionScalarParameter>(Material, -900, 800);
		Primitive->ParameterName = TEXT("LampState");
		Primitive->DefaultValue = LampShared::Auto;
		Primitive->bUseCustomPrimitiveData = true;
		Primitive->PrimitiveDataIndex = LampShared::PrimitiveDataIndex;
		auto* Dark = LampArtNode<UMaterialExpressionCollectionParameter>(Material, -900, 900);
		Dark->Collection = Collection;
		Dark->ParameterName = LampShared::NightParam;
		Dark->ParameterId = Collection->GetParameterId(LampShared::NightParam);

		auto* Lamp = LampArtNode<UMaterialExpressionCustom>(Material, -450, 0);
		Lamp->Description = TEXT("RimLamp");
		Lamp->OutputType = CMOT_Float3;
		Lamp->Code = FString(LampArtBefore) + Lens;
		Lamp->Inputs.Reset();
		LampArtInput(Lamp, TEXT("UV"), Uv);
		LampArtInput(Lamp, TEXT("StepX"), StepX);
		LampArtInput(Lamp, TEXT("StepY"), StepY);
		LampArtInput(Lamp, TEXT("Look"), LampArtNode<UMaterialExpressionCameraVectorWS>(Material, -900, 600));
		LampArtInput(Lamp, TEXT("Inst"), Instance);
		LampArtInput(Lamp, TEXT("Prim"), Primitive);
		LampArtInput(Lamp, TEXT("Night"), Dark);
		LampArtInput(Lamp, TEXT("Seed"), LampArtNode<UMaterialExpressionPerInstanceRandom>(Material, -900, 1000));
		LampArtInput(Lamp, TEXT("Col"), LampArtSample(Material, Colour, SAMPLERTYPE_Color, Uv, -400));
		LampArtInput(Lamp, TEXT("Orm"), LampArtSample(Material, Orm, SAMPLERTYPE_Masks, Uv, -100));
		LampArtInput(Lamp, TEXT("Nor"), LampArtSample(Material, Normal, SAMPLERTYPE_Normal, Uv, 200));
		LampArtOutput(Lamp, TEXT("OutEmit"), CMOT_Float3);
		LampArtOutput(Lamp, TEXT("OutRough"), CMOT_Float1);
		LampArtOutput(Lamp, TEXT("OutMetal"), CMOT_Float1);
		LampArtOutput(Lamp, TEXT("OutNormal"), CMOT_Float3);
		Lamp->RebuildOutputs();

		// How bright the bulb itself is on the screen, whatever the camera's exposure: over 1, so it alone has a small halo.
		auto* Bright = LampArtNode<UMaterialExpressionScalarParameter>(Material, -450, 400);
		Bright->ParameterName = TEXT("LampBright");
		Bright->DefaultValue = 4.0f;
		auto* Glow = LampArtNode<UMaterialExpressionCustom>(Material, -200, 300);
		Glow->Description = TEXT("RimLampGlow");
		Glow->OutputType = CMOT_Float3;
		Glow->Code = TEXT("return E * B;\n");
		Glow->Inputs.Reset();
		LampArtInput(Glow, TEXT("E"), Lamp, 1);
		LampArtInput(Glow, TEXT("B"), Bright);
		auto* Unexposed = LampArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, 0, 300);
		Unexposed->LightValueInput.Connect(0, Glow);

		UMaterialEditingLibrary::ConnectMaterialProperty(Lamp, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Lamp, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Lamp, TEXT("OutMetal"), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(Lamp, TEXT("OutNormal"), MP_Normal);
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
				UE_LOG(LogLampArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		return LampArtSave(Material) && !bErrors;
	}
}

ULampArtCommandlet::ULampArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 ULampArtCommandlet::Main(const FString& Params)
{
	FString Kit;
	if (!FParse::Value(*Params, TEXT("kit="), Kit))
	{
		UE_LOG(LogLampArt, Error, TEXT("-kit=<folder of the T_RimLamp_ pictures> is missing"));
		return 1;
	}
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	UTexture2D* Colour = LampArtTexture(Tools, Kit / TEXT("T_RimLamp_BaseColor.png"), false, false);
	UTexture2D* Orm = LampArtTexture(Tools, Kit / TEXT("T_RimLamp_ORM.png"), false, true);
	UTexture2D* Normal = LampArtTexture(Tools, Kit / TEXT("T_RimLamp_Normal.png"), true, false);
	UMaterialParameterCollection* Collection = LampArtCollection(Tools);
	if (!Colour || !Orm || !Normal || !Collection)
	{
		return 1;
	}
	return LampArtMaterial(Tools, Colour, Orm, Normal, Collection) ? 0 : 1;
}
