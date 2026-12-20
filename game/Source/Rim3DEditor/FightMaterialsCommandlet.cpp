#include "FightMaterialsCommandlet.h"
#include "GroundMarkerPattern.h"

#include "AssetToolsModule.h"
#include "Factories/MaterialFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionAdd.h"
#include "Materials/MaterialExpressionAppendVector.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant2Vector.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDistance.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionMax.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionNoise.h"
#include "Materials/MaterialExpressionOneMinus.h"
#include "Materials/MaterialExpressionPower.h"
#include "Materials/MaterialExpressionSaturate.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSubtract.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTransformPosition.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Engine/Texture2D.h"

DEFINE_LOG_CATEGORY_STATIC(LogFightMaterials, Log, All);

namespace
{
	const TCHAR* const FightMaterialsFolder = TEXT("/Game/Rim3D/Generated/Fights");
	const TCHAR* const WoundDecalName = TEXT("M_WoundDecal");
	const TCHAR* const BloodSplatName = TEXT("M_BloodSplat");
	// Versioned: a changed sheath gets a new name, so the art step makes it fresh (one that is there is kept).
	const TCHAR* const PlasmaSheathName = TEXT("M_PlasmaSheath3");
	const TCHAR* const ReentryPlasmaName = TEXT("M_ReentryPlasma");
	// Atmospheric entry heating (UEntryFxSubsystem, docs/design/entry-fx.md). Versioned like the sheath above: a changed one
	// gets a new name in EntryFxSubsystem.cpp and here.
	const TCHAR* const EntrySheathName = TEXT("M_EntrySheath");
	const TCHAR* const EntryHullName = TEXT("M_EntryHullHeat");
	const TCHAR* const EntryTrailName = TEXT("M_EntryTrail");
	// The ground marker (docs/design/ground-markers.md), versioned with its pictures (GroundMarkerPattern::kVersion).
	const TCHAR* const GroundMarkerFolder = TEXT("/Game/Rim3D/Generated/Markers");
	const int32 GroundMarkerTextureSize = 1024;

	void FightConnect(UMaterialExpression* From, const TCHAR* FromPin, UMaterialExpression* To, const TCHAR* ToPin)
	{
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(From, FromPin, To, ToPin))
		{
			UE_LOG(LogFightMaterials, Error, TEXT("Could not connect %s to %s pin '%s'"), *From->GetName(), *To->GetName(), ToPin);
		}
	}

	template <typename T>
	T* FightNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	/** A new translucent deferred decal material, or null if it is there already (delete the .uasset to make it again). */
	UMaterial* FightNewDecalMaterial(IAssetTools& Tools, const TCHAR* Name, int32& Failures)
	{
		const FString Package = FString(FightMaterialsFolder) / Name;
		if (FPackageName::DoesPackageExist(Package))
		{
			UE_LOG(LogFightMaterials, Display, TEXT("%s is there already; delete it to make it again"), *Package);
			return nullptr;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, FightMaterialsFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogFightMaterials, Error, TEXT("Could not create %s"), *Package);
			++Failures;
			return nullptr;
		}
		Material->MaterialDomain = MD_DeferredDecal;
		Material->BlendMode = BLEND_Translucent;
		Material->DecalBlendMode = DBM_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		return Material;
	}

	bool FightSave(UMaterial* Material)
	{
		UMaterialEditingLibrary::RecompileMaterial(Material);
		UPackage* Package = Material->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Material, *File, Args);
		UE_LOG(LogFightMaterials, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/** M_WoundDecal: a round soft-edged blob of the `Color` parameter (wounds and pools from gunfire, docs/design/fights.md). */
	void FightMakeWoundDecal(IAssetTools& Tools, int32& Failures)
	{
		UMaterial* Material = FightNewDecalMaterial(Tools, WoundDecalName, Failures);
		if (!Material)
		{
			return;
		}
		// Colour: a vector parameter.
		auto* Color = FightNode<UMaterialExpressionVectorParameter>(Material, -900, -200);
		Color->ParameterName = TEXT("Color");
		Color->DefaultValue = FLinearColor(0.2f, 0.008f, 0.008f, 1.0f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Color, TEXT("RGB"), MP_BaseColor);

		auto* Roughness = FightNode<UMaterialExpressionConstant>(Material, -900, 0);
		Roughness->R = 0.3f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Roughness, TEXT(""), MP_Roughness);

		// Opacity: 1 in the middle of the decal's picture, 0 at the edge, 1 - 2.1 x the distance from the middle, softened.
		auto* UV = FightNode<UMaterialExpressionTextureCoordinate>(Material, -1100, 200);
		auto* Middle = FightNode<UMaterialExpressionConstant2Vector>(Material, -1100, 350);
		Middle->R = 0.5f;
		Middle->G = 0.5f;
		auto* Distance = FightNode<UMaterialExpressionDistance>(Material, -900, 250);
		FightConnect(UV, TEXT(""), Distance, TEXT("A"));
		FightConnect(Middle, TEXT(""), Distance, TEXT("B"));
		auto* Widen = FightNode<UMaterialExpressionConstant>(Material, -900, 400);
		Widen->R = 2.1f;
		auto* Scaled = FightNode<UMaterialExpressionMultiply>(Material, -700, 250);
		FightConnect(Distance, TEXT(""), Scaled, TEXT("A"));
		FightConnect(Widen, TEXT(""), Scaled, TEXT("B"));
		auto* Inverse = FightNode<UMaterialExpressionOneMinus>(Material, -550, 250);
		FightConnect(Scaled, TEXT(""), Inverse, TEXT(""));
		auto* Clamp = FightNode<UMaterialExpressionSaturate>(Material, -400, 250);
		FightConnect(Inverse, TEXT(""), Clamp, TEXT(""));
		auto* Blob = FightNode<UMaterialExpressionPower>(Material, -250, 250);
		FightConnect(Clamp, TEXT(""), Blob, TEXT("Base"));
		Blob->ConstExponent = 0.4f;
		auto* Strength = FightNode<UMaterialExpressionScalarParameter>(Material, -250, 400);
		Strength->ParameterName = TEXT("Opacity");
		Strength->DefaultValue = 1.0f;
		auto* Opacity = FightNode<UMaterialExpressionMultiply>(Material, -100, 300);
		FightConnect(Blob, TEXT(""), Opacity, TEXT("A"));
		FightConnect(Strength, TEXT(""), Opacity, TEXT("B"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Opacity, TEXT(""), MP_Opacity);
		Failures += FightSave(Material) ? 0 : 1;
	}

	/**
	 * M_BloodSplat (the creator's fight demo, docs/design/creator-weapons.md): a splash of blood with a ragged, sharp
	 * edge and small drops thrown off around it, different for every `Seed`. `Color` and `Roughness` are set from how
	 * dry it is (wet: redder and glossy; dry: near black and dull); `Opacity` multiplies it.
	 */
	void FightMakeBloodSplat(IAssetTools& Tools, int32& Failures)
	{
		UMaterial* Material = FightNewDecalMaterial(Tools, BloodSplatName, Failures);
		if (!Material)
		{
			return;
		}
		auto* UV = FightNode<UMaterialExpressionTextureCoordinate>(Material, -1600, 200);
		auto* Seed = FightNode<UMaterialExpressionScalarParameter>(Material, -1600, 400);
		Seed->ParameterName = TEXT("Seed");
		Seed->DefaultValue = 0.0f;

		// Two noises over the picture, moved through the noise's third axis by the seed: a coarse one for the edge, a
		// fine one for the drops.
		const auto MakeNoise = [&](float Frequency, int32 Y, int32 Levels)
		{
			auto* Scaled = FightNode<UMaterialExpressionMultiply>(Material, -1400, Y);
			FightConnect(UV, TEXT(""), Scaled, TEXT("A"));
			Scaled->ConstB = Frequency;
			auto* Position = FightNode<UMaterialExpressionAppendVector>(Material, -1250, Y);
			FightConnect(Scaled, TEXT(""), Position, TEXT("A"));
			FightConnect(Seed, TEXT(""), Position, TEXT("B"));
			auto* Noise = FightNode<UMaterialExpressionNoise>(Material, -1100, Y);
			Noise->Scale = 1.0f;
			Noise->Levels = Levels;
			Noise->OutputMin = 0.0f;
			Noise->OutputMax = 1.0f;
			Noise->bTurbulence = false;
			FightConnect(Position, TEXT(""), Noise, TEXT(""));  // the first input (Position)
			return Noise;
		};
		UMaterialExpressionNoise* Coarse = MakeNoise(5.0f, 100, 4);
		UMaterialExpressionNoise* Fine = MakeNoise(24.0f, 500, 2);

		// The splash: distance from the middle, pushed in and out by the coarse noise, cut sharp.
		auto* Middle = FightNode<UMaterialExpressionConstant2Vector>(Material, -1400, 0);
		Middle->R = 0.5f;
		Middle->G = 0.5f;
		auto* Distance = FightNode<UMaterialExpressionDistance>(Material, -1250, -50);
		FightConnect(UV, TEXT(""), Distance, TEXT("A"));
		FightConnect(Middle, TEXT(""), Distance, TEXT("B"));
		auto* Wide = FightNode<UMaterialExpressionMultiply>(Material, -1100, -50);
		FightConnect(Distance, TEXT(""), Wide, TEXT("A"));
		Wide->ConstB = 2.1f;
		auto* Wobble = FightNode<UMaterialExpressionSubtract>(Material, -950, 100);
		FightConnect(Coarse, TEXT(""), Wobble, TEXT("A"));
		Wobble->ConstB = 0.5f;
		auto* WobbleScaled = FightNode<UMaterialExpressionMultiply>(Material, -800, 100);
		FightConnect(Wobble, TEXT(""), WobbleScaled, TEXT("A"));
		WobbleScaled->ConstB = 0.6f;
		auto* Edge = FightNode<UMaterialExpressionSubtract>(Material, -650, 0);
		FightConnect(Wide, TEXT(""), Edge, TEXT("A"));
		FightConnect(WobbleScaled, TEXT(""), Edge, TEXT("B"));
		auto* Inside = FightNode<UMaterialExpressionOneMinus>(Material, -500, 0);
		FightConnect(Edge, TEXT(""), Inside, TEXT(""));
		auto* Sharp = FightNode<UMaterialExpressionMultiply>(Material, -350, 0);
		FightConnect(Inside, TEXT(""), Sharp, TEXT("A"));
		Sharp->ConstB = 8.0f;
		auto* Splash = FightNode<UMaterialExpressionSaturate>(Material, -200, 0);
		FightConnect(Sharp, TEXT(""), Splash, TEXT(""));

		// The drops: where the fine noise peaks, inside the decal's circle.
		auto* Peak = FightNode<UMaterialExpressionSubtract>(Material, -950, 500);
		FightConnect(Fine, TEXT(""), Peak, TEXT("A"));
		Peak->ConstB = 0.74f;
		auto* PeakSharp = FightNode<UMaterialExpressionMultiply>(Material, -800, 500);
		FightConnect(Peak, TEXT(""), PeakSharp, TEXT("A"));
		PeakSharp->ConstB = 14.0f;
		auto* Drops = FightNode<UMaterialExpressionSaturate>(Material, -650, 500);
		FightConnect(PeakSharp, TEXT(""), Drops, TEXT(""));
		auto* InCircle = FightNode<UMaterialExpressionSubtract>(Material, -950, 350);
		InCircle->ConstA = 0.48f;
		FightConnect(Distance, TEXT(""), InCircle, TEXT("B"));
		auto* InCircleSharp = FightNode<UMaterialExpressionMultiply>(Material, -800, 350);
		FightConnect(InCircle, TEXT(""), InCircleSharp, TEXT("A"));
		InCircleSharp->ConstB = 20.0f;
		auto* Circle = FightNode<UMaterialExpressionSaturate>(Material, -650, 350);
		FightConnect(InCircleSharp, TEXT(""), Circle, TEXT(""));
		auto* DropsIn = FightNode<UMaterialExpressionMultiply>(Material, -500, 450);
		FightConnect(Drops, TEXT(""), DropsIn, TEXT("A"));
		FightConnect(Circle, TEXT(""), DropsIn, TEXT("B"));

		auto* Shape = FightNode<UMaterialExpressionMax>(Material, -50, 200);
		FightConnect(Splash, TEXT(""), Shape, TEXT("A"));
		FightConnect(DropsIn, TEXT(""), Shape, TEXT("B"));
		auto* Strength = FightNode<UMaterialExpressionScalarParameter>(Material, -50, 400);
		Strength->ParameterName = TEXT("Opacity");
		Strength->DefaultValue = 1.0f;
		auto* Opacity = FightNode<UMaterialExpressionMultiply>(Material, 100, 300);
		FightConnect(Shape, TEXT(""), Opacity, TEXT("A"));
		FightConnect(Strength, TEXT(""), Opacity, TEXT("B"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Opacity, TEXT(""), MP_Opacity);

		// Colour: the parameter, a little uneven (thicker blood darker).
		auto* Color = FightNode<UMaterialExpressionVectorParameter>(Material, -500, -350);
		Color->ParameterName = TEXT("Color");
		Color->DefaultValue = FLinearColor(0.28f, 0.01f, 0.008f, 1.0f);
		auto* Shade = FightNode<UMaterialExpressionMultiply>(Material, -650, -200);
		FightConnect(Coarse, TEXT(""), Shade, TEXT("A"));
		Shade->ConstB = 0.35f;
		auto* ShadeOffset = FightNode<UMaterialExpressionAdd>(Material, -500, -200);
		FightConnect(Shade, TEXT(""), ShadeOffset, TEXT("A"));
		ShadeOffset->ConstB = 0.8f;
		auto* Tinted = FightNode<UMaterialExpressionMultiply>(Material, -300, -300);
		FightConnect(Color, TEXT("RGB"), Tinted, TEXT("A"));
		FightConnect(ShadeOffset, TEXT(""), Tinted, TEXT("B"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Tinted, TEXT(""), MP_BaseColor);

		auto* Roughness = FightNode<UMaterialExpressionScalarParameter>(Material, -300, -100);
		Roughness->ParameterName = TEXT("Roughness");
		Roughness->DefaultValue = 0.15f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Roughness, TEXT(""), MP_Roughness);
		Failures += FightSave(Material) ? 0 : 1;
	}

	/**
	 * M_PlasmaSheath (sneed 2026-11-30: "when the monomolecular sword is wielded it has an orange plasma glow around it"):
	 * drawn as the blade's overlay material (UWeaponDrawSubsystem, defs `visual.glow`), so it is the blade's own mesh again,
	 * pushed out along its normals by `Thickness` cm and glowing additively: hot `Core` where the sheath faces the eye,
	 * `Color` toward its edges, fading out at the silhouette, with a quick shimmer running along the blade. Only the
	 * blade's length glows (`BladeFrom` to `BladeTo`, cm along the model's X); `Glow` (0 to 1) lights it as it is drawn.
	 * Unlit and additive: one cheap pass, no lighting cost; the bloom makes the halo.
	 */
	void FightMakePlasmaSheath(IAssetTools& Tools, int32& Failures)
	{
		const FString Package = FString(FightMaterialsFolder) / PlasmaSheathName;
		if (FPackageName::DoesPackageExist(Package))
		{
			UE_LOG(LogFightMaterials, Display, TEXT("%s is there already; delete it to make it again"), *Package);
			return;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(PlasmaSheathName, FightMaterialsFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogFightMaterials, Error, TEXT("Could not create %s"), *Package);
			++Failures;
			return;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->bUsedWithStaticLighting = false;

		const auto Scalar = [Material](const TCHAR* Name, float Default, int32 Y)
		{
			auto* Node = FightNode<UMaterialExpressionScalarParameter>(Material, -1200, Y);
			Node->ParameterName = Name;
			Node->DefaultValue = Default;
			return Node;
		};
		const auto Vector = [Material](const TCHAR* Name, const FLinearColor& Default, int32 Y)
		{
			auto* Node = FightNode<UMaterialExpressionVectorParameter>(Material, -1200, Y);
			Node->ParameterName = Name;
			Node->DefaultValue = Default;
			return Node;
		};
		auto* Color = Vector(TEXT("Color"), FLinearColor(1.0f, 0.32f, 0.06f), -400);
		auto* Core = Vector(TEXT("Core"), FLinearColor(1.0f, 0.75f, 0.35f), -250);
		auto* Intensity = Scalar(TEXT("Intensity"), 4.0f, -100);
		auto* Thickness = Scalar(TEXT("Thickness"), 0.8f, 0);
		auto* From = Scalar(TEXT("BladeFrom"), 12.5f, 100);
		auto* To = Scalar(TEXT("BladeTo"), 82.4f, 200);
		auto* Glow = Scalar(TEXT("Glow"), 1.0f, 300);
		auto* UseExposure = Scalar(TEXT("UseExposure"), 1.0f, 400);

		// Where on the model a point is (cm, the model's own frame), without the push itself.
		auto* World = FightNode<UMaterialExpressionWorldPosition>(Material, -1500, 500);
		World->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
		auto* Local = FightNode<UMaterialExpressionTransformPosition>(Material, -1300, 500);
		Local->TransformSourceType = TRANSFORMPOSSOURCE_World;
		Local->TransformType = TRANSFORMPOSSOURCE_Local;
		Local->Input.Connect(0, World);
		auto* Normal = FightNode<UMaterialExpressionVertexNormalWS>(Material, -1300, 650);
		auto* Eye = FightNode<UMaterialExpressionCameraVectorWS>(Material, -1300, 750);
		auto* Time = FightNode<UMaterialExpressionTime>(Material, -1300, 850);
		// Times the inverse of the eye's exposure: as bright against the noon sun as at night (PC smoke 2026-11-30: a
		// plain emissive of 18 vanished in daylight).
		auto* Exposure = FightNode<UMaterialExpressionEyeAdaptationInverse>(Material, -1300, 950);

		const auto Custom = [Material](int32 Y, const TCHAR* Code, std::initializer_list<TPair<const TCHAR*, UMaterialExpression*>> Inputs)
		{
			auto* Node = FightNode<UMaterialExpressionCustom>(Material, -700, Y);
			Node->OutputType = CMOT_Float3;
			Node->Code = Code;
			Node->Inputs.Reset();
			for (const TPair<const TCHAR*, UMaterialExpression*>& In : Inputs)
			{
				FCustomInput& Added = Node->Inputs.AddDefaulted_GetRef();
				Added.InputName = In.Key;
				Added.Input.Connect(0, In.Value);
			}
			return Node;
		};
		auto* Emissive = Custom(0,
			TEXT("float3 n = normalize(N); float3 v = normalize(V);\n")
			TEXT("float facing = saturate(abs(dot(n, v)));\n")
			TEXT("float mask = saturate((L.x - From) / 3.0) * saturate((To - L.x) / 2.5);\n")
			TEXT("float flick = 0.86 + 0.08 * sin(T * 29.0 + L.x * 0.55) + 0.06 * sin(T * 11.3 - L.x * 0.23);\n")
			TEXT("float3 col = lerp(Color, Core, facing * facing * facing);\n")
			TEXT("float ex = lerp(1.0, E, UseExposure);\n")
			TEXT("return col * (Intensity * ex * pow(facing, 1.3) * mask * flick * Glow);"),
			{{TEXT("N"), Normal}, {TEXT("V"), Eye}, {TEXT("L"), Local}, {TEXT("T"), Time}, {TEXT("Color"), Color}, {TEXT("Core"), Core},
				{TEXT("Intensity"), Intensity}, {TEXT("From"), From}, {TEXT("To"), To}, {TEXT("Glow"), Glow}, {TEXT("E"), Exposure}, {TEXT("UseExposure"), UseExposure}});
		UMaterialEditingLibrary::ConnectMaterialProperty(Emissive, TEXT(""), MP_EmissiveColor);
		auto* Push = Custom(400,
			TEXT("float mask = saturate((L.x - From) / 3.0) * saturate((To - L.x) / 2.5);\n")
			TEXT("return normalize(N) * (Thickness * mask * Glow);"),
			{{TEXT("N"), Normal}, {TEXT("L"), Local}, {TEXT("Thickness"), Thickness}, {TEXT("From"), From}, {TEXT("To"), To}, {TEXT("Glow"), Glow}});
		UMaterialEditingLibrary::ConnectMaterialProperty(Push, TEXT(""), MP_WorldPositionOffset);
		if (!FightSave(Material))
		{
			++Failures;
		}
	}

	/**
	 * M_ReentryPlasma (sneed 2026-12-10: "when the pods land it uses low pixel atmospheric fire... i want realism"): the
	 * glowing air round a landing pod plunging into the atmosphere, drawn on stretched engine spheres by
	 * UCrashIntroSubsystem. `Mode` 0 is the shock layer hugging the heat shield (white-hot where it faces the eye, orange at
	 * its rim), 1 the wake streaming behind (hot at the front, cooling to `Color` and fading along its length, its edges
	 * soft, ragged streaks rushing back along it). Local z runs front (-50) to back (+50). Unlit, additive, two-sided, a
	 * shimmer from cheap sine noise; times the inverse exposure so it reads against the bright sky. `Glow` 0 to 1 turns it.
	 */
	void FightMakeReentryPlasma(IAssetTools& Tools, int32& Failures)
	{
		const FString Package = FString(FightMaterialsFolder) / ReentryPlasmaName;
		if (FPackageName::DoesPackageExist(Package))
		{
			UE_LOG(LogFightMaterials, Display, TEXT("%s is there already; delete it to make it again"), *Package);
			return;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(ReentryPlasmaName, FightMaterialsFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogFightMaterials, Error, TEXT("Could not create %s"), *Package);
			++Failures;
			return;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;
		Material->bUsedWithStaticLighting = false;

		const auto Scalar = [Material](const TCHAR* Name, float Default, int32 Y)
		{
			auto* Node = FightNode<UMaterialExpressionScalarParameter>(Material, -1200, Y);
			Node->ParameterName = Name;
			Node->DefaultValue = Default;
			return Node;
		};
		const auto Vector = [Material](const TCHAR* Name, const FLinearColor& Default, int32 Y)
		{
			auto* Node = FightNode<UMaterialExpressionVectorParameter>(Material, -1200, Y);
			Node->ParameterName = Name;
			Node->DefaultValue = Default;
			return Node;
		};
		auto* Color = Vector(TEXT("Color"), FLinearColor(1.0f, 0.35f, 0.1f), -400);
		auto* Core = Vector(TEXT("Core"), FLinearColor(1.0f, 0.85f, 0.6f), -250);
		auto* Intensity = Scalar(TEXT("Intensity"), 6.0f, -100);
		auto* Mode = Scalar(TEXT("Mode"), 0.0f, 0);
		auto* Glow = Scalar(TEXT("Glow"), 1.0f, 100);
		auto* UseExposure = Scalar(TEXT("UseExposure"), 1.0f, 200);
		auto* World = FightNode<UMaterialExpressionWorldPosition>(Material, -1500, 500);
		auto* Local = FightNode<UMaterialExpressionTransformPosition>(Material, -1300, 500);
		Local->TransformSourceType = TRANSFORMPOSSOURCE_World;
		Local->TransformType = TRANSFORMPOSSOURCE_Local;
		Local->Input.Connect(0, World);
		auto* Normal = FightNode<UMaterialExpressionVertexNormalWS>(Material, -1300, 650);
		auto* Eye = FightNode<UMaterialExpressionCameraVectorWS>(Material, -1300, 750);
		auto* Time = FightNode<UMaterialExpressionTime>(Material, -1300, 850);
		auto* Exposure = FightNode<UMaterialExpressionEyeAdaptationInverse>(Material, -1300, 950);
		auto* Node = FightNode<UMaterialExpressionCustom>(Material, -700, 0);
		Node->OutputType = CMOT_Float3;
		Node->Code =
			TEXT("float3 n = normalize(N); float3 v = normalize(V);\n")
			TEXT("float facing = saturate(abs(dot(n, v)));\n")
			TEXT("float t = saturate(L.z / 100.0 + 0.5);\n")
			TEXT("float ang = atan2(L.y, L.x);\n")
			TEXT("float n1 = 0.5 + 0.25 * sin(L.x * 0.19 + L.z * 0.11 + T * 23.0) + 0.25 * sin(L.y * 0.23 - L.z * 0.17 + T * 17.0);\n")
			TEXT("float n2 = 0.5 + 0.5 * sin(ang * 7.0 + t * 11.0 - T * 31.0) * sin(ang * 3.0 - t * 5.0 + T * 13.0);\n")
			TEXT("float ex = lerp(1.0, E, UseExposure);\n")
			TEXT("float capB = (0.35 * facing + 0.65 * pow(1.0 - facing, 1.6)) * (0.8 + 0.2 * n1) * saturate((0.75 - t) * 3.0 + 0.4);\n")
			TEXT("float3 capC = lerp(Core, Color, saturate(pow(1.0 - facing, 1.5) * 1.2));\n")
			TEXT("float wakeB = pow(1.0 - t, 2.2) * smoothstep(0.0, 0.08, t) * pow(facing, 1.4) * (0.55 + 0.45 * n2) * (0.75 + 0.25 * n1);\n")
			TEXT("float3 wakeC = lerp(Core, Color, saturate(t * 2.8));\n")
			TEXT("float3 col = Mode < 0.5 ? capC * capB : wakeC * wakeB;\n")
			TEXT("return col * (Intensity * ex * Glow);");
		Node->Inputs.Reset();
		for (const TPair<const TCHAR*, UMaterialExpression*>& In : std::initializer_list<TPair<const TCHAR*, UMaterialExpression*>>{
				 {TEXT("N"), Normal}, {TEXT("V"), Eye}, {TEXT("L"), Local}, {TEXT("T"), Time}, {TEXT("Color"), Color}, {TEXT("Core"), Core},
				 {TEXT("Intensity"), Intensity}, {TEXT("Mode"), Mode}, {TEXT("Glow"), Glow}, {TEXT("E"), Exposure}, {TEXT("UseExposure"), UseExposure}})
		{
			FCustomInput& Added = Node->Inputs.AddDefaulted_GetRef();
			Added.InputName = In.Key;
			Added.Input.Connect(0, In.Value);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Node, TEXT(""), MP_EmissiveColor);
		if (!FightSave(Material))
		{
			++Failures;
		}
	}

	/** A new unlit additive material for the entry heating, or null if it is there already. */
	UMaterial* FightEntryNew(IAssetTools& Tools, const TCHAR* Name, bool bTwoSided, int32& Failures)
	{
		const FString Package = FString(FightMaterialsFolder) / Name;
		if (FPackageName::DoesPackageExist(Package))
		{
			UE_LOG(LogFightMaterials, Display, TEXT("%s is there already; delete it to make it again"), *Package);
			return nullptr;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, FightMaterialsFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogFightMaterials, Error, TEXT("Could not create %s"), *Package);
			++Failures;
			return nullptr;
		}
		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Additive;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = bTwoSided;
		Material->bUsedWithStaticLighting = false;
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		return Material;
	}

	struct FFightEntryGraph
	{
		UMaterial* Material = nullptr;
		int32 Y = 0;

		UMaterialExpression* Scalar(const TCHAR* Name, float Default)
		{
			auto* Node = FightNode<UMaterialExpressionScalarParameter>(Material, -1400, Y += 70);
			Node->ParameterName = Name;
			Node->DefaultValue = Default;
			return Node;
		}
		UMaterialExpression* Vector(const TCHAR* Name, const FLinearColor& Default)
		{
			auto* Node = FightNode<UMaterialExpressionVectorParameter>(Material, -1400, Y += 70);
			Node->ParameterName = Name;
			Node->DefaultValue = Default;
			return Node;
		}
		/** Where a point is in the model's own frame (cm): without this material's push when `bBeforePush`. */
		UMaterialExpression* LocalPoint(bool bBeforePush)
		{
			auto* World = FightNode<UMaterialExpressionWorldPosition>(Material, -1700, Y += 70);
			if (bBeforePush)
			{
				World->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
			}
			auto* Local = FightNode<UMaterialExpressionTransformPosition>(Material, -1500, Y);
			Local->TransformSourceType = TRANSFORMPOSSOURCE_World;
			Local->TransformType = TRANSFORMPOSSOURCE_Local;
			Local->Input.Connect(0, World);
			return Local;
		}
		/** A world direction turned into the model's frame. */
		UMaterialExpression* ToLocal(UMaterialExpression* WorldVector)
		{
			auto* Turn = FightNode<UMaterialExpressionTransform>(Material, -1500, Y += 70);
			Turn->TransformSourceType = TRANSFORMSOURCE_World;
			Turn->TransformType = TRANSFORM_Local;
			Turn->Input.Connect(0, WorldVector);
			return Turn;
		}
		UMaterialExpression* ToWorld(UMaterialExpression* LocalVector)
		{
			auto* Turn = FightNode<UMaterialExpressionTransform>(Material, -300, Y += 70);
			Turn->TransformSourceType = TRANSFORMSOURCE_Local;
			Turn->TransformType = TRANSFORM_World;
			Turn->Input.Connect(0, LocalVector);
			return Turn;
		}
		UMaterialExpressionCustom* Custom(const TCHAR* Description, const TCHAR* Code, std::initializer_list<TPair<const TCHAR*, UMaterialExpression*>> Inputs)
		{
			auto* Node = FightNode<UMaterialExpressionCustom>(Material, -700, Y += 120);
			Node->OutputType = CMOT_Float3;
			Node->Description = Description;
			Node->Code = Code;
			Node->Inputs.Reset();
			for (const TPair<const TCHAR*, UMaterialExpression*>& In : Inputs)
			{
				FCustomInput& Added = Node->Inputs.AddDefaulted_GetRef();
				Added.InputName = In.Key;
				Added.Input.Connect(0, In.Value);
			}
			return Node;
		}
	};

	/**
	 * M_EntrySheath (sneed 2026-12-21: "a realistic atmosphere entry ... a rule that can be applied to other stuff of all
	 * shapes and sizes"): drawn on a copy of the falling body's own mesh, three times (inner sheath, outer shock, wake; the
	 * layer's numbers set by UEntryFxSubsystem). The vertex push moves each point of the hull off along the flow's radius by
	 * the bow shock's standoff (more on the windward side), the outer shock out to Billig's hyperbola, and streams the
	 * leeward points back into the wake, pinched or flared, with ragged turbulence that grows down the wake. The glow is
	 * white-hot at the nose, orange over the shoulders, red to violet down the wake, brightest where the eye looks
	 * through the shell edge-on, streaks rushing back along it. All in the model's own frame (cm): Flow (the way it flies),
	 * Nose and Centre are set per frame. Python mirror for the cloud previews: docs/design/entry-fx.md.
	 */
	void FightMakeEntrySheath(IAssetTools& Tools, int32& Failures)
	{
		UMaterial* Material = FightEntryNew(Tools, EntrySheathName, true, Failures);
		if (!Material)
		{
			return;
		}
		FFightEntryGraph G{Material, -1200};
		auto* Flow = G.Vector(TEXT("Flow"), FLinearColor(0.0f, 0.0f, -1.0f));
		auto* Nose = G.Vector(TEXT("Nose"), FLinearColor(0.0f, 0.0f, 0.0f));
		auto* Centre = G.Vector(TEXT("Centre"), FLinearColor(0.0f, 0.0f, 100.0f));
		auto* Standoff = G.Scalar(TEXT("Standoff"), 13.0f);
		auto* ShockRc = G.Scalar(TEXT("ShockRc"), 104.0f);
		auto* ShockTan = G.Scalar(TEXT("ShockTan"), 0.158f);
		auto* Wake = G.Scalar(TEXT("Wake"), 5000.0f);
		auto* Push = G.Scalar(TEXT("Push"), 1.0f);
		auto* ShockFollow = G.Scalar(TEXT("ShockFollow"), 0.0f);
		auto* Share = G.Scalar(TEXT("Share"), 0.3f);
		auto* Pinch = G.Scalar(TEXT("Pinch"), 0.3f);
		auto* Across = G.Scalar(TEXT("Across"), 180.0f);
		auto* BodyLength = G.Scalar(TEXT("BodyLength"), 270.0f);
		auto* Turb = G.Scalar(TEXT("Turb"), 0.12f);
		auto* Plasma = G.Scalar(TEXT("Plasma"), 0.0f);
		auto* Bright = G.Scalar(TEXT("Bright"), 5.0f);
		auto* FadeKind = G.Scalar(TEXT("FadeKind"), 0.0f);
		auto* StreakLo = G.Scalar(TEXT("StreakLo"), 0.4f);
		auto* StreakHi = G.Scalar(TEXT("StreakHi"), 1.4f);
		auto* UseExposure = G.Scalar(TEXT("UseExposure"), 1.0f);
		auto* Core = G.Vector(TEXT("Core"), FLinearColor(1.0f, 0.85f, 0.6f));
		auto* Hot = G.Vector(TEXT("Hot"), FLinearColor(1.0f, 0.42f, 0.08f));
		auto* Edge = G.Vector(TEXT("Edge"), FLinearColor(1.0f, 0.18f, 0.035f));
		auto* Tail = G.Vector(TEXT("Tail"), FLinearColor(0.7f, 0.12f, 0.3f));
		auto* Time = FightNode<UMaterialExpressionTime>(Material, -1500, G.Y += 70);
		auto* Exposure = FightNode<UMaterialExpressionEyeAdaptationInverse>(Material, -1500, G.Y += 70);
		auto* Eye = G.ToLocal(FightNode<UMaterialExpressionCameraVectorWS>(Material, -1700, G.Y += 70));

		auto* Offset = G.Custom(TEXT("EntrySheathPush"),
			TEXT("float3 F = normalize(Flow.xyz);\n")
			TEXT("float3 rel = P - Nose.xyz;\n")
			TEXT("float s = -dot(rel, F);\n")
			TEXT("float3 radial = rel + F * s;\n")
			TEXT("float r = length(radial);\n")
			TEXT("float3 rd = r > 0.001 ? radial / r : float3(0.0, 0.0, 0.0);\n")
			TEXT("float3 c = P - Centre.xyz;\n")
			TEXT("float cd = dot(c, F) / max(length(c), 0.001);\n")
			TEXT("float wind = saturate(cd);\n")
			TEXT("float lee = pow(saturate(-cd), 1.5);\n")
			TEXT("float d = Standoff + 0.015 * Across;\n")
			TEXT("float s2 = s - d * wind * Push + Wake * Share * lee;\n")
			TEXT("float r2 = r + d * (0.5 + 0.5 * wind) * Push;\n")
			TEXT("if (ShockFollow > 0.5)\n")
			TEXT("{\n")
			TEXT("    float dd = max(0.0, s2 + d);\n")
			TEXT("    float rc = max(ShockRc, 0.1);\n")
			TEXT("    float tb = max(ShockTan, 0.01);\n")
			TEXT("    float a = 1.0 + dd * tb * tb / rc;\n")
			TEXT("    r2 = max(r2, rc / tb * sqrt(max(0.0, a * a - 1.0)));\n")
			TEXT("}\n")
			TEXT("r2 *= 1.0 + (Pinch - 1.0) * lee;\n")
			TEXT("float sw = max(s2, 0.0) / max(Across, 1.0);\n")
			TEXT("float3 up = abs(F.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);\n")
			TEXT("float3 e1 = normalize(cross(F, up));\n")
			TEXT("float3 e2 = cross(F, e1);\n")
			TEXT("float ang = atan2(dot(rd, e2), dot(rd, e1));\n")
			TEXT("float n = 0.5 * sin(ang * 5.0 + sw * 1.7 - T * 9.0) + 0.3 * sin(ang * 11.0 - sw * 3.1 + 1.3 - T * 17.0) + 0.2 * sin(ang * 3.0 + sw * 0.6 + 2.0 - T * 5.0);\n")
			TEXT("r2 *= 1.0 + Turb * saturate(sw / 3.0) * n;\n")
			TEXT("float3 Pn = Nose.xyz - F * s2 + rd * r2;\n")
			TEXT("return (Pn - P) * step(0.001, Plasma);"),
			{{TEXT("P"), G.LocalPoint(true)}, {TEXT("Flow"), Flow}, {TEXT("Nose"), Nose}, {TEXT("Centre"), Centre}, {TEXT("Standoff"), Standoff},
				{TEXT("ShockRc"), ShockRc}, {TEXT("ShockTan"), ShockTan}, {TEXT("Wake"), Wake}, {TEXT("Push"), Push}, {TEXT("ShockFollow"), ShockFollow},
				{TEXT("Share"), Share}, {TEXT("Pinch"), Pinch}, {TEXT("Across"), Across}, {TEXT("Turb"), Turb}, {TEXT("Plasma"), Plasma}, {TEXT("T"), Time}});
		UMaterialEditingLibrary::ConnectMaterialProperty(G.ToWorld(Offset), TEXT(""), MP_WorldPositionOffset);

		auto* Glow = G.Custom(TEXT("EntrySheathGlow"),
			TEXT("float3 F = normalize(Flow.xyz);\n")
			TEXT("float3 rel = Pd - Nose.xyz;\n")
			TEXT("float s = -dot(rel, F);\n")
			TEXT("float3 radial = rel + F * s;\n")
			TEXT("float r = length(radial);\n")
			TEXT("float3 rd = r > 0.001 ? radial / r : F;\n")
			TEXT("float sw = max(s, 0.0) / max(Across, 1.0);\n")
			TEXT("float3 n = normalize(rd + F * saturate(1.0 - sw * 1.5) * 1.5);\n")
			TEXT("float facing = abs(dot(n, normalize(V)));\n")
			TEXT("float limb = 0.22 / max(facing, 0.22);\n")
			TEXT("float3 col = sw < 0.35 ? lerp(Core.rgb, Hot.rgb, sw / 0.35) : (sw < 2.5 ? lerp(Hot.rgb, Edge.rgb, (sw - 0.35) / 2.15) : lerp(Edge.rgb, Tail.rgb, saturate((sw - 2.5) / 12.0)));\n")
			TEXT("float wakeFall = exp(-sw / max(0.22 * Wake / max(Across, 1.0), 0.01)) * saturate((sw - 0.8 * BodyLength / max(Across, 1.0)) / 1.5);\n")
			TEXT("float fall = FadeKind < 0.5 ? exp(-sw / 1.6) : (FadeKind < 1.5 ? 0.5 * exp(-sw / 0.7) : wakeFall);\n")
			TEXT("float3 up = abs(F.z) < 0.9 ? float3(0.0, 0.0, 1.0) : float3(1.0, 0.0, 0.0);\n")
			TEXT("float3 e1 = normalize(cross(F, up));\n")
			TEXT("float3 e2 = cross(F, e1);\n")
			TEXT("float ang = atan2(dot(rd, e2), dot(rd, e1));\n")
			TEXT("float k = 0.5 + 0.5 * (0.5 * sin(ang * 13.0 + sw * 0.8 - T * 23.0) + 0.3 * sin(ang * 29.0 - sw * 1.9 - T * 41.0) + 0.2 * sin(ang * 7.0 + sw * 0.3 - T * 11.0));\n")
			TEXT("float streak = lerp(StreakLo, StreakHi, k);\n")
			TEXT("float ex = lerp(1.0, E, UseExposure);\n")
			TEXT("return col * (Bright * Plasma * fall * limb * streak * ex);"),
			{{TEXT("Pd"), G.LocalPoint(false)}, {TEXT("V"), Eye}, {TEXT("Flow"), Flow}, {TEXT("Nose"), Nose}, {TEXT("Across"), Across},
				{TEXT("BodyLength"), BodyLength}, {TEXT("Wake"), Wake}, {TEXT("FadeKind"), FadeKind}, {TEXT("Plasma"), Plasma}, {TEXT("Bright"), Bright},
				{TEXT("Core"), Core}, {TEXT("Hot"), Hot}, {TEXT("Edge"), Edge}, {TEXT("Tail"), Tail}, {TEXT("StreakLo"), StreakLo}, {TEXT("StreakHi"), StreakHi},
				{TEXT("T"), Time}, {TEXT("E"), Exposure}, {TEXT("UseExposure"), UseExposure}});
		UMaterialEditingLibrary::ConnectMaterialProperty(Glow, TEXT(""), MP_EmissiveColor);
		if (!FightSave(Material))
		{
			++Failures;
		}
	}

	/**
	 * M_EntryHullHeat: the overlay on a body hot from entry. Each point of the skin glows at its own temperature: the nose's
	 * (HullK, set per frame from the physics) falling off round the shoulders as heating does (q ~ cos^1.3 of the angle to
	 * the flow, T ~ q^0.25), down to an eighth on the lee side, in blackbody colour and brightness (T^4), from GlowFrom up,
	 * mottled like charring ablator. A hair off the surface so it doesn't fight the body's own.
	 */
	void FightMakeEntryHull(IAssetTools& Tools, int32& Failures)
	{
		UMaterial* Material = FightEntryNew(Tools, EntryHullName, false, Failures);
		if (!Material)
		{
			return;
		}
		FFightEntryGraph G{Material, -800};
		auto* Flow = G.Vector(TEXT("Flow"), FLinearColor(0.0f, 0.0f, -1.0f));
		auto* Centre = G.Vector(TEXT("Centre"), FLinearColor(0.0f, 0.0f, 100.0f));
		auto* HullK = G.Scalar(TEXT("HullK"), 288.0f);
		auto* GlowFrom = G.Scalar(TEXT("GlowFrom"), 800.0f);
		auto* Bright = G.Scalar(TEXT("Bright"), 6.0f);
		auto* UseExposure = G.Scalar(TEXT("UseExposure"), 1.0f);
		auto* Exposure = FightNode<UMaterialExpressionEyeAdaptationInverse>(Material, -1500, G.Y += 70);
		auto* NormalWS = FightNode<UMaterialExpressionVertexNormalWS>(Material, -1700, G.Y += 70);
		auto* Normal = G.ToLocal(NormalWS);
		auto* Lift = G.Custom(TEXT("EntryHullLift"), TEXT("return normalize(N) * 0.3;"), {{TEXT("N"), NormalWS}});
		UMaterialEditingLibrary::ConnectMaterialProperty(Lift, TEXT(""), MP_WorldPositionOffset);
		auto* Glow = G.Custom(TEXT("EntryHullGlow"),
			TEXT("float3 F = normalize(Flow.xyz);\n")
			TEXT("float3 c = normalize(L - Centre.xyz);\n")
			TEXT("float wind = saturate(dot(normalize(normalize(N) + c), F));\n")
			TEXT("float k = HullK * pow(0.12 + 0.88 * pow(wind, 1.3), 0.25);\n")
			TEXT("float glow = smoothstep(GlowFrom, GlowFrom + 900.0, k);\n")
			TEXT("float t = clamp(k, 1000.0, 40000.0) / 100.0;\n")
			TEXT("float3 bb;\n")
			TEXT("bb.r = t <= 66.0 ? 1.0 : 1.2929362 * pow(t - 60.0, -0.1332048);\n")
			TEXT("bb.g = t <= 66.0 ? 0.3900816 * log(t) - 0.6318414 : 1.1298909 * pow(t - 60.0, -0.0755148);\n")
			TEXT("bb.b = t >= 66.0 ? 1.0 : (t <= 19.0 ? 0.0 : 0.5432068 * log(t - 10.0) - 1.1962541);\n")
			TEXT("bb = pow(saturate(bb), 2.2);\n")
			TEXT("bb /= max(max(bb.r, bb.g), max(bb.b, 0.0001));\n")
			TEXT("float mott = 0.75 + 0.25 * sin(L.x * 0.07 + sin(L.y * 0.05) * 3.0) * sin(L.y * 0.09 + L.z * 0.04);\n")
			TEXT("float ex = lerp(1.0, E, UseExposure);\n")
			TEXT("return bb * (glow * pow(k / 1500.0, 4.0) * 0.8 * Bright * mott * ex);"),
			{{TEXT("L"), G.LocalPoint(true)}, {TEXT("N"), Normal}, {TEXT("Flow"), Flow}, {TEXT("Centre"), Centre}, {TEXT("HullK"), HullK},
				{TEXT("GlowFrom"), GlowFrom}, {TEXT("Bright"), Bright}, {TEXT("E"), Exposure}, {TEXT("UseExposure"), UseExposure}});
		UMaterialEditingLibrary::ConnectMaterialProperty(Glow, TEXT(""), MP_EmissiveColor);
		if (!FightSave(Material))
		{
			++Failures;
		}
	}

	/**
	 * M_EntryTrail: the ionised trail left in the sky, a camera-facing ribbon UEntryFxSubsystem lays along the path flown.
	 * Vertex colour is the glow's colour and (alpha) strength there; U runs young to old, V across. Soft across, faint
	 * streaks along it, drifting.
	 */
	void FightMakeEntryTrail(IAssetTools& Tools, int32& Failures)
	{
		UMaterial* Material = FightEntryNew(Tools, EntryTrailName, true, Failures);
		if (!Material)
		{
			return;
		}
		FFightEntryGraph G{Material, -400};
		auto* Bright = G.Scalar(TEXT("Bright"), 1.2f);
		auto* UseExposure = G.Scalar(TEXT("UseExposure"), 1.0f);
		auto* Exposure = FightNode<UMaterialExpressionEyeAdaptationInverse>(Material, -1500, G.Y += 70);
		auto* Time = FightNode<UMaterialExpressionTime>(Material, -1500, G.Y += 70);
		auto* UV = FightNode<UMaterialExpressionTextureCoordinate>(Material, -1500, G.Y += 70);
		auto* Colour = FightNode<UMaterialExpressionVertexColor>(Material, -1500, G.Y += 70);
		auto* Glow = G.Custom(TEXT("EntryTrailGlow"),
			TEXT("float u = UV.x;\n")
			TEXT("float v = saturate(UV.y);\n")
			TEXT("float soft = pow(sin(3.14159 * v), 1.6);\n")
			TEXT("float k = 0.5 + 0.5 * (0.55 * sin(v * 19.0 + u * 7.0 - T * 3.0) + 0.45 * sin(v * 41.0 - u * 13.0 + T * 5.0));\n")
			TEXT("float streak = lerp(0.35, 1.4, k);\n")
			TEXT("float ex = lerp(1.0, E, UseExposure);\n")
			TEXT("return C.rgb * (A * soft * streak * Bright * ex);"),
			{{TEXT("UV"), UV}, {TEXT("C"), Colour}, {TEXT("T"), Time}, {TEXT("Bright"), Bright}, {TEXT("E"), Exposure}, {TEXT("UseExposure"), UseExposure}});
		// The vertex colour's alpha (its fifth output) is the glow's strength.
		FCustomInput& Alpha = Glow->Inputs.AddDefaulted_GetRef();
		Alpha.InputName = TEXT("A");
		Alpha.Input.Connect(4, Colour);
		UMaterialEditingLibrary::ConnectMaterialProperty(Glow, TEXT(""), MP_EmissiveColor);
		if (!FightSave(Material))
		{
			++Failures;
		}
	}

	bool FightSaveObject(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Asset, *File, Args);
		UE_LOG(LogFightMaterials, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *File);
		return bSaved;
	}

	/** T_GroundMarkerRim<v> / T_GroundMarkerRunes<v>: a grey mask with mips (fine lines stay clean far off), uncompressed. */
	UTexture2D* FightMakeMarkerTexture(const FString& Name, bool bRunes, int32& Failures)
	{
		const FString PackageName = FString(GroundMarkerFolder) / Name;
		if (FPackageName::DoesPackageExist(PackageName))
		{
			UE_LOG(LogFightMaterials, Display, TEXT("%s is there already"), *PackageName);
			return LoadObject<UTexture2D>(nullptr, *(PackageName + TEXT(".") + Name));
		}
		const std::vector<uint8_t> Grey = GroundMarkerPattern::Draw(GroundMarkerTextureSize, bRunes);
		UPackage* Package = CreatePackage(*PackageName);
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(GroundMarkerTextureSize, GroundMarkerTextureSize, 1, 1, TSF_G8, Grey.data());
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_Grayscale;
		Texture->LODGroup = TEXTUREGROUP_World;
		Texture->MipGenSettings = TMGS_FromTextureGroup;
		Texture->PostEditChange();
		if (!FightSaveObject(Texture))
		{
			++Failures;
			return nullptr;
		}
		return Texture;
	}

	/** M_GroundMarker<v>: a glowing see-through decal of the `Mask` texture tinted `Color` (docs/design/ground-markers.md).
	 *  Parameters: Mask (a marker picture), Color, Opacity (0..1), Glow (emissive strength, steady under any exposure). */
	void FightMakeGroundMarker(IAssetTools& Tools, int32& Failures)
	{
		const int32 Version = GroundMarkerPattern::kVersion;
		UTexture2D* Rim = FightMakeMarkerTexture(FString::Printf(TEXT("T_GroundMarkerRim%d"), Version), false, Failures);
		UTexture2D* Runes = FightMakeMarkerTexture(FString::Printf(TEXT("T_GroundMarkerRunes%d"), Version), true, Failures);
		const FString Name = FString::Printf(TEXT("M_GroundMarker%d"), Version);
		const FString PackageName = FString(GroundMarkerFolder) / Name;
		if (!Rim || !Runes)
		{
			return;
		}
		if (FPackageName::DoesPackageExist(PackageName))
		{
			UE_LOG(LogFightMaterials, Display, TEXT("%s is there already"), *PackageName);
			return;
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, GroundMarkerFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			UE_LOG(LogFightMaterials, Error, TEXT("Could not create %s"), *PackageName);
			++Failures;
			return;
		}
		Material->MaterialDomain = MD_DeferredDecal;
		Material->BlendMode = BLEND_Translucent;
		Material->DecalBlendMode = DBM_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);

		auto* Sample = FightNode<UMaterialExpressionTextureSampleParameter2D>(Material, -1100, 0);
		Sample->ParameterName = TEXT("Mask");
		Sample->Texture = Rim;
		Sample->SamplerType = SAMPLERTYPE_LinearGrayscale;
		auto* Color = FightNode<UMaterialExpressionVectorParameter>(Material, -1100, -300);
		Color->ParameterName = TEXT("Color");
		Color->DefaultValue = FLinearColor(0.25f, 1.0f, 0.35f, 1.0f);
		auto* Opacity = FightNode<UMaterialExpressionScalarParameter>(Material, -1100, 300);
		Opacity->ParameterName = TEXT("Opacity");
		Opacity->DefaultValue = 1.0f;
		auto* Glow = FightNode<UMaterialExpressionScalarParameter>(Material, -1100, 450);
		Glow->ParameterName = TEXT("Glow");
		Glow->DefaultValue = 6.0f;
		auto* Exposure = FightNode<UMaterialExpressionEyeAdaptationInverse>(Material, -1100, 600);

		// Base colour: the tint, darkened (the glow carries the colour; lit, the lines still read in shade).
		auto* Dim = FightNode<UMaterialExpressionMultiply>(Material, -800, -300);
		FightConnect(Color, TEXT("RGB"), Dim, TEXT("A"));
		Dim->ConstB = 0.25f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Dim, TEXT(""), MP_BaseColor);
		auto* Roughness = FightNode<UMaterialExpressionConstant>(Material, -800, -150);
		Roughness->R = 0.6f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Roughness, TEXT(""), MP_Roughness);

		// Opacity: the mask x Opacity.
		auto* Seen = FightNode<UMaterialExpressionMultiply>(Material, -800, 250);
		FightConnect(Sample, TEXT("R"), Seen, TEXT("A"));
		FightConnect(Opacity, TEXT(""), Seen, TEXT("B"));
		auto* SeenClamped = FightNode<UMaterialExpressionSaturate>(Material, -650, 250);
		FightConnect(Seen, TEXT(""), SeenClamped, TEXT(""));
		UMaterialEditingLibrary::ConnectMaterialProperty(SeenClamped, TEXT(""), MP_Opacity);

		// Emissive: tint x mask x Glow x the inverse exposure (as bright at noon as at night).
		auto* Lit = FightNode<UMaterialExpressionMultiply>(Material, -800, 50);
		FightConnect(Color, TEXT("RGB"), Lit, TEXT("A"));
		FightConnect(Sample, TEXT("R"), Lit, TEXT("B"));
		auto* Strong = FightNode<UMaterialExpressionMultiply>(Material, -650, 50);
		FightConnect(Lit, TEXT(""), Strong, TEXT("A"));
		FightConnect(Glow, TEXT(""), Strong, TEXT("B"));
		auto* Steady = FightNode<UMaterialExpressionMultiply>(Material, -500, 50);
		FightConnect(Strong, TEXT(""), Steady, TEXT("A"));
		FightConnect(Exposure, TEXT(""), Steady, TEXT("B"));
		auto* Faded = FightNode<UMaterialExpressionMultiply>(Material, -350, 50);
		FightConnect(Steady, TEXT(""), Faded, TEXT("A"));
		FightConnect(Opacity, TEXT(""), Faded, TEXT("B"));
		UMaterialEditingLibrary::ConnectMaterialProperty(Faded, TEXT(""), MP_EmissiveColor);
		Failures += FightSave(Material) ? 0 : 1;
	}
}

UFightMaterialsCommandlet::UFightMaterialsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UFightMaterialsCommandlet::Main(const FString& Params)
{
	IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Failures = 0;
	FightMakeWoundDecal(Tools, Failures);
	FightMakeBloodSplat(Tools, Failures);
	FightMakePlasmaSheath(Tools, Failures);
	FightMakeReentryPlasma(Tools, Failures);
	FightMakeEntrySheath(Tools, Failures);
	FightMakeEntryHull(Tools, Failures);
	FightMakeEntryTrail(Tools, Failures);
	FightMakeGroundMarker(Tools, Failures);
	return Failures == 0 ? 0 : 1;
}
