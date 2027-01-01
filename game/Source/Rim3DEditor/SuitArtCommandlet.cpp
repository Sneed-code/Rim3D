#include "SuitArtCommandlet.h"

#include "Animation/Skeleton.h"
#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "HAL/FileManager.h"
#include "HarpyMaterials.h"
#include "StretchMaterials.h"
#include "IAssetTools.h"
#include "ImageUtils.h"
#include "MakeHumanArt.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshEditorSubsystem.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include <initializer_list>

DEFINE_LOG_CATEGORY_STATIC(LogSuitArt, Log, All);

namespace
{
	/** A model's paint sheets, by the end of their file names and the material's parameter names. */
	struct FSuitArtSheet
	{
		const TCHAR* Name;
		bool bColor;
		bool bNormal;
	};
	const FSuitArtSheet SuitArtSheets[] = {{TEXT("BaseColor"), true, false}, {TEXT("Normal"), false, true}, {TEXT("ORM"), false, false},
		{TEXT("Emissive"), true, false}, {TEXT("BaseColor_Damaged"), true, false}, {TEXT("Normal_Damaged"), false, true}, {TEXT("ORM_Damaged"), false, false}};
	constexpr int32 SuitArtSheetCount = UE_ARRAY_COUNT(SuitArtSheets);
	/** How large on the screen each level of detail is used from (1 = the whole height). */
	constexpr float SuitArtScreen[] = {1.0f, 0.42f, 0.16f};

	bool SuitArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	UTexture2D* SuitArtTexture(const FString& File, const FString& Name, const FSuitArtSheet& Sheet)
	{
		FImage Image;
		TArray64<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogSuitArt, Error, TEXT("No picture %s"), *File);
			return nullptr;
		}
		Image.GammaSpace = Sheet.bColor ? EGammaSpace::sRGB : EGammaSpace::Linear;
		UPackage* Package = CreatePackage(*(FString(MakeHumanSuitFolder) / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = Sheet.bColor;
		Texture->CompressionSettings = Sheet.bColor ? TC_Default : (Sheet.bNormal ? TC_Normalmap : TC_Masks);
		Texture->bFlipGreenChannel = Sheet.bNormal;  // painted the OpenGL way
		Texture->LODGroup = Sheet.bNormal ? TEXTUREGROUP_CharacterNormalMap : TEXTUREGROUP_Character;
		Texture->PostEditChange();
		return SuitArtSave(Texture) ? Texture : nullptr;
	}

	/** What a piece that has no lamps glows with: nothing. The packs have no glow sheet for those (cloth, some torsos). */
	UTexture2D* SuitArtNoGlow()
	{
		static const TCHAR* const NoGlowName = TEXT("T_SuitNoGlow");
		UPackage* Package = CreatePackage(*(FString(MakeHumanSuitFolder) / NoGlowName));
		if (UTexture2D* Made = FindObject<UTexture2D>(Package, NoGlowName))
		{
			return Made;
		}
		FImage Image;
		Image.Init(4, 4, ERawImageFormat::BGRA8, EGammaSpace::sRGB);
		for (FColor& Pixel : Image.AsBGRA8())
		{
			Pixel = FColor::Black;
		}
		UTexture2D* Texture = NewObject<UTexture2D>(Package, NoGlowName, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SRGB = true;
		Texture->CompressionSettings = TC_Default;
		Texture->LODGroup = TEXTUREGROUP_Character;
		Texture->PostEditChange();
		return SuitArtSave(Texture) ? Texture : nullptr;
	}

	UMaterialExpressionCustom* SuitArtCustom(UMaterial* Material, const TCHAR* Description, const TCHAR* Code, ECustomMaterialOutputType Type, int32 Y,
		std::initializer_list<TPair<const TCHAR*, UMaterialExpression*>> Inputs)
	{
		auto* Node = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -300, Y));
		Node->OutputType = Type;
		Node->Description = Description;
		Node->Code = Code;
		Node->Inputs.Reset();
		for (const TPair<const TCHAR*, UMaterialExpression*>& Input : Inputs)
		{
			FCustomInput& Pin = Node->Inputs.AddDefaulted_GetRef();
			Pin.InputName = Input.Key;
			Pin.Input.Connect(0, Input.Value);
		}
		return Node;
	}

	/** The close-up sheets (tools/imperial/make_micro.py) every suit shares: threads, cast metal, paint. */
	const TCHAR* const SuitArtCloseUps[] = {TEXT("Weave"), TEXT("Cast"), TEXT("Paint")};
	constexpr int32 SuitArtCloseUpCount = UE_ARRAY_COUNT(SuitArtCloseUps);

	/** How many metres of the suit one turn of its paint sheet covers, on average: the close-up sheets repeat in real size. */
	float SuitArtMetres(const USkeletalMesh* Mesh)
	{
		const FSkeletalMeshModel* Model = Mesh->GetImportedModel();
		if (!Model || Model->LODModels.IsEmpty())
		{
			return 0.0f;
		}
		const FSkeletalMeshLODModel& Lod = Model->LODModels[0];
		TArray<FSoftSkinVertex> Vertices;
		Lod.GetVertices(Vertices);
		double Area = 0.0;
		double Sheet = 0.0;
		for (int32 i = 0; i + 2 < Lod.IndexBuffer.Num(); i += 3)
		{
			const FSoftSkinVertex& A = Vertices[Lod.IndexBuffer[i]];
			const FSoftSkinVertex& B = Vertices[Lod.IndexBuffer[i + 1]];
			const FSoftSkinVertex& C = Vertices[Lod.IndexBuffer[i + 2]];
			Area += FVector3f::CrossProduct(B.Position - A.Position, C.Position - A.Position).Size();
			Sheet += FMath::Abs(FVector2f::CrossProduct(B.UVs[0] - A.UVs[0], C.UVs[0] - A.UVs[0]));
		}
		return Sheet > 0.0 ? static_cast<float>(FMath::Sqrt(Area / Sheet) / 100.0) : 0.0f;
	}

	/** M_SuitPlate: the model's own sheets; its damaged ones come through in patches as the piece wears out (the garments'
	 *  wear, custom primitive data 3), and rain darkens it and makes it shine (the wearer's wetness, 12). The first
	 *  model's sheets are its defaults, so every sampler has a texture of its own kind. */
	UMaterial* SuitArtMaterial(IAssetTools& Tools, UTexture2D* const (&Sheets)[SuitArtSheetCount], UTexture2D* const (&CloseUps)[SuitArtCloseUpCount])
	{
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_SuitPlate"), MakeHumanSuitFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		Material->TwoSided = true;  // skirts, sashes and capes are single sheets
		UMaterialExpression* Maps[SuitArtSheetCount] = {};
		for (int32 i = 0; i < SuitArtSheetCount; ++i)
		{
			auto* Node = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -900, -600 + 260 * i));
			Node->ParameterName = SuitArtSheets[i].Name;
			Node->Texture = Sheets[i];
			Node->SamplerType = SuitArtSheets[i].bColor ? SAMPLERTYPE_Color : (SuitArtSheets[i].bNormal ? SAMPLERTYPE_Normal : SAMPLERTYPE_Masks);
			Maps[i] = Node;
		}
		const auto Scalar = [Material](const TCHAR* Name, float Value, int32 Index, int32 Y)
		{
			auto* Node = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -900, Y));
			Node->ParameterName = Name;
			Node->DefaultValue = Value;
			if (Index >= 0)
			{
				Node->bUseCustomPrimitiveData = true;
				Node->PrimitiveDataIndex = Index;
			}
			return Node;
		};
		UMaterialExpression* Wear = Scalar(TEXT("Wear"), 0.0f, MakeHumanGarmentWearIndex, 1300);
		UMaterialExpression* Wet = Scalar(TEXT("Wetness"), 0.0f, 12, 1400);
		UMaterialExpression* GlowStrength = Scalar(TEXT("EmissiveStrength"), 6.0f, -1, 1500);
		// Up close: what a spot is made of is read off its own paint (crimson or braid and dull is cloth, metal is metal, the rest is
		// paint), and that kind's sheet leans its bumps, shine and tone. tools/imperial/close_up.py does the same for the pictures.
		UMaterialExpression* Near[SuitArtCloseUpCount] = {};
		for (int32 i = 0; i < SuitArtCloseUpCount; ++i)
		{
			auto* Node = Cast<UMaterialExpressionTextureObjectParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -900, 1700 + 200 * i));
			Node->ParameterName = SuitArtCloseUps[i];
			Node->Texture = CloseUps[i];
			Node->SamplerType = SAMPLERTYPE_Masks;
			Near[i] = Node;
		}
		UMaterialExpression* Coordinate = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -900, 2300);
		UMaterialExpression* Metres = Scalar(TEXT("Metres"), 2.0f, -1, 2400);
		UMaterialExpression* Cloth = SuitArtCustom(Material, TEXT("SuitCloth"),
			TEXT("float red = saturate((A.r - A.g * 3.0 - 0.005) / 0.025); float braid = saturate((Orm.b - 0.15) / 0.07) * (1.0 - saturate((Orm.b - 0.5) / 0.1)); return saturate((Orm.g - 0.64) / 0.12) * max(red, braid);"),
			CMOT_Float1, 1700, {{TEXT("A"), Maps[0]}, {TEXT("Orm"), Maps[2]}});
		UMaterialExpression* CloseUp = SuitArtCustom(Material, TEXT("SuitCloseUp"),
			TEXT("float2 at = UV * Metres; float metal = saturate((Orm.b - 0.4) / 0.2) * (1.0 - Cloth);"
				 "float4 s = (Texture2DSample(Weave, WeaveSampler, at / 0.20) - 0.5) * Cloth + (Texture2DSample(Cast, CastSampler, at / 0.16) - 0.5) * metal * 0.55"
				 " + (Texture2DSample(Paint, PaintSampler, at / 0.32) - 0.5) * saturate(1.0 - Cloth - metal); return s * 2.0;"),
			CMOT_Float4, 1900, {{TEXT("Weave"), Near[0]}, {TEXT("Cast"), Near[1]}, {TEXT("Paint"), Near[2]}, {TEXT("UV"), Coordinate}, {TEXT("Metres"), Metres},
				{TEXT("Cloth"), Cloth}, {TEXT("Orm"), Maps[2]}});
		auto* Slant = Cast<UMaterialExpressionFresnel>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionFresnel::StaticClass(), -600, 2500));
		Slant->Exponent = 3.0f;
		Slant->BaseReflectFraction = 0.0f;
		Slant->Normal.Connect(0, UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVertexNormalWS::StaticClass(), -900, 2500));
		// Patches: where the damaged sheet's own roughness is highest it shows first.
		UMaterialExpression* Hurt = SuitArtCustom(Material, TEXT("SuitHurt"),
			TEXT("float t = saturate((Wear - 0.15) / 0.75); return smoothstep(1.0 - t - 0.12, 1.0 - t + 0.12, saturate(abs(Orm.g - Was.g) * 1.6 + 0.35)) * step(0.001, t);"),
			CMOT_Float1, 1100, {{TEXT("Wear"), Wear}, {TEXT("Orm"), Maps[6]}, {TEXT("Was"), Maps[2]}});
		UMaterialEditingLibrary::ConnectMaterialProperty(SuitArtCustom(Material, TEXT("SuitColour"),
			TEXT("float3 c = lerp(A.rgb, B.rgb, Hurt) * lerp(1.0, 0.75, saturate(Wet)) * (1.0 + Near.a); return c + c * float3(1.0, 0.45, 0.40) * Cloth * Slant;"), CMOT_Float3, -500,
			{{TEXT("A"), Maps[0]}, {TEXT("B"), Maps[4]}, {TEXT("Hurt"), Hurt}, {TEXT("Wet"), Wet}, {TEXT("Near"), CloseUp}, {TEXT("Cloth"), Cloth}, {TEXT("Slant"), Slant}}), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(SuitArtCustom(Material, TEXT("SuitNormal"),
			TEXT("return normalize(lerp(A.rgb, B.rgb, Hurt) + float3(Near.x, -Near.y, 0.0));"), CMOT_Float3, -200,
			{{TEXT("A"), Maps[1]}, {TEXT("B"), Maps[5]}, {TEXT("Hurt"), Hurt}, {TEXT("Near"), CloseUp}}), TEXT(""), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(SuitArtCustom(Material, TEXT("SuitRough"),
			TEXT("float r = saturate(lerp(A.g, B.g, Hurt) + Near.z); return lerp(r, min(r, 0.22), saturate(Wet));"), CMOT_Float1, 100,
			{{TEXT("A"), Maps[2]}, {TEXT("B"), Maps[6]}, {TEXT("Hurt"), Hurt}, {TEXT("Wet"), Wet}, {TEXT("Near"), CloseUp}}), TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(SuitArtCustom(Material, TEXT("SuitMetal"),
			TEXT("return lerp(A.b, B.b, Hurt);"), CMOT_Float1, 300, {{TEXT("A"), Maps[2]}, {TEXT("B"), Maps[6]}, {TEXT("Hurt"), Hurt}}), TEXT(""), MP_Metallic);
		UMaterialEditingLibrary::ConnectMaterialProperty(SuitArtCustom(Material, TEXT("SuitShade"),
			TEXT("return lerp(A.r, B.r, Hurt);"), CMOT_Float1, 500, {{TEXT("A"), Maps[2]}, {TEXT("B"), Maps[6]}, {TEXT("Hurt"), Hurt}}), TEXT(""), MP_AmbientOcclusion);
		UMaterialEditingLibrary::ConnectMaterialProperty(SuitArtCustom(Material, TEXT("SuitGlow"),
			TEXT("return Glow.rgb * Strength * (1.0 - Hurt);"), CMOT_Float3, 700, {{TEXT("Glow"), Maps[3]}, {TEXT("Strength"), GlowStrength}, {TEXT("Hurt"), Hurt}}), TEXT(""), MP_EmissiveColor);
		HarpyMaterials::AddWornCut(Material);  // on a harpy, nothing worn goes below the scales
		StretchMaterials::Add(Material);  // and what moves under her skin moves her clothes
		Material->PostEditChange();
		return SuitArtSave(Material) ? Material : nullptr;
	}

	USkeletalMesh* SuitArtMesh(IAssetTools& Tools, const FString& Fbx, const FString& Name, USkeleton* Skeleton)
	{
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = Fbx;
		Task->DestinationPath = MakeHumanSuitFolder;
		Task->DestinationName = Name;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		// As the MakeHuman garments (MakeHumanArtCommandlet.cpp, MhMakeGarments).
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
		Factory->ImportUI->SkeletalMeshImportData->bUpdateSkeletonReferencePose = false;  // the suit's longer arms are its own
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

USuitArtCommandlet::USuitArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USuitArtCommandlet::Main(const FString& Params)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/raw/suits"));
	TArray<FString> Names;
	IFileManager::Get().FindFiles(Names, *(Root / TEXT("*")), false, true);
	Names.Sort();
	if (Names.IsEmpty())
	{
		UE_LOG(LogSuitArt, Error, TEXT("No suits in %s (tools/imperial/install_pack.py puts them there)"), *Root);
		return 1;
	}
	const USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanMeshName(MakeHumanSuitBase)));
	USkeleton* Skeleton = Body ? const_cast<USkeleton*>(Body->GetSkeleton()) : nullptr;
	if (!Skeleton)
	{
		UE_LOG(LogSuitArt, Error, TEXT("No body %s to make the suits on: run MakeHumanArt first"), MakeHumanSuitBase);
		return 1;
	}
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(MakeHumanSuitFolder), false, true);
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	UTexture2D* CloseUps[SuitArtCloseUpCount] = {};
	for (int32 i = 0; i < SuitArtCloseUpCount; ++i)
	{
		const FString File = Root / (FString(TEXT("IS_Micro_")) + SuitArtCloseUps[i] + TEXT(".png"));
		CloseUps[i] = SuitArtTexture(File, FString(TEXT("T_SuitCloseUp_")) + SuitArtCloseUps[i], {SuitArtCloseUps[i], false, false});
		if (!CloseUps[i])
		{
			return 1;
		}
	}
	UMaterial* Master = nullptr;
	int32 Made = 0;
	for (const FString& Name : Names)
	{
		const FString Dir = Root / Name;
		USkeletalMesh* Mesh = SuitArtMesh(Tools, Dir / (Name + TEXT(".fbx")), MakeHumanSuitName(Name), Skeleton);
		if (!Mesh)
		{
			UE_LOG(LogSuitArt, Error, TEXT("%s: its FBX made no skeletal mesh"), *Name);
			continue;
		}
		for (int32 Lod = 1; Lod < static_cast<int32>(UE_ARRAY_COUNT(SuitArtScreen)); ++Lod)
		{
			const FString LodFbx = Dir / FString::Printf(TEXT("%s_LOD%d.fbx"), *Name, Lod);
			if (USkeletalMeshEditorSubsystem::ImportLOD(Mesh, Lod, LodFbx) != Lod)
			{
				UE_LOG(LogSuitArt, Warning, TEXT("%s: level of detail %d did not import"), *Name, Lod);
				break;
			}
		}
		for (int32 Lod = 0; Lod < Mesh->GetLODNum() && Lod < static_cast<int32>(UE_ARRAY_COUNT(SuitArtScreen)); ++Lod)
		{
			if (FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(Lod))
			{
				Info->ScreenSize.Default = SuitArtScreen[Lod];
			}
		}
		UTexture2D* Sheets[SuitArtSheetCount] = {};
		bool bSheets = true;
		for (int32 i = 0; i < SuitArtSheetCount; ++i)
		{
			const FString Sheet = TEXT("T_") + Name + TEXT("_") + SuitArtSheets[i].Name;
			const FString File = Dir / (Sheet + TEXT(".png"));
			const bool bNoGlow = FCString::Strcmp(SuitArtSheets[i].Name, TEXT("Emissive")) == 0 && !FPaths::FileExists(File);
			Sheets[i] = bNoGlow ? SuitArtNoGlow() : SuitArtTexture(File, Sheet, SuitArtSheets[i]);
			bSheets &= Sheets[i] != nullptr;
		}
		Master = !Master && bSheets ? SuitArtMaterial(Tools, Sheets, CloseUps) : Master;
		if (!bSheets || !Master)
		{
			UE_LOG(LogSuitArt, Error, TEXT("%s: no material"), *Name);
			continue;
		}
		auto* Parent = NewObject<UMaterialInstanceConstantFactoryNew>();
		Parent->InitialParent = Master;
		auto* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(TEXT("MI_Suit_") + Name, MakeHumanSuitFolder, UMaterialInstanceConstant::StaticClass(), Parent));
		if (!Instance)
		{
			continue;
		}
		for (int32 i = 0; i < SuitArtSheetCount; ++i)
		{
			Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(SuitArtSheets[i].Name), Sheets[i]);
		}
		const float Metres = SuitArtMetres(Mesh);
		if (Metres <= 0.0f)
		{
			UE_LOG(LogSuitArt, Error, TEXT("%s: cannot measure its paint sheet"), *Name);
			continue;
		}
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Metres")), Metres);
		Instance->PostEditChange();
		for (FSkeletalMaterial& Slot : Mesh->GetMaterials())
		{
			Slot.MaterialInterface = Instance;
		}
		Mesh->PostEditChange();
		if (SuitArtSave(Instance) && SuitArtSave(Mesh))
		{
			++Made;
			UE_LOG(LogSuitArt, Display, TEXT("%s: %d levels of detail, %d morphs"), *Name, Mesh->GetLODNum(), Mesh->GetMorphTargets().Num());
		}
	}
	UE_LOG(LogSuitArt, Display, TEXT("%d of %d suit pieces made"), Made, Names.Num());
	return Made == Names.Num() ? 0 : 1;
}
