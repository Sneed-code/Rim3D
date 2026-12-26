#include "GunArtCommandlet.h"

#include "PropMaterials.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "HAL/FileManager.h"
#include "Math/RotationMatrix.h"
#include "StaticMeshResources.h"
#include "Engine/Texture2D.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxStaticMeshImportData.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "IAssetTools.h"
#include "LampArt.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionLinearInterpolate.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshCompiler.h"
#include "TextureCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogGunArt, Log, All);

namespace
{
	const TCHAR* const GunArtRoot = TEXT("/Game/Rim3D/Generated/Guns");
	/** Where the "vehicles" of a list go (assets/shuttle.json, docs/design/shuttle-draw.md). */
	const TCHAR* const GunArtVehicleRoot = TEXT("/Game/Rim3D/Generated/Vehicles");
	// Buildings and items with a Codex model (assets/codex_art.json): one combined mesh each, SM_<name>, named by the def's visual.mesh.
	const TCHAR* const GunArtBuildingRoot = TEXT("/Game/Rim3D/Generated/Buildings");

	bool GunArtSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogGunArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	void GunArtConnect(UMaterialExpression* From, const TCHAR* FromPin, UMaterialExpression* To, const TCHAR* ToPin)
	{
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(From, FromPin, To, ToPin))
		{
			UE_LOG(LogGunArt, Error, TEXT("Could not connect %s to %s pin '%s'"), *From->GetName(), *To->GetName(), ToPin);
		}
	}

	void GunArtConnectProperty(UMaterialExpression* From, const TCHAR* FromPin, EMaterialProperty Property)
	{
		if (!UMaterialEditingLibrary::ConnectMaterialProperty(From, FromPin, Property))
		{
			UE_LOG(LogGunArt, Error, TEXT("Could not connect %s to a material output"), *From->GetName());
		}
	}

	template <typename T>
	T* GunArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	/** An engine texture by its full path ("/Engine/EngineResources/WhiteSquareTexture"). */
	UTexture2D* GunArtDefaultTexture(const TCHAR* Path)
	{
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("%s.%s"), Path, *FPaths::GetBaseFilename(Path)));
		if (!Texture)
		{
			UE_LOG(LogGunArt, Error, TEXT("No engine texture %s"), Path);
		}
		return Texture;
	}

	/** A 4x4 grey mask texture (linear, TC_Masks) for the master's mask defaults: the engine's squares are sRGB colour
	 *  textures, which a Masks sampler refuses. */
	UTexture2D* GunArtMaskTexture(const TCHAR* Name, uint8 Value)
	{
		const FString PackageName = FString(GunArtRoot) / Name;
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *(PackageName + TEXT(".") + Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Texture)
		{
			UPackage* Package = CreatePackage(*PackageName);
			Texture = NewObject<UTexture2D>(Package, Name, RF_Public | RF_Standalone);
		}
		constexpr int32 Size = 4;
		TArray<uint8> Pixels;
		Pixels.Init(Value, Size * Size * 4);
		for (int32 i = 3; i < Pixels.Num(); i += 4)
		{
			Pixels[i] = 255;
		}
		Texture->Source.Init(Size, Size, 1, 1, TSF_BGRA8, Pixels.GetData());
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_Masks;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->PostEditChange();
		GunArtSave(Texture);
		return Texture;
	}

	/** M_GunPBR: base colour x tint, normal, roughness and metallic from their maps or from an ORM map (UseORM 1). */
	UMaterial* GunArtMaster(IAssetTools& Tools)
	{
		const FString Path = FString(GunArtRoot) / TEXT("M_GunPBR");
		// Built again on every run (an older one is emptied), so a fix here reaches the saved material.
		UMaterial* Material = LoadObject<UMaterial>(nullptr, *(Path + TEXT(".M_GunPBR")), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Material)
		{
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
			// Anything it left (WetLook's wrap nodes were left on M_GunPBR, PC 2026-11-22) goes too, one at a time.
			for (int32 Left = Material->GetExpressions().Num(); Left > 0 && Material->GetExpressions().Num() > 0; --Left)
			{
				UMaterialEditingLibrary::DeleteMaterialExpression(Material, Material->GetExpressions().Last().Get());
			}
		}
		else
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_GunPBR"), GunArtRoot, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (!Material)
		{
			return nullptr;
		}
		// Buildings and items drawn with these maps go through instanced meshes (BuildingSubsystem); set it here so a
		// packaged game has the shader permutation (the editor would add it on first use).
		Material->bUsedWithInstancedStaticMeshes = true;
		const auto Sample = [Material](const TCHAR* Name, int32 Y, UTexture2D* Default, EMaterialSamplerType Type)
		{
			auto* Node = GunArtNode<UMaterialExpressionTextureSampleParameter2D>(Material, -900, Y);
			Node->ParameterName = Name;
			Node->Texture = Default;
			Node->SamplerType = Type;
			return Node;
		};
		// The grey maps are imported as masks (TC_Masks, linear), so their samplers are Masks, with mask defaults.
		auto* Base = Sample(TEXT("BaseColorMap"), -400, GunArtDefaultTexture(TEXT("/Engine/EngineResources/WhiteSquareTexture")), SAMPLERTYPE_Color);
		auto* Normal = Sample(TEXT("NormalMap"), -100, GunArtDefaultTexture(TEXT("/Engine/EngineMaterials/DefaultNormal")), SAMPLERTYPE_Normal);
		auto* Rough = Sample(TEXT("RoughnessMap"), 200, GunArtMaskTexture(TEXT("T_GunMaskWhite"), 255), SAMPLERTYPE_Masks);
		auto* Metal = Sample(TEXT("MetallicMap"), 500, GunArtMaskTexture(TEXT("T_GunMaskBlack"), 0), SAMPLERTYPE_Masks);
		auto* Orm = Sample(TEXT("ORMMap"), 800, GunArtMaskTexture(TEXT("T_GunMaskWhite"), 255), SAMPLERTYPE_Masks);
		// Glow (lit panels, screens, nozzle rings): the emissive map times EmissiveStrength, 0 unless a model has one.
		auto* Glow = Sample(TEXT("EmissiveMap"), 1400, GunArtDefaultTexture(TEXT("/Engine/EngineResources/Black")), SAMPLERTYPE_Color);
		auto* GlowStrength = GunArtNode<UMaterialExpressionScalarParameter>(Material, -600, 1500);
		GlowStrength->ParameterName = TEXT("EmissiveStrength");
		GlowStrength->DefaultValue = 0.0f;
		auto* GlowOut = GunArtNode<UMaterialExpressionMultiply>(Material, -200, 1450);
		GunArtConnect(Glow, TEXT("RGB"), GlowOut, TEXT("A"));
		GunArtConnect(GlowStrength, TEXT(""), GlowOut, TEXT("B"));
		auto* UseOrm = GunArtNode<UMaterialExpressionScalarParameter>(Material, -600, 1100);
		UseOrm->ParameterName = TEXT("UseORM");
		UseOrm->DefaultValue = 0.0f;
		auto* RoughScale = GunArtNode<UMaterialExpressionScalarParameter>(Material, -300, 1100);
		RoughScale->ParameterName = TEXT("RoughnessScale");
		RoughScale->DefaultValue = 1.0f;

		const auto Channel = [Material](UMaterialExpression* From, bool R, bool G, bool B, int32 Y)
		{
			auto* Mask = GunArtNode<UMaterialExpressionComponentMask>(Material, -600, Y);
			Mask->R = R;
			Mask->G = G;
			Mask->B = B;
			Mask->A = false;
			GunArtConnect(From, TEXT("RGB"), Mask, TEXT(""));
			return Mask;
		};
		auto* RoughR = Channel(Rough, true, false, false, 200);
		auto* MetalR = Channel(Metal, true, false, false, 500);
		auto* OrmG = Channel(Orm, false, true, false, 800);
		auto* OrmB = Channel(Orm, false, false, true, 900);
		auto* OrmR = Channel(Orm, true, false, false, 1000);

		auto* RoughPick = GunArtNode<UMaterialExpressionLinearInterpolate>(Material, -400, 250);
		GunArtConnect(RoughR, TEXT(""), RoughPick, TEXT("A"));
		GunArtConnect(OrmG, TEXT(""), RoughPick, TEXT("B"));
		GunArtConnect(UseOrm, TEXT(""), RoughPick, TEXT("Alpha"));
		auto* RoughOut = GunArtNode<UMaterialExpressionMultiply>(Material, -200, 250);
		GunArtConnect(RoughPick, TEXT(""), RoughOut, TEXT("A"));
		GunArtConnect(RoughScale, TEXT(""), RoughOut, TEXT("B"));
		auto* MetalPick = GunArtNode<UMaterialExpressionLinearInterpolate>(Material, -400, 550);
		GunArtConnect(MetalR, TEXT(""), MetalPick, TEXT("A"));
		GunArtConnect(OrmB, TEXT(""), MetalPick, TEXT("B"));
		GunArtConnect(UseOrm, TEXT(""), MetalPick, TEXT("Alpha"));
		auto* One = GunArtNode<UMaterialExpressionScalarParameter>(Material, -600, 1200);
		One->ParameterName = TEXT("NoAO");
		One->DefaultValue = 1.0f;
		auto* AoPick = GunArtNode<UMaterialExpressionLinearInterpolate>(Material, -400, 950);
		GunArtConnect(One, TEXT(""), AoPick, TEXT("A"));
		GunArtConnect(OrmR, TEXT(""), AoPick, TEXT("B"));
		GunArtConnect(UseOrm, TEXT(""), AoPick, TEXT("Alpha"));

		// The model's vertex colours, only where VertexTint is 1 (codex_art.json "vertexTint"): other models carry stray ones.
		auto* NoTint = GunArtNode<UMaterialExpressionScalarParameter>(Material, -900, -600);
		NoTint->ParameterName = TEXT("NoVertexTint");
		NoTint->DefaultValue = 1.0f;
		auto* VertexTint = GunArtNode<UMaterialExpressionScalarParameter>(Material, -900, -520);
		VertexTint->ParameterName = TEXT("VertexTint");
		VertexTint->DefaultValue = 0.0f;
		auto* VertexPick = GunArtNode<UMaterialExpressionLinearInterpolate>(Material, -600, -600);
		GunArtConnect(NoTint, TEXT(""), VertexPick, TEXT("A"));
		GunArtConnect(GunArtNode<UMaterialExpressionVertexColor>(Material, -900, -700), TEXT(""), VertexPick, TEXT("B"));
		GunArtConnect(VertexTint, TEXT(""), VertexPick, TEXT("Alpha"));
		auto* Tinted = GunArtNode<UMaterialExpressionMultiply>(Material, -400, -500);
		GunArtConnect(Base, TEXT("RGB"), Tinted, TEXT("A"));
		GunArtConnect(VertexPick, TEXT(""), Tinted, TEXT("B"));

		GunArtConnectProperty(Tinted, TEXT(""), MP_BaseColor);
		GunArtConnectProperty(Normal, TEXT("RGB"), MP_Normal);
		GunArtConnectProperty(RoughOut, TEXT(""), MP_Roughness);
		GunArtConnectProperty(MetalPick, TEXT(""), MP_Metallic);
		GunArtConnectProperty(AoPick, TEXT(""), MP_AmbientOcclusion);
		GunArtConnectProperty(GlowOut, TEXT(""), MP_EmissiveColor);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		GunArtSave(Material);
		return Material;
	}

	/** M_GunGlow (batch 17, docs/design/codex-models.md "Bullets in flight"): the light of a projectile model's `<Name>_Glow`
	 *  slot, a tracer streak or a plasma bolt: unlit, additive, two-sided, EmissiveMap x GlowStrength through the inverse of
	 *  the camera's exposure, so it reads as bright light at noon and at night alike and black in the map is see-through. */
	UMaterial* GunArtGlowMaster(IAssetTools& Tools)
	{
		const FString Path = FString(GunArtRoot) / TEXT("M_GunGlow");
		UMaterial* Material = LoadObject<UMaterial>(nullptr, *(Path + TEXT(".M_GunGlow")), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (Material)
		{
			UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
		}
		else
		{
			Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_GunGlow"), GunArtRoot, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		}
		if (!Material)
		{
			return nullptr;
		}
		Material->SetShadingModel(MSM_Unlit);
		Material->BlendMode = BLEND_Additive;
		Material->TwoSided = true;
		Material->bUsedWithInstancedStaticMeshes = true;
		auto* Glow = GunArtNode<UMaterialExpressionTextureSampleParameter2D>(Material, -900, 0);
		Glow->ParameterName = TEXT("EmissiveMap");
		Glow->Texture = GunArtDefaultTexture(TEXT("/Engine/EngineResources/Black"));
		Glow->SamplerType = SAMPLERTYPE_Color;
		auto* Strength = GunArtNode<UMaterialExpressionScalarParameter>(Material, -900, 300);
		Strength->ParameterName = TEXT("GlowStrength");
		Strength->DefaultValue = 2.0f;
		auto* Scaled = GunArtNode<UMaterialExpressionMultiply>(Material, -550, 100);
		GunArtConnect(Glow, TEXT("RGB"), Scaled, TEXT("A"));
		GunArtConnect(Strength, TEXT(""), Scaled, TEXT("B"));
		auto* Unexposed = GunArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, -300, 100);
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Scaled, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Scaled, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Scaled);
		}
		GunArtConnectProperty(Unexposed, TEXT(""), MP_EmissiveColor);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		GunArtSave(Material);
		return Material;
	}

	FString GunArtResolve(const FString& File)
	{
		if (FPaths::IsRelative(File))
		{
			return FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), File));
		}
		return File;
	}

	UTexture2D* GunArtTexture(IAssetTools& Tools, const FString& File, const FString& Dest, bool bNormal, bool bLinear)
	{
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogGunArt, Error, TEXT("No texture %s"), *File);
			return nullptr;
		}
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = Dest;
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
				}
				else if (bLinear)
				{
					Texture->CompressionSettings = TC_Masks;
					Texture->SRGB = false;
				}
				Texture->PostEditChange();
				GunArtSave(Texture);
				return Texture;
			}
		}
		UE_LOG(LogGunArt, Error, TEXT("Texture %s did not import"), *File);
		return nullptr;
	}
}

UGunArtCommandlet::UGunArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UGunArtCommandlet::Main(const FString& Params)
{
	FString Text;
	// -List=assets/shuttle.json reads another list (relative to the repo); its "guns" and "vehicles" are both imported.
	FString ListName = TEXT("assets/guns.json");
	FParse::Value(*Params, TEXT("List="), ListName);
	const FString ListFile = GunArtResolve(ListName);
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *ListFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogGunArt, Error, TEXT("Cannot read %s"), *ListFile);
		return 1;
	}
	FString Only;
	FParse::Value(*Params, TEXT("Guns="), Only, /*bShouldStopOnSeparator=*/ false);
	TArray<FString> OnlyNames;
	Only.ParseIntoArray(OnlyNames, TEXT(","));

	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	UMaterial* Master = GunArtMaster(Tools);
	UMaterial* GlowMaster = GunArtGlowMaster(Tools);
	// The only objects kept from one model to the next: the memory clean-up below must not free them.
	const TStrongObjectPtr<UMaterial> KeepMaster(Master);
	const TStrongObjectPtr<UMaterial> KeepGlowMaster(GlowMaster);
	// Furniture, machines and litter get their own masters: scanned wear, glass, mesh, liquid (docs/design/prop-surfaces.md).
	// Without the wear sheets (tools/prop_detail.py) they are drawn with M_GunPBR as before.
	TArray<TStrongObjectPtr<UMaterial>> PropMasters;
	if (Root->HasField(TEXT("buildings")))
	{
		PropMaterials::FTextures Tex;
		Tex.White = GunArtDefaultTexture(TEXT("/Engine/EngineResources/WhiteSquareTexture"));
		Tex.Black = GunArtDefaultTexture(TEXT("/Engine/EngineResources/Black"));
		Tex.FlatNormal = GunArtDefaultTexture(TEXT("/Engine/EngineMaterials/DefaultNormal"));
		Tex.MaskWhite = GunArtMaskTexture(TEXT("T_GunMaskWhite"), 255);
		Tex.Wear = GunArtTexture(Tools, GunArtResolve(TEXT("assets/raw/prop_detail/T_PropWear.png")), GunArtRoot, false, true);
		Tex.Grain = GunArtTexture(Tools, GunArtResolve(TEXT("assets/raw/prop_detail/T_PropGrain.png")), GunArtRoot, false, true);
		for (int32 Look = 0; Look < static_cast<int32>(PropMaterials::ELook::Count); ++Look)
		{
			UMaterial* Prop = PropMaterials::Make(Tools, GunArtRoot, static_cast<PropMaterials::ELook>(Look), Tex);
			if (Prop)
			{
				GunArtSave(Prop);
			}
			PropMasters.Emplace(Prop);
		}
	}
	int32 ModelsDone = 0;
	int32 Failed = Master ? 0 : 1;
	TArray<TPair<TSharedPtr<FJsonValue>, const TCHAR*>> Entries;
	for (const TPair<const TCHAR*, const TCHAR*> Section : {TPair<const TCHAR*, const TCHAR*>(TEXT("guns"), GunArtRoot), TPair<const TCHAR*, const TCHAR*>(TEXT("melee"), GunArtRoot), TPair<const TCHAR*, const TCHAR*>(TEXT("vehicles"), GunArtVehicleRoot), TPair<const TCHAR*, const TCHAR*>(TEXT("buildings"), GunArtBuildingRoot)})
	{
		const TArray<TSharedPtr<FJsonValue>>* Array = nullptr;
		if (Root->TryGetArrayField(Section.Key, Array))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Array)
			{
				Entries.Emplace(Value, Section.Value);
			}
		}
	}
	for (const TPair<TSharedPtr<FJsonValue>, const TCHAR*>& ListEntry : Entries)
	{
		const TSharedPtr<FJsonValue>& Value = ListEntry.Key;
		const TSharedPtr<FJsonObject> Gun = Value->AsObject();
		const TSharedPtr<FJsonObject>* ArtPtr = nullptr;
		if (!Gun.IsValid() || !Gun->TryGetObjectField(TEXT("art"), ArtPtr))
		{
			continue;
		}
		const TSharedPtr<FJsonObject> Art = *ArtPtr;
		const FString Name = Art->GetStringField(TEXT("name"));
		if (!OnlyNames.IsEmpty() && !OnlyNames.Contains(Name))
		{
			continue;
		}
		const FString File = GunArtResolve(Art->GetStringField(TEXT("fbx")));
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogGunArt, Warning, TEXT("%s: %s is not there (download it first, docs/design/gun-range.md); skipped"), *Name, *File);
			continue;
		}
		// Every 20 models, free the saved ones (a full codex-art run held all 700 and filled the PC's memory, 2026-12-19).
		// RF_NoFlags, because the editor's usual keep flags would keep every saved asset.
		if (ModelsDone > 0 && ModelsDone % 20 == 0)
		{
			FTextureCompilingManager::Get().FinishAllCompilation();
			FStaticMeshCompilingManager::Get().FinishAllCompilation();
			CollectGarbage(RF_NoFlags);
		}
		++ModelsDone;
		const FString Dest = FString(ListEntry.Value) / Name;
		if (FString(ListEntry.Value) == GunArtBuildingRoot || (Art->HasField(TEXT("clean")) && Art->GetBoolField(TEXT("clean"))))
		{
			// Start clean so the combined mesh can be renamed to SM_<name> again (it imports as <file name>).
			IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(Dest), false, true);
		}

		// The model: every object its own static mesh, no collision, its materials made but replaced below.
		UFbxImportUI* Options = NewObject<UFbxImportUI>();
		Options->bImportMesh = true;
		Options->bImportAsSkeletal = false;
		Options->bImportAnimations = false;
		Options->bImportMaterials = true;
		Options->bImportTextures = true;
		Options->bAutomatedImportShouldDetectType = false;
		Options->MeshTypeToImport = FBXIT_StaticMesh;
		Options->StaticMeshImportData->bCombineMeshes = Art->HasField(TEXT("combine")) ? Art->GetBoolField(TEXT("combine")) : false;
		Options->StaticMeshImportData->bAutoGenerateCollision = false;
		Options->StaticMeshImportData->bGenerateLightmapUVs = false;
		Options->StaticMeshImportData->ImportUniformScale = Art->HasField(TEXT("scale")) ? static_cast<float>(Art->GetNumberField(TEXT("scale"))) : 1.0f;
		// "importRotation" [pitch, yaw, roll] and "importOffset" [x, y, z] cm (applied after the rotation) put a model into the
		// frame the game draws it in. "autoOrient": the longest side becomes +X with the far end (the tip, away from the grip
		// at the origin) forward and the second longest +Z (a blade's edge), checked after a first import.
		const auto ArtVec = [&Art](const TCHAR* Key, FVector& Out)
		{
			const TArray<TSharedPtr<FJsonValue>>* V = nullptr;
			if (Art->TryGetArrayField(Key, V) && V->Num() == 3)
			{
				Out = FVector((*V)[0]->AsNumber(), (*V)[1]->AsNumber(), (*V)[2]->AsNumber());
				return true;
			}
			return false;
		};
		FVector RotationIn = FVector::ZeroVector;
		FVector OffsetIn = FVector::ZeroVector;
		ArtVec(TEXT("importRotation"), RotationIn);
		ArtVec(TEXT("importOffset"), OffsetIn);
		Options->StaticMeshImportData->ImportRotation = FRotator(RotationIn.X, RotationIn.Y, RotationIn.Z);
		Options->StaticMeshImportData->ImportTranslation = OffsetIn;
		TArray<UStaticMesh*> Meshes;
		int32 BodyMeshes = 0;  // the meshes of the main file; the "partFbx" files' meshes come after them in Meshes
		const auto RunImport = [&]()
		{
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = File;
			Task->DestinationPath = Dest;
			Task->bAutomated = true;
			Task->bReplaceExisting = true;
			Task->bSave = true;
			Task->Options = Options;
			// "partFbx": parts written to files of their own (the bows' String and Arrow, which one file's import joined
			// into the body), each imported whole into the same folder; the mesh is named after its file.
			TArray<UAssetImportTask*> Tasks = {Task};
			const TArray<TSharedPtr<FJsonValue>>* PartFiles = nullptr;
			if (Art->TryGetArrayField(TEXT("partFbx"), PartFiles))
			{
				for (const TSharedPtr<FJsonValue>& PartFile : *PartFiles)
				{
					const FString PartPath = GunArtResolve(PartFile->AsString());
					if (!FPaths::FileExists(PartPath))
					{
						UE_LOG(LogGunArt, Warning, TEXT("%s: part file %s is not there"), *Name, *PartPath);
						continue;
					}
					UAssetImportTask* PartTask = NewObject<UAssetImportTask>();
					PartTask->Filename = PartPath;
					PartTask->DestinationPath = Dest;
					PartTask->bAutomated = true;
					PartTask->bReplaceExisting = true;
					PartTask->bSave = true;
					PartTask->Options = Options;
					Tasks.Add(PartTask);
				}
			}
			Tools.ImportAssetTasks(Tasks);
			Meshes.Reset();
			BodyMeshes = 0;
			for (UAssetImportTask* Done : Tasks)
			{
				for (UObject* Object : Done->GetObjects())
				{
					if (UStaticMesh* Mesh = Cast<UStaticMesh>(Object))
					{
						Meshes.Add(Mesh);
					}
				}
				if (Done == Tasks[0])
				{
					BodyMeshes = Meshes.Num();
				}
			}
		};
		RunImport();
		if (Meshes.Num() == 1 && Art->HasField(TEXT("autoOrient")) && Art->GetBoolField(TEXT("autoOrient")))
		{
			// Measured with no offset: undo it from the bounds (the rotation is redone from scratch below).
			const FBox Box = Meshes[0]->GetBoundingBox().ShiftBy(-OffsetIn);
			const FVector Size = Box.GetSize();
			int32 Long = 0;
			for (int32 Axis = 1; Axis < 3; ++Axis)
			{
				Long = Size[Axis] > Size[Long] ? Axis : Long;
			}
			int32 Second = Long == 0 ? 1 : 0;
			for (int32 Axis = 0; Axis < 3; ++Axis)
			{
				Second = Axis != Long && Size[Axis] > Size[Second] ? Axis : Second;
			}
			const auto AxisDir = [&Box](int32 Axis)
			{
				FVector Dir = FVector::ZeroVector;
				Dir[Axis] = FMath::Abs(Box.Max[Axis]) >= FMath::Abs(Box.Min[Axis]) ? 1.0 : -1.0;
				return Dir;
			};
			const FVector SrcX = AxisDir(Long);
			const FVector SrcZ = AxisDir(Second);
			// Rotation taking the model's tip direction to +X and its edge direction to +Z, on top of the one given.
			const FQuat Fix = FRotationMatrix::MakeFromXZ(SrcX, SrcZ).ToQuat().Inverse();
			if (!Fix.Equals(FQuat::Identity, 1e-3))
			{
				const FQuat Total = Fix * Options->StaticMeshImportData->ImportRotation.Quaternion();
				Options->StaticMeshImportData->ImportRotation = Total.Rotator();
				UE_LOG(LogGunArt, Display, TEXT("%s: turned to the game's frame (long side was %s, edge %s): import rotation %s"), *Name,
					*SrcX.ToString(), *SrcZ.ToString(), *Total.Rotator().ToString());
				RunImport();
			}
		}
		for (const UStaticMesh* Mesh : Meshes)
		{
			const FBox Box = Mesh->GetBoundingBox();
			UE_LOG(LogGunArt, Display, TEXT("%s: %s bounds %s .. %s cm"), *Name, *Mesh->GetName(), *Box.Min.ToString(), *Box.Max.ToString());
		}
		if (Meshes.IsEmpty())
		{
			UE_LOG(LogGunArt, Error, TEXT("%s: no static mesh came out of %s"), *Name, *File);
			++Failed;
			continue;
		}

		// Its material: M_GunPBR with the listed maps (none listed: the FBX's own materials stay). "meshTextures" gives
		// meshes whose name has a piece in it their own maps (a separate magazine with its own texture set).
		// "sharedMaterialDir" (the vehicle workshop kit): its slots' textures and instances live once in that folder and are
		// shared by every piece naming the same material, made the first time this run meets them.
		FString MatDest = Dest;
		const auto MakeInstance = [&](const TSharedPtr<FJsonObject>& Tex, const FString& MiName, UMaterial* Parent) -> UMaterialInstanceConstant*
		{
			UMaterialInstanceConstant* Instance = LoadObject<UMaterialInstanceConstant>(nullptr, *(MatDest / MiName + TEXT(".") + MiName), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Instance)
			{
				UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
				Factory->InitialParent = Parent;
				Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(MiName, MatDest, UMaterialInstanceConstant::StaticClass(), Factory));
			}
			if (!Instance)
			{
				return nullptr;
			}
			Instance->SetParentEditorOnly(Parent);
			const bool bFlipGreen = Tex->HasField(TEXT("normalOpenGL")) && Tex->GetBoolField(TEXT("normalOpenGL"));
			const auto Map = [&](const TCHAR* Key, const TCHAR* Param, bool bNormal, bool bLinear)
			{
				FString Path;
				if (Tex->TryGetStringField(Key, Path))
				{
					if (UTexture2D* Texture = GunArtTexture(Tools, GunArtResolve(Path), MatDest, bNormal, bLinear))
					{
						if (bNormal && bFlipGreen && !Texture->bFlipGreenChannel)
						{
							Texture->bFlipGreenChannel = true;
							Texture->PostEditChange();
							GunArtSave(Texture);
						}
						Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(Param), Texture);
						return true;
					}
				}
				return false;
			};
			Map(TEXT("baseColor"), TEXT("BaseColorMap"), false, false);
			Map(TEXT("normal"), TEXT("NormalMap"), true, false);
			Map(TEXT("roughness"), TEXT("RoughnessMap"), false, true);
			Map(TEXT("metallic"), TEXT("MetallicMap"), false, true);
			if (Map(TEXT("emissive"), TEXT("EmissiveMap"), false, false))
			{
				const float Strength = Tex->HasField(TEXT("emissiveStrength")) ? static_cast<float>(Tex->GetNumberField(TEXT("emissiveStrength"))) : 1.0f;
				Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EmissiveStrength")), Strength);
			}
			if (Map(TEXT("orm"), TEXT("ORMMap"), false, true))
			{
				Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseORM")), 1.0f);
			}
			// "vertexTint": "FT_N_": slots with this in their name are multiplied by the model's vertex colours.
			FString TintSlots;
			const bool bTint = Art->TryGetStringField(TEXT("vertexTint"), TintSlots) && !TintSlots.IsEmpty() && MiName.Contains(TintSlots, ESearchCase::CaseSensitive);
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("VertexTint")), bTint ? 1.0f : 0.0f);
			Instance->PostEditChange();
			GunArtSave(Instance);
			return Instance;
		};
		const auto ApplyInstance = [](UStaticMesh* Mesh, UMaterialInstanceConstant* Instance)
		{
			for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
			{
				Mesh->SetMaterial(Slot, Instance);
			}
		};
		const TSharedPtr<FJsonObject>* TexPtr = nullptr;
		if (Master && Art->TryGetObjectField(TEXT("textures"), TexPtr))
		{
			if (UMaterialInstanceConstant* Instance = MakeInstance(*TexPtr, TEXT("MI_") + Name, Master))
			{
				for (UStaticMesh* Mesh : Meshes)
				{
					ApplyInstance(Mesh, Instance);
				}
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* MeshTex = nullptr;
		if (Master && Art->TryGetArrayField(TEXT("meshTextures"), MeshTex))
		{
			for (const TSharedPtr<FJsonValue>& Entry : *MeshTex)
			{
				const TSharedPtr<FJsonObject> E = Entry->AsObject();
				const TSharedPtr<FJsonObject>* SetPtr = nullptr;
				FString Match;
				if (!E.IsValid() || !E->TryGetStringField(TEXT("match"), Match) || !E->TryGetObjectField(TEXT("textures"), SetPtr))
				{
					continue;
				}
				if (UMaterialInstanceConstant* Instance = MakeInstance(*SetPtr, TEXT("MI_") + Name + TEXT("_") + Match, Master))
				{
					for (UStaticMesh* Mesh : Meshes)
					{
						if (Mesh->GetName().Contains(Match))
						{
							ApplyInstance(Mesh, Instance);
						}
					}
				}
			}
		}
		// "slotTextureDir": each material slot named S takes <dir>/T_S_BaseColor.png and, when there, T_S_Normal, T_S_ORM and
		// T_S_Emissive (tools/codex_prep.py writes them so, one set per material of a Codex model; "normalOpenGL" on the art).
		FString SlotDir;
		FString SharedDir;
		const bool bShared = Art->TryGetStringField(TEXT("sharedMaterialDir"), SharedDir);
		static TSet<FString> SharedMade;  // shared instances already (re)made this run
		if (Master && Art->TryGetStringField(TEXT("slotTextureDir"), SlotDir))
		{
			SlotDir = GunArtResolve(SlotDir);
			if (bShared)
			{
				MatDest = SharedDir;
			}
			for (UStaticMesh* Mesh : Meshes)
			{
				for (int32 Slot = 0; Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
				{
					const FString SlotName = Mesh->GetStaticMaterials()[Slot].ImportedMaterialSlotName.ToString();
					const FString Stem = SlotDir / (TEXT("T_") + SlotName + TEXT("_"));
					if (LampArt::IsLamp(SlotName))
					{
						if (!LampArt::Bind(Mesh))
						{
							UE_LOG(LogGunArt, Warning, TEXT("%s: no %s for its lamps (run -run=LampArt first)"), *Name, LampShared::MaterialPath);
						}
						continue;
					}
					// What the model says this slot is (T_<slot>_Look.txt, tools/codex_prep.py): glass, mesh, liquid, a flat mark.
					// Solid parts get the scanned wear when they have an ORM map; the kits' Nanite pieces stay as they are.
					FString LookWord;
					FFileHelper::LoadFileToString(LookWord, *(Stem + TEXT("Look.txt")), FFileHelper::EHashOptions::None, FILEREAD_Silent);
					const PropMaterials::ELook Look = PropMaterials::LookFrom(LookWord);
					bool bKit = false;
					Art->TryGetBoolField(TEXT("nanite"), bKit);
					// "kit": a piece of such a kit that Nanite can't draw, having glass or liquid: that gets its look, the solid
					// parts keep the kit's shared materials.
					bool bClearKit = false;
					Art->TryGetBoolField(TEXT("kit"), bClearKit);
					// Not on what moves by itself (guns, items, door leaves): the wear lies still in the world and would slide.
					const TSharedPtr<FJsonObject>* PrepList = nullptr;
					const TSharedPtr<FJsonObject>* PrepEntry = nullptr;
					FString PrepKind;
					const bool bStands = Root->TryGetObjectField(TEXT("prep"), PrepList) && (*PrepList)->TryGetObjectField(Name, PrepEntry) &&
						(*PrepEntry)->TryGetStringField(TEXT("kind"), PrepKind) && PrepKind == TEXT("building");
					UMaterial* SlotMaster = Master;
					if (PropMasters.IsValidIndex(static_cast<int32>(Look)) && PropMasters[static_cast<int32>(Look)].IsValid() && !bKit &&
						(Look != PropMaterials::ELook::Solid || (!bClearKit && bStands && FPaths::FileExists(Stem + TEXT("ORM.png")))))
					{
						SlotMaster = PropMasters[static_cast<int32>(Look)].Get();
					}
					// A projectile's light (batch 17): the `<Name>_Glow` slot gets M_GunGlow with only its emissive map.
					if (GlowMaster && Look != PropMaterials::ELook::Fluid && SlotName.EndsWith(TEXT("_Glow")) && FPaths::FileExists(Stem + TEXT("Emissive.png")))
					{
						const FString GlowMi = TEXT("MI_") + SlotName;
						UMaterialInstanceConstant* GlowInstance = LoadObject<UMaterialInstanceConstant>(nullptr, *(Dest / GlowMi + TEXT(".") + GlowMi), nullptr, LOAD_NoWarn | LOAD_Quiet);
						if (!GlowInstance)
						{
							UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
							Factory->InitialParent = GlowMaster;
							GlowInstance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(GlowMi, Dest, UMaterialInstanceConstant::StaticClass(), Factory));
						}
						UTexture2D* GlowMap = GlowInstance ? GunArtTexture(Tools, Stem + TEXT("Emissive.png"), Dest, false, false) : nullptr;
						if (GlowInstance && GlowMap)
						{
							GlowInstance->SetParentEditorOnly(GlowMaster);
							GlowInstance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("EmissiveMap")), GlowMap);
							double GlowStrength = 2.0;
							Art->TryGetNumberField(TEXT("glowStrength"), GlowStrength);
							GlowInstance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("GlowStrength")), static_cast<float>(GlowStrength));
							GlowInstance->PostEditChange();
							GunArtSave(GlowInstance);
							Mesh->SetMaterial(Slot, GlowInstance);
							UE_LOG(LogGunArt, Display, TEXT("%s: slot %s glows (M_GunGlow, strength %.1f)"), *Name, *SlotName, GlowStrength);
							continue;
						}
					}
					if (bShared && SharedMade.Contains(SlotName))
					{
						const FString Mi = TEXT("MI_") + SlotName;
						if (UMaterialInstanceConstant* Made = LoadObject<UMaterialInstanceConstant>(nullptr, *(MatDest / Mi + TEXT(".") + Mi), nullptr, LOAD_NoWarn | LOAD_Quiet))
						{
							Mesh->SetMaterial(Slot, Made);
							continue;
						}
					}
					if (!FPaths::FileExists(Stem + TEXT("BaseColor.png")))
					{
						UE_LOG(LogGunArt, Warning, TEXT("%s: no %sBaseColor.png for slot %s; left as imported"), *Name, *Stem, *SlotName);
						continue;
					}
					TSharedPtr<FJsonObject> Set = MakeShared<FJsonObject>();
					Set->SetStringField(TEXT("baseColor"), Stem + TEXT("BaseColor.png"));
					for (const TCHAR* Key : {TEXT("Normal"), TEXT("ORM"), TEXT("Emissive")})
					{
						if (FPaths::FileExists(Stem + Key + TEXT(".png")))
						{
							Set->SetStringField(FString(Key) == TEXT("ORM") ? TEXT("orm") : FString(Key).ToLower(), Stem + Key + TEXT(".png"));
						}
					}
					bool bOpenGL = false;
					Art->TryGetBoolField(TEXT("normalOpenGL"), bOpenGL);
					Set->SetBoolField(TEXT("normalOpenGL"), bOpenGL);
					double Glow = 1.0;
					if (Art->TryGetNumberField(TEXT("emissiveStrength"), Glow))
					{
						Set->SetNumberField(TEXT("emissiveStrength"), Glow);
					}
					if (UMaterialInstanceConstant* Instance = MakeInstance(Set, TEXT("MI_") + SlotName, SlotMaster))
					{
						Mesh->SetMaterial(Slot, Instance);
						if (bShared)
						{
							SharedMade.Add(SlotName);
						}
					}
				}
			}
		}
		// "extraTextures": more maps beside the model that no material slot names, for the game to put on itself (the guard
		// robots' damaged and burnt looks); the kind is read off the name: ..Normal.., ..ORM.. or colour.
		const TArray<TSharedPtr<FJsonValue>>* ExtraTextures = nullptr;
		if (Art->TryGetArrayField(TEXT("extraTextures"), ExtraTextures))
		{
			bool bExtraGL = false;
			Art->TryGetBoolField(TEXT("normalOpenGL"), bExtraGL);
			for (const TSharedPtr<FJsonValue>& Extra : *ExtraTextures)
			{
				const FString ExtraFile = GunArtResolve(Extra->AsString());
				const FString ExtraName = FPaths::GetBaseFilename(ExtraFile);
				const bool bExtraNormal = ExtraName.Contains(TEXT("_Normal"));
				UTexture2D* ExtraMap = GunArtTexture(Tools, ExtraFile, Dest, bExtraNormal, ExtraName.Contains(TEXT("_ORM")));
				if (ExtraMap && bExtraNormal && bExtraGL && !ExtraMap->bFlipGreenChannel)
				{
					ExtraMap->bFlipGreenChannel = true;
					ExtraMap->PostEditChange();
					GunArtSave(ExtraMap);
				}
			}
		}
		// A building's or item's single mesh goes to <root>/<name>/SM_<name>, the path its def's visual.mesh names.
		if (FString(ListEntry.Value) == GunArtBuildingRoot)
		{
			// Its part files (the Astra kits' break chunks, door leaves and bare frames) are meshes of their own beside it.
			if (BodyMeshes != 1)
			{
				UE_LOG(LogGunArt, Error, TEXT("%s: a building needs one combined mesh (\"combine\": true), got %d"), *Name, BodyMeshes);
				++Failed;
				continue;
			}
			const FString Want = TEXT("SM_") + Name;
			if (Meshes[0]->GetName() != Want)
			{
				TArray<FAssetRenameData> Rename;
				Rename.Emplace(Meshes[0], Dest, Want);
				Tools.RenameAssets(Rename);
			}
			// "nanite" (the vehicle workshop's dense kit pieces); everything else stays off as before.
			bool bNanite = false;
			Art->TryGetBoolField(TEXT("nanite"), bNanite);
			Meshes[0]->NaniteSettings.bEnabled = bNanite;
			// "partNanite": the part files' meshes too (a robot's tracks and turret are as dense as its body).
			bool bPartNanite = false;
			if (Art->TryGetBoolField(TEXT("partNanite"), bPartNanite) && bPartNanite)
			{
				for (int32 Part = 1; Part < Meshes.Num(); ++Part)
				{
					Meshes[Part]->NaniteSettings.bEnabled = true;
					Meshes[Part]->PostEditChange();
				}
			}
			// "lods": [0.45, 0.18, 0.06]: far versions with that share of the triangles, for models Nanite can't draw because
			// part of them is glass or liquid (the serums, docs/design/lab-grave-art.md).
			const TArray<TSharedPtr<FJsonValue>>* FarShares = nullptr;
			if (Art->TryGetArrayField(TEXT("lods"), FarShares) && FarShares)
			{
				constexpr float FarScreen[4] = {1.0f, 0.45f, 0.18f, 0.06f};
				const int32 Levels = FMath::Min(FarShares->Num() + 1, 4);
				Meshes[0]->SetNumSourceModels(Levels);
				Meshes[0]->bAutoComputeLODScreenSize = false;
				for (int32 Level = 0; Level < Levels; ++Level)
				{
					FStaticMeshSourceModel& Far = Meshes[0]->GetSourceModel(Level);
					Far.ScreenSize = FarScreen[Level];
					if (Level > 0)
					{
						Far.ReductionSettings.PercentTriangles = FMath::Clamp(static_cast<float>((*FarShares)[Level - 1]->AsNumber()), 0.01f, 1.0f);
					}
				}
			}
			// "partBoxCollision": each part file's mesh (not the body) gets one simple box round it, so it can fly as
			// physics debris (the vehicle workshop kit's pre-broken chunks, <Piece>__Cnn).
			bool bBox = false;
			bool bBodyBox = false;
			// "boxCollision" (the wall kits' pieces, docs/design/wall-kits.md): the mesh itself gets one simple box, so
			// ragdolls, wrecks and thrown things stop against a wall laid from it.
			const bool bAllBox = Art->TryGetBoolField(TEXT("boxCollision"), bBodyBox) && bBodyBox;
			if ((Art->TryGetBoolField(TEXT("partBoxCollision"), bBox) && bBox) || bAllBox)
			{
				for (int32 Part = bAllBox ? 0 : 1; Part < (bBox ? Meshes.Num() : 1); ++Part)
				{
					UStaticMesh* Chunk = Meshes[Part];
					Chunk->CreateBodySetup();
					if (UBodySetup* Body = Chunk->GetBodySetup())
					{
						Body->RemoveSimpleCollision();
						const FBox Box = Chunk->GetBoundingBox();
						FKBoxElem Elem(static_cast<float>(FMath::Max(1.0, Box.GetSize().X)), static_cast<float>(FMath::Max(1.0, Box.GetSize().Y)), static_cast<float>(FMath::Max(1.0, Box.GetSize().Z)));
						Elem.Center = Box.GetCenter();
						Body->AggGeom.BoxElems.Add(Elem);
						Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
						Body->CreatePhysicsMeshes();
					}
					Chunk->PostEditChange();
				}
			}
			Meshes[0]->PostEditChange();
		}
		else if (bool bGunNanite = false; Art->TryGetBoolField(TEXT("nanite"), bGunNanite) && bGunNanite)
		{
			// A weapon modelled down to its screws (the Concord's arms): many carried at once must stay cheap.
			for (UStaticMesh* Mesh : Meshes)
			{
				Mesh->NaniteSettings.bEnabled = true;
				Mesh->PostEditChange();
			}
		}
		for (UStaticMesh* Mesh : Meshes)
		{
			const FBox Box = Mesh->GetBoundingBox();
			UE_LOG(LogGunArt, Display, TEXT("%s: mesh %s, %d triangles, bounds %s .. %s cm"), *Name, *Mesh->GetPathName(),
				Mesh->GetRenderData() && Mesh->GetRenderData()->LODResources.Num() ? Mesh->GetRenderData()->LODResources[0].GetNumTriangles() : -1,
				*Box.Min.ToCompactString(), *Box.Max.ToCompactString());
			for (const FStaticMaterial& Slot : Mesh->GetStaticMaterials())
			{
				UE_LOG(LogGunArt, Display, TEXT("%s:   slot %s"), *Name, *Slot.ImportedMaterialSlotName.ToString());
			}
			GunArtSave(Mesh);
		}
	}
	UE_LOG(LogGunArt, Display, TEXT("GunArt %s"), Failed ? TEXT("FAILED") : TEXT("done"));
	return Failed ? 1 : 0;
}
