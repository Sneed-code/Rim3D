#include "WaterArtCommandlet.h"

#include "CausticBake.h"

#include "AssetToolsModule.h"
#include "Engine/Texture2D.h"
#include "Engine/VolumeTexture.h"
#include "Factories/MaterialFactoryNew.h"
#include "IAssetTools.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "ObjectTools.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSingleLayerWaterMaterialOutput.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Misc/PackageName.h"
#include "ShaderCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogWaterArt, Log, All);

namespace
{
	const TCHAR* const WaterArtFolder = TEXT("/Game/Rim3D/Generated/Water");
	// The terrain's non-virtual copy of the Megascans swamp water normal (TerrainMaterials commandlet).
	const TCHAR* const WaterArtNormalPath = TEXT("/Game/Rim3D/Generated/Terrain/Textures/T_water_normal.T_water_normal");
	// The default of the wave textures until the game gives its render targets: flat.
	const TCHAR* const WaterArtBlankPath = TEXT("/Engine/EngineResources/Black.Black");
	constexpr int32 WaterArtPushes = 24;  // USimWaterSubsystem's WaterWavePushes

	// What the water mesh gives each vertex (WaterSubsystem.cpp): UV0 = the map position in metres, UV1 = the flow in
	// metres per real second, UV2.x = the water's depth over the ground in metres (below 0 on the bank above the surface).
	// The two-phase flow map: each layer is pushed along the flow for 4 s, then fades out while a copy half a cycle
	// behind fades in, so no ripple is ever stretched far. Still water drifts with a slow wind.
	const TCHAR* const WaterArtCommon = TEXT(
		"float2 flow = Flow;\n"
		"float speed = length(flow);\n"
		"float2 f = flow + WindDrift;\n"
		"float ph0 = frac(T / Cycle);\n"
		"float ph1 = frac(T / Cycle + 0.5);\n"
		"float wA = 1.0 - abs(2.0 * ph0 - 1.0);\n"
		"float wB = 1.0 - wA;\n"
		"float2 offA = f * (ph0 * Cycle);\n"
		"float2 offB = f * (ph1 * Cycle);\n");

	const TCHAR* const WaterArtNormalCode = TEXT(
		"float2 pA = UV - offA; float2 pB = UV - offB;\n"
		"float2 a1 = Texture2DSample(Tex, TexSampler, pA / Tile1).xy;\n"
		"float2 b1 = Texture2DSample(Tex, TexSampler, pB / Tile1 + 0.37).xy;\n"
		// A normal texture may come back already unpacked (-1..1) or packed (0..1); RippleUnpack 1 does the * 2 - 1.
		"a1 = lerp(a1, a1 * 2.0 - 1.0, Unpack); b1 = lerp(b1, b1 * 2.0 - 1.0, Unpack);\n"
		// The second, finer layer turned a quarter round, so the two never line up.
		"float2 a2 = Texture2DSample(Tex, TexSampler, float2(pA.y, -pA.x) / Tile2 + 0.11).xy;\n"
		"float2 b2 = Texture2DSample(Tex, TexSampler, float2(pB.y, -pB.x) / Tile2 + 0.61).xy;\n"
		"a2 = lerp(a2, a2 * 2.0 - 1.0, Unpack); b2 = lerp(b2, b2 * 2.0 - 1.0, Unpack);\n"
		"a2 = float2(-a2.y, a2.x); b2 = float2(-b2.y, b2.x);\n"
		// A third, fine layer (cat's paws, the sun's sparkle) turned the other way.
		"float2 a3 = Texture2DSample(Tex, TexSampler, float2(-pA.y, pA.x) / Tile3 + 0.29).xy;\n"
		"float2 b3 = Texture2DSample(Tex, TexSampler, float2(-pB.y, pB.x) / Tile3 + 0.83).xy;\n"
		"a3 = lerp(a3, a3 * 2.0 - 1.0, Unpack); b3 = lerp(b3, b3 * 2.0 - 1.0, Unpack);\n"
		"a3 = float2(a3.y, -a3.x); b3 = float2(b3.y, -b3.x);\n"
		"float keep = rsqrt(max(wA * wA + wB * wB, 0.0001));\n"
		"float2 n = ((a1 * wA + b1 * wB) * 0.5 + (a2 * wA + b2 * wB) * 0.35 + (a3 * wA + b3 * wB) * 0.3) * keep;\n"
		"float strength = Ripple * (0.7 + 1.3 * saturate(speed));\n"
		// Calmer in the last few centimetres at the shore, so the water line is soft.
		"strength *= lerp(0.35, 1.0, saturate(Depth / 0.3));\n"
		// W2: the wave simulation round the camera (USimWaterSubsystem), its slope added to the ripples. WaveOrigin is
		// its corner in map metres (xy) and its size (z); outside it, or with the default black texture, nothing.
		"float2 wuv = (UV - WaveOrigin.xy) / max(WaveOrigin.z, 0.001);\n"
		"float inside = saturate(min(min(wuv.x, wuv.y), min(1.0 - wuv.x, 1.0 - wuv.y)) * 12.0) * saturate(Depth / 0.05 + 0.5);\n"
		"float2 wave = 0;\n"
		"if (inside > 0.0)\n"
		"{\n"
		"    float tx = 1.0 / WaveRes;\n"
		// A height is kept as (above 0, below 0) in red and green (see the step below).
		"    float2 sL = Texture2DSampleLevel(WaveTex, WaveTexSampler, wuv - float2(tx, 0), 0).rg; float hL = sL.x - sL.y;\n"
		"    float2 sR = Texture2DSampleLevel(WaveTex, WaveTexSampler, wuv + float2(tx, 0), 0).rg; float hR = sR.x - sR.y;\n"
		"    float2 sD = Texture2DSampleLevel(WaveTex, WaveTexSampler, wuv - float2(0, tx), 0).rg; float hD = sD.x - sD.y;\n"
		"    float2 sU = Texture2DSampleLevel(WaveTex, WaveTexSampler, wuv + float2(0, tx), 0).rg; float hU = sU.x - sU.y;\n"
		"    wave = -float2(hR - hL, hU - hD) / (2.0 * tx * WaveOrigin.z) * WaveStrength * inside;\n"
		"}\n"
		"return normalize(float3(n * strength + wave, 1.0));\n");

	// The swell (docs/design/boats.md): the same three waves the sim floats its boats on (boatWave in AircraftBoats.cpp), so a
	// hull and the water round it go up and down together. Swell is wind strength (x) and the sim's time in seconds (y); the
	// vertex colour's red says sea (some swell always) or fresh water; dead calm at the bank's line.
	const TCHAR* const WaterArtSwellCommon = TEXT(
		"float high = lerp(0.05 * Swell.x, 0.10 + 0.16 * Swell.x, Sea) * clamp(Depth / 2.0, 0.2, 1.0) * saturate(Depth / 0.3) * SwellScale;\n"
		"float ta = 0.42 * UV.x + 0.17 * UV.y - 1.25 * Swell.y;\n"
		"float tb = -0.23 * UV.x + 0.51 * UV.y - 1.61 * Swell.y + 1.3;\n"
		"float tc = 1.13 * UV.x - 0.87 * UV.y - 3.1 * Swell.y + 0.4;\n");
	const TCHAR* const WaterArtSwellCode = TEXT(
		"return float3(0.0, 0.0, 100.0 * high * (0.5 * sin(ta) + 0.35 * sin(tb) + 0.15 * sin(tc)));\n");
	// Its slope, for the light on it.
	const TCHAR* const WaterArtSwellTiltCode = TEXT(
		"float2 slope = high * (0.5 * cos(ta) * float2(0.42, 0.17) + 0.35 * cos(tb) * float2(-0.23, 0.51) + 0.15 * cos(tc) * float2(1.13, -0.87));\n"
		"return normalize(float3(Normal.xy / max(Normal.z, 0.05) - slope, 1.0));\n");

	// W2's wave simulation step, drawn into a 256 x 256 half-float render target that follows the camera (USimWaterSubsystem):
	// the wave equation with damping, the area shifted by whole texels when the camera moves (Shift, in UV), waves only
	// over open water (WaveMask, the map's open water cells), and the bodies' pushes (Imp0..Imp15: map metres x, y,
	// radius in metres, push), each a soft round dip.
	const TCHAR* const WaterArtWaveStepCode = TEXT(
		"float2 world = Origin.xy + UV * Origin.z;\n"
		"float4 mk = Texture2DSampleLevel(Mask, MaskSampler, world / max(MaskSize.xy, 1.0), 0);\n"
		"float m = mk.r;\n"
		// The ripples ride the river's current (RiverKit, after Sierra Water's semi-Lagrangian drift): this texel takes the
		// wave that was upstream of it a step ago. The mask keeps the current in green and blue, 128 + FlowScale per m/s.
		"float2 vel = (mk.gb * 255.0 - 128.0) / max(FlowScale, 1.0);\n"
		"float2 src = UV + Shift.xy - vel * DriftDt / max(Origin.z, 1.0);\n"
		"float t = 1.0 / Res;\n"
		// Unreal keeps a material's emissive at 0 or more, so a height is kept as (above 0, below 0) in red and green.
		"float2 s0 = Texture2DSampleLevel(Cur, CurSampler, src, 0).rg; float c = s0.x - s0.y;\n"
		"float2 s1 = Texture2DSampleLevel(Prev, PrevSampler, src, 0).rg; float p = s1.x - s1.y;\n"
		"float2 s2 = Texture2DSampleLevel(Cur, CurSampler, src - float2(t, 0), 0).rg;\n"
		"float2 s3 = Texture2DSampleLevel(Cur, CurSampler, src + float2(t, 0), 0).rg;\n"
		"float2 s4 = Texture2DSampleLevel(Cur, CurSampler, src - float2(0, t), 0).rg;\n"
		"float2 s5 = Texture2DSampleLevel(Cur, CurSampler, src + float2(0, t), 0).rg;\n"
		"float l = (s2.x - s2.y) + (s3.x - s3.y) + (s4.x - s4.y) + (s5.x - s5.y) - 4.0 * c;\n"
		"float h = (2.0 * c - p + K * l) * Damp;\n"
		"if (src.x < 0.0 || src.y < 0.0 || src.x > 1.0 || src.y > 1.0) { h = 0.0; }\n"
		"h *= saturate(m * 1.5 - 0.25);\n"
		"float edge = saturate(min(min(UV.x, UV.y), min(1.0 - UV.x, 1.0 - UV.y)) * Res / 4.0);\n"
		"h *= edge;\n"
		"float push = 0.0;\n"
		"PUSHES\n"
		"h += push * m;\n"
		"h = clamp(h, -4.0, 4.0);\n"
		"return float3(max(h, 0.0), max(-h, 0.0), 0.0);\n");

	const TCHAR* const WaterArtFoamCode = TEXT(
		"float depth = Depth;\n"
		"float nA = Texture2DSample(Tex, TexSampler, (UV - offA) / FoamTile).x;\n"
		"float nB = Texture2DSample(Tex, TexSampler, (UV - offB) / FoamTile + 0.5).x;\n"
		"float noise = nA * wA + nB * wB;\n"
		// Depth is the true depth (it runs smoothly through the bank's line), so the shore band follows the bank. It is a
		// broken froth just inside the water line that fades out on both sides, never a solid white line.
		"float shore = smoothstep(-0.01, 0.03, depth) * (1.0 - smoothstep(0.03, ShoreFoamDepth, depth));\n"
		"float fast = smoothstep(FastFoamFrom, FastFoamFrom + 0.5, speed);\n"
		// Churn (UV 2.y, RiverKit's surfaceRelief): white water at bow waves, in wakes behind obstacles and over fast shallows.
		"float amount = saturate(shore * 0.6 + fast * 0.5 + Churn * ChurnFoam);\n"
		"float foam = amount * smoothstep(0.58, 0.86, noise);\n"
		"foam = saturate(foam * FoamStrength);\n"
		"return float4(foam, lerp(Roughness, 0.55, foam), 0.0, 0.0);\n");

	// The light that the ripples gather on the bed (docs/design/water.md "Caustics"): how bright what lies under the water is, 1 as it is.
	// The block of light (CausticBake.h) is looked up where the view through this pixel meets the bed, so the net lies on the
	// floor and not on the surface. Two copies of it, the second bigger and turned, take turns over the floor in patches that never
	// line up, so its repeating isn't seen. Drawn on what is there already, so shade and dark stay shade and dark.
	const TCHAR* const WaterArtCausticCode = TEXT(
		"if (Caustics <= 0.0 || Depth <= 0.02) { return float3(1.0, 1.0, 1.0); }\n"
		"float2 bent = Eye.xy / 1.33;\n"
		"float2 bed = UV - bent / sqrt(max(1.0 - dot(bent, bent), 0.05)) * Depth;\n"
		"float2 pa = bed / Tile;\n"
		"float2 pb = float2(0.766 * bed.x - 0.643 * bed.y, 0.643 * bed.x + 0.766 * bed.y) / (Tile * 1.31) + 0.37;\n"
		"float ta = frac(T / Loop);\n"
		"float tb = frac(T / (Loop * 1.13) + 0.41);\n"
		// Its finest lines are gone where a pixel is wider than they are, before they flicker.
		"float wide = max(length(ddx(pa)), length(ddy(pa))) * Cells;\n"
		"float fine = saturate(1.6 - 0.45 * wide) * (1.0 - smoothstep(0.55 * Near, Near, Dist * 0.01));\n"
		"float amount = Caustics * fine * smoothstep(0.02, 0.2, Depth) * exp(-0.7 * max(Depth - 1.6, 0.0)) * (1.0 - smoothstep(0.5, 1.6, length(Flow)));\n"
		// Vertex green: 1 under the open sky, less under a roof, where only lamps and windows light the water.
		"amount *= lerp(Indoors, Sun, saturate(Sky * 1.5 - 0.5));\n"
		"if (amount <= 0.003) { return float3(1.0, 1.0, 1.0); }\n"
		"float3 a = Texture3DSampleLevel(Light, LightSampler, float3(pa, ta), 0).rgb;\n"
		"float3 b = Texture3DSampleLevel(Light, LightSampler, float3(pb, tb), 0).rgb;\n"
		"float patch = smoothstep(0.3, 0.7, 0.5 + 0.25 * (sin(0.9 * bed.x + 0.37 * bed.y) + sin(1.1 * bed.y - 0.53 * bed.x + 1.0)));\n"
		"float3 m = lerp(a, b, patch) * Most;\n"
		// The block's three depths: a quarter of a metre, 0.8 m and 2 m.
		"float v = Depth < 0.8 ? lerp(m.r, m.g, saturate((Depth - 0.25) / 0.55)) : lerp(m.g, m.b, saturate((Depth - 0.8) / 1.2));\n"
		// Water splits the light a little: the lines are faintly warm on one side and cool on the other (red bends least).
		"float side = clamp(v - 1.0, -1.0, 2.0);\n"
		"return max(0.0, 1.0 + amount * (v - 1.0) * (1.0 + 0.05 * side * float3(1.0, 0.0, -1.0)));\n");

	/** The block of light itself: red, green and blue are the three depths, brightness over CausticBake::Most. 4 MB. */
	UVolumeTexture* WaterArtMakeCaustics()
	{
		const std::vector<float> Bed = CausticBake::Light();
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/T_Caustics"), WaterArtFolder));
		UVolumeTexture* Light = NewObject<UVolumeTexture>(Package, TEXT("T_Caustics"), RF_Public | RF_Standalone);
		Light->SRGB = false;
		Light->CompressionSettings = TC_VectorDisplacementmap;  // four bytes a cell, as they are
		Light->MipGenSettings = TMGS_NoMipmaps;
		Light->NeverStream = true;
		Light->AddressMode = TA_Wrap;
		constexpr int32 N = CausticBake::Cells;
		const bool bFilled = Light->UpdateSourceFromFunction([&Bed](int32 X, int32 Y, int32 Z, void* Out)
		{
			const float* From = &Bed[(static_cast<size_t>(Z) * N * N + static_cast<size_t>(Y) * N + static_cast<size_t>(X)) * CausticBake::Depths];
			uint8* To = static_cast<uint8*>(Out);
			To[0] = CausticBake::Byte(From[2]);  // blue, green, red
			To[1] = CausticBake::Byte(From[1]);
			To[2] = CausticBake::Byte(From[0]);
			To[3] = 255;
		}, N, N, CausticBake::Frames, TSF_BGRA8);
		if (!bFilled)
		{
			UE_LOG(LogWaterArt, Error, TEXT("T_Caustics could not be filled"));
			return nullptr;
		}
		return Light;
	}

	bool WaterArtSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	UMaterialExpression* WaterArtNode(UMaterial* Material, UClass* Class, int32 X, int32 Y)
	{
		return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y);
	}

	UMaterialExpressionScalarParameter* WaterArtScalar(UMaterial* Material, const TCHAR* Name, float Value, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionScalarParameter>(WaterArtNode(Material, UMaterialExpressionScalarParameter::StaticClass(), -1400, Y));
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		return Node;
	}

	UMaterialExpressionVectorParameter* WaterArtVector(UMaterial* Material, const TCHAR* Name, const FLinearColor& Value, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionVectorParameter>(WaterArtNode(Material, UMaterialExpressionVectorParameter::StaticClass(), -600, Y));
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		return Node;
	}

	void WaterArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From, int32 OutputIndex = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(OutputIndex, From);
	}

	UMaterialExpressionComponentMask* WaterArtMask(UMaterial* Material, UMaterialExpression* From, bool R, bool G, int32 Y)
	{
		auto* Mask = Cast<UMaterialExpressionComponentMask>(WaterArtNode(Material, UMaterialExpressionComponentMask::StaticClass(), 100, Y));
		Mask->R = R ? 1 : 0;
		Mask->G = G ? 1 : 0;
		Mask->B = 0;
		Mask->A = 0;
		Mask->Input.Connect(0, From);
		return Mask;
	}

	/** The RGB of a vector parameter (its own output is four wide). */
	UMaterialExpressionComponentMask* WaterArtRgb(UMaterial* Material, UMaterialExpression* From, int32 Y)
	{
		UMaterialExpressionComponentMask* Mask = WaterArtMask(Material, From, true, true, Y);
		Mask->B = 1;
		return Mask;
	}

	UMaterial* WaterArtMakeMaster(UVolumeTexture* CausticLight)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		// Made again: an older copy is deleted first (CreateAsset will not overwrite it).
		if (UMaterial* Old = LoadObject<UMaterial>(nullptr, *(FString(WaterArtFolder) / TEXT("M_Water.M_Water")), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			ObjectTools::ForceDeleteObjects({Old}, false);
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_Water"), WaterArtFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		Material->SetShadingModel(MSM_SingleLayerWater);
		Material->BlendMode = BLEND_Opaque;
		Material->TwoSided = false;
		// The surface is flat and its UVs run along the world's X and Y, so the ripples are made as a world normal.
		Material->bTangentSpaceNormal = false;

		auto* Position = Cast<UMaterialExpressionTextureCoordinate>(WaterArtNode(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 0));
		Position->CoordinateIndex = 0;
		auto* Flow = Cast<UMaterialExpressionTextureCoordinate>(WaterArtNode(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 80));
		Flow->CoordinateIndex = 1;
		auto* DepthUV = Cast<UMaterialExpressionTextureCoordinate>(WaterArtNode(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 160));
		DepthUV->CoordinateIndex = 2;
		auto* DepthX = WaterArtMask(Material, DepthUV, true, false, 160);
		auto* Time = WaterArtNode(Material, UMaterialExpressionTime::StaticClass(), -1400, 240);
		auto* Texture = Cast<UMaterialExpressionTextureObjectParameter>(WaterArtNode(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1100, 320));
		Texture->ParameterName = TEXT("RippleNormal");
		UTexture* Ripples = LoadObject<UTexture>(nullptr, WaterArtNormalPath);
		if (!Ripples)
		{
			UE_LOG(LogWaterArt, Warning, TEXT("%s not found (run the TerrainMaterials commandlet first); the water is flat"), WaterArtNormalPath);
			Ripples = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal"));
		}
		Texture->Texture = Ripples;
		Texture->SamplerType = SAMPLERTYPE_Normal;

		auto* Cycle = WaterArtScalar(Material, TEXT("FlowCycle"), 4.0f, 400);
		auto* Wind = WaterArtVector(Material, TEXT("WindDrift"), FLinearColor(0.05f, 0.03f, 0.0f, 0.0f), 460);
		auto* WindXY = WaterArtMask(Material, Wind, true, true, 460);

		const auto MakeCustom = [&](const TCHAR* Description, ECustomMaterialOutputType Output, const TCHAR* Body, int32 AtY)
		{
			auto* Custom = Cast<UMaterialExpressionCustom>(WaterArtNode(Material, UMaterialExpressionCustom::StaticClass(), -300, AtY));
			Custom->Description = Description;
			Custom->OutputType = Output;
			Custom->Code = FString(WaterArtCommon) + Body;
			Custom->Inputs.Reset();
			WaterArtInput(Custom, TEXT("UV"), Position);
			WaterArtInput(Custom, TEXT("Flow"), Flow);
			WaterArtInput(Custom, TEXT("T"), Time);
			WaterArtInput(Custom, TEXT("Tex"), Texture);
			WaterArtInput(Custom, TEXT("Cycle"), Cycle);
			WaterArtInput(Custom, TEXT("WindDrift"), WindXY);
			return Custom;
		};
		auto* NormalNode = MakeCustom(TEXT("WaterNormal"), CMOT_Float3, WaterArtNormalCode, 0);
		WaterArtInput(NormalNode, TEXT("Tile1"), WaterArtScalar(Material, TEXT("RippleTile1"), 3.2f, 520));
		WaterArtInput(NormalNode, TEXT("Tile2"), WaterArtScalar(Material, TEXT("RippleTile2"), 1.3f, 580));
		WaterArtInput(NormalNode, TEXT("Tile3"), WaterArtScalar(Material, TEXT("RippleTile3"), 0.45f, 600));
		WaterArtInput(NormalNode, TEXT("Ripple"), WaterArtScalar(Material, TEXT("RippleStrength"), 2.0f, 640));
		WaterArtInput(NormalNode, TEXT("Depth"), DepthX);
		WaterArtInput(NormalNode, TEXT("Unpack"), WaterArtScalar(Material, TEXT("RippleUnpack"), 1.0f, 1640));
		auto* WaveTex = Cast<UMaterialExpressionTextureObjectParameter>(WaterArtNode(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1100, 1400));
		WaveTex->ParameterName = TEXT("WaveTex");
		WaveTex->Texture = LoadObject<UTexture>(nullptr, WaterArtBlankPath);
		WaveTex->SamplerType = SAMPLERTYPE_Color;
		WaterArtInput(NormalNode, TEXT("WaveTex"), WaveTex);
		WaterArtInput(NormalNode, TEXT("WaveOrigin"), WaterArtVector(Material, TEXT("WaveOrigin"), FLinearColor(0.0f, 0.0f, 1.0f, 0.0f), 1460));
		WaterArtInput(NormalNode, TEXT("WaveRes"), WaterArtScalar(Material, TEXT("WaveRes"), 256.0f, 1520));
		WaterArtInput(NormalNode, TEXT("WaveStrength"), WaterArtScalar(Material, TEXT("WaveStrength"), 1.0f, 1580));

		auto* FoamNode = MakeCustom(TEXT("WaterFoam"), CMOT_Float4, WaterArtFoamCode, 500);
		WaterArtInput(FoamNode, TEXT("Depth"), DepthX);
		WaterArtInput(FoamNode, TEXT("Churn"), WaterArtMask(Material, DepthUV, false, true, 220));
		WaterArtInput(FoamNode, TEXT("ChurnFoam"), WaterArtScalar(Material, TEXT("ChurnFoam"), 1.2f, 1000));
		WaterArtInput(FoamNode, TEXT("FoamTile"), WaterArtScalar(Material, TEXT("FoamTile"), 1.7f, 700));
		WaterArtInput(FoamNode, TEXT("ShoreFoamDepth"), WaterArtScalar(Material, TEXT("ShoreFoamDepth"), 0.15f, 760));
		WaterArtInput(FoamNode, TEXT("FastFoamFrom"), WaterArtScalar(Material, TEXT("FastFoamFrom"), 0.7f, 820));
		WaterArtInput(FoamNode, TEXT("FoamStrength"), WaterArtScalar(Material, TEXT("FoamStrength"), 0.5f, 880));
		WaterArtInput(FoamNode, TEXT("Roughness"), WaterArtScalar(Material, TEXT("Roughness"), 0.02f, 940));

		auto* Foam = WaterArtMask(Material, FoamNode, true, false, 600);
		auto* Rough = WaterArtMask(Material, FoamNode, false, true, 700);
		auto* FoamColor = WaterArtVector(Material, TEXT("FoamColor"), FLinearColor(0.75f, 0.74f, 0.68f), 800);
		UMaterialEditingLibrary::ConnectMaterialProperty(WaterArtRgb(Material, FoamColor, 800), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Foam, TEXT(""), MP_Opacity);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
		// The swell lifts the surface in the vertex shader and tilts the ripples' normal in the pixel shader.
		auto* SwellNow = WaterArtMask(Material, WaterArtVector(Material, TEXT("Swell"), FLinearColor(0.0f, 0.0f, 0.0f, 0.0f), 1700), true, true, 1700);
		auto* SwellScale = WaterArtScalar(Material, TEXT("SwellScale"), 1.0f, 1760);
		auto* SwellSea = WaterArtNode(Material, UMaterialExpressionVertexColor::StaticClass(), -1400, 1820);
		const auto SwellNode = [&](const TCHAR* Description, const TCHAR* Body, int32 AtY)
		{
			auto* Custom = Cast<UMaterialExpressionCustom>(WaterArtNode(Material, UMaterialExpressionCustom::StaticClass(), -100, AtY));
			Custom->Description = Description;
			Custom->OutputType = CMOT_Float3;
			Custom->Code = FString(WaterArtSwellCommon) + Body;
			Custom->Inputs.Reset();
			WaterArtInput(Custom, TEXT("UV"), Position);
			WaterArtInput(Custom, TEXT("Depth"), DepthX);
			WaterArtInput(Custom, TEXT("Swell"), SwellNow);
			WaterArtInput(Custom, TEXT("SwellScale"), SwellScale);
			WaterArtInput(Custom, TEXT("Sea"), SwellSea, 1);  // red
			return Custom;
		};
		auto* SwellTilt = SwellNode(TEXT("WaterSwellTilt"), WaterArtSwellTiltCode, 1700);
		WaterArtInput(SwellTilt, TEXT("Normal"), NormalNode);
		UMaterialEditingLibrary::ConnectMaterialProperty(SwellTilt, TEXT(""), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(SwellNode(TEXT("WaterSwell"), WaterArtSwellCode, 1900), TEXT(""), MP_WorldPositionOffset);
		UMaterialEditingLibrary::ConnectMaterialProperty(WaterArtScalar(Material, TEXT("Specular"), 0.255f, 1000), TEXT(""), MP_Specular);
		UMaterialEditingLibrary::ConnectMaterialProperty(WaterArtScalar(Material, TEXT("RefractionIndex"), 1.33f, 1060), TEXT(""), MP_Refraction);

		// Murky lowland tropical water: per metre it takes out blue most, then red, and green least, and scatters a
		// little green-brown back, so the bed shows clearly through the first 30 to 50 cm and is gone by about 1.5 m.
		auto* Out = Cast<UMaterialExpressionSingleLayerWaterMaterialOutput>(WaterArtNode(Material, UMaterialExpressionSingleLayerWaterMaterialOutput::StaticClass(), 300, 900));
		// The parameters are per metre; Unreal's water shading measures the depth in centimetres, so they are scaled by 0.01
		// (W1 as first built missed this: the water was a hundred times too thick and looked opaque).
		const auto PerCm = [&](UMaterialExpression* From, int32 AtY)
		{
			auto* Mul = Cast<UMaterialExpressionMultiply>(WaterArtNode(Material, UMaterialExpressionMultiply::StaticClass(), 200, AtY));
			Mul->A.Connect(0, From);
			Mul->ConstB = 0.01f;
			return Mul;
		};
		Out->AbsorptionCoefficients.Connect(0, PerCm(WaterArtRgb(Material, WaterArtVector(Material, TEXT("Absorption"), FLinearColor(1.1f, 0.8f, 2.0f), 1100), 1100), 1100));
		Out->ScatteringCoefficients.Connect(0, PerCm(WaterArtRgb(Material, WaterArtVector(Material, TEXT("Scattering"), FLinearColor(0.08f, 0.1f, 0.06f), 1160), 1160), 1160));
		Out->PhaseG.Connect(0, WaterArtScalar(Material, TEXT("PhaseG"), 0.2f, 1220));
		auto* Bed = Cast<UMaterialExpressionCustom>(WaterArtNode(Material, UMaterialExpressionCustom::StaticClass(), 0, 2100));
		Bed->Description = TEXT("WaterCaustics");
		Bed->OutputType = CMOT_Float3;
		Bed->Code = WaterArtCausticCode;
		Bed->Inputs.Reset();
		WaterArtInput(Bed, TEXT("UV"), Position);
		WaterArtInput(Bed, TEXT("Depth"), DepthX);
		WaterArtInput(Bed, TEXT("Flow"), Flow);
		WaterArtInput(Bed, TEXT("T"), Time);
		WaterArtInput(Bed, TEXT("Eye"), WaterArtNode(Material, UMaterialExpressionCameraVectorWS::StaticClass(), -1400, 2100));
		WaterArtInput(Bed, TEXT("Dist"), WaterArtNode(Material, UMaterialExpressionPixelDepth::StaticClass(), -1400, 2160));
		WaterArtInput(Bed, TEXT("Sky"), SwellSea, 2);  // green
		auto* LightNode = Cast<UMaterialExpressionTextureObjectParameter>(WaterArtNode(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1100, 2220));
		LightNode->ParameterName = TEXT("CausticLight");
		LightNode->Texture = CausticLight;
		LightNode->SamplerType = SAMPLERTYPE_LinearColor;
		WaterArtInput(Bed, TEXT("Light"), LightNode);
		WaterArtInput(Bed, TEXT("Caustics"), WaterArtScalar(Material, TEXT("Caustics"), 0.0f, 2280));  // USimWaterSubsystem: the player's setting
		WaterArtInput(Bed, TEXT("Sun"), WaterArtScalar(Material, TEXT("CausticSun"), 1.0f, 2340));     // and how much sun there is
		WaterArtInput(Bed, TEXT("Indoors"), WaterArtScalar(Material, TEXT("CausticIndoors"), 0.45f, 2400));
		WaterArtInput(Bed, TEXT("Near"), WaterArtScalar(Material, TEXT("CausticNear"), 45.0f, 2460));  // metres from the camera it is drawn to
		WaterArtInput(Bed, TEXT("Tile"), WaterArtScalar(Material, TEXT("CausticTile"), static_cast<float>(CausticBake::TileM), 2520));
		WaterArtInput(Bed, TEXT("Loop"), WaterArtScalar(Material, TEXT("CausticLoop"), static_cast<float>(CausticBake::LoopSeconds), 2580));
		WaterArtInput(Bed, TEXT("Cells"), WaterArtScalar(Material, TEXT("CausticCells"), static_cast<float>(CausticBake::Cells), 2640));
		WaterArtInput(Bed, TEXT("Most"), WaterArtScalar(Material, TEXT("CausticMost"), CausticBake::Most, 2700));
		Out->ColorScaleBehindWater.Connect(0, Bed);

		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	/** M_WaterWaveStep: one step of the W2 wave simulation, drawn into a render target (unlit, the height as emissive). */
	UMaterial* WaterArtMakeWaveStep()
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		if (UMaterial* Old = LoadObject<UMaterial>(nullptr, *(FString(WaterArtFolder) / TEXT("M_WaterWaveStep.M_WaterWaveStep")), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			ObjectTools::ForceDeleteObjects({Old}, false);
		}
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_WaterWaveStep"), WaterArtFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		Material->SetShadingModel(MSM_Unlit);
		Material->BlendMode = BLEND_Opaque;

		auto* Custom = Cast<UMaterialExpressionCustom>(WaterArtNode(Material, UMaterialExpressionCustom::StaticClass(), -300, 0));
		Custom->Description = TEXT("WaveStep");
		Custom->OutputType = CMOT_Float3;
		FString Pushes;
		for (int32 I = 0; I < WaterArtPushes; ++I)
		{
			Pushes += FString::Printf(TEXT("{ float2 d = world - Imp%d.xy; float r = max(Imp%d.z, 0.05); push += Imp%d.w * exp(-dot(d, d) / (r * r)); }\n"), I, I, I);
		}
		Custom->Code = FString(WaterArtWaveStepCode).Replace(TEXT("PUSHES"), *Pushes);
		Custom->Inputs.Reset();

		auto* UV = Cast<UMaterialExpressionTextureCoordinate>(WaterArtNode(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 0));
		UV->CoordinateIndex = 0;
		WaterArtInput(Custom, TEXT("UV"), UV);
		int32 Y = 80;
		for (const TCHAR* Name : {TEXT("Cur"), TEXT("Prev"), TEXT("Mask")})
		{
			auto* Tex = Cast<UMaterialExpressionTextureObjectParameter>(WaterArtNode(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1100, Y));
			Tex->ParameterName = FName(FString(TEXT("Wave")) + Name);
			Tex->Texture = LoadObject<UTexture>(nullptr, WaterArtBlankPath);
			Tex->SamplerType = SAMPLERTYPE_Color;
			WaterArtInput(Custom, Name, Tex);
			Y += 80;
		}
		WaterArtInput(Custom, TEXT("Res"), WaterArtScalar(Material, TEXT("Res"), 256.0f, Y));
		WaterArtInput(Custom, TEXT("K"), WaterArtScalar(Material, TEXT("K"), 0.0f, Y + 60));
		WaterArtInput(Custom, TEXT("Damp"), WaterArtScalar(Material, TEXT("Damp"), 0.98f, Y + 120));
		WaterArtInput(Custom, TEXT("Shift"), WaterArtVector(Material, TEXT("Shift"), FLinearColor::Transparent, Y + 180));
		WaterArtInput(Custom, TEXT("Origin"), WaterArtVector(Material, TEXT("Origin"), FLinearColor(0.0f, 0.0f, 64.0f, 0.0f), Y + 240));
		WaterArtInput(Custom, TEXT("MaskSize"), WaterArtVector(Material, TEXT("MaskSize"), FLinearColor(1.0f, 1.0f, 0.0f, 0.0f), Y + 300));
		WaterArtInput(Custom, TEXT("DriftDt"), WaterArtScalar(Material, TEXT("DriftDt"), 0.0f, Y + 360));
		WaterArtInput(Custom, TEXT("FlowScale"), WaterArtScalar(Material, TEXT("FlowScale"), 40.0f, Y + 420));
		for (int32 I = 0; I < WaterArtPushes; ++I)
		{
			const FString Name = FString::Printf(TEXT("Imp%d"), I);
			// Output 5 is the parameter's RGBA (output 0 is only RGB).
			WaterArtInput(Custom, *Name, WaterArtVector(Material, *Name, FLinearColor::Transparent, Y + 360 + I * 60), 5);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_EmissiveColor);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	// The waterfalls (docs/design/mountains.md, WaterfallSubsystem.cpp). Value noise made in the shader, so no texture is
	// needed. A sheet vertex gives UV0 = (metres across, metres fallen along the curve), UV1 = (speed m/s, layer 0 core or
	// 1 veil), UV2.x = share of the drop (0 at the lip, 1 at the pool), vertex alpha = how solid it is (edges fade).
	const TCHAR* const WaterArtFallNoise = TEXT(
		"struct FallNoise {\n"
		"  float H(float2 p) { p = frac(p * float2(127.1, 311.7)); p += dot(p, p.yx + 19.19); return frac(p.x * p.y); }\n"
		"  float V(float2 p) { float2 i = floor(p); float2 f = frac(p); f = f * f * (3.0 - 2.0 * f);\n"
		"    return lerp(lerp(H(i), H(i + float2(1, 0)), f.x), lerp(H(i + float2(0, 1)), H(i + float2(1, 1)), f.x), f.y); }\n"
		"};\n"
		"FallNoise FN;\n");
	const TCHAR* const WaterArtSheetCode = TEXT(
		"float y = UV.y - T * Speed.x * 0.9;\n"
		"float layer = Speed.y;\n"
		"float2 p1 = float2(UV.x * 5.0 + layer * 3.1, y * 0.55);\n"
		"float2 p2 = float2(UV.x * 13.0 + 7.3, y * 1.3 - T * 0.6);\n"
		"float n = 0.6 * FN.V(p1) + 0.4 * FN.V(p2);\n"
		"float streak = smoothstep(0.3, 0.78, n);\n"
		"float churn = saturate(Share.x * 1.4);\n"
		"float breakup = lerp(1.0, 0.7 + 0.6 * FN.V(p2 * 2.1 + 3.7), churn);\n"
		"float opacity = saturate(Solid * lerp(0.5, 0.92, streak) * breakup * Opacity);\n"
		"float white = saturate(lerp(0.45, 1.0, streak * 0.7 + churn * 0.5));\n"
		"return float4(white, opacity, 0.0, 0.0);\n");
	// Spray: UV0 0..1 over a quad (v 0 at the top of a standing one), UV1.x 0-3 standing, 4 lying on the water.
	const TCHAR* const WaterArtMistCode = TEXT(
		"float2 c = UV - 0.5;\n"
		"float lying = step(3.5, Kind.x);\n"
		"float r = lying > 0.5 ? length(c) * 2.0 : length(float2(c.x * 2.0, (1.0 - UV.y) * 1.1));\n"
		"float soft = saturate(1.0 - r); soft *= soft;\n"
		"float2 p = float2(UV.x * 3.0 + Kind.x * 1.7, UV.y * 2.0 + T * (lying > 0.5 ? 0.15 : 0.45));\n"
		"float n = 0.65 * FN.V(p) + 0.35 * FN.V(p * 2.3 + 5.1);\n"
		"return soft * lerp(0.35, 1.0, n) * Strength * saturate(Drop.y / 12.0 + 0.4);\n");

	UMaterial* WaterArtFreshMaterial(const TCHAR* Name)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		if (UMaterial* Old = LoadObject<UMaterial>(nullptr, *(FString(WaterArtFolder) / FString::Printf(TEXT("%s.%s"), Name, Name)), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			ObjectTools::ForceDeleteObjects({Old}, false);
		}
		return Cast<UMaterial>(Tools.CreateAsset(Name, WaterArtFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
	}

	UMaterialExpressionTextureCoordinate* WaterArtUV(UMaterial* Material, int32 Index, int32 Y)
	{
		auto* UV = Cast<UMaterialExpressionTextureCoordinate>(WaterArtNode(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, Y));
		UV->CoordinateIndex = Index;
		return UV;
	}

	/** M_Waterfall: the falling sheet, translucent and lit, white streaks running down over darker water. */
	UMaterial* WaterArtMakeWaterfall()
	{
		UMaterial* Material = WaterArtFreshMaterial(TEXT("M_Waterfall"));
		if (!Material)
		{
			return nullptr;
		}
		Material->BlendMode = BLEND_Translucent;
		Material->TwoSided = true;
		Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		auto* Custom = Cast<UMaterialExpressionCustom>(WaterArtNode(Material, UMaterialExpressionCustom::StaticClass(), -300, 0));
		Custom->Description = TEXT("WaterfallSheet");
		Custom->OutputType = CMOT_Float4;
		Custom->Inputs.Reset();
		// The noise helper is a struct inside the node's function (HLSL allows local structs with methods).
		Custom->Code = FString(WaterArtFallNoise) + WaterArtSheetCode;
		WaterArtInput(Custom, TEXT("UV"), WaterArtUV(Material, 0, 0));
		WaterArtInput(Custom, TEXT("Speed"), WaterArtUV(Material, 1, 80));
		WaterArtInput(Custom, TEXT("Share"), WaterArtUV(Material, 2, 160));
		auto* Vertex = WaterArtNode(Material, UMaterialExpressionVertexColor::StaticClass(), -1400, 240);
		WaterArtInput(Custom, TEXT("Solid"), Vertex, 4);  // alpha
		WaterArtInput(Custom, TEXT("T"), WaterArtNode(Material, UMaterialExpressionTime::StaticClass(), -1400, 320));
		WaterArtInput(Custom, TEXT("Opacity"), WaterArtScalar(Material, TEXT("Opacity"), 0.9f, 400));
		auto* White = WaterArtMask(Material, Custom, true, false, 0);
		auto* Alpha = WaterArtMask(Material, Custom, false, true, 100);
		auto* Lerp = Cast<UMaterialExpressionCustom>(WaterArtNode(Material, UMaterialExpressionCustom::StaticClass(), 0, 300));
		Lerp->Description = TEXT("WaterfallColour");
		Lerp->OutputType = CMOT_Float3;
		Lerp->Code = TEXT("return lerp(Water, Foam, W);");
		Lerp->Inputs.Reset();
		WaterArtInput(Lerp, TEXT("Water"), WaterArtRgb(Material, WaterArtVector(Material, TEXT("WaterColor"), FLinearColor(0.18f, 0.25f, 0.24f), 500), 500));
		WaterArtInput(Lerp, TEXT("Foam"), WaterArtRgb(Material, WaterArtVector(Material, TEXT("FoamColor"), FLinearColor(0.82f, 0.85f, 0.84f), 560), 560));
		WaterArtInput(Lerp, TEXT("W"), White);
		UMaterialEditingLibrary::ConnectMaterialProperty(Lerp, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Alpha, TEXT(""), MP_Opacity);
		UMaterialEditingLibrary::ConnectMaterialProperty(WaterArtScalar(Material, TEXT("Roughness"), 0.25f, 640), TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	/** M_WaterfallMist: the spray at a waterfall's foot, soft translucent puffs drifting up. */
	UMaterial* WaterArtMakeWaterfallMist()
	{
		UMaterial* Material = WaterArtFreshMaterial(TEXT("M_WaterfallMist"));
		if (!Material)
		{
			return nullptr;
		}
		Material->BlendMode = BLEND_Translucent;
		Material->TwoSided = true;
		Material->TranslucencyLightingMode = TLM_VolumetricNonDirectional;
		auto* Custom = Cast<UMaterialExpressionCustom>(WaterArtNode(Material, UMaterialExpressionCustom::StaticClass(), -300, 0));
		Custom->Description = TEXT("WaterfallMist");
		Custom->OutputType = CMOT_Float1;
		Custom->Inputs.Reset();
		Custom->Code = FString(WaterArtFallNoise) + WaterArtMistCode;
		WaterArtInput(Custom, TEXT("UV"), WaterArtUV(Material, 0, 0));
		WaterArtInput(Custom, TEXT("Kind"), WaterArtUV(Material, 1, 80));
		WaterArtInput(Custom, TEXT("Drop"), WaterArtUV(Material, 2, 160));
		WaterArtInput(Custom, TEXT("T"), WaterArtNode(Material, UMaterialExpressionTime::StaticClass(), -1400, 240));
		WaterArtInput(Custom, TEXT("Strength"), WaterArtScalar(Material, TEXT("MistStrength"), 0.35f, 320));
		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_Opacity);
		UMaterialEditingLibrary::ConnectMaterialProperty(WaterArtRgb(Material, WaterArtVector(Material, TEXT("MistColor"), FLinearColor(0.85f, 0.88f, 0.9f), 400), 400), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(WaterArtScalar(Material, TEXT("MistRoughness"), 1.0f, 480), TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	bool WaterArtReportErrors(UMaterial* Material)
	{
		bool bErrors = false;
		if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
		{
			for (const FString& Error : Resource->GetCompileErrors())
			{
				UE_LOG(LogWaterArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		return bErrors;
	}
}

UWaterArtCommandlet::UWaterArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UWaterArtCommandlet::Main(const FString& Params)
{
	UVolumeTexture* CausticLight = WaterArtMakeCaustics();
	if (!CausticLight || !WaterArtSave(CausticLight))
	{
		UE_LOG(LogWaterArt, Error, TEXT("Could not make the caustics' light"));
		return 1;
	}
	UMaterial* Master = WaterArtMakeMaster(CausticLight);
	UMaterial* WaveStep = WaterArtMakeWaveStep();
	UMaterial* Fall = WaterArtMakeWaterfall();
	UMaterial* Mist = WaterArtMakeWaterfallMist();
	if (!Master || !WaveStep || !Fall || !Mist)
	{
		UE_LOG(LogWaterArt, Error, TEXT("Could not make the water materials"));
		return 1;
	}
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	const bool bErrors = WaterArtReportErrors(Master) | WaterArtReportErrors(WaveStep) | WaterArtReportErrors(Fall) | WaterArtReportErrors(Mist);
	const bool bSaved = WaterArtSave(Master) && WaterArtSave(WaveStep) && WaterArtSave(Fall) && WaterArtSave(Mist);
	UE_LOG(LogWaterArt, Display, TEXT("%s %s/M_Water, M_WaterWaveStep, M_Waterfall and M_WaterfallMist%s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), WaterArtFolder, bErrors ? TEXT(" (with errors)") : TEXT(""));
	return bSaved && !bErrors ? 0 : 1;
}
