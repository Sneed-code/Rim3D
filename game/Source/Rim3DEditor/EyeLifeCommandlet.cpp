#include "EyeLifeCommandlet.h"

#include "EyeLife.h"
#include "EyeTurn.h"
#include "Engine/SubsurfaceProfile.h"
#include "Engine/Texture.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "MakeHumanArt.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Misc/OutputDevice.h"
#include "Misc/OutputDeviceRedirector.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptation.h"
#include "Materials/MaterialExpressionPreSkinnedPosition.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexInterpolator.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "MetaHumanEyes.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include <atomic>

DEFINE_LOG_CATEGORY_STATIC(LogEyeLife, Log, All);

namespace
{
	// Where the view ray, bent by the cornea, meets the iris: (x, y) in iris radii, z how far out this pixel is before the bending.
	const TCHAR* const EyeLifeGeo = TEXT(R"HLSL(
float2 c = Side > 0.0 ? float2(0.293, 0.713) : float2(0.707, 0.297); float2 d = (UV - c) / (0.111 * Size); float r = length(d); float2 dir = r > 1e-4 ? d / r : float2(0.0, 0.0);
float k = Bulge * r * (1.0 - smoothstep(0.95, 1.12, r)); float3 N = normalize(float3(dir * k, 1.0));
float s = 0.5 * min(r, 1.0); float3 F = float3(-dir * s, sqrt(1.0 - s * s));
float3 R = refract(-normalize(Cam), N, 1.0 / 1.336); if (dot(R, R) < 1e-6) R = -N;
float h = Depth * saturate(1.0 - r * r); float3 p = R * (h / max(dot(-R, F), 0.25)); p -= dot(p, F) * F;
return float3(d + p.xy, r);
)HLSL");

	// Everything that shows, worked out together: colour, roughness, how open to the sky, which way the iris leans (its own x and z).
	const TCHAR* const EyeLifeLook = TEXT(R"HLSL(
float2 q = Geo.xy; float r = Geo.z; float2 dx = ddx(q); float2 dy = ddy(q);
float seed = frac(Seed + (Side > 0.0 ? 0.0 : 0.37));
float3 still = T.way(RawUV, Side); float3 way = T.back(still, T.aim(Gaze, Side));
float inside = L.seam(length(q)) * L.seam(r);
float2 see = q - (UV - (Side > 0.0 ? float2(0.293, 0.713) : float2(0.707, 0.297))) / (0.111 * Size);
float4 shape = Shape; if (Side < 0.0) shape.z = -shape.z; float pupil = L.reach(T.flat(q, Side), PupilNow, shape);
float4 iris = L.iris(IrisTex, IrisTexSampler, q, see, pupil, seed, IrisColour, Inner, IrisMax, WarmZone, Limbus, Shy, dx, dy);
float2 at = (UV - (Side > 0.0 ? float2(0.293, 0.713) : float2(0.707, 0.297))) / 0.28 * 0.47; if (frac(seed * 5.3) < 0.5) at.y = -at.y;
float4 v = WhiteTex.SampleGrad(WhiteTexSampler, 0.5 + at, dx * 0.186, dy * 0.186);
float4 white = L.white(v, way, r, White, Veins, Limbus);
open = L.open(still, LidShade);
colour = lerp(white.rgb, iris.rgb, inside) * lerp(1.0, open, 0.80);
rough = lerp(0.17, 0.075, 1.0 - smoothstep(0.95, 1.20, r));
float2 rise = L.lean(IrisTex, IrisTexSampler, q, pupil, seed, dx, dy) * Relief;
lean = float3(T.flat(rise, Side), inside);
)HLSL");

	bool EyeLifeSave(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Asset, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	/** The asset Name in the MakeHuman folder: the one that is there, or a new one. */
	template <typename T>
	T* EyeLifeAsset(const FString& Name)
	{
		T* Asset = LoadObject<T>(nullptr, *MakeHumanAssetPath(MakeHumanFolder, Name), nullptr, LOAD_NoWarn | LOAD_Quiet);
		return Asset ? Asset : NewObject<T>(CreatePackage(*(FString(MakeHumanFolder) / Name)), *Name, RF_Public | RF_Standalone);
	}

	UTexture2D* EyeLifeTexture(const FString& File, const FString& Name)
	{
		TArray64<uint8> Bytes;
		FImage Image;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogEyeLife, Error, TEXT("Could not read %s (python tools/makehuman/eye_sheet.py makes it)"), *File);
			return nullptr;
		}
		UTexture2D* Texture = EyeLifeAsset<UTexture2D>(Name);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SetModernSettingsForNewOrChangedTexture();
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_BC7;
		Texture->LODGroup = TEXTUREGROUP_Character;
		Texture->PostEditChange();
		return EyeLifeSave(Texture) ? Texture : nullptr;
	}

	/** How light runs on inside the white: a few millimetres, reddest furthest, so shadows on it are soft and warm. */
	USubsurfaceProfile* EyeLifeProfile()
	{
		USubsurfaceProfile* Profile = EyeLifeAsset<USubsurfaceProfile>(TEXT("SSP_MH_EyeLife"));
		Profile->Settings.bEnableBurley = true;
		Profile->Settings.SurfaceAlbedo = FLinearColor(0.60f, 0.53f, 0.48f);
		Profile->Settings.MeanFreePathColor = FLinearColor(1.0f, 0.42f, 0.27f);
		Profile->Settings.MeanFreePathDistance = 0.12f;
		Profile->Settings.WorldUnitScale = 1.0f;
		Profile->PostEditChange();
		return EyeLifeSave(Profile) ? Profile : nullptr;
	}

	struct FEyeLifeIn
	{
		const TCHAR* Name;
		UMaterialExpression* Node;
		int32 Output;
	};

	bool EyeLifeBuild(UMaterial* Material, UTexture2D* IrisSheet, UTexture2D* WhiteSheet)
	{
		const auto Make = [Material](UClass* Class, int32 X, int32 Y) { return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y); };
		int32 Row = -900;
		const auto Scalar = [&Make, &Row](const TCHAR* ParamName, float Value)
		{
			auto* P = Cast<UMaterialExpressionScalarParameter>(Make(UMaterialExpressionScalarParameter::StaticClass(), -1500, Row += 80));
			P->ParameterName = ParamName;
			P->DefaultValue = Value;
			return P;
		};
		const auto Vector = [&Make, &Row](const TCHAR* ParamName, const FLinearColor& Value)
		{
			auto* P = Cast<UMaterialExpressionVectorParameter>(Make(UMaterialExpressionVectorParameter::StaticClass(), -1800, Row += 80));
			P->ParameterName = ParamName;
			P->DefaultValue = Value;
			return P;
		};
		const auto Sheet = [&Make, &Row](const TCHAR* ParamName, UTexture2D* Texture)
		{
			auto* P = Cast<UMaterialExpressionTextureObjectParameter>(Make(UMaterialExpressionTextureObjectParameter::StaticClass(), -1500, Row += 80));
			P->ParameterName = ParamName;
			P->Texture = Texture;
			P->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Texture);
			return P;
		};
		const auto Custom = [&Make](const TCHAR* Description, ECustomMaterialOutputType Type, const FString& Code, std::initializer_list<FEyeLifeIn> Ins, int32 X, int32 Y)
		{
			auto* Node = Cast<UMaterialExpressionCustom>(Make(UMaterialExpressionCustom::StaticClass(), X, Y));
			Node->OutputType = Type;
			Node->Description = Description;
			Node->Code = Code;
			Node->Inputs.Reset();
			for (const FEyeLifeIn& In : Ins)
			{
				FCustomInput& Input = Node->Inputs.AddDefaulted_GetRef();
				Input.InputName = In.Name;
				Input.Input.Connect(In.Output, In.Node);
			}
			return Node;
		};
		const FString Turn(EyeTurnCode);

		// The eye turns as M_MH_Eye's does (MakeHumanArtCommandlet.cpp, EyeTurn.h): the mesh stays, the picture on it moves.
		auto* RawCoord = Make(UMaterialExpressionTextureCoordinate::StaticClass(), -2100, 0);
		auto* RestPlace = Make(UMaterialExpressionPreSkinnedPosition::StaticClass(), -2500, 150);
		auto* RestSide = Custom(TEXT("EyeSide"), CMOT_Float1, TEXT("return P.x >= 0.0 ? 1.0 : -1.0;"), {{TEXT("P"), RestPlace, 0}}, -2300, 150);
		auto* Side = Cast<UMaterialExpressionVertexInterpolator>(Make(UMaterialExpressionVertexInterpolator::StaticClass(), -2100, 150));
		Side->Input.Connect(0, RestSide);
		auto* Gaze = Vector(EyeTurnGaze, FLinearColor(0.0f, 0.0f, 0.0f, 0.0f));
		auto* Coord = Custom(TEXT("EyeTurnedUV"), CMOT_Float2, Turn + TEXT("return T.paint(T.back(T.way(RawUV, Side), T.aim(Gaze, Side)), Side);"),
			{{TEXT("RawUV"), RawCoord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Gaze"), Gaze, 5}}, -1700, 0);
		auto* Camera = Make(UMaterialExpressionCameraVectorWS::StaticClass(), -1500, 100);
		auto* CameraTangent = Cast<UMaterialExpressionTransform>(Make(UMaterialExpressionTransform::StaticClass(), -1300, 100));
		CameraTangent->TransformSourceType = TRANSFORMSOURCE_World;
		CameraTangent->TransformType = TRANSFORM_Tangent;
		CameraTangent->Input.Connect(0, Camera);
		auto* TurnedCamera = Custom(TEXT("EyeTurnedCamera"), CMOT_Float3, Turn + TEXT(
			"float2 g = T.aim(Gaze, Side); float3 m = T.back(T.way(RawUV, Side), g); float3 v = T.back(mul(normalize(Cam), T.frame(RawUV, Side)), g);\n"
			"float s = max(length(m.xz), 1e-6); float2 o = m.xz / s; float2 w = float2(-o.y, o.x);\n"
			"float2 p = T.flat(o, Side) * dot(v, float3(o.x * m.y, -s, o.y * m.y)) + T.flat(w, Side) * dot(v, float3(w.x, 0.0, w.y));\n"
			"return float3(p, max(dot(v, m), 0.05));"),
			{{TEXT("RawUV"), RawCoord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Gaze"), Gaze, 5}, {TEXT("Cam"), CameraTangent, 0}}, -1200, 100);

		// The same names as M_MH_Eye's where they mean the same, so the creator sets either (SmokeTestCreator.cpp). Defaults: LOOK in eye_preview.py.
		auto* Size = Scalar(TEXT("IrisSize"), 1.0f);
		auto* Depth = Scalar(TEXT("EyeDepth"), 0.55f);
		auto* Bulge = Scalar(TEXT("EyeBulge"), 0.35f);
		auto* IrisColour = Vector(TEXT("IrisColour"), FLinearColor(0.10f, 0.045f, 0.014f));
		auto* IrisAmount = Scalar(TEXT("IrisAmount"), 1.0f);
		auto* IrisMax = Scalar(TEXT("IrisBrightest"), 0.36f);
		auto* Seed = Scalar(TEXT("EyeSeed"), 0.31f);
		auto* White = Vector(TEXT("EyeWhite"), FLinearColor(0.56f, 0.50f, 0.45f));
		auto* Veins = Scalar(TEXT("VeinsAmount"), 0.8f);
		auto* Limbus = Scalar(TEXT("LimbusDark"), 0.85f);
		auto* Warm = Scalar(TEXT("IrisWarm"), 0.7f);
		auto* Lid = Scalar(TEXT("LidShade"), 1.0f);
		auto* Shy = Scalar(TEXT("IrisMuted"), 0.28f);
		// The other species' eyes by the numbers M_MH_Eye has for them too (KinArt.h): the pupil's half height, half width by day and by night; its lean; the colour next to it.
		auto* KinOn = Scalar(TEXT("KinEye"), 0.0f);
		auto* KinPupil = Vector(TEXT("KinPupil"), FLinearColor(0.34f, 0.30f, 0.60f));
		auto* KinLean = Scalar(TEXT("KinEyeLean"), 0.0f);
		auto* KinInner = Vector(TEXT("KinEyesInner"), FLinearColor(0.45f, 0.28f, 0.05f));
		auto* Relief = Scalar(TEXT("IrisRelief"), 1.0f);
		auto* Hollow = Scalar(TEXT("IrisHollow"), 0.15f);
		auto* Pupil = Scalar(TEXT("PupilScale"), 1.0f);
		auto* PupilDay = Scalar(TEXT("PupilDay"), 0.85f);
		auto* PupilNight = Scalar(TEXT("PupilNight"), 2.0f);
		auto* Exposure = Make(UMaterialExpressionEyeAdaptation::StaticClass(), -1500, 480);
		auto* IrisTex = Sheet(TEXT("IrisSheet"), IrisSheet);
		auto* WhiteTex = Sheet(TEXT("WhiteSheet"), WhiteSheet);

		// The pupil by the light and by fear, as in M_MH_Eye. A person without an eye colour of their own (IrisAmount 0) has hazel brown.
		auto* PupilNow = Custom(TEXT("EyePupil"), CMOT_Float1, TEXT("float dark = saturate((13.0 + log2(max(Exposure, 1e-9))) / 8.0); dark = dark * dark * (3.0 - 2.0 * dark);\n"
			"return clamp(0.27 * Pupil * lerp(Day, Night, dark) * (1.0 + 0.7 * saturate(Gaze.w)), 0.12, 0.66);"),
			{{TEXT("Exposure"), Exposure, 0}, {TEXT("Pupil"), Pupil, 0}, {TEXT("Day"), PupilDay, 0}, {TEXT("Night"), PupilNight, 0}, {TEXT("Gaze"), Gaze, 5}}, -1200, 400);
		auto* Shape = Custom(TEXT("EyePupilShape"), CMOT_Float4, TEXT("float dark = saturate((13.0 + log2(max(Exposure, 1e-9))) / 8.0); dark = dark * dark * (3.0 - 2.0 * dark);\n"
			"float wide = lerp(P.y, max(P.y, P.z), saturate(max(dark, 0.8 * Gaze.w))); return float4(max(P.x, wide), wide, Lean, On);"),
			{{TEXT("Exposure"), Exposure, 0}, {TEXT("P"), KinPupil, 0}, {TEXT("Lean"), KinLean, 0}, {TEXT("On"), KinOn, 0}, {TEXT("Gaze"), Gaze, 5}}, -1200, 500);
		auto* Inner = Custom(TEXT("EyeInnerColour"), CMOT_Float3, TEXT("return On > 0.5 ? Colour : float3(0.0, 0.0, 0.0);"), {{TEXT("On"), KinOn, 0}, {TEXT("Colour"), KinInner, 0}}, -1200, 600);
		auto* OwnColour = Custom(TEXT("EyeOwnColour"), CMOT_Float3, TEXT("return lerp(float3(0.10, 0.052, 0.020), Colour, saturate(Amount));"),
			{{TEXT("Colour"), IrisColour, 0}, {TEXT("Amount"), IrisAmount, 0}}, -1200, 300);
		auto* Geo = Custom(TEXT("EyeRefraction"), CMOT_Float3, EyeLifeGeo,
			{{TEXT("UV"), Coord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Cam"), TurnedCamera, 0}, {TEXT("Depth"), Depth, 0}, {TEXT("Bulge"), Bulge, 0}, {TEXT("Size"), Size, 0}}, -1000, 100);
		auto* Look = Custom(TEXT("EyeLifeLook"), CMOT_Float3, Turn + EyeLifeCode + TEXT("float3 colour = 0.0;\n") + EyeLifeLook + TEXT("return colour;"),
			{{TEXT("RawUV"), RawCoord, 0}, {TEXT("UV"), Coord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Gaze"), Gaze, 5}, {TEXT("Geo"), Geo, 0}, {TEXT("IrisTex"), IrisTex, 0},
				{TEXT("WhiteTex"), WhiteTex, 0}, {TEXT("IrisColour"), OwnColour, 0}, {TEXT("PupilNow"), PupilNow, 0}, {TEXT("IrisMax"), IrisMax, 0}, {TEXT("WarmZone"), Warm, 0},
				{TEXT("Limbus"), Limbus, 0}, {TEXT("Veins"), Veins, 0}, {TEXT("LidShade"), Lid, 0}, {TEXT("White"), White, 0}, {TEXT("Seed"), Seed, 0}, {TEXT("Size"), Size, 0},
				{TEXT("Relief"), Relief, 0}, {TEXT("Shape"), Shape, 0}, {TEXT("Inner"), Inner, 0}, {TEXT("Shy"), Shy, 0}}, -600, -300);
		for (const TPair<const TCHAR*, ECustomMaterialOutputType>& Extra : {TPair<const TCHAR*, ECustomMaterialOutputType>(TEXT("rough"), CMOT_Float1),
			TPair<const TCHAR*, ECustomMaterialOutputType>(TEXT("open"), CMOT_Float1), TPair<const TCHAR*, ECustomMaterialOutputType>(TEXT("lean"), CMOT_Float3)})
		{
			FCustomOutput& Out = Look->AdditionalOutputs.AddDefaulted_GetRef();
			Out.OutputName = Extra.Key;
			Out.OutputType = Extra.Value;
		}
		Look->PostEditChange();
		bool bDone = UMaterialEditingLibrary::ConnectMaterialProperty(Look, TEXT("return"), MP_BaseColor);
		bDone &= UMaterialEditingLibrary::ConnectMaterialProperty(Look, TEXT("rough"), MP_Roughness);
		bDone &= UMaterialEditingLibrary::ConnectMaterialProperty(Look, TEXT("open"), MP_AmbientOcclusion);

		// The wet surface: the cornea's bulge on a round ball, and the film over the white never quite even, so that its reflection breaks up.
		auto* Normal = Custom(TEXT("EyeWetSurface"), CMOT_Float3, Turn + TEXT(
			"float2 g = T.aim(Gaze, Side); float2 c = T.middle(Side); float r = length(UV - c) / (0.111 * Size); float k = Bulge * r * (1.0 - smoothstep(0.95, 1.12, r));\n"
			"float3 m = T.back(T.way(RawUV, Side), g); float s = max(length(m.xz), 1e-6); float3 n = m + float3(m.x / s * m.y, -s, m.z / s * m.y) * k;\n"
			"float2 film = Texture2DSampleLevel(WhiteTex, WhiteTexSampler, 0.5 + (UV - c) / 0.28 * 0.47, 1.0).ba * 2.0 - 1.0; film = T.flat(film, Side) * 0.10 * smoothstep(1.0, 1.25, r);\n"
			"n = normalize(n + float3(film.x, 0.0, film.y)); return normalize(mul(T.frame(RawUV, Side), T.forth(n, g)));"),
			{{TEXT("RawUV"), RawCoord, 0}, {TEXT("UV"), Coord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Gaze"), Gaze, 5}, {TEXT("Bulge"), Bulge, 0}, {TEXT("Size"), Size, 0}, {TEXT("WhiteTex"), WhiteTex, 0}}, -600, 100);
		bDone &= UMaterialEditingLibrary::ConnectMaterialProperty(Normal, TEXT(""), MP_Normal);

		// Unreal's eye shading: where the iris is, how hollow it lies, and which way it faces (its plane, with the fibres' own relief).
		auto* Mask = Custom(TEXT("EyeIrisMask"), CMOT_Float1, TEXT("return Lean.z;"), {{TEXT("Lean"), Look, 3}}, -300, 300);
		bDone &= UMaterialEditingLibrary::ConnectMaterialProperty(Mask, TEXT(""), MP_CustomData0);
		bDone &= UMaterialEditingLibrary::ConnectMaterialProperty(Hollow, TEXT(""), MP_CustomData1);
		auto* Plane = Custom(TEXT("EyeIrisPlane"), CMOT_Float3, Turn + TEXT("return normalize(mul(T.frame(RawUV, Side), T.forth(normalize(float3(-Lean.x, 1.0, -Lean.y)), T.aim(Gaze, Side))));"),
			{{TEXT("RawUV"), RawCoord, 0}, {TEXT("Side"), Side, 0}, {TEXT("Gaze"), Gaze, 5}, {TEXT("Lean"), Look, 3}}, -300, 450);
		auto* PlaneWorld = Cast<UMaterialExpressionTransform>(Make(UMaterialExpressionTransform::StaticClass(), -100, 450));
		PlaneWorld->TransformSourceType = TRANSFORMSOURCE_Tangent;
		PlaneWorld->TransformType = TRANSFORM_World;
		PlaneWorld->Input.Connect(0, Plane);
		// By name: the class is all that is needed of it. Without it the eye still works, its iris lit as if it were the ball's surface.
		if (UClass* PlaneClass = FindObject<UClass>(nullptr, TEXT("/Script/Engine.MaterialExpressionTangentOutput")))
		{
			bDone &= UMaterialEditingLibrary::ConnectMaterialExpressions(PlaneWorld, TEXT(""), Make(PlaneClass, 100, 450), TEXT(""));
		}
		else
		{
			UE_LOG(LogEyeLife, Warning, TEXT("No tangent output in this engine: the iris has no plane of its own"));
		}

		// Only the shell shows, drawn in to the ball (M_MH_Eye's EyeMask and EyeShellDrawnIn).
		auto* Shell = Custom(TEXT("EyeMask"), CMOT_Float1, TEXT("return length(UV - float2(0.9353, 0.9332)) < 0.07 ? 1.0 : 0.0;"), {{TEXT("UV"), RawCoord, 0}}, -600, 550);
		bDone &= UMaterialEditingLibrary::ConnectMaterialProperty(Shell, TEXT(""), MP_OpacityMask);
		auto* ShellNormal = Make(UMaterialExpressionVertexNormalWS::StaticClass(), -900, 700);
		auto* DrawIn = Custom(TEXT("EyeShellDrawnIn"), CMOT_Float3, TEXT(
			"float r = length(UV - float2(0.9353, 0.9332));\n"
			"if (r > 0.07) return float3(0.0, 0.0, 0.0);\n"
			"float over = r < 0.0127 ? lerp(0.150, 0.102, saturate((r - 0.0029) / 0.0098)) : lerp(0.102, 0.040, saturate((r - 0.0127) / 0.0063));\n"
			"return -N * lerp(over, 0.031, saturate((r - 0.0269) / 0.0093));"),
			{{TEXT("UV"), RawCoord, 0}, {TEXT("N"), ShellNormal, 0}}, -600, 700);
		return UMaterialEditingLibrary::ConnectMaterialProperty(DrawIn, TEXT(""), MP_WorldPositionOffset) && bDone;
	}
}

namespace
{
	/** The lashes: hairs drawn on three bands (tools/makehuman/lash_cards.py; face_preview.py lays them out the same way). LashLong shortens them. */
	bool EyeLifeLashes(UMaterial* Material, UTexture2D* Picture)
	{
		auto* Place = UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1200, 0);
		auto* Hairs = Cast<UMaterialExpressionTextureObjectParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1200, 150));
		Hairs->ParameterName = TEXT("LashSheet");
		Hairs->Texture = Picture;
		Hairs->SamplerType = UMaterialExpressionTextureBase::GetSamplerTypeForTexture(Picture);
		auto* Long = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -1200, 300));
		Long->ParameterName = TEXT("LashLong");
		Long->DefaultValue = 1.0f;
		auto* Tint = Cast<UMaterialExpressionVectorParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionVectorParameter::StaticClass(), -1200, 400));
		Tint->ParameterName = TEXT("Tint");
		Tint->DefaultValue = FLinearColor(0.012f, 0.008f, 0.006f);
		auto* Look = Cast<UMaterialExpressionCustom>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionCustom::StaticClass(), -800, 0));
		Look->Description = TEXT("LashHairs");
		Look->OutputType = CMOT_Float3;
		Look->Inputs.Reset();
		for (const FEyeLifeIn& In : {FEyeLifeIn{TEXT("UV"), Place, 0}, FEyeLifeIn{TEXT("LashTex"), Hairs, 0}, FEyeLifeIn{TEXT("Long"), Long, 0}, FEyeLifeIn{TEXT("Tint"), Tint, 0}})
		{
			FCustomInput& Input = Look->Inputs.AddDefaulted_GetRef();
			Input.InputName = In.Name;
			Input.Input.Connect(In.Output, In.Node);
		}
		FCustomOutput& Cover = Look->AdditionalOutputs.AddDefaulted_GetRef();
		Cover.OutputName = TEXT("OutCover");
		Cover.OutputType = CMOT_Float1;
		Look->Code = TEXT(
			"float v = (1.0 - UV.y) * 3.0;\n"  // the FBX import turns pictures upside down
			"float band = min(floor(v), 2.0); float reach = (v - band) / max(Long, 0.2);\n"
			"float2 at = float2(UV.x, (band + min(reach, 0.995)) / 3.0); float2 k = float2(1.0, -1.0 / max(Long, 0.2));\n"
			"float4 hair = LashTex.SampleGrad(LashTexSampler, at, ddx(UV) * k, ddy(UV) * k);\n"
			// Further off a hair is thinner than a pixel: what it covers is drawn a little stronger, so lashes don't fade away.
			"float wide = max(length(ddx(UV)), length(ddy(UV))) * 2048.0; float far = saturate((wide - 1.0) / 6.0);\n"
			// A part-covered pixel is drawn as dots: clumps are made whole and the gaps between them open, as much hair in all.
			"OutCover = reach < 1.0 ? saturate((saturate(hair.a * lerp(1.0, 1.55, far)) - 0.4) * lerp(1.0, 2.4, far) + 0.4) : 0.0;\n"
			"return Tint * lerp(0.6, 1.1, hair.r);\n");
		Look->PostEditChange();
		auto* Rough = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -800, 300));
		Rough->ParameterName = TEXT("Roughness");
		Rough->DefaultValue = 0.45f;
		auto* Mirror = Cast<UMaterialExpressionScalarParameter>(UMaterialEditingLibrary::CreateMaterialExpression(Material, UMaterialExpressionScalarParameter::StaticClass(), -800, 400));
		Mirror->ParameterName = TEXT("Specular");
		Mirror->DefaultValue = 0.3f;
		return UMaterialEditingLibrary::ConnectMaterialProperty(Look, TEXT("return"), MP_BaseColor) && UMaterialEditingLibrary::ConnectMaterialProperty(Look, TEXT("OutCover"), MP_OpacityMask)
			&& UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness) && UMaterialEditingLibrary::ConnectMaterialProperty(Mirror, TEXT(""), MP_Specular);
	}

	/** Made anew in place: the asset stays, so whatever holds it keeps it. */
	UMaterial* EyeLifeStart(const TCHAR* Name)
	{
		UMaterial* Material = EyeLifeAsset<UMaterial>(Name);
		// Deleting them all skips some (it walks the list it takes them from), and an old Tangent output beside the new one turned every eye grey
		// (PC 2027-01-01): what is left goes one at a time.
		UMaterialEditingLibrary::DeleteAllMaterialExpressions(Material);
		for (int32 Left = Material->GetExpressions().Num(); Left > 0 && Material->GetExpressions().Num() > 0; --Left)
		{
			UMaterialEditingLibrary::DeleteMaterialExpression(Material, Material->GetExpressions().Last().Get());
		}
		if (Material->GetExpressions().Num() > 0)
		{
			UE_LOG(LogEyeLife, Error, TEXT("%s: %d old nodes could not be taken out"), Name, Material->GetExpressions().Num());
			return nullptr;
		}
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_SkeletalMesh, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_MorphTargets, bRecompile);
		Material->BlendMode = BLEND_Masked;
		return Material;
	}

	/** Hears a failed compile in the log: without a screen the material itself reports none (PC 2027-01-01). */
	class FEyeLifeEar final : public FOutputDevice
	{
	public:
		FEyeLifeEar() { GLog->AddOutputDevice(this); }
		virtual ~FEyeLifeEar() override { GLog->RemoveOutputDevice(this); }
		virtual void Serialize(const TCHAR* Line, ELogVerbosity::Type Verbosity, const FName& Category) override
		{
			if (FCString::Stristr(Line, TEXT("Failed to compile")))
			{
				++Failures;
			}
		}
		virtual bool CanBeUsedOnAnyThread() const override { return true; }
		virtual bool CanBeUsedOnMultipleThreads() const override { return true; }
		std::atomic<int32> Failures{0};
	};

	bool EyeLifeFinish(UMaterial* Material)
	{
		FEyeLifeEar Ear;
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
				UE_LOG(LogEyeLife, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
			}
			return false;
		}
		GLog->Flush();
		if (Ear.Failures.load() > 0)
		{
			UE_LOG(LogEyeLife, Error, TEXT("%s does not compile (the lines above say why); the saved one stays as it was"), *Material->GetName());
			return false;
		}
		const bool bSaved = EyeLifeSave(Material);
		UE_LOG(LogEyeLife, Display, TEXT("%s %s"), *Material->GetName(), bSaved ? TEXT("made") : TEXT("could not be saved"));
		return bSaved;
	}
}

UEyeLifeCommandlet::UEyeLifeCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UEyeLifeCommandlet::Main(const FString& Params)
{
	const FString Drawn = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../assets/eye_life")));
	UTexture2D* IrisSheet = EyeLifeTexture(Drawn / TEXT("iris.png"), TEXT("T_MH_EyeLife_Iris"));
	UTexture2D* WhiteSheet = EyeLifeTexture(Drawn / TEXT("sclera.png"), TEXT("T_MH_EyeLife_White"));
	UTexture2D* LashSheet = EyeLifeTexture(Drawn / TEXT("lash.png"), TEXT("T_MH_EyeLife_Lash"));
	USubsurfaceProfile* Profile = EyeLifeProfile();
	if (!IrisSheet || !WhiteSheet || !LashSheet || !Profile)
	{
		return 1;
	}
	UMaterial* Eye = EyeLifeStart(MakeHumanEyeLifeMaterial);
	UMaterial* Lash = EyeLifeStart(MakeHumanLashLifeMaterial);
	if (!Eye || !Lash)
	{
		return 1;
	}
	Eye->SetShadingModel(MSM_Eye);
	Eye->SubsurfaceProfile = Profile;
	Lash->TwoSided = true;
	Lash->DitherOpacityMask = true;
	Lash->OpacityMaskClipValue = 0.2f;
	if (!EyeLifeBuild(Eye, IrisSheet, WhiteSheet) || !EyeLifeLashes(Lash, LashSheet))
	{
		UE_LOG(LogEyeLife, Error, TEXT("A part of the eye or the lashes could not be connected"));
		return 1;
	}
	const bool bEye = EyeLifeFinish(Eye);
	return EyeLifeFinish(Lash) && bEye ? 0 : 1;
}
