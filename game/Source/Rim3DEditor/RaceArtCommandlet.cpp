#include "RaceArtCommandlet.h"

#include "Animation/MorphTarget.h"
#include "Animation/Skeleton.h"
#include "AssetImportTask.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "ImageUtils.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "SkeletalMeshEditorSubsystem.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "GrownMaterials.h"
#include "HarpyMaterials.h"
#include "KinArt.h"
#include "KinMaterials.h"
#include "MakeHumanArt.h"
#include "RaceArt.h"

DEFINE_LOG_CATEGORY_STATIC(LogRaceArt, Log, All);

namespace
{
	/** How large on the screen each level of detail is used from (1 = the whole height). */
	constexpr float RaceArtScreen[] = {1.0f, 0.60f, 0.28f, 0.11f};
	const TCHAR* const RaceArtBodies[] = {TEXT("CreatorFemale"), TEXT("CreatorMale")};

	bool RaceArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	/** A sheet of masks: linear, all four channels its own. */
	bool RaceArtTexture(const FString& Folder, const FString& Name)
	{
		const FString File = Folder / Name + TEXT(".png");
		FImage Image;
		TArray64<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogRaceArt, Error, TEXT("No picture %s"), *File);
			return false;
		}
		Image.GammaSpace = EGammaSpace::Linear;
		UPackage* Package = CreatePackage(*(FString(RaceFolder) / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = false;
		Texture->VirtualTextureStreaming = false;  // read as plain textures by the skin's custom nodes
		Texture->CompressionSettings = TC_BC7;
		Texture->LODGroup = TEXTUREGROUP_Character;
		Texture->Source.Init(Image);
		Texture->PostEditChange();
		return RaceArtSave(Texture);
	}

	/** Horn, tusk, claw and a bare tail: a tone from the mesh over the race's colour for it, with a grain of its own along the piece. */
	UMaterial* RaceArtSolid(IAssetTools& Tools)
	{
		using namespace HarpyMaterials;
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(RaceSolidName, RaceFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		Material->BlendMode = BLEND_Masked;
		Material->OpacityMaskClipValue = 0.5f;
		auto* What = Make<UMaterialExpressionTextureCoordinate>(Material, -1400, 0);
		What->CoordinateIndex = 2;  // X what it is, plus ten times its place (tools/races/build_parts.py)
		auto* Along = Make<UMaterialExpressionTextureCoordinate>(Material, -1400, 50);  // round, and along in metres
		auto* Vertex = Make<UMaterialExpressionVertexColor>(Material, -1400, 100);
		UMaterialExpression* Wet = Number(Material, TEXT("Wetness"), 12, -1400, 200);
		// 0 .. 1: fibres along a horn, a tusk's fine cracks, a claw's layers, scales on a tail. X the grain, Y how deep it is in cm.
		auto* Grain = Custom(Material, TEXT("RaceGrain"), FString(NoiseCode) + TEXT(
			"float kind = fmod(What.x + 0.5, 10.0);\n"
			"float2 f = kind < 3.0 ? float2(14.0, 120.0) : kind < 5.0 ? float2(22.0, 260.0) : kind < 9.0 ? float2(30.0, 60.0) : float2(9.0, 60.0);\n"
			"float s, c; sincos(Along.x * 6.2831853, s, c); float3 p = float3(float2(c, s) * f.x / 6.2831853, Along.y * f.y) + kind * 7.3;\n"
			"float g = H.n(p) * 0.55 + H.n(p * 2.3) * 0.30 + H.n(p * 5.1) * 0.15;\n"
			"return float2(g, kind < 3.0 ? 0.02 : kind < 5.0 ? 0.07 : kind < 9.0 ? 0.10 : 0.03);"),
			CMOT_Float2, -900, 0, {{TEXT("What"), What}, {TEXT("Along"), Along}});
		UMaterialExpression* Dark = KinMaterials::Tone(Material, TEXT("RaceDark"), -1400, 300);
		Connect(Custom(Material, TEXT("RaceSolidColour"), *FString::Printf(TEXT(
			"float kind = fmod(What.x + 0.5, 10.0); float3 v = Vert * %.2f;\n"
			"float3 c = kind < 3.0 ? Claw * v : kind < 5.0 ? (Skin * v.r + Dark * v.g) * (0.8 + 0.4 * v.b) : kind < 9.0 ? Horn * v : Tusk * v;\n"
			"return max(c * lerp(0.72, 1.26, Grain.x), 0.002) * lerp(1.0, 0.65, saturate(Wet));"), RaceToneMost),
			CMOT_Float3, -500, 0, {{TEXT("What"), What}, {TEXT("Grain"), Grain}, {TEXT("Vert"), Vertex}, {TEXT("Dark"), Dark}, {TEXT("Wet"), Wet},
				{TEXT("Skin"), KinMaterials::Tone(Material, TEXT("RaceSkin"), -1400, 350)}, {TEXT("Horn"), KinMaterials::Tone(Material, TEXT("RaceHorn"), -1400, 400)},
				{TEXT("Tusk"), KinMaterials::Tone(Material, TEXT("RaceTusk"), -1400, 450)}, {TEXT("Claw"), KinMaterials::Tone(Material, TEXT("RaceClaw"), -1400, 500)}}), MP_BaseColor);
		Connect(Custom(Material, TEXT("RaceSolidRough"), TEXT(
			"float kind = fmod(What.x + 0.5, 10.0); float r = kind < 3.0 ? 0.32 : kind < 5.0 ? 0.50 : kind < 9.0 ? 0.48 : 0.30;\n"
			"return lerp(saturate(r + 0.22 * (0.5 - Grain.x)), 0.18, 0.7 * saturate(Wet));"),
			CMOT_Float1, -500, 300, {{TEXT("What"), What}, {TEXT("Grain"), Grain}, {TEXT("Wet"), Wet}}), MP_Roughness);
		auto* Seen = Make<UMaterialExpressionWorldPosition>(Material, -900, 600);
		Seen->WorldPositionShaderOffset = WPT_CameraRelative;
		Connect(Custom(Material, TEXT("RaceSolidNormal"), TEXT(
			"float3 px = ddx(P); float3 py = ddy(P); float h = Grain.x * Grain.y; float hx = ddx(h); float hy = ddy(h);\n"
			"float3 n = normalize(N); float3 rx = cross(py, n); float3 ry = cross(n, px); float det = dot(px, rx);\n"
			"float3 slope = sign(det) * (hx * rx + hy * ry) / max(abs(det), 1e-6);\n"
			"float3 t = mul(Parameters.TangentToWorld, -slope) * saturate(1.0 - 5.0 * max(length(px), length(py)));\n"
			"return normalize(float3(clamp(t.xy, -0.8, 0.8), 1.0));"),
			CMOT_Float3, -500, 600, {{TEXT("Grain"), Grain}, {TEXT("P"), Seen}, {TEXT("N"), Make<UMaterialExpressionVertexNormalWS>(Material, -900, 700)}}), MP_Normal);
		auto* Show = Make<UMaterialExpressionVectorParameter>(Material, -1400, 900);
		Show->ParameterName = TEXT("KinShow");  // head, tail, hands, feet, as on the kin's
		Show->DefaultValue = FLinearColor::White;
		Connect(Custom(Material, TEXT("RaceShown"), TEXT(
			"int place = (int)floor((What.x + 0.5) / 10.0); float kind = fmod(What.x + 0.5, 10.0);\n"
			"float here = place == 1 ? Show.x : place == 2 ? Show.y : place == 3 ? Show.z : place == 4 ? Feet : 1.0;\n"
			"return kind >= 8.0 && kind < 9.0 ? here * Horns : here;"),
			CMOT_Float1, -500, 900, {{TEXT("What"), What}, {TEXT("Show"), Show}, {TEXT("Feet"), Show, 4},
				{TEXT("Horns"), KinMaterials::Setting(Material, TEXT("RaceHornsShown"), 1.0f, -1400, 1000)}}), MP_OpacityMask);
		GrownMaterials::AddGore(Material, nullptr);
		Material->PostEditChange();
		return RaceArtSave(Material) ? Material : nullptr;
	}

	USkeletalMesh* RaceArtImport(IAssetTools& Tools, const FString& Fbx, const FString& Name, USkeleton* Skeleton)
	{
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = Fbx;
		Task->DestinationPath = RaceFolder;
		Task->DestinationName = Name;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		// As the kin's parts (KinArtCommandlet.cpp), on the body's own skeleton so they follow its pose.
		UFbxFactory* Factory = NewObject<UFbxFactory>();
		Factory->ImportUI = NewObject<UFbxImportUI>(Factory);
		Factory->ImportUI->bImportMesh = true;
		Factory->ImportUI->bImportAsSkeletal = true;
		Factory->ImportUI->MeshTypeToImport = FBXIT_SkeletalMesh;
		Factory->ImportUI->bImportAnimations = false;
		Factory->ImportUI->bImportMaterials = false;
		Factory->ImportUI->bImportTextures = false;
		Factory->ImportUI->bCreatePhysicsAsset = false;
		Factory->ImportUI->Skeleton = Skeleton;
		Factory->ImportUI->SkeletalMeshImportData->bImportMorphTargets = true;
		Factory->ImportUI->SkeletalMeshImportData->bConvertScene = true;
		Factory->ImportUI->SkeletalMeshImportData->ImportUniformScale = 1.0f;
		Factory->ImportUI->SkeletalMeshImportData->bUseT0AsRefPose = false;
		Factory->ImportUI->SkeletalMeshImportData->NormalImportMethod = FBXNIM_ImportNormals;
		Factory->ImportUI->SkeletalMeshImportData->VertexColorImportOption = EVertexColorImportOption::Replace;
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
		return nullptr;
	}
}

URaceArtCommandlet::URaceArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 URaceArtCommandlet::Main(const FString& Params)
{
	const FString Sheets = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/mh_races"));
	const FString Made = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Races"));
	UMaterialInterface* KinSolid = LoadObject<UMaterialInterface>(nullptr, *MakeHumanAssetPath(KinFolder, KinSolidName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	UMaterialInterface* KinFur = LoadObject<UMaterialInterface>(nullptr, *MakeHumanAssetPath(KinFolder, KinFurName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!KinSolid || !KinFur)
	{
		UE_LOG(LogRaceArt, Error, TEXT("No %s or %s: the kin-art step makes them, and the furred races wear them"), KinSolidName, KinFurName);
		return 1;
	}
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(RaceFolder), false, true);
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().ScanPathsSynchronous({RaceFolder}, true);
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	UMaterial* Solid = RaceArtSolid(Tools);
	if (!Solid)
	{
		UE_LOG(LogRaceArt, Error, TEXT("The races' material did not come out"));
		return 1;
	}
	bool bGood = true;
	int32 Count = 0;
	for (int32 Race = 1; Race < RaceCount; ++Race)
	{
		bGood &= RaceArtTexture(Sheets, RaceSheetName(Race, true, false));
		if (RaceHasHide(Race))
		{
			bGood &= RaceArtTexture(Sheets, RaceSheetName(Race, true, true));
			bGood &= RaceArtTexture(Sheets, RaceReliefName(Race, false));
			bGood &= RaceArtTexture(Sheets, RaceReliefName(Race, true));
			for (int32 Woman = 0; RaceHasFiends(Race) && Woman < 2; ++Woman)
			{
				bGood &= RaceArtTexture(Sheets, RaceSheetName(Race, true, Woman == 1, true));
				bGood &= RaceArtTexture(Sheets, RaceReliefName(Race, Woman == 1, true));
			}
		}
		bGood &= RaceArtTexture(Sheets, RaceSheetName(Race, false));
		if (RaceKinds[Race].bFur)
		{
			bGood &= RaceArtTexture(Sheets, RaceFurName(Race));
			bGood &= RaceArtTexture(Sheets, RaceCoatName(Race));
		}
		for (const TCHAR* Base : RaceArtBodies)
		{
			const FString Name = RacePartsName(Race, Base);
			const USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanMeshName(Base)), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Body || !Body->FindMorphTarget(*FString::Printf(TEXT("Race%sHead"), RaceKinds[Race].Name)))
			{
				UE_LOG(LogRaceArt, Error, TEXT("%s: the body %s has no such head (the creator-bodies step)"), *Name, Base);
				bGood = false;
			}
			if (!RaceHasParts(Race))
			{
				continue;
			}
			const FString Stem = Made / FString::Printf(TEXT("RaceParts_%s_%s"), RaceKinds[Race].File, Base);
			USkeletalMesh* Mesh = Body && Body->GetSkeleton() ? RaceArtImport(Tools, Stem + TEXT(".fbx"), Name, const_cast<USkeleton*>(Body->GetSkeleton())) : nullptr;
			if (!Mesh)
			{
				UE_LOG(LogRaceArt, Error, TEXT("%s: no mesh from %s.fbx (body %d)"), *Name, *Stem, Body != nullptr);
				bGood = false;
				continue;
			}
			for (int32 Lod = 1; Lod < static_cast<int32>(UE_ARRAY_COUNT(RaceArtScreen)); ++Lod)
			{
				if (USkeletalMeshEditorSubsystem::ImportLOD(Mesh, Lod, FString::Printf(TEXT("%s_LOD%d.fbx"), *Stem, Lod)) != Lod)
				{
					UE_LOG(LogRaceArt, Error, TEXT("%s: level of detail %d did not import"), *Name, Lod);
					bGood = false;
					break;
				}
			}
			for (int32 Lod = 0; Lod < Mesh->GetLODNum() && Lod < static_cast<int32>(UE_ARRAY_COUNT(RaceArtScreen)); ++Lod)
			{
				if (FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(Lod))
				{
					Info->ScreenSize.Default = RaceArtScreen[Lod];
				}
			}
			for (FSkeletalMaterial& Slot : Mesh->GetMaterials())
			{
				const FString SlotName = Slot.MaterialSlotName.ToString();
				Slot.MaterialInterface = SlotName.Contains(TEXT("KinFur")) ? KinFur : SlotName.Contains(TEXT("KinSolid")) ? KinSolid : Solid;
			}
			Mesh->PostEditChange();
			bGood &= RaceArtSave(Mesh);
			UE_LOG(LogRaceArt, Display, TEXT("%s: %d levels of detail, %d shapes"), *Name, Mesh->GetLODNum(), Mesh->GetMorphTargets().Num());
			++Count;
		}
	}
	UE_LOG(LogRaceArt, Display, TEXT("Races: %d meshes, %s"), Count, bGood ? TEXT("done") : TEXT("with problems"));
	return bGood ? 0 : 1;
}
