#include "AnimalRagdollsCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PhysicsAssetUtils.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

DEFINE_LOG_CATEGORY_STATIC(LogAnimalRagdolls, Log, All);

namespace
{
	bool AnimalRagdollSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}
}

UAnimalRagdollsCommandlet::UAnimalRagdollsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UAnimalRagdollsCommandlet::Main(const FString& Params)
{
	FString Text;
	const FString ListFile = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../assets/animal_art.json")));
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *ListFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogAnimalRagdolls, Error, TEXT("Cannot read %s"), *ListFile);
		return 1;
	}
	// The living: the free Quaternius models, and every import that is not a Codex model (machines, hive insects).
	TArray<FString> Meshes;
	for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("models")))
	{
		const FString Model = Value->AsString();
		Meshes.AddUnique(FString::Printf(TEXT("/Game/Rim3D/Generated/Animals/%s/%s"), *Model, *Model));
	}
	const TArray<TSharedPtr<FJsonValue>>* Imports = nullptr;
	if (Root->TryGetArrayField(TEXT("imports"), Imports))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Imports)
		{
			const TSharedPtr<FJsonObject> Entry = Value->AsObject();
			FString File;
			if (Entry->TryGetStringField(TEXT("file"), File))
			{
				if (!File.StartsWith(TEXT("assets/raw/codex")))
				{
					const FString Model = Entry->GetStringField(TEXT("model"));
					Meshes.AddUnique(FString::Printf(TEXT("/Game/Rim3D/Generated/Animals/%s/%s"), *Model, *Model));
				}
				continue;
			}
			// A Fab pack already in Unreal's format names its mesh.
			const TSharedPtr<FJsonObject>* Assets = nullptr;
			FString MeshPath;
			if (Entry->TryGetObjectField(TEXT("assets"), Assets) && (*Assets)->TryGetStringField(TEXT("mesh"), MeshPath))
			{
				Meshes.AddUnique(MeshPath);
			}
		}
	}

	int32 Made = 0, Had = 0, Missing = 0, Failed = 0;
	for (const FString& Path : Meshes)
	{
		USkeletalMesh* Mesh = LoadObject<USkeletalMesh>(nullptr, *Path, nullptr, LOAD_NoWarn);
		if (!Mesh)
		{
			UE_LOG(LogAnimalRagdolls, Warning, TEXT("%s: no mesh (animal-art not run for it?)"), *Path);
			++Missing;
			continue;
		}
		if (Mesh->GetPhysicsAsset())
		{
			++Had;
			continue;
		}
		// Capsules on bones at least 4% of the body long: legs, spine, neck and head, not fingers, ears or fur cards.
		const float Longest = static_cast<float>(Mesh->GetBounds().GetBox().GetSize().GetMax());
		FPhysAssetCreateParams Create;
		Create.MinBoneSize = FMath::Max(1.0f, Longest * 0.04f);
		Create.MinWeldSize = FMath::Max(0.1f, Longest * 0.005f);
		Create.GeomType = EFG_Sphyl;
		Create.VertWeight = EVW_DominantWeight;
		Create.bAutoOrientToBone = true;
		Create.bCreateConstraints = true;
		Create.bWalkPastSmall = true;
		Create.bBodyForAll = false;
		Create.AngularConstraintMode = ACM_Limited;

		const FString AssetName = Mesh->GetName() + TEXT("_PhysicsAsset");
		const FString PackageName = FPackageName::GetLongPackagePath(Mesh->GetOutermost()->GetName()) / AssetName;
		UPackage* Package = CreatePackage(*PackageName);
		Package->FullyLoad();  // a mesh made afresh may have lost its asset while the old file is still there
		UPhysicsAsset* Asset = NewObject<UPhysicsAsset>(Package, *AssetName, RF_Public | RF_Standalone);
		FText Error;
		if (!FPhysicsAssetUtils::CreateFromSkeletalMesh(Asset, Mesh, Create, Error, true, false) || Asset->SkeletalBodySetups.IsEmpty())
		{
			UE_LOG(LogAnimalRagdolls, Error, TEXT("%s: no physics asset made: %s"), *Path, *Error.ToString());
			++Failed;
			continue;
		}
		FAssetRegistryModule::AssetCreated(Asset);
		const bool bSaved = AnimalRagdollSave(Asset) && AnimalRagdollSave(Mesh);
		UE_LOG(LogAnimalRagdolls, Display, TEXT("%s: %d bodies, %d joints (bones over %.0f cm)%s"), *Path, Asset->SkeletalBodySetups.Num(),
			Asset->ConstraintSetup.Num(), Create.MinBoneSize, bSaved ? TEXT("") : TEXT(" NOT SAVED"));
		Made += bSaved ? 1 : 0;
		Failed += bSaved ? 0 : 1;
	}
	UE_LOG(LogAnimalRagdolls, Display, TEXT("AnimalRagdolls %s: %d made, %d had one, %d meshes missing, %d failed"), Failed ? TEXT("FAILED") : TEXT("done"),
		Made, Had, Missing, Failed);
	return Failed ? 1 : 0;
}
