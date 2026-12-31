#include "PlantArtCommandlet.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectGlobals.h"

DEFINE_LOG_CATEGORY_STATIC(LogPlantArt, Log, All);

namespace
{
	const TCHAR* const PlantArtFolder = TEXT("/Game/Rim3D/Generated/Plants");
	constexpr int32 PlantArtLods = 4;

	bool PlantArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	/** One detail level as build.py wrote it: a part per material, 32-bit floats and indices, nothing shared. */
	struct FPlantArtPart
	{
		int32 Material = 0;
		TArray<FVector3f> Positions;
		TArray<FVector3f> Normals;
		TArray<FVector2f> UVs;
		TArray<uint32> Indices;
	};

	template <typename T>
	bool PlantArtRead(const FJsonObject& Root, const TArray<uint8>& File, int64 Binary, int32 Accessor, TArray<T>& Out)
	{
		const TSharedPtr<FJsonObject> A = Root.GetArrayField(TEXT("accessors"))[Accessor]->AsObject();
		const TSharedPtr<FJsonObject> View = Root.GetArrayField(TEXT("bufferViews"))[A->GetIntegerField(TEXT("bufferView"))]->AsObject();
		const int64 At = Binary + static_cast<int64>(View->GetNumberField(TEXT("byteOffset")));
		const int32 Count = A->GetIntegerField(TEXT("count"));
		if (At + static_cast<int64>(Count) * static_cast<int64>(sizeof(T)) > File.Num())
		{
			return false;
		}
		Out.SetNumUninitialized(Count);
		FMemory::Memcpy(Out.GetData(), File.GetData() + At, static_cast<SIZE_T>(Count) * sizeof(T));
		return true;
	}

	bool PlantArtLoadGlb(const FString& Path, TArray<FPlantArtPart>& Parts, TArray<FString>& Materials)
	{
		TArray<uint8> File;
		if (!FFileHelper::LoadFileToArray(File, *Path) || File.Num() < 28)
		{
			return false;
		}
		uint32 JsonBytes = 0;
		FMemory::Memcpy(&JsonBytes, File.GetData() + 12, 4);
		const int64 Binary = 28 + static_cast<int64>(JsonBytes);
		if (Binary > File.Num())
		{
			return false;
		}
		const FUTF8ToTCHAR Text(reinterpret_cast<const ANSICHAR*>(File.GetData() + 20), static_cast<int32>(JsonBytes));
		TSharedPtr<FJsonObject> Root;
		if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(FString(Text.Length(), Text.Get())), Root) || !Root.IsValid())
		{
			return false;
		}
		Materials.Reset();
		for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("materials")))
		{
			Materials.Add(Value->AsObject()->GetStringField(TEXT("name")));
		}
		for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("meshes"))[0]->AsObject()->GetArrayField(TEXT("primitives")))
		{
			const TSharedPtr<FJsonObject> Primitive = Value->AsObject();
			const TSharedPtr<FJsonObject> Attributes = Primitive->GetObjectField(TEXT("attributes"));
			FPlantArtPart& Part = Parts.AddDefaulted_GetRef();
			Part.Material = Primitive->GetIntegerField(TEXT("material"));
			if (!PlantArtRead(*Root, File, Binary, Attributes->GetIntegerField(TEXT("POSITION")), Part.Positions) ||
				!PlantArtRead(*Root, File, Binary, Attributes->GetIntegerField(TEXT("NORMAL")), Part.Normals) ||
				!PlantArtRead(*Root, File, Binary, Attributes->GetIntegerField(TEXT("TEXCOORD_0")), Part.UVs) ||
				!PlantArtRead(*Root, File, Binary, Primitive->GetIntegerField(TEXT("indices")), Part.Indices))
			{
				return false;
			}
		}
		return !Parts.IsEmpty();
	}

	/** Out of glTF's axes (Y up) into the sim's: x, y across the ground and z up. */
	FVector3f PlantArtAxes(const FVector3f& V)
	{
		return FVector3f(V.X, -V.Z, V.Y);
	}

	void PlantArtFill(FMeshDescription& Out, const TArray<FPlantArtPart>& Parts, const TArray<FString>& Materials)
	{
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
		TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
		TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
		TPolygonGroupAttributesRef<FName> SlotNames = Attributes.GetPolygonGroupMaterialSlotNames();
		for (const FPlantArtPart& Part : Parts)
		{
			const FPolygonGroupID Group = Out.CreatePolygonGroup();
			SlotNames[Group] = FName(*Materials[Part.Material]);
			TArray<FVertexInstanceID> Corners;
			Corners.Reserve(Part.Positions.Num());
			for (int32 I = 0; I < Part.Positions.Num(); ++I)
			{
				const FVertexID Vertex = Out.CreateVertex();
				Positions[Vertex] = PlantArtAxes(Part.Positions[I]) * 100.0f;
				const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
				Normals[Corner] = PlantArtAxes(Part.Normals[I]).GetSafeNormal();
				UVs.Set(Corner, 0, Part.UVs[I]);
				Corners.Add(Corner);
			}
			for (int32 I = 0; I + 2 < Part.Indices.Num(); I += 3)
			{
				// Unreal is left-handed: the same numbers there face the other way round.
				const uint32 A = Part.Indices[I];
				const uint32 B = Part.Indices[I + 2];
				const uint32 C = Part.Indices[I + 1];
				if (A != B && B != C && A != C)
				{
					Out.CreateTriangle(Group, {Corners[A], Corners[B], Corners[C]});
				}
			}
		}
	}

	/** How a plant holds on (PlantModels.json "attach"): from its foot, hanging, stuck to a trunk that carries it, or lying still (its "still": logs, stumps, litter). */
	enum class EPlantArtHold : uint8 { Foot, Hangs, Stuck, Lies };

	EPlantArtHold PlantArtHoldOf(const FString& Attach, bool bStill)
	{
		if (bStill)
		{
			return EPlantArtHold::Lies;
		}
		if (Attach == TEXT("CanopyHang"))
		{
			return EPlantArtHold::Hangs;
		}
		return Attach == TEXT("Ground") ? EPlantArtHold::Foot : EPlantArtHold::Stuck;
	}

	/** The materials: one for each look (texture, tint) and size of plant, since the wind must know how tall its plant is. */
	struct FPlantArtMaterials
	{
		UMaterialInterface* Master = nullptr;
		TMap<FString, UTexture*> Textures;
		TMap<FString, TPair<float, FLinearColor>> Tints;
		TMap<FString, UMaterialInstanceConstant*> Made;
		bool bSaved = true;

		UMaterialInstanceConstant* Get(const FString& Material, float HeightCm, EPlantArtHold Hold)
		{
			// Sizes in steps of a quarter, so a few hundred materials do for all: the wind can't tell 4 m from 4.4 m.
			const int32 Step = FMath::RoundToInt32(FMath::Loge(FMath::Max(HeightCm, 10.0f) / 10.0f) / FMath::Loge(1.25f));
			const TCHAR* const HoldName = Hold == EPlantArtHold::Hangs ? TEXT("h") : (Hold == EPlantArtHold::Stuck ? TEXT("s") : (Hold == EPlantArtHold::Lies ? TEXT("l") : TEXT("f")));
			const FString Name = FString::Printf(TEXT("MI_%s_%s%d"), *Material, HoldName, Step);
			if (UMaterialInstanceConstant** Known = Made.Find(Name))
			{
				return *Known;
			}
			// leaf_<texture>[_<tint>] or bark_<texture>.
			const bool bLeaf = Material.StartsWith(TEXT("leaf_"));
			FString Texture = Material.RightChop(5);
			FString Tint;
			for (const TPair<FString, TPair<float, FLinearColor>>& Each : Tints)
			{
				if (Texture.EndsWith(TEXT("_") + Each.Key))
				{
					Tint = Each.Key;
					Texture = Texture.LeftChop(Each.Key.Len() + 1);
					break;
				}
			}
			UTexture* const Diff = Textures.FindRef(Texture + TEXT("_diff"));
			UTexture* const Nor = Textures.FindRef(Texture + TEXT("_nor"));
			UTexture* const Rough = Textures.FindRef(Texture + TEXT("_rough"));
			if (!Diff || !Nor || !Rough)
			{
				UE_LOG(LogPlantArt, Error, TEXT("%s: texture set %s is not complete"), *Material, *Texture);
				return nullptr;
			}
			IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
			UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
			Factory->InitialParent = Master;
			auto* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(Name, FString(PlantArtFolder) / TEXT("Materials"), UMaterialInstanceConstant::StaticClass(), Factory));
			if (!Instance)
			{
				return nullptr;
			}
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("Albedo"), Diff);
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("Translucency"), Diff);
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("Normal"), Nor);
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("ART"), Rough);
			const auto Set = [Instance](const TCHAR* Parameter, float Value) { UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, Parameter, Value); };
			Set(TEXT("UseOpacity"), bLeaf ? 1.0f : 0.0f);
			Set(TEXT("Translucency Amount"), bLeaf ? 0.45f : 0.0f);
			Set(TEXT("Brightness"), 1.0f);
			Set(TEXT("Rough Map Only"), 1.0f);
			if (const TPair<float, FLinearColor>* Look = Tints.Find(Tint))
			{
				Set(TEXT("Dry"), Look->Key);
				UMaterialEditingLibrary::SetMaterialInstanceVectorParameterValue(Instance, TEXT("Dry Colour"), Look->Value);
			}
			// The same rule as FoliageMaterials: grass bends a lot, trunks a little. What a trunk or log carries only flutters.
			const float Height = 10.0f * FMath::Pow(1.25f, static_cast<float>(Step));
			const float Tall = FMath::Clamp((FMath::Loge(Height) - FMath::Loge(80.0f)) / (FMath::Loge(800.0f) - FMath::Loge(80.0f)), 0.0f, 1.0f);
			Set(TEXT("Plant Height"), Height);
			Set(TEXT("Flex"), Hold == EPlantArtHold::Stuck || Hold == EPlantArtHold::Lies ? 0.0f : FMath::Lerp(0.3f, 0.025f, Tall) * (Hold == EPlantArtHold::Hangs ? 1.6f : 1.0f));
			Set(TEXT("Branch"), Hold == EPlantArtHold::Foot ? FMath::Clamp((Height - 100.0f) / 250.0f, 0.0f, 1.0f) : 0.0f);
			Set(TEXT("Leaf"), bLeaf ? (Hold == EPlantArtHold::Lies ? 0.08f : 1.0f) : 0.0f);
			Set(TEXT("Hang"), Hold == EPlantArtHold::Hangs ? 1.0f : 0.0f);
			UMaterialEditingLibrary::UpdateMaterialInstance(Instance);
			bSaved = PlantArtSave(Instance) && bSaved;
			Made.Add(Name, Instance);
			return Instance;
		}
	};
}

UPlantArtCommandlet::UPlantArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UPlantArtCommandlet::Main(const FString& Params)
{
	FString Source;
	if (!FParse::Value(*Params, TEXT("src="), Source) || !IFileManager::Get().DirectoryExists(*(Source / TEXT("meshes"))))
	{
		UE_LOG(LogPlantArt, Error, TEXT("No plant models in \"%s\": -src=<folder with meshes/ and textures/>"), *Source);
		return 1;
	}
	FString Text;
	TArray<TSharedPtr<FJsonValue>> File;
	const FString ListFile = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../data/defs/Rules/PlantModels.json")));
	if (!FFileHelper::LoadFileToString(Text, *ListFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), File) || File.IsEmpty())
	{
		UE_LOG(LogPlantArt, Error, TEXT("Cannot read %s"), *ListFile);
		return 1;
	}
	const TSharedPtr<FJsonObject> Root = File[0]->AsObject();
	FPlantArtMaterials Materials;
	Materials.Master = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Rim3D/Generated/Foliage/M_FoliageTex.M_FoliageTex"));
	if (!Materials.Master)
	{
		UE_LOG(LogPlantArt, Error, TEXT("M_FoliageTex is missing: run the TreeArt and FoliageMaterials commandlets first"));
		return 1;
	}
	for (const auto& Pair : Root->GetObjectField(TEXT("tints"))->Values)
	{
		const TSharedPtr<FJsonObject> Tint = Pair.Value->AsObject();
		const TArray<TSharedPtr<FJsonValue>>& C = Tint->GetArrayField(TEXT("colour"));
		Materials.Tints.Add(FString(Pair.Key), TPair<float, FLinearColor>(static_cast<float>(Tint->GetNumberField(TEXT("amount"))),
			FLinearColor(static_cast<float>(C[0]->AsNumber()), static_cast<float>(C[1]->AsNumber()), static_cast<float>(C[2]->AsNumber()))));
	}
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(PlantArtFolder), false, true);

	// The textures, set up the way the master reads them.
	const double Start = FPlatformTime::Seconds();
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	bool bSaved = true;
	const FString TextureFolder = FString(PlantArtFolder) / TEXT("Textures");
	for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("textures")))
	{
		const FString Set = Value->AsString();
		for (const TCHAR* Suffix : {TEXT("_diff.png"), TEXT("_nor.jpg"), TEXT("_rough.jpg")})
		{
			const FString Name = Set + FPaths::GetBaseFilename(Suffix);
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = Source / TEXT("textures") / (Set + Suffix);
			Task->DestinationPath = TextureFolder;
			Task->DestinationName = TEXT("T_") + Name;
			Task->bAutomated = true;
			Task->bReplaceExisting = true;
			Task->bSave = false;
			Tools.ImportAssetTasks({Task});
			UTexture2D* Texture = nullptr;
			for (UObject* Object : Task->GetObjects())
			{
				Texture = Texture ? Texture : Cast<UTexture2D>(Object);
			}
			if (!Texture)
			{
				UE_LOG(LogPlantArt, Error, TEXT("Cannot import %s"), *Task->Filename);
				bSaved = false;
				continue;
			}
			const bool bNormal = Name.EndsWith(TEXT("_nor"));
			const bool bRough = Name.EndsWith(TEXT("_rough"));
			Texture->VirtualTextureStreaming = false;
			Texture->CompressionSettings = bNormal ? TC_Normalmap : (bRough ? TC_Masks : TC_Default);
			Texture->SRGB = !bNormal && !bRough;
			Texture->LODGroup = bNormal ? TEXTUREGROUP_WorldNormalMap : TEXTUREGROUP_World;
			if (!bNormal && !bRough)
			{
				// Leaves keep their area in the small mips, so far crowns don't thin out.
				Texture->bDoScaleMipsForAlphaCoverage = true;
				Texture->AlphaCoverageThresholds = FVector4(0.0, 0.0, 0.0, 0.33);
			}
			Texture->PostEditChange();
			bSaved = PlantArtSave(Texture) && bSaved;
			Materials.Textures.Add(Name, Texture);
		}
	}
	UE_LOG(LogPlantArt, Display, TEXT("%d plant textures in %.0f s"), Materials.Textures.Num(), FPlatformTime::Seconds() - Start);

	int32 Wanted = 0;
	int32 Made = 0;
	for (const auto& Species : Root->GetObjectField(TEXT("species"))->Values)
	{
		const TSharedPtr<FJsonObject> Kind = Species.Value->AsObject();
		const EPlantArtHold Hold = PlantArtHoldOf(Kind->GetStringField(TEXT("attach")), Kind->HasField(TEXT("still")));
		for (const auto& Age : Kind->GetObjectField(TEXT("ages"))->Values)
		{
			for (const TSharedPtr<FJsonValue>& Model : Age.Value->AsArray())
			{
				++Wanted;
				const TSharedPtr<FJsonObject> Entry = Model->AsObject();
				const FString Name = Entry->GetStringField(TEXT("mesh"));
				const float Top = static_cast<float>(Entry->GetNumberField(TEXT("top")));
				const float Bottom = static_cast<float>(Entry->GetNumberField(TEXT("bottom")));
				const float HeightCm = (Hold == EPlantArtHold::Hangs ? Top - Bottom : Top) * 100.0f;
				UStaticMesh* Mesh = NewObject<UStaticMesh>(CreatePackage(*(FString(PlantArtFolder) / Name)), *Name, RF_Public | RF_Standalone);
				Mesh->InitResources();
				Mesh->SetLightingGuid();
				Mesh->SetNumSourceModels(PlantArtLods);
				bool bGood = true;
				TArray<FString> Slots;
				for (int32 Lod = 0; Lod < PlantArtLods && bGood; ++Lod)
				{
					TArray<FPlantArtPart> Parts;
					TArray<FString> Names;
					bGood = PlantArtLoadGlb(Source / TEXT("meshes") / FString::Printf(TEXT("%s_LOD%d.glb"), *Name, Lod), Parts, Names);
					if (!bGood)
					{
						break;
					}
					for (const FString& Slot : Names)
					{
						if (!Slots.Contains(Slot))
						{
							Slots.Add(Slot);
							UMaterialInstanceConstant* Material = Materials.Get(Slot, HeightCm, Hold);
							bGood = bGood && Material != nullptr;
							Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, FName(*Slot), FName(*Slot)));
						}
					}
					PlantArtFill(*Mesh->CreateMeshDescription(Lod), Parts, Names);
					Mesh->CommitMeshDescription(Lod);
					FStaticMeshSourceModel& Model3D = Mesh->GetSourceModel(Lod);
					Model3D.BuildSettings.bRecomputeNormals = false;
					Model3D.BuildSettings.bRecomputeTangents = true;
					Model3D.BuildSettings.bUseMikkTSpace = true;
					Model3D.BuildSettings.bGenerateLightmapUVs = false;
					Model3D.BuildSettings.bRemoveDegenerates = true;
					Model3D.ScreenSize = Lod == 0 ? 1.0f : (Lod == 1 ? 0.45f : (Lod == 2 ? 0.18f : 0.06f));
				}
				if (!bGood)
				{
					UE_LOG(LogPlantArt, Error, TEXT("%s: a detail level or a material is missing"), *Name);
					continue;
				}
				Mesh->bAutoComputeLODScreenSize = false;
				// Nanite draws every leaf near and far, as it does the other trees, keeping the crowns' area as it simplifies;
				// the made detail levels serve where Nanite is off.
				Mesh->NaniteSettings.bEnabled = true;
				Mesh->NaniteSettings.ShapePreservation = ENaniteShapePreservation::PreserveArea;
				Mesh->Build(true);
				Mesh->PostEditChange();
				Mesh->MarkPackageDirty();
				if (PlantArtSave(Mesh))
				{
					++Made;
				}
				// On disk now: let it go, or seven hundred of these fill the memory.
				Mesh->ClearFlags(RF_Standalone | RF_Public);
				if (Wanted % 25 == 0)
				{
					CollectGarbage(GARBAGE_COLLECTION_KEEPFLAGS);
					UE_LOG(LogPlantArt, Display, TEXT("%d plant models so far, %.0f s"), Made, FPlatformTime::Seconds() - Start);
				}
			}
		}
	}
	bSaved = bSaved && Materials.bSaved;
	UE_LOG(LogPlantArt, Display, TEXT("Plants: %d of %d models, %d materials, %d textures into %s in %.0f s%s"), Made, Wanted, Materials.Made.Num(), Materials.Textures.Num(), PlantArtFolder,
		FPlatformTime::Seconds() - Start, bSaved ? TEXT("") : TEXT(" (NOT all saved)"));
	return Made == Wanted && bSaved ? 0 : 1;
}
