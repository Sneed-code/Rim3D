#include "AnimalArtCommandlet.h"

#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/Skeleton.h"
#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Engine/SkeletalMesh.h"
#include "IAssetTools.h"
#include "JellyArt.h"
#include "LampArt.h"
#include "Engine/Texture.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "InterchangeGenericAssetsPipeline.h"
#include "InterchangeGenericMeshPipeline.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "ReferenceSkeleton.h"
#include "ObjectTools.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogAnimalArt, Log, All);

namespace
{
	const TCHAR* const AnimalArtRoot = TEXT("/Game/Rim3D/Generated/Animals/");

	bool AnimalArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	// Moves an imported asset to <folder>/<NewName> (the name the game loads) and saves it there.
	bool AnimalArtRename(IAssetTools& Tools, UObject* Object, const FString& Folder, const FString& NewName)
	{
		// Compare the package, not just the name: a GLB named like its model imports a mesh already called <model>,
		// but in the import's own subfolder, not at <folder>/<model> where the game loads it.
		if (Object->GetOutermost()->GetName() != Folder / NewName)
		{
			if (!Tools.RenameAssets({FAssetRenameData(Object, Folder, NewName)}))
			{
				UE_LOG(LogAnimalArt, Error, TEXT("Cannot rename %s to %s"), *Object->GetPathName(), *NewName);
				return false;
			}
		}
		return AnimalArtSave(Object);
	}

	/**
	 * Logs each imported material's parameters and, for an entry with "albedo" (the colour texture's asset name),
	 * makes the colour come through: some FBX files bring a black diffuse colour or leave the colour map empty.
	 */
	bool AnimalArtFixMaterials(USkeletalMesh* Mesh, const FString& Folder, const TSharedPtr<FJsonObject>& Entry)
	{
		// "albedo" is a picture file (repo-relative) imported next to the mesh as the body's colour map.
		FString AlbedoFile;
		const bool bFix = Entry->TryGetStringField(TEXT("albedo"), AlbedoFile);
		UTexture* Albedo = nullptr;
		if (bFix)
		{
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), AlbedoFile));
			Task->DestinationPath = Folder;
			Task->bAutomated = true;
			Task->bReplaceExisting = true;
			Task->bSave = true;
			FAssetToolsModule::GetModule().Get().ImportAssetTasks({Task});
			for (UObject* Object : Task->GetObjects())
			{
				Albedo = Albedo ? Albedo : Cast<UTexture>(Object);
			}
			if (!Albedo)
			{
				UE_LOG(LogAnimalArt, Error, TEXT("%s: cannot import the colour map %s"), *Mesh->GetName(), *Task->Filename);
				return false;
			}
		}
		if (const TSharedPtr<FJsonObject>* Jelly = nullptr; Entry->TryGetObjectField(TEXT("jelly"), Jelly))  // one sees into it (JellyArt.h)
		{
			UMaterial* Clear = JellyArt::Make(*Mesh, Folder, **Jelly);
			if (!Clear)
			{
				UE_LOG(LogAnimalArt, Error, TEXT("%s: cannot make its skin see-through"), *Mesh->GetName());
				return false;
			}
			AnimalArtSave(Clear);
			TArray<FSkeletalMaterial> Slots = Mesh->GetMaterials();
			Slots[0].MaterialInterface = Clear;
			Mesh->SetMaterials(Slots);
			AnimalArtSave(Mesh);
		}
		if (LampArt::Bind(Mesh))  // a machine's lamps and eyes (docs/design/lamps.md)
		{
			AnimalArtSave(Mesh);
		}
		for (const FSkeletalMaterial& Slot : Mesh->GetMaterials())
		{
			UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Slot.MaterialInterface);
			// A plain material made by the import in the model's own folder (the capybara's "Piel") needs the skeletal and
			// morph-target usage ticked, or the game draws the grey default material on the animal.
			if (UMaterial* Plain = Cast<UMaterial>(Slot.MaterialInterface); Plain && Plain->GetPathName().StartsWith(Folder) &&
				(!Plain->bUsedWithSkeletalMesh || !Plain->bUsedWithMorphTargets))
			{
				Plain->bUsedWithSkeletalMesh = true;
				Plain->bUsedWithMorphTargets = true;
				Plain->PostEditChange();
				AnimalArtSave(Plain);
				UE_LOG(LogAnimalArt, Display, TEXT("%s: material %s gets the skeletal and morph target usage"), *Mesh->GetName(), *Plain->GetName());
				continue;
			}
			if (!Instance)
			{
				UE_LOG(LogAnimalArt, Display, TEXT("%s: material %s is not an instance"), *Mesh->GetName(), Slot.MaterialInterface ? *Slot.MaterialInterface->GetPathName() : TEXT("none"));
				continue;
			}
			FString Info = FString::Printf(TEXT("parent %s;"), Instance->Parent ? *Instance->Parent->GetName() : TEXT("none"));
			bool bChanged = false;
			// The engine's FBX master has no skeletal or morph-target usage flags and cannot be changed: without them
			// the game draws the default material. A copy in the model's folder gets them, and the instances use it.
			UMaterial* Base = Instance->GetMaterial();
			const bool bFbx = Entry->GetStringField(TEXT("file")).EndsWith(TEXT(".fbx"), ESearchCase::IgnoreCase);
			if ((bFix || bFbx) && Base && Base->GetPathName().StartsWith(TEXT("/Interchange")))
			{
				const FString CopyName = Base->GetName() + TEXT("_R3D");
				UMaterial* Copy = LoadObject<UMaterial>(nullptr, *(Folder / CopyName + TEXT(".") + CopyName), nullptr, LOAD_Quiet | LOAD_NoWarn);
				if (!Copy)
				{
					Copy = Cast<UMaterial>(FAssetToolsModule::GetModule().Get().DuplicateAsset(CopyName, Folder, Base));
					if (Copy)
					{
						Copy->bUsedWithSkeletalMesh = true;
						Copy->bUsedWithMorphTargets = true;
						Copy->PostEditChange();
						AnimalArtSave(Copy);
					}
				}
				if (Copy)
				{
					Instance->SetParentEditorOnly(Copy);
					bChanged = true;
				}
				else
				{
					UE_LOG(LogAnimalArt, Error, TEXT("%s: cannot copy %s"), *Mesh->GetName(), *Base->GetPathName());
				}
			}
			TArray<FMaterialParameterInfo> Infos;
			TArray<FGuid> Ids;
			Instance->GetAllTextureParameterInfo(Infos, Ids);
			for (const FMaterialParameterInfo& P : Infos)
			{
				UTexture* Value = nullptr;
				Instance->GetTextureParameterValue(P, Value);
				Info += FString::Printf(TEXT(" tex %s=%s;"), *P.Name.ToString(), Value ? *Value->GetName() : TEXT("none"));
				const FString N = P.Name.ToString();
				const bool bColour = N.Contains(TEXT("Diffuse")) || N.Contains(TEXT("BaseColor")) || N.Contains(TEXT("Albedo"));
				if (bFix && bColour && Slot.MaterialSlotName.ToString().Contains(TEXT("Body")) && Value != Albedo)
				{
					Instance->SetTextureParameterValueEditorOnly(P, Albedo);
					bChanged = true;
				}
			}
			Instance->GetAllVectorParameterInfo(Infos, Ids);
			for (const FMaterialParameterInfo& P : Infos)
			{
				FLinearColor Value;
				Instance->GetVectorParameterValue(P, Value);
				Info += FString::Printf(TEXT(" vec %s=(%.2f %.2f %.2f);"), *P.Name.ToString(), Value.R, Value.G, Value.B);
				const FString N = P.Name.ToString();
				if (bFix && (N.Contains(TEXT("Diffuse")) || N.Contains(TEXT("BaseColor"))) && Value.R + Value.G + Value.B < 0.15f)
				{
					Instance->SetVectorParameterValueEditorOnly(P, FLinearColor::White);
					bChanged = true;
				}
			}
			Instance->GetAllScalarParameterInfo(Infos, Ids);
			for (const FMaterialParameterInfo& P : Infos)
			{
				float Value = 0.0f;
				Instance->GetScalarParameterValue(P, Value);
				Info += FString::Printf(TEXT(" num %s=%.2f;"), *P.Name.ToString(), Value);
				const FString N = P.Name.ToString();
				if (bFix && (N.Contains(TEXT("Metallic")) && !N.Contains(TEXT("Map"))) && Value > 0.5f)
				{
					Instance->SetScalarParameterValueEditorOnly(P, 0.0f);
					bChanged = true;
				}
				// "materialNumbers": {"<parameter>": value} sets numbers on every material of the model.
				double Wanted = 0.0;
				if (const TSharedPtr<FJsonObject>* Numbers = nullptr; Entry->TryGetObjectField(TEXT("materialNumbers"), Numbers) && (*Numbers)->TryGetNumberField(N, Wanted) && !FMath::IsNearlyEqual(Value, static_cast<float>(Wanted)))
				{
					Instance->SetScalarParameterValueEditorOnly(P, static_cast<float>(Wanted));
					bChanged = true;
				}
			}
			UE_LOG(LogAnimalArt, Display, TEXT("%s: material %s (slot %s): %s%s"), *Mesh->GetName(), *Instance->GetName(), *Slot.MaterialSlotName.ToString(), *Info, bChanged ? TEXT(" -> fixed") : TEXT(""));
			if (bChanged)
			{
				Instance->PostEditChange();
				AnimalArtSave(Instance);
			}
		}
		return true;
	}

	/**
	 * `clampBoneScale`: N puts back the bind pose's scale on any bone whose animated scale is more than N times off it. The
	 * capybara's leg IK/stretch bones are 0.001 in the bind pose but about 0.105 in its clips, so the legs were drawn as
	 * tree-high grey pillars (sneed 2026-11-24, "gigantic animal silhouettes").
	 */
	void AnimalArtClampBoneScale(const USkeletalMesh* Mesh, UAnimSequence* Clip, double Limit)
	{
		const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
		const IAnimationDataModel* Data = Clip->GetDataModel();
		IAnimationDataController& Controller = Clip->GetController();
		TArray<FName> Tracks;
		Data->GetBoneTrackNames(Tracks);
		int32 Fixed = 0;
		Controller.OpenBracket(FText::FromString(TEXT("Clamp bone scale")), false);
		for (const FName Track : Tracks)
		{
			const int32 Bone = Ref.FindBoneIndex(Track);
			if (Bone == INDEX_NONE)
			{
				continue;
			}
			const FVector BindScale = Ref.GetRefBonePose()[Bone].GetScale3D();
			TArray<FTransform> Keys;
			Data->GetBoneTrackTransforms(Track, Keys);
			bool bOff = false;
			for (const FTransform& Key : Keys)
			{
				const double Ratio = FMath::Max(Key.GetScale3D().GetAbsMax(), 1e-9) / FMath::Max(BindScale.GetAbsMax(), 1e-9);
				bOff = bOff || Ratio > Limit || Ratio < 1.0 / Limit;
			}
			if (!bOff)
			{
				continue;
			}
			TArray<FVector3f> Positions;
			TArray<FQuat4f> Rotations;
			TArray<FVector3f> Scales;
			for (const FTransform& Key : Keys)
			{
				Positions.Add(FVector3f(Key.GetTranslation()));
				Rotations.Add(FQuat4f(Key.GetRotation()));
				Scales.Add(FVector3f(BindScale));
			}
			Controller.SetBoneTrackKeys(Track, Positions, Rotations, Scales, false);
			++Fixed;
		}
		Controller.CloseBracket(false);
		UE_LOG(LogAnimalArt, Display, TEXT("%s: %d bones given back their bind pose scale"), *Clip->GetName(), Fixed);
	}

	/**
	 * One realistic model from the art table's `imports` (glTF from assets/raw/sketchfab): imports it into
	 * <root>/<model>, names the mesh <model> and the clips <model>AnimalArmature_<role> like the Quaternius ones.
	 */
	bool AnimalArtImportGltf(IAssetTools& Tools, const TSharedPtr<FJsonObject>& Entry)
	{
		const FString Model = Entry->GetStringField(TEXT("model"));
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT(".."), Entry->GetStringField(TEXT("file"))));
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogAnimalArt, Error, TEXT("%s is missing (sneed's Sketchfab download, assets/raw/sketchfab)"), *File);
			return false;
		}
		const FString Folder = FString(AnimalArtRoot) + Model;
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(Folder), false, true);
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = Folder;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = true;
		// The body, eyes, tongue, teeth and fur cards are separate skinned parts in these files: one mesh for all of them.
		UInterchangeGenericAssetsPipeline* Pipeline = NewObject<UInterchangeGenericAssetsPipeline>();
		if (Pipeline->MeshPipeline)
		{
			Pipeline->MeshPipeline->CombineSkeletalMeshesBehavior = EInterchangeCombineSkeletalMeshesBehavior::BySkeleton;
		}
		Task->Options = Pipeline;
		Tools.ImportAssetTasks({Task});

		TArray<USkeletalMesh*> Meshes;
		TArray<UAnimSequence*> Clips;
		int32 Skeletons = 0;
		for (UObject* Object : Task->GetObjects())
		{
			if (USkeletalMesh* Mesh = Cast<USkeletalMesh>(Object)) { Meshes.Add(Mesh); }
			if (UAnimSequence* Clip = Cast<UAnimSequence>(Object)) { Clips.Add(Clip); }
			Skeletons += Cast<USkeleton>(Object) ? 1 : 0;
		}
		if (Meshes.IsEmpty())
		{
			// Some importers hand back nothing: look in the folder.
			TArray<FAssetData> Found;
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssetsByPath(FName(*Folder), Found, true);
			for (const FAssetData& Data : Found)
			{
				UObject* Object = Data.GetAsset();
				if (USkeletalMesh* Mesh = Cast<USkeletalMesh>(Object)) { Meshes.Add(Mesh); }
				if (UAnimSequence* Clip = Cast<UAnimSequence>(Object)) { Clips.Add(Clip); }
				Skeletons += Cast<USkeleton>(Object) ? 1 : 0;
			}
		}
		// `skipMeshes`: parts left out (the iguana's tongue, imported as Object_193, sits hundreds of metres from the body and hides the scene).
		if (const TArray<TSharedPtr<FJsonValue>>* Skip = nullptr; Entry->TryGetArrayField(TEXT("skipMeshes"), Skip))
		{
			Meshes.RemoveAll([Skip, &Model](const USkeletalMesh* Mesh)
			{
				for (const TSharedPtr<FJsonValue>& Word : *Skip)
				{
					if (Mesh->GetName().Contains(Word->AsString()))
					{
						UE_LOG(LogAnimalArt, Display, TEXT("%s: left out %s"), *Model, *Mesh->GetName());
						return true;
					}
				}
				return false;
			});
		}
		FString Names;
		for (const UAnimSequence* Clip : Clips)
		{
			Names += (Names.IsEmpty() ? TEXT("") : TEXT(", ")) + FString::Printf(TEXT("%s (%.1f s)"), *Clip->GetName(), Clip->GetPlayLength());
		}
		UE_LOG(LogAnimalArt, Display, TEXT("%s: %d skeletal mesh, %d skeleton, %d clips: %s"), *Model, Meshes.Num(), Skeletons, Clips.Num(), *Names);
		if (Meshes.IsEmpty())
		{
			UE_LOG(LogAnimalArt, Error, TEXT("%s: the import made no skeletal mesh"), *Model);
			return false;
		}
		// If the parts did not combine, the body is the main mesh (<model>) and the rest are <model>_Part<N>, drawn
		// on the same skeleton following the body (ASimAnimalActor).
		Meshes.Sort([](const USkeletalMesh& A, const USkeletalMesh& B)
		{
			const bool bBodyA = A.GetName().Contains(TEXT("Body")), bBodyB = B.GetName().Contains(TEXT("Body"));
			return bBodyA != bBodyB ? bBodyA : A.GetBounds().SphereRadius > B.GetBounds().SphereRadius;
		});
		bool bOk = AnimalArtRename(Tools, Meshes[0], Folder, Model);
		for (int32 Part = 1; Part < Meshes.Num(); ++Part)
		{
			UE_LOG(LogAnimalArt, Display, TEXT("%s: part %d is %s"), *Model, Part - 1, *Meshes[Part]->GetName());
			bOk = AnimalArtRename(Tools, Meshes[Part], Folder, FString::Printf(TEXT("%s_Part%d"), *Model, Part - 1)) && bOk;
		}
		const FBox Box = Meshes[0]->GetBounds().GetBox();
		UE_LOG(LogAnimalArt, Display, TEXT("%s: mesh %.2f x %.2f x %.2f m, %d materials"), *Model, Box.GetSize().X / 100.0, Box.GetSize().Y / 100.0,
			Box.GetSize().Z / 100.0, Meshes[0]->GetMaterials().Num());
		bOk = AnimalArtFixMaterials(Meshes[0], Folder, Entry) && bOk;
		const TSharedPtr<FJsonObject>* Roles = nullptr;
		if (Entry->TryGetObjectField(TEXT("clips"), Roles))
		{
			// A clip that serves several roles (the cobra's one slither for idle, walk and gallop) is renamed for the
			// first and copied for the others, which can't find it by its old name any more.
			TMap<FString, UAnimSequence*> Taken;
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Role : (*Roles)->Values)
			{
				const FString Wanted = Role.Value->AsString();
				if (UAnimSequence** Earlier = Taken.Find(Wanted))
				{
					const FString CopyName = Model + TEXT("AnimalArmature_") + Role.Key;
					// A copy left by an earlier run would keep the old motion: replace it.
					if (UObject* Old = LoadObject<UObject>(nullptr, *(Folder / CopyName + TEXT(".") + CopyName), nullptr, LOAD_NoWarn | LOAD_Quiet))
					{
						ObjectTools::ForceDeleteObjects({Old}, false);
					}
					UAnimSequence* Copy = Cast<UAnimSequence>(Tools.DuplicateAsset(CopyName, Folder, *Earlier));
					if (!Copy)
					{
						UE_LOG(LogAnimalArt, Error, TEXT("%s: cannot copy %s for %s"), *Model, *(*Earlier)->GetName(), *Role.Key);
						bOk = false;
						continue;
					}
					bOk = AnimalArtSave(Copy) && bOk;
					continue;
				}
				UAnimSequence* Match = nullptr;
				for (UAnimSequence* Clip : Clips)
				{
					// Importers prefix clip names with the file or mesh name; the glTF animation name is at the end. The
					// shortest name that ends in the wanted one wins, so "Run" picks "Bear_Run", not "Trans_Stand_to_Run".
					if ((Clip->GetName().Equals(Wanted, ESearchCase::IgnoreCase) || Clip->GetName().EndsWith(Wanted, ESearchCase::IgnoreCase)) &&
						(!Match || Clip->GetName().Len() < Match->GetName().Len()))
					{
						Match = Clip;
					}
				}
				if (!Match)
				{
					UE_LOG(LogAnimalArt, Error, TEXT("%s: no clip named %s for %s"), *Model, *Wanted, *Role.Key);
					bOk = false;
					continue;
				}
				if (double Limit = 0.0; Entry->TryGetNumberField(TEXT("clampBoneScale"), Limit) && Limit > 1.0)
				{
					AnimalArtClampBoneScale(Meshes[0], Match, Limit);
				}
				bOk = AnimalArtRename(Tools, Match, Folder, Model + TEXT("AnimalArmature_") + Role.Key) && bOk;
				Taken.Add(Wanted, Match);
			}
		}
		return bOk;
	}

	// ---------------------------------------------------------------------------------------------------------------
	// Tack (docs/design/riding.md): saddles, bridles and reins from tools/animals/tack.py, drawn on the animal's own pose.

	/** Where each bone of a skeleton rests, in the mesh's own space. */
	TArray<FTransform> AnimalArtTackRest(const FReferenceSkeleton& Ref)
	{
		TArray<FTransform> Rest;
		for (int32 Bone = 0; Bone < Ref.GetNum(); ++Bone)
		{
			const int32 Parent = Ref.GetParentIndex(Bone);
			Rest.Add(Parent == INDEX_NONE ? Ref.GetRefBonePose()[Bone] : Ref.GetRefBonePose()[Bone] * Rest[Parent]);
		}
		return Rest;
	}

	/**
	 * Gives the tack's bones exactly the rest places of the body's bones of the same name: it is drawn with the body's pose,
	 * and a bone that rests turned another way (Blender turns the elephant's) would throw its piece of leather about.
	 */
	void AnimalArtTackRebind(USkeletalMesh* Tack, const USkeletalMesh& Animal)
	{
		const TArray<FTransform> BodyRest = AnimalArtTackRest(Animal.GetRefSkeleton());
		FReferenceSkeleton& Ref = Tack->GetRefSkeleton();
		const TArray<FTransform> Old = AnimalArtTackRest(Ref);
		TArray<FTransform> New = Old;
		int32 Same = 0;
		double Moved = 0.0, Turned = 0.0;
		for (int32 Bone = 0; Bone < Ref.GetNum(); ++Bone)
		{
			if (const int32 There = Animal.GetRefSkeleton().FindBoneIndex(Ref.GetBoneName(Bone)); There != INDEX_NONE)
			{
				New[Bone] = BodyRest[There];
				++Same;
				Moved = FMath::Max(Moved, FVector::Dist(New[Bone].GetLocation(), Old[Bone].GetLocation()));
				Turned = FMath::Max(Turned, FMath::RadiansToDegrees(New[Bone].GetRotation().AngularDistance(Old[Bone].GetRotation())));
			}
		}
		{
			FReferenceSkeletonModifier Modifier(Ref, Tack->GetSkeleton());
			for (int32 Bone = 0; Bone < New.Num(); ++Bone)
			{
				const int32 Parent = Ref.GetParentIndex(Bone);
				Modifier.UpdateRefPoseTransform(Bone, Parent == INDEX_NONE ? New[Bone] : New[Bone].GetRelativeTransform(New[Parent]));
			}
		}
		Tack->GetRefBasesInvMatrix().Empty();
		Tack->CalculateInvRefMatrices();
		// The bones should rest in the same places; far off means it was made for another body.
		UE_LOG(LogAnimalArt, Display, TEXT("%s: %d of %d bones are the body's, moved up to %.1f cm, turned up to %.0f degrees"), *Tack->GetName(), Same, New.Num(), Moved, Turned);
		if (Moved > 2.0 || Same < 4)
		{
			UE_LOG(LogAnimalArt, Warning, TEXT("%s does not fit %s: make it again with tools/animals/tack.py"), *Tack->GetName(), *Animal.GetName());
		}
	}

	/**
	 * Imports assets/raw/tack/<model>_<piece>.glb to <root>/<model>_Tack/<model>_<piece>, all in the first one's material. With
	 * `bPacks` what it wears in a goods convoy instead (`packs`, tools/wagon/fit_packs.py): assets/raw/packs, <model>_Packs, each
	 * piece in its own materials.
	 */
	bool AnimalArtImportTack(IAssetTools& Tools, const TSharedPtr<FJsonObject>& Entry, bool bPacks)
	{
		const FString Model = Entry->GetStringField(TEXT("model"));
		FString BodyPath = FString(AnimalArtRoot) / Model / Model;
		if (const TSharedPtr<FJsonObject>* Assets = nullptr; Entry->TryGetObjectField(TEXT("assets"), Assets))
		{
			BodyPath = (*Assets)->GetStringField(TEXT("mesh"));
		}
		const USkeletalMesh* Animal = LoadObject<USkeletalMesh>(nullptr, *(BodyPath + TEXT(".") + FPaths::GetBaseFilename(BodyPath)));
		if (!Animal)
		{
			UE_LOG(LogAnimalArt, Error, TEXT("%s: no body at %s to put its tack on"), *Model, *BodyPath);
			return false;
		}
		const FString Folder = FString(AnimalArtRoot) + Model + (bPacks ? TEXT("_Packs") : TEXT("_Tack"));
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(Folder), false, true);
		TArray<FSkeletalMaterial> Shared;
		bool bOk = true;
		TArray<FString> Pieces = {TEXT("Tack"), TEXT("Tack_ReinsHeld"), TEXT("Tack_ReinsRest"), TEXT("Tack_Mid"), TEXT("Tack_Far")};
		if (bPacks)
		{
			Pieces.Reset();
			for (const TSharedPtr<FJsonValue>& Value : Entry->GetArrayField(TEXT("packs")))
			{
				Pieces.Add(Value->AsString());
			}
		}
		for (const FString& Piece : Pieces)
		{
			const FString Name = Model + TEXT("_") + Piece;
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), bPacks ? TEXT("../assets/raw/packs") : TEXT("../assets/raw/tack"), Name + TEXT(".glb")));
			if (!FPaths::FileExists(File))
			{
				// An elephant is steered without reins; the rest every animal has.
				if (!Piece.Contains(TEXT("Reins")))
				{
					UE_LOG(LogAnimalArt, Error, TEXT("%s is missing: the art step %s makes it"), *File, bPacks ? TEXT("convoy-packs") : TEXT("animal-tack"));
					bOk = false;
				}
				continue;
			}
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = File;
			Task->DestinationPath = Folder / Piece;
			Task->bAutomated = true;
			Task->bReplaceExisting = true;
			Task->bSave = true;
			Tools.ImportAssetTasks({Task});
			TArray<FAssetData> Found;
			FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().GetAssetsByPath(FName(*Task->DestinationPath), Found, true);
			USkeletalMesh* Mesh = nullptr;
			for (UObject* Object : Task->GetObjects())
			{
				Mesh = Mesh ? Mesh : Cast<USkeletalMesh>(Object);
			}
			for (const FAssetData& Data : Found)
			{
				Mesh = Mesh ? Mesh : Cast<USkeletalMesh>(Data.GetAsset());
			}
			if (!Mesh)
			{
				UE_LOG(LogAnimalArt, Error, TEXT("%s: the import made no skeletal mesh"), *Name);
				bOk = false;
				continue;
			}
			AnimalArtTackRebind(Mesh, *Animal);
			if (bPacks)
			{
				// Their own materials, straight from the file.
			}
			else if (Shared.IsEmpty())
			{
				Shared = Mesh->GetMaterials();
			}
			else
			{
				TArray<FSkeletalMaterial> Slots = Mesh->GetMaterials();
				for (FSkeletalMaterial& Slot : Slots)
				{
					Slot.MaterialInterface = Shared[0].MaterialInterface;
				}
				Mesh->SetMaterials(Slots);
			}
			Mesh->PostEditChange();
			const FVector Size = Mesh->GetBounds().GetBox().GetSize();
			UE_LOG(LogAnimalArt, Display, TEXT("%s: %.2f x %.2f x %.2f m, %d materials"), *Name, Size.X / 100.0, Size.Y / 100.0, Size.Z / 100.0, Mesh->GetMaterials().Num());
			bOk = AnimalArtRename(Tools, Mesh, Folder, Name) && bOk;
		}
		return bOk;
	}
}

UAnimalArtCommandlet::UAnimalArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UAnimalArtCommandlet::Main(const FString& Params)
{
	FString Text;
	const FString ListFile = FPaths::Combine(FPaths::ProjectDir(), TEXT("../assets/animal_art.json"));
	if (!FFileHelper::LoadFileToString(Text, *FPaths::ConvertRelativePathToFull(ListFile)))
	{
		UE_LOG(LogAnimalArt, Error, TEXT("Cannot read %s"), *ListFile);
		return 1;
	}
	TSharedPtr<FJsonObject> Root;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogAnimalArt, Error, TEXT("Cannot parse %s"), *ListFile);
		return 1;
	}

	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Failed = 0;
	// -Models=A,B imports only those (either list); with no -Models every model is imported.
	FString Only;
	FParse::Value(*Params, TEXT("Models="), Only, false);
	TArray<FString> OnlyList;
	Only.ParseIntoArray(OnlyList, TEXT(","));
	const auto Wanted = [&OnlyList](const FString& Model) { return OnlyList.IsEmpty() || OnlyList.Contains(Model); };

	const TArray<TSharedPtr<FJsonValue>>* Imports = nullptr;
	if (Root->TryGetArrayField(TEXT("imports"), Imports))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Imports)
		{
			// An entry with `assets` instead of `file` is already in Unreal's format (a Fab pack): nothing to import.
			if (Value->AsObject()->HasField(TEXT("file")) && Wanted(Value->AsObject()->GetStringField(TEXT("model"))) && !AnimalArtImportGltf(Tools, Value->AsObject()))
			{
				++Failed;
			}
			if (Value->AsObject()->HasField(TEXT("tack")) && Wanted(Value->AsObject()->GetStringField(TEXT("model"))) && !AnimalArtImportTack(Tools, Value->AsObject(), false))
			{
				++Failed;
			}
			if (Value->AsObject()->HasField(TEXT("packs")) && Wanted(Value->AsObject()->GetStringField(TEXT("model"))) && !AnimalArtImportTack(Tools, Value->AsObject(), true))
			{
				++Failed;
			}
		}
	}
	for (const TSharedPtr<FJsonValue>& Value : Root->GetArrayField(TEXT("models")))
	{
		const FString Model = Value->AsString();
		if (!Wanted(Model))
		{
			continue;
		}
		const FString File = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("ThirdParty/Animals"), Model + TEXT(".fbx"));
		if (!FPaths::FileExists(File))
		{
			UE_LOG(LogAnimalArt, Error, TEXT("%s is not downloaded: run python tools/animal_art.py"), *File);
			++Failed;
			continue;
		}
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = FString(AnimalArtRoot) + Model;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = true;
		Tools.ImportAssetTasks({Task});
		int32 Meshes = 0, Anims = 0, Skeletons = 0;
		for (UObject* Object : Task->GetObjects())
		{
			Meshes += Cast<USkeletalMesh>(Object) ? 1 : 0;
			Anims += Cast<UAnimSequence>(Object) ? 1 : 0;
			Skeletons += Cast<USkeleton>(Object) ? 1 : 0;
		}
		// A re-import reuses the skeleton made the first time (none new among the objects): the mesh's own skeleton counts.
		bool bHasSkeleton = Skeletons > 0;
		for (UObject* Object : Task->GetObjects())
		{
			const USkeletalMesh* Mesh = Cast<USkeletalMesh>(Object);
			bHasSkeleton = bHasSkeleton || (Mesh && Mesh->GetSkeleton());
		}
		UE_LOG(LogAnimalArt, Display, TEXT("%s: %d skeletal mesh, %d skeleton (%s), %d animations"), *Model, Meshes, Skeletons,
			bHasSkeleton ? TEXT("has one") : TEXT("NONE"), Anims);
		if (Meshes == 0 || !bHasSkeleton)
		{
			++Failed;
		}
	}
	UE_LOG(LogAnimalArt, Display, TEXT("AnimalArt %s"), Failed ? TEXT("FAILED") : TEXT("done"));
	return Failed ? 1 : 0;
}
