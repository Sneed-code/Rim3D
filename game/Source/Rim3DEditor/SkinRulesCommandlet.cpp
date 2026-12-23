#include "SkinRulesCommandlet.h"

#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDDX.h"
#include "Materials/MaterialExpressionDDY.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "MakeHumanArt.h"
#include "PawnLooks.h"

DEFINE_LOG_CATEGORY_STATIC(LogSkinRules, Log, All);

namespace
{
	const TCHAR* const SkinRulesTag = TEXT("SkinRules");
	const TCHAR* const SkinRulesMaterialName = TEXT("M_MH_SkinDetail");

	// The rules, once per pixel. Everything here is a ratio or a mask on the person's own skin colour, so one set of
	// textures serves everybody. Areas and mirrors: tools/makehuman/skin_rules.py (HAND, FOOT, *_MIRROR).
	const TCHAR* const SkinRulesCode = TEXT(R"HLSL(
OutNormal = N;
if (Muscle > 0.001) OutNormal = normalize(float3(N.xy + MuscleN.xy * Muscle, N.z));
OutRough = R;
OutSpec = S;
// Fine detail only close up: how much of the texture one pixel spans (0.002 is about 2 m away, 0.005 about 5 m).
float span = max(length(DX), length(DY));
float shown = span > 0.0 ? 1.0 - smoothstep(0.002, 0.005, span) : 0.0;
[branch] if (shown < 0.004) return Base;

float deep = saturate((0.60 - dot(Skin, float3(0.3, 0.59, 0.11))) / 0.52);
float4 body = Texture2DSampleGrad(BodyMap, View.MaterialTextureBilinearClampedSampler, UV, DX, DY);
float flush = (body.r - 0.2) / 0.8;

// Hands and feet have their own finer sheet, drawn for the left ones; the right ones read it mirrored.
bool foot = UV.y > 0.828 && UV.x < (UV.y < 0.905 ? 0.359 : 0.372);
float2 at = UV;
float side = 1.0;
if (foot) { if (at.x < 0.194723) { at.x = 0.389446 - at.x; side = -1.0; } }
else if (at.x < 0.562205) { at.x = 1.12441 - at.x; side = -1.0; }
float4 area = foot ? float4(0.1950, 0.8100, 0.1900, 0.1900) : float4(0.5650, 0.7900, 0.2100, 0.2100);
float2 sheet = (at - area.xy) / area.zw;
float own = 0.0, nail = 0.0, white = 0.0, grime = 0.0, palm = 0.0;
float2 bump = 0.0;
[branch] if (UV.y > 0.80 && all(sheet > 0.002) && all(sheet < 0.998))
{
  float2 suv = float2(sheet.x * 0.5 + (foot ? 0.5 : 0.0), sheet.y);
  float2 k = float2(0.5, 1.0) / area.zw;
  float4 hn = Texture2DSampleGrad(HandN, View.MaterialTextureBilinearClampedSampler, suv, DX * k, DY * k);
  float4 hm = Texture2DSampleGrad(HandM, View.MaterialTextureBilinearClampedSampler, suv, DX * k, DY * k);
  own = hm.a; nail = hm.r * own; white = hm.g * own; grime = hm.b * own; palm = hn.a * own;
  bump = (hn.rg * 2.0 - 1.0) * float2(side, 1.0) * own;
  flush = lerp(flush, (hn.b - 0.2) / 0.8, own);
}

// Uneven tone. On hands and feet the old painted blotches make way for the person's own clean skin.
float blotch = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 5.0 + float2(Seed, Seed * 1.7), DX * 5.0, DY * 5.0).a - 0.5;
float3 clean = Skin * (1.0 + blotch * float3(0.10, 0.20, 0.22)) * (1.0 + palm * (1.0 - deep) * float3(0.03, -0.05, -0.06));
clean = lerp(clean, Skin * 0.4 + float3(0.40, 0.235, 0.17) * 0.6, palm * deep * 0.75);
float3 c = lerp(Base, clean, own * 0.88);
c *= 1.0 + blotch * (1.0 - own) * float3(0.05, 0.12, 0.13);

// Blood near the surface: fingertips, knuckles, elbows, knees, ears, nose, cheeks; and the veins.
float3 red = lerp(float3(1.0, 0.70, 0.66), float3(0.84, 0.70, 0.68), deep);
c *= 1.0 + clamp(flush * Flush, -0.2, 1.0) * (red - 1.0);
c *= 1.0 + body.g * Veins * (1.0 - nail) * (1.0 - palm) * (1.0 - 0.6 * deep) * (float3(0.74, 0.88, 0.95) - 1.0);

// Freckles where the sun gets, moles anywhere but palms, soles and nails; the ranked dots appear one by one.
[branch] if (Freckles > 0.01 && body.b > 0.01)
{
  float2 o1 = float2(Seed, Seed * 1.7) * 3.1;
  float2 o2 = float2(Seed, Seed * 1.7) * 5.3;
  float f1 = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 4.0 + o1, DX * 4.0, DY * 4.0).r;
  float f2 = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 6.7 + o2, DX * 6.7, DY * 6.7).r;
  float dots = max(saturate((f1 - 1.0 + Freckles) * 3.2), 0.7 * saturate((f2 - 1.0 + Freckles * 0.8) * 3.2));
  c *= 1.0 + dots * body.b * (1.0 - palm) * (1.0 - nail) * (1.0 - 0.5 * deep) * 0.9 * (float3(0.66, 0.45, 0.32) - 1.0);
}
float mole = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, UV * 2.3 + float2(Seed, Seed * 1.7) * 7.7, DX * 2.3, DY * 2.3).g;
c *= 1.0 + saturate((mole - 1.0 + Moles) * 5.0) * step(0.01, Moles) * (1.0 - nail) * (1.0 - palm) * 0.9 * (float3(0.42, 0.27, 0.20) - 1.0);

// Short hairs on forearms and shins, along the limb (the arms lie across the texture, the legs down it).
[branch] if (Hair * body.a > 0.01)
{
  bool leg = UV.y >= 0.27;
  float h = Texture2DSampleGrad(TileMap, View.MaterialTextureBilinearWrapedSampler, (leg ? UV.yx : UV) * 13.0 + float2(Seed, 0.0),
    (leg ? DX.yx : DX) * 13.0, (leg ? DY.yx : DY) * 13.0).b;
  c = lerp(c, HairColour, saturate(saturate(h * 1.4) * body.a * Hair * (1.0 - own)) * 0.85);
}

// Creases hold a little shade, more with age and dirt; then the nails, with dirt under their edges.
c *= 1.0 + saturate(grime * (1.0 - nail) * (0.30 + 0.25 * Age + 0.5 * Dirt)) * (float3(0.72, 0.52, 0.46) - 1.0);
float3 bed = lerp(Skin * float3(1.05, 0.75, 0.73), Skin * 0.75 + float3(0.46, 0.27, 0.21) * 0.26, deep);
bed = lerp(bed, float3(0.80, 0.70, 0.58) * (1.0 - 0.48 * deep), white * (0.68 - 0.16 * deep));
c = lerp(c, bed, nail);
c *= 1.0 + saturate(nail * grime * (0.35 + Dirt)) * (float3(0.30, 0.22, 0.16) - 1.0);

float keep = 1.0 - own * (0.55 + 0.4 * nail) * shown;
OutNormal = normalize(float3(OutNormal.xy * keep + bump * (1.0 + 0.45 * Age * (1.0 - nail)) * shown, OutNormal.z));
// Skin oil on the nose, forehead and cheeks; nails are smooth, palms dry.
float rough = R - Oil * 0.12 * body.b * (1.0 - own) + 0.03 * palm;
OutRough = lerp(R, lerp(rough, 0.24, nail), shown);
OutSpec = lerp(S, 0.6, nail * shown);
return lerp(Base, c, shown);
)HLSL");

	// The creases of the face are there at rest too on an older face (forehead, brow furrow, smile, nose).
	const TCHAR* const SkinRulesAgeCode = TEXT("return max(Weights, saturate(Age) * float4(0.35, 0.25, 0.45, 0.10));");

	template <typename T>
	T* SkinRulesNode(UMaterial* Material, const TCHAR* Name, int32 X, int32 Y)
	{
		T* Node = Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
		Node->Desc = FString(SkinRulesTag) + Name;
		return Node;
	}

	bool SkinRulesTagged(const UMaterialExpression* Expression)
	{
		return Expression && Expression->Desc.StartsWith(SkinRulesTag);
	}

	UMaterialExpressionCustom* SkinRulesFind(UMaterial* Material, const TCHAR* Description)
	{
		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			auto* Custom = Cast<UMaterialExpressionCustom>(Expression);
			if (Custom && Custom->Description == Description)
			{
				return Custom;
			}
		}
		return nullptr;
	}

	FExpressionInput* SkinRulesInput(UMaterialExpressionCustom* Custom, const TCHAR* Name)
	{
		for (FCustomInput& Input : Custom->Inputs)
		{
			if (Input.InputName == Name)
			{
				return &Input.Input;
			}
		}
		return nullptr;
	}

	void SkinRulesAdd(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(Output, From);
	}

	/** One place where the rules go into the skin's own chain: they read what fed it, and it reads them. */
	struct FSkinRulesJoint
	{
		const TCHAR* Name;      // our node there, and the rules' input that takes what was there before
		const TCHAR* Consumer;  // MakeHumanArt's node (its Description) and which of its inputs
		const TCHAR* Input;
	};
	// The colour and bumps go under the tattoos and scars, the sheen under the wetness: those, dents and blood lie on top.
	const FSkinRulesJoint SkinRulesJoints[] = {
		{TEXT("Base"), TEXT("SkinMarkings"), TEXT("Base")},
		{TEXT("N"), TEXT("SkinMarkingsNormal"), TEXT("Base")},
		{TEXT("R"), TEXT("WetRoughness"), TEXT("Base")},
	};

	/** Takes the rules out again, every joint back to what fed it before. */
	void SkinRulesStrip(UMaterial* Material)
	{
		UMaterialExpressionCustom* Main = SkinRulesFind(Material, SkinRulesTag);
		if (Main)
		{
			for (const FSkinRulesJoint& Joint : SkinRulesJoints)
			{
				UMaterialExpressionCustom* Consumer = SkinRulesFind(Material, Joint.Consumer);
				FExpressionInput* Into = Consumer ? SkinRulesInput(Consumer, Joint.Input) : nullptr;
				const FExpressionInput* Before = SkinRulesInput(Main, Joint.Name);
				if (Into && Before && SkinRulesTagged(Into->Expression))
				{
					Into->Connect(Before->OutputIndex, Before->Expression);
				}
			}
			FExpressionInput& Specular = Material->GetEditorOnlyData()->Specular;
			const FExpressionInput* SpecularBefore = SkinRulesInput(Main, TEXT("S"));
			if (SpecularBefore && SkinRulesTagged(Specular.Expression))
			{
				Specular.Connect(SpecularBefore->OutputIndex, SpecularBefore->Expression);
			}
		}
		UMaterialExpressionCustom* AgeLines = SkinRulesFind(Material, TEXT("SkinRulesAgeLines"));
		UMaterialExpressionCustom* Wrinkles = SkinRulesFind(Material, TEXT("SkinWrinkles"));
		if (AgeLines && Wrinkles)
		{
			FExpressionInput* Into = SkinRulesInput(Wrinkles, TEXT("Weights"));
			const FExpressionInput* Before = SkinRulesInput(AgeLines, TEXT("Weights"));
			if (Into && Before && Into->Expression == AgeLines)
			{
				Into->Connect(Before->OutputIndex, Before->Expression);
			}
		}
		TArray<UMaterialExpression*> Gone;
		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			if (SkinRulesTagged(Expression))
			{
				Gone.Add(Expression);
			}
		}
		for (UMaterialExpression* Expression : Gone)
		{
			UMaterialEditingLibrary::DeleteMaterialExpression(Material, Expression);
		}
	}

	/** A node that hands one of the rules' results on, so everything after it reads a plain first output. */
	UMaterialExpressionCustom* SkinRulesPass(UMaterial* Material, UMaterialExpressionCustom* Main, const TCHAR* Name, int32 Output, ECustomMaterialOutputType Type, int32 Y)
	{
		auto* Pass = SkinRulesNode<UMaterialExpressionCustom>(Material, Name, -2200, Y);
		Pass->Description = FString(SkinRulesTag) + TEXT("Out") + Name;
		Pass->OutputType = Type;
		Pass->Code = TEXT("return V;");
		Pass->Inputs.Reset();
		SkinRulesAdd(Pass, TEXT("V"), Main, Output);
		return Pass;
	}

	struct FSkinRulesTextures
	{
		UTexture2D* HandN = nullptr;
		UTexture2D* HandM = nullptr;
		UTexture2D* Body = nullptr;
		UTexture2D* Tile = nullptr;
	};

	bool SkinRulesAddTo(UMaterial* Material, const FSkinRulesTextures& Textures)
	{
		FExpressionInput* Into[UE_ARRAY_COUNT(SkinRulesJoints)] = {};
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(SkinRulesJoints)); ++i)
		{
			UMaterialExpressionCustom* Consumer = SkinRulesFind(Material, SkinRulesJoints[i].Consumer);
			Into[i] = Consumer ? SkinRulesInput(Consumer, SkinRulesJoints[i].Input) : nullptr;
			if (!Into[i] || !Into[i]->Expression)
			{
				UE_LOG(LogSkinRules, Error, TEXT("%s has no %s with its %s connected"), *Material->GetName(), SkinRulesJoints[i].Consumer, SkinRulesJoints[i].Input);
				return false;
			}
		}
		FExpressionInput& Specular = Material->GetEditorOnlyData()->Specular;
		UMaterialExpression* SkinColour = nullptr;
		for (UMaterialExpression* Expression : Material->GetExpressions())
		{
			auto* Vector = Cast<UMaterialExpressionVectorParameter>(Expression);
			if (Vector && Vector->ParameterName == PawnLooksParamSkinColor)
			{
				SkinColour = Vector;
			}
		}
		if (!SkinColour || !Specular.Expression)
		{
			UE_LOG(LogSkinRules, Error, TEXT("%s has no skin colour or specular"), *Material->GetName());
			return false;
		}

		auto* Main = SkinRulesNode<UMaterialExpressionCustom>(Material, TEXT(""), -2600, 5000);
		Main->Description = SkinRulesTag;
		Main->OutputType = CMOT_Float3;
		Main->Code = SkinRulesCode;
		Main->Inputs.Reset();
		for (int32 i = 0; i < static_cast<int32>(UE_ARRAY_COUNT(SkinRulesJoints)); ++i)
		{
			SkinRulesAdd(Main, SkinRulesJoints[i].Name, Into[i]->Expression, Into[i]->OutputIndex);
		}
		SkinRulesAdd(Main, TEXT("S"), Specular.Expression, Specular.OutputIndex);
		SkinRulesAdd(Main, TEXT("Skin"), SkinColour);
		auto* UV = SkinRulesNode<UMaterialExpressionTextureCoordinate>(Material, TEXT("UV"), -3300, 5000);
		auto* AcrossX = SkinRulesNode<UMaterialExpressionDDX>(Material, TEXT("DX"), -3000, 5050);
		AcrossX->Value.Connect(0, UV);
		auto* AcrossY = SkinRulesNode<UMaterialExpressionDDY>(Material, TEXT("DY"), -3000, 5100);
		AcrossY->Value.Connect(0, UV);
		SkinRulesAdd(Main, TEXT("UV"), UV);
		SkinRulesAdd(Main, TEXT("DX"), AcrossX);
		SkinRulesAdd(Main, TEXT("DY"), AcrossY);
		int32 Y = 5150;
		const auto AddMap = [&](const TCHAR* Input, const TCHAR* Parameter, UTexture2D* Texture)
		{
			auto* Map = SkinRulesNode<UMaterialExpressionTextureObjectParameter>(Material, Input, -3000, Y);
			Map->ParameterName = Parameter;
			Map->Texture = Texture;
			Map->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Texture);
			SkinRulesAdd(Main, Input, Map);
			Y += 120;
		};
		AddMap(TEXT("HandN"), TEXT("SkinHandNormal"), Textures.HandN);
		AddMap(TEXT("HandM"), TEXT("SkinHandMasks"), Textures.HandM);
		AddMap(TEXT("BodyMap"), TEXT("SkinBodyMasks"), Textures.Body);
		AddMap(TEXT("TileMap"), TEXT("SkinTile"), Textures.Tile);
		// Per person, set on the pawn's own skin instance by CreatorApply (SmokeTestCreator.cpp). These are for anyone else.
		UMaterialExpressionScalarParameter* AgeParameter = nullptr;
		const struct { const TCHAR* Input; const TCHAR* Parameter; float Default; } Scalars[] = {
			{TEXT("Freckles"), TEXT("SkinFreckles"), 0.10f}, {TEXT("Moles"), TEXT("SkinMoles"), 0.30f}, {TEXT("Veins"), TEXT("SkinVeins"), 0.40f},
			{TEXT("Hair"), TEXT("SkinBodyHair"), 0.15f}, {TEXT("Flush"), TEXT("SkinFlush"), 0.90f}, {TEXT("Dirt"), TEXT("SkinNailDirt"), 0.15f},
			{TEXT("Age"), TEXT("SkinAge"), 0.0f}, {TEXT("Seed"), TEXT("SkinSeed"), 0.37f}, {TEXT("Oil"), TEXT("SkinOil"), 0.40f},
			{TEXT("Muscle"), TEXT("MuscleDefinition"), 0.0f}};
		for (const auto& Scalar : Scalars)
		{
			auto* Parameter = SkinRulesNode<UMaterialExpressionScalarParameter>(Material, Scalar.Input, -3000, Y);
			Parameter->ParameterName = Scalar.Parameter;
			Parameter->DefaultValue = Scalar.Default;
			SkinRulesAdd(Main, Scalar.Input, Parameter);
			if (FCString::Strcmp(Scalar.Input, TEXT("Age")) == 0)
			{
				AgeParameter = Parameter;
			}
			Y += 80;
		}
		auto* HairColour = SkinRulesNode<UMaterialExpressionVectorParameter>(Material, TEXT("HairColour"), -3000, Y);
		HairColour->ParameterName = TEXT("SkinHairColour");
		HairColour->DefaultValue = FLinearColor(0.045f, 0.027f, 0.016f);
		SkinRulesAdd(Main, TEXT("HairColour"), HairColour);
		// Muscle relief by body (docs/design/skin-rules.md "Muscle relief"): flat until a base brings its own.
		auto* Muscle = SkinRulesNode<UMaterialExpressionTextureSampleParameter2D>(Material, TEXT("MuscleN"), -3000, Y + 200);
		Muscle->ParameterName = TEXT("MuscleNormal");
		Muscle->Texture = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineMaterials/FlatNormal.FlatNormal"));
		Muscle->SamplerType = SAMPLERTYPE_Normal;
		Muscle->SamplerSource = SSM_Clamp_WorldGroupSettings;  // shares a sampler: a material may have 16 of its own
		SkinRulesAdd(Main, TEXT("MuscleN"), Muscle);

		const struct { const TCHAR* Name; ECustomMaterialOutputType Type; } Outputs[] = {
			{TEXT("OutNormal"), CMOT_Float3}, {TEXT("OutRough"), CMOT_Float1}, {TEXT("OutSpec"), CMOT_Float1}};
		for (const auto& Output : Outputs)
		{
			FCustomOutput& Out = Main->AdditionalOutputs.AddDefaulted_GetRef();
			Out.OutputName = Output.Name;
			Out.OutputType = Output.Type;
		}
		Main->RebuildOutputs();

		Into[0]->Connect(0, SkinRulesPass(Material, Main, TEXT("Colour"), 0, CMOT_Float3, 5000));
		Into[1]->Connect(0, SkinRulesPass(Material, Main, TEXT("Normal"), 1, CMOT_Float3, 5200));
		Into[2]->Connect(0, SkinRulesPass(Material, Main, TEXT("Rough"), 2, CMOT_Float1, 5400));
		Specular.Connect(0, SkinRulesPass(Material, Main, TEXT("Spec"), 3, CMOT_Float1, 5600));

		if (UMaterialExpressionCustom* Wrinkles = SkinRulesFind(Material, TEXT("SkinWrinkles")))
		{
			if (FExpressionInput* Weights = SkinRulesInput(Wrinkles, TEXT("Weights")); Weights && Weights->Expression)
			{
				auto* AgeLines = SkinRulesNode<UMaterialExpressionCustom>(Material, TEXT("AgeLines"), -2600, 4700);
				AgeLines->Description = TEXT("SkinRulesAgeLines");
				AgeLines->OutputType = CMOT_Float4;
				AgeLines->Code = SkinRulesAgeCode;
				AgeLines->Inputs.Reset();
				SkinRulesAdd(AgeLines, TEXT("Weights"), Weights->Expression, Weights->OutputIndex);
				SkinRulesAdd(AgeLines, TEXT("Age"), AgeParameter);
				Weights->Connect(0, AgeLines);
			}
		}
		return true;
	}

	bool SkinRulesSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		if (!bSaved)
		{
			UE_LOG(LogSkinRules, Error, TEXT("Could not save %s"), *Package->GetName());
		}
		return bSaved;
	}

	UTexture2D* SkinRulesTexture(const FString& File, const FString& Name, TextureCompressionSettings Compression, TextureGroup Group)
	{
		TArray64<uint8> Bytes;
		FImage Image;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogSkinRules, Error, TEXT("Could not read %s (python tools/makehuman/skin_rules.py makes it)"), *File);
			return nullptr;
		}
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Texture)
		{
			UPackage* Package = CreatePackage(*(FString(MakeHumanFolder) / Name));
			Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		}
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = false;
		Texture->CompressionSettings = Compression;
		Texture->LODGroup = Group;
		Texture->PostEditChange();
		return SkinRulesSave(Texture) ? Texture : nullptr;
	}
}

USkinRulesCommandlet::USkinRulesCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USkinRulesCommandlet::Main(const FString& Params)
{
	const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("MakeHuman"));
	// Not in the MakeHuman folder: a new file there would make the art updater bring every body in again.
	const FString Drawn = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("SkinRules"));
	FSkinRulesTextures Textures;
	Textures.HandN = SkinRulesTexture(Drawn / TEXT("hand_n.png"), TEXT("T_MH_SkinRules_HandN"), TC_BC7, TEXTUREGROUP_Character);
	Textures.HandM = SkinRulesTexture(Drawn / TEXT("hand_m.png"), TEXT("T_MH_SkinRules_HandM"), TC_BC7, TEXTUREGROUP_Character);
	Textures.Body = SkinRulesTexture(Drawn / TEXT("body.png"), TEXT("T_MH_SkinRules_Body"), TC_BC7, TEXTUREGROUP_Character);
	Textures.Tile = SkinRulesTexture(Drawn / TEXT("tile.png"), TEXT("T_MH_SkinRules_Tile"), TC_BC7, TEXTUREGROUP_Character);
	if (!Textures.HandN || !Textures.HandM || !Textures.Body || !Textures.Tile)
	{
		return 1;
	}
	UMaterial* Material = LoadObject<UMaterial>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, SkinRulesMaterialName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!Material)
	{
		UE_LOG(LogSkinRules, Error, TEXT("No %s yet (run -run=MakeHumanArt first)"), SkinRulesMaterialName);
		return 1;
	}
	SkinRulesStrip(Material);
	if (!SkinRulesAddTo(Material, Textures))
	{
		return 1;  // not saved: the skin on disk stays as it was
	}
	Material->PostEditChange();
	UMaterialEditingLibrary::RecompileMaterial(Material);
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform); Resource && Resource->GetCompileErrors().Num() > 0)
	{
		for (const FString& Error : Resource->GetCompileErrors())
		{
			UE_LOG(LogSkinRules, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
		}
		return 1;
	}
	int32 Failures = SkinRulesSave(Material) ? 0 : 1;
	for (const TCHAR* Base : {TEXT("CreatorFemale"), TEXT("CreatorMale")})
	{
		const FString Relief = Folder / Base / TEXT("muscle_normal.png");
		if (!FPaths::FileExists(Relief))
		{
			continue;
		}
		UTexture2D* Normal = SkinRulesTexture(Relief, FString(TEXT("T_")) + Base + TEXT("_MuscleNormal"), TC_Normalmap, TEXTUREGROUP_CharacterNormalMap);
		Failures += Normal ? 0 : 1;
		for (const TCHAR* Suffix : {TEXT(""), TEXT("4K"), TEXT("4KMH")})
		{
			const FString SkinName = MakeHumanSkinName(Base) + Suffix;
			auto* Skin = LoadObject<UMaterialInstanceConstant>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, SkinName), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Skin && Normal)
			{
				Skin->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("MuscleNormal")), Normal);
				Skin->PostEditChange();
				Failures += SkinRulesSave(Skin) ? 0 : 1;
				UE_LOG(LogSkinRules, Display, TEXT("Muscle relief on %s"), *SkinName);
			}
		}
	}
	UE_LOG(LogSkinRules, Display, TEXT("Skin rules in %s, %d failure(s)"), *Material->GetName(), Failures);
	return Failures == 0 ? 0 : 1;
}
