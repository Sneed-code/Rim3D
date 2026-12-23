#include "BirdArtCommandlet.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "InterchangeGenericAssetsPipeline.h"
#include "InterchangeGenericMeshPipeline.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionTextureSample.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogBirdArt, Log, All);

namespace
{
	const TCHAR* const BirdArtFolder = TEXT("/Game/Rim3D/Generated/Birds");

	bool BirdArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	/** The plumage's picture on both sides of the thin feathers, a little shine. */
	UMaterial* BirdArtMaterial(IAssetTools& Tools, const FString& Name, const FString& Folder, UTexture2D* Picture)
	{
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		Material->TwoSided = true;
		bool bRecompile = false;
		Material->SetMaterialUsage(bRecompile, MATUSAGE_InstancedStaticMeshes);
		auto* Sample = Cast<UMaterialExpressionTextureSample>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSample::StaticClass(), -500, 0));
		Sample->Texture = Picture;
		Sample->SamplerType = SAMPLERTYPE_Color;
		UMaterialEditingLibrary::ConnectMaterialProperty(Sample, TEXT("RGB"), MP_BaseColor);
		auto* Rough = Cast<UMaterialExpressionConstant>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionConstant::StaticClass(), -500, 300));
		Rough->R = 0.5f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return BirdArtSave(Material) ? Material : nullptr;
	}
}

UBirdArtCommandlet::UBirdArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UBirdArtCommandlet::Main(const FString& Params)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets"));
	FString Text;
	TSharedPtr<FJsonObject> Json;
	if (!FFileHelper::LoadFileToString(Text, *(Root / TEXT("bird_art.json"))) ||
		!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json.IsValid())
	{
		UE_LOG(LogBirdArt, Error, TEXT("assets/bird_art.json could not be read"));
		return 1;
	}
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(BirdArtFolder), false, true);
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Made = 0;
	int32 Wanted = 0;
	for (const TSharedPtr<FJsonValue>& Value : Json->GetArrayField(TEXT("birds")))
	{
		const TSharedPtr<FJsonObject> Kind = Value->AsObject();
		const FString KindName = Kind->GetStringField(TEXT("name"));
		const FString KindFolder = FString(BirdArtFolder) / KindName;
		TArray<FString> Poses;
		for (int32 Pose = 0; Pose < Kind->GetIntegerField(TEXT("flyPoses")); ++Pose)
		{
			Poses.Add(FString::Printf(TEXT("SM_Bird_%s_Fly%02d"), *KindName, Pose));
		}
		for (int32 Pose = 0; Pose < Kind->GetArrayField(TEXT("sitFrames")).Num(); ++Pose)
		{
			Poses.Add(FString::Printf(TEXT("SM_Bird_%s_Sit%d"), *KindName, Pose));
		}
		UMaterial* Plumage = nullptr;
		for (const FString& Id : Poses)
		{
			++Wanted;
			UInterchangeGenericAssetsPipeline* Pipeline = NewObject<UInterchangeGenericAssetsPipeline>();
			if (Pipeline->MeshPipeline)
			{
				Pipeline->MeshPipeline->CombineStaticMeshesBehavior = EInterchangeCombineStaticMeshesBehavior::All;
			}
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = Root / TEXT("raw/birds") / (Id + TEXT(".glb"));
			Task->DestinationPath = KindFolder / Id;
			Task->bAutomated = true;
			Task->bReplaceExisting = true;
			Task->bSave = true;
			Task->Options = Pipeline;
			Tools.ImportAssetTasks({Task});
			UStaticMesh* Mesh = nullptr;
			UTexture2D* Picture = nullptr;
			for (UObject* Object : Task->GetObjects())
			{
				Mesh = Mesh ? Mesh : Cast<UStaticMesh>(Object);
				// The colour picture only: a normal or roughness map is not sRGB.
				UTexture2D* Found = Cast<UTexture2D>(Object);
				Picture = Picture || !Found || !Found->SRGB ? Picture : Found;
			}
			if (!Mesh)
			{
				UE_LOG(LogBirdArt, Error, TEXT("%s made no static mesh (blender -b --factory-startup -P tools/animals/bird_prep.py)"), *Task->Filename);
				continue;
			}
			if (!Plumage && Picture)
			{
				Plumage = BirdArtMaterial(Tools, TEXT("M_Bird_") + KindName, KindFolder, Picture);
			}
			if (!Plumage)
			{
				UE_LOG(LogBirdArt, Error, TEXT("%s: no picture came with the first pose, so there is no material"), *KindName);
				continue;
			}
			// At <kind>/<pose>, where UBirdSubsystem looks for it (Interchange puts it in a subfolder).
			TArray<FAssetRenameData> Rename;
			Rename.Emplace(Mesh, KindFolder, Id);
			Tools.RenameAssets(Rename);
			Mesh->SetMaterial(0, Plumage);
			Mesh->NaniteSettings.bEnabled = false;
			Mesh->PostEditChange();
			const bool bSaved = BirdArtSave(Mesh);
			const FVector Size = Mesh->GetBoundingBox().GetSize();
			UE_LOG(LogBirdArt, Display, TEXT("%s: %.0f x %.0f x %.0f cm%s"), *Mesh->GetPathName(), Size.X, Size.Y, Size.Z, bSaved ? TEXT("") : TEXT(" (NOT saved)"));
			Made += bSaved ? 1 : 0;
		}
	}
	UE_LOG(LogBirdArt, Display, TEXT("Birds: %d of %d poses in %s"), Made, Wanted, BirdArtFolder);
	return Made == Wanted ? 0 : 1;
}
