#include "MakeHumanArtCommandlet.h"

#include "AnimationRuntime.h"
#include "BoneContainer.h"
#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkinnedAssetCommon.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "Animation/Skeleton.h"
#include "Engine/Texture2D.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "Factories/FbxAnimSequenceImportData.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "Factories/TextureFactory.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "ImageCore.h"
#include "Engine/SubsurfaceProfile.h"
#include "Factories/MaterialFactoryNew.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptation.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Dom/JsonObject.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Retargeter/IKRetargeter.h"
#include "RetargetEditor/IKRetargeterController.h"
#include "Rig/IKRigDefinition.h"
#include "RigEditor/IKRigController.h"
#include "RigEditor/IKRigDefinitionFactory.h"
#include "Animation/AnimSequence.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "RetargetEditor/IKRetargetBatchOperation.h"
#include "UObject/Package.h"
#include "SkeletalMeshEditorSubsystem.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

#include "EyeTurn.h"
#include "HarpyArt.h"
#include "HarpyMaterials.h"
#include "KinMaterials.h"
#include "RaceMaterials.h"
#include "MakeHumanArt.h"
#include "GarmentCoverData.h"
#include "PawnLooks.h"
#include "SkinBloodMaterial.h"
#include "StretchMaterials.h"

DEFINE_LOG_CATEGORY_STATIC(LogMakeHumanArt, Log, All);

namespace
{
	const TCHAR* const MhSourceRig = TEXT("/Game/Characters/UEFN_Mannequin/Rigs/IK_UEFN_Mannequin.IK_UEFN_Mannequin");
	// The UE4 mannequin's IK rig and its retargeter from the game's (UEFN) mannequin: MPFB's game engine skeleton uses the
	// UE4 mannequin's bone names, so copies of these, pointed at a MakeHuman mesh, are its rig and retargeter.
	const TCHAR* const MhTemplateRig = TEXT("/Game/Characters/UE4_Mannequin/Rigs/IK_UE4_Mannequin_Retarget.IK_UE4_Mannequin_Retarget");
	const TCHAR* const MhTemplateRetargeter = TEXT("/Game/Characters/UE4_Mannequin/Rigs/RTG_UEFN_to_UE4_Mannequin.RTG_UEFN_to_UE4_Mannequin");
	const TCHAR* const MhGenericRetargetAnim = TEXT("/Game/Blueprints/RetargetedCharacters/ABP_GenericRetarget.ABP_GenericRetarget_C");
	const TCHAR* const MhUE4MannequinBlueprint = TEXT("/Game/Blueprints/RetargetedCharacters/BP_UE4_Mannequin.BP_UE4_Mannequin_C");

	/** What the bodies share (materials, textures): made in this run, or by the run for the body before it (-Body). */
	template <typename T>
	T* MhAlreadyMade(const FString& Path)
	{
		if (T* Here = FindObject<T>(nullptr, *Path))
		{
			return Here;
		}
		return FPackageName::DoesPackageExist(FPackageName::ObjectPathToPackageName(Path)) ? LoadObject<T>(nullptr, *Path) : nullptr;
	}

	bool MhSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogMakeHumanArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	void MhLogProperties(const UStruct* Struct, const void* Container, const TCHAR* Indent)
	{
		for (TFieldIterator<FProperty> It(Struct); It; ++It)
		{
			FString Value;
			It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(Container), nullptr, nullptr, PPF_None);
			UE_LOG(LogMakeHumanArt, Display, TEXT("%s%s %s = %s"), Indent, *It->GetCPPType(), *It->GetName(), *Value.Left(200));
		}
	}

	int32 MhProbe()
	{
		// -ProbeAnim=<path>,<path>: the first bones' reference pose and their frame-0 pose in each animation.
		FString AnimPaths;
		if (FParse::Value(FCommandLine::Get(), TEXT("ProbeAnim="), AnimPaths, false))
		{
			TArray<FString> Paths;
			AnimPaths.ParseIntoArray(Paths, TEXT(","));
			for (const FString& Path : Paths)
			{
				if (UIKRigDefinition* ProbeRig = LoadObject<UIKRigDefinition>(nullptr, *Path))
				{
					UE_LOG(LogMakeHumanArt, Display, TEXT("Probe rig %s: root %s"), *Path, *ProbeRig->GetPelvis().ToString());
					for (const FBoneChain& Chain : ProbeRig->GetRetargetChains())
					{
						UE_LOG(LogMakeHumanArt, Display, TEXT("  chain %s: %s .. %s"), *Chain.ChainName.ToString(), *Chain.StartBone.BoneName.ToString(), *Chain.EndBone.BoneName.ToString());
					}
					continue;
				}
				if (UIKRetargeter* ProbeRtg = LoadObject<UIKRetargeter>(nullptr, *Path))
				{
					UIKRetargeterController* ProbeController = UIKRetargeterController::GetController(ProbeRtg);
					for (int32 Op = 0; Op < ProbeController->GetNumRetargetOps(); ++Op)
					{
						FInstancedStruct* Struct = ProbeController->GetRetargetOpStructAtIndex(Op);
						FString Text;
						if (Struct && Struct->GetScriptStruct())
						{
							Struct->GetScriptStruct()->ExportText(Text, Struct->GetMemory(), nullptr, nullptr, PPF_None, nullptr);
						}
						UE_LOG(LogMakeHumanArt, Display, TEXT("  op %d %s %s: %s"), Op, Struct && Struct->GetScriptStruct() ? *Struct->GetScriptStruct()->GetName() : TEXT("?"),
							ProbeController->GetRetargetOpEnabled(Op) ? TEXT("on") : TEXT("off"), *Text.Left(1500));
					}
					continue;
				}
				UAnimSequence* Seq = LoadObject<UAnimSequence>(nullptr, *Path);
				if (!Seq || !Seq->GetSkeleton())
				{
					if (USkeletalMesh* ProbeMesh = LoadObject<USkeletalMesh>(nullptr, *Path))
					{
						const FReferenceSkeleton& MeshRef = ProbeMesh->GetRefSkeleton();
						UE_LOG(LogMakeHumanArt, Display, TEXT("Probe mesh %s: %d bones"), *Path, MeshRef.GetNum());
						{
							// Which way it faces: its left thigh and left toe in component space.
							TArray<FTransform> G;
							FAnimationRuntime::FillUpComponentSpaceTransforms(MeshRef, MeshRef.GetRefBonePose(), G);
							for (const TCHAR* Bone : {TEXT("LeftUpLeg"), TEXT("thigh_l"), TEXT("LeftToeBase"), TEXT("ball_l"), TEXT("Head"), TEXT("head")})
							{
								const int32 Index = MeshRef.FindBoneIndex(Bone);
								if (Index != INDEX_NONE)
								{
									UE_LOG(LogMakeHumanArt, Display, TEXT("  component %s at %s"), Bone, *G[Index].GetLocation().ToString());
								}
							}
						}
						for (int32 b = 0; b < FMath::Min(6, MeshRef.GetNum()); ++b)
						{
							UE_LOG(LogMakeHumanArt, Display, TEXT("  %s parent %d ref %s rot %s"), *MeshRef.GetBoneName(b).ToString(), MeshRef.GetParentIndex(b),
								*MeshRef.GetRefBonePose()[b].GetTranslation().ToString(), *MeshRef.GetRefBonePose()[b].GetRotation().Rotator().ToString());
						}
						continue;
					}
					UE_LOG(LogMakeHumanArt, Display, TEXT("Probe %s: no animation"), *Path);
					continue;
				}
				const FReferenceSkeleton& Ref = Seq->GetSkeleton()->GetReferenceSkeleton();
				UE_LOG(LogMakeHumanArt, Display, TEXT("Probe %s: %d bones, %d frames"), *Path, Ref.GetNum(), Seq->GetNumberOfSampledKeys());
				// The lean of the body: pelvis (hips) to head in component space, from straight up, over the clip.
				{
					const int32 Pelvis = Ref.FindBoneIndex(TEXT("pelvis")) != INDEX_NONE ? Ref.FindBoneIndex(TEXT("pelvis")) : Ref.FindBoneIndex(TEXT("Hips"));
					const int32 Head = Ref.FindBoneIndex(TEXT("head")) != INDEX_NONE ? Ref.FindBoneIndex(TEXT("head")) : Ref.FindBoneIndex(TEXT("Head"));
					if (Pelvis != INDEX_NONE && Head != INDEX_NONE)
					{
						FString Leans;
						for (int32 k = -1; k <= 8; ++k)
						{
							const FFrameNumber Frame(FMath::Clamp(Seq->GetNumberOfSampledKeys() * k / 8, 0, Seq->GetNumberOfSampledKeys() - 1));
							TArray<FTransform> Component;
							Component.SetNum(Ref.GetNum());
							for (int32 b = 0; b < Ref.GetNum(); ++b)
							{
								const FName Bone = Ref.GetBoneName(b);
								const FTransform Local = k >= 0 && Seq->GetDataModel()->IsValidBoneTrackName(Bone) ? Seq->GetDataModel()->GetBoneTrackTransform(Bone, Frame) : Ref.GetRefBonePose()[b];  // k -1: the reference pose
								const int32 Parent = Ref.GetParentIndex(b);
								Component[b] = Parent == INDEX_NONE ? Local : Local * Component[Parent];
							}
							if (k <= 0)
							{
								FString Chain;
								for (const TCHAR* Name : {TEXT("root"), TEXT("pelvis"), TEXT("spine_01"), TEXT("spine_03"), TEXT("spine_05"), TEXT("neck_01"), TEXT("MixamoRig"), TEXT("Hips"), TEXT("Spine"), TEXT("Spine1"), TEXT("Spine2"), TEXT("Neck"), TEXT("head"), TEXT("Head")})
								{
									const int32 Index = Ref.FindBoneIndex(Name);
									if (Index != INDEX_NONE)
									{
										const FVector L = Component[Index].GetTranslation();
										const FRotator R = Component[Index].GetRotation().Rotator();
										Chain += FString::Printf(TEXT(" %s(%.0f,%.0f,%.0f|%.0f,%.0f,%.0f)"), Name, L.X, L.Y, L.Z, R.Pitch, R.Yaw, R.Roll);
									}
								}
								UE_LOG(LogMakeHumanArt, Display, TEXT("  %s:%s"), k < 0 ? TEXT("ref") : TEXT("frame0"), *Chain);
							}
							const FVector Up = (Component[Head].GetTranslation() - Component[Pelvis].GetTranslation()).GetSafeNormal();
							Leans += FString::Printf(TEXT(" %.0f"), FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(Up.Z, -1.0, 1.0))));
						}
						UE_LOG(LogMakeHumanArt, Display, TEXT("  lean pelvis-head from up (degrees, 9 times over the clip):%s"), *Leans);
					}
				}
				for (int32 b = 0; b < FMath::Min(6, Ref.GetNum()); ++b)
				{
					const FName Bone = Ref.GetBoneName(b);
					const FTransform RefPose = Ref.GetRefBonePose()[b];
					const FTransform Frame = Seq->GetDataModel()->GetBoneTrackTransform(Bone, FFrameNumber(0));
					UE_LOG(LogMakeHumanArt, Display, TEXT("  %s ref %s rot %s | frame0 %s rot %s"), *Bone.ToString(), *RefPose.GetTranslation().ToString(),
						*RefPose.GetRotation().Rotator().ToString(), *Frame.GetTranslation().ToString(), *Frame.GetRotation().Rotator().ToString());
					for (int32 k = 1; k < 4; ++k)
					{
						const FTransform Later = Seq->GetDataModel()->GetBoneTrackTransform(Bone, FFrameNumber(Seq->GetNumberOfSampledKeys() * k / 4));
						UE_LOG(LogMakeHumanArt, Display, TEXT("     at %d/4: %s angle from ref %.1f"), k, *Later.GetTranslation().ToString(),
							FMath::RadiansToDegrees(Later.GetRotation().AngularDistance(RefPose.GetRotation())));
					}
				}
			}
			return 0;
		}
		if (UClass* Anim = LoadClass<UAnimInstance>(nullptr, MhGenericRetargetAnim))
		{
			UE_LOG(LogMakeHumanArt, Display, TEXT("Probe %s (parent %s):"), *Anim->GetPathName(), *Anim->GetSuperClass()->GetName());
			for (TFieldIterator<FProperty> It(Anim, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				FString Value;
				It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(Anim->GetDefaultObject()), nullptr, nullptr, PPF_None);
				UE_LOG(LogMakeHumanArt, Display, TEXT("  %s %s = %s"), *It->GetCPPType(), *It->GetName(), *Value.Left(300));
			}
		}
		if (UBlueprintGeneratedClass* Bp = Cast<UBlueprintGeneratedClass>(LoadClass<AActor>(nullptr, MhUE4MannequinBlueprint)))
		{
			UE_LOG(LogMakeHumanArt, Display, TEXT("Probe %s (parent %s):"), *Bp->GetPathName(), *Bp->GetSuperClass()->GetPathName());
			for (TFieldIterator<FProperty> It(Bp, EFieldIteratorFlags::ExcludeSuper); It; ++It)
			{
				FString Value;
				It->ExportTextItem_Direct(Value, It->ContainerPtrToValuePtr<void>(Bp->GetDefaultObject()), nullptr, nullptr, PPF_None);
				UE_LOG(LogMakeHumanArt, Display, TEXT("  var %s %s = %s"), *It->GetCPPType(), *It->GetName(), *Value.Left(300));
			}
			for (const UBlueprintGeneratedClass* C = Bp; C; C = Cast<UBlueprintGeneratedClass>(C->GetSuperClass()))
			{
				if (!C->SimpleConstructionScript)
				{
					continue;
				}
				for (USCS_Node* Node : C->SimpleConstructionScript->GetAllNodes())
				{
					if (USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(Node->ComponentTemplate))
					{
						UE_LOG(LogMakeHumanArt, Display, TEXT("  component %s: mesh %s, anim %s, leader %s"), *Node->GetVariableName().ToString(),
							Mesh->GetSkeletalMeshAsset() ? *Mesh->GetSkeletalMeshAsset()->GetPathName() : TEXT("none"),
							Mesh->GetAnimClass() ? *Mesh->GetAnimClass()->GetPathName() : TEXT("none"), Mesh->LeaderPoseComponent.IsValid() ? TEXT("yes") : TEXT("no"));
					}
				}
			}
		}
		return 0;
	}

	USkeletalMesh* MhImportFbx(IAssetTools& Tools, const FString& Fbx, const FString& Folder, const FString& Name, USkeleton* OnSkeleton = nullptr)
	{
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = Fbx;
		Task->DestinationPath = Folder;
		Task->DestinationName = Name;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		UFbxFactory* Factory = NewObject<UFbxFactory>();
		Factory->ImportUI = NewObject<UFbxImportUI>(Factory);
		Factory->ImportUI->bImportMesh = true;
		Factory->ImportUI->bImportAsSkeletal = true;
		Factory->ImportUI->MeshTypeToImport = FBXIT_SkeletalMesh;
		Factory->ImportUI->bImportAnimations = false;
		Factory->ImportUI->bImportMaterials = false;
		Factory->ImportUI->bImportTextures = false;
		Factory->ImportUI->bCreatePhysicsAsset = true;
		Factory->ImportUI->Skeleton = OnSkeleton;
		Factory->ImportUI->SkeletalMeshImportData->bImportMorphTargets = true;
		Factory->ImportUI->SkeletalMeshImportData->bConvertScene = true;
		// Blender writes metres; Unreal works in centimetres.
		Factory->ImportUI->SkeletalMeshImportData->ImportUniformScale = 1.0f;  // the export is in centimetres (tools/makehuman)
		Factory->ImportUI->SkeletalMeshImportData->bUseT0AsRefPose = false;
		Task->Factory = Factory;
		Task->Options = Factory->ImportUI;
		Tools.ImportAssetTasks({Task});
		for (UObject* Object : Task->GetObjects())
		{
			if (USkeletalMesh* Mesh = Cast<USkeletalMesh>(Object))
			{
				return Mesh;
			}
		}
		UE_LOG(LogMakeHumanArt, Error, TEXT("Importing %s made no skeletal mesh (%d objects)"), *Fbx, Task->GetObjects().Num());
		return nullptr;
	}

	// Fills the texels outside a map's UV islands (Outside[i] != 0) with the colour of the nearest islands (push-pull over
	// a mip pyramid), so filtering and mips at a garment's UV seams never bleed the background into the cloth; bOpaque also
	// makes every texel opaque. A tank top's seams showed as thin pale lines under the bust and down the sides
	// (sneed 2026-12-03).
	void MhFillOutside(FImage& Image, const TArray64<uint8>& Outside, bool bOpaque)
	{
		FImage Work;
		Image.CopyTo(Work, ERawImageFormat::RGBA32F, EGammaSpace::Linear);
		TArrayView64<FLinearColor> Pixels = Work.AsRGBA32F();
		if (Outside.Num() != Pixels.Num())
		{
			return;
		}
		struct FMhFillLevel
		{
			int32 W = 0, H = 0;
			TArray64<FLinearColor> C;  // rgb * weight, weight in a
		};
		TArray<FMhFillLevel> Levels;
		Levels.AddDefaulted();
		Levels[0].W = Work.SizeX;
		Levels[0].H = Work.SizeY;
		Levels[0].C.SetNumUninitialized(Pixels.Num());
		for (int64 i = 0; i < Pixels.Num(); ++i)
		{
			const float Weight = Outside[i] ? 0.0f : 1.0f;
			Levels[0].C[i] = FLinearColor(Pixels[i].R * Weight, Pixels[i].G * Weight, Pixels[i].B * Weight, Weight);
		}
		while (Levels.Last().W > 1 || Levels.Last().H > 1)
		{
			const int32 Fine = Levels.Num() - 1;
			FMhFillLevel Next;
			Next.W = FMath::Max(1, (Levels[Fine].W + 1) / 2);
			Next.H = FMath::Max(1, (Levels[Fine].H + 1) / 2);
			Next.C.SetNumZeroed(int64(Next.W) * Next.H);
			for (int32 Y = 0; Y < Levels[Fine].H; ++Y)
			{
				for (int32 X = 0; X < Levels[Fine].W; ++X)
				{
					Next.C[int64(Y / 2) * Next.W + X / 2] += Levels[Fine].C[int64(Y) * Levels[Fine].W + X];
				}
			}
			Levels.Add(MoveTemp(Next));
		}
		if (Levels.Last().C[0].A <= 0.0f)
		{
			return;  // nothing inside to spread
		}
		for (int32 Level = Levels.Num() - 1; Level >= 0; --Level)
		{
			FMhFillLevel& L = Levels[Level];
			for (int32 Y = 0; Y < L.H; ++Y)
			{
				for (int32 X = 0; X < L.W; ++X)
				{
					FLinearColor& C = L.C[int64(Y) * L.W + X];
					if (C.A > 1e-6f)
					{
						C = FLinearColor(C.R / C.A, C.G / C.A, C.B / C.A, 1.0f);
					}
					else if (Level + 1 < Levels.Num())
					{
						const FMhFillLevel& Up = Levels[Level + 1];
						C = Up.C[int64(Y / 2) * Up.W + X / 2];  // already normalised
					}
				}
			}
		}
		for (int64 i = 0; i < Pixels.Num(); ++i)
		{
			const float A = bOpaque ? 1.0f : Pixels[i].A;
			if (Outside[i])
			{
				Pixels[i] = FLinearColor(Levels[0].C[i].R, Levels[0].C[i].G, Levels[0].C[i].B, A);
			}
			Pixels[i].A = A;
		}
		FImage Out;
		Work.CopyTo(Out, ERawImageFormat::BGRA8, Image.GammaSpace == EGammaSpace::Linear ? EGammaSpace::Linear : EGammaSpace::sRGB);
		Image = MoveTemp(Out);
	}

	// Which texels of a colour map are outside its UV islands: alpha under one half. Empty when there are none.
	TArray64<uint8> MhTransparentTexels(const FImage& Image)
	{
		FImage Work;
		Image.CopyTo(Work, ERawImageFormat::RGBA32F, EGammaSpace::Linear);
		const TArrayView64<FLinearColor> Pixels = Work.AsRGBA32F();
		TArray64<uint8> Outside;
		Outside.SetNumZeroed(Pixels.Num());
		bool bAny = false;
		for (int64 i = 0; i < Pixels.Num(); ++i)
		{
			Outside[i] = Pixels[i].A < 0.5f ? 1 : 0;
			bAny = bAny || Outside[i];
		}
		if (!bAny)
		{
			Outside.Reset();
		}
		return Outside;
	}

	UTexture2D* MhTextureFromImage(const FImage& Image, const FString& Folder, const FString& Name, bool bColor);

	bool MhReadImage(const FString& File, FImage& Image)
	{
		TArray64<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("Could not read %s"), *File);
			return false;
		}
		return true;
	}

	UTexture2D* MhImportTexture(const FString& File, const FString& Folder, const FString& Name, bool bColor)
	{
		FImage Image;
		return MhReadImage(File, Image) ? MhTextureFromImage(Image, Folder, Name, bColor) : nullptr;
	}

	UTexture2D* MhTextureFromImage(const FImage& Image, const FString& Folder, const FString& Name, bool bColor)
	{
		UPackage* Package = CreatePackage(*(Folder / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = bColor;
		Texture->CompressionSettings = bColor ? TC_Default : TC_Normalmap;
		Texture->LODGroup = bColor ? TEXTUREGROUP_Character : TEXTUREGROUP_CharacterNormalMap;
		Texture->PostEditChange();
		return Texture;
	}

	// The linear average of a texture's lit texels (as PawnLooks takes it for M_PawnSkin's SourceAverage).
	FLinearColor MhAverage(UTexture2D* Texture)
	{
		FImage Image, Linear;
		if (!Texture || !Texture->Source.GetMipImage(Image, 0))
		{
			return FLinearColor(0.5f, 0.4f, 0.35f);
		}
		Image.GammaSpace = Texture->SRGB ? EGammaSpace::sRGB : EGammaSpace::Linear;
		Image.CopyTo(Linear, ERawImageFormat::RGBA32F, EGammaSpace::Linear);
		FLinearColor Sum(0, 0, 0, 0);
		int64 Count = 0;
		const TArrayView64<FLinearColor> P = Linear.AsRGBA32F();
		for (int64 i = 0; i < P.Num(); i += 5)
		{
			const float L = P[i].GetLuminance();
			if (L > 0.03f && L < 0.9f)
			{
				Sum += P[i];
				++Count;
			}
		}
		return Count ? FLinearColor(Sum.R / Count, Sum.G / Count, Sum.B / Count, 1.0f) : FLinearColor(0.5f, 0.4f, 0.35f);
	}

	// The luminance of a garment's cloth (linear): the median of its texels, leaving out the black background between the
	// pattern pieces. The tint shades by the texture's light and dark about it. MhAverage's floor (0.03) left out a dark
	// cloth's every texel, so a charcoal tank top was shaded about its bright trim alone: the body came out nearly black
	// and the trim at full tint, a pale stripe along the hem (sneed 2026-12-03).
	float MhClothLuminance(UTexture2D* Texture)
	{
		FImage Image, Linear;
		if (!Texture || !Texture->Source.GetMipImage(Image, 0))
		{
			return 0.25f;
		}
		Image.GammaSpace = Texture->SRGB ? EGammaSpace::sRGB : EGammaSpace::Linear;
		Image.CopyTo(Linear, ERawImageFormat::RGBA32F, EGammaSpace::Linear);
		const TArrayView64<FLinearColor> P = Linear.AsRGBA32F();
		TArray<float> Lums;
		Lums.Reserve(int32(P.Num() / 5 + 1));
		for (int64 i = 0; i < P.Num(); i += 5)
		{
			const float L = P[i].GetLuminance();
			if (P[i].A >= 0.5f && L > 0.0002f)  // pure black is the background
			{
				Lums.Add(L);
			}
		}
		if (Lums.IsEmpty())
		{
			return 0.25f;
		}
		Lums.Sort();
		return FMath::Max(0.002f, Lums[Lums.Num() / 2]);
	}

	// assets/makehuman.json: the characters to import. A character's skin colour map is skin.png beside its FBX
	// (mh_export.py copies it there).
	struct FMhCharacter
	{
		FMakeHumanCharacterFiles Files;
		TSharedPtr<FJsonObject> Config;
	};

	// assets/makehuman.json, and assets/makehuman.local.json (not in Git) for local-only comparison models.
	TArray<FMhCharacter> MakeHumanCharacters(const FString& Root)
	{
		TArray<FMhCharacter> Out;
		for (const TCHAR* ListFile : {TEXT("assets/makehuman.json"), TEXT("assets/makehuman.local.json")})
		{
		const bool bLocalList = FString(ListFile).Contains(TEXT(".local."));
		FString Text;
		TSharedPtr<FJsonObject> Json;
		if (!FFileHelper::LoadFileToString(Text, *(Root / ListFile)) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json)
		{
			if (!bLocalList)
			{
				UE_LOG(LogMakeHumanArt, Error, TEXT("Could not read %s"), ListFile);
			}
			continue;
		}
		const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
		if (Json->TryGetArrayField(TEXT("characters"), List))
		{
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject> C = Value->AsObject();
				FMakeHumanCharacterFiles Files;
				Files.Name = C->GetStringField(TEXT("name"));
				Files.Fbx = C->GetStringField(TEXT("fbx"));
				if (FPaths::IsRelative(Files.Fbx))
				{
					Files.Fbx = Root / Files.Fbx;
				}
				Files.SkinTexture = FPaths::GetPath(Files.Fbx) / TEXT("skin.png");
				if (!FPaths::FileExists(Files.SkinTexture))
				{
					Files.SkinTexture.Reset();
				}
				C->TryGetBoolField(TEXT("localOnly"), Files.bLocalOnly);
				Files.bLocalOnly |= bLocalList;
				Out.Add({Files, C});
			}
		}
		}
		return Out;
	}

	// Wetness (custom primitive data 12: 0 dry .. 1 soaked; the creator's slider, later the weather): a wet surface is
	// darker (water fills the pores and fibres; hair and cloth darken most) and glossier. One shared step on every
	// MakeHuman material, so skin, hair and jewellery all get wet together.
	void MhAddWetness(UMaterial* Material, float Darken, float WetRoughness)
	{
		auto* Wet = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -200, 1500));
		Wet->ParameterName = TEXT("Wetness");
		Wet->DefaultValue = 0.0f;
		Wet->bUseCustomPrimitiveData = true;
		Wet->PrimitiveDataIndex = 12;
		if (UMaterialExpression* BaseColor = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_BaseColor))
		{
			auto* Dark = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -100, -700));
			Dark->OutputType = CMOT_Float3;
			Dark->Description = TEXT("WetColour");
			Dark->Code = FString::Printf(TEXT("return Base * lerp(1.0, %.3f, saturate(Wet));"), Darken);
			Dark->Inputs.SetNum(2);
			Dark->Inputs[0].InputName = TEXT("Base");
			Dark->Inputs[1].InputName = TEXT("Wet");
			Dark->Inputs[0].Input.Connect(Material->GetEditorOnlyData()->BaseColor.OutputIndex, BaseColor);
			Dark->Inputs[1].Input.Connect(0, Wet);
			UMaterialEditingLibrary::ConnectMaterialProperty(Dark, TEXT(""), MP_BaseColor);
		}
		if (UMaterialExpression* Roughness = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_Roughness))
		{
			auto* Gloss = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -100, 1400));
			Gloss->OutputType = CMOT_Float1;
			Gloss->Description = TEXT("WetRoughness");
			Gloss->Code = FString::Printf(TEXT("return lerp(Base, min(Base, %.3f), saturate(Wet));"), WetRoughness);
			Gloss->Inputs.SetNum(2);
			Gloss->Inputs[0].InputName = TEXT("Base");
			Gloss->Inputs[1].InputName = TEXT("Wet");
			Gloss->Inputs[0].Input.Connect(Material->GetEditorOnlyData()->Roughness.OutputIndex, Roughness);
			Gloss->Inputs[1].Input.Connect(0, Wet);
			UMaterialEditingLibrary::ConnectMaterialProperty(Gloss, TEXT(""), MP_Roughness);
		}
	}

	// The squish table (USoftContactSubsystem): 16 by 8 float texels, nearest filtering, no mips, never streamed, so the
	// game can overwrite it every frame (UpdateTextureRegions) and the skin material can Load() it in the vertex shader.
	UTexture2D* MhSoftContactTexture()
	{
		const FString Name = TEXT("T_MH_SoftContacts");
		const FString Path = MakeHumanAssetPath(MakeHumanFolder, Name);
		if (UTexture2D* Existing = MhAlreadyMade<UTexture2D>(Path))
		{
			return Existing;
		}
		UPackage* Package = CreatePackage(*(FString(MakeHumanFolder) / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		TArray<FLinearColor> Zeros;
		Zeros.SetNumZeroed(16 * 8);
		Texture->Source.Init(16, 8, 1, 1, TSF_RGBA32F, reinterpret_cast<const uint8*>(Zeros.GetData()));
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_HDR_F32;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->Filter = TF_Nearest;
		Texture->NeverStream = true;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->LODGroup = TEXTUREGROUP_Pixels2D;
		Texture->PostEditChange();
		MhSave(Texture);
		return Texture;
	}

	// Our skin material (M_PawnSkin) with the MetaHumans' skin micro-normal tiled over the skin's own normal: pores and
	// fine lines at any distance, which MakeHuman's painted skins lack (MicroTiling, MicroStrength).
	UMaterialInterface* MhSkinDetailMaterial(IAssetTools& Tools, UMaterialInterface* SkinBase)
	{
		const FString Name = TEXT("M_MH_SkinDetail");
		const FString Path = MakeHumanAssetPath(MakeHumanFolder, Name);
		if (UMaterial* Existing = MhAlreadyMade<UMaterial>(Path))
		{
			return Existing;
		}
		UMaterial* Source = Cast<UMaterial>(SkinBase);
		UTexture* Micro = LoadObject<UTexture>(nullptr, TEXT("/Game/MetaHumans/Common/Face/Textures/T_SkinMicroNormal001.T_SkinMicroNormal001"));
		if (!Source || !Micro)
		{
			return SkinBase;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.DuplicateAsset(Name, MakeHumanFolder, Source));
		UMaterialExpression* BaseNormal = Material ? UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_Normal) : nullptr;
		if (!BaseNormal)
		{
			return SkinBase;
		}
		auto* Coord = Cast<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 650));
		auto* Tiling = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1400, 750));
		Tiling->ParameterName = TEXT("MicroTiling");
		Tiling->DefaultValue = 70.0f;
		auto* Tiled = Cast<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionMultiply::StaticClass(), -1200, 700));
		Tiled->A.Connect(0, Coord);
		Tiled->B.Connect(0, Tiling);
		auto* MicroSample = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1000, 700));
		MicroSample->ParameterName = TEXT("MicroNormal");
		MicroSample->Texture = Micro;
		MicroSample->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Micro);
		MicroSample->Coordinates.Connect(0, Tiled);
		auto* Strength = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, 900));
		Strength->ParameterName = TEXT("MicroStrength");
		Strength->DefaultValue = 0.4f;
		// A second, finer layer of the same pores, turned and at another scale, so the tiling's repeat doesn't show
		// (MicroTiling2, MicroStrength2 of MicroStrength).
		auto* Tiling2 = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1400, 850));
		Tiling2->ParameterName = TEXT("MicroTiling2");
		Tiling2->DefaultValue = 2.37f;
		auto* Turned = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -1200, 850));
		Turned->OutputType = CMOT_Float2;
		Turned->Description = TEXT("SkinMicroTurn");
		Turned->Code = TEXT("float2 t = UV * Scale; return float2(0.809 * t.x - 0.588 * t.y, 0.588 * t.x + 0.809 * t.y) + 0.37;");
		Turned->Inputs.SetNum(2);
		Turned->Inputs[0].InputName = TEXT("UV");
		Turned->Inputs[1].InputName = TEXT("Scale");
		Turned->Inputs[0].Input.Connect(0, Tiled);
		Turned->Inputs[1].Input.Connect(0, Tiling2);
		auto* MicroSample2 = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1000, 850));
		MicroSample2->ParameterName = TEXT("MicroNormal");  // the same texture as the first layer
		MicroSample2->Texture = Micro;
		MicroSample2->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Micro);
		MicroSample2->Coordinates.Connect(0, Turned);
		auto* Strength2 = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, 1000));
		Strength2->ParameterName = TEXT("MicroStrength2");
		Strength2->DefaultValue = 0.5f;
		auto* Blend = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -600, 600));
		Blend->OutputType = CMOT_Float3;
		Blend->Description = TEXT("SkinMicroNormal");
		Blend->Code = TEXT("float3 m = lerp(float3(0, 0, 1), Micro, Strength);\n"
			"float3 m2 = lerp(float3(0, 0, 1), Micro2, Strength * Strength2);\n"
			"return normalize(float3(Base.xy + m.xy + m2.xy, Base.z * m.z * m2.z));");
		Blend->Inputs.SetNum(5);
		Blend->Inputs[0].InputName = TEXT("Base");
		Blend->Inputs[1].InputName = TEXT("Micro");
		Blend->Inputs[2].InputName = TEXT("Strength");
		Blend->Inputs[3].InputName = TEXT("Micro2");
		Blend->Inputs[4].InputName = TEXT("Strength2");
		Blend->Inputs[0].Input.Connect(0, BaseNormal);
		Blend->Inputs[1].Input.Connect(0, MicroSample);
		Blend->Inputs[2].Input.Connect(0, Strength);
		Blend->Inputs[3].Input.Connect(0, MicroSample2);
		Blend->Inputs[4].Input.Connect(0, Strength2);
		UMaterialEditingLibrary::ConnectMaterialProperty(Blend, TEXT(""), MP_Normal);

		// Cavities: the pores' walls (where the micro-normal tilts away) catch less light and hold no shine, as the
		// MetaHumans' cavity map does: the specular dimmed there (CavitySpecular) and the colour a touch darker
		// (CavityColour), so pores read in sunlight and the sheen breaks up instead of lying on the skin like plastic.
		{
			auto* CavitySpecular = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, 1050));
			CavitySpecular->ParameterName = TEXT("CavitySpecular");
			CavitySpecular->DefaultValue = 0.6f;
			auto* CavityColour = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, 1100));
			CavityColour->ParameterName = TEXT("CavityColour");
			CavityColour->DefaultValue = 0.12f;
			auto* Cavity = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -700, 1000));
			Cavity->OutputType = CMOT_Float1;
			Cavity->Description = TEXT("SkinCavity");
			Cavity->Code = TEXT("float tilt = 1.0 - lerp(1.0, min(Micro.z, Micro2.z), saturate(Strength * 2.5));\n"
				"return saturate(1.0 - tilt * 6.0);");
			Cavity->Inputs.SetNum(3);
			Cavity->Inputs[0].InputName = TEXT("Micro");
			Cavity->Inputs[1].InputName = TEXT("Micro2");
			Cavity->Inputs[2].InputName = TEXT("Strength");
			Cavity->Inputs[0].Input.Connect(0, MicroSample);
			Cavity->Inputs[1].Input.Connect(0, MicroSample2);
			Cavity->Inputs[2].Input.Connect(0, Strength);
			if (UMaterialExpression* SpecularIn = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_Specular))
			{
				auto* Dim = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -400, 1000));
				Dim->OutputType = CMOT_Float1;
				Dim->Description = TEXT("SkinCavitySpecular");
				Dim->Code = TEXT("return Base * lerp(1.0, Cavity, Amount);");
				Dim->Inputs.SetNum(3);
				Dim->Inputs[0].InputName = TEXT("Base");
				Dim->Inputs[1].InputName = TEXT("Cavity");
				Dim->Inputs[2].InputName = TEXT("Amount");
				Dim->Inputs[0].Input.Connect(Material->GetEditorOnlyData()->Specular.OutputIndex, SpecularIn);
				Dim->Inputs[1].Input.Connect(0, Cavity);
				Dim->Inputs[2].Input.Connect(0, CavitySpecular);
				UMaterialEditingLibrary::ConnectMaterialProperty(Dim, TEXT(""), MP_Specular);
			}
			if (UMaterialExpression* ColourIn = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_BaseColor))
			{
				auto* Darken = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -400, -1100));
				Darken->OutputType = CMOT_Float3;
				Darken->Description = TEXT("SkinCavityColour");
				Darken->Code = TEXT("return Base * lerp(1.0, Cavity, Amount);");
				Darken->Inputs.SetNum(3);
				Darken->Inputs[0].InputName = TEXT("Base");
				Darken->Inputs[1].InputName = TEXT("Cavity");
				Darken->Inputs[2].InputName = TEXT("Amount");
				Darken->Inputs[0].Input.Connect(Material->GetEditorOnlyData()->BaseColor.OutputIndex, ColourIn);
				Darken->Inputs[1].Input.Connect(0, Cavity);
				Darken->Inputs[2].Input.Connect(0, CavityColour);
				UMaterialEditingLibrary::ConnectMaterialProperty(Darken, TEXT(""), MP_BaseColor);
			}
		}

		// The mouth and chin on the scanned face (sneed 2026-11-30), by places in MakeHuman's texture layout (the same on both
		// creator bases; the face lies on its side in the texture, the mouth at about (0.909, 0.517)):
		// - The inner lips, where they meet: the MetaHuman scan stops at the lips' edge there (a ray into the mouth's slit
		//   finds nothing), so the bake filled it from the skin round it and a skin-coloured line showed between the lips.
		//   Inside LipArea (u, v and the two half sizes) the colour is taken to the lips' own, read from four points on the
		//   upper and lower lip, keeping a little of the light and shade there (LipInnerFix, 1 full).
		// - Under the lower lip: the scan's albedo keeps the shadow of the crease above the chin as a dark brown mark, which
		//   showed strongly on pale skin. Inside ChinArea that thin dark line (seen at 4 texels against 24 round it) is
		//   lifted to the tone of the chin round it (checked on both bases' baked textures); the creator's "Shadow under the lip" (custom primitive data 6,
		//   ChinShadow 0 to 1, off unless picked) fades the scan's own shadow back in.
		// Both are ratios of the texture's own colours, so they work under any skin tone the material tints it to.
		if (UMaterialExpression* ToneIn = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_BaseColor))
		{
			UTexture* SkinDefault = nullptr;
			FLinearColor AverageDefault(0.5f, 0.35f, 0.28f);
			for (UMaterialExpression* Expression : Material->GetExpressions())
			{
				const auto* Sample = Cast<UMaterialExpressionTextureSampleParameter2D>(Expression);
				if (Sample && Sample->ParameterName == PawnLooksParamBaseColor)
				{
					SkinDefault = Sample->Texture;
				}
				const auto* Vector = Cast<UMaterialExpressionVectorParameter>(Expression);
				if (Vector && Vector->ParameterName == PawnLooksParamSourceAverage)
				{
					AverageDefault = Vector->DefaultValue;
				}
			}
			auto* SkinTex = Cast<UMaterialExpressionTextureObjectParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1000, -1300));
			SkinTex->ParameterName = PawnLooksParamBaseColor;  // the same texture as the colour itself (one parameter)
			SkinTex->Texture = SkinDefault ? SkinDefault : LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
			SkinTex->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(SkinTex->Texture);
			auto* SkinAverage = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -1000, -1450));
			SkinAverage->ParameterName = PawnLooksParamSourceAverage;  // the same value as the tint's (one parameter)
			SkinAverage->DefaultValue = AverageDefault;
			auto* ToneUV = Cast<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1000, -1400));
			const auto AreaParam = [Material](const TCHAR* ParamName, const FLinearColor& Value, int32 Y)
			{
				auto* P = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -1000, Y));
				P->ParameterName = ParamName;
				P->DefaultValue = Value;
				return P;
			};
			auto* LipArea = AreaParam(TEXT("LipArea"), FLinearColor(0.9091f, 0.5170f, 0.0072f, 0.0225f), -1500);
			auto* ChinArea = AreaParam(TEXT("ChinArea"), FLinearColor(0.9329f, 0.5176f, 0.0080f, 0.0185f), -1550);
			auto* LipFix = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, -1600));
			LipFix->ParameterName = TEXT("LipInnerFix");
			LipFix->DefaultValue = 1.0f;
			auto* ChinShadow = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, -1650));
			ChinShadow->ParameterName = TEXT("ChinShadow");
			ChinShadow->DefaultValue = 0.0f;
			ChinShadow->bUseCustomPrimitiveData = true;
			ChinShadow->PrimitiveDataIndex = 6;
			auto* Tone = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -400, -1300));
			Tone->OutputType = CMOT_Float3;
			Tone->Description = TEXT("SkinMouthChin");
			Tone->Code = TEXT("struct F { float3 Map(float3 t, float3 avg) { float3 r = t / max(avg, 0.0001); float l = max(dot(r, float3(0.3, 0.59, 0.11)), 0.0001);"
				" return lerp(r, float3(pow(l, 0.6), l, pow(l, 1.25)), 0.7); } } f;\n"  // M_PawnSkin's own tint (PawnSkinTint) without the skin colour
				"float3 col = Base;\n"
				"const float3 w = float3(0.3, 0.59, 0.11);\n"
				"float3 here = f.Map(Tex.SampleLevel(TexSampler, UV, 0).rgb, Avg);\n"
				"float2 ld = (UV - Lip.xy) / max(Lip.zw, 1e-5);\n"
				"float le = dot(ld, ld);\n"
				"if (le < 1.0 && LipFix > 0.0)\n"
				"{\n"
				// the upper lip lies towards smaller u (the nose), the lower one towards larger u
				"  float3 ref = Tex.SampleLevel(TexSampler, Lip.xy + float2(-0.0094, -0.0055), 2).rgb + Tex.SampleLevel(TexSampler, Lip.xy + float2(-0.0094, 0.0055), 2).rgb\n"
				"             + Tex.SampleLevel(TexSampler, Lip.xy + float2(0.0113, -0.0055), 2).rgb + Tex.SampleLevel(TexSampler, Lip.xy + float2(0.0113, 0.0055), 2).rgb;\n"
				"  float3 lip = f.Map(ref * 0.25, Avg);\n"
				"  float3 soft = f.Map(Tex.SampleLevel(TexSampler, UV, 1.5).rgb, Avg);\n"
				// a little of the light and shade there, and a touch deeper and redder (the wet inner lip)
				"  lip *= lerp(1.0, clamp(dot(soft, w) / max(dot(lip, w), 1e-4), 0.8, 1.08), 0.5) * float3(0.92, 0.86, 0.88);\n"
				"  float m = (1.0 - smoothstep(0.7, 1.0, le)) * saturate(LipFix);\n"
				"  col = lerp(col, Base * lip / max(here, 1e-4), m);\n"
				"}\n"
				"float2 cd = (UV - Chin.xy) / max(Chin.zw, 1e-5);\n"
				"float ce = dot(cd, cd);\n"
				"if (ce < 1.0 && Shadow < 0.999)\n"
				"{\n"
				// the crease (4 texels) against the skin round it (about 24 texels): the thin dark line is lifted, a broad even
				// tone (a man's stubble) is left alone, and no light halo is drawn beside the line
				"  float3 local = f.Map(Tex.SampleLevel(TexSampler, UV, 2).rgb, Avg);\n"
				"  float3 wide = f.Map(Tex.SampleLevel(TexSampler, UV, 4.5).rgb, Avg);\n"
				"  float3 k = clamp(wide / max(local, 1e-4), 0.95, 1.7);\n"
				"  if (dot(k, w) < 1.0) k = 1.0;\n"   // only ever lightens
				"  float m = (1.0 - smoothstep(0.35, 1.0, ce)) * (1.0 - saturate(Shadow));\n"
				"  col *= lerp(1.0, k, m);\n"
				"}\n"
				"return col;");
			const TCHAR* ToneNames[] = {TEXT("Base"), TEXT("Tex"), TEXT("UV"), TEXT("Lip"), TEXT("Chin"), TEXT("LipFix"), TEXT("Shadow"), TEXT("Avg")};
			Tone->Inputs.SetNum(UE_ARRAY_COUNT(ToneNames));
			for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(ToneNames)); ++i)
			{
				Tone->Inputs[i].InputName = ToneNames[i];
			}
			Tone->Inputs[0].Input.Connect(Material->GetEditorOnlyData()->BaseColor.OutputIndex, ToneIn);
			Tone->Inputs[1].Input.Connect(0, SkinTex);
			Tone->Inputs[2].Input.Connect(0, ToneUV);
			Tone->Inputs[3].Input.Connect(5, LipArea);  // RGBA
			Tone->Inputs[4].Input.Connect(5, ChinArea);
			Tone->Inputs[5].Input.Connect(0, LipFix);
			Tone->Inputs[6].Input.Connect(0, ChinShadow);
			Tone->Inputs[7].Input.Connect(0, SkinAverage);
			UMaterialEditingLibrary::ConnectMaterialProperty(Tone, TEXT(""), MP_BaseColor);
		}

		// Wrinkles (mh_common.make_wrinkle_map): four groups of creases as heights in RGBA (forehead, brow furrow, smile,
		// nose), each by how far its face units are on (custom primitive data 8 to 11, set by the creator), turned into a
		// normal over the skin's.
		{
			auto* WrinkleMap = Cast<UMaterialExpressionTextureObjectParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1000, 1500));
			WrinkleMap->ParameterName = TEXT("WrinkleMap");
			WrinkleMap->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
			WrinkleMap->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(WrinkleMap->Texture);
			auto* Weights = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -1000, 1700));
			Weights->ParameterName = TEXT("WrinkleWeights");
			Weights->DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
			Weights->bUseCustomPrimitiveData = true;
			Weights->PrimitiveDataIndex = 8;
			auto* WrinkleStrength = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, 1850));
			WrinkleStrength->ParameterName = TEXT("WrinkleStrength");
			WrinkleStrength->DefaultValue = 6.0f;
			auto* WrinkleUV = Cast<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1000, 1950));
			auto* Wrinkle = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -400, 1500));
			Wrinkle->OutputType = CMOT_Float3;
			Wrinkle->Description = TEXT("SkinWrinkles");
			Wrinkle->Code = TEXT("float4 w = Weights;\n"
				"if (dot(w, 1) <= 0.001) return Base;\n"
				"float2 px = float2(1.0 / 2048.0, 1.0 / 2048.0);\n"
				"float4 c = Texture2DSample(Tex, TexSampler, UV);\n"
				"float4 sx = Texture2DSample(Tex, TexSampler, UV + float2(px.x, 0));\n"
				"float4 sy = Texture2DSample(Tex, TexSampler, UV + float2(0, px.y));\n"
				"c.rgb = pow(c.rgb, 0.4545); sx.rgb = pow(sx.rgb, 0.4545); sy.rgb = pow(sy.rgb, 0.4545);\n"
				"float h = dot(c, w), hx = dot(sx, w), hy = dot(sy, w);\n"
				"float3 n = normalize(float3((hx - h) * Strength, (hy - h) * Strength, 1.0));\n"
				"return normalize(float3(Base.xy + n.xy, Base.z * n.z));");
			Wrinkle->Inputs.SetNum(5);
			Wrinkle->Inputs[0].InputName = TEXT("Base");
			Wrinkle->Inputs[1].InputName = TEXT("Tex");
			Wrinkle->Inputs[2].InputName = TEXT("UV");
			Wrinkle->Inputs[3].InputName = TEXT("Weights");
			Wrinkle->Inputs[4].InputName = TEXT("Strength");
			Wrinkle->Inputs[0].Input.Connect(0, Blend);
			Wrinkle->Inputs[1].Input.Connect(0, WrinkleMap);
			Wrinkle->Inputs[2].Input.Connect(0, WrinkleUV);
			Wrinkle->Inputs[3].Input.Connect(5, Weights);  // output 5 is RGBA (0 is RGB)
			Wrinkle->Inputs[4].Input.Connect(0, WrinkleStrength);
			UMaterialEditingLibrary::ConnectMaterialProperty(Wrinkle, TEXT(""), MP_Normal);
		}

		// Markings (tools/makehuman/markings.py: a 4 by 4 atlas of designs): up to four stamps by texture coordinates,
		// each MarkNA (u, v, angle, texture across the stamp), MarkNB (design 0-15, opacity, kind, texture up the stamp), MarkNC (colour).
		// Kinds: 0 tattoo ink, 1 scar (paler, raised), 2 brand (darker, raised), 3 paint (opaque colour).
		{
			auto* Atlas = Cast<UMaterialExpressionTextureObjectParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1400, -900));
			Atlas->ParameterName = TEXT("MarkAtlas");
			Atlas->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
			Atlas->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Atlas->Texture);
			auto* MarkUV = Cast<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, -1000));
			TArray<UMaterialExpressionVectorParameter*> Marks;
			for (int32 m = 0; m < 4; ++m)
			{
				for (const TCHAR* Part : {TEXT("A"), TEXT("B"), TEXT("C")})
				{
					auto* P = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -1400, -800 + Marks.Num() * 60));
					P->ParameterName = FName(*FString::Printf(TEXT("Mark%d%s"), m, Part));
					P->DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
					Marks.Add(P);
				}
			}
			const FString Stamp = TEXT("float4 Stamp(float2 uv, float4 A, float4 B, Texture2D Tex, SamplerState S)\n"
				"{\n"
				"  if (B.y <= 0.001 || A.w <= 0.0001) return 0;\n"
				"  float2 size = float2(A.w, B.w > 0.0001 ? B.w : A.w);\n"
				"  float2 d = float2(uv.x - A.x, uv.y - A.y);\n"
				"  float c = cos(A.z), s = sin(A.z);\n"
				"  float2 l = float2(c * d.x - s * d.y, -(s * d.x + c * d.y)) / size + 0.5;\n"
				"  if (any(l < 0.0) || any(l > 1.0)) return 0;\n"
				"  float cell = floor(B.x + 0.5);\n"
				"  float2 at = (float2(fmod(cell, 4.0), floor(cell / 4.0)) + l) / 4.0;\n"
				"  return float4(Tex.SampleLevel(S, at, 0).r * B.y, B.z, 0, 0);\n"
				"}\n");
			// The colour: each stamp over the last.
			auto* MarkColour = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -150, -700));
			MarkColour->OutputType = CMOT_Float3;
			MarkColour->Description = TEXT("SkinMarkings");
			MarkColour->Code = TEXT("struct F { ") + Stamp + TEXT(" } f;\n"
				"float3 col = Base;\n"
				"float4 A[4] = {M0A, M1A, M2A, M3A}; float4 B[4] = {M0B, M1B, M2B, M3B}; float3 C[4] = {M0C.rgb, M1C.rgb, M2C.rgb, M3C.rgb};\n"
				"for (int i = 0; i < 4; ++i)\n"
				"{\n"
				"  float4 st = f.Stamp(UV, A[i], B[i], Atlas, AtlasSampler);\n"
				"  float a = saturate(st.x); float k = floor(st.y + 0.5);\n"
				"  if (a <= 0.0) continue;\n"
				"  if (k < 0.5) col = lerp(col, col * C[i], a);\n"
				"  else if (k < 1.5) col = lerp(col, saturate(col * float3(1.12, 0.98, 0.97) + 0.04), a);\n"
				"  else if (k < 2.5) col = lerp(col, col * float3(0.55, 0.36, 0.33), a);\n"
				"  else col = lerp(col, C[i], a);\n"
				"}\n"
				"return col;");
			// The normal: scars and brands raised a little.
			auto* MarkNormal = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -150, -500));
			MarkNormal->OutputType = CMOT_Float3;
			MarkNormal->Description = TEXT("SkinMarkingsNormal");
			MarkNormal->Code = TEXT("struct F { ") + Stamp + TEXT(" } f;\n"
				"float4 A[4] = {M0A, M1A, M2A, M3A}; float4 B[4] = {M0B, M1B, M2B, M3B};\n"
				"float2 e = float2(0.0005, 0);\n"
				"float h = 0, hx = 0, hy = 0;\n"
				"for (int i = 0; i < 4; ++i)\n"
				"{\n"
				"  float k = floor(B[i].z + 0.5);\n"
				"  if (k < 0.5 || k > 2.5 || B[i].y <= 0.001) continue;\n"
				"  h += f.Stamp(UV, A[i], B[i], Atlas, AtlasSampler).x;\n"
				"  hx += f.Stamp(UV + e.xy, A[i], B[i], Atlas, AtlasSampler).x;\n"
				"  hy += f.Stamp(UV + e.yx, A[i], B[i], Atlas, AtlasSampler).x;\n"
				"}\n"
				"if (h + hx + hy <= 0.0) return Base;\n"
				"float3 n = normalize(float3((h - hx) * 2.5, (h - hy) * 2.5, 1.0));\n"
				"return normalize(float3(Base.xy + n.xy, Base.z * n.z));");
			for (UMaterialExpressionCustom* Node : {MarkColour, MarkNormal})
			{
				Node->Inputs.Reset();
				for (const TCHAR* InputName : {TEXT("Base"), TEXT("UV"), TEXT("Atlas")})
				{
					Node->Inputs.AddDefaulted_GetRef().InputName = InputName;
				}
				Node->Inputs[1].Input.Connect(0, MarkUV);
				Node->Inputs[2].Input.Connect(0, Atlas);
				for (int32 m = 0; m < 4; ++m)
				{
					for (int32 p = 0; p < (Node == MarkColour ? 3 : 2); ++p)
					{
						FCustomInput& In = Node->Inputs.AddDefaulted_GetRef();
						In.InputName = FName(*FString::Printf(TEXT("M%d%s"), m, p == 0 ? TEXT("A") : (p == 1 ? TEXT("B") : TEXT("C"))));
						In.Input.Connect(5, Marks[m * 3 + p]);  // RGBA
					}
				}
			}
			if (UMaterialExpression* BaseColorIn = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_BaseColor))
			{
				MarkColour->Inputs[0].Input.Connect(0, BaseColorIn);
				UMaterialEditingLibrary::ConnectMaterialProperty(MarkColour, TEXT(""), MP_BaseColor);
			}
			if (UMaterialExpression* NormalIn = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_Normal))
			{
				MarkNormal->Inputs[0].Input.Connect(0, NormalIn);
				UMaterialEditingLibrary::ConnectMaterialProperty(MarkNormal, TEXT(""), MP_Normal);
			}
		}

		// Roughness map (the 4K skin's): mid-grey keeps the material's Roughness, lighter rougher, darker smoother, by
		// RoughnessMapAmount (0 on the 2K skin, which has no map).
		if (UMaterialExpression* RoughnessValue = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_Roughness))
		{
			auto* RoughMap = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1000, 1100));
			RoughMap->ParameterName = TEXT("RoughnessMap");
			RoughMap->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
			RoughMap->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(RoughMap->Texture);
			auto* RoughAmount = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, 1300));
			RoughAmount->ParameterName = TEXT("RoughnessMapAmount");
			RoughAmount->DefaultValue = 0.0f;
			auto* Rough = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -500, 1100));
			Rough->OutputType = CMOT_Float1;
			Rough->Description = TEXT("SkinRoughness");
			Rough->Code = TEXT("return saturate(Base + (pow(Map.r, 0.4545) - 0.5) * Amount);");  // the map is an sRGB texture
			Rough->Inputs.SetNum(3);
			Rough->Inputs[0].InputName = TEXT("Base");
			Rough->Inputs[1].InputName = TEXT("Map");
			Rough->Inputs[2].InputName = TEXT("Amount");
			Rough->Inputs[0].Input.Connect(0, RoughnessValue);
			Rough->Inputs[1].Input.Connect(0, RoughMap);
			Rough->Inputs[2].Input.Connect(0, RoughAmount);
			UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		}

		// Pigment: the areolae, genitals and anus (PigmentMask, made by mh_export.py) darker and warmer than the rest, by the
		// pawn's pigment (custom primitive data 3, 0 to 1; the creator's slider). It multiplies the skin's own colour, so
		// it follows the skin tone: a darker skin's areolae are darker still.
		if (UMaterialExpression* BaseColor = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_BaseColor))
		{
			auto* Mask = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -1000, -500));
			Mask->ParameterName = TEXT("PigmentMask");
			Mask->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
			Mask->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Mask->Texture);
			auto* Amount = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, -350));
			Amount->ParameterName = TEXT("Pigment");
			Amount->DefaultValue = 0.5f;
			Amount->bUseCustomPrimitiveData = true;
			Amount->PrimitiveDataIndex = 3;
			auto* Pigment = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -300, -300));
			Pigment->OutputType = CMOT_Float3;
			Pigment->Description = TEXT("SkinPigment");
			// The tint follows the skin's lightness (sneed 2026-12-02): pale skin goes pinker (mauve-pink), darker skin a
			// deeper brown, as real areolae, genitals and the skin round the anus do.
			Pigment->Code = TEXT("float m = saturate(Mask * Amount * 1.4);\n"
				"float pale = saturate((dot(Base, float3(0.3, 0.59, 0.11)) - 0.08) / 0.35);\n"
				"float3 tint = lerp(float3(0.5, 0.35, 0.29), float3(0.74, 0.47, 0.49), pale);\n"
				"return Base * lerp(float3(1, 1, 1), tint, m);");
			Pigment->Inputs.SetNum(3);
			Pigment->Inputs[0].InputName = TEXT("Base");
			Pigment->Inputs[1].InputName = TEXT("Mask");
			Pigment->Inputs[2].InputName = TEXT("Amount");
			Pigment->Inputs[0].Input.Connect(0, BaseColor);
			Pigment->Inputs[1].Input.Connect(0, Mask);
			Pigment->Inputs[2].Input.Connect(0, Amount);
			UMaterialEditingLibrary::ConnectMaterialProperty(Pigment, TEXT(""), MP_BaseColor);
		}
		// Skin dents (soft body, docs/design/soft-body.md): up to two hits pushing the skin in along its normal as a smooth
		// bowl round a world point, custom primitive data 16-19 and 21-24 (x, y, z, depth in cm; a negative depth bulges
		// out as the skin springs back) and 20 and 25 (radius in cm), set each frame by UMakeHumanAnimInstance. Added to
		// any world position offset the skin already has.
		{
			auto* Pos = Cast<UMaterialExpressionWorldPosition>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionWorldPosition::StaticClass(), -1000, 2300));
			auto* Nrm = Cast<UMaterialExpressionVertexNormalWS>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVertexNormalWS::StaticClass(), -1000, 2400));
			UMaterialExpression* DentIn[4] = {};
			for (int32 d = 0; d < 2; ++d)
			{
				auto* At = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -1000, 2500 + d * 200));
				At->ParameterName = FName(*FString::Printf(TEXT("Dent%dAt"), d));
				At->DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
				At->bUseCustomPrimitiveData = true;
				At->PrimitiveDataIndex = 16 + d * 5;
				auto* Radius = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, 2600 + d * 200));
				Radius->ParameterName = FName(*FString::Printf(TEXT("Dent%dRadius"), d));
				Radius->DefaultValue = 10.0f;
				Radius->bUseCustomPrimitiveData = true;
				Radius->PrimitiveDataIndex = 20 + d * 5;
				DentIn[d * 2] = At;
				DentIn[d * 2 + 1] = Radius;
			}
			auto* Dent = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -400, 2400));
			Dent->OutputType = CMOT_Float3;
			Dent->Description = TEXT("SkinDent");
			Dent->Code = TEXT("float3 o = Base;\n"
				"float4 A[2] = {A0, A1};\n"
				"float R[2] = {R0, R1};\n"
				"for (int i = 0; i < 2; ++i)\n"
				"{\n"
				"  if (abs(A[i].w) < 0.01 || R[i] < 0.5) continue;\n"
				"  float x = saturate(length(P - A[i].xyz) / R[i]);\n"
				"  float f = 1.0 - x * x;\n"
				"  o -= N * A[i].w * f * f;\n"
				"}\n"
				"return o;");
			const TCHAR* Names[] = {TEXT("Base"), TEXT("P"), TEXT("N"), TEXT("A0"), TEXT("R0"), TEXT("A1"), TEXT("R1")};
			Dent->Inputs.SetNum(UE_ARRAY_COUNT(Names));
			for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(Names)); ++i)
			{
				Dent->Inputs[i].InputName = Names[i];
			}
			int32 First = 1;
			if (UMaterialExpression* OldOffset = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_WorldPositionOffset))
			{
				Dent->Inputs[0].Input.Connect(Material->GetEditorOnlyData()->WorldPositionOffset.OutputIndex, OldOffset);
			}
			else
			{
				// No offset before: start from zero (an unconnected input would not compile).
				Dent->Code = Dent->Code.Replace(TEXT("float3 o = Base;"), TEXT("float3 o = 0;"));
				Dent->Inputs.RemoveAt(0);
				First = 0;
			}
			Dent->Inputs[First].Input.Connect(0, Pos);
			Dent->Inputs[First + 1].Input.Connect(0, Nrm);
			Dent->Inputs[First + 2].Input.Connect(5, DentIn[0]);  // RGBA
			Dent->Inputs[First + 3].Input.Connect(0, DentIn[1]);
			Dent->Inputs[First + 4].Input.Connect(5, DentIn[2]);
			Dent->Inputs[First + 5].Input.Connect(0, DentIn[3]);
			UMaterialEditingLibrary::ConnectMaterialProperty(Dent, TEXT(""), MP_WorldPositionOffset);

			// The dent's light: world position offset leaves the normals as they were, so a dent hardly showed (2026-11-16
			// clip). The bowl's walls face in towards its middle: its slope (dDepth/dr) along the skin, turned into tangent
			// space and added to the skin's normal, a little exaggerated (1.5).
			auto* Tilt = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -400, 2700));
			Tilt->OutputType = CMOT_Float3;
			Tilt->Description = TEXT("SkinDentTilt");
			Tilt->Code = TEXT("float3 t = 0;\n"
				"float4 A[2] = {A0, A1};\n"
				"float R[2] = {R0, R1};\n"
				"for (int i = 0; i < 2; ++i)\n"
				"{\n"
				"  if (abs(A[i].w) < 0.01 || R[i] < 0.5) continue;\n"
				"  float3 d = P - A[i].xyz;\n"
				"  d -= N * dot(d, N);\n"
				"  float r = length(d);\n"
				"  float x = saturate(r / R[i]);\n"
				"  if (x >= 1.0 || r < 0.001) continue;\n"
				"  float slope = A[i].w * 4.0 * x * (1.0 - x * x) / R[i];\n"
				"  t -= (d / r) * slope;\n"
				"}\n"
				"return t;");
			const TCHAR* TiltNames[] = {TEXT("P"), TEXT("N"), TEXT("A0"), TEXT("R0"), TEXT("A1"), TEXT("R1")};
			Tilt->Inputs.SetNum(UE_ARRAY_COUNT(TiltNames));
			for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(TiltNames)); ++i)
			{
				Tilt->Inputs[i].InputName = TiltNames[i];
			}
			Tilt->Inputs[0].Input.Connect(0, Pos);
			Tilt->Inputs[1].Input.Connect(0, Nrm);
			Tilt->Inputs[2].Input.Connect(5, DentIn[0]);
			Tilt->Inputs[3].Input.Connect(0, DentIn[1]);
			Tilt->Inputs[4].Input.Connect(5, DentIn[2]);
			Tilt->Inputs[5].Input.Connect(0, DentIn[3]);
			auto* ToTangent = Cast<UMaterialExpressionTransform>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTransform::StaticClass(), -200, 2700));
			ToTangent->TransformSourceType = TRANSFORMSOURCE_World;
			ToTangent->TransformType = TRANSFORM_Tangent;
			ToTangent->Input.Connect(0, Tilt);
			if (UMaterialExpression* NormalIn = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_Normal))
			{
				auto* DentNormal = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -50, 2700));
				DentNormal->OutputType = CMOT_Float3;
				DentNormal->Description = TEXT("SkinDentNormal");
				DentNormal->Code = TEXT("return normalize(float3(Base.xy + T.xy * 1.5, Base.z));");
				DentNormal->Inputs.SetNum(2);
				DentNormal->Inputs[0].InputName = TEXT("Base");
				DentNormal->Inputs[1].InputName = TEXT("T");
				DentNormal->Inputs[0].Input.Connect(Material->GetEditorOnlyData()->Normal.OutputIndex, NormalIn);
				DentNormal->Inputs[1].Input.Connect(0, ToTangent);
				UMaterialEditingLibrary::ConnectMaterialProperty(DentNormal, TEXT(""), MP_Normal);
			}
		}

		// Squish on contact (USoftContactSubsystem, docs/design/soft-body.md step 2): the body's row of T_MH_SoftContacts
		// (custom primitive data 13; -1 none) lists up to 8 capsules pressing on it (texel 2i: A.xyz, radius; 2i+1: B.xyz,
		// strength). Skin facing a capsule is pushed out of it along the line from its axis, with a soft edge (softplus over
		// 2.5 cm, at most 10 cm), and its normal turned to lie on the capsule where it is pressed flat.
		if (UTexture* Contacts = MhSoftContactTexture())
		{
			auto* Table = Cast<UMaterialExpressionTextureObjectParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1000, 3100));
			Table->ParameterName = TEXT("SoftContacts");
			Table->Texture = Contacts;
			Table->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Contacts);
			auto* Row = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1000, 3250));
			Row->ParameterName = TEXT("SoftContactRow");
			Row->DefaultValue = -1.0f;
			Row->bUseCustomPrimitiveData = true;
			Row->PrimitiveDataIndex = 13;
			auto* SquishPos = Cast<UMaterialExpressionWorldPosition>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionWorldPosition::StaticClass(), -1000, 3350));
			SquishPos->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;  // the skin before any offset, in both shaders
			auto* SquishNrm = Cast<UMaterialExpressionVertexNormalWS>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVertexNormalWS::StaticClass(), -1000, 3450));
			const FString Loop = TEXT(
				"int y = (int)(Row + 0.5);\n"
				"for (int i = 0; i < 8; ++i)\n"
				"{\n"
				"  float4 a = Tex.Load(int3(i * 2, y, 0));\n"
				"  float4 b = Tex.Load(int3(i * 2 + 1, y, 0));\n"
				"  if (b.w <= 0.0 || a.w <= 0.0) continue;\n"
				"  float3 ab = b.xyz - a.xyz;\n"
				"  float t = saturate(dot(P - a.xyz, ab) / max(dot(ab, ab), 0.0001));\n"
				"  float3 v = P - (a.xyz + ab * t);\n"
				"  float d = length(v);\n"
				"  if (d < 0.001) continue;\n"
				"  float3 dir = v / d;\n"
				"  float pen = a.w - d;\n"
				"  if (pen < -10.0) continue;\n"
				"  float face = saturate(dot(N, -dir) * 1.5 + 0.5) * b.w;\n"
				"  float amt = min(2.5 * log(1.0 + exp(pen / 2.5)), 3.0) * face;\n"
				"  BODY\n"
				"}\n");
			auto* Squish = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -300, 3200));
			Squish->OutputType = CMOT_Float3;
			Squish->Description = TEXT("SkinSquish");
			Squish->Code = TEXT("float3 o = Base;\nif (Row < -0.5) return o;\n") + Loop.Replace(TEXT("BODY"), TEXT("o += dir * amt;")) + TEXT("return o;");
			auto* SquishTilt = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -300, 3400));
			SquishTilt->OutputType = CMOT_Float3;
			SquishTilt->Description = TEXT("SkinSquishTilt");
			SquishTilt->Code = TEXT("float3 n = N;\nif (Row < -0.5) return 0;\n")
				+ Loop.Replace(TEXT("BODY"), TEXT("n = lerp(n, -dir, saturate(pen / 2.5) * face * 0.35);"))
				+ TEXT("return normalize(n) - N;");
			for (UMaterialExpressionCustom* Node : {Squish, SquishTilt})
			{
				const bool bOffset = Node == Squish;
				Node->Inputs.Reset();  // a new Custom node comes with one unnamed input
				const TCHAR* Names[] = {TEXT("Base"), TEXT("P"), TEXT("N"), TEXT("Tex"), TEXT("Row")};
				for (int32 i = bOffset ? 0 : 1; i < static_cast<int32>(UE_ARRAY_COUNT(Names)); ++i)
				{
					Node->Inputs.AddDefaulted_GetRef().InputName = Names[i];
				}
				const int32 First = bOffset ? 1 : 0;
				Node->Inputs[First].Input.Connect(0, SquishPos);
				Node->Inputs[First + 1].Input.Connect(0, SquishNrm);
				Node->Inputs[First + 2].Input.Connect(0, Table);
				Node->Inputs[First + 3].Input.Connect(0, Row);
			}
			if (UMaterialExpression* OldOffset = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_WorldPositionOffset))
			{
				Squish->Inputs[0].Input.Connect(Material->GetEditorOnlyData()->WorldPositionOffset.OutputIndex, OldOffset);
				UMaterialEditingLibrary::ConnectMaterialProperty(Squish, TEXT(""), MP_WorldPositionOffset);
			}
			auto* SquishToTangent = Cast<UMaterialExpressionTransform>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTransform::StaticClass(), -150, 3400));
			SquishToTangent->TransformSourceType = TRANSFORMSOURCE_World;
			SquishToTangent->TransformType = TRANSFORM_Tangent;
			SquishToTangent->Input.Connect(0, SquishTilt);
			if (UMaterialExpression* NormalIn = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_Normal))
			{
				auto* SquishNormal = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -50, 3400));
				SquishNormal->OutputType = CMOT_Float3;
				SquishNormal->Description = TEXT("SkinSquishNormal");
				SquishNormal->Code = TEXT("return normalize(float3(Base.xy + T.xy, Base.z));");
				SquishNormal->Inputs.SetNum(2);
				SquishNormal->Inputs[0].InputName = TEXT("Base");
				SquishNormal->Inputs[1].InputName = TEXT("T");
				SquishNormal->Inputs[0].Input.Connect(Material->GetEditorOnlyData()->Normal.OutputIndex, NormalIn);
				SquishNormal->Inputs[1].Input.Connect(0, SquishToTangent);
				UMaterialEditingLibrary::ConnectMaterialProperty(SquishNormal, TEXT(""), MP_Normal);
			}
		}
		MhAddWetness(Material, 0.78f, 0.12f);
		SkinBloodMaterial::Add(Material);  // blood painted into the skin (USkinBlood), off until a pawn bleeds
		Material->PostEditChange();
		MhSave(Material);
		UE_LOG(LogMakeHumanArt, Display, TEXT("skin material with micro detail and dents: %s"), *Material->GetName());
		return Material;
	}

	// Plain lit and masked materials for models that bring their own textures (local comparison models): colour,
	// normal and (masked) opacity maps, roughness a value; the skin variant is subsurface skin.
	// The grown pubic hair (mh_common.grow_pubic_hair): one colour (Tint, the creator's hair colour), two-sided, and cut
	// out hair by hair by the pawn's pubic density and coverage (custom primitive data 4 and 5, 0 to 1): each hair carries
	// a random number in its texture U (kept while under the density) and how far out it grows in V (kept while inside
	// the coverage), so thinning is even and coverage shrinks from the edges and the top.
	UMaterial* MhPubicMaterial(IAssetTools& Tools)
	{
		const FString Name = TEXT("M_MH_PubicHair");
		const FString Path = MakeHumanAssetPath(MakeHumanFolder, Name);
		if (UMaterial* Existing = MhAlreadyMade<UMaterial>(Path))
		{
			return Existing;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, MakeHumanFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		Material->BlendMode = BLEND_Masked;
		Material->TwoSided = true;
		auto* Tint = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -600, -300));
		Tint->ParameterName = TEXT("Tint");
		Tint->DefaultValue = FLinearColor(0.03f, 0.025f, 0.022f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Tint, TEXT("RGB"), MP_BaseColor);
		auto* Rough = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -600, -150));
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.6f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		auto* Coord = Cast<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -900, 100));
		auto* Density = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -900, 200));
		Density->ParameterName = TEXT("PubicDensity");
		Density->DefaultValue = 1.0f;
		Density->bUseCustomPrimitiveData = true;
		Density->PrimitiveDataIndex = 4;
		auto* Coverage = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -900, 300));
		Coverage->ParameterName = TEXT("PubicCoverage");
		Coverage->DefaultValue = 1.0f;
		Coverage->bUseCustomPrimitiveData = true;
		Coverage->PrimitiveDataIndex = 5;
		auto* Cut = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -500, 150));
		Cut->OutputType = CMOT_Float1;
		Cut->Description = TEXT("PubicCut");
		Cut->Code = TEXT("return (UV.x < Density && UV.y <= Coverage) ? 1.0 : 0.0;");
		Cut->Inputs.SetNum(3);
		Cut->Inputs[0].InputName = TEXT("UV");
		Cut->Inputs[1].InputName = TEXT("Density");
		Cut->Inputs[2].InputName = TEXT("Coverage");
		Cut->Inputs[0].Input.Connect(0, Coord);
		Cut->Inputs[1].Input.Connect(0, Density);
		Cut->Inputs[2].Input.Connect(0, Coverage);
		UMaterialEditingLibrary::ConnectMaterialProperty(Cut, TEXT(""), MP_OpacityMask);
		MhAddWetness(Material, 0.55f, 0.3f);
		Material->PostEditChange();
		MhSave(Material);
		return Material;
	}

	/** An animal's iris (docs/design/kin.md, Eyes): fibres from the pupil to the rim, one colour next to the pupil turning into another,
	 *  the ruff where the fibres' two layers meet, dark gaps, a dark edge at the pupil and a wide dark rim. pupil: half height, half
	 *  width; the same is round, a narrow one a slit with pointed ends. tools/kin/eyes.py is the same maths: change both. */
	const TCHAR* const MhKinEyeCode = TEXT(
		"struct FKinEye {\n"
		"  float h(float x, float y) { return frac(sin(x * 12.9898 + y * 78.233) * 43758.5453); }\n"
		"  float fibre(float a, float t, float n, float m) {\n"
		"    float x = (a / 6.2831853 + 0.5) * n; float y = t * m; float i = floor(x); float j = floor(y); float u = x - i; float v = y - j; u = u * u * (3.0 - 2.0 * u); v = v * v * (3.0 - 2.0 * v);\n"
		"    float s = n * 0.37; float k = fmod(i + 1.0, n) + s; i = fmod(i, n) + s;\n"
		"    return lerp(lerp(h(i, j), h(k, j), u), lerp(h(i, j + 1.0), h(k, j + 1.0), u), v);\n"
		"  }\n"
		"  float3 iris(float2 q, float3 inner, float3 outer, float2 pupil) {\n"
		"    float r = length(q); float ux = abs(q.x) / max(r, 1e-4); float off = (pupil.x * pupil.x - pupil.y * pupil.y) / (2.0 * pupil.y);\n"
		"    float p = sqrt(off * off * ux * ux + pupil.x * pupil.x) - off * ux; float t = saturate((r - p) / max(1.0 - p, 0.05)); float a = atan2(q.y, q.x);\n"
		"    float f3 = fibre(a, t, 31.0, 1.6); float b = a + (f3 - 0.5) * 0.10 * t; float f1 = fibre(b, t, 83.0, 1.3); float f2 = fibre(b, t, 197.0, 2.2);\n"
		"    float3 c = lerp(inner, outer, smoothstep(0.10, 0.62, t + (f3 - 0.5) * 0.34 + (f1 - 0.5) * 0.14));\n"
		"    c *= 0.42 + 1.16 * smoothstep(0.18, 0.82, f1 * 0.45 + f2 * 0.33 + f3 * 0.22);\n"
		"    float g = (t - 0.30 - 0.16 * (f3 - 0.5)) / 0.07; c *= 1.0 + 0.45 * exp(-g * g) * f1;\n"
		"    c *= 1.0 - 0.55 * (1.0 - smoothstep(0.14, 0.36, fibre(a, t, 19.0, 3.1))) * smoothstep(0.22, 0.36, t) * (1.0 - smoothstep(0.55, 0.80, t));\n"
		"    c *= 0.25 + 0.75 * smoothstep(0.0, 0.10, t); c *= 1.0 - 0.93 * pow(smoothstep(0.74 + 0.05 * (f1 - 0.5), 1.0, r), 1.3);\n"
		"    if (pupil.x > 0.77) {\n"  // a snake's (the longest slit): fine metal grains, palest round the pupil, one dark line at the rim
		"      float m = fibre(a, t, 90.0, 12.0) * 0.55 + fibre(a, t, 190.0, 27.0) * 0.45;\n"
		"      c = lerp(inner, outer, smoothstep(0.12, 0.95, t + (f3 - 0.5) * 0.18)) * (0.50 + 0.95 * smoothstep(0.15, 0.85, m)) * (1.0 + 0.55 * (1.0 - smoothstep(0.0, 0.16, t))) * (1.0 - 0.92 * smoothstep(0.86, 1.0, r));\n"
		"    }\n"
		"    return c * float3(0.80, 0.76, 0.72) * smoothstep(p - 0.012, p + 0.018, r) + 0.0012;\n"
		"  }\n"
		"} E;\n");

	// Eyes (MakeHuman's eyeballs: both eyes on one texture, the iris round (0.293, 0.713) and (0.707, 0.297), 0.111 across
	// in texture space): a MetaHuman-style eye on MakeHuman's mesh (sneed 2026-11-28).
	// - The cornea bulges more than the eyeball (its normal tilted out over the iris), and the iris lies on a flat plane
	//   behind it: each pixel's view ray is bent through the cornea (water's index, 1.336) and followed down to that plane,
	//   so the iris sits deep in the eye and shifts as the eye turns to the camera (EyeDepth, EyeBulge).
	// - The iris pattern is MetaHuman's (T_Iris_A_H_Alt, 1024 px for the iris alone), coloured by the person's own iris
	//   colour (IrisColour by IrisAmount, as before) or else the MakeHuman texture's own iris colour; the pupil's size by
	//   PupilScale; a dark limbal ring at its edge.
	// - The sclera is the MakeHuman texture's with MetaHuman's fine veins over it (T_Veins_D_Alt, VeinsAmount), darker
	//   towards the lids and corners (CornerShade).
	// - Clear coat: a glass-smooth wet film (CoatRoughness) over a softer iris and sclera.
	// - The pupil follows the light (sneed 2026-11-29): the camera's own exposure (the eye adaptation, already worked out
	//   every frame for the picture) says how bright the scene is, from about 2.5 mm across at noon to about 6 mm at night
	//   (PupilDay, PupilNight, between EV 13 and EV 5), with the camera's adaptation speed. A few instructions a pixel of
	//   eye: no cost to speak of.
	// - (sneed 2026-11-29: "the eyes look dull and grey, i can't see the iris": the iris was darkened by its pattern
	//   twice over, and the wet film's reflection of the bright sky lay over it like a grey veil.) The pattern now only
	//   shapes the iris's own colour (its mean is the picked colour), its outer part catches a little more light through the
	//   cornea (IrisCaustic), and the film is a little less mirror-like (Coat 0.7).
	// - It turns (Gaze, EyeTurn.h) without its mesh moving, so it never comes through a lid.
	// Same parameter names as the old eye (BaseColor, Tint, IrisColour, IrisAmount), so the creator's eye colour and the
	// Drow's red work unchanged; eye size is a shape key and does not touch this.
	UMaterial* MhEyeMaterial(IAssetTools& Tools)
	{
		const FString Name = TEXT("M_MH_Eye");
		const FString Path = MakeHumanAssetPath(MakeHumanFolder, Name);
		if (UMaterial* Existing = MhAlreadyMade<UMaterial>(Path))
		{
			return Existing;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, MakeHumanFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		Material->BlendMode = BLEND_Masked;
		Material->SetShadingModel(MSM_ClearCoat);
		const auto Make = [Material](UClass* Class, int32 X, int32 Y) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y); };
		const auto Scalar = [&Make](const TCHAR* ParamName, float Value, int32 Y)
		{
			auto* P = Cast<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass(), -1500, Y));
			P->ParameterName = ParamName;
			P->DefaultValue = Value;
			return P;
		};
		const auto Vector = [&Make](const TCHAR* ParamName, const FLinearColor& Value, int32 Y)
		{
			auto* P = Cast<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass(), -1500, Y));
			P->ParameterName = ParamName;
			P->DefaultValue = Value;
			return P;
		};
		const auto TextureObject = [&Make](const TCHAR* ParamName, const TCHAR* Asset, const TCHAR* Fallback, int32 Y)
		{
			auto* P = Cast<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass(), -1500, Y));
			P->ParameterName = ParamName;
			P->Texture = LoadObject<UTexture>(nullptr, Asset, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!P->Texture)
			{
				UE_LOG(LogMakeHumanArt, Warning, TEXT("Eye: no %s; %s uses a plain texture"), Asset, ParamName);
				P->Texture = LoadObject<UTexture>(nullptr, Fallback);
			}
			P->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(P->Texture);
			return P;
		};
		struct FEyeIn
		{
			const TCHAR* Name;
			UMaterialExpression* Node;
			int32 Output;
		};
		const auto Custom = [&Make](const TCHAR* Description, ECustomMaterialOutputType Type, const FString& Code, std::initializer_list<FEyeIn> Ins, int32 X, int32 Y)
		{
			auto* Node = Cast<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass(), X, Y));
			Node->OutputType = Type;
			Node->Description = Description;
			Node->Code = Code;
			Node->Inputs.Reset();
			for (const FEyeIn& In : Ins)
			{
				FCustomInput& Input = Node->Inputs.AddDefaulted_GetRef();
				Input.InputName = In.Name;
				Input.Input.Connect(In.Output, In.Node);
			}
			return Node;
		};
		// The shared geometry: which eye, where in its iris (in iris radii), the cornea's normal.
		const FString EyeCommon = TEXT("float2 c = Side > 0.0 ? float2(0.293, 0.713) : float2(0.707, 0.297);\n"
			"float2 d = (UV - c) / (0.111 * Size);\n"
			"float r = length(d);\n"
			"float2 dir = r > 1e-4 ? d / r : float2(0, 0);\n"
			"float k = Bulge * r * (1.0 - smoothstep(0.95, 1.12, r));\n"
			"float3 N = normalize(float3(dir * k, 1.0));\n");

		auto* RawCoord = Cast<UMaterialExpressionTextureCoordinate>(Make(UMaterialExpressionTextureCoordinate::StaticClass(), -2100, 0));
		auto* Camera = Make(UMaterialExpressionCameraVectorWS::StaticClass(), -1500, 100);
		auto* CameraTangent = Cast<UMaterialExpressionTransform>(Make(UMaterialExpressionTransform::StaticClass(), -1300, 100));
		CameraTangent->TransformSourceType = TRANSFORMSOURCE_World;
		CameraTangent->TransformType = TRANSFORM_Tangent;
		CameraTangent->Input.Connect(0, Camera);
		// Where the eye looks (EyeTurn.h): the shell shows the spot of the turned eye that is there now. The eye's side comes
		// from the mesh as made (the person's left is +X); the two shells share their place in the texture.
		auto* Gaze = Vector(EyeTurnGaze, FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), 40);
		auto* RestPlace = Make(UMaterialExpressionPreSkinnedPosition::StaticClass(), -2500, 150);
		auto* RestSide = Custom(TEXT("EyeSide"), CMOT_Float1, TEXT("return P.x >= 0.0 ? 1.0 : -1.0;"), {{TEXT("P"), RestPlace, 0}}, -2300, 150);
		auto* Side = Cast<UMaterialExpressionVertexInterpolator>(Make(UMaterialExpressionVertexInterpolator::StaticClass(), -2100, 150));
		Side->Input.Connect(0, RestSide);
		const std::initializer_list<FEyeIn> TurnIn = {{TEXT("RawUV"), RawCoord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Gaze"), Gaze, 5}};
		auto* Coord = Custom(TEXT("EyeTurnedUV"), CMOT_Float2, FString(EyeTurnCode) + TEXT("return T.paint(T.back(T.way(RawUV, Side), T.aim(Gaze, Side)), Side);"), TurnIn, -1700, 0);
		// The way to the camera as the turned iris sees it, along its own texture.
		auto* TurnedCamera = Custom(TEXT("EyeTurnedCamera"), CMOT_Float3, FString(EyeTurnCode) + TEXT(
			"float2 g = T.aim(Gaze, Side); float3 m = T.back(T.way(RawUV, Side), g); float3 v = T.back(mul(normalize(Cam), T.frame(RawUV, Side)), g);\n"
			"float s = max(length(m.xz), 1e-6); float2 o = m.xz / s; float2 w = float2(-o.y, o.x);\n"
			"float2 p = T.flat(o, Side) * dot(v, float3(o.x * m.y, -s, o.y * m.y)) + T.flat(w, Side) * dot(v, float3(w.x, 0.0, w.y));\n"
			"return float3(p, max(dot(v, m), 0.05));"),
			{{TEXT("RawUV"), RawCoord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Gaze"), Gaze, 5}, {TEXT("Cam"), CameraTangent, 0}}, -1200, 100);
		auto* BaseColor = TextureObject(TEXT("BaseColor"), TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"), TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"), -900);
		auto* IrisTexture = TextureObject(TEXT("IrisPattern"), TEXT("/Game/MetaHumans/Common/Face/Textures/Simplified/T_Iris_A_H_Alt.T_Iris_A_H_Alt"), TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"), -800);
		auto* VeinsTexture = TextureObject(TEXT("ScleraVeins"), TEXT("/Game/MetaHumans/Common/Face/Textures/Simplified/T_Veins_D_Alt.T_Veins_D_Alt"), TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"), -700);
		auto* Tint = Vector(TEXT("Tint"), FLinearColor::White, -600);
		auto* IrisColour = Vector(TEXT("IrisColour"), FLinearColor(0.5f, 0.35f, 0.2f), -500);
		auto* IrisAmount = Scalar(TEXT("IrisAmount"), 0.0f, -400);
		auto* Depth = Scalar(TEXT("EyeDepth"), 0.6f, 200);       // the iris plane below the cornea's top, in iris radii (about 3.6 mm)
		auto* Bulge = Scalar(TEXT("EyeBulge"), 0.35f, 300);      // how much more the cornea curves than the eyeball
		auto* Pupil = Scalar(TEXT("PupilScale"), 1.0f, 400);
		auto* PupilDay = Scalar(TEXT("PupilDay"), 0.85f, 420);     // the pupil's size at noon, times MetaHuman's (about 3 mm)
		auto* PupilNight = Scalar(TEXT("PupilNight"), 2.0f, 440);  // and in the dark
		auto* Caustic = Scalar(TEXT("IrisCaustic"), 0.5f, 460);
		auto* IrisMax = Scalar(TEXT("IrisBrightest"), 0.36f, 470);  // the brightest an iris may be (was 0.28: blue and green read dull)
		auto* Exposure = Make(UMaterialExpressionEyeAdaptation::StaticClass(), -1500, 480);
		auto* Veins = Scalar(TEXT("VeinsAmount"), 0.6f, 500);
		auto* Limbus = Scalar(TEXT("LimbusDark"), 0.55f, 600);
		auto* Corner = Scalar(TEXT("CornerShade"), 0.3f, 700);
		// Without MetaHuman's iris texture (no MetaHumans in the project) the MakeHuman texture's own pattern is used.
		auto* Pattern = Scalar(TEXT("IrisPatternAmount"), IrisTexture->Texture && IrisTexture->Texture->GetName() == TEXT("T_Iris_A_H_Alt") ? 1.0f : 0.0f, 800);

		// An animal kin's eye (docs/design/kin.md, Eyes): one rule, the animal's pupil by its settings. IrisSize how much wider the
		// iris is than a person's; KinEye 1 turns it on; KinPupil half height, half width by day and at night; KinEyeLean
		// how far the skull leans the eyeball (radians).
		auto* Size = Scalar(TEXT("IrisSize"), 1.0f, 320);
		auto* KinOn = Scalar(TEXT("KinEye"), 0.0f, 340);
		auto* KinInner = Vector(TEXT("KinEyesInner"), FLinearColor(0.45f, 0.28f, 0.05f), 360);
		auto* KinPupil = Vector(TEXT("KinPupil"), FLinearColor(0.34f, 0.30f, 0.60f), 380);
		auto* KinLean = Scalar(TEXT("KinEyeLean"), 0.0f, 390);
		auto* KinWhite = Scalar(TEXT("KinEyeWhite"), 0.0f, 400);

		// Where the bent view ray meets the iris plane: (x, y) in iris radii from the iris's centre, z how far out this
		// pixel is from it (also in iris radii, before bending).
		auto* Geo = Custom(TEXT("EyeRefraction"), CMOT_Float3, EyeCommon +
			TEXT("float s = 0.5 * min(r, 1.0);\n"                    // the eye's forward axis, tilted back from this point's normal
			"float3 F = float3(-dir * s, sqrt(1.0 - s * s));\n"
			"float3 V = normalize(Cam);\n"
			"float3 R = refract(-V, N, 1.0 / 1.336);\n"
			"if (dot(R, R) < 1e-6) R = -N;\n"
			"float h = Depth * saturate(1.0 - r * r);\n"
			"float t = h / max(dot(-R, F), 0.25);\n"
			"float3 p = R * t;\n"
			"p -= dot(p, F) * F;\n"
			"return float3(d + p.xy, r);"),
			{{TEXT("UV"), Coord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Cam"), TurnedCamera, 0}, {TEXT("Depth"), Depth, 0}, {TEXT("Bulge"), Bulge, 0}, {TEXT("Size"), Size, 0}}, -1000, 100);

		// How far a spot is towards the lids and corners: by its place in the socket, not on the turned eye.
		auto* Socket = Custom(TEXT("EyeSocket"), CMOT_Float1, FString(EyeTurnCode) + TEXT("return length(T.paint(T.way(RawUV, Side), Side) - T.middle(Side)) / 0.28;"),
			{{TEXT("RawUV"), RawCoord, 0}, {TEXT("Side"), Side, 0}}, -1000, 400);
		// Fear opens the pupil wide, a person's and an animal's (a slit goes nearly round).
		auto* PupilNow = Custom(TEXT("EyePupilFear"), CMOT_Float1, TEXT("return Pupil * (1.0 + 0.7 * saturate(Gaze.w));"), {{TEXT("Pupil"), Pupil, 0}, {TEXT("Gaze"), Gaze, 5}}, -1200, 400);
		auto* KinPupilNow = Custom(TEXT("KinPupilFear"), CMOT_Float3, TEXT("float f = 0.8 * saturate(Gaze.w); return float3(P.x, lerp(P.y, max(P.y, P.z), f), lerp(P.z, max(P.y, P.z) * 1.1, f));"),
			{{TEXT("P"), KinPupil, 0}, {TEXT("Gaze"), Gaze, 5}}, -1200, 380);

		auto* Colour = Custom(TEXT("EyeColour"), CMOT_Float3, FString(MhKinEyeCode) + TEXT(
			"float2 c = Side > 0.0 ? float2(0.293, 0.713) : float2(0.707, 0.297);\n"
			"float2 q = Geo.xy; float r = Geo.z; float rr = length(q);\n"
			"if (KinOn > 0.5)\n"
			"{\n"
			"  float night = saturate((13.0 + log2(max(Exposure, 1e-9))) / 8.0); night = night * night * (3.0 - 2.0 * night);\n"
			"  float lean = UV.x < 0.5 ? Lean : -Lean; float2 k = float2(q.x * cos(lean) + q.y * sin(lean), q.x * sin(lean) - q.y * cos(lean));\n"
			"  float wide = lerp(KinPupil.y, KinPupil.z, night);\n"
			"  float3 white = lerp(float3(0.02, 0.013, 0.009), float3(0.13, 0.075, 0.055), smoothstep(1.0, 1.6, r));\n"   // brown round the iris, as on real animals
			"  float edge = (r - 1.0) / 0.10; white = lerp(white, float3(0.36, 0.28, 0.19) * (1.0 - 0.75 * exp(-edge * edge)), KinWhite);\n"   // a face close to a person's
			"  return lerp(white, E.iris(k, KinInner, IrisColour, float2(max(KinPupil.x, wide), wide)), (1.0 - smoothstep(0.985, 1.02, rr)) * (1.0 - smoothstep(1.0, 1.05, r)));\n"
			"}\n"
			// The base's own iris colour: its texture averaged round the iris.
			"float3 avg = 0;\n"
			"for (int i = 0; i < 4; ++i) { float a = 1.5708 * i + 0.785; avg += Tex.SampleLevel(TexSampler, c + float2(cos(a), sin(a)) * 0.072, 4).rgb; }\n"
			"avg *= 0.25 * 1.5 * Tint;\n"
			"float lum = dot(avg, float3(0.3, 0.59, 0.11));\n"
			// The base's colour, mixed in where Amount is below 1, is brought to the picked colour's brightness first: as it
			// was, 15% of the base's pale grey-green turned a dark brown pick (Melanesian, 93% dark brown) a washed-out
			// grey with the pupil lost in it (PC round 3, 2026-11-29). Only the hue is diluted now (Drow's faint red too).
			"float pickLum = dot(IrisColour, float3(0.3, 0.59, 0.11));\n"
			"float3 avgPick = Amount > 0.001 ? avg * (pickLum / max(lum, 0.02)) : avg;\n"
			"float3 irisBase = lerp(avgPick, IrisColour, saturate(Amount));\n"
			// Never a pale iris: light picks washed out to grey against the whites and hid the pupil on a dark face (PC
			// round 2, 2026-11-29). Nor one so dark the black pupil vanishes in it (a dark brown iris is about 0.05 in
			// photos). Its brightness is kept between the two, its hue kept.
			"float ibl = max(dot(irisBase, float3(0.3, 0.59, 0.11)), 1e-3);\n"
			"irisBase *= clamp(ibl, 0.05, IrisMax) / ibl;\n"
			// MetaHuman's pattern: the iris 0.46 of the texture across from its middle, the pupil a quarter of the iris.
			// The camera's exposure as an EV (13 bright day, 5 dusk): the pupil opens as it falls.
			"float ev = -log2(max(Exposure, 1e-9));\n"
			"float dark = saturate((13.0 - ev) / 8.0);\n"
			"float p0 = 0.25, p1 = clamp(0.25 * Pupil * lerp(PupilDay, PupilNight, dark * dark * (3.0 - 2.0 * dark)), 0.08, 0.6);\n"
			"float rt = rr < p1 ? rr * p0 / p1 : p0 + (rr - p1) * (1.0 - p0) / (1.0 - p1);\n"
			"float2 qd = rr > 1e-4 ? q / rr * rt : float2(0, 0);\n"
			"float L = Texture2DSample(Iris, IrisSampler, 0.5 + qd * 0.46).r;\n"
			"float own = Texture2DSample(Tex, TexSampler, c + qd * 0.111).r;\n"   // fallback without MetaHuman's texture
			"float pattern = lerp(own / max(lum, 0.02) * 0.7, L, saturate(PatternAmount));\n"
			// T_Iris_A_H_Alt is MetaHuman's iris *height* map, not its colour: the pupil is no darker in it, and as the
			// iris's brightness it left a milky grey pupil and iris (title thread's PC close-up, 2026-11-29). It only
			// varies the picked colour a little now (fibres lighter, crypts darker); the pupil is drawn black here.
			"float3 iris = irisBase * lerp(0.55, 1.3, saturate(pattern));\n"
			// Fine radial fibres and a lighter speckle through them (a plain ring read as a flat green donut, PC round 1),
			// and a little less saturated than the swatch, as real irises are.
			"float ang = atan2(q.y, q.x);\n"
			"float fib = sin(ang * 61.0 + 3.0 * sin(ang * 7.0 + rr * 9.0)) * 0.5 + 0.5;\n"
			"float fib2 = sin(ang * 23.0 - 2.0 * sin(ang * 5.0) + rr * 5.0) * 0.5 + 0.5;\n"
			"iris *= lerp(0.78, 1.18, fib * 0.6 + fib2 * 0.4);\n"
			"iris = lerp(dot(iris, float3(0.3, 0.59, 0.11)).xxx, iris, 0.92);\n"
			"iris *= 1.0 - 0.3 * (1.0 - smoothstep(0.3, 0.55, rr));\n"                            // the darker collarette round the pupil
			"iris *= smoothstep(p1 * 0.92, p1 * 1.08, rr);\n"                             // the pupil: black
			// The cornea gathers light into the iris's outer part (the collarette ring stays darker), as in MetaHuman's eye.
			"iris *= 1.0 + Caustic * smoothstep(0.35, 0.75, rr) * (1.0 - smoothstep(0.85, 1.0, rr));\n"
			"iris *= 1.0 - Limbus * smoothstep(0.8, 1.0, rr);\n"
			// The sclera: the base's colour, MetaHuman's veins (their red lines show as less red in the texture).
			// The white of the eye is never paper white (MetaHuman keeps it about 0.6 to 0.7): the MakeHuman texture's was
			// near 1 and glowed out of a dark face.
			"float3 scl = min(Texture2DSample(Tex, TexSampler, UV).rgb * Tint * 0.8, 0.72);\n"
			"float2 e = (UV - c) / 0.28;\n"
			"float3 vt = Texture2DSample(VeinTex, VeinTexSampler, 0.5 + e * 0.47).rgb;\n"
			"float vein = saturate((1.0 - vt.r) * 4.0) * Veins;\n"
			"scl = lerp(scl, scl * float3(0.8, 0.35, 0.32), vein);\n"
			"float ringD = (r - 1.04) / 0.07;\n"
			"scl *= 1.0 - Limbus * 0.5 * exp(-ringD * ringD);\n"      // the ring's soft outer edge on the white
			// The iris seen through the cornea, the sclera beyond it; darker towards the lids and corners.
			"float m = (1.0 - smoothstep(0.97, 1.05, rr)) * (1.0 - smoothstep(1.0, 1.07, r));\n"
			"float3 col = lerp(scl, iris, m);\n"
			"col *= 1.0 - Corner * smoothstep(0.45, 0.95, Socket);\n"
			"return col;"),
			{{TEXT("UV"), Coord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Socket"), Socket, 0}, {TEXT("Geo"), Geo, 0}, {TEXT("Tex"), BaseColor, 0}, {TEXT("Iris"), IrisTexture, 0}, {TEXT("VeinTex"), VeinsTexture, 0},
				{TEXT("Tint"), Tint, 0}, {TEXT("IrisColour"), IrisColour, 0}, {TEXT("Amount"), IrisAmount, 0}, {TEXT("Pupil"), PupilNow, 0},
				{TEXT("Veins"), Veins, 0}, {TEXT("Limbus"), Limbus, 0}, {TEXT("Corner"), Corner, 0}, {TEXT("PatternAmount"), Pattern, 0},
				{TEXT("Exposure"), Exposure, 0}, {TEXT("PupilDay"), PupilDay, 0}, {TEXT("PupilNight"), PupilNight, 0}, {TEXT("Caustic"), Caustic, 0},
				{TEXT("IrisMax"), IrisMax, 0}, {TEXT("KinOn"), KinOn, 0}, {TEXT("KinInner"), KinInner, 0}, {TEXT("KinPupil"), KinPupilNow, 0}, {TEXT("Lean"), KinLean, 0}, {TEXT("KinWhite"), KinWhite, 0}},
			-600, -300);
		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, TEXT(""), MP_BaseColor);

		// The turned cornea's bulge, on a round ball whatever the shell's own shape is, back in the shell's tangent space.
		auto* Normal = Custom(TEXT("EyeCornea"), CMOT_Float3, FString(EyeTurnCode) + EyeCommon + TEXT(
			"float2 g = T.aim(Gaze, Side); float3 m = T.back(T.way(RawUV, Side), g); float s = max(length(m.xz), 1e-6);\n"
			"float3 n = normalize(m + float3(m.x / s * m.y, -s, m.z / s * m.y) * k);\n"
			"return normalize(mul(T.frame(RawUV, Side), T.forth(n, g)));"),
			{{TEXT("RawUV"), RawCoord, 0}, {TEXT("UV"), Coord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Gaze"), Gaze, 5}, {TEXT("Bulge"), Bulge, 0}, {TEXT("Size"), Size, 0}}, -600, 100);
		UMaterialEditingLibrary::ConnectMaterialProperty(Normal, TEXT(""), MP_Normal);

		// Under the wet film: the iris soft, the sclera a little smoother; the film itself glass-smooth.
		auto* Rough = Custom(TEXT("EyeRoughness"), CMOT_Float1,
			TEXT("float rr = length(Geo.xy);\n"
			"return lerp(0.3, 0.55, (1.0 - smoothstep(0.97, 1.05, rr)) * (1.0 - smoothstep(1.0, 1.07, Geo.z)));"),
			{{TEXT("Geo"), Geo, 0}}, -600, 250);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		// (sneed 2026-11-30: "eyes still look kinda dull like they have cataracts?") Two shines lay over the iris as a milky
		// film: the iris's own soft sheen under the wet film (Specular 0.25 at roughness 0.55, a broad grey glow over a dark
		// colour), and the film's mirror of the bright sky, which in a real eye the lids and lashes shade but here nothing
		// does. Under the cornea the iris has almost no sheen of its own (IrisSpecular), and the film is weaker (Coat): the
		// sharp highlight of a lamp or the sun still shows, the even glare of the sky over the whole iris does not.
		auto* Specular = Scalar(TEXT("Specular"), 0.25f, 900);
		auto* IrisSpecular = Scalar(TEXT("IrisSpecular"), 0.05f, 950);
		auto* SpecularMix = Custom(TEXT("EyeSpecular"), CMOT_Float1,
			TEXT("float rr = length(Geo.xy);\n"
			"return lerp(Sclera, Iris, (1.0 - smoothstep(0.97, 1.05, rr)) * (1.0 - smoothstep(1.0, 1.07, Geo.z)));"),
			{{TEXT("Geo"), Geo, 0}, {TEXT("Sclera"), Specular, 0}, {TEXT("Iris"), IrisSpecular, 0}}, -600, 320);
		UMaterialEditingLibrary::ConnectMaterialProperty(SpecularMix, TEXT(""), MP_Specular);
		auto* Coat = Scalar(TEXT("Coat"), 0.45f, 1000);
		UMaterialEditingLibrary::ConnectMaterialProperty(Coat, TEXT(""), MP_CustomData0);
		auto* CoatRough = Scalar(TEXT("CoatRoughness"), 0.06f, 1100);
		UMaterialEditingLibrary::ConnectMaterialProperty(CoatRough, TEXT(""), MP_CustomData1);
		// Soft occlusion in the corners and under the lids, where the eyelids hide the sky.
		auto* Occlusion = Custom(TEXT("EyeOcclusion"), CMOT_Float1,
			TEXT("return 1.0 - 0.6 * Corner * smoothstep(0.5, 1.0, Socket);"),
			{{TEXT("Socket"), Socket, 0}, {TEXT("Corner"), Corner, 0}}, -600, 400);
		UMaterialEditingLibrary::ConnectMaterialProperty(Occlusion, TEXT(""), MP_AmbientOcclusion);
		// Only the shell shows (EyeTurn.h), drawn in to the size of the ball inside it, which the lids were made for.
		auto* Mask = Custom(TEXT("EyeMask"), CMOT_Float1, TEXT("return length(UV - float2(0.9353, 0.9332)) < 0.07 ? 1.0 : 0.0;"), {{TEXT("UV"), RawCoord, 0}}, -600, 550);
		UMaterialEditingLibrary::ConnectMaterialProperty(Mask, TEXT(""), MP_OpacityMask);
		auto* ShellNormal = Make(UMaterialExpressionVertexNormalWS::StaticClass(), -900, 700);
		auto* DrawIn = Custom(TEXT("EyeShellDrawnIn"), CMOT_Float3, TEXT(
			"float r = length(UV - float2(0.9353, 0.9332));\n"
			"if (r > 0.07) return float3(0.0, 0.0, 0.0);\n"
			"float over = r < 0.0127 ? lerp(0.150, 0.102, saturate((r - 0.0029) / 0.0098)) : lerp(0.102, 0.040, saturate((r - 0.0127) / 0.0063));\n"
			"return -N * lerp(over, 0.031, saturate((r - 0.0269) / 0.0093));"),
			{{TEXT("UV"), RawCoord, 0}, {TEXT("N"), ShellNormal, 0}}, -600, 700);
		UMaterialEditingLibrary::ConnectMaterialProperty(DrawIn, TEXT(""), MP_WorldPositionOffset);
		Material->PostEditChange();
		MhSave(Material);
		return Material;
	}

	// Jewellery (mh_common.add_jewellery): polished metal in one colour (Tint: gold, silver, steel...).
	UMaterial* MhMetalMaterial(IAssetTools& Tools)
	{
		const FString Name = TEXT("M_MH_Metal");
		const FString Path = MakeHumanAssetPath(MakeHumanFolder, Name);
		if (UMaterial* Existing = MhAlreadyMade<UMaterial>(Path))
		{
			return Existing;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, MakeHumanFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		auto* Tint = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -500, -200));
		Tint->ParameterName = TEXT("Tint");
		Tint->DefaultValue = FLinearColor(0.8f, 0.62f, 0.3f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Tint, TEXT("RGB"), MP_BaseColor);
		auto* Metal = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -500, 0));
		Metal->ParameterName = TEXT("Metallic");
		Metal->DefaultValue = 1.0f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Metal, TEXT(""), MP_Metallic);
		auto* Rough = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -500, 150));
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.25f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		MhAddWetness(Material, 1.0f, 0.1f);
		Material->PostEditChange();
		MhSave(Material);
		return Material;
	}

	// The small wet things round the eyes (tools/makehuman/eye_pieces.py, docs/design/eyes.md "Eye pieces"): the wet line on the lower
	// lid, the shadow under the upper one, the pink corners. Which is which stands in the texture place. The same numbers as look() there.
	UMaterial* MhEyePiecesMaterial(IAssetTools& Tools)
	{
		const FString Name = TEXT("M_MH_EyePieces");
		const FString Path = MakeHumanAssetPath(MakeHumanFolder, Name);
		if (UMaterial* Existing = MhAlreadyMade<UMaterial>(Path))
		{
			return Existing;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, MakeHumanFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		Material->BlendMode = BLEND_AlphaComposite;  // the wet line's shine keeps its full strength however thin the film is
		Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		Material->TwoSided = true;
		auto* Place = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -900, 0);
		auto* Look = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -600, 0));
		Look->Description = TEXT("EyePieces");
		Look->OutputType = CMOT_Float3;
		Look->Inputs.Reset();
		FCustomInput& PlaceIn = Look->Inputs.AddDefaulted_GetRef();
		PlaceIn.InputName = TEXT("UV");
		PlaceIn.Input.Connect(0, Place);
		FCustomOutput& CoverOut = Look->AdditionalOutputs.AddDefaulted_GetRef();
		CoverOut.OutputName = TEXT("OutCover");
		CoverOut.OutputType = CMOT_Float1;
		FCustomOutput& ShineOut = Look->AdditionalOutputs.AddDefaulted_GetRef();
		ShineOut.OutputName = TEXT("OutShine");
		ShineOut.OutputType = CMOT_Float1;
		Look->Code = TEXT(
			"float v = saturate(1.0 - UV.y);\n"  // the FBX import turns pictures upside down
			"float k = frac(UV.x);\n"
			"float3 colour = float3(0.30, 0.13, 0.11);\n"  // the lining behind the corners
			"OutCover = 1.0;\n"
			"OutShine = 0.6;\n"
			"if (UV.x < 1.0) { colour = float3(0.46, 0.22, 0.18); OutCover = 0.88 * (1.0 - smoothstep(0.25, 0.90, v)); OutShine = 1.0; }\n"
			"else if (UV.x < 2.0) { colour = float3(0.020, 0.010, 0.007); OutCover = 0.72 * pow(1.0 - v, 1.4); OutShine = 0.0; }\n"
			"else if (UV.x < 3.0) { colour = float3(0.50, 0.21, 0.18) * (0.45 + 0.55 * pow(saturate(sin(3.14159 * v)), 0.7));\n"
			"\tOutCover = 1.0 - smoothstep(0.45, 1.0, k); OutShine = 1.0 - smoothstep(0.6, 1.0, k); }\n"
			"return colour * OutCover;\n");
		Look->PostEditChange();
		auto* Rough = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -600, 300));
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.12f;
		auto* Mirror = Cast<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionMultiply::StaticClass(), -300, 200));
		UMaterialEditingLibrary::ConnectMaterialExpressions(Look, TEXT("OutShine"), Mirror, TEXT("A"));
		Mirror->ConstB = 0.5f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Look, TEXT("return"), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Look, TEXT("OutCover"), MP_Opacity);
		UMaterialEditingLibrary::ConnectMaterialProperty(Mirror, TEXT(""), MP_Specular);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		Material->PostEditChange();
		MhSave(Material);
		return Material;
	}

	UMaterial* MhBaseMaterial(IAssetTools& Tools, const FString& BaseName, bool bMasked, bool bSkin, bool bAlphaFromColor = false)
	{
		const FString Name = BaseName + TEXT("_Wet2");  // the current version (wetness, hair colour); earlier ones stay on disk unused
		const FString Path = MakeHumanAssetPath(MakeHumanFolder, Name);
		if (UMaterial* Existing = MhAlreadyMade<UMaterial>(Path))
		{
			return Existing;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, MakeHumanFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		if (bSkin)
		{
			Material->SetShadingModel(MSM_SubsurfaceProfile);
			Material->SubsurfaceProfile = LoadObject<USubsurfaceProfile>(nullptr, TEXT("/Game/MetaHumans/Common/Face/SubsurfaceProfiles/SSP_Head.SSP_Head"));
		}
		if (bMasked)
		{
			Material->BlendMode = BLEND_Masked;
			Material->TwoSided = true;
			// Hair cards, brows and lashes: soft edges (the cut-out dithered and smoothed by TSR, not a hard edge) and a
			// lower cut-off so the fine tips stay, which makes brows and lashes fuller.
			Material->DitherOpacityMask = true;
			Material->OpacityMaskClipValue = 0.2f;
		}
		UTexture* White = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		UTexture* Flat = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineMaterials/FlatNormal.FlatNormal"));
		auto* Color = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -600, -200));
		Color->ParameterName = TEXT("BaseColor");
		Color->Texture = White;
		auto* Tint = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -600, -400));
		Tint->ParameterName = TEXT("Tint");
		Tint->DefaultValue = FLinearColor::White;
		if (bMasked)
		{
			// Hair, brows and lashes: the colour is the tint, the texture only its strand detail (its lightness). Tint times
			// the brown texture made white or platinum hair (the Drow's) come out light brown.
			auto* HairColour = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -300, -250));
			HairColour->OutputType = CMOT_Float3;
			HairColour->Description = TEXT("HairColour");
			HairColour->Code = TEXT("return Tint * lerp(0.5, 1.1, saturate(dot(Tex, float3(0.3, 0.59, 0.11)) * 3.0));");
			HairColour->Inputs.SetNum(2);
			HairColour->Inputs[0].InputName = TEXT("Tex");
			HairColour->Inputs[1].InputName = TEXT("Tint");
			HairColour->Inputs[0].Input.Connect(0, Color);
			HairColour->Inputs[1].Input.Connect(0, Tint);
			UMaterialEditingLibrary::ConnectMaterialProperty(HairColour, TEXT(""), MP_BaseColor);
		}
		else
		{
			auto* Tinted = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionMultiply::StaticClass(), -300, -250);
			UMaterialEditingLibrary::ConnectMaterialExpressions(Color, TEXT("RGB"), Tinted, TEXT("A"));
			UMaterialEditingLibrary::ConnectMaterialExpressions(Tint, TEXT("RGB"), Tinted, TEXT("B"));
			UMaterialEditingLibrary::ConnectMaterialProperty(Tinted, TEXT(""), MP_BaseColor);
		}
		if (bMasked && bAlphaFromColor)
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(Color, TEXT("A"), MP_OpacityMask);
		}
		auto* Normal = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -600, 100));
		Normal->ParameterName = TEXT("Normal");
		Normal->Texture = Flat;
		Normal->SamplerType = SAMPLERTYPE_Normal;
		UMaterialEditingLibrary::ConnectMaterialProperty(Normal, TEXT("RGB"), MP_Normal);
		auto* Rough = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -300, 300));
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = bSkin ? 0.55f : 0.75f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		if (bMasked && !bAlphaFromColor)
		{
			auto* Opacity = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -600, 400));
			Opacity->ParameterName = TEXT("Opacity");
			Opacity->Texture = White;
			Opacity->SamplerType = SAMPLERTYPE_LinearColor;
			UMaterialEditingLibrary::ConnectMaterialProperty(Opacity, TEXT("R"), MP_OpacityMask);
		}
		// Hair and cards darken and gloss the most when wet; plain parts (horns, the cat's fur) a little less.
		MhAddWetness(Material, bMasked ? 0.55f : 0.7f, bSkin ? 0.12f : 0.3f);
		Material->PostEditChange();
		MhSave(Material);
		return Material;
	}

	// The bones of a chain, start to end (walking up from the end).
	TArray<int32> MhChainBones(const FReferenceSkeleton& Ref, const FBoneChain& Chain)
	{
		TArray<int32> Out;
		const int32 Start = Ref.FindBoneIndex(Chain.StartBone.BoneName);
		for (int32 b = Ref.FindBoneIndex(Chain.EndBone.BoneName); b != INDEX_NONE; b = Ref.GetParentIndex(b))
		{
			Out.Insert(b, 0);
			if (b == Start)
			{
				return Out;
			}
		}
		return {};
	}

	// The target's retarget pose, turned so each chain bone points where the source's matching bone points in the
	// source's reference pose (an A pose's arms and legs differ between skeletons; unaligned, the retargeted walk
	// keeps the target's own spread). The engine's auto align needs the editor's processor; this is the same idea:
	// local deltas, NewLocal = RefLocal * Delta.
	void MhAlignRetargetPose(UIKRetargeterController* Controller, const UIKRigDefinition* SourceRig, const USkeletalMesh* SourceMesh,
		const UIKRigDefinition* TargetRig, const USkeletalMesh* TargetMesh, bool bAlignSpine = true)
	{
		const FReferenceSkeleton& SRef = SourceMesh->GetRefSkeleton();
		const FReferenceSkeleton& TRef = TargetMesh->GetRefSkeleton();
		// The source as its retarget pose has it (the template's source pose may turn bones off its reference pose).
		TArray<FTransform> SLocal = SRef.GetRefBonePose();
		int32 SourceTurned = 0;
		for (int32 b = 0; b < SRef.GetNum(); ++b)
		{
			const FQuat Delta = Controller->GetRotationOffsetForRetargetPoseBone(SRef.GetBoneName(b), ERetargetSourceOrTarget::Source);
			if (!Delta.Equals(FQuat::Identity, 1.0e-4f))
			{
				SLocal[b].SetRotation(SLocal[b].GetRotation() * Delta);
				++SourceTurned;
			}
		}
		TArray<FTransform> SGlobal;
		FAnimationRuntime::FillUpComponentSpaceTransforms(SRef, SLocal, SGlobal);
		UE_LOG(LogMakeHumanArt, Display, TEXT("  source retarget pose %s: %d bones off the reference pose"),
			*Controller->GetCurrentRetargetPoseName(ERetargetSourceOrTarget::Source).ToString(), SourceTurned);
		TArray<FTransform> Local = TRef.GetRefBonePose();
		const auto Globals = [&]()
		{
			TArray<FTransform> G;
			FAnimationRuntime::FillUpComponentSpaceTransforms(TRef, Local, G);
			return G;
		};
		const FName Aligned[] = {TEXT("Spine"), TEXT("Neck"), TEXT("LeftClavicle"), TEXT("RightClavicle"), TEXT("LeftArm"), TEXT("RightArm"),
			TEXT("LeftLeg"), TEXT("RightLeg")};
		int32 Turned = 0;
		for (const FName& Name : Aligned)
		{
			if (!bAlignSpine && (Name == TEXT("Spine") || Name == TEXT("Neck")))
			{
				continue;
			}
			const FBoneChain* TChain = TargetRig->GetRetargetChainByName(Name);
			const FBoneChain* SChain = SourceRig->GetRetargetChainByName(Name);
			if (!TChain || !SChain)
			{
				continue;
			}
			const TArray<int32> TBones = MhChainBones(TRef, *TChain);
			const TArray<int32> SBones = MhChainBones(SRef, *SChain);
			// A one-bone chain (clavicle) points at its first child in the chain below; use the next chain's start.
			TArray<int32> TPath = TBones, SPath = SBones;
			if (TPath.Num() == 1 || SPath.Num() == 1)
			{
				const FName Next = Name == TEXT("LeftClavicle") ? FName(TEXT("LeftArm")) : Name == TEXT("RightClavicle") ? FName(TEXT("RightArm")) : NAME_None;
				const FBoneChain* TN = Next.IsNone() ? nullptr : TargetRig->GetRetargetChainByName(Next);
				const FBoneChain* SN = Next.IsNone() ? nullptr : SourceRig->GetRetargetChainByName(Next);
				if (!TN || !SN)
				{
					continue;
				}
				TPath = {TBones[0], TRef.FindBoneIndex(TN->StartBone.BoneName)};
				SPath = {SBones[0], SRef.FindBoneIndex(SN->StartBone.BoneName)};
			}
			if (TPath.Num() < 2 || SPath.Num() < 2 || TPath.Contains(INDEX_NONE) || SPath.Contains(INDEX_NONE))
			{
				continue;
			}
			for (int32 k = 0; k + 1 < TPath.Num(); ++k)
			{
				// The source segment at the same place along its chain.
				const float T = TPath.Num() > 2 ? static_cast<float>(k) / (TPath.Num() - 2) : 0.0f;
				const int32 j = FMath::Clamp(FMath::RoundToInt32(T * (SPath.Num() - 2)), 0, SPath.Num() - 2);
				const FVector SDir = (SGlobal[SPath[j + 1]].GetLocation() - SGlobal[SPath[j]].GetLocation()).GetSafeNormal();
				const TArray<FTransform> G = Globals();
				const int32 Bone = TPath[k];
				const FVector TDir = (G[TPath[k + 1]].GetLocation() - G[Bone].GetLocation()).GetSafeNormal();
				if (SDir.IsNearlyZero() || TDir.IsNearlyZero())
				{
					continue;
				}
				const FQuat Turn = FQuat::FindBetweenNormals(TDir, SDir);
				const FQuat NewGlobal = Turn * G[Bone].GetRotation();
				const int32 Parent = TRef.GetParentIndex(Bone);
				const FQuat ParentGlobal = Parent == INDEX_NONE ? FQuat::Identity : G[Parent].GetRotation();
				Local[Bone].SetRotation((ParentGlobal.Inverse() * NewGlobal).GetNormalized());
				++Turned;
			}
		}
		const TArray<FTransform>& RefLocal = TRef.GetRefBonePose();
		for (int32 b = 0; b < TRef.GetNum(); ++b)
		{
			const FQuat Delta = (RefLocal[b].GetRotation().Inverse() * Local[b].GetRotation()).GetNormalized();
			if (!Delta.Equals(FQuat::Identity, 1.0e-4f))
			{
				Controller->SetRotationOffsetForRetargetPoseBone(TRef.GetBoneName(b), Delta, ERetargetSourceOrTarget::Target);
			}
		}
		UE_LOG(LogMakeHumanArt, Display, TEXT("  retarget pose: %d bones turned to the source's directions"), Turned);
	}

	const TCHAR* const MhClipsFolder = TEXT("/Game/Rim3D/Generated/Animations");

	// A Mixamo skeleton's retarget chains by the game rigs' chain names (lower case): bone pairs, and the root.
	bool MhMixamoChains(const FReferenceSkeleton& Ref, TMap<FString, TPair<FName, FName>>& Out, FName& OutRoot)
	{
		FString Prefix;
		bool bMixamo = false;
		for (const TCHAR* Try : {TEXT("mixamorig:"), TEXT("mixamorig_"), TEXT("mixamorig"), TEXT("")})
		{
			if (Ref.FindBoneIndex(FName(*(FString(Try) + TEXT("Hips")))) != INDEX_NONE && Ref.FindBoneIndex(FName(*(FString(Try) + TEXT("LeftUpLeg")))) != INDEX_NONE)
			{
				Prefix = Try;
				bMixamo = true;
				break;
			}
		}
		if (!bMixamo)
		{
			return false;
		}
		const auto B = [&](const FString& Name) { return FName(*(Prefix + Name)); };
		Out.Add(TEXT("root"), {Ref.GetBoneName(0), Ref.GetBoneName(0)});
		Out.Add(TEXT("spine"), {B(TEXT("Spine")), B(TEXT("Spine2"))});
		Out.Add(TEXT("neck"), {B(TEXT("Neck")), B(TEXT("Neck"))});
		Out.Add(TEXT("head"), {B(TEXT("Head")), B(TEXT("Head"))});
		for (const FString S : {FString(TEXT("Left")), FString(TEXT("Right"))})
		{
			Out.Add((S + TEXT("Clavicle")).ToLower(), {B(S + TEXT("Shoulder")), B(S + TEXT("Shoulder"))});
			Out.Add((S + TEXT("Arm")).ToLower(), {B(S + TEXT("Arm")), B(S + TEXT("Hand"))});
			Out.Add((S + TEXT("Leg")).ToLower(), {B(S + TEXT("UpLeg")), B(S + TEXT("Foot"))});
			Out.Add((S + TEXT("Toe")).ToLower(), {B(S + TEXT("ToeBase")), B(S + TEXT("ToeBase"))});
			for (const TCHAR* Finger : {TEXT("Thumb"), TEXT("Index"), TEXT("Middle"), TEXT("Ring"), TEXT("Pinky")})
			{
				if (Ref.FindBoneIndex(B(S + TEXT("Hand") + Finger + TEXT("1"))) != INDEX_NONE)
				{
					Out.Add((S + Finger).ToLower(), {B(S + TEXT("Hand") + Finger + TEXT("1")), B(S + TEXT("Hand") + Finger + TEXT("3"))});
				}
			}
		}
		OutRoot = B(TEXT("Hips"));
		return true;
	}

	// A Mixamo skeleton's IK rig (the mannequin rig's chain names on its bones) and a retargeter from it onto the game's
	// mannequin, in Source. Null if the skeleton is not Mixamo's or the mannequin's assets are missing.
	UIKRetargeter* MhClipRetargeter(IAssetTools& Tools, const FString& Name, USkeletalMesh* Mesh, const FString& Source, int32& Failures,
		USkeletalMesh*& TargetMesh)
	{
		TMap<FString, TPair<FName, FName>> Chains;
		FName Root;
		if (!MhMixamoChains(Mesh->GetRefSkeleton(), Chains, Root))
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("Clip %s: not a Mixamo skeleton (only Mixamo clips are set up)"), *Name);
			return nullptr;
		}
		UIKRigDefinition* Target = LoadObject<UIKRigDefinition>(nullptr, MhSourceRig);
		TargetMesh = Target ? Target->GetPreviewMesh() : nullptr;
		UIKRetargeter* TemplateRetargeter = LoadObject<UIKRetargeter>(nullptr, MhTemplateRetargeter);
		if (!Target || !TargetMesh || !TemplateRetargeter)
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("Clip %s: no mannequin IK rig, its mesh or the template retargeter"), *Name);
			return nullptr;
		}
		// Already made (a -Clips -Only run adds clips to what is there): used as it is.
		const FString MadeName = TEXT("RTG_") + Name + TEXT("_to_UEFN");
		if (UIKRetargeter* Made = LoadObject<UIKRetargeter>(nullptr, *(Source / MadeName + TEXT(".") + MadeName), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return Made;
		}
		// The clip's IK rig: the mannequin rig's chain names on the Mixamo bones.
		UIKRigDefinition* Rig = Cast<UIKRigDefinition>(Tools.CreateAsset(TEXT("IK_") + Name + TEXT("_Source"), Source, UIKRigDefinition::StaticClass(), NewObject<UIKRigDefinitionFactory>()));
		UIKRigController* RigController = UIKRigController::GetController(Rig);
		RigController->SetSkeletalMesh(Mesh);
		int32 Mapped = 0;
		for (const FBoneChain& Chain : Target->GetRetargetChains())
		{
			if (const TPair<FName, FName>* Bones = Chains.Find(Chain.ChainName.ToString().ToLower()))
			{
				RigController->AddRetargetChain(Chain.ChainName, Bones->Key, Bones->Value, NAME_None);
				++Mapped;
			}
		}
		RigController->SetRetargetRoot(Root);
		Failures += MhSave(Rig) ? 0 : 1;
		UE_LOG(LogMakeHumanArt, Display, TEXT("Clip %s: IK rig with %d of the mannequin's %d chains"), *Name, Mapped, Target->GetRetargetChains().Num());
		// The retargeter: the template's ops, Mixamo to the mannequin.
		UIKRetargeter* Retargeter = Cast<UIKRetargeter>(Tools.DuplicateAsset(TEXT("RTG_") + Name + TEXT("_to_UEFN"), Source, TemplateRetargeter));
		UIKRetargeterController* Controller = UIKRetargeterController::GetController(Retargeter);
		Controller->SetIKRig(ERetargetSourceOrTarget::Source, Rig);
		Controller->SetPreviewMesh(ERetargetSourceOrTarget::Source, Mesh);
		Controller->SetIKRig(ERetargetSourceOrTarget::Target, Target);
		Controller->SetPreviewMesh(ERetargetSourceOrTarget::Target, TargetMesh);
		Controller->AssignIKRigToAllOps(ERetargetSourceOrTarget::Source, Rig);
		Controller->AssignIKRigToAllOps(ERetargetSourceOrTarget::Target, Target);
		for (int32 Op = 0; Op < Controller->GetNumRetargetOps(); ++Op)
		{
			FInstancedStruct* Struct = Controller->GetRetargetOpStructAtIndex(Op);
			const FString Type = Struct && Struct->GetScriptStruct() ? Struct->GetScriptStruct()->GetName() : FString();
			// The IK step off as well (-ClipIK keeps it): the mannequin's full-body IK bent its upper spine to reach the hand
			// goals, so every clip came out leaning 30 to 90 degrees more than its source (bodies folded at the waist, or
			// "sideways into the ground"). FK alone matches the source's lean; each body's own retargeter still plants feet.
			const bool bNoIK = !FParse::Param(FCommandLine::Get(), TEXT("ClipIK")) && (Type == TEXT("IKRetargetRunIKRigOp") || Type == TEXT("IKRetargetSpeedPlantingOp"));
			if (Type == TEXT("IKRetargetBlendToSourceOp") || Type == TEXT("IKRetargetOffsetGoalsOp") || bNoIK)
			{
				Controller->SetRetargetOpEnabled(Op, false);
			}
			FStructProperty* SettingsProperty = Struct && Struct->GetScriptStruct() ? FindFProperty<FStructProperty>(Struct->GetScriptStruct(), TEXT("Settings")) : nullptr;
			void* Settings = SettingsProperty ? SettingsProperty->ContainerPtrToValuePtr<void>(Struct->GetMutableMemory()) : nullptr;
			for (const TPair<const TCHAR*, FName>& Bone : {TPair<const TCHAR*, FName>(TEXT("SourcePelvisBone"), Root), TPair<const TCHAR*, FName>(TEXT("TargetPelvisBone"), FName(TEXT("pelvis")))})
			{
				FStructProperty* Property = SettingsProperty ? FindFProperty<FStructProperty>(SettingsProperty->Struct, Bone.Key) : nullptr;
				if (Property && Property->Struct == FBoneReference::StaticStruct())
				{
					Property->ContainerPtrToValuePtr<FBoneReference>(Settings)->BoneName = Bone.Value;
				}
			}
		}
		Controller->AutoMapChains(EAutoMapChainType::Exact, true);
		// Mixamo stands in a T pose, the mannequin in an A pose: the mannequin's retarget pose is turned to match.
		TArray<FName> Poses;
		Controller->GetRetargetPoses(ERetargetSourceOrTarget::Target).GetKeys(Poses);
		const FName Current = Controller->GetCurrentRetargetPoseName(ERetargetSourceOrTarget::Target);
		for (const FName& Pose : Poses)
		{
			Controller->SetCurrentRetargetPose(Pose, ERetargetSourceOrTarget::Target);
			Controller->ResetRetargetPose(Pose, {}, ERetargetSourceOrTarget::Target);
			// Limbs only: both spines stand upright already, and turning the mannequin's five spine bones to the source's
			// curved three left the mannequin's retarget pose leaning, so every clip came out leaning 30 to 60 degrees.
			MhAlignRetargetPose(Controller, Rig, Mesh, Target, TargetMesh, false);
		}
		Controller->SetCurrentRetargetPose(Current, ERetargetSourceOrTarget::Target);
		Failures += MhSave(Retargeter) ? 0 : 1;
		return Retargeter;
	}

	// One animation clip (assets/animations.json): its FBX imported with its skeleton, an IK rig for that skeleton (a
	// Mixamo one), a retargeter from it onto the game's mannequin (UEFN), and the clip retargeted onto the mannequin as
	// <folder>/A_<name>. The pawns play mannequin animations, and every body takes them through its own retargeter.
	int32 MhMakeClip(IAssetTools& Tools, const FString& Name, const FString& Fbx)
	{
		const FString Folder = FString(MhClipsFolder) / Name;
		const FString Source = Folder / TEXT("Source");
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = Fbx;
		Task->DestinationPath = Source;
		Task->DestinationName = TEXT("SK_") + Name + TEXT("_Source");
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		UFbxFactory* Factory = NewObject<UFbxFactory>();
		Factory->ImportUI = NewObject<UFbxImportUI>(Factory);
		Factory->ImportUI->bImportMesh = true;
		Factory->ImportUI->bImportAsSkeletal = true;
		Factory->ImportUI->MeshTypeToImport = FBXIT_SkeletalMesh;
		Factory->ImportUI->bImportAnimations = true;
		Factory->ImportUI->bImportMaterials = false;
		Factory->ImportUI->bImportTextures = false;
		Factory->ImportUI->bCreatePhysicsAsset = false;
		Factory->ImportUI->SkeletalMeshImportData->bImportMorphTargets = false;
		Factory->ImportUI->SkeletalMeshImportData->bConvertScene = true;
		Task->Factory = Factory;
		Task->Options = Factory->ImportUI;
		Tools.ImportAssetTasks({Task});
		USkeletalMesh* Mesh = nullptr;
		for (UObject* Object : Task->GetObjects())
		{
			Mesh = Mesh ? Mesh : Cast<USkeletalMesh>(Object);
		}
		if (!Mesh)
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("Clip %s: importing %s made no skeletal mesh"), *Name, *Fbx);
			return 1;
		}
		int32 Failures = 0;
		Failures += MhSave(Mesh) ? 0 : 1;
		if (Mesh->GetSkeleton())
		{
			Failures += MhSave(Mesh->GetSkeleton()) ? 0 : 1;
		}
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Found;
		Registry.ScanPathsSynchronous({Source}, true);
		Registry.GetAssetsByPath(FName(*Source), Found, true);
		TArray<FAssetData> Sequences;
		for (const FAssetData& Asset : Found)
		{
			if (UAnimSequence* Sequence = Cast<UAnimSequence>(Asset.GetAsset()))
			{
				Failures += MhSave(Sequence) ? 0 : 1;
				Sequences.Add(FAssetData(Sequence));
				UE_LOG(LogMakeHumanArt, Display, TEXT("Clip %s: %s, %.2f s, %d keys"), *Name, *Sequence->GetName(), Sequence->GetPlayLength(),
					Sequence->GetNumberOfSampledKeys());
			}
		}
		if (Sequences.IsEmpty())
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("Clip %s: no animation in %s"), *Name, *Fbx);
			return Failures + 1;
		}
		USkeletalMesh* TargetMesh = nullptr;
		UIKRetargeter* Retargeter = MhClipRetargeter(Tools, Name, Mesh, Source, Failures, TargetMesh);
		if (!Retargeter)
		{
			return Failures + 1;
		}
		// The clip on the mannequin.
		FIKRetargetBatchOperationInputs Inputs;
		Inputs.AssetsToRetarget = Sequences;
		Inputs.SourceMesh = Mesh;
		Inputs.TargetMesh = TargetMesh;
		Inputs.IKRetargetAsset = Retargeter;
		Inputs.TargetPath = Folder;
		Inputs.Prefix = TEXT("A_");
		Inputs.bIncludeReferencedAssets = false;
		Inputs.bOverwriteExistingFiles = true;
		const TArray<FAssetData> Made = UIKRetargetBatchOperation::RunBatchRetarget(Inputs);
		int32 Saved = 0;
		for (const FAssetData& Asset : Made)
		{
			if (UAnimSequence* Sequence = Cast<UAnimSequence>(Asset.GetAsset()))
			{
				// One name per clip for the game: a copy as <folder>/A_<name>.
				UAnimSequence* Named = Cast<UAnimSequence>(Tools.DuplicateAsset(TEXT("A_") + Name, Folder, Sequence));
				Sequence = Named ? Named : Sequence;
				Failures += MhSave(Sequence) ? 0 : 1;
				++Saved;
				UE_LOG(LogMakeHumanArt, Display, TEXT("Clip %s: retargeted onto the mannequin as %s (%s), %.2f s"), *Name, *Sequence->GetName(),
					*Sequence->GetOutermost()->GetName(), Sequence->GetPlayLength());
				break;
			}
		}
		if (Saved == 0)
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("Clip %s: the batch retarget made nothing"), *Name);
			++Failures;
		}
		return Failures;
	}

	// A set of clips on one skeleton (assets/animations.json "sets": Mixamo's Y Bot): the skeleton's mesh imported once
	// with one retargeter, every clip's FBX imported as an animation of that skeleton, and all retargeted onto the
	// mannequin in one batch, as <folder>/<category>/A_<name>.
	int32 MhMakeClipSet(IAssetTools& Tools, const FString& SetName, const FString& SkeletonFbx, const TArray<TTuple<FString, FString, FString>>& Clips)
	{
		const FString Source = FString(MhClipsFolder) / SetName / TEXT("Source");
		int32 Failures = 0;
		UAssetImportTask* MeshTask = NewObject<UAssetImportTask>();
		MeshTask->Filename = SkeletonFbx;
		MeshTask->DestinationPath = Source;
		MeshTask->DestinationName = TEXT("SK_") + SetName;
		MeshTask->bAutomated = true;
		MeshTask->bReplaceExisting = true;
		MeshTask->bSave = false;
		UFbxFactory* MeshFactory = NewObject<UFbxFactory>();
		MeshFactory->ImportUI = NewObject<UFbxImportUI>(MeshFactory);
		MeshFactory->ImportUI->bImportMesh = true;
		MeshFactory->ImportUI->bImportAsSkeletal = true;
		MeshFactory->ImportUI->MeshTypeToImport = FBXIT_SkeletalMesh;
		MeshFactory->ImportUI->bImportAnimations = false;
		MeshFactory->ImportUI->bImportMaterials = false;
		MeshFactory->ImportUI->bImportTextures = false;
		MeshFactory->ImportUI->bCreatePhysicsAsset = false;
		MeshFactory->ImportUI->SkeletalMeshImportData->bConvertScene = true;
		MeshTask->Factory = MeshFactory;
		MeshTask->Options = MeshFactory->ImportUI;
		Tools.ImportAssetTasks({MeshTask});
		USkeletalMesh* Mesh = nullptr;
		for (UObject* Object : MeshTask->GetObjects())
		{
			Mesh = Mesh ? Mesh : Cast<USkeletalMesh>(Object);
		}
		if (!Mesh || !Mesh->GetSkeleton())
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("Clip set %s: importing %s made no skeletal mesh"), *SetName, *SkeletonFbx);
			return 1;
		}
		Failures += MhSave(Mesh) ? 0 : 1;
		Failures += MhSave(Mesh->GetSkeleton()) ? 0 : 1;
		USkeletalMesh* TargetMesh = nullptr;
		UIKRetargeter* Retargeter = MhClipRetargeter(Tools, SetName, Mesh, Source, Failures, TargetMesh);
		if (!Retargeter)
		{
			return Failures + 1;
		}
		// Every clip onto that skeleton, then retargeted, a category at a time.
		TMap<FString, TArray<TPair<FString, UAnimSequence*>>> ByCategory;
		int32 Imported = 0;
		for (const TTuple<FString, FString, FString>& Clip : Clips)
		{
			const FString& Name = Clip.Get<0>();
			const FString& Category = Clip.Get<1>();
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = Clip.Get<2>();
			Task->DestinationPath = Source / TEXT("Raw");
			Task->DestinationName = Name;
			Task->bAutomated = true;
			Task->bReplaceExisting = true;
			Task->bSave = false;
			UFbxFactory* Factory = NewObject<UFbxFactory>();
			Factory->ImportUI = NewObject<UFbxImportUI>(Factory);
			Factory->ImportUI->bImportMesh = false;
			Factory->ImportUI->bImportAsSkeletal = true;
			Factory->ImportUI->MeshTypeToImport = FBXIT_Animation;
			Factory->ImportUI->bImportAnimations = true;
			Factory->ImportUI->bImportMaterials = false;
			Factory->ImportUI->bImportTextures = false;
			Factory->ImportUI->Skeleton = Mesh->GetSkeleton();
			Factory->ImportUI->AnimSequenceImportData->bConvertScene = true;
			Task->Factory = Factory;
			Task->Options = Factory->ImportUI;
			Tools.ImportAssetTasks({Task});
			UAnimSequence* Sequence = nullptr;
			for (UObject* Object : Task->GetObjects())
			{
				Sequence = Sequence ? Sequence : Cast<UAnimSequence>(Object);
			}
			if (!Sequence)
			{
				// An FBX with a skinned mesh in it (Mixamo's "with skin" downloads) makes <name>_Anim beside the mesh.
				const FString AnimPath = Source / TEXT("Raw") / (Name + TEXT("_Anim"));
				Sequence = LoadObject<UAnimSequence>(nullptr, *(AnimPath + TEXT(".") + Name + TEXT("_Anim")));
				if (Sequence && Sequence->GetSkeleton() != Mesh->GetSkeleton())
				{
					UE_LOG(LogMakeHumanArt, Warning, TEXT("Clip %s: on its own skeleton, not the set's"), *Name);
					Sequence = nullptr;
				}
			}
			if (!Sequence)
			{
				UE_LOG(LogMakeHumanArt, Warning, TEXT("Clip %s: no animation from %s"), *Name, *Clip.Get<2>());
				continue;
			}
			MhSave(Sequence);  // the raw clip on the set's skeleton, kept for checks (-ProbeAnim)
			ByCategory.FindOrAdd(Category).Add({Name, Sequence});
			++Imported;
		}
		int32 Saved = 0;
		for (TPair<FString, TArray<TPair<FString, UAnimSequence*>>>& Category : ByCategory)
		{
			const FString Folder = FString(MhClipsFolder) / SetName / Category.Key.Replace(TEXT(" "), TEXT("")).Replace(TEXT("/"), TEXT(""));
			FIKRetargetBatchOperationInputs Inputs;
			for (const TPair<FString, UAnimSequence*>& Clip : Category.Value)
			{
				Inputs.AssetsToRetarget.Add(FAssetData(Clip.Value));
			}
			Inputs.SourceMesh = Mesh;
			Inputs.TargetMesh = TargetMesh;
			Inputs.IKRetargetAsset = Retargeter;
			Inputs.TargetPath = Folder;
			Inputs.Prefix = TEXT("A_");
			Inputs.bIncludeReferencedAssets = false;
			Inputs.bOverwriteExistingFiles = true;
			for (const FAssetData& Asset : UIKRetargetBatchOperation::RunBatchRetarget(Inputs))
			{
				if (UAnimSequence* Sequence = Cast<UAnimSequence>(Asset.GetAsset()))
				{
					Failures += MhSave(Sequence) ? 0 : 1;
					++Saved;
				}
			}
			UE_LOG(LogMakeHumanArt, Display, TEXT("Clip set %s: %s, %d clips"), *SetName, *Category.Key, Category.Value.Num());
		}
		UE_LOG(LogMakeHumanArt, Display, TEXT("Clip set %s: %d of %d clips imported, %d retargeted onto the mannequin"), *SetName, Imported, Clips.Num(), Saved);
		return Failures;
	}

	// The body with a rounder outline (tools/makehuman/mh_smooth.py, <name>_Smooth.fbx) as its second level of detail. Never
	// picked by size: the pawn asks for it near the camera (ASimPawnActor::UpdateSmoothOutline). The first level stays the body
	// it was, so without the file, or with the new bodies switched off, nothing changes.
	void MhAddSmoothOutline(USkeletalMesh* Mesh, const FString& Fbx)
	{
		const FString Smooth = FPaths::ConvertRelativePathToFull(FPaths::GetBaseFilename(Fbx, false) + TEXT("_Smooth.fbx"));
		if (!FPaths::FileExists(Smooth))
		{
			return;
		}
		const int32 Morphs = Mesh->GetMorphTargets().Num();
		if (Mesh->GetLODNum() != 1 || USkeletalMeshEditorSubsystem::ImportLOD(Mesh, 1, Smooth) != 1)
		{
			UE_LOG(LogMakeHumanArt, Warning, TEXT("%s: its smooth outline did not import; it is drawn as before"), *Mesh->GetName());
			return;
		}
		if (FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(1))
		{
			Info->ScreenSize.Default = 0.0f;
		}
		UE_LOG(LogMakeHumanArt, Display, TEXT("%s: smooth outline added, %d morphs (%d before)"), *Mesh->GetName(), Mesh->GetMorphTargets().Num(), Morphs);
	}

	// A second body of a base ("variantOf": the creator base with a MetaHuman head mesh, tools/makehuman/mh_headtopo.py):
	// imported onto the base's own skeleton, each material slot taking the base's material of the same slot name, so the
	// game swaps one for the other with nothing else changing (the base's retargeter, garments, skin materials).
	int32 MhMakeVariant(IAssetTools& Tools, const FMakeHumanCharacterFiles& Files, const FString& BaseName, const FString& Folder)
	{
		USkeletalMesh* Base = LoadObject<USkeletalMesh>(nullptr, *MakeHumanAssetPath(*Folder, MakeHumanMeshName(BaseName)));
		if (!Base)
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("%s: its base %s is not imported"), *Files.Name, *BaseName);
			return 1;
		}
		USkeletalMesh* Mesh = MhImportFbx(Tools, Files.Fbx, Folder, MakeHumanMeshName(Files.Name), Base->GetSkeleton());
		if (!Mesh)
		{
			return 1;
		}
		MhAddSmoothOutline(Mesh, Files.Fbx);
		int32 Matched = 0;
		for (FSkeletalMaterial& Material : Mesh->GetMaterials())
		{
			for (const FSkeletalMaterial& Own : Base->GetMaterials())
			{
				if (Own.MaterialSlotName == Material.MaterialSlotName)
				{
					Material.MaterialInterface = Own.MaterialInterface;
					++Matched;
					break;
				}
			}
		}
		if (Base->GetPhysicsAsset())
		{
			Mesh->SetPhysicsAsset(Base->GetPhysicsAsset());
		}
		Mesh->PostEditChange();
		UE_LOG(LogMakeHumanArt, Display, TEXT("%s (of %s): %d of %d material slots matched, %d morphs"), *Mesh->GetName(), *BaseName, Matched,
			Mesh->GetMaterials().Num(), Mesh->GetMorphTargets().Num());
		int32 Failures = Matched == Mesh->GetMaterials().Num() ? 0 : 1;
		Failures += MhSave(Mesh) ? 0 : 1;
		return Failures;
	}

	// One character: the mesh, its skin, its IK rig and the retargeter from the game's mannequin.
	int32 MhMakeCharacter(IAssetTools& Tools, const FMakeHumanCharacterFiles& Files, const TSharedPtr<FJsonObject>& Config, const FString& Folder)
	{
		int32 Failures = 0;
		USkeletalMesh* Mesh = MhImportFbx(Tools, Files.Fbx, Folder, MakeHumanMeshName(Files.Name));
		if (!Mesh)
		{
			return 1;
		}
		MhAddSmoothOutline(Mesh, Files.Fbx);
		UE_LOG(LogMakeHumanArt, Display, TEXT("%s: %d bones, %d LODs, %d material slots, %d morphs"), *Mesh->GetName(), Mesh->GetRefSkeleton().GetNum(),
			Mesh->GetLODNum(), Mesh->GetMaterials().Num(), Mesh->GetMorphTargets().Num());

		UMaterialInterface* SkinBase = MhSkinDetailMaterial(Tools, LoadObject<UMaterialInterface>(nullptr, *PawnLooksAssetPath(PawnLooksSkinMaterial)));
		{
			FString Bones;
			for (int32 b = 0; b < Mesh->GetRefSkeleton().GetNum(); ++b)
			{
				Bones += Mesh->GetRefSkeleton().GetBoneName(b).ToString() + TEXT(" ");
			}
			UE_LOG(LogMakeHumanArt, Display, TEXT("  bones: %s"), *Bones);
		}
		// A model that brings its own textures: one material instance per slot, from the "materials" map
		// (slot name -> {"color", "normal", "opacity", "skin"}; texture files relative to "textures").
		const TSharedPtr<FJsonObject>* MaterialMap = nullptr;
		TSharedPtr<FJsonObject> Manifest;
		{
			FString Text;
			if (FFileHelper::LoadFileToString(Text, *(FPaths::GetPath(Files.Fbx) / TEXT("materials.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest) && Manifest)
			{
				MaterialMap = &Manifest;
			}
		}
		if (MaterialMap || (Config && Config->TryGetObjectField(TEXT("materials"), MaterialMap)))
		{
			FString TextureDir;
			if (Config)
			{
				Config->TryGetStringField(TEXT("textures"), TextureDir);
			}
			TMap<FString, UTexture2D*> Imported;
			const auto Texture = [&](const FString& File, bool bColor) -> UTexture2D*
			{
				if (File.IsEmpty())
				{
					return nullptr;
				}
				if (UTexture2D** Found = Imported.Find(File))
				{
					return *Found;
				}
				const FString Name = TEXT("T_") + Files.Name + TEXT("_") + FPaths::GetBaseFilename(File).Replace(TEXT(" "), TEXT("_")).Replace(TEXT("."), TEXT("_"));
				UTexture2D* T = MhImportTexture(FPaths::IsRelative(File) && !TextureDir.IsEmpty() ? TextureDir / File : File, Folder, Name, bColor);
				if (T)
				{
					MhSave(T);
				}
				Imported.Add(File, T);
				return T;
			};
			for (int32 Slot = 0; Slot < Mesh->GetMaterials().Num(); ++Slot)
			{
				FSkeletalMaterial& Material = Mesh->GetMaterials()[Slot];
				const TSharedPtr<FJsonObject>* Entry = nullptr;
				const FString Key = Material.MaterialSlotName.ToString();
				if (!(*MaterialMap)->TryGetObjectField(Key, Entry))
				{
					UE_LOG(LogMakeHumanArt, Warning, TEXT("  slot %d %s: not in the materials map"), Slot, *Key);
					continue;
				}
				FString Opacity;
				(*Entry)->TryGetStringField(TEXT("opacity"), Opacity);
				bool bSkin = false;
				(*Entry)->TryGetBoolField(TEXT("skin"), bSkin);
				bool bAlpha = false;
				(*Entry)->TryGetBoolField(TEXT("alpha"), bAlpha);
				FString ColorFile, NormalFile;
				(*Entry)->TryGetStringField(TEXT("color"), ColorFile);
				(*Entry)->TryGetStringField(TEXT("normal"), NormalFile);
				if (bSkin && SkinBase)
				{
					// Skin: our skin material, so the pawn's skin colour drives it like the MetaHumans'.
					UTexture2D* SkinColor = Texture(ColorFile.IsEmpty() ? Files.SkinTexture : ColorFile, true);
					auto* SkinFactory = NewObject<UMaterialInstanceConstantFactoryNew>();
					SkinFactory->InitialParent = SkinBase;
					auto* SkinInstance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(MakeHumanSkinName(Files.Name), Folder, UMaterialInstanceConstant::StaticClass(), SkinFactory));
					if (SkinInstance && SkinColor)
					{
						SkinInstance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamBaseColor), SkinColor);
						SkinInstance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamSourceAverage), MhAverage(SkinColor));
						UTexture2D* SkinNormal = Texture(NormalFile, false);
						UTexture* NormalToUse = SkinNormal ? static_cast<UTexture*>(SkinNormal) : LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineMaterials/FlatNormal.FlatNormal"));
						SkinInstance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamNormal), NormalToUse);
						// The areolae and genitals, darker and warmer by the pawn's pigment (custom primitive data 3).
						// The markings atlas (tools/makehuman/markings.py), shared by every skin.
						{
							const FString AtlasFile = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MakeHuman/Markings/markings.png"));
							static TWeakObjectPtr<UTexture2D> AtlasTexture;
							if (!AtlasTexture.IsValid())
							{
								AtlasTexture = MhAlreadyMade<UTexture2D>(MakeHumanAssetPath(MakeHumanFolder, TEXT("T_MH_Markings")));
							}
							if (!AtlasTexture.IsValid() && FPaths::FileExists(AtlasFile))
							{
								AtlasTexture = MhImportTexture(AtlasFile, MakeHumanFolder, TEXT("T_MH_Markings"), true);
								if (AtlasTexture.IsValid())
								{
									AtlasTexture->SRGB = false;
									AtlasTexture->CompressionSettings = TC_Default;
									AtlasTexture->PostEditChange();
									MhSave(AtlasTexture.Get());
								}
							}
							if (AtlasTexture.IsValid())
							{
								SkinInstance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MarkAtlas")), AtlasTexture.Get());
							}
						}
						FString WrinkleFile;
						UTexture2D* WrinkleTexture = nullptr;
						if ((*Entry)->TryGetStringField(TEXT("wrinkles"), WrinkleFile) && (WrinkleTexture = Texture(WrinkleFile, true)) != nullptr)
						{
							SkinInstance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("WrinkleMap")), WrinkleTexture);
						}
						FString PigmentFile;
						if ((*Entry)->TryGetStringField(TEXT("pigment"), PigmentFile))
						{
							if (UTexture2D* Mask = Texture(PigmentFile, true))  // a colour texture, as the parameter's default
							{
								SkinInstance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("PigmentMask")), Mask);
							}
						}
						SkinInstance->PostEditChange();
						Failures += MhSave(SkinInstance) ? 0 : 1;
						Material.MaterialInterface = SkinInstance;
						// The 4K skin (tools/makehuman/skin_4k.py: skin_4k.png, skin_normal_4k.png, skin_rough_4k.png beside the
						// FBX): a second instance, MI_MH_<name>_Skin4K, the creator's switch. The 2K one stays the mesh's own.
						// The scanned skin (tools/makehuman/scan_skin.py: skin_scan*.png, the MetaHuman Creator's scans baked
						// onto this layout; docs/design/scanned-skin.md) takes the 4K skin's place when it is there.
						const FString Dir = FPaths::GetPath(Files.Fbx);
						const bool bScan = FPaths::FileExists(Dir / TEXT("skin_scan.png"));
						// One 4K instance from a set of maps; Suffix "" for MI_MH_<name>_Skin4K, "MH" for the skin baked onto the
						// MetaHuman head (scan_skin.py's mh pass, skin_scan_mh*.png: the creator's "MetaHuman mesh" tick).
						const auto Make4K = [&](const FString& Suffix, const FString& Color4KFile, const FString& Normal4KFile, const FString& Rough4KFile)
						{
							if (!FPaths::FileExists(Color4KFile))
							{
								return;
							}
							auto* Factory4K = NewObject<UMaterialInstanceConstantFactoryNew>();
							Factory4K->InitialParent = SkinBase;
							auto* Skin4K = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(MakeHumanSkinName(Files.Name) + TEXT("4K") + Suffix, Folder, UMaterialInstanceConstant::StaticClass(), Factory4K));
							UTexture2D* Color4K = MhImportTexture(Color4KFile, Folder, TEXT("T_") + Files.Name + TEXT("_Skin4K") + Suffix, true);
							UTexture2D* Normal4K = FPaths::FileExists(Normal4KFile) ? MhImportTexture(Normal4KFile, Folder, TEXT("T_") + Files.Name + TEXT("_SkinNormal4K") + Suffix, false) : nullptr;
							UTexture2D* Rough4K = FPaths::FileExists(Rough4KFile) ? MhImportTexture(Rough4KFile, Folder, TEXT("T_") + Files.Name + TEXT("_SkinRough4K") + Suffix, true) : nullptr;
							UE_LOG(LogMakeHumanArt, Display, TEXT("  4K%s skin from %s"), *Suffix, *FPaths::GetCleanFilename(Color4KFile));
							if (Skin4K && Color4K)
							{
								for (UTexture2D* T : {Color4K, Normal4K, Rough4K})
								{
									if (T)
									{
										Failures += MhSave(T) ? 0 : 1;
									}
								}
								Skin4K->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamBaseColor), Color4K);
								Skin4K->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamSourceAverage), MhAverage(Color4K));
								Skin4K->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamNormal), Normal4K ? static_cast<UTexture*>(Normal4K) : NormalToUse);
								if (Rough4K)
								{
									Skin4K->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("RoughnessMap")), Rough4K);
									Skin4K->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("RoughnessMapAmount")), 0.35f);
								}
								if (WrinkleTexture)
								{
									Skin4K->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("WrinkleMap")), WrinkleTexture);
								}
								UTexture* AtlasValue = nullptr;
								if (SkinInstance->GetTextureParameterValue(FMaterialParameterInfo(TEXT("MarkAtlas")), AtlasValue) && AtlasValue)
								{
									Skin4K->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MarkAtlas")), AtlasValue);
								}
								FMaterialParameterInfo PigmentInfo(TEXT("PigmentMask"));
								UTexture* PigmentTexture = nullptr;
								if (SkinInstance->GetTextureParameterValue(PigmentInfo, PigmentTexture) && PigmentTexture)
								{
									Skin4K->SetTextureParameterValueEditorOnly(PigmentInfo, PigmentTexture);
								}
								Skin4K->PostEditChange();
								Failures += MhSave(Skin4K) ? 0 : 1;
								UE_LOG(LogMakeHumanArt, Display, TEXT("  4K skin %s"), *Skin4K->GetName());
							}
						};
						Make4K(TEXT(""), Dir / (bScan ? TEXT("skin_scan.png") : TEXT("skin_4k.png")),
							Dir / (bScan ? TEXT("skin_scan_normal.png") : TEXT("skin_normal_4k.png")),
							Dir / (bScan ? TEXT("skin_scan_rough.png") : TEXT("skin_rough_4k.png")));
						Make4K(TEXT("MH"), Dir / TEXT("skin_scan_mh.png"), Dir / TEXT("skin_scan_mh_normal.png"), Dir / TEXT("skin_scan_mh_rough.png"));
						UE_LOG(LogMakeHumanArt, Display, TEXT("  slot %d %s: skin %s"), Slot, *Key, *SkinInstance->GetName());
						continue;
					}
				}
				const bool bMasked = !Opacity.IsEmpty() || bAlpha;
				bool bPubic = false;
				(*Entry)->TryGetBoolField(TEXT("pubic"), bPubic);
				const bool bEye = Key.Contains(TEXT("high_poly")) || Key.Contains(TEXT("low_poly"));
				bool bMetal = false;
				(*Entry)->TryGetBoolField(TEXT("metal"), bMetal);
				UMaterial* Base = Key.Contains(TEXT("eyelash_pieces")) ? MhEyePiecesMaterial(Tools) : bPubic ? MhPubicMaterial(Tools) : bMetal ? MhMetalMaterial(Tools) : bEye ? MhEyeMaterial(Tools) : MhBaseMaterial(Tools, !bMasked ? (bSkin ? TEXT("M_MH_Skin") : TEXT("M_MH_Lit")) : (Opacity.IsEmpty() ? TEXT("M_MH_MaskedA") : TEXT("M_MH_Masked")),
					bMasked, bSkin, Opacity.IsEmpty() && bAlpha);
				auto* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
				Factory->InitialParent = Base;
				auto* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(FString::Printf(TEXT("MI_%s_%d"), *Files.Name, Slot), Folder, UMaterialInstanceConstant::StaticClass(), Factory));
				if (!Instance)
				{
					++Failures;
					continue;
				}
				Instance->SetParentEditorOnly(Base);  // an instance already on disk keeps its old parent otherwise
				const TArray<TSharedPtr<FJsonValue>>* TintValues = nullptr;
				if ((*Entry)->TryGetArrayField(TEXT("tint"), TintValues) && TintValues->Num() >= 3)
				{
					Instance->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Tint")),
						FLinearColor((*TintValues)[0]->AsNumber(), (*TintValues)[1]->AsNumber(), (*TintValues)[2]->AsNumber()));
				}
				if (UTexture2D* T = Texture(ColorFile, true))
				{
					Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColor")), T);
				}
				if (UTexture2D* T = Texture(NormalFile, false))
				{
					Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Normal")), T);
				}
				if (UTexture2D* T = Texture(Opacity, false))
				{
					T->SRGB = false;
					T->CompressionSettings = TC_Masks;
					T->PostEditChange();
					MhSave(T);
					Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Opacity")), T);
				}
				Instance->PostEditChange();
				Failures += MhSave(Instance) ? 0 : 1;
				Material.MaterialInterface = Instance;
				UE_LOG(LogMakeHumanArt, Display, TEXT("  slot %d %s: %s"), Slot, *Key, *Instance->GetName());
			}
		}

		// Skin on our skin material (the pawn's skin colour drives it, as on the MetaHumans).
		UTexture2D* Color = Files.SkinTexture.IsEmpty() ? nullptr : MhImportTexture(Files.SkinTexture, Folder, TEXT("T_") + Files.Name + TEXT("_Skin"), true);
		UTexture* FlatNormal = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineMaterials/FlatNormal.FlatNormal"));
		if (Color)
		{
			Failures += MhSave(Color) ? 0 : 1;
		}
		UMaterialInstanceConstant* Skin = nullptr;
		if (MaterialMap)
		{
		}
		else if (SkinBase && Color)
		{
			auto* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
			Factory->InitialParent = SkinBase;
			Skin = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(MakeHumanSkinName(Files.Name), Folder, UMaterialInstanceConstant::StaticClass(), Factory));
			if (Skin)
			{
				Skin->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamBaseColor), Color);
				Skin->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamSourceAverage), MhAverage(Color));
				if (FlatNormal)
				{
					Skin->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(PawnLooksParamNormal), FlatNormal);
				}
				Skin->PostEditChange();
				Failures += MhSave(Skin) ? 0 : 1;
			}
		}
		else
		{
			UE_LOG(LogMakeHumanArt, Warning, TEXT("%s: no skin material (run PawnLooks first; skin texture %s)"), *Files.Name, *Files.SkinTexture);
		}
		for (int32 Slot = 0; Slot < Mesh->GetMaterials().Num(); ++Slot)
		{
			FSkeletalMaterial& Material = Mesh->GetMaterials()[Slot];
			const FString SlotName = Material.MaterialSlotName.ToString();
			UE_LOG(LogMakeHumanArt, Display, TEXT("  slot %d %s"), Slot, *SlotName);
			if (Skin && !MaterialMap && !SlotName.Contains(TEXT("hair"), ESearchCase::IgnoreCase))
			{
				Material.MaterialInterface = Skin;
			}
		}
		Mesh->PostEditChange();
		Failures += MhSave(Mesh) ? 0 : 1;
		if (Mesh->GetSkeleton())
		{
			Failures += MhSave(Mesh->GetSkeleton()) ? 0 : 1;
		}
		if (Mesh->GetPhysicsAsset())
		{
			Failures += MhSave(Mesh->GetPhysicsAsset()) ? 0 : 1;
		}

		// The IK rig and the retargeter, copies of the UE4 mannequin's.
		UIKRigDefinition* TemplateRig = LoadObject<UIKRigDefinition>(nullptr, MhTemplateRig);
		UIKRetargeter* TemplateRetargeter = LoadObject<UIKRetargeter>(nullptr, MhTemplateRetargeter);
		// Which bones make each retarget chain: the UE4 mannequin's names (MPFB's game engine skeleton), a Mixamo
		// skeleton's (built in), or a config's own ("chains": {"LeftArm": ["start", "end"], ...}, "retargetRoot").
		FString RetargetRoot = TEXT("pelvis");
		const TSharedPtr<FJsonObject>* Chains = nullptr;
		TSharedPtr<FJsonObject> MixamoChains;
		{
			// A Mixamo skeleton (MPFB's mixamo rig, or Mixamo's own): its bone names, with ":" or "_" after "mixamorig".
			const FReferenceSkeleton& Ref = Mesh->GetRefSkeleton();
			// (Unreal's FBX import drops the "mixamorig:" namespace.)
			FString Prefix;
			bool bMixamo = false;
			for (const TCHAR* Try : {TEXT("mixamorig:"), TEXT("mixamorig_"), TEXT("mixamorig"), TEXT("")})
			{
				if (Ref.FindBoneIndex(FName(*(FString(Try) + TEXT("Hips")))) != INDEX_NONE && Ref.FindBoneIndex(FName(*(FString(Try) + TEXT("LeftUpLeg")))) != INDEX_NONE)
				{
					Prefix = Try;
					bMixamo = true;
					break;
				}
			}
			if (bMixamo && !(Config && Config->HasField(TEXT("chains"))))
			{
				const auto B = [&](const TCHAR* Name) { return MakeShared<FJsonValueString>(Prefix + Name); };
				const auto Pair = [&](const TCHAR* A, const TCHAR* Bn) { return TArray<TSharedPtr<FJsonValue>>{B(A), B(Bn)}; };
				MixamoChains = MakeShared<FJsonObject>();
				const FString Top = Ref.GetBoneName(0).ToString();
				MixamoChains->SetArrayField(TEXT("root"), TArray<TSharedPtr<FJsonValue>>{MakeShared<FJsonValueString>(Top), MakeShared<FJsonValueString>(Top)});
				MixamoChains->SetArrayField(TEXT("Spine"), Pair(TEXT("Spine"), TEXT("Spine2")));
				MixamoChains->SetArrayField(TEXT("Neck"), Pair(TEXT("Neck"), TEXT("Neck")));
				MixamoChains->SetArrayField(TEXT("head"), Pair(TEXT("Head"), TEXT("Head")));
				for (const TCHAR* Side : {TEXT("Left"), TEXT("Right")})
				{
					const FString S(Side);
					MixamoChains->SetArrayField(S + TEXT("Clavicle"), Pair(*(S + TEXT("Shoulder")), *(S + TEXT("Shoulder"))));
					MixamoChains->SetArrayField(S + TEXT("Arm"), Pair(*(S + TEXT("Arm")), *(S + TEXT("Hand"))));
					MixamoChains->SetArrayField(S + TEXT("Leg"), Pair(*(S + TEXT("UpLeg")), *(S + TEXT("Foot"))));
					MixamoChains->SetArrayField(S + TEXT("Toe"), Pair(*(S + TEXT("ToeBase")), *(S + TEXT("ToeBase"))));
					for (const TCHAR* Finger : {TEXT("Thumb"), TEXT("Index"), TEXT("Middle"), TEXT("Ring"), TEXT("Pinky")})
					{
						MixamoChains->SetArrayField(S + Finger, Pair(*(S + TEXT("Hand") + Finger + TEXT("1")), *(S + TEXT("Hand") + Finger + TEXT("3"))));
					}
				}
				Chains = &MixamoChains;
				RetargetRoot = Prefix + TEXT("Hips");
				UE_LOG(LogMakeHumanArt, Display, TEXT("  Mixamo skeleton (%s): built-in chains"), *Prefix);
			}
		}
		if (!Chains && Config && Config->TryGetObjectField(TEXT("chains"), Chains))
		{
			Config->TryGetStringField(TEXT("retargetRoot"), RetargetRoot);
		}
		UIKRigDefinition* Rig = nullptr;
		if (Chains)
		{
			// Another skeleton: a fresh IK rig with the template's chain names (so the retargeter maps them), FK only.
			Rig = Cast<UIKRigDefinition>(Tools.CreateAsset(MakeHumanRigName(Files.Name), Folder, UIKRigDefinition::StaticClass(), NewObject<UIKRigDefinitionFactory>()));
		}
		else if (TemplateRig)
		{
			Rig = Cast<UIKRigDefinition>(Tools.DuplicateAsset(MakeHumanRigName(Files.Name), Folder, TemplateRig));
		}
		UIKRetargeter* Retargeter = TemplateRetargeter ? Cast<UIKRetargeter>(Tools.DuplicateAsset(MakeHumanRetargeterName(Files.Name), Folder, TemplateRetargeter)) : nullptr;
		if (!Rig || !Retargeter)
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("Could not make the IK rig or copy the UE4 mannequin's retargeter"));
			return Failures + 1;
		}
		UIKRigController* RigController = UIKRigController::GetController(Rig);
		RigController->SetSkeletalMesh(Mesh);
		if (Chains && TemplateRig)
		{
			for (const FBoneChain& Chain : TemplateRig->GetRetargetChains())
			{
				const TArray<TSharedPtr<FJsonValue>>* Bones = nullptr;
				if ((*Chains)->TryGetArrayField(Chain.ChainName.ToString(), Bones) && Bones->Num() == 2)
				{
					RigController->AddRetargetChain(Chain.ChainName, FName(*(*Bones)[0]->AsString()), FName(*(*Bones)[1]->AsString()), NAME_None);
				}
			}
		}
		RigController->SetRetargetRoot(FName(*RetargetRoot));
		UE_LOG(LogMakeHumanArt, Display, TEXT("  IK rig %s: %d retarget chains"), *Rig->GetName(), Rig->GetRetargetChains().Num());
		for (const FBoneChain& Chain : Rig->GetRetargetChains())
		{
			const bool bStart = Mesh->GetRefSkeleton().FindBoneIndex(Chain.StartBone.BoneName) != INDEX_NONE;
			const bool bEnd = Mesh->GetRefSkeleton().FindBoneIndex(Chain.EndBone.BoneName) != INDEX_NONE;
			UE_LOG(LogMakeHumanArt, Display, TEXT("    chain %s: %s (%s) to %s (%s)"), *Chain.ChainName.ToString(), *Chain.StartBone.BoneName.ToString(),
				bStart ? TEXT("ok") : TEXT("MISSING"), *Chain.EndBone.BoneName.ToString(), bEnd ? TEXT("ok") : TEXT("MISSING"));
		}
		Failures += MhSave(Rig) ? 0 : 1;
		UIKRetargeterController* RetargetController = UIKRetargeterController::GetController(Retargeter);
		RetargetController->SetIKRig(ERetargetSourceOrTarget::Target, Rig);
		RetargetController->SetPreviewMesh(ERetargetSourceOrTarget::Target, Mesh);
		// The template's ops still name the UE4 mannequin's IK rig; and two of them are tuned for the UE4 mannequin
		// (feet planted where the source's feet are, goals offset sideways), which spread a smaller body's legs.
		RetargetController->AssignIKRigToAllOps(ERetargetSourceOrTarget::Target, Rig);
		for (int32 Op = 0; Op < RetargetController->GetNumRetargetOps(); ++Op)
		{
			const FInstancedStruct* Struct = RetargetController->GetRetargetOpStructAtIndex(Op);
			const FString Type = Struct && Struct->GetScriptStruct() ? Struct->GetScriptStruct()->GetName() : FString();
			if (Type == TEXT("IKRetargetBlendToSourceOp") || Type == TEXT("IKRetargetOffsetGoalsOp"))
			{
				RetargetController->SetRetargetOpEnabled(Op, false);
				UE_LOG(LogMakeHumanArt, Display, TEXT("  op %d %s off"), Op, *Type);
			}
		}
		// The pelvis op names the target's pelvis bone: the retarget root of this skeleton.
		for (int32 Op = 0; Op < RetargetController->GetNumRetargetOps(); ++Op)
		{
			FInstancedStruct* Struct = RetargetController->GetRetargetOpStructAtIndex(Op);
			FStructProperty* SettingsProperty = Struct && Struct->GetScriptStruct() ? FindFProperty<FStructProperty>(Struct->GetScriptStruct(), TEXT("Settings")) : nullptr;
			FStructProperty* PelvisProperty = SettingsProperty ? FindFProperty<FStructProperty>(SettingsProperty->Struct, TEXT("TargetPelvisBone")) : nullptr;
			if (PelvisProperty && PelvisProperty->Struct == FBoneReference::StaticStruct())
			{
				void* Settings = SettingsProperty->ContainerPtrToValuePtr<void>(Struct->GetMutableMemory());
				FBoneReference* Pelvis = PelvisProperty->ContainerPtrToValuePtr<FBoneReference>(Settings);
				Pelvis->BoneName = FName(*RetargetRoot);
				UE_LOG(LogMakeHumanArt, Display, TEXT("  op %d: target pelvis %s"), Op, *Pelvis->BoneName.ToString());
			}
		}
		RetargetController->AutoMapChains(EAutoMapChainType::Exact, true);
		// The template's target pose is the UE4 mannequin's: a fresh pose for this skeleton, its bones turned to line
		// up with the source's chains (the arms and legs of an A pose differ between skeletons).
		// Every target pose the template has (a retarget profile may ask for one by name) is reset and aligned.
		TArray<FName> Poses;
		RetargetController->GetRetargetPoses(ERetargetSourceOrTarget::Target).GetKeys(Poses);
		const FName Current = RetargetController->GetCurrentRetargetPoseName(ERetargetSourceOrTarget::Target);
		const UIKRigDefinition* SourceRig = LoadObject<UIKRigDefinition>(nullptr, MhSourceRig);
		const USkeletalMesh* SourceMesh = SourceRig ? SourceRig->GetPreviewMesh() : nullptr;
		if (SourceRig && SourceMesh)
		{
			for (const FName& Pose : Poses)
			{
				RetargetController->SetCurrentRetargetPose(Pose, ERetargetSourceOrTarget::Target);
				RetargetController->ResetRetargetPose(Pose, {}, ERetargetSourceOrTarget::Target);
				MhAlignRetargetPose(RetargetController, SourceRig, SourceMesh, Rig, Mesh);
				UE_LOG(LogMakeHumanArt, Display, TEXT("  target pose %s aligned: thigh_l offset %s"), *Pose.ToString(),
					*RetargetController->GetRotationOffsetForRetargetPoseBone(TEXT("thigh_l"), ERetargetSourceOrTarget::Target).Rotator().ToString());
			}
			RetargetController->SetCurrentRetargetPose(Current, ERetargetSourceOrTarget::Target);
		}
		else
		{
			UE_LOG(LogMakeHumanArt, Warning, TEXT("  no source IK rig or its preview mesh; the retarget pose is not aligned"));
		}
		UE_LOG(LogMakeHumanArt, Display, TEXT("  retargeter %s: target pose %s, source pose %s"), *Retargeter->GetName(),
			*RetargetController->GetCurrentRetargetPoseName(ERetargetSourceOrTarget::Target).ToString(),
			*RetargetController->GetCurrentRetargetPoseName(ERetargetSourceOrTarget::Source).ToString());
		for (const FInstancedStruct& Op : Retargeter->GetRetargetOps())
		{
			FString Text;
			Op.GetScriptStruct()->ExportText(Text, Op.GetMemory(), nullptr, nullptr, PPF_None, nullptr);
			UE_LOG(LogMakeHumanArt, Display, TEXT("  op %s: %s"), *Op.GetScriptStruct()->GetName(), *Text.Left(260));
		}
		Failures += MhSave(Retargeter) ? 0 : 1;
		return Failures;
	}

	// Skin under clothes (docs/design/clothes-draw.md): the garment cover texture (tools/makehuman bake_garment_cover: a
	// bit per garment where it covers the body, on the body's UVs) against the worn garments' bits (custom primitive data
	// 30 and 31): the skin is cut away where a worn garment covers it. Added once; true if the material changed.
	// The cut (HLSL): a worn garment's bit set in the cover texel hides the skin there. A texture smaller than 64 texels is
	// no cover (the parameter's default, the engine's Black, has alpha 1, which read as bits 24-31 everywhere).
	// A harpy's shin (HarpyArt.h, docs/design/harpies.md): the natural foot goes, and clothes that end at the scales hide no
	// skin around their hem.
	const TCHAR* const MhGarmentCoverCode = TEXT(
		"if (Line > 1.0 && Rest.z < Line + 8.5) return Rest.z < Line - 3.0 ? 0.0 : 1.0;\n"
		"uint worn = (uint)round(Low) | ((uint)round(High) << 16);\n"
		"if (worn == 0) return 1.0;\n"
		"uint2 size; Tex.GetDimensions(size.x, size.y);\n"
		"if (size.x < 64 || size.y < 64) return 1.0;\n"
		"int2 px = clamp(int2(frac(UV) * float2(size)), int2(0, 0), int2(size) - 1);\n"
		"uint4 b = (uint4)round(Tex.Load(int3(px, 0)) * 255.0);\n"
		"uint bits = b.r | (b.g << 8) | (b.b << 16) | (b.a << 24);\n"
		"return (bits & worn) != 0 ? 0.0 : 1.0;\n");

	void MhAddHarpyPins(UMaterial* Material, UMaterialExpressionCustom* Cut)
	{
		if (Cut->Inputs.Num() > 4)
		{
			return;
		}
		Cut->Inputs.SetNum(6);
		Cut->Inputs[4].InputName = TEXT("Rest");
		Cut->Inputs[5].InputName = TEXT("Line");
		Cut->Inputs[4].Input.Connect(0, HarpyMaterials::RestPosition(Material, -1400, 4600));
		Cut->Inputs[5].Input.Connect(0, HarpyMaterials::Number(Material, TEXT("HarpyLine"), HarpyBodyLineIndex, -1400, 4700));
	}

	bool MhAddGarmentCover(UMaterial* Material)
	{
		if (!Material)
		{
			return false;
		}
		bool bThere = false;
		UMaterialExpressionCustom* Old = nullptr;
		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			const auto* Parameter = Cast<UMaterialExpressionTextureObjectParameter>(Expression);
			bThere |= Parameter && Parameter->ParameterName == TEXT("GarmentCover");
			auto* Node = Cast<UMaterialExpressionCustom>(Expression);
			Old = Node && Node->Description == TEXT("GarmentCover") && Node->Code != MhGarmentCoverCode ? Node : Old;
		}
		if (bThere)
		{
			// Already there: bring an older cut's code up to date (the small-texture guard), and add what came after it.
			if (Old)
			{
				Old->Code = MhGarmentCoverCode;
				MhAddHarpyPins(Material, Old);
				HarpyMaterials::AddSkin(Material);
			}
			const bool bRace = RaceMaterials::AddSkin(Material);
			const bool bFur = KinMaterials::AddFur(Material);
			const bool bStretch = StretchMaterials::Add(Material);
			if (!Old && !bFur && !bRace && !bStretch)
			{
				return false;
			}
			SkinBloodMaterial::PutOnTop(Material);
			UMaterialEditingLibrary::RecompileMaterial(Material);
			MhSave(Material);
			return true;
		}
		auto* Cover = Cast<UMaterialExpressionTextureObjectParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1400, 4200));
		Cover->ParameterName = TEXT("GarmentCover");
		Cover->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
		Cover->SamplerType = SAMPLERTYPE_LinearColor;
		auto* CoverUV = Cast<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 4300));
		auto* Low = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1400, 4400));
		Low->ParameterName = TEXT("GarmentBitsLow");
		Low->DefaultValue = 0.0f;
		Low->bUseCustomPrimitiveData = true;
		Low->PrimitiveDataIndex = MakeHumanCoverLowIndex;
		auto* High = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1400, 4500));
		High->ParameterName = TEXT("GarmentBitsHigh");
		High->DefaultValue = 0.0f;
		High->bUseCustomPrimitiveData = true;
		High->PrimitiveDataIndex = MakeHumanCoverHighIndex;
		auto* Cut = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -900, 4300));
		Cut->OutputType = CMOT_Float1;
		Cut->Description = TEXT("GarmentCover");
		Cut->Code = MhGarmentCoverCode;
		Cut->Inputs.SetNum(4);
		Cut->Inputs[0].InputName = TEXT("Tex");
		Cut->Inputs[1].InputName = TEXT("UV");
		Cut->Inputs[2].InputName = TEXT("Low");
		Cut->Inputs[3].InputName = TEXT("High");
		Cut->Inputs[0].Input.Connect(0, Cover);
		Cut->Inputs[1].Input.Connect(0, CoverUV);
		Cut->Inputs[2].Input.Connect(0, Low);
		Cut->Inputs[3].Input.Connect(0, High);
		MhAddHarpyPins(Material, Cut);
		HarpyMaterials::AddSkin(Material);
		RaceMaterials::AddSkin(Material);
		KinMaterials::AddFur(Material);
		StretchMaterials::Add(Material);
		SkinBloodMaterial::PutOnTop(Material);
		UMaterialExpression* Result = Cut;
		if (UMaterialExpression* Existing = UMaterialEditingLibrary::GetMaterialPropertyInputNode(Material, MP_OpacityMask))
		{
			auto* Both = Cast<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionMultiply::StaticClass(), -600, 4300));
			Both->A.Connect(0, Existing);
			Both->B.Connect(0, Cut);
			Result = Both;
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Result, TEXT(""), MP_OpacityMask);
		if (Material->BlendMode == BLEND_Opaque)
		{
			Material->BlendMode = BLEND_Masked;
			Material->OpacityMaskClipValue = 0.5f;
		}
		UMaterialEditingLibrary::RecompileMaterial(Material);
		MhSave(Material);
		return true;
	}

	// Garments (docs/design/clothes-draw.md "MakeHuman bodies"): the garment's own colour map, tinted towards the stuff it is
	// made of (custom primitive data, so one instance per garment serves every pawn) with its shading kept, faded
	// with wear, and wet like the skin.
	UMaterial* MhGarmentMaterial(IAssetTools& Tools)
	{
		const FString Name = TEXT("M_MH_Garment");
		const FString Path = MakeHumanAssetPath(MakeHumanGarmentFolder, Name);
		if (UMaterial* Existing = MhAlreadyMade<UMaterial>(Path))
		{
			return Existing;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, MakeHumanGarmentFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		Material->BlendMode = BLEND_Masked;
		Material->OpacityMaskClipValue = 0.5f;
		Material->TwoSided = true;
		auto* Coord = Cast<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1200, 0));
		auto* Color = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -900, -200));
		Color->ParameterName = TEXT("BaseColor");
		Color->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		Color->Coordinates.Connect(0, Coord);
		auto* Normal = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -900, 500));
		Normal->ParameterName = TEXT("Normal");
		Normal->SamplerType = SAMPLERTYPE_Normal;
		Normal->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineMaterials/FlatNormal.FlatNormal"));
		Normal->Coordinates.Connect(0, Coord);
		UMaterialEditingLibrary::ConnectMaterialProperty(Normal, TEXT("RGB"), MP_Normal);
		auto* Average = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -900, 100));
		Average->ParameterName = TEXT("SourceLuminance");
		Average->DefaultValue = 0.25f;
		auto* Tint = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -900, 200));
		Tint->ParameterName = TEXT("Tint");
		Tint->DefaultValue = FLinearColor(0.5f, 0.5f, 0.5f);
		Tint->bUseCustomPrimitiveData = true;
		Tint->PrimitiveDataIndex = MakeHumanGarmentTintIndex;
		auto* Wear = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -900, 300));
		Wear->ParameterName = TEXT("Wear");
		Wear->DefaultValue = 0.0f;
		Wear->bUseCustomPrimitiveData = true;
		Wear->PrimitiveDataIndex = MakeHumanGarmentWearIndex;
		auto* Amount = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -900, 400));
		Amount->ParameterName = TEXT("TintAmount");
		Amount->DefaultValue = 0.0f;
		Amount->bUseCustomPrimitiveData = true;
		Amount->PrimitiveDataIndex = MakeHumanGarmentTintAmountIndex;
		auto* Look = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -400, 100));
		Look->Description = TEXT("GarmentLook");
		Look->OutputType = CMOT_Float4;
		Look->Code = TEXT(
			"float lum = dot(Tex.rgb, float3(0.2126, 0.7152, 0.0722));\n"
			// The stuff's colour, shaded by the texture's own light and dark (folds, seams, weave) about its average.
			"float shade = clamp(lum / max(Average, 0.002), 0.0, 1.4);\n"  // bright prints and stripes stay cloth, not pale patches
			"float3 col = lerp(Tex.rgb, Tint * shade, saturate(Amount));\n"
			// Old clothes are faded; their holes, thin knees and frayed hems are drawn on them (ClothArt, ColonySim/ClothDamage.hlsl),
			// never cut through: the skin under clothes is not there.
			"col *= lerp(1.0, 0.7, saturate(Wear));\n"
			// Tucked in (custom primitive data 7, MakeHumanGarmentTuckIndex): nothing below the trousers' top edge.
			"float tucked = RestZ < Tuck ? 0.0 : 1.0;\n"
			"return float4(col, lerp(1.0, Tex.a, UseAlpha) * tucked);\n");
		Look->Inputs.Reset();
		const auto In = [Look](const TCHAR* InputName, UMaterialExpression* From, int32 Output)
		{
			FCustomInput& Input = Look->Inputs.AddDefaulted_GetRef();
			Input.InputName = InputName;
			Input.Input.Connect(Output, From);
		};
		In(TEXT("Tex"), Color, 5);  // output 5 is RGBA (0 is RGB only: Tex.a would not compile)
		In(TEXT("Average"), Average, 0);
		In(TEXT("Tint"), Tint, 0);
		In(TEXT("Wear"), Wear, 0);
		In(TEXT("Amount"), Amount, 0);
		// The tuck (sneed 2026-12-06): a top's pixels below the rest height in custom primitive data 7 are cut away. The rest
		// height is the pre-skinned position's Z, from the vertex shader, so it holds in any pose and on any body shape.
		auto* Tuck = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -900, 500));
		Tuck->ParameterName = TEXT("TuckBelow");
		Tuck->DefaultValue = MakeHumanGarmentNoTuck;
		Tuck->bUseCustomPrimitiveData = true;
		Tuck->PrimitiveDataIndex = MakeHumanGarmentTuckIndex;
		auto* TuckRest = Cast<UMaterialExpressionPreSkinnedPosition>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionPreSkinnedPosition::StaticClass(), -1200, 550));
		auto* TuckRestZ = Cast<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionComponentMask::StaticClass(), -1050, 550));
		TuckRestZ->R = TuckRestZ->G = TuckRestZ->A = 0;
		TuckRestZ->B = 1;
		TuckRestZ->Input.Connect(0, TuckRest);
		auto* TuckToPixel = Cast<UMaterialExpressionVertexInterpolator>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVertexInterpolator::StaticClass(), -900, 550));
		TuckToPixel->Input.Connect(0, TuckRestZ);
		In(TEXT("RestZ"), TuckToPixel, 0);
		In(TEXT("Tuck"), Tuck, 0);
		// The colour map's alpha cuts the cloth only where materials.json says so ("alpha": lace, hair-like cutouts). Taken
		// everywhere, its mips opened slits of see-through along every UV seam of an opaque garment.
		auto* UseAlpha = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -900, 450));
		UseAlpha->ParameterName = TEXT("UseAlpha");
		UseAlpha->DefaultValue = 0.0f;
		In(TEXT("UseAlpha"), UseAlpha, 0);
		auto* Rgb = Cast<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionComponentMask::StaticClass(), -100, 0));
		Rgb->R = Rgb->G = Rgb->B = 1;
		Rgb->A = 0;
		Rgb->Input.Connect(0, Look);
		auto* Alpha = Cast<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionComponentMask::StaticClass(), -100, 200));
		Alpha->R = Alpha->G = Alpha->B = 0;
		Alpha->A = 1;
		Alpha->Input.Connect(0, Look);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rgb, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Alpha, TEXT(""), MP_OpacityMask);
		auto* Rough = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -400, 600));
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.85f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		// Layers (FSimWornPiece::Puff, custom primitive data 5): a top pushed out over trousers, a jacket over a shirt, all
		// made to sit on the skin, so the one under never pokes through.
		auto* Puff = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -400, 800));
		Puff->ParameterName = TEXT("Puff");
		Puff->DefaultValue = 0.0f;
		Puff->bUseCustomPrimitiveData = true;
		Puff->PrimitiveDataIndex = MakeHumanGarmentPuffIndex;
		// The waistband puff (custom primitive data 6, FSimWornPiece::PuffWaist) only round the waist and hips, where a top
		// goes over trousers: full below MakeHumanPuffWaistFullCm of the body's rest height (pre-skinned, so any pose), none
		// above MakeHumanPuffWaistNoneCm. Pushed out over the shoulders and chest too, a top stood off the skin there
		// (sneed 2026-12-03: "clothes don't sit on shoulders / chest ... it floats").
		auto* PuffWaist = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -400, 1000));
		PuffWaist->ParameterName = TEXT("PuffWaist");
		PuffWaist->DefaultValue = 0.0f;
		PuffWaist->bUseCustomPrimitiveData = true;
		PuffWaist->PrimitiveDataIndex = MakeHumanGarmentPuffWaistIndex;
		auto* Rest = Cast<UMaterialExpressionPreSkinnedPosition>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionPreSkinnedPosition::StaticClass(), -400, 1100));
		// The waist push goes straight out from the body's upright centre line in the rest pose, not along the vertex normal:
		// a garment is sewn from panels whose seam vertices are split with different normals, and pushed along those the
		// seams (under the bust, down the sides) opened into lines of bare skin (PC title check, 2026-12-03).
		auto* WaistLocal = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -250, 1050));
		WaistLocal->OutputType = CMOT_Float3;
		WaistLocal->Description = TEXT("GarmentWaistPush");
		WaistLocal->Code = FString::Printf(TEXT("float w = 1.0 - saturate((Rest.z - %.1f) / %.1f); float2 r = Rest.xy; float l = length(r); return l > 0.01 ? float3(r / l, 0.0) * (PuffWaist * w) : float3(0.0, 0.0, 0.0);"),
			MakeHumanPuffWaistFullCm, MakeHumanPuffWaistNoneCm - MakeHumanPuffWaistFullCm);
		WaistLocal->Inputs.SetNum(2);
		WaistLocal->Inputs[0].InputName = TEXT("PuffWaist");
		WaistLocal->Inputs[1].InputName = TEXT("Rest");
		WaistLocal->Inputs[0].Input.Connect(0, PuffWaist);
		WaistLocal->Inputs[1].Input.Connect(0, Rest);
		auto* WaistWorld = Cast<UMaterialExpressionTransform>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTransform::StaticClass(), -150, 1050));
		WaistWorld->TransformSourceType = TRANSFORMSOURCE_Local;
		WaistWorld->TransformType = TRANSFORM_World;
		WaistWorld->Input.Connect(0, WaistLocal);
		auto* PuffNormal = Cast<UMaterialExpressionVertexNormalWS>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVertexNormalWS::StaticClass(), -400, 900));
		auto* PuffOffset = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -50, 900));
		PuffOffset->OutputType = CMOT_Float3;
		PuffOffset->Description = TEXT("GarmentPuff");
		PuffOffset->Code = TEXT("return Normal * Puff + Waist;");
		PuffOffset->Inputs.SetNum(3);
		PuffOffset->Inputs[0].InputName = TEXT("Normal");
		PuffOffset->Inputs[1].InputName = TEXT("Puff");
		PuffOffset->Inputs[2].InputName = TEXT("Waist");
		PuffOffset->Inputs[0].Input.Connect(0, PuffNormal);
		PuffOffset->Inputs[1].Input.Connect(0, Puff);
		PuffOffset->Inputs[2].Input.Connect(0, WaistWorld);
		UMaterialEditingLibrary::ConnectMaterialProperty(PuffOffset, TEXT(""), MP_WorldPositionOffset);
		MhAddWetness(Material, 0.45f, 0.35f);
		HarpyMaterials::AddWornCut(Material);  // on a harpy, nothing worn goes below the scales
		StretchMaterials::Add(Material);  // and what moves under her skin moves her clothes
		Material->PostEditChange();
		MhSave(Material);
		return Material;
	}

	// An artificial limb's material (docs/design/artificial-limbs.md, tools/makehuman/mh_limbs.py): its own colour, normal,
	// glTF metal-and-rough map (roughness in G, metal in B) and glow, untinted. Wood, polymer, steel and the archotech's
	// filaments need the metal and the glow a garment's cloth material doesn't have.
	UMaterial* MhLimbMaterial(IAssetTools& Tools)
	{
		const FString Name = TEXT("M_MH_Limb");
		const FString Path = MakeHumanAssetPath(MakeHumanGarmentFolder, Name);
		if (UMaterial* Existing = MhAlreadyMade<UMaterial>(Path))
		{
			return Existing;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, MakeHumanGarmentFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		auto* Coord = Cast<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1200, 0));
		auto* Color = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -800, -300));
		Color->ParameterName = TEXT("BaseColor");
		Color->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		Color->Coordinates.Connect(0, Coord);
		UMaterialEditingLibrary::ConnectMaterialProperty(Color, TEXT("RGB"), MP_BaseColor);
		auto* Normal = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -800, 0));
		Normal->ParameterName = TEXT("Normal");
		Normal->SamplerType = SAMPLERTYPE_Normal;
		Normal->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineMaterials/FlatNormal.FlatNormal"));
		Normal->Coordinates.Connect(0, Coord);
		UMaterialEditingLibrary::ConnectMaterialProperty(Normal, TEXT("RGB"), MP_Normal);
		auto* Orm = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -800, 300));
		Orm->ParameterName = TEXT("ORM");
		Orm->SamplerType = SAMPLERTYPE_LinearColor;
		// Without a map: rough (G) 0.6, no metal (B).
		Orm->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		Orm->Coordinates.Connect(0, Coord);
		auto* HasOrm = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -800, 550));
		HasOrm->ParameterName = TEXT("HasORM");
		HasOrm->DefaultValue = 0.0f;
		auto* Surface = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -400, 350));
		Surface->OutputType = CMOT_Float2;
		Surface->Description = TEXT("LimbRoughMetal");
		Surface->Code = TEXT("return lerp(float2(0.6, 0.0), float2(Orm.g, Orm.b), Has);");
		Surface->Inputs.SetNum(2);
		Surface->Inputs[0].InputName = TEXT("Orm");
		Surface->Inputs[1].InputName = TEXT("Has");
		Surface->Inputs[0].Input.Connect(0, Orm);
		Surface->Inputs[1].Input.Connect(0, HasOrm);
		auto* Rough = Cast<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionComponentMask::StaticClass(), -150, 300));
		Rough->R = 1;
		Rough->G = 0;
		Rough->B = 0;
		Rough->A = 0;
		Rough->Input.Connect(0, Surface);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		auto* Metal = Cast<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionComponentMask::StaticClass(), -150, 400));
		Metal->R = 0;
		Metal->G = 1;
		Metal->B = 0;
		Metal->A = 0;
		Metal->Input.Connect(0, Surface);
		UMaterialEditingLibrary::ConnectMaterialProperty(Metal, TEXT(""), MP_Metallic);
		auto* Glow = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -800, 700));
		Glow->ParameterName = TEXT("Emissive");
		Glow->Texture = LoadObject<UTexture2D>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
		Glow->Coordinates.Connect(0, Coord);
		auto* GlowStrength = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -800, 950));
		GlowStrength->ParameterName = TEXT("EmissiveStrength");
		GlowStrength->DefaultValue = 3.0f;
		auto* GlowTimes = Cast<UMaterialExpressionMultiply>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionMultiply::StaticClass(), -400, 750));
		GlowTimes->A.Connect(0, Glow);
		GlowTimes->B.Connect(0, GlowStrength);
		UMaterialEditingLibrary::ConnectMaterialProperty(GlowTimes, TEXT(""), MP_EmissiveColor);
		Material->PostEditChange();
		MhSave(Material);
		return Material;
	}

	// One material slot of an artificial limb: its maps as textures (T_MHG_<Base>_<Limb>_<Slot>_C/_N/_ORM/_E) on an
	// instance of M_MH_Limb.
	bool MhMakeLimbSlot(IAssetTools& Tools, const FString& Base, const FString& Garment, int32 Slot, const FJsonObject& Entry, FSkeletalMaterial& Material)
	{
		UMaterial* Master = MhLimbMaterial(Tools);
		if (!Master)
		{
			return false;
		}
		const FString Prefix = TEXT("T_MHG_") + Base + TEXT("_") + Garment + TEXT("_") + FString::FromInt(Slot);
		const auto Map = [&](const TCHAR* Key, const TCHAR* Suffix, bool bColor) -> UTexture2D*
		{
			FString File;
			if (!Entry.TryGetStringField(Key, File) || File.IsEmpty())
			{
				return nullptr;
			}
			UTexture2D* Texture = MhImportTexture(File, MakeHumanGarmentFolder, Prefix + Suffix, bColor);
			if (Texture)
			{
				MhSave(Texture);
			}
			return Texture;
		};
		UTexture2D* ColorMap = Map(TEXT("color"), TEXT("_C"), true);
		UTexture2D* NormalMap = Map(TEXT("normal"), TEXT("_N"), false);
		UTexture2D* OrmMap = Map(TEXT("orm"), TEXT("_ORM"), false);
		UTexture2D* GlowMap = Map(TEXT("emissive"), TEXT("_E"), true);
		auto* InstanceFactory = NewObject<UMaterialInstanceConstantFactoryNew>();
		InstanceFactory->InitialParent = Master;
		const FString InstanceName = TEXT("MI_MHG_") + Base + TEXT("_") + Garment + TEXT("_") + FString::FromInt(Slot);
		auto* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(InstanceName, MakeHumanGarmentFolder, UMaterialInstanceConstant::StaticClass(), InstanceFactory));
		if (!Instance)
		{
			return false;
		}
		if (ColorMap)
		{
			Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColor")), ColorMap);
		}
		if (NormalMap)
		{
			Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Normal")), NormalMap);
		}
		if (OrmMap)
		{
			Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("ORM")), OrmMap);
			Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("HasORM")), 1.0f);
		}
		if (GlowMap)
		{
			Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Emissive")), GlowMap);
		}
		Instance->PostEditChange();
		Material.MaterialInterface = Instance;
		UE_LOG(LogMakeHumanArt, Display, TEXT("Limb %s %s slot %d: colour %d, normal %d, metal/rough %d, glow %d"), *Base, *Garment, Slot,
			ColorMap != nullptr, NormalMap != nullptr, OrmMap != nullptr, GlowMap != nullptr);
		return MhSave(Instance);
	}

	// Every garment exported beside a character (game/Saved/MakeHuman/<Name>/Garments/<Garment>/<Garment>.fbx, from
	// mh_export.py "garments"): imported onto the character's own skeleton, morphs and all, each material slot an instance
	// of M_MH_Garment with the garment's colour and normal maps.
	int32 MhMakeGarments(IAssetTools& Tools, const FMakeHumanCharacterFiles& Files, USkeletalMesh* Body)
	{
		const FString Dir = FPaths::GetPath(Files.Fbx) / TEXT("Garments");
		TArray<FString> Names;
		IFileManager::Get().FindFiles(Names, *(Dir / TEXT("*")), false, true);
		if (Names.IsEmpty() || !Body || !Body->GetSkeleton())
		{
			return 0;
		}
		UMaterial* Master = MhGarmentMaterial(Tools);
		int32 Failures = 0;
		int32 Made = 0;
		// Which bit of the body's cover texture each garment covers (cover.json beside cover.png).
		TSharedPtr<FJsonObject> CoverBits;
		{
			FString CoverText;
			if (FFileHelper::LoadFileToString(CoverText, *(Dir / TEXT("cover.json"))))
			{
				FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(CoverText), CoverBits);
			}
		}
		for (const FString& Garment : Names)
		{
			const FString Fbx = Dir / Garment / (Garment + TEXT(".fbx"));
			if (!FPaths::FileExists(Fbx))
			{
				continue;
			}
			const FString Name = MakeHumanGarmentName(Files.Name, Garment);
			UAssetImportTask* Task = NewObject<UAssetImportTask>();
			Task->Filename = Fbx;
			Task->DestinationPath = MakeHumanGarmentFolder;
			Task->DestinationName = Name;
			Task->bAutomated = true;
			Task->bReplaceExisting = true;
			Task->bSave = false;
			UFbxFactory* Factory = NewObject<UFbxFactory>();
			Factory->ImportUI = NewObject<UFbxImportUI>(Factory);
			Factory->ImportUI->bImportMesh = true;
			Factory->ImportUI->bImportAsSkeletal = true;
			Factory->ImportUI->MeshTypeToImport = FBXIT_SkeletalMesh;
			Factory->ImportUI->bImportAnimations = false;
			Factory->ImportUI->bImportMaterials = false;
			Factory->ImportUI->bImportTextures = false;
			Factory->ImportUI->bCreatePhysicsAsset = false;
			Factory->ImportUI->Skeleton = Body->GetSkeleton();  // the body's own: the garment follows its pose
			Factory->ImportUI->SkeletalMeshImportData->bImportMorphTargets = true;
			Factory->ImportUI->SkeletalMeshImportData->bConvertScene = true;
			Factory->ImportUI->SkeletalMeshImportData->ImportUniformScale = 1.0f;
			Factory->ImportUI->SkeletalMeshImportData->bUseT0AsRefPose = false;
			Task->Factory = Factory;
			Task->Options = Factory->ImportUI;
			Tools.ImportAssetTasks({Task});
			USkeletalMesh* Mesh = nullptr;
			for (UObject* Object : Task->GetObjects())
			{
				Mesh = Mesh ? Mesh : Cast<USkeletalMesh>(Object);
			}
			if (!Mesh)
			{
				UE_LOG(LogMakeHumanArt, Error, TEXT("Garment %s: importing %s made no skeletal mesh"), *Name, *Fbx);
				++Failures;
				continue;
			}
			MhAddSmoothOutline(Mesh, Fbx);
			// Materials: materials.json beside the FBX (slot -> colour and normal maps), as the body's.
			FString Text;
			TSharedPtr<FJsonObject> Manifest;
			if (FFileHelper::LoadFileToString(Text, *(Dir / Garment / TEXT("materials.json"))))
			{
				FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Manifest);
			}
			for (int32 Slot = 0; Slot < Mesh->GetMaterials().Num() && Master; ++Slot)
			{
				FSkeletalMaterial& Material = Mesh->GetMaterials()[Slot];
				const TSharedPtr<FJsonObject>* Entry = nullptr;
				FString ColorFile, NormalFile;
				bool bAlpha = false;
				bool bLimb = false;
				double Rough = 0.0;
				if (Manifest && Manifest->TryGetObjectField(Material.MaterialSlotName.ToString(), Entry))
				{
					(*Entry)->TryGetStringField(TEXT("color"), ColorFile);
					(*Entry)->TryGetStringField(TEXT("normal"), NormalFile);
					(*Entry)->TryGetBoolField(TEXT("alpha"), bAlpha);
					(*Entry)->TryGetBoolField(TEXT("limb"), bLimb);
					(*Entry)->TryGetNumberField(TEXT("rough"), Rough);
				}
				if (bLimb)
				{
					Failures += MhMakeLimbSlot(Tools, Files.Name, Garment, Slot, **Entry, Material) ? 0 : 1;
					continue;
				}
				// The base's name in the textures too: a garment with a per-base .mhclo (Tank, Tees, Jeans, Trousers...) has
				// other maps on each base, and T_MHG_<Garment>_<Slot> made for the man replaced the woman's, so her tank top
				// wore his tank shirt's texture on her own UVs (pale lines along her seams, sneed 2026-12-03).
				const FString Prefix = TEXT("T_MHG_") + Files.Name + TEXT("_") + Garment + TEXT("_") + FString::FromInt(Slot);
				// The texels outside the UV islands get the islands' colours (and the normal map's, by the same mask) so
				// the seams don't bleed the background in.
				FImage ColorImage, NormalImage;
				const bool bHasColor = !ColorFile.IsEmpty() && MhReadImage(ColorFile, ColorImage);
				const TArray64<uint8> Outside = bHasColor ? MhTransparentTexels(ColorImage) : TArray64<uint8>();
				if (bHasColor && !Outside.IsEmpty())
				{
					MhFillOutside(ColorImage, Outside, !bAlpha);
				}
				const bool bHasNormal = !NormalFile.IsEmpty() && MhReadImage(NormalFile, NormalImage);
				if (bHasNormal && !Outside.IsEmpty() && NormalImage.SizeX == ColorImage.SizeX && NormalImage.SizeY == ColorImage.SizeY)
				{
					NormalImage.GammaSpace = EGammaSpace::Linear;
					MhFillOutside(NormalImage, Outside, true);
				}
				UTexture2D* ColorMap = bHasColor ? MhTextureFromImage(ColorImage, MakeHumanGarmentFolder, Prefix + TEXT("_C"), true) : nullptr;
				UTexture2D* NormalMap = bHasNormal ? MhTextureFromImage(NormalImage, MakeHumanGarmentFolder, Prefix + TEXT("_N"), false) : nullptr;
				auto* InstanceFactory = NewObject<UMaterialInstanceConstantFactoryNew>();
				InstanceFactory->InitialParent = Master;
				const FString InstanceName = TEXT("MI_MHG_") + Files.Name + TEXT("_") + Garment + TEXT("_") + FString::FromInt(Slot);
				auto* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(InstanceName, MakeHumanGarmentFolder, UMaterialInstanceConstant::StaticClass(), InstanceFactory));
				if (!Instance)
				{
					++Failures;
					continue;
				}
				if (ColorMap)
				{
					MhSave(ColorMap);
					Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("BaseColor")), ColorMap);
					Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("SourceLuminance")), MhClothLuminance(ColorMap));
				}
				if (NormalMap)
				{
					MhSave(NormalMap);
					Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Normal")), NormalMap);
				}
				Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("UseAlpha")), bAlpha ? 1.0f : 0.0f);
				if (Rough > 0.0)
				{
					Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Roughness")), static_cast<float>(Rough));  // satin shines, denim doesn't
				}
				Instance->PostEditChange();
				Failures += MhSave(Instance) ? 0 : 1;
				Material.MaterialInterface = Instance;
			}
			int32 Bit = -1;
			if (CoverBits && CoverBits->TryGetNumberField(Garment, Bit) && Bit >= 0 && Bit < 32)
			{
				UGarmentCoverData* CoverData = NewObject<UGarmentCoverData>(Mesh);
				CoverData->CoverBit = Bit;
				Mesh->AddAssetUserData(CoverData);
			}
			Mesh->PostEditChange();
			Failures += MhSave(Mesh) ? 0 : 1;
			++Made;
			UE_LOG(LogMakeHumanArt, Display, TEXT("Garment %s: %d material slots, %d morphs"), *Name, Mesh->GetMaterials().Num(), Mesh->GetMorphTargets().Num());
		}
		// The cover texture onto the body's skin: exact bits, so uncompressed, unfiltered and without mips.
		const FString CoverPng = Dir / TEXT("cover.png");
		UMaterialInstanceConstant* Skin = LoadObject<UMaterialInstanceConstant>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanSkinName(Files.Name)));
		if (FPaths::FileExists(CoverPng) && Skin)
		{
			if (UTexture2D* Cover = MhImportTexture(CoverPng, MakeHumanGarmentFolder, MakeHumanCoverTextureName(Files.Name), false))
			{
				Cover->PreEditChange(nullptr);
				Cover->SRGB = false;
				Cover->CompressionSettings = TC_VectorDisplacementmap;  // RGBA8 as is
				Cover->Filter = TF_Nearest;
				Cover->MipGenSettings = TMGS_NoMipmaps;
				Cover->LODGroup = TEXTUREGROUP_Pixels2D;
				Cover->NeverStream = true;
				Cover->PostEditChange();
				Failures += MhSave(Cover) ? 0 : 1;
				MhAddGarmentCover(Skin->GetMaterial());
				// The 4K skin too (sneed 2026-11-26: "no body / skin" in game): everyone wears MI_MH_<base>_Skin4K since
				// 2026-11-25, and without its own cover it read the parameter's default, the engine's Black, whose alpha
				// is 1: bits 24-31 set everywhere, so worn trousers (the crotch bit 31) cut away the whole skin.
				UMaterialInstanceConstant* Skin4K = LoadObject<UMaterialInstanceConstant>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanSkinName(Files.Name) + TEXT("4K")), nullptr, LOAD_NoWarn | LOAD_Quiet);
				for (UMaterialInstanceConstant* Instance : {Skin, Skin4K})
				{
					if (!Instance)
					{
						continue;
					}
					Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("GarmentCover")), Cover);
					Instance->PostEditChange();
					Failures += MhSave(Instance) ? 0 : 1;
					UE_LOG(LogMakeHumanArt, Display, TEXT("%s: garment cover %s on %s"), *Files.Name, *Cover->GetName(), *Instance->GetName());
				}
			}
		}
		UE_LOG(LogMakeHumanArt, Display, TEXT("%s: %d garments"), *Files.Name, Made);
		return Failures;
	}
}

UMakeHumanArtCommandlet::UMakeHumanArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UMakeHumanArtCommandlet::Main(const FString& Params)
{
	if (Params.Contains(TEXT("-Probe")))
	{
		return MhProbe();
	}
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Failures = 0;
	// -Clips: only the animation clips (assets/animations.json), retargeted onto the mannequin.
	if (Params.Contains(TEXT("-Clips")))
	{
		// -Only=<name>,<name>: just these clips, added to the ones already there (nothing else is deleted or redone).
		FString OnlyText;
		TArray<FString> Only;
		if (FParse::Value(FCommandLine::Get(), TEXT("Only="), OnlyText, false))
		{
			OnlyText.ParseIntoArray(Only, TEXT(","));
		}
		if (Only.IsEmpty())
		{
			IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(MhClipsFolder), false, true);
		}
		// The asset registry still lists what was there (scanned at startup): rescanned, or the batch retarget's
		// overwrite finds assets with no file and crashes.
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().ScanPathsSynchronous({MhClipsFolder}, true);
		const FString RepoRoot = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT(".."));
		FString Text;
		TSharedPtr<FJsonObject> Json;
		if (!FFileHelper::LoadFileToString(Text, *(RepoRoot / TEXT("assets/animations.json"))) ||
			!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Json) || !Json)
		{
			UE_LOG(LogMakeHumanArt, Error, TEXT("No assets/animations.json"));
			return 1;
		}
		for (const TSharedPtr<FJsonValue>& Value : Json->GetArrayField(TEXT("clips")))
		{
			const TSharedPtr<FJsonObject> Clip = Value->AsObject();
			FString Name, Fbx;
			if (!Clip || !Clip->TryGetStringField(TEXT("name"), Name) || !Clip->TryGetStringField(TEXT("fbx"), Fbx) || (!Only.IsEmpty() && !Only.Contains(Name)))
			{
				continue;
			}
			Fbx = FPaths::IsRelative(Fbx) ? RepoRoot / Fbx : Fbx;
			if (!FPaths::FileExists(Fbx))
			{
				UE_LOG(LogMakeHumanArt, Warning, TEXT("Clip %s: no %s; skipped"), *Name, *Fbx);
				continue;
			}
			Failures += MhMakeClip(Tools, Name, Fbx);
		}
		const TArray<TSharedPtr<FJsonValue>>* Sets = nullptr;
		if (Json->TryGetArrayField(TEXT("sets"), Sets))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Sets)
			{
				const TSharedPtr<FJsonObject> Set = Value->AsObject();
				FString SetName, Manifest;
				if (!Set || !Set->TryGetStringField(TEXT("name"), SetName) || !Set->TryGetStringField(TEXT("manifest"), Manifest))
				{
					continue;
				}
				// The set's clips: a manifest written by its prep script (mixamo_prep.py: skeleton, clips: name, category, fbx).
				Manifest = FPaths::IsRelative(Manifest) ? RepoRoot / Manifest : Manifest;
				FString ManifestText;
				TSharedPtr<FJsonObject> ManifestJson;
				if (!FFileHelper::LoadFileToString(ManifestText, *Manifest) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(ManifestText), ManifestJson) || !ManifestJson)
				{
					UE_LOG(LogMakeHumanArt, Warning, TEXT("Clip set %s: no %s; skipped"), *SetName, *Manifest);
					continue;
				}
				FString Skeleton = ManifestJson->GetStringField(TEXT("skeleton"));
				Skeleton = FPaths::IsRelative(Skeleton) ? RepoRoot / Skeleton : Skeleton;
				TArray<TTuple<FString, FString, FString>> Clips;
				for (const TSharedPtr<FJsonValue>& ClipValue : ManifestJson->GetArrayField(TEXT("clips")))
				{
					const TSharedPtr<FJsonObject> Clip = ClipValue->AsObject();
					FString File = Clip->GetStringField(TEXT("fbx"));
					File = FPaths::IsRelative(File) ? RepoRoot / File : File;
					if (Only.IsEmpty() || Only.Contains(Clip->GetStringField(TEXT("name"))))
					{
						Clips.Add(MakeTuple(Clip->GetStringField(TEXT("name")), Clip->GetStringField(TEXT("category")), File));
					}
				}
				if (!Clips.IsEmpty())
				{
					Failures += MhMakeClipSet(Tools, SetName, Skeleton, Clips);
				}
			}
		}
		UE_LOG(LogMakeHumanArt, Display, TEXT("Animation clips: done, %d problems"), Failures);
		return Failures == 0 ? 0 : 1;
	}
	// -Garments: only the garments of the characters already imported (the clothes the bodies wear), made again.
	const bool bGarmentsOnly = Params.Contains(TEXT("-Garments"));
	// -Body=<name>,<name>: only these characters, added to what the runs before made; the first of such runs adds -StartClean.
	// One body with its thousand shapes and sixty garments needs tens of gigabytes, which the editor gives back only at its
	// end: all four in one run took 104 GB (PC, 2026-12-29), so tools/art_steps.json has a run for each.
	FString BodyText;
	TArray<FString> Bodies;
	if (FParse::Value(FCommandLine::Get(), TEXT("Body="), BodyText, false))
	{
		BodyText.ParseIntoArray(Bodies, TEXT(","));
	}
	if (!Bodies.IsEmpty() && !Params.Contains(TEXT("-StartClean")))
	{
		UE_LOG(LogMakeHumanArt, Display, TEXT("Only %s, added to what is there"), *BodyText);
	}
	else if (bGarmentsOnly)
	{
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(MakeHumanGarmentFolder), false, true);
		FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().ScanPathsSynchronous({MakeHumanGarmentFolder}, true);
	}
	else
	{
		// Start clean: both folders hold only what this run makes.
		for (const TCHAR* Folder : {MakeHumanFolder, MakeHumanLocalFolder})
		{
			IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(Folder), false, true);
		}
	}
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT(".."));
	for (const FMhCharacter& Character : MakeHumanCharacters(Root))
	{
		const FMakeHumanCharacterFiles& Files = Character.Files;
		if (!Bodies.IsEmpty() && !Bodies.Contains(Files.Name))
		{
			continue;
		}
		const FString Folder = Files.bLocalOnly ? FString(MakeHumanLocalFolder) : FString(MakeHumanFolder);
		if (!FPaths::FileExists(Files.Fbx))
		{
			UE_LOG(LogMakeHumanArt, Warning, TEXT("%s: no %s (export it with tools/makehuman first); skipped"), *Files.Name, *Files.Fbx);
			continue;
		}
		FString VariantOf;
		if (Character.Config->TryGetStringField(TEXT("variantOf"), VariantOf))
		{
			if (!bGarmentsOnly)
			{
				Failures += MhMakeVariant(Tools, Files, VariantOf, Folder);
			}
			continue;  // its garments are the base's
		}
		if (!bGarmentsOnly)
		{
			Failures += MhMakeCharacter(Tools, Files, Character.Config, Folder);
		}
		USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, *MakeHumanAssetPath(*Folder, MakeHumanMeshName(Files.Name)));
		Failures += MhMakeGarments(Tools, Files, Body);
	}
	UE_LOG(LogMakeHumanArt, Display, TEXT("MakeHuman art: done, %d problems"), Failures);
	return Failures == 0 ? 0 : 1;
}
