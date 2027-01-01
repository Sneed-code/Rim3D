#include "WetLookCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Engine/Texture2DArray.h"
#include "Factories/MaterialParameterCollectionFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialParameterCollection.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

#include "ClothShared.h"
#include "MicroSurface.h"
#include "WetnessShared.h"

DEFINE_LOG_CATEGORY_STATIC(LogWetLook, Log, All);

namespace
{
	const TCHAR* const WetLookGeneratedRoot = TEXT("/Game/Rim3D/Generated");

	// Folders whose materials are left alone: decals and effects (translucent or unlit anyway, listed to be sure), the
	// MakeHuman bodies (they have their own wetness), clips, the sky and the weather assets themselves.
	const TCHAR* const WetLookSkipFolders[] = {
		TEXT("/Blood/"), TEXT("/Fights/"), TEXT("/Sky/"), TEXT("/MakeHuman"), TEXT("/Animations/"), TEXT("/Weather/"), TEXT("/Water/"),
	};

	// The tag on every node this commandlet adds, so a material is changed only once.
	const TCHAR* const WetLookTag = TEXT("WetLook");

	// How wet this pixel is, 0 to 1: the weather's wetness, nothing under a roof or upper floor (the cover texture, looked
	// up half a cell out along the normal, so a wall's outside face is wet and its inside face dry), faces up wettest,
	// sides a little less, undersides almost dry.
	const TCHAR* const WetLookAmountCode = TEXT(
		"float w = saturate(Wet);\n"
		"float own = saturate(Own);\n"  // wet by itself (WetnessShared::OwnDataIndex)
		"if (w <= 0.0) { return own; }\n"
		"float3 n = normalize(N);\n"
		"float2 cell = (P.xy - Map.xy) * 0.01 + n.xy * 0.55;\n"
		"float2 uv = (floor(cell) + 0.5) * Map.w;\n"
		"float dry = 0.0;\n"
		"if (all(uv > 0.0) && all(uv < 1.0))\n"
		"{\n"
		"    float top = Texture2DSampleLevel(Cover, CoverSampler, uv, 0).r;\n"
		"    float z = (P.z - Map.z) * 0.01;\n"
		"    dry = z < top - 0.15 ? 1.0 : 0.0;\n"
		"}\n"
		"float facing = lerp(0.6, 1.0, saturate(n.z)) * (1.0 - 0.85 * saturate(-n.z));\n"
		"return max(own, w * (1.0 - dry) * facing);\n");

	// The same without the facing, for a material that draws its own wet look from a `Wetness` parameter (the ground).
	const TCHAR* const WetLookCoverCode = TEXT(
		"float w = saturate(Wet);\n"
		"if (w <= 0.0) { return 0.0; }\n"
		"float3 n = normalize(N);\n"
		"float2 cell = (P.xy - Map.xy) * 0.01 + n.xy * 0.55;\n"
		"float2 uv = (floor(cell) + 0.5) * Map.w;\n"
		"if (all(uv > 0.0) && all(uv < 1.0))\n"
		"{\n"
		"    float top = Texture2DSampleLevel(Cover, CoverSampler, uv, 0).r;\n"
		"    if ((P.z - Map.z) * 0.01 < top - 0.15) { return 0.0; }\n"
		"}\n"
		"return w;\n");

	// Worn things (clothes) take the wearer's wetness, faces up a little wetter.
	const TCHAR* const WetLookWornCode = TEXT(
		"return saturate(Wet) * lerp(0.8, 1.0, saturate(normalize(N).z));\n");

	// Water fills pores and fibres: rough (porous) surfaces darken most, smooth ones (metal, glass, varnish) hardly at all.
	const TCHAR* const WetLookColourCode = TEXT(
		"float porous = saturate(Rough * 1.4);\n"
		"return Base * lerp(1.0, 0.55, saturate(A) * porous);\n");

	// A building losing hit points (docs/design/destruction.md; per-instance custom data, 0 for anything that isn't a
	// damaged building): a network of cracks that spreads and widens with the damage (the edges of a world-space cell
	// pattern about 40 cm across, on the plane the face lies in, more of the cells cracked the more is lost), dark in the
	// cracks, and the whole face a little greyer and dirtier.
	const TCHAR* const WetLookDamageCode = TEXT(
		"float d = D > 1.5 ? 0.0 : saturate(D);\n"  // over 1.5: a building site's number (BuildLookShared.h)
		"if (d <= 0.02) { return Base; }\n"
		"float3 n = abs(normalize(N));\n"
		"float2 uv = (n.z > n.x && n.z > n.y) ? P.xy : (n.x > n.y ? P.yz : P.xz);\n"
		"uv *= 0.025;\n"
		"float2 ip = floor(uv);\n"
		"float2 fp = frac(uv);\n"
		"float f1 = 8.0;\n"
		"float f2 = 8.0;\n"
		"float2 nearest = ip;\n"
		"for (int j = -1; j <= 1; ++j)\n"
		"{\n"
		"    for (int i = -1; i <= 1; ++i)\n"
		"    {\n"
		"        float2 g = float2(i, j);\n"
		"        float2 h = frac(sin(float2(dot(ip + g, float2(127.1, 311.7)), dot(ip + g, float2(269.5, 183.3)))) * 43758.5453);\n"
		"        float dd = length(g + h - fp);\n"
		"        if (dd < f1) { f2 = f1; f1 = dd; nearest = ip + g; } else if (dd < f2) { f2 = dd; }\n"
		"    }\n"
		"}\n"
		"float edge = f2 - f1;\n"
		"float pick = frac(sin(dot(nearest, float2(12.9898, 78.233))) * 43758.5453);\n"
		"float width = lerp(0.012, 0.05, d);\n"
		"float crack = (1.0 - smoothstep(0.0, width, edge)) * step(pick, d * 1.4);\n"
		"float3 grimy = lerp(Base, dot(Base, float3(0.3, 0.59, 0.11)).xxx * 0.85, d * 0.35);\n"
		"return lerp(grimy, grimy * 0.1, crack);\n");

	// A film of water is glossy whatever is under it.
	const TCHAR* const WetLookRoughCode = TEXT(
		"return lerp(Rough, min(Rough, 0.12), saturate(A));\n");

	// Materials that are never part of a base: no wear in them (docs/design/base-wear.md).
	const TCHAR* const WetLookNoWearFolders[] = {
		TEXT("/Trees/"), TEXT("/Foliage/"), TEXT("/Plants/"), TEXT("/Animals/"), TEXT("/Pawns/"), TEXT("/Terrain/"),
		TEXT("/Lamps/"),  // no moss on a lens; the kit has its own wear
	};

	// What BaseWearShader.hlsl leaves to whoever runs it: how its textures are read. The state textures use shared samplers
	// and the heights none, so the wear costs a material three samplers.
	const TCHAR* const WetLookWearMacros = TEXT(
		"#define WEAR_STATE(tex, uv) Texture2DSampleLevel(tex, View.MaterialTextureBilinearClampedSampler, uv, 0.0)\n"
		"#define WEAR_POINT(tex, uv) tex.Load(int3(int2(saturate(uv) * 1023.999), 0))\n"
		"#define WEAR_SCAN(tex, uv, layer, mip) tex.SampleLevel(tex##Sampler, float3(uv, layer), mip)\n");

	// The bumps as a normal: along the face (up the wall is against wuv's second axis), added to the one the material had.
	// Most materials work in tangent space, the plain surfaces (M_Surface) in world space.
	const TCHAR* const WetLookWearNormal = TEXT(
		"#define WEAR_WORLD(s) (wearSide > 0.5 ? (wearFaceX ? float3(0.0, (s).x, -(s).y) : float3((s).x, 0.0, -(s).y)) : float3((s).x, (s).y, 0.0))\n");
	const TCHAR* const WetLookWearInTangent = TEXT("#define WEAR_NORMAL(s) normalize(Nrm + mul(Parameters.TangentToWorld, WEAR_WORLD(s)))\n");
	const TCHAR* const WetLookWearInWorld = TEXT("#define WEAR_NORMAL(s) normalize(Nrm + WEAR_WORLD(s))\n");

	// Materials that bring their own detail from new (furniture and machines) take only the wear.
	const TCHAR* const WetLookOwnDetail[] = {TEXT("M_PropPBR")};
	// Folders whose materials are plain surfaces, which get seams and fixings; models have their own.
	const TCHAR* const WetLookFlatFolders[] = {TEXT("/Surfaces/"), TEXT("/Weather/")};

	/** Everything the wear needs; Code is empty when it can't be made (its scans were never downloaded). */
	struct FWetLookWear
	{
		FString Code;
		UTexture2D* Pieces = nullptr;
		UTexture2D* Ground = nullptr;
		UTexture2D* Height = nullptr;
		UTexture2DArray* Layers = nullptr;
		UTexture2DArray* Masks = nullptr;
		UTexture2DArray* Bumps = nullptr;
		bool IsReady() const { return !Code.IsEmpty(); }
	};

	bool WetLookSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogWetLook, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/** MPC_Weather with its two parameters, made once. */
	UMaterialParameterCollection* WetLookCollection(IAssetTools& Tools)
	{
		const FString Folder = WetnessShared::Folder;
		const FString Path = Folder / WetnessShared::CollectionName + TEXT(".") + WetnessShared::CollectionName;
		UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Collection)
		{
			Collection = Cast<UMaterialParameterCollection>(Tools.CreateAsset(WetnessShared::CollectionName, Folder, UMaterialParameterCollection::StaticClass(), NewObject<UMaterialParameterCollectionFactoryNew>()));
		}
		if (!Collection)
		{
			UE_LOG(LogWetLook, Error, TEXT("Could not make %s"), *Path);
			return nullptr;
		}
		bool bChanged = false;
		if (!Collection->GetParameterId(WetnessShared::WetnessParam).IsValid())
		{
			FCollectionScalarParameter& Parameter = Collection->ScalarParameters.AddDefaulted_GetRef();
			Parameter.ParameterName = WetnessShared::WetnessParam;
			Parameter.DefaultValue = 0.0f;
			bChanged = true;
		}
		if (!Collection->GetParameterId(WetnessShared::CoverMapParam).IsValid())
		{
			FCollectionVectorParameter& Parameter = Collection->VectorParameters.AddDefaulted_GetRef();
			Parameter.ParameterName = WetnessShared::CoverMapParam;
			Parameter.DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 1.0f / static_cast<float>(WetnessShared::CoverSize));
			bChanged = true;
		}
		if (!Collection->GetParameterId(WetnessShared::WearMapParam).IsValid())
		{
			FCollectionVectorParameter& Parameter = Collection->VectorParameters.AddDefaulted_GetRef();
			Parameter.ParameterName = WetnessShared::WearMapParam;
			Parameter.DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
			bChanged = true;
		}
		if (!Collection->GetParameterId(WetnessShared::MicroParam).IsValid())
		{
			// On until the game says otherwise: the title and the creator have no colony to ask.
			FCollectionScalarParameter& Parameter = Collection->ScalarParameters.AddDefaulted_GetRef();
			Parameter.ParameterName = WetnessShared::MicroParam;
			Parameter.DefaultValue = 1.0f;
			bChanged = true;
		}
		if (bChanged)
		{
			Collection->PostEditChange();
			WetLookSave(Collection);
		}
		return Collection;
	}

	/** T_WeatherCover: single floats, nearest, no mips, never streamed, so the game can overwrite it (UpdateTextureRegions). */
	UTexture2D* WetLookCoverTexture()
	{
		const FString Folder = WetnessShared::Folder;
		const FString Path = Folder / WetnessShared::CoverName + TEXT(".") + WetnessShared::CoverName;
		if (UTexture2D* Existing = LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Existing;
		}
		UPackage* Package = CreatePackage(*(Folder / WetnessShared::CoverName));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, WetnessShared::CoverName, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		TArray<float> Open;
		Open.Init(WetnessShared::OpenSky, WetnessShared::CoverSize * WetnessShared::CoverSize);
		Texture->Source.Init(WetnessShared::CoverSize, WetnessShared::CoverSize, 1, 1, TSF_R32F, reinterpret_cast<const uint8*>(Open.GetData()));
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_SingleFloat;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->Filter = TF_Nearest;
		Texture->NeverStream = true;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->LODGroup = TEXTUREGROUP_Pixels2D;
		Texture->PostEditChange();
		WetLookSave(Texture);
		return Texture;
	}

	/** One of the wear's state textures: CoverSize across, never streamed, no mips, overwritten by the game. */
	UTexture2D* WetLookStateTexture(const TCHAR* Name, bool bHeight)
	{
		const FString Folder = WetnessShared::Folder;
		const FString Path = Folder / Name + TEXT(".") + Name;
		if (UTexture2D* Existing = LoadObject<UTexture2D>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Existing;
		}
		UPackage* Package = CreatePackage(*(Folder / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		TArray<uint8> Empty;
		Empty.SetNumZeroed(WetnessShared::CoverSize * WetnessShared::CoverSize * 4);
		Texture->Source.Init(WetnessShared::CoverSize, WetnessShared::CoverSize, 1, 1, bHeight ? TSF_R32F : TSF_BGRA8, Empty.GetData());
		Texture->SRGB = false;
		// Plain B8G8R8A8 (what "vector displacement" means), so the game can write bytes into it.
		Texture->CompressionSettings = bHeight ? TC_SingleFloat : TC_VectorDisplacementmap;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->Filter = bHeight ? TF_Nearest : TF_Bilinear;
		Texture->NeverStream = true;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->LODGroup = bHeight ? TEXTUREGROUP_Pixels2D : TEXTUREGROUP_World;
		Texture->PostEditChange();
		WetLookSave(Texture);
		return Texture;
	}

	/** A stack of scans from tools/wear_textures.py (raw BGRA layers) as a texture array, made again when the file is newer. */
	UTexture2DArray* WetLookScans(const TCHAR* Name, const FString& File, int32 Size, int32 Count, bool bColour)
	{
		const FString Folder = WetnessShared::Folder;
		const FString Path = Folder / Name + TEXT(".") + Name;
		UTexture2DArray* Texture = LoadObject<UTexture2DArray>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		const FString AssetFile = FPackageName::LongPackageNameToFilename(Folder / Name, FPackageName::GetAssetPackageExtension());
		IFileManager& Files = IFileManager::Get();
		if (Texture && (!Files.FileExists(*File) || Files.GetTimeStamp(*File) <= Files.GetTimeStamp(*AssetFile)))
		{
			return Texture;
		}
		TArray64<uint8> Bytes;
		const int64 Wanted = static_cast<int64>(Size) * Size * 4 * Count;
		if (Size <= 0 || Count <= 0 || !FFileHelper::LoadFileToArray(Bytes, *File) || Bytes.Num() != Wanted)
		{
			UE_LOG(LogWetLook, Warning, TEXT("%s is missing or not %d layers of %d; run tools/wear_textures.py"), *File, Count, Size);
			return Texture;
		}
		if (!Texture)
		{
			Texture = NewObject<UTexture2DArray>(CreatePackage(*(Folder / Name)), Name, RF_Public | RF_Standalone);
		}
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Size, Size, Count, 1, TSF_BGRA8, Bytes.GetData());
		Texture->SRGB = bColour;
		Texture->CompressionSettings = TC_BC7;
		Texture->MipGenSettings = TMGS_SimpleAverage;
		Texture->Filter = TF_Trilinear;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		Texture->NeverStream = true;  // read at a mip the shader works out, which streaming can't see
		Texture->LODGroup = TEXTUREGROUP_World;
		Texture->PostEditChange();
		WetLookSave(Texture);
		return Texture;
	}

	/** The wear's textures and code, or nothing (and a warning) when the scans or the shader file are missing. */
	FWetLookWear WetLookMakeWear()
	{
		FWetLookWear Wear;
		const FString Scans = FPaths::ProjectContentDir() / TEXT("ThirdParty/WearTextures");
		FString Text;
		TSharedPtr<FJsonObject> Sizes;
		if (FFileHelper::LoadFileToString(Text, *(Scans / TEXT("wear.json"))))
		{
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Sizes);
		}
		const auto Number = [&Sizes](const TCHAR* Name)
		{
			double Value = 0.0;
			return Sizes.IsValid() && Sizes->TryGetNumberField(Name, Value) ? static_cast<int32>(Value) : 0;
		};
		Wear.Pieces = WetLookStateTexture(WetnessShared::WearPiecesName, false);
		Wear.Ground = WetLookStateTexture(WetnessShared::WearGroundName, false);
		Wear.Height = WetLookStateTexture(WetnessShared::WearHeightName, true);
		Wear.Layers = WetLookScans(WetnessShared::WearLayersName, Scans / TEXT("wear_layers.bin"), Number(TEXT("size")), Number(TEXT("layers")), true);
		Wear.Masks = WetLookScans(WetnessShared::WearMasksName, Scans / TEXT("wear_masks.bin"), Number(TEXT("size")), Number(TEXT("masks")), false);
		Wear.Bumps = WetLookScans(WetnessShared::WearBumpsName, Scans / TEXT("wear_bumps.bin"), Number(TEXT("size")), Number(TEXT("bumps")), false);
		FString Shader;
		const FString ShaderFile = FPaths::GameSourceDir() / TEXT("Rim3DEditor/BaseWearShader.hlsl");
		if (!Wear.Layers || !Wear.Masks || !Wear.Bumps || !FFileHelper::LoadFileToString(Shader, *ShaderFile))
		{
			UE_LOG(LogWetLook, Warning, TEXT("No scans or no %s: bases will not show wear"), *ShaderFile);
			return Wear;
		}
		Shader.ReplaceInline(TEXT("\r"), TEXT(""));
		Wear.Code = FString(WetLookWearMacros) + WetLookWearNormal + Shader;
		return Wear;
	}

	bool WetLookTakesWear(const UMaterial* Material)
	{
		const FString Name = Material->GetOutermost()->GetName();
		for (const TCHAR* Folder : WetLookNoWearFolders)
		{
			if (Name.Contains(Folder))
			{
				return false;
			}
		}
		return true;
	}

	/** The wear's code for one material: the same but for the space its normal is in. */
	FString WetLookWearCodeFor(const UMaterial* Material, const FWetLookWear& Wear)
	{
		return FString(Material->bTangentSpaceNormal ? WetLookWearInTangent : WetLookWearInWorld) + Wear.Code;
	}

	/** The shader's Flat input: 1 a plain surface, 0 a model, -1 a model whose material has its own detail (the grain
	 *  every model shares counts: never two kinds of detail on one thing). */
	float WetLookFlatness(const UMaterial* Material, bool bMicro)
	{
		if (bMicro)
		{
			return -1.0f;
		}
		const FString Name = Material->GetOutermost()->GetName();
		for (const TCHAR* Own : WetLookOwnDetail)
		{
			if (Name.Contains(Own))
			{
				return -1.0f;
			}
		}
		for (const TCHAR* Folder : WetLookFlatFolders)
		{
			if (Name.Contains(Folder))
			{
				return 1.0f;
			}
		}
		return 0.0f;
	}

	enum class EWetLookMode : uint8
	{
		World,  // the weather, masked by roofs
		Worn,   // the wearer's wetness (custom primitive data 12)
	};

	/** A new node in the material, marked as ours (Desc) so a later run can take it out again. */
	UMaterialExpression* WetLookNode(UMaterial* Material, UClass* Class, int32 X, int32 Y)
	{
		UMaterialExpression* Node = UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y);
		Node->Desc = WetLookTag;
		if (auto* Where = Cast<UMaterialExpressionWorldPosition>(Node); Where && Material->GetName().EndsWith(ClothShared::MaterialSuffix))
		{
			// Cloth moves (docs/design/cloth.md): its marks are laid where it hangs, or they would swim over it.
			Where->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		}
		return Node;
	}

	UMaterialExpressionCustom* WetLookCustom(UMaterial* Material, const TCHAR* Description, ECustomMaterialOutputType Output, const TCHAR* Code, int32 X, int32 Y)
	{
		auto* Custom = Cast<UMaterialExpressionCustom>(WetLookNode(Material, UMaterialExpressionCustom::StaticClass(), X, Y));
		Custom->Description = FString(WetLookTag) + Description;
		Custom->OutputType = Output;
		Custom->Code = Code;
		Custom->Inputs.Reset();
		return Custom;
	}

	void WetLookInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, const FExpressionInput& From)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input = From;
	}

	void WetLookInputNode(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(Output, From);
	}

	/** Adds P, N and (for the world) Map and Cover, the inputs every wet-amount node takes. */
	void WetLookPlaceInputs(UMaterial* Material, UMaterialExpressionCustom* Custom, EWetLookMode Mode, UMaterialParameterCollection* Collection, UTexture2D* Cover, int32 Y)
	{
		WetLookInputNode(Custom, TEXT("P"), WetLookNode(Material, UMaterialExpressionWorldPosition::StaticClass(), -1300, Y));
		WetLookInputNode(Custom, TEXT("N"), WetLookNode(Material, UMaterialExpressionVertexNormalWS::StaticClass(), -1300, Y + 60));
		if (Mode != EWetLookMode::World)
		{
			return;
		}
		auto* Map = Cast<UMaterialExpressionCollectionParameter>(WetLookNode(Material, UMaterialExpressionCollectionParameter::StaticClass(), -1300, Y + 120));
		Map->Collection = Collection;
		Map->ParameterName = WetnessShared::CoverMapParam;
		Map->ParameterId = Collection->GetParameterId(WetnessShared::CoverMapParam);
		WetLookInputNode(Custom, TEXT("Map"), Map);
		auto* Tex = Cast<UMaterialExpressionTextureObject>(WetLookNode(Material, UMaterialExpressionTextureObject::StaticClass(), -1300, Y + 180));
		Tex->Texture = Cover;
		Tex->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Cover);
		WetLookInputNode(Custom, TEXT("Cover"), Tex);
	}

	void WetLookTextureInput(UMaterial* Material, UMaterialExpressionCustom* Custom, const TCHAR* Name, UTexture* Texture, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionTextureObject>(WetLookNode(Material, UMaterialExpressionTextureObject::StaticClass(), -1700, Y));
		Node->Texture = Texture;
		Node->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Texture);
		WetLookInputNode(Custom, Name, Node);
	}

	/** The wear of a base (docs/design/base-wear.md): the colour, roughness (output 1), metalness (output 2) and normal
	 *  (output 3) with the detail new builds have and the
	 *  marks of the weather, feet, hands and fire on them. Does nothing on anything but a marked piece of a base. */
	UMaterialExpressionCustom* WetLookWearNode(UMaterial* Material, const FWetLookWear& Wear, UMaterialParameterCollection* Collection,
		UMaterialExpression* Colour, const FExpressionInput& Rough, const FExpressionInput& Metal, const FExpressionInput& Normal, bool bMicro)
	{
		auto* Node = WetLookCustom(Material, TEXT("Wear"), CMOT_Float3, *WetLookWearCodeFor(Material, Wear), -300, -1100);
		WetLookInputNode(Node, TEXT("Base"), Colour);
		WetLookInput(Node, TEXT("Rough"), Rough);
		WetLookInput(Node, TEXT("Metal"), Metal);
		WetLookInput(Node, TEXT("Nrm"), Normal);
		auto* Flat = Cast<UMaterialExpressionConstant>(WetLookNode(Material, UMaterialExpressionConstant::StaticClass(), -1700, -1960));
		Flat->R = WetLookFlatness(Material, bMicro);
		WetLookInputNode(Node, TEXT("Flat"), Flat);
		WetLookInputNode(Node, TEXT("P"), WetLookNode(Material, UMaterialExpressionWorldPosition::StaticClass(), -1700, -1900));
		WetLookInputNode(Node, TEXT("N"), WetLookNode(Material, UMaterialExpressionVertexNormalWS::StaticClass(), -1700, -1840));
		WetLookInputNode(Node, TEXT("Eye"), WetLookNode(Material, UMaterialExpressionCameraPositionWS::StaticClass(), -1700, -1780));
		const TPair<const TCHAR*, FName> Vectors[] = {{TEXT("Map"), WetnessShared::CoverMapParam}, {TEXT("WearMap"), WetnessShared::WearMapParam}};
		int32 Y = -1720;
		for (const TPair<const TCHAR*, FName>& Vector : Vectors)
		{
			auto* Parameter = Cast<UMaterialExpressionCollectionParameter>(WetLookNode(Material, UMaterialExpressionCollectionParameter::StaticClass(), -1700, Y));
			Parameter->Collection = Collection;
			Parameter->ParameterName = Vector.Value;
			Parameter->ParameterId = Collection->GetParameterId(Vector.Value);
			WetLookInputNode(Node, Vector.Key, Parameter);
			Y += 60;
		}
		auto* On = Cast<UMaterialExpressionScalarParameter>(WetLookNode(Material, UMaterialExpressionScalarParameter::StaticClass(), -1700, Y));
		On->ParameterName = TEXT("BasePiece");
		On->DefaultValue = 0.0f;
		On->bUseCustomPrimitiveData = true;
		On->PrimitiveDataIndex = WetnessShared::BasePieceDataIndex;
		WetLookInputNode(Node, TEXT("On"), On);
		WetLookTextureInput(Material, Node, TEXT("Pieces"), Wear.Pieces, Y + 60);
		WetLookTextureInput(Material, Node, TEXT("Ground"), Wear.Ground, Y + 120);
		WetLookTextureInput(Material, Node, TEXT("Height"), Wear.Height, Y + 180);
		WetLookTextureInput(Material, Node, TEXT("Layers"), Wear.Layers, Y + 240);
		WetLookTextureInput(Material, Node, TEXT("Masks"), Wear.Masks, Y + 300);
		WetLookTextureInput(Material, Node, TEXT("Bumps"), Wear.Bumps, Y + 360);
		for (const TCHAR* Name : {TEXT("OutRough"), TEXT("OutMetal")})
		{
			FCustomOutput& Output = Node->AdditionalOutputs.AddDefaulted_GetRef();
			Output.OutputName = Name;
			Output.OutputType = CMOT_Float1;
		}
		FCustomOutput& NormalOutput = Node->AdditionalOutputs.AddDefaulted_GetRef();
		NormalOutput.OutputName = TEXT("OutNormal");
		NormalOutput.OutputType = CMOT_Float3;
		Node->RebuildOutputs();
		return Node;
	}

	bool WetLookAlreadyDone(const UMaterial* Material)
	{
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression.Get());
			if (Custom && Custom->Description.StartsWith(WetLookTag))
			{
				return true;
			}
		}
		return false;
	}

	/** The material's own `Wetness` scalar parameter, if it has one. */
	UMaterialExpressionScalarParameter* WetLookOwnWetness(const UMaterial* Material)
	{
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			UMaterialExpressionScalarParameter* Scalar = Cast<UMaterialExpressionScalarParameter>(Expression.Get());
			if (Scalar && Scalar->ParameterName == WetnessShared::WetnessParam)
			{
				return Scalar;
			}
		}
		return nullptr;
	}

	/**
	 * A material that draws its own wet look (the ground's `Wetness`): everything that read the parameter now reads it
	 * masked by the roofs, so the floor of a roofed room stays dry in the rain.
	 */
	bool WetLookMaskOwnWetness(UMaterial* Material, UMaterialExpressionScalarParameter* Own, UMaterialParameterCollection* Collection, UTexture2D* Cover)
	{
		auto* Masked = WetLookCustom(Material, TEXT("Cover"), CMOT_Float1, WetLookCoverCode, Own->MaterialExpressionEditorX + 250, Own->MaterialExpressionEditorY);
		WetLookInputNode(Masked, TEXT("Wet"), Own);
		WetLookPlaceInputs(Material, Masked, EWetLookMode::World, Collection, Cover, Own->MaterialExpressionEditorY + 100);
		int32 Rewired = 0;
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			if (!Expression || Expression.Get() == Masked)
			{
				continue;
			}
			for (int32 Index = 0;; ++Index)
			{
				FExpressionInput* Input = Expression->GetInput(Index);
				if (!Input)
				{
					break;
				}
				if (Input->Expression == Own)
				{
					Input->Expression = Masked;
					Input->OutputIndex = 0;
					++Rewired;
				}
			}
		}
		return Rewired > 0;
	}

	/** What feeds a material output, or a node with its constant. */
	FExpressionInput WetLookScalarSource(UMaterial* Material, const FScalarMaterialInput& From, float Default, int32 Y)
	{
		if (From.Expression)
		{
			return From;
		}
		auto* Constant = Cast<UMaterialExpressionConstant>(WetLookNode(Material, UMaterialExpressionConstant::StaticClass(), -700, Y));
		Constant->R = From.UseConstant ? From.Constant : Default;
		FExpressionInput In;
		In.Connect(0, Constant);
		return In;
	}

	/** What feeds the normal, or a node with the flat one. */
	FExpressionInput WetLookNormalSource(UMaterial* Material)
	{
		const UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (Data->Normal.Expression)
		{
			return Data->Normal;
		}
		FExpressionInput In;
		if (Material->bTangentSpaceNormal)
		{
			auto* Straight = Cast<UMaterialExpressionConstant3Vector>(WetLookNode(Material, UMaterialExpressionConstant3Vector::StaticClass(), -700, 1300));
			Straight->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
			In.Connect(0, Straight);
		}
		else
		{
			In.Connect(0, WetLookNode(Material, UMaterialExpressionVertexNormalWS::StaticClass(), -700, 1300));
		}
		return In;
	}

	/** Whether a material gets the grain every model shares (docs/design/micro-surfaces.md). */
	bool WetLookTakesMicro(const UMaterial* Material, const MicroSurface::FLibrary& Micro)
	{
		return Micro.IsReady() && !Micro.Leaves(Material->GetOutermost()->GetName());
	}

	/** Puts the grain between the material's own maps and its outputs; null if it has no colour to work on. */
	UMaterialExpressionCustom* WetLookAddMicro(UMaterial* Material, const MicroSurface::FLibrary& Micro, UMaterialParameterCollection* Collection)
	{
		const UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (!Data || !Data->BaseColor.Expression)
		{
			return nullptr;
		}
		const FExpressionInput Rough = WetLookScalarSource(Material, Data->Roughness, 0.5f, 1500);
		const FExpressionInput Metal = WetLookScalarSource(Material, Data->Metallic, 0.0f, 1400);
		const FExpressionInput Normal = WetLookNormalSource(Material);
		return MicroSurface::AddNode(Material, Micro, Collection, Micro.RuleFor(Material->GetOutermost()->GetName()), Material->bUsedWithSkeletalMesh,
			Data->BaseColor, Rough, Metal, Normal);
	}

	/** Darker and glossier by the wet amount: wraps whatever feeds BaseColor and Roughness. */
	bool WetLookWrap(UMaterial* Material, EWetLookMode Mode, UMaterialParameterCollection* Collection, UTexture2D* Cover, const FWetLookWear& Wear,
		const MicroSurface::FLibrary& Micro)
	{
		UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (!Data || !Data->BaseColor.Expression)
		{
			return false;
		}
		// The wet amount.
		auto* Amount = WetLookCustom(Material, TEXT("Amount"), CMOT_Float1, Mode == EWetLookMode::World ? WetLookAmountCode : WetLookWornCode, -700, 1700);
		if (Mode == EWetLookMode::World)
		{
			auto* Wet = Cast<UMaterialExpressionCollectionParameter>(WetLookNode(Material, UMaterialExpressionCollectionParameter::StaticClass(), -1300, 1600));
			Wet->Collection = Collection;
			Wet->ParameterName = WetnessShared::WetnessParam;
			Wet->ParameterId = Collection->GetParameterId(WetnessShared::WetnessParam);
			WetLookInputNode(Amount, TEXT("Wet"), Wet);
			auto* Own = Cast<UMaterialExpressionScalarParameter>(WetLookNode(Material, UMaterialExpressionScalarParameter::StaticClass(), -1300, 1540));
			Own->ParameterName = TEXT("OwnWetness");
			Own->DefaultValue = 0.0f;
			Own->bUseCustomPrimitiveData = true;
			Own->PrimitiveDataIndex = WetnessShared::OwnDataIndex;
			WetLookInputNode(Amount, TEXT("Own"), Own);
		}
		else
		{
			auto* Wet = Cast<UMaterialExpressionScalarParameter>(WetLookNode(Material, UMaterialExpressionScalarParameter::StaticClass(), -1300, 1600));
			Wet->ParameterName = WetnessShared::WetnessParam;
			Wet->DefaultValue = 0.0f;
			Wet->bUseCustomPrimitiveData = true;
			Wet->PrimitiveDataIndex = WetnessShared::WornDataIndex;
			WetLookInputNode(Amount, TEXT("Wet"), Wet);
		}
		WetLookPlaceInputs(Material, Amount, Mode, Collection, Cover, 1700);

		// The colour, roughness and normal as they were, with the grain every model shares on them.
		FExpressionInput BaseIn = Data->BaseColor;
		FExpressionInput RoughIn;
		FExpressionInput NormalIn;
		UMaterialExpressionCustom* Grain = WetLookTakesMicro(Material, Micro) ? WetLookAddMicro(Material, Micro, Collection) : nullptr;
		if (Grain)
		{
			BaseIn = FExpressionInput();
			BaseIn.Connect(0, Grain);
			RoughIn.Connect(1, Grain);
			NormalIn.Connect(2, Grain);
		}
		else
		{
			RoughIn = WetLookScalarSource(Material, Data->Roughness, 0.5f, 1500);
		}

		auto* Colour = WetLookCustom(Material, TEXT("Colour"), CMOT_Float3, WetLookColourCode, -150, -700);
		if (Mode == EWetLookMode::World)
		{
			// Cracks under the wet: a damaged building's colour first, then the water on it.
			auto* Damage = WetLookCustom(Material, TEXT("Damage"), CMOT_Float3, WetLookDamageCode, -450, -900);
			WetLookInput(Damage, TEXT("Base"), BaseIn);
			WetLookInputNode(Damage, TEXT("P"), WetLookNode(Material, UMaterialExpressionWorldPosition::StaticClass(), -900, -900));
			WetLookInputNode(Damage, TEXT("N"), WetLookNode(Material, UMaterialExpressionVertexNormalWS::StaticClass(), -900, -840));
			auto* D = Cast<UMaterialExpressionPerInstanceCustomData>(WetLookNode(Material, UMaterialExpressionPerInstanceCustomData::StaticClass(), -900, -780));
			D->DataIndex = WetnessShared::DamageDataIndex;
			D->ConstDefaultValue = 0.0f;
			WetLookInputNode(Damage, TEXT("D"), D);
			if (Wear.IsReady() && WetLookTakesWear(Material))
			{
				// The marks of age over the cracks and under the wet.
				const FExpressionInput MetalIn = WetLookScalarSource(Material, Data->Metallic, 0.0f, 1400);
				if (!Grain)
				{
					NormalIn = WetLookNormalSource(Material);
				}
				UMaterialExpressionCustom* Worn = WetLookWearNode(Material, Wear, Collection, Damage, RoughIn, MetalIn, NormalIn, Grain != nullptr);
				WetLookInputNode(Colour, TEXT("Base"), Worn);
				RoughIn = FExpressionInput();
				RoughIn.Connect(1, Worn);
				UMaterialEditingLibrary::ConnectMaterialProperty(Worn, TEXT("OutMetal"), MP_Metallic);
				UMaterialEditingLibrary::ConnectMaterialProperty(Worn, TEXT("OutNormal"), MP_Normal);
			}
			else
			{
				WetLookInputNode(Colour, TEXT("Base"), Damage);
				if (Grain)
				{
					UMaterialEditingLibrary::ConnectMaterialProperty(Grain, TEXT("OutNormal"), MP_Normal);
				}
			}
		}
		else
		{
			WetLookInput(Colour, TEXT("Base"), BaseIn);
			if (Grain)
			{
				UMaterialEditingLibrary::ConnectMaterialProperty(Grain, TEXT("OutNormal"), MP_Normal);
			}
		}
		WetLookInput(Colour, TEXT("Rough"), RoughIn);
		WetLookInputNode(Colour, TEXT("A"), Amount);

		auto* Rough = WetLookCustom(Material, TEXT("Roughness"), CMOT_Float1, WetLookRoughCode, -150, 1500);
		WetLookInput(Rough, TEXT("Rough"), RoughIn);
		WetLookInputNode(Rough, TEXT("A"), Amount);

		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		return true;
	}

	UMaterialExpressionCustom* WetLookFind(const UMaterial* Material, const TCHAR* Description)
	{
		const FString Wanted = FString(WetLookTag) + Description;
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression.Get());
			if (Custom && Custom->Description == Wanted)
			{
				return Custom;
			}
		}
		return nullptr;
	}

	const FExpressionInput* WetLookInputOf(const UMaterialExpressionCustom* Custom, const TCHAR* Name)
	{
		for (const FCustomInput& Input : Custom->Inputs)
		{
			if (Input.InputName == Name)
			{
				return &Input.Input;
			}
		}
		return nullptr;
	}

	/** Takes a wrap (WetLookWrap, this or an older run) back out: the base colour and roughness as they were before it. */
	bool WetLookUnwrap(UMaterial* Material)
	{
		UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		UMaterialExpressionCustom* Colour = WetLookFind(Material, TEXT("Colour"));
		if (!Data || !Colour)
		{
			return false;
		}
		const FExpressionInput* Base = WetLookInputOf(Colour, TEXT("Base"));
		const FExpressionInput* Rough = WetLookInputOf(Colour, TEXT("Rough"));
		if (!Base || !Rough)
		{
			return false;
		}
		const FExpressionInput* Metal = nullptr;
		const FExpressionInput* Normal = nullptr;  // absent in the first version of the wear
		if (const UMaterialExpressionCustom* Wear = WetLookFind(Material, TEXT("Wear")); Wear && Base->Expression == Wear)
		{
			Base = WetLookInputOf(Wear, TEXT("Base"));
			Rough = WetLookInputOf(Wear, TEXT("Rough"));
			Metal = WetLookInputOf(Wear, TEXT("Metal"));
			Normal = WetLookInputOf(Wear, TEXT("Nrm"));
			if (!Base || !Rough || !Metal)
			{
				return false;
			}
		}
		const UMaterialExpressionCustom* Damage = WetLookFind(Material, TEXT("Damage"));
		if (Damage && Base->Expression == Damage)
		{
			Base = WetLookInputOf(Damage, TEXT("Base"));
			if (!Base)
			{
				return false;
			}
		}
		if (const UMaterialExpressionCustom* Grain = WetLookFind(Material, TEXT("Micro")); Grain && Base->Expression == Grain)
		{
			Base = WetLookInputOf(Grain, TEXT("Base"));
			Rough = WetLookInputOf(Grain, TEXT("Rough"));
			Normal = WetLookInputOf(Grain, TEXT("Nrm"));
			if (!Base || !Rough || !Normal)
			{
				return false;
			}
		}
		const FExpressionInput OldBase = *Base;
		const FExpressionInput OldRough = *Rough;
		const FExpressionInput OldMetal = Metal ? *Metal : FExpressionInput();
		const FExpressionInput OldNormal = Normal ? *Normal : FExpressionInput();
		if (!OldBase.Expression || !OldRough.Expression)
		{
			// A wrap left behind with nothing on its inputs (its material rebuilt round it, GunArt's M_GunPBR: PC
			// 2026-11-22, this crashed): nothing to put back; WetLookClearLeftovers deals with it.
			return false;
		}
		// Everything the wrap added: its own nodes and the inputs only they used (older runs didn't mark those).
		TSet<UMaterialExpression*> Remove;
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression.Get());
			if (!Custom || !Custom->Description.StartsWith(WetLookTag) || Custom->Description == TEXT("WetLookCover"))
			{
				continue;
			}
			Remove.Add(Custom);
			for (const FCustomInput& Input : Custom->Inputs)
			{
				UMaterialExpression* From = Input.Input.Expression;
				const bool bAdded = From && (From->IsA<UMaterialExpressionWorldPosition>() || From->IsA<UMaterialExpressionVertexNormalWS>() ||
					From->IsA<UMaterialExpressionCollectionParameter>() || From->IsA<UMaterialExpressionTextureObject>() ||
					From->IsA<UMaterialExpressionPerInstanceCustomData>() ||
					(From->IsA<UMaterialExpressionScalarParameter>() && Cast<UMaterialExpressionScalarParameter>(From)->bUseCustomPrimitiveData &&
						Cast<UMaterialExpressionScalarParameter>(From)->PrimitiveDataIndex == WetnessShared::WornDataIndex));
				if (bAdded || (From && From->Desc.StartsWith(WetLookTag)))
				{
					Remove.Add(From);
				}
			}
		}
		// The grain's nodes feed each other (rest pose, its change over a pixel), so they go by their mark.
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			if (Expression && Expression->Desc == MicroSurface::NodeTag)
			{
				Remove.Add(Expression.Get());
			}
		}
		Remove.Remove(OldBase.Expression);
		Remove.Remove(OldRough.Expression);
		Remove.Remove(OldMetal.Expression);
		Remove.Remove(OldNormal.Expression);
		Data->BaseColor.Connect(OldBase.OutputIndex, OldBase.Expression);
		Data->Roughness.Connect(OldRough.OutputIndex, OldRough.Expression);
		if (OldMetal.Expression)
		{
			Data->Metallic.Connect(OldMetal.OutputIndex, OldMetal.Expression);
		}
		if (OldNormal.Expression)
		{
			Data->Normal.Connect(OldNormal.OutputIndex, OldNormal.Expression);
		}
		for (UMaterialExpression* Expression : Remove)
		{
			UMaterialEditingLibrary::DeleteMaterialExpression(Material, Expression);
		}
		return true;
	}

	/** Leftover wrap nodes with nothing of the wrap on the material's base colour (a material its own
	 *  commandlet just built again, like GunArt's M_GunPBR, PC 2026-11-22): the leftovers are deleted so it is wrapped
	 *  afresh. False if the wrap still feeds it (that one needs WetLookUnwrap). */
	bool WetLookClearLeftovers(UMaterial* Material)
	{
		UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (!Data)
		{
			return false;
		}
		const auto Tagged = [](const UMaterialExpression* Expression)
		{
			const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression);
			return (Custom && Custom->Description.StartsWith(WetLookTag)) || (Expression && Expression->Desc.StartsWith(WetLookTag));
		};
		if (Tagged(Data->BaseColor.Expression))
		{
			return false;
		}
		// Built again by a commandlet that gives no metal or no normal of its own (LairHide, PC 2027-01-01): what hangs there is the old wrap's.
		if (Tagged(Data->Roughness.Expression))
		{
			Data->Roughness.Expression = nullptr;
		}
		if (Tagged(Data->Metallic.Expression))
		{
			Data->Metallic.Expression = nullptr;
		}
		if (Tagged(Data->Normal.Expression))
		{
			Data->Normal.Expression = nullptr;
		}
		TArray<UMaterialExpression*> Gone;
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			if (Tagged(Expression.Get()))
			{
				Gone.Add(Expression.Get());
			}
		}
		for (UMaterialExpression* Expression : Gone)
		{
			UMaterialEditingLibrary::DeleteMaterialExpression(Material, Expression);
		}
		UE_LOG(LogWetLook, Display, TEXT("%s: %d leftover wrap nodes cleared, wrapped afresh"), *Material->GetPathName(), Gone.Num());
		return true;
	}

	/** People's own materials (bodies, hair, the cloth they wear) take the wearer's wetness, not the weather's. */
	EWetLookMode WetLookModeFor(const FString& PackageName)
	{
		const FString Asset = FPackageName::GetShortName(PackageName);
		return PackageName.Contains(TEXT("/Clothes/")) || Asset.StartsWith(TEXT("M_Pawn")) ? EWetLookMode::Worn : EWetLookMode::World;
	}

	/** True when the material has the grain it should have (without its layers whatever is there stays). */
	bool WetLookMicroCurrent(const UMaterial* Material, const MicroSurface::FLibrary& Micro)
	{
		if (!Micro.IsReady())
		{
			return true;
		}
		const UMaterialExpressionCustom* Grain = WetLookFind(Material, TEXT("Micro"));
		return WetLookTakesMicro(Material, Micro) ? Grain && Grain->Code == Micro.CodeFor(Material) : Grain == nullptr;
	}

	/** The grain alone, for people's materials that have their own wet look (the MakeHuman clothes and limbs). */
	bool WetLookMicroOnly(UMaterial* Material, const MicroSurface::FLibrary& Micro, UMaterialParameterCollection* Collection)
	{
		UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		if (!Data)
		{
			return false;
		}
		if (const UMaterialExpressionCustom* Old = WetLookFind(Material, TEXT("Micro")); Old && Data->BaseColor.Expression == Old)
		{
			const FExpressionInput Base = *WetLookInputOf(Old, TEXT("Base"));
			const FExpressionInput Rough = *WetLookInputOf(Old, TEXT("Rough"));
			const FExpressionInput Normal = *WetLookInputOf(Old, TEXT("Nrm"));
			Data->BaseColor.Connect(Base.OutputIndex, Base.Expression);
			Data->Roughness.Connect(Rough.OutputIndex, Rough.Expression);
			Data->Normal.Connect(Normal.OutputIndex, Normal.Expression);
		}
		TArray<UMaterialExpression*> Gone;
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			if (Expression && Expression->Desc == MicroSurface::NodeTag)
			{
				Gone.Add(Expression.Get());
			}
		}
		for (UMaterialExpression* Expression : Gone)
		{
			UMaterialEditingLibrary::DeleteMaterialExpression(Material, Expression);
		}
		UMaterialExpressionCustom* Grain = WetLookAddMicro(Material, Micro, Collection);
		if (!Grain)
		{
			return false;
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Grain, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Grain, TEXT("OutRough"), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Grain, TEXT("OutNormal"), MP_Normal);
		return true;
	}

	/** Tells the instances the list names what they are made of (cloth, wood, stone); the rest work it out per pixel. */
	void WetLookMicroInstances(IAssetRegistry& Registry, const MicroSurface::FLibrary& Micro, bool bListOnly, int32& Set, int32& Failed)
	{
		FARFilter Filter;
		Filter.PackagePaths.Add(FName(WetLookGeneratedRoot));
		Filter.bRecursivePaths = true;
		Filter.ClassPaths.Add(UMaterialInstanceConstant::StaticClass()->GetClassPathName());
		TArray<FAssetData> Instances;
		Registry.GetAssets(Filter, Instances);
		int32 Loaded = 0;
		for (const FAssetData& Asset : Instances)
		{
			const FString Name = Asset.PackageName.ToString();
			const MicroSurface::FRule* Rule = Micro.Leaves(Name) ? nullptr : Micro.RuleFor(Name);
			const MicroSurface::FRule* Age = Micro.AgeFor(Name);
			if (!Rule && !Age)
			{
				continue;
			}
			// Each brings its textures along: let go of them now and then.
			if (++Loaded % 100 == 0)
			{
				CollectGarbage(RF_NoFlags);
			}
			UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Asset.GetAsset());
			if (!Instance)
			{
				continue;
			}
			bool bChanged = false;
			TArray<TPair<FName, float>, TInlineAllocator<6>> Wanted;
			if (Rule)
			{
				Wanted.Emplace(MicroSurface::BodyParam, Rule->Body);
				Wanted.Emplace(MicroSurface::BareParam, Rule->Bare);
				Wanted.Emplace(MicroSurface::AmountParam, Rule->Amount);
			}
			if (Age)
			{
				Wanted.Emplace(MicroSurface::WearParam, Age->Wear);
				Wanted.Emplace(MicroSurface::DirtParam, Age->Dirt);
				Wanted.Emplace(MicroSurface::RustParam, Age->Rust);
			}
			for (const TPair<FName, float>& Want : Wanted)
			{
				float Now = 0.0f;
				// False for materials without the grain (glass, glows): nothing to set.
				if (Instance->GetScalarParameterValue(FMaterialParameterInfo(Want.Key), Now) && !FMath::IsNearlyEqual(Now, Want.Value))
				{
					bChanged = true;
					if (!bListOnly)
					{
						Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(Want.Key), Want.Value);
					}
				}
			}
			if (bChanged)
			{
				++Set;
				if (!bListOnly)
				{
					Instance->PostEditChange();
					Failed += WetLookSave(Instance) ? 0 : 1;
				}
			}
		}
	}

	/** True when the wrap only lies about in a material that was built again round it (the lair's film, PC 2027-01-01): nothing
	 *  reads its colour any more, so the material isn't wet at all. */
	bool WetLookLeftBehind(const UMaterial* Material)
	{
		const UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
		const UMaterialExpressionCustom* Colour = WetLookFind(Material, TEXT("Colour"));
		if (!Data || !Colour || Data->BaseColor.Expression == Colour)
		{
			return false;
		}
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			for (int32 I = 0; Expression && Expression->GetInput(I); ++I)
			{
				if (Expression->GetInput(I)->Expression == Colour)
				{
					return false;
				}
			}
		}
		return true;
	}

	/** True when a wrapped material is wrapped as wanted: the right mode, and in the world the damage look and this wear too. */
	bool WetLookWrapCurrent(const UMaterial* Material, EWetLookMode Mode, const FWetLookWear& Wear, const MicroSurface::FLibrary& Micro)
	{
		const UMaterialExpressionCustom* Amount = WetLookFind(Material, TEXT("Amount"));
		if (!Amount)
		{
			return true;  // ground-style (own wetness masked by roofs): nothing to bring up to date
		}
		if (WetLookLeftBehind(Material))
		{
			return false;
		}
		if (!WetLookMicroCurrent(Material, Micro))
		{
			return false;
		}
		const bool bWorn = Amount->Code == WetLookWornCode;
		if (bWorn != (Mode == EWetLookMode::Worn))
		{
			return false;
		}
		if (bWorn)
		{
			return true;
		}
		if (Amount->Code != WetLookAmountCode)
		{
			return false;
		}
		// Without scans whatever wear is there stays.
		const UMaterialExpressionCustom* Worn = WetLookFind(Material, TEXT("Wear"));
		const bool bWearCurrent = !Wear.IsReady() || (WetLookTakesWear(Material) ? Worn && Worn->Code == WetLookWearCodeFor(Material, Wear) : Worn == nullptr);
		return bWearCurrent && WetLookFind(Material, TEXT("Damage")) != nullptr;
	}

	/** M_WetSolid: the engine's VertexColorMaterial made again as our own (a mesh's vertex colours, lit, roughness 0.5),
	 * so the plain colour buildings drawn with it get wet and show damage like the textured ones. */
	UMaterial* WetLookSolidMaterial(bool& bMade)
	{
		bMade = false;
		if (UMaterial* Existing = LoadObject<UMaterial>(nullptr, WetnessShared::SolidPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Existing;
		}
		const FString Folder = WetnessShared::Folder;
		UPackage* Package = CreatePackage(*(Folder / WetnessShared::SolidName));
		UMaterial* Material = NewObject<UMaterial>(Package, WetnessShared::SolidName, RF_Public | RF_Standalone);
		Material->bUsedWithInstancedStaticMeshes = true;
		Material->bUsedWithNanite = true;
		UMaterialExpression* Colour = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVertexColor::StaticClass(), -1000, 0);
		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, TEXT(""), MP_BaseColor);
		bMade = true;
		return Material;
	}

	/** The engine draws a material that reads more than two parameter collections with its plain default one, and says so
	 *  only in a warning in the game's log: every plant was white or black that way. */
	bool WetLookTooManyCollections(const UMaterial* Material)
	{
		TSet<const UMaterialParameterCollection*> Read;
		for (const TObjectPtr<UMaterialExpression>& Expression : Material->GetExpressions())
		{
			if (const auto* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression); Parameter && Parameter->Collection)
			{
				Read.Add(Parameter->Collection.Get());
			}
		}
		return Read.Num() > 2;
	}

	/** -TakeOut: one material as it was before the wet look, for a commandlet that makes another material from it. */
	bool WetLookTakeOut(const FString& PackageName)
	{
		UMaterial* Material = LoadObject<UMaterial>(nullptr, *(PackageName + TEXT(".") + FPackageName::GetShortName(PackageName)), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Material || !WetLookAlreadyDone(Material))
		{
			UE_LOG(LogWetLook, Display, TEXT("%s: %s"), *PackageName, Material ? TEXT("has no wet look to take out") : TEXT("not made yet"));
			return true;
		}
		if (!WetLookUnwrap(Material) && !WetLookClearLeftovers(Material))
		{
			UE_LOG(LogWetLook, Error, TEXT("%s: could not take the wet look out"), *PackageName);
			return false;
		}
		UMaterialEditingLibrary::RecompileMaterial(Material);
		UE_LOG(LogWetLook, Display, TEXT("%s: wet look taken out"), *PackageName);
		return WetLookSave(Material);
	}

	bool WetLookSkipped(const FString& PackageName)
	{
		for (const TCHAR* Folder : WetLookSkipFolders)
		{
			if (PackageName.Contains(Folder))
			{
				return true;
			}
		}
		return false;
	}
}

UWetLookCommandlet::UWetLookCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

bool UWetLookCommandlet::MakeWeather()
{
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	return WetLookCollection(Tools) != nullptr && WetLookCoverTexture() != nullptr;
}

int32 UWetLookCommandlet::Main(const FString& Params)
{
	FString TakeOut;
	if (FParse::Value(*Params, TEXT("TakeOut="), TakeOut))
	{
		return WetLookTakeOut(TakeOut) ? 0 : 1;
	}
	const bool bListOnly = Params.Contains(TEXT("-List"));
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	UMaterialParameterCollection* Collection = WetLookCollection(Tools);
	UTexture2D* Cover = WetLookCoverTexture();
	if (!Collection || !Cover)
	{
		UE_LOG(LogWetLook, Error, TEXT("No MPC_Weather or T_WeatherCover; nothing changed"));
		return 1;
	}

	const FWetLookWear Wear = WetLookMakeWear();
	FString WhyNoMicro;
	const MicroSurface::FLibrary Micro = MicroSurface::Load(WhyNoMicro);
	// The instances' clean-up below must not free it.
	const TStrongObjectPtr<UTexture2DArray> KeepMicro(Micro.Layers);
	if (!Micro.IsReady())
	{
		UE_LOG(LogWetLook, Warning, TEXT("Models get no close-up grain: %s"), *WhyNoMicro);
	}

	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.SearchAllAssets(true);
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(WetLookGeneratedRoot));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(UMaterial::StaticClass()->GetClassPathName());
	TArray<FAssetData> Found;
	Registry.GetAssets(Filter, Found);

	int32 ByWeather = 0;
	int32 ByWearer = 0;
	int32 Masked = 0;
	int32 Skipped = 0;
	int32 Done = 0;
	int32 Redone = 0;
	int32 Failed = 0;
	int32 Grained = 0;
	int32 Named = 0;

	// The plain colour material (in the weather folder, which the scan below leaves alone).
	bool bSolidMade = false;
	if (UMaterial* Solid = bListOnly ? nullptr : WetLookSolidMaterial(bSolidMade))
	{
		const bool bCurrent = !bSolidMade && WetLookAlreadyDone(Solid) && WetLookWrapCurrent(Solid, EWetLookMode::World, Wear, Micro);
		if (!bCurrent)
		{
			if (!bSolidMade && WetLookAlreadyDone(Solid))
			{
				WetLookUnwrap(Solid);
			}
			WetLookWrap(Solid, EWetLookMode::World, Collection, Cover, Wear, Micro);
			UMaterialEditingLibrary::RecompileMaterial(Solid);
			Failed += WetLookSave(Solid) ? 0 : 1;
			UE_LOG(LogWetLook, Display, TEXT("%s: %s, wet by the weather"), WetnessShared::SolidPath, bSolidMade ? TEXT("made") : TEXT("brought up to date"));
		}
	}
	for (const FAssetData& Asset : Found)
	{
		const FString Name = Asset.PackageName.ToString();
		if (Micro.IsReady() && Micro.WornOnly.Contains(FPackageName::GetShortName(Name)))
		{
			UMaterial* Worn = Cast<UMaterial>(Asset.GetAsset());
			if (Worn && !WetLookMicroCurrent(Worn, Micro) && (bListOnly || WetLookMicroOnly(Worn, Micro, Collection)))
			{
				++Grained;
				UE_LOG(LogWetLook, Display, TEXT("%s: close-up grain"), *Name);
				if (!bListOnly)
				{
					UMaterialEditingLibrary::RecompileMaterial(Worn);
					Failed += WetLookSave(Worn) ? 0 : 1;
				}
			}
			continue;
		}
		if (WetLookSkipped(Name))
		{
			// The bodies' skin is made from M_PawnSkin. Made while that wore the grain, it took the grain's colour for its normal:
			// every face dark and blotchy (PR 735, 2026-12-28).
			const UMaterial* Body = Name.Contains(TEXT("/MakeHuman")) ? Cast<UMaterial>(Asset.GetAsset()) : nullptr;
			if (Body && WetLookFind(Body, TEXT("Micro")))
			{
				UE_LOG(LogWetLook, Error, TEXT("%s has the close-up grain in it, which people's skin must not have: run art step makehuman-bodies again"), *Name);
				++Failed;
			}
			++Skipped;
			continue;
		}
		UMaterial* Material = Cast<UMaterial>(Asset.GetAsset());
		if (!Material)
		{
			continue;
		}
		const bool bSurface = Material->MaterialDomain == MD_Surface;
		const bool bSolid = Material->BlendMode == BLEND_Opaque || Material->BlendMode == BLEND_Masked;
		if (!bSurface || !bSolid || Material->GetShadingModels().IsUnlit() || Material->bUseMaterialAttributes)
		{
			++Skipped;
			continue;
		}
		const EWetLookMode Mode = WetLookModeFor(Name);
		if (WetLookAlreadyDone(Material))
		{
			if (WetLookWrapCurrent(Material, Mode, Wear, Micro))
			{
				if (WetLookTooManyCollections(Material))
				{
					UE_LOG(LogWetLook, Error, TEXT("%s reads more than 2 parameter collections: it would be drawn plain"), *Name);
					++Failed;
				}
				++Done;
				continue;
			}
			// Wrapped by an older run, or in the wrong mode (people's materials were once wet by the weather): redone.
			UE_LOG(LogWetLook, Display, TEXT("%s: wrapped before, done again"), *Name);
			if (bListOnly)
			{
				++Redone;
				continue;
			}
			if (!WetLookUnwrap(Material) && !WetLookClearLeftovers(Material))
			{
				UE_LOG(LogWetLook, Warning, TEXT("%s: could not take the old wrap out; left as it was"), *Name);
				++Failed;
				continue;
			}
			++Redone;
		}
		bool bChanged = false;
		const TCHAR* What = TEXT("");
		if (UMaterialExpressionScalarParameter* Own = WetLookOwnWetness(Material))
		{
			if (Own->bUseCustomPrimitiveData)
			{
				++Skipped;  // already wet by its wearer (the MakeHuman bodies, wherever they live)
				continue;
			}
			What = TEXT("own wetness masked by roofs");
			bChanged = bListOnly || WetLookMaskOwnWetness(Material, Own, Collection, Cover);
			Masked += bChanged ? 1 : 0;
		}
		else
		{
			What = Mode == EWetLookMode::Worn ? TEXT("wet by its wearer") : TEXT("wet by the weather");
			bChanged = bListOnly ? Material->GetEditorOnlyData()->BaseColor.Expression != nullptr : WetLookWrap(Material, Mode, Collection, Cover, Wear, Micro);
			(Mode == EWetLookMode::Worn ? ByWearer : ByWeather) += bChanged ? 1 : 0;
		}
		if (!bChanged)
		{
			++Skipped;
			continue;
		}
		UE_LOG(LogWetLook, Display, TEXT("%s: %s"), *Name, What);
		if (bListOnly)
		{
			continue;
		}
		if (WetLookTooManyCollections(Material))
		{
			UE_LOG(LogWetLook, Error, TEXT("%s reads more than 2 parameter collections: it would be drawn plain"), *Name);
			++Failed;
		}
		UMaterialEditingLibrary::RecompileMaterial(Material);
		if (!WetLookSave(Material))
		{
			++Failed;
		}
	}
	if (Micro.IsReady())
	{
		WetLookMicroInstances(Registry, Micro, bListOnly, Named, Failed);
		UE_LOG(LogWetLook, Display, TEXT("Close-up grain: %d worn materials, %d instances told what they are made of"), Grained, Named);
	}
	UE_LOG(LogWetLook, Display, TEXT("WetLook%s: %d by the weather, %d by the wearer, %d redone, %d ground-style masked, %d done before, %d skipped, %d failed"),
		bListOnly ? TEXT(" (list only)") : TEXT(""), ByWeather, ByWearer, Redone, Masked, Done, Skipped, Failed);
	return Failed == 0 ? 0 : 1;
}
