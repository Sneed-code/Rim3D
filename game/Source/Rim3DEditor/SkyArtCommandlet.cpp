#include "SkyArtCommandlet.h"

#include "CloudNoise.h"
#include "CloudShader.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "Factories/MaterialFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCloudLayer.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVolumetricAdvancedMaterialInput.h"
#include "Materials/MaterialExpressionVolumetricAdvancedMaterialOutput.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkyArt, Log, All);

namespace
{
	const TCHAR* const SkyFolder = TEXT("/Game/Rim3D/Generated/Sky");

	// V is the camera vector (from the pixel toward the eye), so the view direction is -V. Unreal axes here: x north,
	// y east, z up (SkySubsystem). The celestial pole stands Lat above the north horizon; the hour angle is measured
	// west from the meridian, and right ascension is the local sidereal angle (Turn) minus the hour angle. NASA's map is
	// plate carree with 0h in the middle and right ascension growing to the left, as the sky looks from inside.
	const TCHAR* const SkyStarCode = TEXT(
		"float3 d = -normalize(V);\n"
		"float sl = sin(Lat); float cl = cos(Lat);\n"
		"float zc = d.x * cl + d.z * sl;\n"
		"float xh = d.z * cl - d.x * sl;\n"
		"float yh = -d.y;\n"
		"float ha = atan2(yh, xh);\n"
		"float ra = Turn - ha;\n"
		"float dec = asin(clamp(zc, -1.0, 1.0));\n"
		"float2 uv = float2(frac(0.5 - ra / 6.2831853), 0.5 - dec / 3.1415927);\n"
		// Mip 0 only: the map's left and right edges meet in the sky, where a gradient-picked mip would draw a seam.
		"float3 c = Texture2DSampleLevel(Stars, StarsSampler, uv, 0.0).rgb;\n"
		// Under the horizon there is ground; the fade also hides the stars in the haze low down.
		"return c * Brightness * smoothstep(-0.02, 0.12, d.z);\n");

	bool SkySave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	UTexture2D* SkyImportStars()
	{
		const FString File = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("ThirdParty/Sky/starmap_2020_8k.exr"));
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogSkyArt, Error, TEXT("%s is missing: run python tools/sky_textures.py"), *File);
			return nullptr;
		}
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = SkyFolder;
		Task->DestinationName = TEXT("T_StarMap");
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		Tools.ImportAssetTasks({Task});
		for (UObject* Object : Task->GetObjects())
		{
			if (UTexture2D* Texture = Cast<UTexture2D>(Object))
			{
				// BC6H: 8192 x 4096 HDR in 32 MB. The sky is one texture, drawn at mip 0.
				Texture->CompressionSettings = TC_HDR_Compressed;
				Texture->LODGroup = TEXTUREGROUP_Skybox;
				Texture->SRGB = false;
				Texture->MipGenSettings = TMGS_NoMipmaps;
				Texture->NeverStream = true;
				Texture->AddressX = TA_Wrap;
				Texture->AddressY = TA_Clamp;
				Texture->PostEditChange();
				SkySave(Texture);
				return Texture;
			}
		}
		UE_LOG(LogSkyArt, Error, TEXT("Importing %s made no texture"), *File);
		return nullptr;
	}

	UMaterialExpressionScalarParameter* SkyScalar(UMaterial* Material, const TCHAR* Name, float Value, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -900, Y));
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		return Node;
	}

	void SkyInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(0, From);
	}

	UMaterial* SkyMakeMaterial(UTexture2D* Stars)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_StarSky"), SkyFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		// Light added on top of the sky atmosphere, seen from inside the sphere, never fogged (the fog would hide it).
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->bUseTranslucencyVertexFog = false;
		Material->bComputeFogPerPixel = false;

		auto* Custom = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -300, 0));
		Custom->Description = TEXT("StarSky");
		Custom->OutputType = CMOT_Float3;
		Custom->Code = SkyStarCode;
		Custom->Inputs.Reset();
		SkyInput(Custom, TEXT("V"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCameraVectorWS::StaticClass(), -900, -100));
		auto* Texture = Cast<UMaterialExpressionTextureObjectParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -900, 0));
		Texture->ParameterName = TEXT("Stars");
		Texture->Texture = Stars;
		Texture->SamplerType = SAMPLERTYPE_LinearColor;
		SkyInput(Custom, TEXT("Stars"), Texture);
		SkyInput(Custom, TEXT("Lat"), SkyScalar(Material, TEXT("StarLatitude"), 0.1f, 150));
		SkyInput(Custom, TEXT("Turn"), SkyScalar(Material, TEXT("StarTurn"), 0.0f, 250));
		SkyInput(Custom, TEXT("Brightness"), SkyScalar(Material, TEXT("StarBrightness"), 1.0f, 350));
		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_EmissiveColor);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	// The tropical clouds (CloudShader.h, docs/design/tropical-sky.md).

	UVolumeTexture* SkyMakeCloudNoise()
	{
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/T_CloudNoise"), SkyFolder));
		UVolumeTexture* Noise = NewObject<UVolumeTexture>(Package, TEXT("T_CloudNoise"), RF_Public | RF_Standalone);
		// Everything before the pixels: UpdateSourceFromFunction starts building the texture on another thread itself, and
		// changing its colour space while that runs stops the editor (PR 727, 12-23).
		Noise->SRGB = false;
		// Uncompressed (3.5 MB): block compression shows as steps in a smooth cloud.
		Noise->CompressionSettings = TC_VectorDisplacementmap;
		Noise->MipGenSettings = TMGS_NoMipmaps;
		Noise->NeverStream = true;
		Noise->AddressMode = TA_Wrap;
		constexpr int32 Side = CloudNoise::Size;
		const bool bFilled = Noise->UpdateSourceFromFunction([](int32 X, int32 Y, int32 Z, void* Out)
		{
			// Red, green, blue, alpha go into the texture's blue, green, red, alpha bytes.
			uint8 Value[4];
			CloudNoise::Voxel(X, Y, Z, Value);
			uint8* Bytes = static_cast<uint8*>(Out);
			Bytes[0] = Value[2];
			Bytes[1] = Value[1];
			Bytes[2] = Value[0];
			Bytes[3] = Value[3];
		}, Side, Side, Side, TSF_BGRA8);
		if (!bFilled)
		{
			return nullptr;
		}
		return SkySave(Noise) ? Noise : nullptr;
	}

	FString SkyCloudCode(const TCHAR* Call)
	{
		// CloudShader.h leaves the texture's reading open; here it is one more function of the struct.
		FString Code(CloudShaderCode);
		Code.ReplaceInline(TEXT("CLOUD_NOISE_ARGS"), TEXT("Texture3D Noise, SamplerState NoiseSampler,"), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("CLOUD_NOISE("), TEXT("NoiseAt(Noise, NoiseSampler, "), ESearchCase::CaseSensitive);
		Code.ReplaceInline(TEXT("struct CloudFns\n{\n"),
			TEXT("struct CloudFns\n{\n\tfloat4 NoiseAt(Texture3D Noise, SamplerState NoiseSampler, float3 uvw) { return Texture3DSampleLevel(Noise, NoiseSampler, uvw, 0.0); }\n"),
			ESearchCase::CaseSensitive);
		return Code + TEXT("CloudFns F;\nfloat3 P = float3(W.xy - Centre.xy, Up) * 0.00001;\n") + Call;
	}

	UMaterialExpressionVectorParameter* SkyVector(UMaterial* Material, const TCHAR* Name, const FLinearColor& Value, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -1500, Y));
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		return Node;
	}

	UMaterialExpressionCustom* SkyCloudNode(UMaterial* Material, const TCHAR* Name, ECustomMaterialOutputType Type, const FString& Code, int32 Y)
	{
		auto* Custom = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -500, Y));
		Custom->Description = Name;
		Custom->OutputType = Type;
		Custom->Code = Code;
		Custom->Inputs.Reset();
		return Custom;
	}

	// bMarchedLight: the light on the way through the cloud is marched for every step (High, Epic); otherwise it comes from
	// the clouds' shadow map, as the engine advises for clouds seen from the ground (Low).
	UMaterial* SkyMakeCloudMaterial(UVolumeTexture* Noise, const TCHAR* Name, bool bMarchedLight)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, SkyFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		Material->MaterialDomain = MD_Volume;
		Material->BlendMode = BLEND_Additive;
		bool bNeedsRecompile = false;
		Material->SetMaterialUsage(bNeedsRecompile, MATUSAGE_VolumetricCloud);

		auto* World = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionWorldPosition::StaticClass(), -1500, -500);
		auto* Sample = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCloudSampleAttribute::StaticClass(), -1500, -400);
		auto* Texture = Cast<UMaterialExpressionTextureObjectParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1500, -250));
		Texture->ParameterName = TEXT("Noise");
		Texture->Texture = Noise;
		Texture->SamplerType = SAMPLERTYPE_LinearColor;

		// SkySubsystem fills these from colony::SkyScene; the values here are a fair day.
		const FLinearColor FairA(0.34f, 0.75f, 2.8f, 0.045f);
		const FLinearColor FairB(1.0f, 0.0f, 0.35f, 0.0f);
		UMaterialExpression* LeaveA = SkyVector(Material, TEXT("LeaveA"), FairA, 0);
		UMaterialExpression* LeaveB = SkyVector(Material, TEXT("LeaveB"), FairB, 150);
		UMaterialExpression* HereA = SkyVector(Material, TEXT("HereA"), FairA, 300);
		UMaterialExpression* HereB = SkyVector(Material, TEXT("HereB"), FairB, 450);
		UMaterialExpression* ComeA = SkyVector(Material, TEXT("ComeA"), FairA, 600);
		UMaterialExpression* ComeB = SkyVector(Material, TEXT("ComeB"), FairB, 750);
		UMaterialExpression* Edge = SkyVector(Material, TEXT("Edge"), FLinearColor(-1000.0f, 8.0f, 1000.0f, 8.0f), 900);
		UMaterialExpression* Travel = SkyVector(Material, TEXT("Travel"), FLinearColor(0.0f, 1.0f, 1.0f, 1.0f), 1050);
		UMaterialExpression* Drift = SkyVector(Material, TEXT("Drift"), FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), 1200);
		UMaterialExpression* Centre = SkyVector(Material, TEXT("Centre"), FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), 1350);
		UMaterialExpression* Flash = SkyVector(Material, TEXT("Flash"), FLinearColor(0.0f, 0.0f, 5.0f, 1.0f), 1500);
		UMaterialExpression* FlashLight = SkyVector(Material, TEXT("FlashLight"), FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), 1650);

		const auto Place = [&](UMaterialExpressionCustom* Node)
		{
			SkyInput(Node, TEXT("W"), World);
			SkyInput(Node, TEXT("Up"), Sample);
			SkyInput(Node, TEXT("Centre"), Centre);
		};
		// A vector parameter's first output is its three colours; the fourth output pin is its alpha, the sixth all four.
		const auto Four = [&](UMaterialExpressionCustom* Node, const TCHAR* InputName, UMaterialExpression* From)
		{
			FCustomInput& Input = Node->Inputs.AddDefaulted_GetRef();
			Input.InputName = InputName;
			Input.Input.Connect(5, From);
		};
		const auto Pin = [&](UMaterialExpressionCustom* Node, const TCHAR* InputName, UMaterialExpression* From, int32 Output)
		{
			FCustomInput& Input = Node->Inputs.AddDefaulted_GetRef();
			Input.InputName = InputName;
			Input.Input.Connect(Output, From);
		};

		UMaterialExpressionCustom* Coarse = SkyCloudNode(Material, TEXT("TropicalCoarse"), CMOT_Float4,
			SkyCloudCode(TEXT("return F.Coarse(Noise, NoiseSampler, P, LeaveA, LeaveB, HereA, HereB, ComeA, ComeB, Edge, Travel, Drift);\n")), 0);
		Place(Coarse);
		SkyInput(Coarse, TEXT("Noise"), Texture);
		Four(Coarse, TEXT("LeaveA"), LeaveA);
		Four(Coarse, TEXT("LeaveB"), LeaveB);
		Four(Coarse, TEXT("HereA"), HereA);
		Four(Coarse, TEXT("HereB"), HereB);
		Four(Coarse, TEXT("ComeA"), ComeA);
		Four(Coarse, TEXT("ComeB"), ComeB);
		Four(Coarse, TEXT("Edge"), Edge);
		Four(Coarse, TEXT("Travel"), Travel);
		SkyInput(Coarse, TEXT("Drift"), Drift);

		auto* Found = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVolumetricAdvancedMaterialInput::StaticClass(), -900, 500);
		UMaterialExpressionCustom* Fine = SkyCloudNode(Material, TEXT("TropicalFine"), CMOT_Float1,
			SkyCloudCode(TEXT("return F.Fine(Noise, NoiseSampler, P, Found, LeaveA, HereA, ComeA, Edge, Travel, Drift, Shade);\n")), 500);
		Place(Fine);
		SkyInput(Fine, TEXT("Noise"), Texture);
		Pin(Fine, TEXT("Found"), Found, 1);
		Pin(Fine, TEXT("Shade"), Sample, 3);
		Four(Fine, TEXT("LeaveA"), LeaveA);
		Four(Fine, TEXT("HereA"), HereA);
		Four(Fine, TEXT("ComeA"), ComeA);
		Four(Fine, TEXT("Edge"), Edge);
		Four(Fine, TEXT("Travel"), Travel);
		SkyInput(Fine, TEXT("Drift"), Drift);

		UMaterialExpressionCustom* Glow = SkyCloudNode(Material, TEXT("TropicalFlash"), CMOT_Float3,
			SkyCloudCode(TEXT("return FlashLight * (F.Glow(P, Flash) * Extinction);\n")), 900);
		Place(Glow);
		SkyInput(Glow, TEXT("Extinction"), Fine);
		SkyInput(Glow, TEXT("FlashLight"), FlashLight);
		Four(Glow, TEXT("Flash"), Flash);

		UMaterialExpressionCustom* Open = SkyCloudNode(Material, TEXT("TropicalOpen"), CMOT_Float1,
			SkyCloudCode(TEXT("return F.Open(Noise, NoiseSampler, P, LeaveA, HereA, ComeA, Edge, Travel, Drift);\n")), 1300);
		Place(Open);
		Four(Open, TEXT("LeaveA"), LeaveA);
		Four(Open, TEXT("HereA"), HereA);
		Four(Open, TEXT("ComeA"), ComeA);
		Four(Open, TEXT("Edge"), Edge);
		Four(Open, TEXT("Travel"), Travel);
		SkyInput(Open, TEXT("Drift"), Drift);
		SkyInput(Open, TEXT("Noise"), Texture);

		auto* Advanced = Cast<UMaterialExpressionVolumetricAdvancedMaterialOutput>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVolumetricAdvancedMaterialOutput::StaticClass(), 0, 700));
		// Most light goes on forward (the silver lining toward the sun), a little back. MultiScattering stands in for all the
		// light that bounces about in the cloud, which is what makes a cloud white.
		Advanced->PhaseG.Connect(0, SkyScalar(Material, TEXT("PhaseForward"), 0.6f, 1000));
		Advanced->PhaseG2.Connect(0, SkyScalar(Material, TEXT("PhaseBack"), -0.2f, 1100));
		Advanced->PhaseBlend.Connect(0, SkyScalar(Material, TEXT("PhaseBlend"), 0.4f, 1200));
		Advanced->MultiScatteringContribution.Connect(0, SkyScalar(Material, TEXT("MultiContribution"), 1.4f, 1300));
		Advanced->MultiScatteringOcclusion.Connect(0, SkyScalar(Material, TEXT("MultiOcclusion"), 0.1f, 1400));
		Advanced->MultiScatteringEccentricity.Connect(0, SkyScalar(Material, TEXT("MultiEccentricity"), 0.5f, 1500));
		Advanced->ConservativeDensity.Connect(0, Coarse);
		Advanced->MultiScatteringApproximationOctaveCount = 1;
		Advanced->bClampMultiScatteringContribution = false;
		Advanced->bGroundContribution = bMarchedLight;
		Advanced->bRayMarchVolumeShadow = bMarchedLight;
		Advanced->bGrayScaleMaterial = true;

		// A volume material's base colour is its albedo and its subsurface colour its extinction per metre.
		UMaterialEditingLibrary::ConnectMaterialProperty(SkyScalar(Material, TEXT("Albedo"), 0.98f, -250), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Fine, TEXT(""), MP_SubsurfaceColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Glow, TEXT(""), MP_EmissiveColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Open, TEXT(""), MP_AmbientOcclusion);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	bool SkyFinish(UMaterial* Material, const TCHAR* Name)
	{
		if (!Material)
		{
			UE_LOG(LogSkyArt, Error, TEXT("Could not make %s"), Name);
			return false;
		}
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		bool bErrors = false;
		if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
		{
			for (const FString& Error : Resource->GetCompileErrors())
			{
				UE_LOG(LogSkyArt, Error, TEXT("Material %s: %s"), Name, *Error);
				bErrors = true;
			}
		}
		const bool bSaved = SkySave(Material);
		UE_LOG(LogSkyArt, Display, TEXT("%s %s/%s%s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), SkyFolder, Name, bErrors ? TEXT(" (with errors)") : TEXT(""));
		return bSaved && !bErrors;
	}
}

USkyArtCommandlet::USkyArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USkyArtCommandlet::Main(const FString& Params)
{
	// Start clean: saving over the last run's files fails while they exist.
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SkyFolder), false, true);
	UTexture2D* Stars = SkyImportStars();
	bool bGood = SkyFinish(Stars ? SkyMakeMaterial(Stars) : nullptr, TEXT("M_StarSky"));
	if (UVolumeTexture* Noise = SkyMakeCloudNoise())
	{
		bGood &= SkyFinish(SkyMakeCloudMaterial(Noise, TEXT("M_TropicalSky"), true), TEXT("M_TropicalSky"));
		bGood &= SkyFinish(SkyMakeCloudMaterial(Noise, TEXT("M_TropicalSkyLow"), false), TEXT("M_TropicalSkyLow"));
	}
	else
	{
		UE_LOG(LogSkyArt, Error, TEXT("Could not make the clouds' noise"));
		bGood = false;
	}
	return bGood ? 0 : 1;
}
