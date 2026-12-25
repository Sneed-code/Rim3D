#include "HarpyArtCommandlet.h"

#include "Animation/AnimSequence.h"
#include "Animation/MorphTarget.h"
#include "Animation/Skeleton.h"
#include "AnimationRuntime.h"
#include "AssetImportTask.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/Texture2D.h"
#include "Factories/FbxAnimSequenceImportData.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxSkeletalMeshImportData.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "GrownMaterials.h"
#include "HarpyArt.h"
#include "HarpyMaterials.h"
#include "IAssetTools.h"
#include "ImageUtils.h"
#include "MakeHumanArt.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "Rendering/SkeletalMeshLODModel.h"
#include "Rendering/SkeletalMeshModel.h"
#include "SkeletalMeshEditorSubsystem.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "WingWoundShader.h"

DEFINE_LOG_CATEGORY_STATIC(LogHarpyArt, Log, All);

namespace
{
	/** How large on the screen each level of detail of the wings is used from (1 = the whole height). */
	constexpr float HarpyArtScreen[] = {1.0f, 0.55f, 0.25f, 0.10f};
	/** Where the wings' middle is on the back: this far from the chest joint up to the neck's, behind the skin there (cm). */
	constexpr double HarpyArtSeatHeight = 0.655;
	constexpr double HarpyArtSeatBehind = 1.36;
	constexpr double HarpyArtSeatApart = 5.5;
	constexpr int32 HarpyArtSeatPoints = 24;  // of the skin on each side, whose moves the wings follow

	const TCHAR* const HarpyArtRawName = TEXT("HarpyWings");
	/** The bodies wings sit on: harpies and the Buteos are women, the Serpentrix are both. */
	const TCHAR* const HarpyArtBodies[] = {TEXT("CreatorFemale"), TEXT("CreatorFemaleMH"), TEXT("CreatorMale"), TEXT("CreatorMaleMH")};

	bool HarpyArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	UTexture2D* HarpyArtTexture(const FString& Folder, const TCHAR* Name, bool bNormal, bool bCutout)
	{
		FImage Image;
		TArray64<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *(Folder / Name + TEXT(".png"))) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogHarpyArt, Error, TEXT("No picture %s in %s"), Name, *Folder);
			return nullptr;
		}
		Image.GammaSpace = EGammaSpace::Linear;
		UPackage* Package = CreatePackage(*(FString(HarpyFolder) / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = false;
		Texture->CompressionSettings = bNormal ? TC_Normalmap : (bCutout ? TC_BC7 : TC_Masks);
		Texture->bFlipGreenChannel = bNormal;  // baked the OpenGL way
		Texture->LODGroup = bNormal ? TEXTUREGROUP_CharacterNormalMap : TEXTUREGROUP_Character;
		if (bCutout)
		{
			// The feathers keep their width further off instead of wasting away.
			Texture->bDoScaleMipsForAlphaCoverage = true;
			Texture->AlphaCoverageThresholds = FVector4(0.0, 0.0, 0.0, 0.4);
		}
		Texture->PostEditChange();
		return HarpyArtSave(Texture) ? Texture : nullptr;
	}

	UMaterial* HarpyArtMaterial(IAssetTools& Tools, const TCHAR* Name)
	{
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, HarpyFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (Material)
		{
			bool bRecompile = false;
			UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
			UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		}
		return Material;
	}

	UMaterialExpressionTextureSampleParameter2D* HarpyArtSample(UMaterial* Material, const TCHAR* Name, UTexture2D* Texture, int32 Y)
	{
		auto* Node = HarpyMaterials::Make<UMaterialExpressionTextureSampleParameter2D>(Material, -900, Y);
		Node->ParameterName = Name;
		Node->Texture = Texture;
		Node->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Texture);
		return Node;
	}

	/** How hurt the wing at this pixel is (HarpyWingHurtIndex), and the pawn's own number for it. */
	UMaterialExpression* HarpyArtHurt(UMaterial* Material, UMaterialExpression* Rest)
	{
		using namespace HarpyMaterials;
		return Custom(Material, TEXT("WingHurt"), TEXT("return Rest.x > 0.0 ? float2(Up, Seed) : float2(Down, Seed + 31.0);"), CMOT_Float2, -1300, 1300,
			{{TEXT("Rest"), Rest}, {TEXT("Up"), Number(Material, TEXT("WingHurtUp"), HarpyWingHurtIndex, -1700, 1200)},
				{TEXT("Down"), Number(Material, TEXT("WingHurtDown"), HarpyWingHurtIndex + 1, -1700, 1300)},
				{TEXT("Seed"), Number(Material, TEXT("WingHurtSeed"), HarpyWingHurtSeedIndex, -1700, 1400)}});
	}

	/** Blood run down the scales or skin of a hurt wing's arm. */
	UMaterialExpression* HarpyArtArmBlood(UMaterial* Material, UMaterialExpression* Base, UMaterialExpression* Rest)
	{
		using namespace HarpyMaterials;
		return Custom(Material, TEXT("WingArmBlood"), FString(NoiseCode) + TEXT(
			"float n = H.n(Rest * 0.11 + Hurt.y) * 0.6 + H.n(Rest * 0.5) * 0.3 + H.n(Rest * 2.4) * 0.1;\n"
			"return lerp(Base, float3(0.13, 0.007, 0.006) * (0.6 + 0.9 * H.n(Rest * 1.1)), 0.9 * smoothstep(0.80 - 0.40 * Hurt.x, 0.86 - 0.40 * Hurt.x, n));"),
			CMOT_Float3, -200, -600, {{TEXT("Base"), Base}, {TEXT("Rest"), Rest}, {TEXT("Hurt"), HarpyArtHurt(Material, Rest)}});
	}

	bool HarpyArtFinish(UMaterial* Material)
	{
		GrownMaterials::AddGore(Material, nullptr);
		Material->PostEditChange();
		return HarpyArtSave(Material);
	}

	/** The legs' scales: the colour is the pawn's, the sheet only has each scale's tone, the relief and the sole. */
	bool HarpyArtScales(IAssetTools& Tools, const FString& Folder)
	{
		using namespace HarpyMaterials;
		UTexture2D* Sheet = HarpyArtTexture(Folder, TEXT("T_HarpyLeg_D"), false, false);
		UTexture2D* Bumps = HarpyArtTexture(Folder, TEXT("T_HarpyLeg_N"), true, false);
		UMaterial* Material = Sheet && Bumps ? HarpyArtMaterial(Tools, HarpyScaleName) : nullptr;
		if (!Material)
		{
			return false;
		}
		UMaterialExpression* Data = HarpyArtSample(Material, TEXT("Data"), Sheet, -300);
		UMaterialEditingLibrary::ConnectMaterialProperty(HarpyArtSample(Material, TEXT("Normal"), Bumps, 0), TEXT("RGB"), MP_Normal);
		UMaterialExpression* Rest = RestPosition(Material, -1400, 300);
		UMaterialExpression* Line = Number(Material, TEXT("HarpyLine"), HarpyWornLineIndex, -900, 400);
		UMaterialExpression* Scales = Colour(Material, TEXT("HarpyScaleColour"), HarpyLegScaleIndex, -900, -500);
		UMaterialExpression* Wet = Number(Material, TEXT("Wetness"), 12, -900, 500);
		Connect(Custom(Material, TEXT("HarpyScaleColours"), FString(NoiseCode) + TEXT(
			"float3 c = Scales * (Data.r < 0.55 ? lerp(0.62, 1.0, Data.r / 0.55) : lerp(1.0, 1.5, (Data.r - 0.55) / 0.45));\n"
			"c = lerp(c, Scales * 0.25, 1.0 - smoothstep(0.05, 0.45, Data.g));\n"                             // the gaps between the scales
			"c = lerp(c, Scales * 2.3 + 0.03, 0.55 * smoothstep(0.72, 1.0, Data.g));\n"                      // their worn tops
			"c *= lerp(1.0, lerp(float3(0.35, 0.30, 0.30), 1.0, smoothstep(0.3, 0.7, H.n(Rest * 0.6) * 0.6 + H.n(Rest * 1.9) * 0.4)), 0.5);\n"
			"c *= lerp(1.0, lerp(float3(0.50, 0.42, 0.40), 1.0, smoothstep(0.35, 0.65, H.n(Rest * 0.14))), 0.6);\n"
			"c = lerp(c, lerp(c, float3(0.30, 0.17, 0.13), 0.45), Data.b);\n"                                // paler soles
			"return c * lerp(1.0, 0.75, saturate(Wet));"),
			CMOT_Float3, -400, -400, {{TEXT("Data"), Data}, {TEXT("Rest"), Rest}, {TEXT("Scales"), Scales}, {TEXT("Wet"), Wet}}), MP_BaseColor);
		Connect(Custom(Material, TEXT("HarpyScaleRough"), FString(NoiseCode) + TEXT("float r = lerp(0.34, 0.58, smoothstep(0.3, 0.7, H.n(Rest * 2.2))); return lerp(r, min(r, 0.2), saturate(Wet));"),
			CMOT_Float1, -400, -100, {{TEXT("Rest"), Rest}, {TEXT("Wet"), Wet}}), MP_Roughness);
		// Made to just under the knee: above the pawn's own line it sinks into the skin and ends in a ragged edge.
		Connect(Custom(Material, TEXT("HarpyScaleEdge"), FString(NoiseCode) + TEXT("return Rest.z < Line + 0.5 + 4.0 * H.n(float3(Rest.xy * 0.9, Rest.z * 0.25)) ? 1.0 : 0.0;"),
			CMOT_Float1, -400, 200, {{TEXT("Rest"), Rest}, {TEXT("Line"), Line}}), MP_OpacityMask);
		Connect(Custom(Material, TEXT("HarpyScaleSink"), TEXT("return -Normal * (1.8 * smoothstep(Line - 1.5, Line + 4.5, Rest.z));"), CMOT_Float3, -400, 500,
			{{TEXT("Normal"), Make<UMaterialExpressionVertexNormalWS>(Material, -900, 600)}, {TEXT("Rest"), Make<UMaterialExpressionPreSkinnedPosition>(Material, -900, 700)}, {TEXT("Line"), Line}}),
			MP_WorldPositionOffset);
		Material->BlendMode = BLEND_Masked;
		Material->OpacityMaskClipValue = 0.5f;
		return HarpyArtFinish(Material);
	}

	/** The talons: horn, scale-coloured at the root, its sheet's V running from root to tip. */
	bool HarpyArtTalons(IAssetTools& Tools)
	{
		using namespace HarpyMaterials;
		UMaterial* Material = HarpyArtMaterial(Tools, HarpyTalonName);
		if (!Material)
		{
			return false;
		}
		UMaterialExpression* UV = Make<UMaterialExpressionTextureCoordinate>(Material, -900, 0);
		UMaterialExpression* Rest = RestPosition(Material, -1400, 300);
		UMaterialExpression* Horn = Colour(Material, TEXT("HarpyTalonColour"), HarpyLegTalonIndex, -900, -300);
		UMaterialExpression* Scales = Colour(Material, TEXT("HarpyScaleColour"), HarpyLegScaleIndex, -900, -500);
		Connect(Custom(Material, TEXT("HarpyTalonColours"), FString(NoiseCode) + TEXT(
			"float t = saturate(UV.y);\n"
			"float3 c = lerp(Scales * 1.4, Horn, smoothstep(0.10, 0.34, t)) * lerp(1.0, 0.6, saturate((t - 0.34) / 0.66));\n"
			"return c * lerp(1.0, lerp(0.4, 1.6, H.n(float3(Rest.xy * 2.0, Rest.z * 0.7))), 0.6);"),
			CMOT_Float3, -400, -300, {{TEXT("UV"), UV}, {TEXT("Rest"), Rest}, {TEXT("Horn"), Horn}, {TEXT("Scales"), Scales}}), MP_BaseColor);
		Connect(Custom(Material, TEXT("HarpyTalonRough"), FString(NoiseCode) + TEXT("return lerp(0.16, 0.34, H.n(Rest * 1.3));"), CMOT_Float1, -400, 0, {{TEXT("Rest"), Rest}}), MP_Roughness);
		return HarpyArtFinish(Material);
	}

	/** The feathers: the sheet has each barb's lightness, where the vane splits, the shaft and the outline; every colour and
	 *  marking is the pawn's. Vertex colour: R a number per feather, G how far down the wing it is. */
	UMaterial* HarpyArtFeathers(IAssetTools& Tools, const FString& Folder)
	{
		using namespace HarpyMaterials;
		UTexture2D* Sheet = HarpyArtTexture(Folder, TEXT("T_HarpyFeather"), false, true);
		UTexture2D* Bumps = HarpyArtTexture(Folder, TEXT("T_HarpyFeather_N"), true, false);
		UMaterial* Material = Sheet && Bumps ? HarpyArtMaterial(Tools, TEXT("M_HarpyFeather")) : nullptr;
		if (!Material)
		{
			return nullptr;
		}
		Material->TwoSided = true;
		Material->SetShadingModel(MSM_TwoSidedFoliage);
		Material->BlendMode = BLEND_Masked;
		Material->OpacityMaskClipValue = 0.4f;
		UMaterialExpression* UV = Make<UMaterialExpressionTextureCoordinate>(Material, -1300, 0);
		UMaterialExpression* Tex = HarpyArtSample(Material, TEXT("Feather"), Sheet, -300);
		UMaterialEditingLibrary::ConnectMaterialProperty(HarpyArtSample(Material, TEXT("Normal"), Bumps, 0), TEXT("RGB"), MP_Normal);
		UMaterialExpression* Vertex = Make<UMaterialExpressionVertexColor>(Material, -1300, 200);
		UMaterialExpression* Main = Colour(Material, TEXT("FeatherMain"), HarpyWingMainIndex, -1300, -900);
		UMaterialExpression* Tip = Colour(Material, TEXT("FeatherTip"), HarpyWingTipIndex, -1300, -700);
		UMaterialExpression* Mark = Colour(Material, TEXT("FeatherMark"), HarpyWingMarkIndex, -1300, -500);
		UMaterialExpression* Bands = Number(Material, TEXT("FeatherBands"), HarpyWingBandsIndex, -1300, 300);
		UMaterialExpression* Spots = Number(Material, TEXT("FeatherSpots"), HarpyWingSpotsIndex, -1300, 400);
		UMaterialExpression* Fade = Number(Material, TEXT("FeatherFade"), HarpyWingFadeIndex, -1300, 500);
		UMaterialExpression* Gloss = Number(Material, TEXT("FeatherGloss"), HarpyWingGlossIndex, -1300, 600);
		UMaterialExpression* Ragged = Number(Material, TEXT("FeatherRagged"), HarpyWingRaggedIndex, -1300, 700);
		UMaterialExpression* Wet = Number(Material, TEXT("Wetness"), 12, -1300, 800);
		UMaterialExpression* Chevrons = Number(Material, TEXT("FeatherChevrons"), HarpyWingMoreIndex, -1600, 300);
		UMaterialExpression* Edges = Number(Material, TEXT("FeatherEdges"), HarpyWingMoreIndex + 1, -1600, 400);
		UMaterialExpression* Mottle = Number(Material, TEXT("FeatherMottle"), HarpyWingMoreIndex + 2, -1600, 500);
		UMaterialExpression* Eyes = Number(Material, TEXT("FeatherEyes"), HarpyWingMoreIndex + 3, -1600, 600);
		UMaterialExpression* Shoulder = Number(Material, TEXT("FeatherShoulder"), HarpyWingMoreIndex + 4, -1600, 700);
		// x how far out the feather is broken off, y how bloody at its root, z how far (cm) this place is from a gap shot in the wing.
		UMaterialExpression* Rest = RestPosition(Material, -2100, 1300);
		UMaterialExpression* Broken = Custom(Material, TEXT("WingFeatherHurt"), FString(WingWoundCode) + TEXT(
			"return float3(Wound.Feather(Vert.r, Hurt.x, Hurt.y), Wound.Gap(abs(Rest.xy), Vert.r, Hurt.x, Hurt.y));"), CMOT_Float3, -900, 1300,
			{{TEXT("Vert"), Vertex}, {TEXT("Rest"), Rest}, {TEXT("Hurt"), HarpyArtHurt(Material, Rest)}});
		auto* Look = Custom(Material, TEXT("HarpyFeatherColour"), FString(NoiseCode) + TEXT(
			"float v = 1.0 - UV.y; float own = Vert.r;\n"
			"float3 c = lerp(Main, Tip, saturate((Vert.g + (v - 0.5) * 0.25 - 0.15) / 0.85));\n"
			"c = lerp(c, Mark, saturate((v - 0.45) / 0.5) * Fade);\n"
			"if (Bands > 0.5) { float t = frac(v * Bands + own * 0.3); c = lerp(c, Mark, 0.85 * smoothstep(0.52, 0.60, t) * (1.0 - smoothstep(0.90, 0.98, t))); }\n"
			"if (Spots > 0.5)\n"
			"{\n"
			"  float2 p = float2(UV.x * 20.0, v * Spots); float2 cell = floor(p); float d = 9.0;\n"
			"  for (int x = -1; x <= 1; ++x) for (int y = -1; y <= 1; ++y)\n"
			"  {\n"
			"    float3 k = float3(cell + float2(x, y), floor(own * 64.0)); float2 q = cell + float2(x, y) + float2(H.r(k), H.r(k + 19.1));\n"
			"    d = min(d, distance(p, q));\n"
			"  }\n"
			"  c = lerp(c, Mark, 1.0 - smoothstep(0.22, 0.32, d));\n"
			"}\n"
			// The sheet holds eight feathers side by side (tools/harpy/feathers.py). side: how far beside the shaft, in widths of
			// one feather; edge: 0 at the shaft, 1 where the vane ends at this height.
			"float cell = floor(UV.x * 8.0);\n"
			"float side = frac(UV.x * 8.0) - (0.40 + 0.02 * min(cell, 5.0)); float a = abs(side);\n"
			"float edge = a / max(0.42 * sqrt(saturate((0.985 - v) / 0.45)), 0.02);\n"
			"if (Chevrons > 0.5) { float t = frac(v * Chevrons - a * Chevrons * 0.22 + own * 0.3); c = lerp(c, Mark, 0.85 * smoothstep(0.54, 0.62, t) * (1.0 - smoothstep(0.86, 0.94, t))); }\n"
			"if (Mottle > 0.01)\n"
			"{\n"
			"  float along = v - a * 0.12;\n"
			"  c = lerp(c, Mark, Mottle * 0.85 * smoothstep(0.50, 0.62, H.n(float3(UV.x * 40.0, along * 60.0, own * 64.0)) * 0.6 + H.n(float3(UV.x * 110.0, along * 150.0, own * 64.0)) * 0.4));\n"
			"}\n"
			"if (Eyes > 0.01)\n"
			"{\n"
			"  float e = length(float2(side, (v - 0.80) * 6.0));\n"
			"  float3 ring = lerp(Mark, c, smoothstep(0.19, 0.25, e));\n"
			"  ring = lerp(Tip * 1.2, ring, smoothstep(0.12, 0.17, e));\n"
			"  ring = lerp(Mark * 0.5, ring, smoothstep(0.06, 0.10, e));\n"
			"  c = lerp(c, ring, Eyes);\n"
			"}\n"
			"c = lerp(c, Mark, Shoulder * (1.0 - smoothstep(0.20, 0.36, Vert.g + (own - 0.5) * 0.12)));\n"
			"c = lerp(c, Tip * 1.25 + 0.07, Edges * 0.85 * max(smoothstep(0.70, 0.92, edge), smoothstep(0.93, 0.965, v)));\n"
			"float3 tone = own < 0.5 ? lerp(float3(0.62, 0.58, 0.60), 1.0, own * 2.0) : lerp(1.0, float3(1.25, 1.20, 1.20), own * 2.0 - 1.0);\n"
			"c *= lerp(1.0, tone, 0.75);\n"
			"c *= Tex.r < 0.62 ? lerp(0.41, 1.0, saturate((Tex.r - 0.25) / 0.37)) : lerp(1.0, 1.47, (Tex.r - 0.62) / 0.38);\n"
			"c = lerp(c, lerp(Main, float3(0.75, 0.60, 0.50), 0.45), Tex.b * 0.55);\n"
			"c *= lerp(1.0, 0.6, saturate(Wet));\n"
			// Blood runs up a hurt feather from its root, and back from where it was shot off.
			"float b = Broken.y * (1.0 - smoothstep(0.10, 0.62, v + 0.35 * (H.r(float3(floor(UV * float2(9.0, 60.0)), own)) - 0.5)));\n"
			"b = max(b, Broken.x < 1.5 ? smoothstep(Broken.x - 0.30, Broken.x - 0.08, v) : 0.0);\n"
			"b = max(b, 1.0 - smoothstep(1.0, 9.0, Broken.z + 9.0 * (H.r(float3(floor(UV * float2(9.0, 40.0)), own)) - 0.4)));\n"
			"return lerp(c, float3(0.12, 0.006, 0.005) * (0.5 + 0.9 * Tex.r), 0.94 * b);"),
			CMOT_Float3, -500, -400, {{TEXT("UV"), UV}, {TEXT("Vert"), Vertex}, {TEXT("Tex"), Tex}, {TEXT("Main"), Main}, {TEXT("Tip"), Tip}, {TEXT("Mark"), Mark}, {TEXT("Bands"), Bands},
				{TEXT("Spots"), Spots}, {TEXT("Fade"), Fade}, {TEXT("Wet"), Wet}, {TEXT("Broken"), Broken}, {TEXT("Chevrons"), Chevrons}, {TEXT("Edges"), Edges}, {TEXT("Mottle"), Mottle},
				{TEXT("Eyes"), Eyes}, {TEXT("Shoulder"), Shoulder}});
		Connect(Look, MP_BaseColor);
		Connect(Custom(Material, TEXT("HarpyFeatherThrough"), TEXT("return Look * 0.18;"), CMOT_Float3, -200, -200, {{TEXT("Look"), Look}}), MP_SubsurfaceColor);
		Connect(Custom(Material, TEXT("HarpyFeatherShape"), TEXT(
			"float v = 1.0 - UV.y;\n"
			"float end = Broken.x + 0.05 * sin(UV.x * 47.0 + Broken.x * 90.0) + 0.04 * sin(UV.x * 113.0) + (abs(UV.x - 0.5) < 0.03 ? 0.05 : 0.0);\n"
			"return A * (Tex.g > (Broken.y > 0.3 || Broken.z < 3.0 ? max(Ragged, 0.42) : Ragged) && v < end && Broken.z > 1.2 * sin(UV.x * 39.0 + UV.y * 17.0) ? 1.0 : 0.0);"), CMOT_Float1, -500, 100,
			{{TEXT("A"), Tex, 4}, {TEXT("Tex"), Tex}, {TEXT("Ragged"), Ragged}, {TEXT("Broken"), Broken}, {TEXT("UV"), UV}}), MP_OpacityMask);
		Connect(Custom(Material, TEXT("HarpyFeatherRough"), TEXT("float r = 0.62 - 0.3 * Gloss; return lerp(r, min(r, 0.25), saturate(Wet));"), CMOT_Float1, -500, 300,
			{{TEXT("Gloss"), Gloss}, {TEXT("Wet"), Wet}}), MP_Roughness);
		return HarpyArtFinish(Material) ? Material : nullptr;
	}

	/** The skin of the wing's arm, hardly seen between the feathers: their colour, darker. */
	UMaterial* HarpyArtArm(IAssetTools& Tools)
	{
		using namespace HarpyMaterials;
		UMaterial* Material = HarpyArtMaterial(Tools, TEXT("M_HarpyArm"));
		if (!Material)
		{
			return nullptr;
		}
		Connect(HarpyArtArmBlood(Material, Custom(Material, TEXT("HarpyArmColour"), TEXT("return Main * 0.45;"), CMOT_Float3, -400, 0, {{TEXT("Main"), Colour(Material, TEXT("FeatherMain"), HarpyWingMainIndex, -900, 0)}}),
			RestPosition(Material, -1700, 300)), MP_BaseColor);
		Connect(Custom(Material, TEXT("HarpyArmRough"), TEXT("return 0.75;"), CMOT_Float1, -400, 200, {}), MP_Roughness);
		return HarpyArtFinish(Material) ? Material : nullptr;
	}

	/** A tile read off the leather wings' texture places: `Across` and `Down` times over them. */
	UMaterialExpressionTextureSampleParameter2D* HarpyArtTile(UMaterial* Material, const TCHAR* Name, UTexture2D* Texture, float Across, float Down, int32 Y)
	{
		auto* Node = HarpyArtSample(Material, Name, Texture, Y);
		auto* Place = HarpyMaterials::Make<UMaterialExpressionTextureCoordinate>(Material, -1200, Y);
		Place->UTiling = Across;
		Place->VTiling = Down;
		Node->Coordinates.Connect(0, Place);
		return Node;
	}

	/** The Serpentrix's wings (docs/design/serpentrix.md, tools/serpentrix/leather_paint.py): 0 the skin between the fingers, 1 the
	 *  scaled arm and fingers, 2 the claws. The colours are the pawn's, by the same numbers as the feathers': main the scales, tip
	 *  the skin, mark the light that comes through it. */
	bool HarpyArtLeather(IAssetTools& Tools, const FString& Folder, UMaterial* (&Out)[3])
	{
		using namespace HarpyMaterials;
		UTexture2D* Wing = HarpyArtTexture(Folder, TEXT("T_LeatherWing"), false, true);
		UTexture2D* WingBumps = HarpyArtTexture(Folder, TEXT("T_LeatherWing_N"), true, false);
		UTexture2D* Skin = HarpyArtTexture(Folder, TEXT("T_LeatherSkin"), false, false);
		UTexture2D* SkinBumps = HarpyArtTexture(Folder, TEXT("T_LeatherSkin_N"), true, false);
		UTexture2D* Scale = HarpyArtTexture(Folder, TEXT("T_SerpentScale"), false, false);
		UTexture2D* ScaleBumps = HarpyArtTexture(Folder, TEXT("T_SerpentScale_N"), true, false);
		if (!Wing || !WingBumps || !Skin || !SkinBumps || !Scale || !ScaleBumps)
		{
			return false;
		}
		const TCHAR* const ScaleColours = TEXT(
			"float3 c = Main * lerp(0.62, 1.45, Scale.r) * Scale.b * 1.3;\n"
			"c *= lerp(0.72, 1.18, smoothstep(0.3, 0.7, H.n(Rest * 0.16)));\n");

		UMaterial* Material = HarpyArtMaterial(Tools, TEXT("M_LeatherSkin"));
		if (!Material)
		{
			return false;
		}
		Out[0] = Material;
		Material->TwoSided = true;
		Material->SetShadingModel(MSM_TwoSidedFoliage);
		Material->BlendMode = BLEND_Masked;
		Material->OpacityMaskClipValue = 0.5f;
		// The sheet lies over 2.36 m by 1.18 m of wing; its tiles are 8 cm of skin and 12 cm of scales.
		UMaterialExpression* Sheet = HarpyArtSample(Material, TEXT("Wing"), Wing, -300);
		UMaterialExpression* Grain = HarpyArtTile(Material, TEXT("Skin"), Skin, 29.5f, 14.75f, -100);
		UMaterialExpression* Scales = HarpyArtTile(Material, TEXT("Scale"), Scale, 19.67f, 9.83f, 100);
		UMaterialExpression* Rest = RestPosition(Material, -1700, 300);
		UMaterialExpression* Main = Colour(Material, TEXT("FeatherMain"), HarpyWingMainIndex, -1300, -900);
		UMaterialExpression* Tip = Colour(Material, TEXT("FeatherTip"), HarpyWingTipIndex, -1300, -700);
		UMaterialExpression* Mark = Colour(Material, TEXT("FeatherMark"), HarpyWingMarkIndex, -1300, -500);
		UMaterialExpression* Gloss = Number(Material, TEXT("FeatherGloss"), HarpyWingGlossIndex, -1300, 900);
		UMaterialExpression* Wet = Number(Material, TEXT("Wetness"), 12, -1300, 1000);
		// Thick scales run out from the bones and thin away one by one over the skin, which is finely scaled itself.
		auto* Cover = Custom(Material, TEXT("LeatherScaled"), TEXT("return smoothstep(0.36, 0.62, Sheet.b + (Scale.r - 0.5) * 0.55);"), CMOT_Float1, -600, 300,
			{{TEXT("Sheet"), Sheet}, {TEXT("Scale"), Scales}});
		// A hurt wing's holes and rips, in cm on the sheet: through the skin, only a gash where thick scales lie on a bone.
		UMaterialExpression* Tear = Custom(Material, TEXT("LeatherTear"), FString(WingWoundCode) + TEXT(
			"float2 P = UV * float2(236.0, 118.0); float d = Wound.Tear(P, Hurt.x, Hurt.y); return float3(d, Wound.Round(P, d));"),
			CMOT_Float3, -900, 1300, {{TEXT("UV"), Make<UMaterialExpressionTextureCoordinate>(Material, -1300, 1500)}, {TEXT("Hurt"), HarpyArtHurt(Material, Rest)}});
		Connect(Custom(Material, TEXT("LeatherColour"), FString(NoiseCode) + ScaleColours + TEXT(
			"float n = smoothstep(0.38, 0.62, H.n(Rest * 0.045) * 0.6 + H.n(Rest * 0.17) * 0.4);\n"
			"float3 s = lerp(lerp(Tip * 0.38, Tip * 1.7, n), Tip * 0.25, Sheet.r * 0.75) * (0.55 + 0.5 * Skin.r) * (0.45 + 0.65 * Skin.b) * (0.3 + 1.55 * Scale.b);\n"
			"c = lerp(s, c, Cover) * lerp(1.0, 0.7, saturate(Wet));\n"
			"c = lerp(c, float3(0.12, 0.006, 0.005) * (0.4 + 1.1 * Scale.b) * (0.6 + 0.8 * Skin.r), Tear.z * 0.88);\n"
			"return lerp(c, float3(0.34, 0.035, 0.028) * (0.45 + 0.9 * H.n(Rest * 2.6)), Tear.y);"),
			CMOT_Float3, -300, -400, {{TEXT("Sheet"), Sheet}, {TEXT("Skin"), Grain}, {TEXT("Scale"), Scales}, {TEXT("Cover"), Cover}, {TEXT("Rest"), Rest}, {TEXT("Main"), Main},
				{TEXT("Tip"), Tip}, {TEXT("Wet"), Wet}, {TEXT("Tear"), Tear}}), MP_BaseColor);
		Connect(Custom(Material, TEXT("LeatherThrough"), FString(NoiseCode) + TEXT(
			"float n = smoothstep(0.38, 0.62, H.n(Rest * 0.045) * 0.6 + H.n(Rest * 0.17) * 0.4);\n"
			"return lerp(lerp(Mark * 0.55, Mark * 1.25, n), Mark * 0.18, Sheet.r * 0.95) * Sheet.g * 0.55 * (1.0 - Cover) * (0.22 + 1.75 * Scale.b) * (1.0 - 0.85 * max(Tear.y, Tear.z));"),
			CMOT_Float3, -300, -150, {{TEXT("Sheet"), Sheet}, {TEXT("Scale"), Scales}, {TEXT("Cover"), Cover}, {TEXT("Rest"), Rest}, {TEXT("Mark"), Mark}, {TEXT("Tear"), Tear}}), MP_SubsurfaceColor);
		Connect(Custom(Material, TEXT("LeatherRough"), TEXT("float r = lerp(0.58 + 0.22 * Skin.r, 0.46, Cover) - 0.2 * Gloss; r = lerp(r, 0.30, max(Tear.y, Tear.z * 0.6)); return lerp(r, min(r, 0.25), saturate(Wet));"), CMOT_Float1, -300, 50,
			{{TEXT("Skin"), Grain}, {TEXT("Cover"), Cover}, {TEXT("Gloss"), Gloss}, {TEXT("Wet"), Wet}, {TEXT("Tear"), Tear}}), MP_Roughness);
		Connect(Custom(Material, TEXT("LeatherShine"), TEXT("return lerp(0.25, 0.4, Cover);"), CMOT_Float1, -300, 150, {{TEXT("Cover"), Cover}}), MP_Specular);
		Connect(Custom(Material, TEXT("LeatherBumps"), TEXT("return normalize(float3(Big.xy + Fine.xy * (1.0 - Cover) + Plate.xy * max(Cover, 0.55), Big.z));"), CMOT_Float3, -300, 300,
			{{TEXT("Big"), HarpyArtSample(Material, TEXT("WingBumps"), WingBumps, 500)}, {TEXT("Fine"), HarpyArtTile(Material, TEXT("SkinBumps"), SkinBumps, 29.5f, 14.75f, 700)},
				{TEXT("Plate"), HarpyArtTile(Material, TEXT("ScaleBumps"), ScaleBumps, 19.67f, 9.83f, 900)}, {TEXT("Cover"), Cover}}), MP_Normal);
		Connect(Custom(Material, TEXT("LeatherWhole"), TEXT("return A * (Tear.x > 0.0 || Cover > 0.6 ? 1.0 : 0.0);"), CMOT_Float1, -300, 500,
			{{TEXT("A"), Sheet, 4}, {TEXT("Tear"), Tear}, {TEXT("Cover"), Cover}}), MP_OpacityMask);
		if (!HarpyArtFinish(Material))
		{
			return false;
		}

		Material = HarpyArtMaterial(Tools, TEXT("M_LeatherArm"));
		if (!Material)
		{
			return false;
		}
		Out[1] = Material;
		Scales = HarpyArtSample(Material, TEXT("Scale"), Scale, -300);
		Rest = RestPosition(Material, -1700, 300);
		Main = Colour(Material, TEXT("FeatherMain"), HarpyWingMainIndex, -900, -700);
		Gloss = Number(Material, TEXT("FeatherGloss"), HarpyWingGlossIndex, -900, 500);
		Wet = Number(Material, TEXT("Wetness"), 12, -900, 600);
		Connect(HarpyArtArmBlood(Material, Custom(Material, TEXT("LeatherArmColour"), FString(NoiseCode) + ScaleColours + TEXT("return c * lerp(1.0, 0.7, saturate(Wet));"), CMOT_Float3, -400, -400,
			{{TEXT("Scale"), Scales}, {TEXT("Rest"), Rest}, {TEXT("Main"), Main}, {TEXT("Wet"), Wet}}), Rest), MP_BaseColor);
		Connect(Custom(Material, TEXT("LeatherArmRough"), TEXT("float r = lerp(0.62, 0.42, Scale.g) - 0.15 * Gloss; return lerp(r, min(r, 0.25), saturate(Wet));"), CMOT_Float1, -400, 0,
			{{TEXT("Scale"), Scales}, {TEXT("Gloss"), Gloss}, {TEXT("Wet"), Wet}}), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(HarpyArtSample(Material, TEXT("ScaleBumps"), ScaleBumps, 0), TEXT("RGB"), MP_Normal);
		if (!HarpyArtFinish(Material))
		{
			return false;
		}

		Material = HarpyArtMaterial(Tools, TEXT("M_LeatherClaw"));
		if (!Material)
		{
			return false;
		}
		Out[2] = Material;
		Rest = RestPosition(Material, -1400, 300);
		Connect(Custom(Material, TEXT("LeatherClawColour"), FString(NoiseCode) + TEXT(
			"return lerp(float3(0.006, 0.005, 0.004), float3(0.075, 0.058, 0.038), smoothstep(0.25, 0.8, H.n(float3(Rest.xz * 2.2, Rest.y * 0.6)) * 0.7 + H.n(Rest * 6.0) * 0.3));"),
			CMOT_Float3, -400, -200, {{TEXT("Rest"), Rest}}), MP_BaseColor);
		Connect(Custom(Material, TEXT("LeatherClawRough"), FString(NoiseCode) + TEXT("return lerp(0.24, 0.46, H.n(Rest * 3.0));"), CMOT_Float1, -400, 0, {{TEXT("Rest"), Rest}}), MP_Roughness);
		return HarpyArtFinish(Material);
	}

	UObject* HarpyArtImport(IAssetTools& Tools, const FString& Fbx, const TCHAR* Name, USkeleton* Skeleton)
	{
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = Fbx;
		Task->DestinationPath = HarpyFolder;
		Task->DestinationName = Name;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		// As the MakeHuman garments and clips (MakeHumanArtCommandlet.cpp); with a skeleton it is the clip on it.
		UFbxFactory* Factory = NewObject<UFbxFactory>();
		Factory->ImportUI = NewObject<UFbxImportUI>(Factory);
		Factory->ImportUI->bImportMesh = Skeleton == nullptr;
		Factory->ImportUI->bImportAsSkeletal = true;
		Factory->ImportUI->MeshTypeToImport = Skeleton ? FBXIT_Animation : FBXIT_SkeletalMesh;
		Factory->ImportUI->bImportAnimations = Skeleton != nullptr;
		Factory->ImportUI->bImportMaterials = false;
		Factory->ImportUI->bImportTextures = false;
		Factory->ImportUI->bCreatePhysicsAsset = false;
		Factory->ImportUI->Skeleton = Skeleton;
		Factory->ImportUI->AnimSequenceImportData->bConvertScene = true;
		Factory->ImportUI->SkeletalMeshImportData->bImportMorphTargets = true;
		Factory->ImportUI->SkeletalMeshImportData->bConvertScene = true;
		Factory->ImportUI->SkeletalMeshImportData->ImportUniformScale = 1.0f;
		Factory->ImportUI->SkeletalMeshImportData->bUseT0AsRefPose = false;
		Factory->ImportUI->SkeletalMeshImportData->VertexColorImportOption = EVertexColorImportOption::Replace;
		Task->Factory = Factory;
		Task->Options = Factory->ImportUI;
		Tools.ImportAssetTasks({Task});
		for (UObject* Object : Task->GetObjects())
		{
			if (Skeleton ? Object->IsA<UAnimSequence>() : Object->IsA<USkeletalMesh>())
			{
				return Object;
			}
		}
		return nullptr;
	}

	/** Where the wings sit on a body, and how each of its sliders moves the skin there. */
	bool HarpyArtSeat(const FString& Name, FHarpyWingSeat& Out)
	{
		USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, MakeHumanMeshName(Name)), nullptr, LOAD_NoWarn | LOAD_Quiet);
		const FSkeletalMeshModel* Model = Body ? Body->GetImportedModel() : nullptr;
		if (!Model || Model->LODModels.IsEmpty())
		{
			return false;
		}
		const FReferenceSkeleton& Ref = Body->GetRefSkeleton();
		const int32 Chest = Ref.FindBoneIndex(HarpyWingBone);
		const int32 Neck = Ref.FindBoneIndex(TEXT("neck_01"));
		if (Chest == INDEX_NONE || Neck == INDEX_NONE)
		{
			return false;
		}
		const double Low = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Chest).GetLocation().Z;
		const double High = FAnimationRuntime::GetComponentSpaceTransformRefPose(Ref, Neck).GetLocation().Z;
		const double Z = FMath::Lerp(Low, High, HarpyArtSeatHeight);
		TArray<FSoftSkinVertex> Skin;
		Model->LODModels[0].GetVertices(Skin);
		// The bodies face +Y: the back is the skin furthest the other way, on either side of the spine.
		TArray<double> Back;
		for (const FSoftSkinVertex& V : Skin)
		{
			if (V.Position.Y < 0.0f && FMath::Abs(V.Position.Z - Z) < 2.5 && FMath::Abs(FMath::Abs(V.Position.X) - HarpyArtSeatApart) < 2.0)
			{
				Back.Add(V.Position.Y);
			}
		}
		if (Back.IsEmpty())
		{
			UE_LOG(LogHarpyArt, Error, TEXT("%s: no skin found on the back"), *Name);
			return false;
		}
		Back.Sort();
		Out.Body = Body->GetFName();
		Out.Root = FVector(0.0, Back[Back.Num() / 2] - HarpyArtSeatBehind, Z);
		// The nearest points on each side; their mean move cancels sideways, so the wings stay in the middle.
		TSet<uint32> Near;
		for (const double Side : {-1.0, 1.0})
		{
			const FVector3f At(static_cast<float>(Side * HarpyArtSeatApart), static_cast<float>(Out.Root.Y), static_cast<float>(Z));
			TArray<TPair<float, uint32>> Order;
			for (int32 I = 0; I < Skin.Num(); ++I)
			{
				Order.Emplace(FVector3f::DistSquared(Skin[I].Position, At), static_cast<uint32>(I));
			}
			Order.Sort([](const TPair<float, uint32>& A, const TPair<float, uint32>& B) { return A.Key < B.Key; });
			for (int32 I = 0; I < HarpyArtSeatPoints && I < Order.Num(); ++I)
			{
				Near.Add(Order[I].Value);
			}
		}
		for (const TObjectPtr<UMorphTarget>& Morph : Body->GetMorphTargets())
		{
			int32 Count = 0;
			const FMorphTargetDelta* Deltas = Morph ? Morph->GetMorphTargetDelta(0, Count) : nullptr;
			FVector Sum = FVector::ZeroVector;
			for (int32 I = 0; Deltas && I < Count; ++I)
			{
				if (Near.Contains(Deltas[I].SourceIdx))
				{
					Sum += FVector(Deltas[I].PositionDelta);
				}
			}
			Sum /= static_cast<double>(FMath::Max(1, Near.Num()));
			if (Sum.Size() > 0.02)
			{
				Out.Sliders.Add(Morph->GetFName());
				Out.Moves.Add(FVector(0.0, Sum.Y, Sum.Z));
			}
		}
		UE_LOG(LogHarpyArt, Display, TEXT("%s: wings at %s, %d sliders move them"), *Name, *Out.Root.ToString(), Out.Sliders.Num());
		return true;
	}

	/** The mesh's other levels of detail and from how large on the screen each is used. */
	bool HarpyArtLods(USkeletalMesh* Wings, const FString& Folder, const TCHAR* Name)
	{
		bool bGood = true;
		for (int32 Lod = 1; Lod < static_cast<int32>(UE_ARRAY_COUNT(HarpyArtScreen)); ++Lod)
		{
			if (USkeletalMeshEditorSubsystem::ImportLOD(Wings, Lod, Folder / FString::Printf(TEXT("%s_LOD%d.fbx"), Name, Lod)) != Lod)
			{
				UE_LOG(LogHarpyArt, Error, TEXT("%s: level of detail %d did not import"), Name, Lod);
				bGood = false;
				break;
			}
		}
		for (int32 Lod = 0; Lod < Wings->GetLODNum() && Lod < static_cast<int32>(UE_ARRAY_COUNT(HarpyArtScreen)); ++Lod)
		{
			if (FSkeletalMeshLODInfo* Info = Wings->GetLODInfo(Lod))
			{
				Info->ScreenSize.Default = HarpyArtScreen[Lod];
			}
		}
		return bGood;
	}

	/** Puts the wings' places on every body on the mesh; how many bodies have one. */
	int32 HarpyArtSeats(USkeletalMesh* Wings)
	{
		UHarpyWingSeats* Seats = NewObject<UHarpyWingSeats>(Wings);
		for (const TCHAR* Body : HarpyArtBodies)
		{
			FHarpyWingSeat Seat;
			if (HarpyArtSeat(Body, Seat))
			{
				Seats->Seats.Add(Seat);
			}
		}
		Wings->AddAssetUserData(Seats);
		return Seats->Seats.Num();
	}

	/** The leather wings, from their own folder. */
	bool HarpyArtLeatherWings(IAssetTools& Tools)
	{
		const FString Raw = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/raw/serpentrix"));
		UMaterial* Look[3] = {};
		USkeletalMesh* Wings = HarpyArtLeather(Tools, Raw, Look) ? Cast<USkeletalMesh>(HarpyArtImport(Tools, Raw / TEXT("LeatherWings.fbx"), LeatherWingsName, nullptr)) : nullptr;
		if (!Wings || !Wings->GetSkeleton())
		{
			UE_LOG(LogHarpyArt, Error, TEXT("The leather wings did not come in from %s (tools/serpentrix makes them, docs/design/serpentrix.md)"), *Raw);
			return false;
		}
		bool bGood = HarpyArtLods(Wings, Raw, TEXT("LeatherWings"));
		for (FSkeletalMaterial& Slot : Wings->GetMaterials())
		{
			const FString Name = Slot.MaterialSlotName.ToString();
			Slot.MaterialInterface = Name.Contains(TEXT("Claw")) ? Look[2] : (Name.Contains(TEXT("Arm")) ? Look[1] : Look[0]);
		}
		const int32 Seated = HarpyArtSeats(Wings);
		Wings->PostEditChange();
		bGood &= Seated == static_cast<int32>(UE_ARRAY_COUNT(HarpyArtBodies)) && HarpyArtSave(Wings->GetSkeleton()) && HarpyArtSave(Wings);
		UE_LOG(LogHarpyArt, Display, TEXT("Leather wings: %d levels of detail, seats on %d bodies, %s"), Wings->GetLODNum(), Seated, bGood ? TEXT("done") : TEXT("with problems"));
		return bGood;
	}
}

UHarpyArtCommandlet::UHarpyArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UHarpyArtCommandlet::Main(const FString& Params)
{
	const FString Raw = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/raw/harpy"));
	if (!FPaths::FileExists(Raw / TEXT("HarpyWings.fbx")))
	{
		UE_LOG(LogHarpyArt, Error, TEXT("No HarpyWings.fbx in %s (tools/harpy makes it, docs/design/harpies.md)"), *Raw);
		return 1;
	}
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(HarpyFolder), false, true);
	FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get().ScanPathsSynchronous({HarpyFolder}, true);
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	bool bGood = HarpyArtScales(Tools, Raw);
	bGood &= HarpyArtTalons(Tools);
	UMaterial* Feathers = HarpyArtFeathers(Tools, Raw);
	UMaterial* Arm = HarpyArtArm(Tools);
	USkeletalMesh* Wings = Cast<USkeletalMesh>(HarpyArtImport(Tools, Raw / HarpyArtRawName + TEXT(".fbx"), HarpyWingsName, nullptr));
	if (!Wings || !Wings->GetSkeleton() || !Feathers || !Arm)
	{
		UE_LOG(LogHarpyArt, Error, TEXT("The wings did not come in"));
		return 1;
	}
	bGood &= HarpyArtLods(Wings, Raw, HarpyArtRawName);
	for (FSkeletalMaterial& Slot : Wings->GetMaterials())
	{
		Slot.MaterialInterface = Slot.MaterialSlotName.ToString().Contains(TEXT("Arm")) ? Arm : Feathers;
	}
	const int32 Seated = HarpyArtSeats(Wings);
	UAnimSequence* Fold = Cast<UAnimSequence>(HarpyArtImport(Tools, Raw / TEXT("HarpyWings_Fold.fbx"), HarpyFoldName, Wings->GetSkeleton()));
	if (!Fold || FMath::Abs(Fold->GetPlayLength() - HarpyWingsTight) > 0.1f)
	{
		UE_LOG(LogHarpyArt, Error, TEXT("The wings' clip is missing or not %.0f s long"), HarpyWingsTight);
		bGood = false;
	}
	Wings->PostEditChange();
	bGood &= HarpyArtSave(Wings->GetSkeleton()) && HarpyArtSave(Wings) && Fold && HarpyArtSave(Fold);
	bGood &= Seated == static_cast<int32>(UE_ARRAY_COUNT(HarpyArtBodies));
	bGood &= HarpyArtLeatherWings(Tools);
	UE_LOG(LogHarpyArt, Display, TEXT("Harpy: %d levels of detail, %d sliders, seats on %d bodies, %s"), Wings->GetLODNum(), Wings->GetMorphTargets().Num(), Seated,
		bGood ? TEXT("done") : TEXT("with problems"));
	return bGood ? 0 : 1;
}
