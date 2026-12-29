#include "FoliageMaterialsCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "Factories/MaterialParameterCollectionFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionObjectPositionWS.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/PackageName.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include <initializer_list>

DEFINE_LOG_CATEGORY_STATIC(LogFoliageMaterials, Log, All);

namespace
{
	const TCHAR* const FolFolder = TEXT("/Game/Rim3D/Generated/Foliage");
	const TCHAR* const FolPlants = TEXT("/Game/Megascans/3D_Plants");

	// The wind (docs/design/weather.md "Wind"): UWindSubsystem writes MPC_Wind every frame, WindA = (direction x, y,
	// strength, gust phase) and WindB = (gust wave number, gust share, -, -). Three layers, all worked out from where a
	// point is on its plant, so every plant sways with no hand work and a tree's bark and leaves stay together:
	// 1. the whole plant bends from its foot downwind, more the higher up (grass a lot, trunks a little: Flex), swaying
	//    about that lean at its own pace (tall plants slower) and harder when a gust wave passes its foot;
	// 2. branches bob: the further out from the trunk and the higher, the more (Branch), each part at its own phase;
	// 3. leaves flutter: a small fast shiver on leaf materials (Leaf).
	// Hang 1 turns it upside down for vines, held at their top (O) and swinging below it.
	// Strand 1 is a root or vine drawn as one long tube (the floating rocks'): S.x is how far that point of it swings in a
	// fresh breeze, in cm, S.y its own pace.
	// P is the pixel's world position, O the plant's foot, T the time, Up the plant's local up in world space (its
	// length is the instance's scale), H its height in cm unscaled. Returns the offset in world cm.
	const TCHAR* const FolWindCode = TEXT(
		"float s = A.z * Amount;\n"
		"float2 dir = A.xy;\n"
		// A twister or a cyclone near by (UWindSubsystem, the shape is ColonySim/CycloneWind.h's): StormA its middle, core and end in world
		// cm, StormB how hard it blows (as A.z is counted), which way round, how wide a kind it is, and 1 if it only draws in (a singularity). Plants lie down round it, or towards it.
		"if (StormB.x > 0.001 && Amount > 0.0) {\n"
		"  float2 sd = O.xy - StormA.xy;\n"
		"  float sr = max(length(sd), 1.0);\n"
		"  float ss = sr / max(StormA.z, 1.0);\n"
		"  float se = StormA.w / max(StormA.z, 1.0);\n"
		"  if (ss < se) {\n"
		"    float st = saturate((ss - 1.0) / max(se - 1.0, 0.01));\n"
		"    float sw1 = ss <= 1.0 ? ss * ss * (3.0 - 2.0 * ss) : lerp(1.0 / ss, 1.0 / sqrt(ss), StormB.z) * (1.0 - st * st);\n"
		"    float si = max(0.42 * saturate((ss - 0.8) / 0.6), saturate(StormB.w));\n"
		"    float2 sn = sd / sr;\n"
		"    float2 sv = dir * s + (float2(-sn.y, sn.x) * StormB.y * sqrt(1.0 - si * si) - sn * si) * (StormB.x * sw1 * Amount);\n"
		"    s = min(length(sv), 6.0);\n"
		"    dir = sv / max(length(sv), 0.0001);\n"
		"  }\n"
		"}\n"
		"if (s <= 0.0001) return float3(0, 0, 0);\n"
		"float2 side = float2(-dir.y, dir.x);\n"
		"if (Strand > 0.5) {\n"
		"  float sg = saturate(0.5 + 0.5 * sin(dot(P.xy, dir) * B.x - A.w));\n"
		"  float sp = min(s * (1.0 + B.y * sg * sg * sg), 3.0) * S.x;\n"
		"  float sf = 0.7 + 0.6 * S.y;\n"
		"  float sw = 0.7 * sin(T * sf + S.y * 6.28 - P.z * 0.002) + 0.3 * sin(T * sf * 2.3 + S.y * 11.0 - P.z * 0.004);\n"
		"  return float3(dir * (sp * (0.5 + 0.5 * sw)) + side * (sp * 0.35 * sin(T * sf * 0.8 + S.y * 9.0)), 0.0);\n"
		"}\n"
		"float Hc = max(H * max(length(Up), 0.01), 10.0);\n"
		"float h = max((P.z - O.z) * (1.0 - 2.0 * Hang), 0.0);\n"
		"float hn = saturate(h / Hc);\n"
		"float g = saturate(0.5 + 0.5 * sin(dot(O.xy, dir) * B.x - A.w + 0.8 * sin(dot(O.xy, side) * B.x * 0.37)));\n"
		"g = g * g * g;\n"
		"float push = s * (1.0 + B.y * g);\n"
		"float f = 2.2 / sqrt(max(Hc / 100.0, 0.2));\n"
		"float ph = dot(O.xy, float2(0.0131, 0.0173));\n"
		"float sway = 0.7 * sin(T * f + ph) + 0.3 * sin(T * f * 2.37 + ph * 1.9);\n"
		"float bend = Flex * Hc * hn * hn * push;\n"
		"float2 lean = dir * bend * (0.75 + 0.35 * sway) + side * bend * 0.18 * sin(T * f * 0.83 + ph * 2.1);\n"
		"float d = length(lean);\n"
		"float dmax = 0.8 * h;\n"
		"if (d > dmax) { lean *= dmax / max(d, 0.001); d = dmax; }\n"
		"float3 off = float3(lean, (2.0 * Hang - 1.0) * d * d / max(2.0 * h, 1.0));\n"
		"float rn = saturate(length(P.xy - O.xy) / (0.35 * Hc));\n"
		"float bw = Branch * rn * sqrt(rn) * (0.3 + 0.7 * hn) * saturate(h / (0.06 * Hc));\n"  // roots and buttresses hold still
		"float bp = dot(P, float3(0.021, 0.017, 0.013)) + ph;\n"
		"float bob = 0.7 * sin(T * f * 2.6 + bp) + 0.3 * sin(T * f * 4.5 + bp * 1.3);\n"
		"float ba = bw * min(push, 3.0) * (4.0 + 0.008 * Hc);\n"
		"off += float3(dir * (0.5 * bob + 0.6), bob) * ba;\n"
		"float lw = Leaf * max(hn * (1.0 - saturate(Branch)), rn);\n"
		"float lp = dot(P, float3(0.37, 0.29, 0.41));\n"
		"float la = lw * min(push, 3.0) * 1.1;\n"
		"off += float3(sin(T * 11.0 + lp), cos(T * 9.0 + lp * 1.3) * 0.6, sin(T * 13.0 + lp * 0.7)) * la;\n"
		"return off;\n");

	// The shuttle's downwash (docs/design/shuttle-draw.md): each Wash is (x, y, radius, strength) in world cm, written by
	// UShuttleSubsystem into MPC_Wind; plants inside the radius lean away from the middle and flutter, the more the
	// nearer and the taller. O is the plant's foot, P the pixel, T the time.
	const TCHAR* const FolDownwashCode = TEXT(
		"float3 acc = 0;\n"
		"float h = max(P.z - O.z, 0.0) / 100.0;\n"
		"float4 W[2] = { W0, W1 };\n"
		"for (int i = 0; i < 2; ++i) {\n"
		"  float2 d = O.xy - W[i].xy;\n"
		"  float r = length(d);\n"
		"  float f = saturate(1.0 - r / max(W[i].z, 1.0)) * W[i].w;\n"
		"  float2 dir = r > 1.0 ? d / r : float2(1.0, 0.0);\n"
		"  float flutter = 0.65 + 0.35 * sin(T * 14.0 + dot(O.xy, float2(0.051, 0.073)));\n"
		"  acc.xy += dir * (f * flutter * h * min(h, 1.5) * 60.0);\n"
		"  acc.z -= f * h * h * 10.0;\n"
		"}\n"
		"return acc * Amount;\n");

	// Plants give way (docs/design/plant-touch.md): UGroundTouchSubsystem writes up to 16 touches into MPC_Wind, TouchN.x how
	// many. TouchA = (x, y, z, radius) in world cm; TouchB = (push, height in cm, shake x, shake y). With a height it is a
	// body: leaves within reach of it part round it, short plants whole and tall ones by their branches only. Without one,
	// whole plants inside the radius are flung out from the middle (push: a blast, below 0 swinging back) or swung along the
	// shake (a tree under the axe). P, O, Up, H, Flex, Branch, Hang and Amount as in the wind.
	constexpr int32 FolTouches = 16;  // colony::PlantTouch::kSlots
	const TCHAR* const FolTouchCode = TEXT(
		"int count = min((int)(N.x + 0.5), 16);\n"
		"if (count < 1 || Amount <= 0.0) return float3(0, 0, 0);\n"
		"float4 TA[16] = { A0, A1, A2, A3, A4, A5, A6, A7, A8, A9, A10, A11, A12, A13, A14, A15 };\n"
		"float4 TB[16] = { B0, B1, B2, B3, B4, B5, B6, B7, B8, B9, B10, B11, B12, B13, B14, B15 };\n"
		"float Hc = max(H * max(length(Up), 0.01), 10.0);\n"
		"float h = max((P.z - O.z) * (1.0 - 2.0 * Hang), 0.0);\n"
		"float hn = saturate(h / Hc);\n"
		"float rn = saturate(length(P.xy - O.xy) / (0.35 * Hc));\n"
		"float soft = lerp(1.0, saturate(Branch) * rn * 0.7, saturate((Hc - 130.0) / 130.0));\n"
		"float2 lean = 0;\n"
		"[loop] for (int i = 0; i < count; ++i) {\n"
		"  float4 a = TA[i];\n"
		"  float4 b = TB[i];\n"
		"  if (a.w < 1.0) continue;\n"
		"  if (b.y > 0.0) {\n"
		"    float2 d = P.xy - a.xy;\n"
		"    float r = length(d);\n"
		"    float f = saturate(1.0 - r / a.w);\n"
		"    float z = P.z - a.z;\n"
		"    float within = saturate(1.25 - z / b.y) * saturate((z + 80.0) / 40.0);\n"
		"    float2 dir = d / max(r, 1.0);\n"
		"    lean += dir * (b.x * f * a.w * 0.65 * saturate(h / 35.0) * within * soft);\n"
		"  } else {\n"
		"    float2 d = O.xy - a.xy;\n"
		"    float r = length(d);\n"
		"    float level = saturate(4.0 - abs(O.z - a.z) / 100.0);\n"
		"    float f = saturate(1.0 - r / a.w);\n"
		"    float bend = Hc * hn * hn * level;\n"
		"    lean += d / max(r, 1.0) * (b.x * f * min(Flex * 2.5, 0.6) * bend);\n"
		"    lean += b.zw * (step(r, a.w) * Flex * 0.6 * bend);\n"
		"  }\n"
		"}\n"
		"float l = length(lean);\n"
		"float most = 0.85 * h;\n"
		"if (l > most) { lean *= most / max(l, 0.001); l = most; }\n"
		"return float3(lean, (2.0 * Hang - 1.0) * l * l / max(2.0 * h, 1.0)) * Amount;\n");

	bool FolSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	UMaterialExpressionTextureSampleParameter2D* FolTexture(UMaterial* Material, const TCHAR* Name, EMaterialSamplerType Type, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionTextureSampleParameter2D>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureSampleParameter2D::StaticClass(), -800, Y));
		Node->ParameterName = Name;
		Node->SamplerType = Type;
		return Node;
	}

	UMaterialExpressionScalarParameter* FolScalar(UMaterial* Material, const TCHAR* Name, float Value, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -800, Y));
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		return Node;
	}

	UMaterialExpressionCustom* FolCustom(UMaterial* Material, const TCHAR* Description, ECustomMaterialOutputType Output, const FString& Code, int32 Y)
	{
		auto* Custom = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -300, Y));
		Custom->Description = Description;
		Custom->OutputType = Output;
		Custom->Code = Code;
		Custom->Inputs.Reset();
		return Custom;
	}

	void FolInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 Output = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(Output, From);
	}

	/** A collection of vectors, made once (the game writes them every frame). */
	UMaterialParameterCollection* FolCollection(const TCHAR* AssetName, std::initializer_list<const TCHAR*> Names, const FLinearColor& Default)
	{
		const FString Path = FString(FolFolder) / AssetName;
		UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, *(Path + TEXT(".") + AssetName), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Collection)
		{
			IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
			Collection = Cast<UMaterialParameterCollection>(Tools.CreateAsset(AssetName, FolFolder, UMaterialParameterCollection::StaticClass(), NewObject<UMaterialParameterCollectionFactoryNew>()));
		}
		if (!Collection)
		{
			return nullptr;
		}
		for (const TCHAR* Name : Names)
		{
			if (!Collection->GetParameterId(FName(Name)).IsValid())
			{
				FCollectionVectorParameter& Parameter = Collection->VectorParameters.AddDefaulted_GetRef();
				Parameter.ParameterName = FName(Name);
				Parameter.DefaultValue = Default;
			}
		}
		Collection->PostEditChange();
		FolSave(Collection);
		return Collection;
	}

	/** Two Wash vectors (UShuttleSubsystem), kept in MPC_Wind: a material may read two collections at most, and the wet look
	 *  (UWetLookCommandlet) adds MPC_Weather. With a third the engine drew every plant with its plain default material. */
	UMaterialParameterCollection* FolDownwashCollection()
	{
		return FolCollection(TEXT("MPC_Wind"), {TEXT("Wash0"), TEXT("Wash1")}, FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
	}

	/** MPC_Wind: WindA and WindB (UWindSubsystem). The default is a gentle breeze along +Y with no gust waves moving. The
	 *  touches live in it too, as a material may read two collections at most; so does the loose cloth's clock (ClothShared.h,
	 *  UClothSubsystem), hanging still until the game says otherwise. */
	UMaterialParameterCollection* FolWindCollection()
	{
		FolCollection(TEXT("MPC_Wind"), {TEXT("ClothGo")}, FLinearColor(0.0f, 0.0f, 1.0f, 0.0f));
		FolCollection(TEXT("MPC_Wind"), {TEXT("StormA"), TEXT("StormB")}, FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
		return FolCollection(TEXT("MPC_Wind"), {TEXT("WindA"), TEXT("WindB")}, FLinearColor(0.0f, 1.0f, 0.6f, 0.0f));
	}

	UMaterialExpressionCollectionParameter* FolCollectionParam(UMaterial* Material, UMaterialParameterCollection* Collection, const TCHAR* Name, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionCollectionParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCollectionParameter::StaticClass(), -800, Y));
		Node->Collection = Collection;
		Node->ParameterName = FName(Name);
		Node->ParameterId = Collection->GetParameterId(FName(Name));
		return Node;
	}

	/**
	 * The wind's offset (FolWindCode) on a material, from MPC_Wind and its plant parameters: Plant Height (cm, the mesh's
	 * own), Flex, Branch, Leaf and Wind Amount (0: holds still). Null without the collection.
	 */
	UMaterialExpression* FolWindOffset(UMaterial* Material, int32 Y)
	{
		UMaterialParameterCollection* Collection = FolWindCollection();
		if (!Collection)
		{
			return nullptr;
		}
		auto* Wind = FolCustom(Material, TEXT("FoliageWind"), CMOT_Float3, FolWindCode, Y);
		FolInput(Wind, TEXT("P"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionWorldPosition::StaticClass(), -800, Y));
		FolInput(Wind, TEXT("O"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionObjectPositionWS::StaticClass(), -800, Y + 60));
		FolInput(Wind, TEXT("T"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTime::StaticClass(), -800, Y + 120));
		FolInput(Wind, TEXT("A"), FolCollectionParam(Material, Collection, TEXT("WindA"), Y + 180));
		FolInput(Wind, TEXT("B"), FolCollectionParam(Material, Collection, TEXT("WindB"), Y + 240));
		FolInput(Wind, TEXT("StormA"), FolCollectionParam(Material, Collection, TEXT("StormA"), Y + 840));
		FolInput(Wind, TEXT("StormB"), FolCollectionParam(Material, Collection, TEXT("StormB"), Y + 900));
		// The plant's up axis in the world: its length is the instance's scale (plants are scaled to their fit height).
		auto* UpConst = Cast<UMaterialExpressionConstant3Vector>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionConstant3Vector::StaticClass(), -1000, Y + 300));
		UpConst->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
		auto* Up = Cast<UMaterialExpressionTransform>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTransform::StaticClass(), -800, Y + 300));
		Up->TransformSourceType = TRANSFORMSOURCE_Local;
		Up->TransformType = TRANSFORM_World;
		Up->Input.Connect(0, UpConst);
		FolInput(Wind, TEXT("Up"), Up);
		FolInput(Wind, TEXT("H"), FolScalar(Material, TEXT("Plant Height"), 100.0f, Y + 360));
		FolInput(Wind, TEXT("Flex"), FolScalar(Material, TEXT("Flex"), 0.15f, Y + 420));
		FolInput(Wind, TEXT("Branch"), FolScalar(Material, TEXT("Branch"), 0.0f, Y + 480));
		FolInput(Wind, TEXT("Leaf"), FolScalar(Material, TEXT("Leaf"), 1.0f, Y + 540));
		FolInput(Wind, TEXT("Amount"), FolScalar(Material, TEXT("Wind Amount"), 1.0f, Y + 600));
		FolInput(Wind, TEXT("Hang"), FolScalar(Material, TEXT("Hang"), 0.0f, Y + 660));
		FolInput(Wind, TEXT("Strand"), FolScalar(Material, TEXT("Strand"), 0.0f, Y + 720));
		auto* Swing = Cast<UMaterialExpressionTextureCoordinate>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -800, Y + 780));
		Swing->CoordinateIndex = 1;
		FolInput(Wind, TEXT("S"), Swing);
		return Wind;
	}

	/** Another vector of a collection that is there already, zero until the game writes it. */
	void FolAddVector(UMaterialParameterCollection* Collection, const FString& Name)
	{
		if (!Collection->GetParameterId(FName(*Name)).IsValid())
		{
			FCollectionVectorParameter& Parameter = Collection->VectorParameters.AddDefaulted_GetRef();
			Parameter.ParameterName = FName(*Name);
			Parameter.DefaultValue = FLinearColor(0.0f, 0.0f, 0.0f, 0.0f);
		}
	}

	/** `Offset` with the touches' own added (FolTouchCode), or as it was without the collection. */
	UMaterialExpression* FolWithTouch(UMaterial* Material, UMaterialExpression* Offset, int32 Y)
	{
		UMaterialParameterCollection* Collection = Offset ? FolWindCollection() : nullptr;
		if (!Collection)
		{
			return Offset;
		}
		if (!Collection->GetParameterId(TEXT("TouchN")).IsValid())
		{
			FolAddVector(Collection, TEXT("TouchN"));
			for (int32 I = 0; I < FolTouches; ++I)
			{
				FolAddVector(Collection, FString::Printf(TEXT("TouchA%d"), I));
				FolAddVector(Collection, FString::Printf(TEXT("TouchB%d"), I));
			}
			Collection->PostEditChange();
			FolSave(Collection);
		}
		auto* Touch = FolCustom(Material, TEXT("FoliageTouch"), CMOT_Float3, FolTouchCode, Y);
		FolInput(Touch, TEXT("P"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionWorldPosition::StaticClass(), -1200, Y));
		FolInput(Touch, TEXT("O"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionObjectPositionWS::StaticClass(), -1200, Y + 60));
		auto* UpConst = Cast<UMaterialExpressionConstant3Vector>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionConstant3Vector::StaticClass(), -1400, Y + 120));
		UpConst->Constant = FLinearColor(0.0f, 0.0f, 1.0f);
		auto* Up = Cast<UMaterialExpressionTransform>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTransform::StaticClass(), -1200, Y + 120));
		Up->TransformSourceType = TRANSFORMSOURCE_Local;
		Up->TransformType = TRANSFORM_World;
		Up->Input.Connect(0, UpConst);
		FolInput(Touch, TEXT("Up"), Up);
		FolInput(Touch, TEXT("H"), FolScalar(Material, TEXT("Plant Height"), 100.0f, Y + 180));
		FolInput(Touch, TEXT("Flex"), FolScalar(Material, TEXT("Flex"), 0.15f, Y + 240));
		FolInput(Touch, TEXT("Branch"), FolScalar(Material, TEXT("Branch"), 0.0f, Y + 300));
		FolInput(Touch, TEXT("Amount"), FolScalar(Material, TEXT("Wind Amount"), 1.0f, Y + 360));
		FolInput(Touch, TEXT("Hang"), FolScalar(Material, TEXT("Hang"), 0.0f, Y + 420));
		FolInput(Touch, TEXT("N"), FolCollectionParam(Material, Collection, TEXT("TouchN"), Y + 480));
		for (int32 I = 0; I < FolTouches; ++I)
		{
			FolInput(Touch, *FString::Printf(TEXT("A%d"), I), FolCollectionParam(Material, Collection, *FString::Printf(TEXT("TouchA%d"), I), Y + 540 + I * 60));
			FolInput(Touch, *FString::Printf(TEXT("B%d"), I), FolCollectionParam(Material, Collection, *FString::Printf(TEXT("TouchB%d"), I), Y + 1500 + I * 60));
		}
		auto* Sum = Cast<UMaterialExpressionAdd>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionAdd::StaticClass(), -50, Y));
		Sum->A.Connect(0, Offset);
		Sum->B.Connect(0, Touch);
		return Sum;
	}

	/** The master. Its texture parameters start with one plant's virtual textures (every Megascans texture is one). */
	UMaterial* FolMakeMaster(const TCHAR* Name, bool bVirtual, UTexture* Albedo, UTexture* Normal, UTexture* Art, UTexture* Translucency)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, FolFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		Material->BlendMode = BLEND_Masked;
		Material->TwoSided = true;
		Material->SetShadingModel(MSM_TwoSidedFoliage);
		Material->OpacityMaskClipValue = 0.33f;
		Material->bUsedWithInstancedStaticMeshes = true;
		Material->bUsedWithNanite = true;

		auto* AlbedoNode = FolTexture(Material, TEXT("Albedo"), bVirtual ? SAMPLERTYPE_VirtualColor : SAMPLERTYPE_Color, 0);
		AlbedoNode->Texture = Albedo;
		auto* NormalNode = FolTexture(Material, TEXT("Normal"), bVirtual ? SAMPLERTYPE_VirtualNormal : SAMPLERTYPE_Normal, 300);
		NormalNode->Texture = Normal;
		auto* ArtNode = FolTexture(Material, TEXT("ART"), bVirtual ? SAMPLERTYPE_VirtualMasks : SAMPLERTYPE_Masks, 600);
		ArtNode->Texture = Art;
		auto* TransNode = FolTexture(Material, TEXT("Translucency"), bVirtual ? SAMPLERTYPE_VirtualColor : SAMPLERTYPE_Color, 900);
		TransNode->Texture = Translucency ? Translucency : Albedo;

		// Colour (times a tint) and opacity from the albedo's alpha (UseOpacity 0 for plants made without one).
		auto* Surface = FolCustom(Material, TEXT("FoliageSurface"), CMOT_Float4, TEXT(
			"float3 c = lerp(A.rgb, dot(A.rgb, float3(0.2126, 0.7152, 0.0722)) * DryColour.rgb, Dry) * Tint;\n"
			// No two plants quite the same green: each a little lighter or darker, yellower or bluer, by where it stands.
			"float2 k = frac(sin(float2(dot(floor(O.xy * 0.1), float2(12.9898, 78.233)), dot(floor(O.xy * 0.1), float2(39.346, 11.135)))) * 43758.5453);\n"
			"c *= lerp(float3(1, 1, 1), (0.84 + 0.32 * k.x) * lerp(float3(0.95, 1.0, 1.08), float3(1.10, 1.01, 0.82), k.y), Vary);\n"
			"float o = lerp(1.0, A.a, UseOpacity);\n"
			"return float4(c, o);\n"), 0);
		FolInput(Surface, TEXT("A"), AlbedoNode, 5);  // RGBA
		FolInput(Surface, TEXT("O"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionObjectPositionWS::StaticClass(), -1000, 100));
		FolInput(Surface, TEXT("Vary"), FolScalar(Material, TEXT("Plant Variation"), 1.0f, 180));
		FolInput(Surface, TEXT("Tint"), FolScalar(Material, TEXT("Brightness"), 0.8f, 150));
		FolInput(Surface, TEXT("UseOpacity"), FolScalar(Material, TEXT("UseOpacity"), 1.0f, 200));
		// Withered, young or lichen-grey leaves (PlantArt): this share of the colour gives way to the dry colour times its brightness.
		UMaterialExpression* Dry = FolScalar(Material, TEXT("Dry"), 0.0f, 210);
		auto* DryColour = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -1000, 210));
		DryColour->ParameterName = TEXT("Dry Colour");
		DryColour->DefaultValue = FLinearColor::White;
		FolInput(Surface, TEXT("Dry"), Dry);
		FolInput(Surface, TEXT("DryColour"), DryColour);
		auto* Rgb = Cast<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionComponentMask::StaticClass(), 0, 0));
		Rgb->R = Rgb->G = Rgb->B = 1;
		Rgb->A = 0;
		Rgb->Input.Connect(0, Surface);
		auto* Alpha = Cast<UMaterialExpressionComponentMask>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionComponentMask::StaticClass(), 0, 100));
		Alpha->R = Alpha->G = Alpha->B = 0;
		Alpha->A = 1;
		Alpha->Input.Connect(0, Surface);

		// Light through the leaves: the translucency map times the albedo, a little.
		auto* Through = FolCustom(Material, TEXT("FoliageThrough"), CMOT_Float3, TEXT(
			"float3 lum = float3(0.2126, 0.7152, 0.0722);\n"
			"float3 t = lerp(T.rgb, dot(T.rgb, lum) * DryColour.rgb, Dry);\n"
			"float3 a = lerp(A.rgb, dot(A.rgb, lum) * DryColour.rgb, Dry);\n"
			"return t * a * Amount * (0.4 + 0.6 * lerp(ART.b, 1.0, RoughOnly));\n"), 900);
		// 1 for texture sets whose third map holds roughness alone (the plant library's): no shade or thickness in it.
		UMaterialExpression* const RoughOnly = FolScalar(Material, TEXT("Rough Map Only"), 0.0f, 1050);
		FolInput(Through, TEXT("RoughOnly"), RoughOnly);
		FolInput(Through, TEXT("Dry"), Dry);
		FolInput(Through, TEXT("DryColour"), DryColour);
		FolInput(Through, TEXT("T"), TransNode, 0);
		FolInput(Through, TEXT("A"), AlbedoNode, 0);
		FolInput(Through, TEXT("ART"), ArtNode, 0);
		FolInput(Through, TEXT("Amount"), FolScalar(Material, TEXT("Translucency Amount"), 0.25f, 1000));

		auto* Rough = FolCustom(Material, TEXT("FoliageRough"), CMOT_Float1, TEXT("return saturate(ART.g * Scale);\n"), 600);
		FolInput(Rough, TEXT("ART"), ArtNode, 0);
		FolInput(Rough, TEXT("Scale"), FolScalar(Material, TEXT("Roughness Scale"), 1.0f, 700));
		auto* Ao = FolCustom(Material, TEXT("FoliageAO"), CMOT_Float1, TEXT("return lerp(ART.r, 1.0, RoughOnly);\n"), 750);
		FolInput(Ao, TEXT("RoughOnly"), RoughOnly);
		FolInput(Ao, TEXT("ART"), ArtNode, 0);

		UMaterialExpression* Wind = FolWindOffset(Material, 1200);

		UMaterialEditingLibrary::ConnectMaterialProperty(Rgb, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Alpha, TEXT(""), MP_OpacityMask);
		UMaterialEditingLibrary::ConnectMaterialProperty(NormalNode, TEXT("RGB"), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		// Waxy, not wet: at the default 0.5 a sunlit crown turns grey with sky.
		UMaterialEditingLibrary::ConnectMaterialProperty(FolScalar(Material, TEXT("Leaf Specular"), 0.25f, 1100), TEXT(""), MP_Specular);
		UMaterialEditingLibrary::ConnectMaterialProperty(Ao, TEXT(""), MP_AmbientOcclusion);
		UMaterialEditingLibrary::ConnectMaterialProperty(Through, TEXT(""), MP_SubsurfaceColor);
		// The shuttle's downwash on top of the wind (none without MPC_Wind).
		UMaterialExpression* Offset = Wind;
		UMaterialParameterCollection* Collection = Wind ? FolDownwashCollection() : nullptr;
		if (Collection)
		{
			auto* Wash = FolCustom(Material, TEXT("FoliageDownwash"), CMOT_Float3, FolDownwashCode, 1900);
			FolInput(Wash, TEXT("P"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionWorldPosition::StaticClass(), -800, 1600));
			FolInput(Wash, TEXT("O"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionObjectPositionWS::StaticClass(), -800, 1660));
			FolInput(Wash, TEXT("T"), UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTime::StaticClass(), -800, 1720));
			FolInput(Wash, TEXT("W0"), FolCollectionParam(Material, Collection, TEXT("Wash0"), 1980));
			FolInput(Wash, TEXT("W1"), FolCollectionParam(Material, Collection, TEXT("Wash1"), 2040));
			FolInput(Wash, TEXT("Amount"), FolScalar(Material, TEXT("Downwash Amount"), 1.0f, 1900));
			auto* Sum = Cast<UMaterialExpressionAdd>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionAdd::StaticClass(), -100, 1400));
			Sum->A.Connect(0, Wind);
			Sum->B.Connect(0, Wash);
			Offset = Sum;
		}
		Offset = FolWithTouch(Material, Offset, 2400);
		if (Offset)
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(Offset, TEXT(""), MP_WorldPositionOffset);
		}
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	/**
	 * How tall the plants are that use each material, so the wind knows where a point is on its plant: materials that share
	 * a mesh are joined (a tree's bark and leaves get the same height, so they bend together), and each group takes its
	 * tallest mesh's height in cm (unscaled; the instance's scale is applied in the material).
	 */
	struct FFolHeights
	{
		TMap<FString, FString> Parent;
		TMap<FString, float> Tallest;

		FString Root(const FString& Name)
		{
			FString At = Name;
			while (const FString* Up = Parent.Find(At))
			{
				if (*Up == At)
				{
					break;
				}
				At = *Up;
			}
			return At;
		}
		void AddMesh(const UStaticMesh& Mesh)
		{
			const float Height = static_cast<float>(Mesh.GetBounds().GetBox().Max.Z);
			FString First;
			for (int32 Slot = 0; Slot < Mesh.GetStaticMaterials().Num(); ++Slot)
			{
				const UMaterialInterface* Material = Mesh.GetMaterial(Slot);
				if (!Material)
				{
					continue;
				}
				const FString Name = Material->GetName();
				if (!Parent.Contains(Name))
				{
					Parent.Add(Name, Name);
				}
				const FString R = Root(Name);
				if (First.IsEmpty())
				{
					First = R;
				}
				else if (R != First)
				{
					Parent.Add(R, First);
					Tallest.FindOrAdd(First) = FMath::Max(Tallest.FindRef(First), Tallest.FindRef(R));
				}
			}
			if (!First.IsEmpty())
			{
				Tallest.FindOrAdd(First) = FMath::Max(Tallest.FindRef(First), Height);
			}
		}
		/** The height in cm of the plants a material is on, 0 if none was seen. */
		float Of(const FString& Material)
		{
			return Parent.Contains(Material) ? Tallest.FindRef(Root(Material)) : 0.0f;
		}
	};

	/** Sets the wind's plant parameters on an instance: a plant this tall bends this much (grass a lot, trees a little). */
	void FolSetWind(UMaterialInstanceConstant* Instance, float HeightCm, float Leaf, float Amount)
	{
		const float H = FMath::Max(HeightCm, 10.0f);
		const float T = FMath::Clamp((FMath::Loge(H) - FMath::Loge(80.0f)) / (FMath::Loge(800.0f) - FMath::Loge(80.0f)), 0.0f, 1.0f);
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("Plant Height"), H);
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("Flex"), FMath::Lerp(0.3f, 0.025f, T));
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("Branch"), FMath::Clamp((H - 100.0f) / 250.0f, 0.0f, 1.0f));
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("Leaf"), Leaf);
		UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("Wind Amount"), Amount);
	}

	/** M_PlantShapes: the plants made from shapes (pine, cactus, agave) in their vertex colours, swaying in the wind. */
	UMaterial* FolMakeShapes()
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_PlantShapes"), FolFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		Material->bUsedWithInstancedStaticMeshes = true;
		Material->bUsedWithNanite = true;
		auto* Colour = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVertexColor::StaticClass(), -300, 0);
		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, TEXT(""), MP_BaseColor);
		auto* Rough = FolScalar(Material, TEXT("Roughness"), 0.85f, 100);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		if (UMaterialExpression* Wind = FolWithTouch(Material, FolWindOffset(Material, 300), 1200))
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(Wind, TEXT(""), MP_WorldPositionOffset);
		}
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	UTexture* FolParam(UMaterialInstanceConstant* Instance, const TCHAR* Name)
	{
		UTexture* Texture = nullptr;
		Instance->GetTextureParameterValue(FMaterialParameterInfo(Name), Texture);
		return Texture;
	}
}

UFoliageMaterialsCommandlet::UFoliageMaterialsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UFoliageMaterialsCommandlet::Main(const FString& Params)
{
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.SearchAllAssets(true);
	TArray<FAssetData> Found;
	Registry.GetAssetsByPath(FName(FolPlants), Found, true);
	TArray<UMaterialInstanceConstant*> Sources;
	FFolHeights PlantHeights;
	for (const FAssetData& Asset : Found)
	{
		if (Asset.AssetClassPath == UStaticMesh::StaticClass()->GetClassPathName())
		{
			if (const UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset()))
			{
				PlantHeights.AddMesh(*Mesh);
			}
			continue;
		}
		if (Asset.AssetClassPath == UMaterialInstanceConstant::StaticClass()->GetClassPathName())
		{
			if (UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Asset.GetAsset()))
			{
				Sources.Add(Instance);
			}
		}
	}
	if (Sources.IsEmpty())
	{
		UE_LOG(LogFoliageMaterials, Error, TEXT("No material instances under %s: run tools/electric_dreams.ps1"), FolPlants);
		return 1;
	}
	// Start clean: saving over the last run's files fails while they exist.
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(FolFolder), false, true);

	UMaterialInstanceConstant* First = nullptr;
	for (UMaterialInstanceConstant* Source : Sources)
	{
		if (FolParam(Source, TEXT("Albedo")) && FolParam(Source, TEXT("Normal")) && FolParam(Source, TEXT("ART")))
		{
			First = Source;
			break;
		}
	}
	if (!First)
	{
		UE_LOG(LogFoliageMaterials, Error, TEXT("No plant instance has Albedo, Normal and ART textures"));
		return 1;
	}
	UMaterial* Master = FolMakeMaster(TEXT("M_Foliage"), true, FolParam(First, TEXT("Albedo")), FolParam(First, TEXT("Normal")), FolParam(First, TEXT("ART")), FolParam(First, TEXT("Translucency")));
	if (!Master)
	{
		return 1;
	}
	// The L6 trees (TreeArt commandlet, run before this) have ordinary textures: a second master samples those.
	TArray<FAssetData> TreeTextures;
	Registry.GetAssetsByPath(FName(TEXT("/Game/Rim3D/Generated/Trees")), TreeTextures, true);
	UTexture* AnyTree[3] = {nullptr, nullptr, nullptr};
	TMap<FString, UTexture*> TreeTex;
	for (const FAssetData& Asset : TreeTextures)
	{
		if (UTexture* Texture = Asset.AssetClassPath == UTexture2D::StaticClass()->GetClassPathName() ? Cast<UTexture>(Asset.GetAsset()) : nullptr)
		{
			const FString Name = Texture->GetName();
			const int32 Kind = Name.Contains(TEXT("_nor")) ? 1 : (Name.Contains(TEXT("_rough")) ? 2 : (Name.Contains(TEXT("_diff")) ? 0 : -1));
			if (Kind < 0)
			{
				continue;
			}
			// Set each up the way the master reads it (the glTF import guesses).
			Texture->VirtualTextureStreaming = false;
			Texture->CompressionSettings = Kind == 1 ? TC_Normalmap : (Kind == 2 ? TC_Masks : TC_Default);
			Texture->SRGB = Kind == 0;
			Texture->PostEditChange();
			FolSave(Texture);
			AnyTree[Kind] = AnyTree[Kind] ? AnyTree[Kind] : Texture;
			TreeTex.Add(Name, Texture);
		}
	}
	UMaterial* Shapes = FolMakeShapes();
	UMaterial* TreeMaster = AnyTree[0] && AnyTree[1] && AnyTree[2] ? FolMakeMaster(TEXT("M_FoliageTex"), false, AnyTree[0], AnyTree[1], AnyTree[2], AnyTree[0]) : nullptr;
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	bool bErrors = false;
	for (UMaterial* Made : {Master, Shapes, TreeMaster})
	{
		const FMaterialResource* Resource = Made ? Made->GetMaterialResource(GMaxRHIShaderPlatform) : nullptr;
		for (const FString& Error : Resource ? Resource->GetCompileErrors() : TArray<FString>())
		{
			UE_LOG(LogFoliageMaterials, Error, TEXT("Material %s: %s"), *Made->GetName(), *Error);
			bErrors = true;
		}
	}
	bool bSaved = FolSave(Master) && (!TreeMaster || FolSave(TreeMaster)) && Shapes && FolSave(Shapes);

	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Made = 0;
	for (UMaterialInstanceConstant* Source : Sources)
	{
		UTexture* Albedo = FolParam(Source, TEXT("Albedo"));
		if (!Albedo)
		{
			UE_LOG(LogFoliageMaterials, Display, TEXT("%s: no Albedo texture, skipped"), *Source->GetName());
			continue;
		}
		UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
		Factory->InitialParent = Master;
		UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(Source->GetName() + TEXT("_R3D"), FolFolder, UMaterialInstanceConstant::StaticClass(), Factory));
		if (!Instance)
		{
			continue;
		}
		UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("Albedo"), Albedo);
		for (const TCHAR* Name : {TEXT("Normal"), TEXT("ART"), TEXT("Translucency")})
		{
			if (UTexture* Texture = FolParam(Source, Name))
			{
				UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, Name, Texture);
			}
		}
		// The sample's "no opacity" masters are for broad leaves drawn solid.
		const FString ParentName = Source->Parent ? Source->Parent->GetName() : FString();
		if (ParentName.Contains(TEXT("NoOpacity")))
		{
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("UseOpacity"), 0.0f);
		}
		// The wind by the plant's height; plants the sample drew without wind (ground cover, moss) stay still here too.
		FolSetWind(Instance, PlantHeights.Of(Source->GetName()), 1.0f, ParentName.Contains(TEXT("NoWPO")) ? 0.0f : 1.0f);
		UMaterialEditingLibrary::UpdateMaterialInstance(Instance);
		bSaved = FolSave(Instance) && bSaved;
		++Made;
	}
	// One instance per tree material slot, named after the slot's material, with the textures named after it
	// (Poly Haven: <material>_diff, _nor_gl, _rough). Leaves are masked and see-through; bark is solid. The whole
	// tree sways a little, all slots alike, so leaves stay on their branches.
	int32 TreeMade = 0;
	TSet<FString> TreeDone; // a rock set's pieces share one material: make its copy once
	TArray<FAssetData> TreeMeshes;
	Registry.GetAssetsByClass(UStaticMesh::StaticClass()->GetClassPathName(), TreeMeshes, true);
	FFolHeights TreeHeights;
	for (const FAssetData& Asset : TreeMeshes)
	{
		if (Asset.PackagePath.ToString().StartsWith(TEXT("/Game/Rim3D/Generated/Trees")))
		{
			if (const UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset()))
			{
				TreeHeights.AddMesh(*Mesh);
			}
		}
	}
	for (const FAssetData& Asset : TreeMeshes)
	{
		if (!TreeMaster || !Asset.PackagePath.ToString().StartsWith(TEXT("/Game/Rim3D/Generated/Trees")))
		{
			continue;
		}
		UStaticMesh* Mesh = Cast<UStaticMesh>(Asset.GetAsset());
		// Trees (a slot with leaves or branch cards) sway; rocks get solid, still copies too: the glTF import's own
		// materials sit on an engine master without the Nanite and instanced usages, so they drew as the default material.
		bool bTree = false;
		for (int32 Slot = 0; Mesh && Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			const FString SlotMaterial = Mesh->GetMaterial(Slot) ? Mesh->GetMaterial(Slot)->GetName() : FString();
			bTree |= SlotMaterial.Contains(TEXT("leaves")) || SlotMaterial.Contains(TEXT("leaf")) || SlotMaterial.Contains(TEXT("branch"));
		}
		for (int32 Slot = 0; Mesh && Slot < Mesh->GetStaticMaterials().Num(); ++Slot)
		{
			UMaterialInterface* Original = Mesh->GetMaterial(Slot);
			if (!Original)
			{
				continue;
			}
			// The textures carry the material's name, or a shorter one (branches -> branch; the trunk often has the model's).
			FString Base = Original->GetName();
			const auto HasDiff = [&TreeTex](const FString& Name)
			{
				for (const TPair<FString, UTexture*>& Pair : TreeTex)
				{
					if (Pair.Key.StartsWith(Name + TEXT("_diff")))
					{
						return true;
					}
				}
				return false;
			};
			const FString MaterialName = Base;
			if (!HasDiff(Base) && HasDiff(Base.Replace(TEXT("branches"), TEXT("branch"))))
			{
				Base = Base.Replace(TEXT("branches"), TEXT("branch"));
			}
			else if (!HasDiff(Base) && HasDiff(Mesh->GetName()))
			{
				Base = Mesh->GetName();
			}
			// A rock set's pieces (rock_moss_set_01_a ...) share the set's textures: drop trailing _parts until one matches.
			for (FString Shorter = MaterialName; !HasDiff(Base) && Shorter.Contains(TEXT("_"));)
			{
				Shorter = Shorter.Left(Shorter.Find(TEXT("_"), ESearchCase::CaseSensitive, ESearchDir::FromEnd));
				if (HasDiff(Shorter))
				{
					Base = Shorter;
				}
			}
			const auto Find = [&TreeTex, &Base](const TCHAR* Suffix) -> UTexture*
			{
				for (const TPair<FString, UTexture*>& Pair : TreeTex)
				{
					if (Pair.Key.StartsWith(Base + Suffix))
					{
						return Pair.Value;
					}
				}
				return nullptr;
			};
			UTexture* Diff = Find(TEXT("_diff"));
			if (!Diff)
			{
				UE_LOG(LogFoliageMaterials, Warning, TEXT("%s: no %s_diff texture"), *Mesh->GetName(), *Base);
				continue;
			}
			if (TreeDone.Contains(MaterialName))
			{
				continue;
			}
			TreeDone.Add(MaterialName);
			UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
			Factory->InitialParent = TreeMaster;
			UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(MaterialName + TEXT("_R3D"), FolFolder, UMaterialInstanceConstant::StaticClass(), Factory));
			if (!Instance)
			{
				continue;
			}
			const bool bLeaves = MaterialName.Contains(TEXT("leaves")) || MaterialName.Contains(TEXT("leaf")) || MaterialName.Contains(TEXT("branch"));
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("Albedo"), Diff);
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("Translucency"), Diff);
			if (UTexture* Nor = Find(TEXT("_nor")))
			{
				UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("Normal"), Nor);
			}
			if (UTexture* Rough = Find(TEXT("_rough")))
			{
				UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("ART"), Rough);
			}
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("UseOpacity"), bLeaves ? 1.0f : 0.0f);
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("Translucency Amount"), bLeaves ? 0.3f : 0.0f);
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, TEXT("Brightness"), 1.0f);
			// Trees bend, bob and flutter (only the leaves flutter); rocks hold still.
			FolSetWind(Instance, TreeHeights.Of(MaterialName), bLeaves ? 1.0f : 0.0f, bTree ? 1.0f : 0.0f);
			UMaterialEditingLibrary::UpdateMaterialInstance(Instance);
			bSaved = FolSave(Instance) && bSaved;
			++TreeMade;
		}
	}
	UE_LOG(LogFoliageMaterials, Display, TEXT("Trees: %d tree materials on M_FoliageTex%s"), TreeMade, TreeMaster ? TEXT("") : TEXT(" (no tree textures found: run the TreeArt commandlet first)"));
	UE_LOG(LogFoliageMaterials, Display, TEXT("%s %s/M_Foliage and %d plant materials (of %d found)%s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), FolFolder, Made, Sources.Num(), bErrors ? TEXT(" (with errors)") : TEXT(""));
	return bSaved && !bErrors ? 0 : 1;
}
