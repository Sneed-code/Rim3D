#include "KinArtCommandlet.h"

#include "AssetImportTask.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Animation/MorphTarget.h"
#include "Animation/Skeleton.h"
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
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTwoSidedSign.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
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

DEFINE_LOG_CATEGORY_STATIC(LogKinArt, Log, All);

namespace
{
	/** How large on the screen each level of detail is used from (1 = the whole height): full locks only close up. */
	constexpr float KinArtScreen[] = {1.0f, 0.60f, 0.28f, 0.11f};
	const TCHAR* const KinArtBodies[] = {TEXT("CreatorFemale"), TEXT("CreatorMale")};

	bool KinArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	/** A sheet of masks: linear, all four channels its own. */
	UTexture2D* KinArtTexture(const FString& File, const FString& Name, float KeepCoverage)
	{
		FImage Image;
		TArray64<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogKinArt, Error, TEXT("No picture %s"), *File);
			return nullptr;
		}
		Image.GammaSpace = EGammaSpace::Linear;
		UPackage* Package = CreatePackage(*(FString(KinFolder) / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = false;
		Texture->VirtualTextureStreaming = false;  // read as plain textures by the skin's custom nodes
		Texture->CompressionSettings = TC_BC7;
		Texture->LODGroup = TEXTUREGROUP_Character;
		if (KeepCoverage > 0.0f)
		{
			// The strands keep their width further off instead of wasting away.
			Texture->bDoScaleMipsForAlphaCoverage = true;
			Texture->AlphaCoverageThresholds = FVector4(KeepCoverage, 0.0, 0.0, 0.0);
		}
		Texture->PostEditChange();
		return KinArtSave(Texture) ? Texture : nullptr;
	}

	UMaterial* KinArtMaterial(IAssetTools& Tools, const TCHAR* Name)
	{
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, KinFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (Material)
		{
			bool bRecompile = false;
			UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
			UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
			Material->BlendMode = BLEND_Masked;
			Material->OpacityMaskClipValue = 0.5f;
		}
		return Material;
	}

	UMaterialExpression* KinArtUV(UMaterial* Material, int32 Channel, int32 Y)
	{
		auto* Node = HarpyMaterials::Make<UMaterialExpressionTextureCoordinate>(Material, -1400, Y);
		Node->CoordinateIndex = Channel;
		return Node;
	}

	/** Shown (1) or not, by where the piece is: UV2's X is what it is, plus ten times its place (tools/kin/build_parts.py). */
	UMaterialExpression* KinArtShown(UMaterial* Material, UMaterialExpression* What)
	{
		auto* Show = HarpyMaterials::Make<UMaterialExpressionVectorParameter>(Material, -1400, 900);
		Show->ParameterName = TEXT("KinShow");  // head, tail, hands, feet
		Show->DefaultValue = FLinearColor::White;
		return HarpyMaterials::Custom(Material, TEXT("KinShown"), TEXT(
			"int place = (int)floor((What.x + 0.5) / 10.0);\n"
			"return place == 1 ? Show.x : place == 2 ? Show.y : place == 3 ? Show.z : place == 4 ? Hands : 1.0;"),
			CMOT_Float1, -900, 900, {{TEXT("What"), What}, {TEXT("Show"), Show}, {TEXT("Hands"), Show, 4}});
	}

	/** Everything on the parts that is not a lock: the backs of the ears, their feet on the skull and the tail's skin in the coat's
	 *  colours and hairs, the ears' inside in the bare skin's, horn, teeth, tongue and whiskers. */
	UMaterial* KinArtSolid(IAssetTools& Tools, UTexture2D* Hairs, UTexture2D* Web)
	{
		using namespace HarpyMaterials;
		UMaterial* Material = KinArtMaterial(Tools, KinSolidName);
		if (!Material)
		{
			return nullptr;
		}
		UMaterialExpression* What = KinArtUV(Material, 2, 0);
		UMaterialExpression* Strand = KinArtUV(Material, 0, -100);
		UMaterialExpression* Vertex = Make<UMaterialExpressionVertexColor>(Material, -1400, 100);
		UMaterialExpression* Wet = Number(Material, TEXT("Wetness"), 12, -1400, 200);
		UMaterialExpression* Scales = KinMaterials::Setting(Material, TEXT("KinScales"), 0.0f, -1400, 250);
		// The coat's hairs or scales, as on the skin (KinMaterials.h); build_parts.py lays UV0 out in repeats of this picture.
		auto* Hair = Make<UMaterialExpressionTextureSampleParameter2D>(Material, -1400, -300);
		Hair->ParameterName = TEXT("Hairs");
		Hair->Texture = Hairs;
		Hair->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Hairs);
		// A frill's thin skin (kind 9), laid out from one spine to the next.
		auto* Thin = Make<UMaterialExpressionTextureSampleParameter2D>(Material, -1400, -500);
		Thin->ParameterName = TEXT("Web");
		Thin->Texture = Web;
		Thin->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Web);
		Connect(Custom(Material, TEXT("KinSolidColour"), FString(KinMaterials::CoatCode) + FString(NoiseCode) + TEXT(
			"float kind = fmod(What.x + 0.5, 10.0); float3 c;\n"
			"float4 m = float4(Vert, Dark);\n"
			"float n = H.n(Rest * 3.0) * 0.6 + H.n(Rest * 9.0) * 0.4;\n"
			"float3 coat = lerp(K.colour(m, Hair.r, Guard, Amount, Base, Spot, Fill, Light, Mark), Tip, K.tip(m)) * (Scales > 0.5 ? Hair.b / 0.62 * (0.80 + 0.40 * Hair.r) : (0.36 + 1.05 * Hair.g) * (0.80 + 0.40 * Hair.r) * (0.72 + 0.56 * Hair.b));\n"
			"if (kind < 1.0) c = coat;\n"
			"else if (kind < 2.0) c = lerp(coat, (Skin * 1.5 + float3(0.03, 0.012, 0.01)) * lerp(0.75, 1.1, n), smoothstep(0.3, 0.7, What.y)) * lerp(1.0, 0.015, pow(saturate(What.y - 1.0), 1.5));\n"
			"else if (kind < 3.0) c = lerp(float3(0.075, 0.058, 0.046), float3(0.022, 0.018, 0.016), smoothstep(0.1, 0.8, What.y)) * lerp(0.7, 1.2, n);\n"
			"else if (kind < 4.0) c = Vert * lerp(0.8, 1.05, n);\n"
			"else if (kind < 5.0) c = float3(0.62, 0.60, 0.56);\n"
			// Horn: the colour of the scales it stands on, darker to its tip.
			// Webbed skin: the scales' own hue, brighter, with a little of their second colour; darker at its edge and along the veins.
			"else if (kind >= 9.0) { float3 thin = lerp(Base * 1.5, Fill, 0.3); c = lerp(K.colour(m, 0.5, Guard, Amount, Base, Spot, Fill, Light, Mark), thin, 0.55); c = lerp(c, Spot, 0.55 * smoothstep(0.80, 1.0, What.y)); c = lerp(c, thin * float3(0.26, 0.085, 0.07), 0.85 * Web.r) * (0.28 + 1.30 * Web.b); }\n"
			"else if (kind >= 8.0) c = K.colour(m, 0.5, Guard, Amount, Base, Spot, Fill, Light, Mark) * lerp(0.92, 0.30, What.y) * lerp(0.8, 1.1, n);\n"
			// The tongue: small buds, paler than what lies between them, blotched and wet.
			"else { float2 q = Skinny * float2(19.0, 135.0); float2 b = frac(q + float2(0.5 * fmod(floor(q.y), 2.0), 0.0)) - 0.5; c = Vert * lerp(0.95, 1.07, smoothstep(0.45, 0.15, length(b))) * lerp(0.70, 1.14, n); }\n"
			"return c * (kind < 2.0 ? lerp(1.0, 0.6, saturate(Wet)) : 1.0);"),
			CMOT_Float3, -500, 0, {{TEXT("What"), What}, {TEXT("Hair"), Hair}, {TEXT("Web"), Thin}, {TEXT("Skinny"), Strand}, {TEXT("Vert"), Vertex}, {TEXT("Dark"), Vertex, 4}, {TEXT("Rest"), RestPosition(Material, -1400, 1000)}, {TEXT("Wet"), Wet},
				{TEXT("Scales"), Scales}, {TEXT("Guard"), KinMaterials::Setting(Material, TEXT("KinGuardHairs"), 0.0f, -1400, 300)}, {TEXT("Amount"), KinMaterials::Tone(Material, TEXT("KinAmount"), -1400, 350)},
				{TEXT("Base"), KinMaterials::Tone(Material, TEXT("KinBase"), -1400, 400)}, {TEXT("Spot"), KinMaterials::Tone(Material, TEXT("KinSpot"), -1400, 450)},
				{TEXT("Fill"), KinMaterials::Tone(Material, TEXT("KinFill"), -1400, 500)}, {TEXT("Light"), KinMaterials::Tone(Material, TEXT("KinLight"), -1400, 550)},
				{TEXT("Mark"), KinMaterials::Tone(Material, TEXT("KinMark"), -1400, 600)}, {TEXT("Tip"), KinMaterials::Tone(Material, TEXT("KinTip"), -1400, 625)}, {TEXT("Skin"), KinMaterials::Tone(Material, TEXT("KinSkin"), -1400, 650)}}), MP_BaseColor);
		Connect(Custom(Material, TEXT("KinSolidRough"), TEXT(
			"float kind = fmod(What.x + 0.5, 10.0); return kind < 1.0 ? (Scales > 0.5 ? 0.45 : 0.65) : kind < 2.0 ? 0.55 : kind < 3.0 ? 0.32 : kind < 4.0 ? 0.20 : kind < 5.0 || kind >= 8.0 ? 0.45 : 0.27;"),
			CMOT_Float1, -500, 300, {{TEXT("What"), What}, {TEXT("Scales"), Scales}}), MP_Roughness);
		// The coat's hairs and the tongue's buds as a bump, gone once they are smaller than a pixel (the same slope as KinSkinNormal).
		auto* Seen = Make<UMaterialExpressionWorldPosition>(Material, -900, 1200);
		Seen->WorldPositionShaderOffset = WPT_CameraRelative;
		Connect(Custom(Material, TEXT("KinSolidNormal"), TEXT(
			"float kind = fmod(What.x + 0.5, 10.0); float furry = kind < 1.0 ? 1.0 : kind < 2.0 ? 1.0 - smoothstep(0.3, 0.7, What.y) : 0.0; float bud = kind < 7.0 || kind >= 8.0 ? 0.0 : 1.0; float web = kind >= 9.0 ? 1.0 : 0.0;\n"
			"float2 q = Skinny * float2(19.0, 135.0); float2 b = frac(q + float2(0.5 * fmod(floor(q.y), 2.0), 0.0)) - 0.5;\n"
			"float3 px = ddx(P); float3 py = ddy(P); float h = furry * (Scales > 0.5 ? Hair.g * 0.2 : (Hair.g * 0.7 + Hair.b * 0.3) * 0.09) + bud * (0.006 + 0.010 * frac(sin(dot(floor(q), float2(12.99, 78.23))) * 43758.5)) * smoothstep(0.48, 0.12, length(b)) + web * Web.g * 0.06; float hx = ddx(h); float hy = ddy(h);\n"
			"float3 n = normalize(N); float3 rx = cross(py, n); float3 ry = cross(n, px); float det = dot(px, rx);\n"
			"float3 slope = sign(det) * (hx * rx + hy * ry) / max(abs(det), 1e-6);\n"
			"float3 t = mul(Parameters.TangentToWorld, -slope) * saturate(1.0 - (bud > 0.5 ? 25.0 : Scales > 0.5 ? 2.5 : 6.0) * max(length(px), length(py))) * max(max(furry, bud), web);\n"
			"return normalize(float3(clamp(t.xy, -0.8, 0.8), 1.0));"),
			CMOT_Float3, -500, 1200, {{TEXT("What"), What}, {TEXT("Scales"), Scales}, {TEXT("Hair"), Hair}, {TEXT("Web"), Thin}, {TEXT("Skinny"), Strand}, {TEXT("P"), Seen}, {TEXT("N"), Make<UMaterialExpressionVertexNormalWS>(Material, -900, 1300)}}), MP_Normal);
		// Light from behind shows through the web where it is thin, warmer than its skin; nothing else lets any through.
		Material->SetShadingModel(MSM_TwoSidedFoliage);
		Connect(Custom(Material, TEXT("KinSolidThrough"), TEXT(
			"return fmod(What.x + 0.5, 10.0) >= 9.0 ? lerp(lerp(Base * 1.5, Fill, 0.3), float3(0.80, 0.26, 0.10), 0.20) * saturate(0.95 - 0.70 * Web.b) * lerp(1.0, 0.45, Web.r) : float3(0.0, 0.0, 0.0);"),
			CMOT_Float3, -500, 700, {{TEXT("What"), What}, {TEXT("Web"), Thin}, {TEXT("Fill"), KinMaterials::Tone(Material, TEXT("KinFill"), -1400, 700)}, {TEXT("Base"), KinMaterials::Tone(Material, TEXT("KinBase"), -1400, 750)}}), MP_SubsurfaceColor);
		Connect(KinArtShown(Material, What), MP_OpacityMask);
		Material->TwoSided = true;  // a whisker is one strip, an ear one sheet at a distance
		GrownMaterials::AddGore(Material, nullptr);
		Material->PostEditChange();
		return KinArtSave(Material) ? Material : nullptr;
	}

	/** The locks: strands cut from a strip, each in the coat's colour at its root, darker where they leave the coat. */
	UMaterial* KinArtFur(IAssetTools& Tools, UTexture2D* Strands)
	{
		using namespace HarpyMaterials;
		UMaterial* Material = KinArtMaterial(Tools, KinFurName);
		if (!Material)
		{
			return nullptr;
		}
		Material->TwoSided = true;
		UMaterialExpression* What = KinArtUV(Material, 2, 0);
		UMaterialExpression* Root = KinArtUV(Material, 1, 50);
		UMaterialExpression* Vertex = Make<UMaterialExpressionVertexColor>(Material, -1400, 100);
		UMaterialExpression* Wet = Number(Material, TEXT("Wetness"), 12, -1400, 200);
		auto* Strand = Make<UMaterialExpressionTextureSampleParameter2D>(Material, -1400, -300);
		Strand->ParameterName = TEXT("Strands");
		Strand->Texture = Strands;
		Strand->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Strands);
		auto* Colour = Custom(Material, TEXT("KinLockColour"), FString(KinMaterials::CoatCode) + TEXT(
			"float kind = fmod(What.x + 0.5, 10.0); float own = frac(Hair.g + frac(dot(Root, float2(127.1, 311.7))));\n"
			"float3 c = lerp(K.colour(float4(Vert, Dark), own, Guard, Amount, Base, Spot, Fill, Light, Mark), Tip, K.tip(float4(Vert, Dark)));\n"
			"c = kind >= 6.0 ? Light : c;\n"
			"c *= (0.62 + 0.45 * What.y) * (0.76 + 0.42 * Hair.g);\n"
			"return c * lerp(1.0, 0.55, saturate(Wet));"),
			CMOT_Float3, -700, 0, {{TEXT("What"), What}, {TEXT("Root"), Root}, {TEXT("Vert"), Vertex}, {TEXT("Dark"), Vertex, 4}, {TEXT("Hair"), Strand}, {TEXT("Wet"), Wet},
				{TEXT("Guard"), KinMaterials::Setting(Material, TEXT("KinGuardHairs"), 0.0f, -1400, 300)}, {TEXT("Amount"), KinMaterials::Tone(Material, TEXT("KinAmount"), -1400, 350)},
				{TEXT("Base"), KinMaterials::Tone(Material, TEXT("KinBase"), -1400, 400)}, {TEXT("Spot"), KinMaterials::Tone(Material, TEXT("KinSpot"), -1400, 450)},
				{TEXT("Fill"), KinMaterials::Tone(Material, TEXT("KinFill"), -1400, 500)}, {TEXT("Light"), KinMaterials::Tone(Material, TEXT("KinLight"), -1400, 550)},
				{TEXT("Mark"), KinMaterials::Tone(Material, TEXT("KinMark"), -1400, 600)}, {TEXT("Tip"), KinMaterials::Tone(Material, TEXT("KinTip"), -1400, 625)}});
		Connect(Colour, MP_BaseColor);
		Connect(Custom(Material, TEXT("KinLockRough"), TEXT("return lerp(0.62, 0.40, saturate(Wet));"), CMOT_Float1, -500, 300, {{TEXT("Wet"), Wet}}), MP_Roughness);
		// Both sides of a strip are lit as the coat it stands on: its corners carry the skin's own normal.
		Connect(Custom(Material, TEXT("KinLockNormal"), TEXT("return float3(0.0, 0.0, Side);"), CMOT_Float3, -500, 400, {{TEXT("Side"), Make<UMaterialExpressionTwoSidedSign>(Material, -900, 400)}}), MP_Normal);
		// Under clothes a lock goes with the skin it grows from: the body's own cover sheet, read at the root.
		auto* Cover = KinMaterials::Sheet(Material, TEXT("GarmentCover"), -1400, 700);
		UMaterialExpression* Low = Number(Material, TEXT("GarmentBitsLow"), MakeHumanCoverLowIndex, -1400, 750);
		UMaterialExpression* High = Number(Material, TEXT("GarmentBitsHigh"), MakeHumanCoverHighIndex, -1400, 800);
		Connect(Custom(Material, TEXT("KinLockMask"), TEXT(
			"if (Shown < 0.5) return 0.0;\n"
			"uint worn = (uint)round(Low) | ((uint)round(High) << 16);\n"
			"uint2 size; Cover.GetDimensions(size.x, size.y);\n"
			"if (worn != 0 && Root.x > 0.001 && size.x > 63)\n"
			"{\n"
			"  uint4 b = (uint4)round(Cover.Load(int3(clamp(int2(frac(Root) * float2(size)), int2(0, 0), int2(size) - 1), 0)) * 255.0);\n"
			"  if (((b.r | (b.g << 8) | (b.b << 16) | (b.a << 24)) & worn) != 0) return 0.0;\n"
			"}\n"
			"return Hair.r > 0.35 ? 1.0 : 0.0;"),
			CMOT_Float1, -500, 600, {{TEXT("Shown"), KinArtShown(Material, What)}, {TEXT("Low"), Low}, {TEXT("High"), High}, {TEXT("Cover"), Cover}, {TEXT("Root"), Root}, {TEXT("Hair"), Strand}}), MP_OpacityMask);
		GrownMaterials::AddGore(Material, Root);
		Material->PostEditChange();
		return KinArtSave(Material) ? Material : nullptr;
	}

	USkeletalMesh* KinArtImport(IAssetTools& Tools, const FString& Fbx, const FString& Name, USkeleton* Skeleton)
	{
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = Fbx;
		Task->DestinationPath = KinFolder;
		Task->DestinationName = Name;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		// As the MakeHuman garments (MakeHumanArtCommandlet.cpp), on the body's own skeleton so they follow its pose.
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

UKinArtCommandlet::UKinArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UKinArtCommandlet::Main(const FString& Params)
{
	const FString Raw = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/raw/kin"));
	const FString Made = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Kin"));
	if (!FPaths::FileExists(Made / TEXT("KinStrands.png")))
	{
		UE_LOG(LogKinArt, Error, TEXT("No KinStrands.png in %s (the kin-parts step makes it, docs/design/kin.md)"), *Made);
		return 1;
	}
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(KinFolder), false, true);
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().ScanPathsSynchronous({KinFolder}, true);
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	UTexture2D* Strands = KinArtTexture(Made / TEXT("KinStrands.png"), KinStrandsName, 0.35f);
	UTexture2D* Hairs = KinArtTexture(Made / TEXT("KinHairs.png"), KinHairsName, 0.0f);
	bool bGood = Hairs != nullptr;
	bGood &= KinArtTexture(Made / TEXT("KinScales.png"), KinScaleTileName, 0.0f) != nullptr;
	UTexture2D* Web = KinArtTexture(Raw / KinWebName + TEXT(".png"), KinWebName, 0.0f);
	UMaterial* Solid = Hairs && Web ? KinArtSolid(Tools, Hairs, Web) : nullptr;
	UMaterial* Fur = Strands ? KinArtFur(Tools, Strands) : nullptr;
	if (!Solid || !Fur)
	{
		UE_LOG(LogKinArt, Error, TEXT("The kin's materials did not come out"));
		return 1;
	}
	int32 Count = 0;
	for (int32 Kin = 1; Kin < KinCount; ++Kin)
	{
		bGood &= KinArtTexture(Raw / KinCoatName(Kin) + TEXT(".png"), KinCoatName(Kin), 0.0f) != nullptr;
		for (const TCHAR* Base : KinArtBodies)
		{
			const FString Name = KinPartsName(Kin, Base);
			// A furred woman's coat comes from the kin-bare step: her groin is bare, as a man's is (tools/kin/bare_skin.py).
			const bool bBared = !Kins[Kin].bScales && FCString::Strcmp(Base, TEXT("CreatorFemale")) == 0;
			bGood &= KinArtTexture((bBared ? Made : Raw) / KinFurMapName(Kin, Base) + TEXT(".png"), KinFurMapName(Kin, Base), 0.0f) != nullptr;
			if (Kins[Kin].bScales)
			{
				bGood &= KinArtTexture(Raw / KinScalesName(Kin, Base) + TEXT(".png"), KinScalesName(Kin, Base), 0.0f) != nullptr;
			}
			const USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanMeshName(Base)), nullptr, LOAD_NoWarn | LOAD_Quiet);
			const FString Stem = Made / FString::Printf(TEXT("KinParts_%s_%s"), Kins[Kin].File, Base);
			USkeletalMesh* Mesh = Body && Body->GetSkeleton() ? KinArtImport(Tools, Stem + TEXT(".fbx"), Name, const_cast<USkeleton*>(Body->GetSkeleton())) : nullptr;
			if (!Mesh)
			{
				UE_LOG(LogKinArt, Error, TEXT("%s: no mesh from %s.fbx (body %d)"), *Name, *Stem, Body != nullptr);
				bGood = false;
				continue;
			}
			for (int32 Lod = 1; Lod < static_cast<int32>(UE_ARRAY_COUNT(KinArtScreen)); ++Lod)
			{
				if (USkeletalMeshEditorSubsystem::ImportLOD(Mesh, Lod, FString::Printf(TEXT("%s_LOD%d.fbx"), *Stem, Lod)) != Lod)
				{
					UE_LOG(LogKinArt, Error, TEXT("%s: level of detail %d did not import"), *Name, Lod);
					bGood = false;
					break;
				}
			}
			for (int32 Lod = 0; Lod < Mesh->GetLODNum() && Lod < static_cast<int32>(UE_ARRAY_COUNT(KinArtScreen)); ++Lod)
			{
				if (FSkeletalMeshLODInfo* Info = Mesh->GetLODInfo(Lod))
				{
					Info->ScreenSize.Default = KinArtScreen[Lod];
				}
			}
			for (FSkeletalMaterial& Slot : Mesh->GetMaterials())
			{
				Slot.MaterialInterface = Slot.MaterialSlotName.ToString().Contains(TEXT("Fur")) ? Fur : Solid;
			}
			Mesh->PostEditChange();
			bGood &= KinArtSave(Mesh);
			// The head's face units have to be on the body, or the animal's face would not move.
			const bool bShaped = Body->FindMorphTarget(*FString::Printf(TEXT("Kin%sHead"), Kins[Kin].Name)) != nullptr
				&& Body->FindMorphTarget(*FString::Printf(TEXT("Kin%s_jawOpen"), Kins[Kin].Name)) != nullptr;
			if (!bShaped)
			{
				UE_LOG(LogKinArt, Error, TEXT("%s: the body %s has no such head (creator-bodies ran without assets/raw/kin)"), *Name, Base);
				bGood = false;
			}
			UE_LOG(LogKinArt, Display, TEXT("%s: %d levels of detail, %d shapes"), *Name, Mesh->GetLODNum(), Mesh->GetMorphTargets().Num());
			++Count;
		}
	}
	UE_LOG(LogKinArt, Display, TEXT("Kin: %d meshes, %s"), Count, bGood ? TEXT("done") : TEXT("with problems"));
	return bGood ? 0 : 1;
}
