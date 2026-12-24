#include "ChildArtCommandlet.h"

#include "Animation/AnimSequence.h"
#include "AssetImportTask.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "Engine/SkeletalMesh.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "InterchangeGenericAssetsPipeline.h"
#include "InterchangeGenericMeshPipeline.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogChildArt, Log, All);

namespace
{
	const TCHAR* const ChildArtFolder = TEXT("/Game/Rim3D/Generated/Children");
	const TCHAR* const ChildArtClips[] = {TEXT("Idle"), TEXT("Walk"), TEXT("Run"), TEXT("Play"), TEXT("Sit")};

	/** Gives an imported asset the name and place the game loads it by, and saves it there. */
	bool ChildArtKeep(IAssetTools& Tools, UObject* Object, const FString& Folder, const FString& Name)
	{
		if (Object->GetOutermost()->GetName() != Folder / Name && !Tools.RenameAssets({FAssetRenameData(Object, Folder, Name)}))
		{
			UE_LOG(LogChildArt, Error, TEXT("Cannot rename %s to %s"), *Object->GetPathName(), *Name);
			return false;
		}
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	bool ChildArtImport(IAssetTools& Tools, const FString& Name)
	{
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/raw/children") / (TEXT("Child_") + Name + TEXT(".glb")));
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogChildArt, Error, TEXT("%s is missing (tools/children/make_children.py)"), *File);
			return false;
		}
		const FString Folder = FString(ChildArtFolder) / Name;
		UInterchangeGenericAssetsPipeline* Pipeline = NewObject<UInterchangeGenericAssetsPipeline>();
		if (Pipeline->MeshPipeline)
		{
			Pipeline->MeshPipeline->CombineSkeletalMeshesBehavior = EInterchangeCombineSkeletalMeshesBehavior::BySkeleton;
		}
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = Folder;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = true;
		Task->Options = Pipeline;
		Tools.ImportAssetTasks({Task});

		TArray<USkeletalMesh*> Meshes;
		TArray<UAnimSequence*> Clips;
		TArray<FAssetData> Found;
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssetsByPath(FName(*Folder), Found, true);
		for (const FAssetData& Data : Found)
		{
			UObject* const Object = Data.GetAsset();
			if (USkeletalMesh* Mesh = Cast<USkeletalMesh>(Object))
			{
				Meshes.Add(Mesh);
			}
			else if (UAnimSequence* Clip = Cast<UAnimSequence>(Object))
			{
				Clips.Add(Clip);
			}
		}
		// Skin, clothes and hair are one mesh, never pieces that could be missing: anything else is a fault.
		if (Meshes.Num() != 1)
		{
			UE_LOG(LogChildArt, Error, TEXT("%s: %d meshes instead of one"), *Name, Meshes.Num());
			return false;
		}
		bool bOk = ChildArtKeep(Tools, Meshes[0], Folder, Name);
		for (const TCHAR* const Wanted : ChildArtClips)
		{
			// The importer puts the file's or the mesh's name in front of the clip's.
			UAnimSequence* const* const Match = Clips.FindByPredicate([Wanted](const UAnimSequence* Clip) { return Clip->GetName().EndsWith(Wanted); });
			if (!Match)
			{
				UE_LOG(LogChildArt, Error, TEXT("%s: no clip %s"), *Name, Wanted);
				bOk = false;
				continue;
			}
			bOk = ChildArtKeep(Tools, *Match, Folder, Name + TEXT("_") + Wanted) && bOk;
		}
		UE_LOG(LogChildArt, Display, TEXT("%s: %.2f m high, %d materials, %d clips"), *Name, Meshes[0]->GetBounds().GetBox().GetSize().Z / 100.0,
			Meshes[0]->GetMaterials().Num(), Clips.Num());
		return bOk;
	}
}

UChildArtCommandlet::UChildArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UChildArtCommandlet::Main(const FString& Params)
{
	FString Text;
	TSharedPtr<FJsonObject> Json;
	const FString List = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/town_children.json"));
	if (!FFileHelper::LoadFileToString(Text, *List) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json.IsValid())
	{
		UE_LOG(LogChildArt, Error, TEXT("%s could not be read"), *List);
		return 1;
	}
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(ChildArtFolder), false, true);
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Made = 0;
	const TArray<TSharedPtr<FJsonValue>>& Rows = Json->GetArrayField(TEXT("children"));
	for (const TSharedPtr<FJsonValue>& Row : Rows)
	{
		Made += ChildArtImport(Tools, Row->AsObject()->GetStringField(TEXT("name"))) ? 1 : 0;
	}
	UE_LOG(LogChildArt, Display, TEXT("%d of %d children made"), Made, Rows.Num());
	return Made == Rows.Num() ? 0 : 1;
}
