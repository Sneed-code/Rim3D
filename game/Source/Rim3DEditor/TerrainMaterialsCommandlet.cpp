#include "TerrainMaterialsCommandlet.h"

#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Dom/JsonObject.h"
#include "Engine/Texture2D.h"
#include "Engine/Texture2DArray.h"
#include "Factories/MaterialFactoryNew.h"
#include "Factories/MaterialInstanceConstantFactoryNew.h"
#include "IAssetTools.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObject.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "ShaderCompiler.h"
#include "TextureCompiler.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "LavaFxData.h"

DEFINE_LOG_CATEGORY_STATIC(LogTerrainMaterials, Log, All);

namespace
{
	const TCHAR* const TerrFolder = TEXT("/Game/Rim3D/Generated/Terrain");
	const TCHAR* const TerrLayers[4] = {TEXT("grass"), TEXT("sand"), TEXT("gravel"), TEXT("rock")};
	const TCHAR* const TerrLayerNames[4] = {TEXT("Grass"), TEXT("Sand"), TEXT("Gravel"), TEXT("Rock")};

	// What the terrain mesh gives each vertex (TerrainSubsystem.cpp, FTerrMesh):
	//   vertex colour RGB = a tint (0.5 is 1.0), A = 1 where the colour is used as it is (roofs, and no texture)
	//   UV1 = (sand, rock) weights, UV2 = (gravel, water) weights; the rest is grass. UV3 = a volcano's rock (how much, what kind).
	// Steep ground turns to rock here, from the vertex normal.
	const TCHAR* const TerrCommon = TEXT(
		"float3 n = normalize(N);\n"
		"float sand = UV1.x; float rock = UV1.y; float gravel = UV2.x; float water = UV2.y;\n"
		"float grass = saturate(1.0 - sand - rock - gravel - water);\n"
		"float steep = (1.0 - smoothstep(SlopeFull, SlopeFrom, n.z)) * (1.0 - water);\n"
		"grass *= 1.0 - steep; sand *= 1.0 - steep; gravel *= 1.0 - steep; rock = rock * (1.0 - steep) + steep;\n"
		// Moss and plants take the flat tops of rock (the tropics' cliffs are green on top); the sides stay bare.
		"float mossTop = rock * smoothstep(0.82, 0.97, n.z) * RockMoss; grass += mossTop; rock -= mossTop;\n"
		"float2 bq = P.xy / 140.0; float2 bi = floor(bq); float2 bf = frac(bq); bf = bf * bf * (3.0 - 2.0 * bf);\n"
		"float4 b00 = frac(sin(float4(dot(bi, float2(127.1, 311.7)), dot(bi, float2(269.5, 183.3)), dot(bi, float2(419.2, 371.9)), dot(bi, float2(91.7, 233.1)))) * 43758.5453);\n"
		"float4 b10 = frac(sin(float4(dot(bi + float2(1, 0), float2(127.1, 311.7)), dot(bi + float2(1, 0), float2(269.5, 183.3)), dot(bi + float2(1, 0), float2(419.2, 371.9)), dot(bi + float2(1, 0), float2(91.7, 233.1)))) * 43758.5453);\n"
		"float4 b01 = frac(sin(float4(dot(bi + float2(0, 1), float2(127.1, 311.7)), dot(bi + float2(0, 1), float2(269.5, 183.3)), dot(bi + float2(0, 1), float2(419.2, 371.9)), dot(bi + float2(0, 1), float2(91.7, 233.1)))) * 43758.5453);\n"
		"float4 b11 = frac(sin(float4(dot(bi + float2(1, 1), float2(127.1, 311.7)), dot(bi + float2(1, 1), float2(269.5, 183.3)), dot(bi + float2(1, 1), float2(419.2, 371.9)), dot(bi + float2(1, 1), float2(91.7, 233.1)))) * 43758.5453);\n"
		"float4 bn = lerp(lerp(b00, b10, bf.x), lerp(b01, b11, bf.x), bf.y);\n"
		"grass *= 0.35 + 1.3 * bn.x; sand *= 0.35 + 1.3 * bn.y; gravel *= 0.35 + 1.3 * bn.z; rock *= 0.35 + 1.3 * bn.w;\n"
		"float total = max(grass + sand + gravel + rock + water, 0.0001);\n"
		"grass /= total; sand /= total; gravel /= total; rock /= total; water /= total;\n"
		"float3 tw = pow(abs(n), 4.0); tw /= (tw.x + tw.y + tw.z);\n"
		"float2 uvG = P.xy / (TileGrass * 100.0);\n"
		"float2 uvS = P.xy / (TileSand * 100.0);\n"
		"float2 uvV = P.xy / (TileGravel * 100.0);\n"
		"float2 rockX = P.yz / (TileRock * 100.0);\n"
		"float2 rockY = P.xz / (TileRock * 100.0);\n"
		"float2 rockZ = P.xy / (TileRock * 100.0);\n"
		// Texture variants (assets/terrain_textures.json "variantPools"): the ground is cut into wobbly patches about
		// VarPatch metres wide on two grids half a patch apart; each patch picks one set from its layer's pool (slot 0 is
		// the layer's own texture, slot k is array slice Pool<Layer> + k - 1) and the two grids blend softly at the edges.
		"float2 vq = P.xy / (VarPatch * 100.0);\n"
		"vq += 0.35 * float2(sin(vq.y * 1.37 + 0.6), sin(vq.x * 1.11 + 2.1));\n"
		"float2 vfa = frac(vq) * 2.0 - 1.0; float2 vfb = frac(vq + 0.5) * 2.0 - 1.0;\n"
		"float vwa = pow(saturate((1.0 - abs(vfa.x)) * (1.0 - abs(vfa.y))), 2.0); float vwb = pow(saturate((1.0 - abs(vfb.x)) * (1.0 - abs(vfb.y))), 2.0);\n"
		"vwa /= max(vwa + vwb, 1e-4); vwb = 1.0 - vwa;\n"
		"float2 vca = floor(vq); float2 vcb = floor(vq + 0.5) + 0.5;\n"
		"float4 vha = frac(sin(float4(dot(vca, float2(127.1, 311.7)), dot(vca, float2(269.5, 183.3)), dot(vca, float2(419.2, 371.9)), dot(vca, float2(91.7, 233.1)))) * 43758.5453);\n"
		"float4 vhb = frac(sin(float4(dot(vcb, float2(127.1, 311.7)), dot(vcb, float2(269.5, 183.3)), dot(vcb, float2(419.2, 371.9)), dot(vcb, float2(91.7, 233.1)))) * 43758.5453);\n"
		"float4 vCount = float4(PoolGrassN, PoolSandN, PoolGravelN, PoolRockN) * step(0.5, VarOn);\n"
		"float4 vStart = float4(PoolGrass, PoolSand, PoolGravel, PoolRock) - 1.0;\n"
		"float4 vsa = floor(vha * (vCount + 1.0)); float4 vsb = floor(vhb * (vCount + 1.0));\n"
		// The rock's variant goes on along its strongest projection only (two samples, not six).
		"float2 rockV = tw.x > tw.y && tw.x > tw.z ? rockX : (tw.y > tw.z ? rockY : rockZ);\n"
		// UV3: how much of the ground is a volcano's own rock (over 1: with sulphur), and what kind (1 obsidian .. -1 cinder).
		"float lavaTake = UV3.x > 0.01 ? smoothstep(0.30, 0.45, min(UV3.x, 1.0) + (VrNoise(P / 700.0) - 0.5) * 0.4) * (1.0 - water) * (1.0 - VCA) : 0.0;\n"
		"#if PIXELSHADER\n"
		"float3 lavaX = ddx(P) / 100.0; float3 lavaY = ddy(P) / 100.0;\n"
		"#else\n"
		"float3 lavaX = 0.0; float3 lavaY = 0.0;\n"
		"#endif\n"
		"#if PIXELSHADER\n"
		"float4 vdG = float4(ddx(uvG), ddy(uvG)); float4 vdS = float4(ddx(uvS), ddy(uvS)); float4 vdV = float4(ddx(uvV), ddy(uvV)); float4 vdR = float4(ddx(rockV), ddy(rockV));\n"
		"#else\n"
		"float4 vdG = 0.0; float4 vdS = 0.0; float4 vdV = 0.0; float4 vdR = 0.0;\n"
		"#endif\n");

	// The wet muddy ground (docs/design/ground-surface.md), shared by both nodes after TerrCommon. GroundState holds one
	// texel per map cell (R puddle fill, G wear, B the ground's own mud, A damp; written by UGroundSurfaceSubsystem). The
	// mud layer's height map places mud in the low spots first, gives the puddles their shape (water fills the lowest
	// part of the cell first) and, at GroundDetail 2, the parallax depth of mud and ruts. Everything is behind one branch
	// on the levels, so with all of them Off the ground costs what it did before. The state and the height use the view's
	// shared samplers, so the material stays well inside the sampler limit (the colour and normal keep their own, filtered).
	const TCHAR* const TerrGroundCode = TEXT(
		"float2 uvM = P.xy / (TileMud * 100.0);\n"
		"float2 uvR = P.xy / (TileMud * 370.0) + float2(0.37, 0.71);\n"
		// Gradients for the explicit samples (the parallax loop); none in shaders that have no pixel quads (ray tracing).
		"#if PIXELSHADER\n"
		"float4 dM = float4(ddx(uvM), ddy(uvM));\n"
		"float4 dR = float4(ddx(uvR), ddy(uvR));\n"
		"#else\n"
		"float4 dM = 0.0; float4 dR = 0.0;\n"
		"#endif\n"
		"float mudMask = 0.0; float puddle = 0.0; float rim = 0.0; float damp = 0.0; float2 uvMp = uvM;\n"
		"float groundOn = (1.0 - VCA) * (1.0 - water) * (1.0 - saturate(rock * 1.5));\n"
		"[branch] if (GroundDetail + GroundPuddles + GroundTracks > 0.5 && groundOn > 0.01)\n"
		"{\n"
		"  float2 uvS = (P.xy - float2(GroundMapX, GroundMapY)) * 0.01 * float2(GroundInvW, GroundInvH);\n"
		"  float4 gs = Texture2DSampleLevel(GroundState, View.MaterialTextureBilinearClampedSampler, uvS, 0.0);\n"
		"  float wearT = GroundTracks > 0.5 ? gs.g : 0.0;\n"
		"  float mudAmt = GroundDetail > 0.5 ? saturate(max(gs.b, wearT * 1.2)) * groundOn : 0.0;\n"
		// Parallax (High): march down the mud's height map toward the eye, within PomDistance, deeper where muddier.
		"  float fade = 1.0 - smoothstep(PomDistance * 70.0, PomDistance * 100.0, D);\n"
		"  [branch] if (GroundDetail > 1.5 && mudAmt > 0.02 && fade > 0.0)\n"
		"  {\n"
		"    float3 v = normalize(CamV);\n"
		"    float2 dir = -v.xy / max(v.z, 0.3) * (PomDepth * mudAmt * fade) / (TileMud * 100.0);\n"
		"    float steps = lerp(12.0, 5.0, saturate(v.z));\n"
		"    float layer = 1.0 / steps; float cur = 1.0;\n"
		"    float h = Texture2DSampleGrad(MudH, View.MaterialTextureBilinearWrapedSampler, uvMp, dM.xy, dM.zw).r;\n"
		"    [loop] for (int i = 0; i < 12 && h < cur; ++i) { cur -= layer; uvMp += dir * layer; h = Texture2DSampleGrad(MudH, View.MaterialTextureBilinearWrapedSampler, uvMp, dM.xy, dM.zw).r; }\n"
		"  }\n"
		"  float hM = Texture2DSampleGrad(MudH, View.MaterialTextureBilinearWrapedSampler, uvMp, dM.xy, dM.zw).r;\n"
		"  float hR = Texture2DSampleGrad(MudH, View.MaterialTextureBilinearWrapedSampler, uvR, dR.xy, dR.zw).r;\n"
		// Mud fills the low spots first, the whole patch once it is thick.
		"  mudMask = saturate((mudAmt * 1.3 - (0.15 + 0.7 * hM)) * 5.0);\n"
		"  float hs = lerp(hR, hM * 0.85, mudMask);\n"
		"  float level = gs.r * 1.15 - 0.1;\n"
		"  float pOn = GroundPuddles > 0.5 ? groundOn : 0.0;\n"
		"  puddle = saturate((level - hs) * 14.0) * step(0.004, gs.r) * pOn;\n"
		"  rim = saturate((level + 0.12 - hs) * 6.0) * step(0.004, gs.r) * pOn;\n"
		"  damp = gs.a * pOn;\n"
		"}\n");

	// The ground close up (docs/design/clean-shade.md): a 1k or 2k photo over three metres is 340 to 680 pixels a metre, a blur at one's
	// own feet. Within nine metres each layer's own texture is laid on once more, turned and 5.7 times smaller, as light and dark round its
	// own average (and as bumps): the colour, and what it throws on, stay what they were. No new texture and no new sampler. Not in
	// shaders without pixel quads (ray tracing), and off with Ground detail.
	const TCHAR* const TerrCloseCode = TEXT(
		"#if PIXELSHADER\n"
		"float closeUp = GroundDetail > 0.5 ? (1.0 - smoothstep(350.0, 900.0, D)) * (1.0 - VCA) * (1.0 - water) * (1.0 - puddle) * (1.0 - lavaTake) : 0.0;\n"
		"#else\n"
		"float closeUp = 0.0;\n"
		"#endif\n"
		// Turned by 37 degrees, so that the repeat does not lie along the big one's.
		"const float2x2 closeTurn = float2x2(0.7986, -0.6018, 0.6018, 0.7986) * 5.7;\n"
		"#define TERR_CLOSE_UV(uv) (mul(closeTurn, uv) + 0.37)\n"
		"#define TERR_CLOSE(tex, uv, d) tex.SampleGrad(tex##Sampler, TERR_CLOSE_UV(uv), mul(closeTurn, d.xy), mul(closeTurn, d.zw))\n");

	// A shader may use 16 samplers and the engine's own passes need some of them. The four layers keep their own; the mud,
	// the water and the variant arrays share the world textures' wrapping sampler (Material.Wrap_WorldGroupSettings: the
	// same texture group, so the same filtering), and the state and the height use the view's.
	const TCHAR* const TerrColorCode = TEXT(
		"float2 uvG2 = float2(uvG.x * 0.21 - uvG.y * 0.12, uvG.x * 0.12 + uvG.y * 0.21);\n"
		"float3 grassC = lerp(Texture2DSample(GrassC, GrassCSampler, uvG).rgb, Texture2DSample(GrassC, GrassCSampler, uvG2).rgb, 0.4);\n"
		"float3 sandC = Texture2DSample(SandC, SandCSampler, uvS).rgb;\n"
		"float3 gravelC = Texture2DSample(GravelC, GravelCSampler, uvV).rgb;\n"
		"float3 rockC = tw.x * Texture2DSample(RockC, RockCSampler, rockX).rgb + tw.y * Texture2DSample(RockC, RockCSampler, rockY).rgb + tw.z * Texture2DSample(RockC, RockCSampler, rockZ).rgb;\n"
		// Variant patches replace the layer's own texture where their slot is not 0 (see TerrCommon).
		"#define TERR_VARC(base, uv, d, i) \\\n"
		"  [branch] if (vsa[i] > 0.5) base += vwa * (VarC.SampleGrad(Material.Wrap_WorldGroupSettings, float3(uv, vStart[i] + vsa[i]), d.xy, d.zw).rgb - base); \\\n"
		"  [branch] if (vsb[i] > 0.5) base += vwb * (VarC.SampleGrad(Material.Wrap_WorldGroupSettings, float3(uv, vStart[i] + vsb[i]), d.xy, d.zw).rgb - base);\n"
		"[branch] if (grass > 0.01) { TERR_VARC(grassC, uvG, vdG, 0) }\n"
		"[branch] if (sand > 0.01) { TERR_VARC(sandC, uvS, vdS, 1) }\n"
		"[branch] if (gravel > 0.01) { TERR_VARC(gravelC, uvV, vdV, 2) }\n"
		"[branch] if (rock > 0.01) { TERR_VARC(rockC, rockV, vdR, 3) }\n"
		"#undef TERR_VARC\n"
		"float3 land = grass * grassC + sand * sandC + gravel * gravelC + rock * rockC;\n"
		"[branch] if (closeUp > 0.01)\n"
		"{\n"
		"  const float3 lumaOf = float3(0.2126, 0.7152, 0.0722);\n"
		"  float ratio = 0.0;\n"
		"  #define TERR_CLOSER(weight, tex, uv, d) [branch] if (weight > 0.15) ratio += weight * (dot(TERR_CLOSE(tex, uv, d).rgb, lumaOf) / max(dot(tex.SampleLevel(tex##Sampler, uv, 20.0).rgb, lumaOf), 0.01) - 1.0);\n"
		"  TERR_CLOSER(grass, GrassC, uvG, vdG)\n"
		"  TERR_CLOSER(sand, SandC, uvS, vdS)\n"
		"  TERR_CLOSER(gravel, GravelC, uvV, vdV)\n"
		"  TERR_CLOSER(rock, RockC, rockV, vdR)\n"
		"  #undef TERR_CLOSER\n"
		"  land *= 1.0 + clamp(ratio, -0.6, 0.8) * 0.55 * closeUp * (1.0 - 0.7 * mudMask);\n"
		"}\n"
		// Big soft patches of lighter and darker, so a repeat of the texture does not show.
		"float2 q = P.xy / 1100.0; float2 qi = floor(q); float2 qf = frac(q); qf = qf * qf * (3.0 - 2.0 * qf);\n"
		"float h00 = frac(sin(dot(qi, float2(12.9898, 78.233))) * 43758.5453);\n"
		"float h10 = frac(sin(dot(qi + float2(1, 0), float2(12.9898, 78.233))) * 43758.5453);\n"
		"float h01 = frac(sin(dot(qi + float2(0, 1), float2(12.9898, 78.233))) * 43758.5453);\n"
		"float h11 = frac(sin(dot(qi + float2(1, 1), float2(12.9898, 78.233))) * 43758.5453);\n"
		"float patch = lerp(lerp(h00, h10, qf.x), lerp(h01, h11, qf.x), qf.y);\n"
		"land *= float3(VCR, VCG, VCB) * 2.0 * lerp(0.8, 1.2, patch);\n"
		// Wet ground (U13, from the rain): darker, and shinier than it is dry. Water keeps its own look.
		"float wet = saturate(Wetness) * (1.0 - water);\n"
		"float rough = grass * RoughGrass + sand * RoughSand + gravel * RoughGravel + rock * RoughRock + water * WaterRough;\n"
		// A volcano's own rock (VolcanoRock.ush) over all of it, its edge as broken as the rock is.
		"[branch] if (lavaTake > 0.01)\n"
		"{\n"
		"  VrRock lavaRock = VolcanoRock(LavaScan, Material.Wrap_WorldGroupSettings, P / 100.0, n, lavaX, lavaY, UV3.y, saturate(UV3.x - 1.0));\n"
		"  land = lerp(land, lavaRock.Hue, lavaTake);\n"
		"  rough = lerp(rough, lavaRock.Rough, lavaTake);\n"
		"}\n"
		// Mud: the scanned mud layer where the ground is mud or worn into a track, darker and glossier wet than other soil.
		"[branch] if (mudMask > 0.001)\n"
		"{\n"
		"  float3 mudC = Texture2DSampleGrad(MudC, Material.Wrap_WorldGroupSettings, uvMp, dM.xy, dM.zw).rgb * lerp(0.85, 1.1, patch);\n"
		"  land = lerp(land, mudC, mudMask);\n"
		"  rough = lerp(rough, RoughMud, mudMask);\n"
		"}\n"
		// Damp: the cells around a puddle stay wet a while after the rest has dried; the rim of a puddle is darkest.
		"wet = max(wet, saturate(max(damp, rim * 0.9)) * (1.0 - water));\n"
		"land *= lerp(1.0, lerp(0.55, 0.42, mudMask), wet);\n"
		"rough *= lerp(1.0, lerp(0.3, 0.22, mudMask), wet);\n"
		// Standing water: still, dark, almost mirror smooth; the ray-traced reflections show the sky and the buildings in it.
		"land = lerp(land, land * 0.38 + PuddleTint, puddle);\n"
		"rough = lerp(rough, 0.025, puddle);\n"
		"float3 color = land + water * WaterColor * lerp(1.8, 1.0, smoothstep(0.5, 1.0, water));\n"
		"color = lerp(color, float3(VCR, VCG, VCB), VCA);\n"
		"rough = lerp(rough, 0.9, VCA);\n"
		"return float4(color, rough);\n");

	const TCHAR* const TerrNormalCode = TEXT(
		"float2 nGrass = Texture2DSample(GrassN, GrassNSampler, uvG).xy * 2.0 - 1.0;\n"
		"float2 nSand = Texture2DSample(SandN, SandNSampler, uvS).xy * 2.0 - 1.0;\n"
		"float2 nGravel = Texture2DSample(GravelN, GravelNSampler, uvV).xy * 2.0 - 1.0;\n"
		"float2 nRx = Texture2DSample(RockN, RockNSampler, rockX).xy * 2.0 - 1.0;\n"
		"float2 nRy = Texture2DSample(RockN, RockNSampler, rockY).xy * 2.0 - 1.0;\n"
		"float2 nRz = Texture2DSample(RockN, RockNSampler, rockZ).xy * 2.0 - 1.0;\n"
		// Each texture's bumps are added to the surface's own normal, along the directions its projection runs.
		// Variant patches (see TerrCommon): the same slots as the colour, on the same blend.
		"#define TERR_VARN(base, uv, d, i) \\\n"
		"  [branch] if (vsa[i] > 0.5) base += vwa * ((VarN.SampleGrad(Material.Wrap_WorldGroupSettings, float3(uv, vStart[i] + vsa[i]), d.xy, d.zw).xy * 2.0 - 1.0) - base); \\\n"
		"  [branch] if (vsb[i] > 0.5) base += vwb * ((VarN.SampleGrad(Material.Wrap_WorldGroupSettings, float3(uv, vStart[i] + vsb[i]), d.xy, d.zw).xy * 2.0 - 1.0) - base);\n"
		"[branch] if (grass > 0.01) { TERR_VARN(nGrass, uvG, vdG, 0) }\n"
		"[branch] if (sand > 0.01) { TERR_VARN(nSand, uvS, vdS, 1) }\n"
		"[branch] if (gravel > 0.01) { TERR_VARN(nGravel, uvV, vdV, 2) }\n"
		"[branch] if (rock > 0.01)\n"
		"{\n"
		"  if (tw.x > tw.y && tw.x > tw.z) { TERR_VARN(nRx, rockV, vdR, 3) } else if (tw.y > tw.z) { TERR_VARN(nRy, rockV, vdR, 3) } else { TERR_VARN(nRz, rockV, vdR, 3) }\n"
		"}\n"
		"#undef TERR_VARN\n"
		"float3 bump = float3(grass * nGrass + sand * nSand + gravel * nGravel, 0.0);\n"
		"bump += rock * (tw.x * float3(0.0, nRx.x, nRx.y) + tw.y * float3(nRy.x, 0.0, nRy.y) + tw.z * float3(nRz.x, nRz.y, 0.0));\n"
		"[branch] if (lavaTake > 0.01) { bump = lerp(bump, VolcanoRock(LavaScan, Material.Wrap_WorldGroupSettings, P / 100.0, n, lavaX, lavaY, UV3.y, saturate(UV3.x - 1.0)).Bump, lavaTake); }\n"
		"[branch] if (mudMask > 0.001)\n"
		"{\n"
		"  float2 nMud = Texture2DSampleGrad(MudN, Material.Wrap_WorldGroupSettings, uvMp, dM.xy, dM.zw).xy * 2.0 - 1.0;\n"
		"  bump = lerp(bump, float3(nMud * MudBump, 0.0), mudMask);\n"
		"}\n"
		"[branch] if (closeUp > 0.01)\n"
		"{\n"
		"  float2 fine = 0.0;\n"
		"  #define TERR_CLOSER(weight, tex, uv, d) [branch] if (weight > 0.15) fine += weight * (TERR_CLOSE(tex, uv, d).xy * 2.0 - 1.0);\n"
		"  TERR_CLOSER(grass, GrassN, uvG, vdG)\n"
		"  TERR_CLOSER(sand, SandN, uvS, vdS)\n"
		"  TERR_CLOSER(gravel, GravelN, uvV, vdV)\n"
		"  #undef TERR_CLOSER\n"
		// The bumps lean the way the turned picture lies.
		"  fine = mul(fine, closeTurn) / 5.7;\n"
		"  bump += float3(fine, 0.0) * 0.6 * closeUp * (1.0 - 0.7 * mudMask);\n"
		"  float2 fineR = rock > 0.15 ? mul(TERR_CLOSE(RockN, rockV, vdR).xy * 2.0 - 1.0, closeTurn) / 5.7 * (0.6 * closeUp * rock) : 0.0;\n"
		"  bump += tw.x > tw.y && tw.x > tw.z ? float3(0.0, fineR) : (tw.y > tw.z ? float3(fineR.x, 0.0, fineR.y) : float3(fineR, 0.0));\n"
		"}\n"
		"bump *= (1.0 - water) * (1.0 - VCA) * (1.0 - puddle);\n"
		// Rain rings on the puddles (Puddles High): two grids of rings, each ring starting at a random time and place.
		"[branch] if (GroundPuddles > 1.5 && GroundRain > 0.01 && puddle > 0.01)\n"
		"{\n"
		"  float2 ring = 0.0;\n"
		"  [unroll] for (int g = 0; g < 2; ++g)\n"
		"  {\n"
		"    float2 rp = P.xy / (g == 0 ? 31.0 : 23.0) + (g == 0 ? float2(0.0, 0.0) : float2(0.43, 0.17));\n"
		"    float2 ri = floor(rp); float2 rf = frac(rp) - 0.5;\n"
		"    float rh = frac(sin(dot(ri, float2(12.9898, 78.233)) + g * 3.1) * 43758.5453);\n"
		"    float2 c = (frac(float2(rh * 7.13, rh * 3.71)) - 0.5) * 0.5;\n"
		"    float2 d = rf - c; float dist = length(d);\n"
		"    float ph = frac(T * (0.9 + 0.5 * rh) + rh);\n"
		"    float r = ph * 0.45; float band = saturate(1.0 - abs(dist - r) * 14.0);\n"
		"    ring += d / max(dist, 0.001) * sin((dist - r) * 60.0) * band * (1.0 - ph) * step(rh, saturate(GroundRain * 1.2));\n"
		"  }\n"
		"  bump += float3(ring * 0.5 * puddle, 0.0);\n"
		"}\n"
		"float2 w1 = Texture2DSample(WaterN, Material.Wrap_WorldGroupSettings, P.xy / 260.0 + float2(0.013, 0.007) * T).xy * 2.0 - 1.0;\n"
		"float2 w2 = Texture2DSample(WaterN, Material.Wrap_WorldGroupSettings, P.yx / 410.0 - float2(0.009, 0.011) * T).xy * 2.0 - 1.0;\n"
		"bump += water * (1.0 - VCA) * float3((w1 + w2) * WaterRipple, 0.0);\n"
		"return normalize(n + bump);\n");

	bool TerrSave(UObject* Object)
	{
		UPackage* Package = Object->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Object, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	/** Imports <layer>_<kind>.jpg or .png from the downloaded textures and sets it up as a colour or a normal map. */
	UTexture2D* TerrImportTexture(const FString& Layer, const TCHAR* Kind, bool bNormal, bool bHeight = false)
	{
		FString File;
		for (const TCHAR* Extension : {TEXT("png"), TEXT("jpg")})
		{
			const FString Candidate = FPaths::Combine(FPaths::ProjectContentDir(), TEXT("ThirdParty/TerrainTextures"), FString::Printf(TEXT("%s_%s.%s"), *Layer, Kind, Extension));
			if (FPaths::FileExists(Candidate))
			{
				File = Candidate;
				break;
			}
		}
		if (File.IsEmpty())
		{
			UE_LOG(LogTerrainMaterials, Error, TEXT("No %s_%s.jpg or .png in game/Content/ThirdParty/TerrainTextures: run python tools/terrain_textures.py"), *Layer, Kind);
			return nullptr;
		}
		if (bHeight)
		{
			UE_LOG(LogTerrainMaterials, Display, TEXT("Height map %s"), *File);
		}
		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = File;
		Task->DestinationPath = FString(TerrFolder) / TEXT("Textures");
		Task->DestinationName = FString::Printf(TEXT("T_%s_%s"), *Layer, Kind);
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bSave = false;
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		Tools.ImportAssetTasks({Task});
		for (UObject* Object : Task->GetObjects())
		{
			if (UTexture2D* Texture = Cast<UTexture2D>(Object))
			{
				Texture->LODGroup = bNormal ? TEXTUREGROUP_WorldNormalMap : TEXTUREGROUP_World;
				Texture->CompressionSettings = bNormal ? TC_Normalmap : (bHeight ? TC_Grayscale : TC_Default);
				Texture->SRGB = !bNormal && !bHeight;
				Texture->AddressX = TA_Wrap;
				Texture->AddressY = TA_Wrap;
				Texture->PostEditChange();
				TerrSave(Texture);
				return Texture;
			}
		}
		UE_LOG(LogTerrainMaterials, Error, TEXT("Importing %s made no texture"), *File);
		return nullptr;
	}

	/**
	 * A copy of a texture already in the project (a Megascans surface) as an ordinary streamed texture. The Megascans
	 * ones are virtual textures, which the terrain's custom node cannot read (Rim3D has virtual texturing off), so the
	 * copy turns that off and sets it up like a downloaded layer.
	 */
	UTexture2D* TerrCopyTexture(const FString& Path, const FString& Name, bool bNormal)
	{
		UTexture2D* Source = LoadObject<UTexture2D>(nullptr, *Path);
		if (!Source)
		{
			UE_LOG(LogTerrainMaterials, Error, TEXT("Texture %s not found (run tools/electric_dreams.ps1?)"), *Path);
			return nullptr;
		}
		UPackage* Package = CreatePackage(*(FString(TerrFolder) / TEXT("Textures") / Name));
		UTexture2D* Copy = DuplicateObject<UTexture2D>(Source, Package, *Name);
		Copy->SetFlags(RF_Public | RF_Standalone);
		// The duplicate carries the source's built virtual-texture data; finish any build still running on it first, and
		// let PostEditChange rebuild it as a streamed texture, then wait for that build before saving, or the save trips
		// over virtual-texture data on a texture that is no longer virtual (2026-12-09 crash in this function).
		FTextureCompilingManager::Get().FinishCompilation({Copy});
		Copy->PreEditChange(nullptr);
		Copy->VirtualTextureStreaming = false;
		Copy->LODGroup = bNormal ? TEXTUREGROUP_WorldNormalMap : TEXTUREGROUP_World;
		Copy->CompressionSettings = bNormal ? TC_Normalmap : TC_Default;
		Copy->SRGB = !bNormal;
		Copy->AddressX = TA_Wrap;
		Copy->AddressY = TA_Wrap;
		Copy->PostEditChange();
		Copy->UpdateResource();
		FTextureCompilingManager::Get().FinishCompilation({Copy});
		TerrSave(Copy);
		return Copy;
	}

	UMaterialExpression* TerrNode(UMaterial* Material, UClass* Class, int32 X, int32 Y)
	{
		return UMaterialEditingLibrary::CreateMaterialExpression(Material, Class, X, Y);
	}

	UMaterialExpressionScalarParameter* TerrScalar(UMaterial* Material, const FString& Name, double Value, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionScalarParameter>(TerrNode(Material, UMaterialExpressionScalarParameter::StaticClass(), -1400, Y));
		Node->ParameterName = *Name;
		Node->DefaultValue = static_cast<float>(Value);
		return Node;
	}

	UMaterialExpressionTextureObjectParameter* TerrTexture(UMaterial* Material, const FString& Name, bool bNormal, int32 Y)
	{
		auto* Node = Cast<UMaterialExpressionTextureObjectParameter>(TerrNode(Material, UMaterialExpressionTextureObjectParameter::StaticClass(), -1100, Y));
		Node->ParameterName = *Name;
		Node->Texture = LoadObject<UTexture>(nullptr, bNormal ? TEXT("/Engine/EngineMaterials/DefaultNormal.DefaultNormal") : TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
		Node->SamplerType = bNormal ? SAMPLERTYPE_Normal : SAMPLERTYPE_Color;
		return Node;
	}

	/** One named input of a custom node, wired from an expression's output. */
	void TerrInput(UMaterialExpressionCustom* Custom, const FString& Name, UMaterialExpression* From, int32 OutputIndex = 0)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = *Name;
		Input.Input.Connect(OutputIndex, From);
	}

	/** A small flat texture made here: linear BGRA8 (the ground state's "nothing") or linear greyscale (a flat height). */
	UTexture2D* TerrMakeFlat(const FString& Name, uint8 Value, bool bGrey)
	{
		UPackage* Package = CreatePackage(*(FString(TerrFolder) / TEXT("Textures") / Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, *Name, RF_Public | RF_Standalone);
		constexpr int32 Side = 4;
		TArray<uint8> Pixels;
		Pixels.Init(Value, Side * Side * (bGrey ? 1 : 4));
		Texture->Source.Init(Side, Side, 1, 1, bGrey ? TSF_G8 : TSF_BGRA8, Pixels.GetData());
		Texture->SRGB = false;
		Texture->CompressionSettings = bGrey ? TC_Grayscale : TC_VectorDisplacementmap;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->Filter = TF_Bilinear;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		Texture->PostEditChange();
		Texture->UpdateResource();
		FTextureCompilingManager::Get().FinishCompilation({Texture});
		TerrSave(Texture);
		return Texture;
	}

	/** The texture variants (assets/terrain_textures.json "variantPools"): one colour and one normal array, a range per layer. */
	struct FTerrVariantPools
	{
		float Start[4] = {0.0f, 0.0f, 0.0f, 0.0f};  // first slice of each layer's pool
		float Count[4] = {0.0f, 0.0f, 0.0f, 0.0f};
		float PatchMetres = 18.0f;
		UTexture2DArray* Color = nullptr;
		UTexture2DArray* Normal = nullptr;
	};

	UTexture2DArray* TerrMakeArray(const FString& Name, const TArray<UTexture2D*>& Slices, bool bNormal)
	{
		UPackage* Package = CreatePackage(*(FString(TerrFolder) / TEXT("Textures") / Name));
		UTexture2DArray* Array = NewObject<UTexture2DArray>(Package, *Name, RF_Public | RF_Standalone);
		for (UTexture2D* Slice : Slices)
		{
			Array->SourceTextures.Add(Slice);
		}
		Array->LODGroup = bNormal ? TEXTUREGROUP_WorldNormalMap : TEXTUREGROUP_World;
		Array->CompressionSettings = bNormal ? TC_Normalmap : TC_Default;
		Array->SRGB = !bNormal;
		Array->AddressX = TA_Wrap;
		Array->AddressY = TA_Wrap;
		if (!Array->CheckArrayTexturesCompatibility())
		{
			UE_LOG(LogTerrainMaterials, Error, TEXT("%s: the variant textures differ in size or format"), *Name);
			return nullptr;
		}
		Array->UpdateSourceFromSourceTextures(true);
		Array->PostEditChange();
		FTextureCompilingManager::Get().FinishCompilation({Array});
		return TerrSave(Array) ? Array : nullptr;
	}

	/**
	 * Imports every downloaded set of the pools' variant groups (1024 x 1024 only, so they fit one array; the layer's
	 * own texture is slot 0 and not in the array) and makes the two arrays. With none, one stand-in slice keeps the
	 * material valid and the pools stay empty.
	 */
	FTerrVariantPools TerrMakeVariantPools(const TSharedPtr<FJsonObject>& Root, const TMap<FString, UTexture2D*>& BaseTextures)
	{
		FTerrVariantPools Pools;
		TArray<UTexture2D*> Colors;
		TArray<UTexture2D*> Normals;
		const TSharedPtr<FJsonObject>* PoolJson = nullptr;
		const TSharedPtr<FJsonObject>* GroupJson = nullptr;
		const TSharedPtr<FJsonObject> Layers = Root->GetObjectField(TEXT("layers"));
		if (Root->TryGetObjectField(TEXT("variantPools"), PoolJson) && Root->TryGetObjectField(TEXT("variantGroups"), GroupJson))
		{
			double Patch = Pools.PatchMetres;
			(*PoolJson)->TryGetNumberField(TEXT("patchMetres"), Patch);
			Pools.PatchMetres = static_cast<float>(Patch);
			TSet<FString> Used;
			for (int32 I = 0; I < 4; ++I)
			{
				Pools.Start[I] = static_cast<float>(Colors.Num());
				const TArray<TSharedPtr<FJsonValue>>* Groups = nullptr;
				if (!(*PoolJson)->TryGetArrayField(TerrLayers[I], Groups))
				{
					continue;
				}
				for (const TSharedPtr<FJsonValue>& Group : *Groups)
				{
					const TSharedPtr<FJsonObject>* GroupObject = nullptr;
					const TArray<TSharedPtr<FJsonValue>>* Members = nullptr;
					if (!(*GroupJson)->TryGetObjectField(Group->AsString(), GroupObject) || !(*GroupObject)->TryGetArrayField(TEXT("layers"), Members))
					{
						UE_LOG(LogTerrainMaterials, Warning, TEXT("variantPools: no group %s"), *Group->AsString());
						continue;
					}
					for (const TSharedPtr<FJsonValue>& Member : *Members)
					{
						const FString Layer = Member->AsString();
						const TSharedPtr<FJsonObject>* LayerJson = nullptr;
						if (Used.Contains(Layer) || BaseTextures.Contains(Layer + TEXT("_color")) || !Layers->TryGetObjectField(Layer, LayerJson)
							|| (*LayerJson)->GetStringField(TEXT("source")) == TEXT("asset"))
						{
							continue;
						}
						Used.Add(Layer);
						UTexture2D* Color = TerrImportTexture(Layer, TEXT("color"), false);
						UTexture2D* Normal = TerrImportTexture(Layer, TEXT("normal"), true);
						if (!Color || !Normal || Color->Source.GetSizeX() != 1024 || Color->Source.GetSizeY() != 1024
							|| Normal->Source.GetSizeX() != 1024 || Normal->Source.GetSizeY() != 1024)
						{
							UE_LOG(LogTerrainMaterials, Warning, TEXT("Variant %s left out (missing, or not 1024 x 1024)"), *Layer);
							continue;
						}
						Colors.Add(Color);
						Normals.Add(Normal);
					}
				}
				Pools.Count[I] = static_cast<float>(Colors.Num()) - Pools.Start[I];
			}
		}
		if (Colors.IsEmpty())
		{
			for (float& Count : Pools.Count)
			{
				Count = 0.0f;
			}
			Colors.Add(BaseTextures.FindRef(TEXT("sand_color")));
			Normals.Add(BaseTextures.FindRef(TEXT("sand_normal")));
		}
		Pools.Color = TerrMakeArray(TEXT("T_TerrainVariants_C"), Colors, false);
		Pools.Normal = TerrMakeArray(TEXT("T_TerrainVariants_N"), Normals, true);
		UE_LOG(LogTerrainMaterials, Display, TEXT("Terrain variants: grass %d, sand %d, gravel %d, rock %d"),
			static_cast<int32>(Pools.Count[0]), static_cast<int32>(Pools.Count[1]), static_cast<int32>(Pools.Count[2]), static_cast<int32>(Pools.Count[3]));
		return Pools;
	}

	/** The three scans of a volcano's rock (assets/textures/volcano_rock_<n>.png, in Git) as one array: M_VolcanoRock reads it as well. */
	UTexture2DArray* TerrMakeVolcanoRock()
	{
		UPackage* Package = CreatePackage(LavaFxData::RockScan);
		const FString Name = FPackageName::GetShortName(Package);
		UTexture2DArray* Array = NewObject<UTexture2DArray>(Package, *Name, RF_Public | RF_Standalone);
		for (int32 I = 0; I < 3; ++I)
		{
			const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / FString::Printf(TEXT("../assets/textures/volcano_rock_%d.png"), I));
			TArray64<uint8> Bytes;
			FImage Image;
			if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
			{
				UE_LOG(LogTerrainMaterials, Error, TEXT("Could not read %s"), *File);
				return nullptr;
			}
			Image.GammaSpace = EGammaSpace::Linear;
			UPackage* SlicePackage = CreatePackage(*FString::Printf(TEXT("%s_%d"), LavaFxData::RockScan, I));
			UTexture2D* Slice = NewObject<UTexture2D>(SlicePackage, *FString::Printf(TEXT("%s_%d"), *Name, I), RF_Public | RF_Standalone);
			Slice->PreEditChange(nullptr);
			Slice->Source.Init(Image);
			Slice->SRGB = false;
			Slice->CompressionSettings = TC_BC7;
			Slice->LODGroup = TEXTUREGROUP_World;
			Slice->PostEditChange();
			TerrSave(Slice);
			Array->SourceTextures.Add(Slice);
		}
		Array->LODGroup = TEXTUREGROUP_World;
		Array->CompressionSettings = TC_BC7;
		Array->SRGB = false;
		Array->AddressX = TA_Wrap;
		Array->AddressY = TA_Wrap;
		if (!Array->CheckArrayTexturesCompatibility())
		{
			UE_LOG(LogTerrainMaterials, Error, TEXT("The volcano's rock scans differ in size or format"));
			return nullptr;
		}
		Array->UpdateSourceFromSourceTextures(true);
		Array->PostEditChange();
		FTextureCompilingManager::Get().FinishCompilation({Array});
		return TerrSave(Array) ? Array : nullptr;
	}

	UMaterial* TerrMakeMaster(const TSharedPtr<FJsonObject>& Root, const TMap<FString, UTexture2D*>& Textures, const FTerrVariantPools& Pools, UTexture2DArray* VolcanoRock)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_Terrain"), TerrFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return nullptr;
		}
		// The ground and the rock blocks are seen from both sides (a tunnel's roof from below), and the normal
		// is made in world space from the surface's own and the textures' bumps.
		Material->TwoSided = true;
		Material->bTangentSpaceNormal = false;

		auto* Position = TerrNode(Material, UMaterialExpressionWorldPosition::StaticClass(), -1400, 0);
		auto* Normal = TerrNode(Material, UMaterialExpressionVertexNormalWS::StaticClass(), -1400, 100);
		auto* Weights1 = Cast<UMaterialExpressionTextureCoordinate>(TerrNode(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 200));
		Weights1->CoordinateIndex = 1;
		auto* Weights2 = Cast<UMaterialExpressionTextureCoordinate>(TerrNode(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 300));
		Weights2->CoordinateIndex = 2;
		auto* Weights3 = Cast<UMaterialExpressionTextureCoordinate>(TerrNode(Material, UMaterialExpressionTextureCoordinate::StaticClass(), -1400, 350));
		Weights3->CoordinateIndex = 3;
		auto* VertexColor = TerrNode(Material, UMaterialExpressionVertexColor::StaticClass(), -1400, 400);
		auto* CameraVector = TerrNode(Material, UMaterialExpressionCameraVectorWS::StaticClass(), -1400, 2300);
		auto* PixelDepth = TerrNode(Material, UMaterialExpressionPixelDepth::StaticClass(), -1400, 2360);
		// The per-cell state starts black (no puddles, tracks or mud) until the game hands its own texture over.
		// The defaults are this run's own textures, so each parameter's sampler type matches what the game and the instance
		// put in it (linear BGRA8 for the state, linear greyscale for the height).
		auto* GroundState = TerrTexture(Material, TEXT("GroundState"), false, 2420);
		GroundState->Texture = Textures.FindRef(TEXT("ground_state_none"));
		GroundState->SamplerType = SAMPLERTYPE_LinearColor;
		auto* MudHeight = TerrTexture(Material, TEXT("MudHeight"), false, 2500);
		MudHeight->Texture = Textures.FindRef(TEXT("mud_height"));
		MudHeight->SamplerType = SAMPLERTYPE_LinearGrayscale;
		const TSharedPtr<FJsonObject> Ground = Root->HasField(TEXT("ground")) ? Root->GetObjectField(TEXT("ground")) : MakeShared<FJsonObject>();
		const TSharedPtr<FJsonObject> MudLayer = Root->GetObjectField(TEXT("layers"))->HasField(TEXT("mud")) ? Root->GetObjectField(TEXT("layers"))->GetObjectField(TEXT("mud")) : MakeShared<FJsonObject>();
		const auto GroundNumber = [](const TSharedPtr<FJsonObject>& Object, const TCHAR* Name, double Fallback)
		{
			double Value = Fallback;
			Object->TryGetNumberField(Name, Value);
			return Value;
		};

		const TSharedPtr<FJsonObject> Slope = Root->GetObjectField(TEXT("slope"));
		const TSharedPtr<FJsonObject> Water = Root->GetObjectField(TEXT("water"));
		const TArray<TSharedPtr<FJsonValue>>& WaterColor = Water->GetArrayField(TEXT("color"));
		const TSharedPtr<FJsonObject> Layers = Root->GetObjectField(TEXT("layers"));

		// Both custom nodes read the same weights, position, slope numbers and tile sizes.
		const auto MakeCustom = [&](const TCHAR* Description, ECustomMaterialOutputType Output, const TCHAR* Body, int32 X, int32 AtY)
		{
			auto* Custom = Cast<UMaterialExpressionCustom>(TerrNode(Material, UMaterialExpressionCustom::StaticClass(), X, AtY));
			Custom->Description = Description;
			Custom->OutputType = Output;
			Custom->Code = FString(TerrCommon) + TerrGroundCode + TerrCloseCode + Body;
			Custom->IncludeFilePaths.Add(TEXT("/Plugin/LiveGas/Private/VolcanoRock.ush"));
			Custom->Inputs.Reset();
			TerrInput(Custom, TEXT("P"), Position);
			TerrInput(Custom, TEXT("N"), Normal);
			TerrInput(Custom, TEXT("UV1"), Weights1);
			TerrInput(Custom, TEXT("UV2"), Weights2);
			TerrInput(Custom, TEXT("UV3"), Weights3);
			TerrInput(Custom, TEXT("VCA"), VertexColor, 4);
			TerrInput(Custom, TEXT("CamV"), CameraVector);
			TerrInput(Custom, TEXT("D"), PixelDepth);
			TerrInput(Custom, TEXT("GroundState"), GroundState);
			TerrInput(Custom, TEXT("MudH"), MudHeight);
			return Custom;
		};
		auto* ColorNode = MakeCustom(TEXT("TerrainColor"), CMOT_Float4, TerrColorCode, -300, 0);
		auto* NormalNode = MakeCustom(TEXT("TerrainNormal"), CMOT_Float3, TerrNormalCode, -300, 600);

		const auto BothGet = [&](const FString& Name, double Value, int32 Y)
		{
			UMaterialExpressionScalarParameter* Node = TerrScalar(Material, Name, Value, Y);
			TerrInput(ColorNode, Name, Node);
			TerrInput(NormalNode, Name, Node);
		};
		TerrInput(NormalNode, TEXT("T"), TerrNode(Material, UMaterialExpressionTime::StaticClass(), -1400, 2100));
		TerrInput(NormalNode, TEXT("WaterN"), TerrTexture(Material, TEXT("WaterNormal"), true, 2000));
		double Ripple = 0.35;
		Water->TryGetNumberField(TEXT("ripple"), Ripple);
		TerrInput(NormalNode, TEXT("WaterRipple"), TerrScalar(Material, TEXT("WaterRipple"), Ripple, 2200));
		double RockMoss = 0.0;
		Slope->TryGetNumberField(TEXT("rockMoss"), RockMoss);
		BothGet(TEXT("RockMoss"), RockMoss, 440);
		BothGet(TEXT("SlopeFrom"), Slope->GetNumberField(TEXT("rockFrom")), 500);
		BothGet(TEXT("SlopeFull"), Slope->GetNumberField(TEXT("rockFull")), 560);
		int32 Y = 620;
		for (int32 I = 0; I < 4; ++I, Y += 60)
		{
			BothGet(FString::Printf(TEXT("Tile%s"), TerrLayerNames[I]), Layers->GetObjectField(TerrLayers[I])->GetNumberField(TEXT("tileMetres")), Y);
		}
		// The wet muddy ground: levels and the state texture's place are set by the game (UTerrainSubsystem::ApplyGroundSurface).
		BothGet(TEXT("TileMud"), GroundNumber(MudLayer, TEXT("tileMetres"), 2.5), 2600);
		BothGet(TEXT("GroundDetail"), 0.0, 2660);
		BothGet(TEXT("GroundPuddles"), 0.0, 2720);
		BothGet(TEXT("GroundTracks"), 0.0, 2780);
		BothGet(TEXT("GroundMapX"), 0.0, 2840);
		BothGet(TEXT("GroundMapY"), 0.0, 2900);
		BothGet(TEXT("GroundInvW"), 0.0, 2960);
		BothGet(TEXT("GroundInvH"), 0.0, 3020);
		BothGet(TEXT("PomDepth"), GroundNumber(Ground, TEXT("parallaxDepthCm"), 4.0), 3080);
		BothGet(TEXT("PomDistance"), GroundNumber(Ground, TEXT("parallaxDistanceM"), 25.0), 3140);
		TerrInput(NormalNode, TEXT("GroundRain"), TerrScalar(Material, TEXT("GroundRain"), 0.0, 3200));
		TerrInput(NormalNode, TEXT("MudBump"), TerrScalar(Material, TEXT("MudBump"), GroundNumber(Ground, TEXT("mudBump"), 1.3), 3260));
		TerrInput(ColorNode, TEXT("RoughMud"), TerrScalar(Material, TEXT("RoughMud"), GroundNumber(MudLayer, TEXT("roughness"), 0.7), 3320));
		{
			FLinearColor Tint(0.02f, 0.024f, 0.022f);
			const TArray<TSharedPtr<FJsonValue>>* TintJson = nullptr;
			if (Ground->TryGetArrayField(TEXT("puddleTint"), TintJson) && TintJson->Num() >= 3)
			{
				Tint = FLinearColor(static_cast<float>((*TintJson)[0]->AsNumber()), static_cast<float>((*TintJson)[1]->AsNumber()), static_cast<float>((*TintJson)[2]->AsNumber()));
			}
			auto* TintNode = Cast<UMaterialExpressionVectorParameter>(TerrNode(Material, UMaterialExpressionVectorParameter::StaticClass(), -1400, 3380));
			TintNode->ParameterName = TEXT("PuddleTint");
			TintNode->DefaultValue = Tint;
			TerrInput(ColorNode, TEXT("PuddleTint"), TintNode, 0);
		}
		TerrInput(ColorNode, TEXT("MudC"), TerrTexture(Material, TEXT("MudColor"), false, 3460));
		TerrInput(NormalNode, TEXT("MudN"), TerrTexture(Material, TEXT("MudNormal"), true, 3540));
		// The texture variants: on/off, patch size, and each layer's range in the arrays.
		BothGet(TEXT("VarOn"), 1.0, 2300);
		BothGet(TEXT("VarPatch"), Pools.PatchMetres, 2360);
		for (int32 I = 0; I < 4; ++I)
		{
			BothGet(FString::Printf(TEXT("Pool%s"), TerrLayerNames[I]), Pools.Start[I], 2420 + I * 120);
			BothGet(FString::Printf(TEXT("Pool%sN"), TerrLayerNames[I]), Pools.Count[I], 2480 + I * 120);
		}
		// Plain texture objects (not parameters): the arrays are the material's own, made fresh by every run.
		const auto ArrayNode = [&](const TCHAR* Name, UTexture2DArray* Array, bool bNormal, int32 AtY)
		{
			auto* Node = Cast<UMaterialExpressionTextureObject>(TerrNode(Material, UMaterialExpressionTextureObject::StaticClass(), -1100, AtY));
			Node->Desc = Name;
			Node->Texture = Array;
			Node->SamplerType = bNormal ? SAMPLERTYPE_Normal : SAMPLERTYPE_Color;
			return Node;
		};
		TerrInput(ColorNode, TEXT("VarC"), ArrayNode(TEXT("VariantColor"), Pools.Color, false, 2900));
		TerrInput(NormalNode, TEXT("VarN"), ArrayNode(TEXT("VariantNormal"), Pools.Normal, true, 3000));
		auto* LavaNode = ArrayNode(TEXT("VolcanoRock"), VolcanoRock, false, 3100);
		LavaNode->SamplerType = SAMPLERTYPE_LinearColor;  // bumps, height and light, not a colour
		TerrInput(ColorNode, TEXT("LavaScan"), LavaNode);
		TerrInput(NormalNode, TEXT("LavaScan"), LavaNode);

		// Colour and roughness only: the tint, the roughness numbers and water.
		TerrInput(ColorNode, TEXT("VCR"), VertexColor, 1);
		TerrInput(ColorNode, TEXT("VCG"), VertexColor, 2);
		TerrInput(ColorNode, TEXT("VCB"), VertexColor, 3);
		auto* WaterColorNode = Cast<UMaterialExpressionVectorParameter>(TerrNode(Material, UMaterialExpressionVectorParameter::StaticClass(), -1400, 900));
		WaterColorNode->ParameterName = TEXT("WaterColor");
		WaterColorNode->DefaultValue = FLinearColor(static_cast<float>(WaterColor[0]->AsNumber()), static_cast<float>(WaterColor[1]->AsNumber()), static_cast<float>(WaterColor[2]->AsNumber()), 1.0f);
		TerrInput(ColorNode, TEXT("WaterColor"), WaterColorNode, 0);
		TerrInput(ColorNode, TEXT("WaterRough"), TerrScalar(Material, TEXT("WaterRough"), Water->GetNumberField(TEXT("roughness")), 960));
		TerrInput(ColorNode, TEXT("Wetness"), TerrScalar(Material, TEXT("Wetness"), 0.0, 990));
		Y = 1020;
		for (int32 I = 0; I < 4; ++I, Y += 60)
		{
			const FString Name = FString::Printf(TEXT("Rough%s"), TerrLayerNames[I]);
			TerrInput(ColorNode, Name, TerrScalar(Material, Name, Layers->GetObjectField(TerrLayers[I])->GetNumberField(TEXT("roughness")), Y));
		}
		Y = 1300;
		for (int32 I = 0; I < 4; ++I, Y += 160)
		{
			TerrInput(ColorNode, FString::Printf(TEXT("%sC"), TerrLayerNames[I]), TerrTexture(Material, FString::Printf(TEXT("%sColor"), TerrLayerNames[I]), false, Y));
			TerrInput(NormalNode, FString::Printf(TEXT("%sN"), TerrLayerNames[I]), TerrTexture(Material, FString::Printf(TEXT("%sNormal"), TerrLayerNames[I]), true, Y + 80));
		}

		auto* Rgb = Cast<UMaterialExpressionComponentMask>(TerrNode(Material, UMaterialExpressionComponentMask::StaticClass(), 100, 0));
		Rgb->R = Rgb->G = Rgb->B = 1;
		Rgb->A = 0;
		Rgb->Input.Connect(0, ColorNode);
		auto* Alpha = Cast<UMaterialExpressionComponentMask>(TerrNode(Material, UMaterialExpressionComponentMask::StaticClass(), 100, 200));
		Alpha->R = Alpha->G = Alpha->B = 0;
		Alpha->A = 1;
		Alpha->Input.Connect(0, ColorNode);
		UMaterialEditingLibrary::ConnectMaterialProperty(Rgb, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Alpha, TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(NormalNode, TEXT(""), MP_Normal);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		return Material;
	}

	UMaterialInstanceConstant* TerrMakeInstance(UMaterial* Master, const TSharedPtr<FJsonObject>& Root, const TMap<FString, UTexture2D*>& Textures)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterialInstanceConstantFactoryNew* Factory = NewObject<UMaterialInstanceConstantFactoryNew>();
		Factory->InitialParent = Master;
		UMaterialInstanceConstant* Instance = Cast<UMaterialInstanceConstant>(Tools.CreateAsset(TEXT("MI_Terrain"), TerrFolder, UMaterialInstanceConstant::StaticClass(), Factory));
		if (!Instance)
		{
			return nullptr;
		}
		const TSharedPtr<FJsonObject> Layers = Root->GetObjectField(TEXT("layers"));
		for (int32 I = 0; I < 4; ++I)
		{
			const TSharedPtr<FJsonObject> Layer = Layers->GetObjectField(TerrLayers[I]);
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, *FString::Printf(TEXT("%sColor"), TerrLayerNames[I]), Textures.FindRef(FString::Printf(TEXT("%s_color"), TerrLayers[I])));
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, *FString::Printf(TEXT("%sNormal"), TerrLayerNames[I]), Textures.FindRef(FString::Printf(TEXT("%s_normal"), TerrLayers[I])));
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, *FString::Printf(TEXT("Tile%s"), TerrLayerNames[I]), static_cast<float>(Layer->GetNumberField(TEXT("tileMetres"))));
			UMaterialEditingLibrary::SetMaterialInstanceScalarParameterValue(Instance, *FString::Printf(TEXT("Rough%s"), TerrLayerNames[I]), static_cast<float>(Layer->GetNumberField(TEXT("roughness"))));
		}
		for (const TCHAR* Kind : {TEXT("color"), TEXT("normal"), TEXT("height")})
		{
			if (UTexture2D* Mud = Textures.FindRef(FString::Printf(TEXT("mud_%s"), Kind)))
			{
				const FString Param = FString::Printf(TEXT("Mud%s"), FCString::Strcmp(Kind, TEXT("color")) == 0 ? TEXT("Color") : (FCString::Strcmp(Kind, TEXT("normal")) == 0 ? TEXT("Normal") : TEXT("Height")));
				UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, *Param, Mud);
			}
		}
		if (UTexture2D* WaterNormal = Textures.FindRef(TEXT("water_normal")))
		{
			UMaterialEditingLibrary::SetMaterialInstanceTextureParameterValue(Instance, TEXT("WaterNormal"), WaterNormal);
		}
		UMaterialEditingLibrary::UpdateMaterialInstance(Instance);
		return Instance;
	}
}

UTerrainMaterialsCommandlet::UTerrainMaterialsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UTerrainMaterialsCommandlet::Main(const FString& Params)
{
	FString Text;
	const FString ListFile = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectDir(), TEXT("../assets/terrain_textures.json")));
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Text, *ListFile) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
	{
		UE_LOG(LogTerrainMaterials, Error, TEXT("Cannot read %s"), *ListFile);
		return 1;
	}
	// Start clean: saving over the last run's files fails while they exist.
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(TerrFolder), false, true);

	TMap<FString, UTexture2D*> Textures;
	const TSharedPtr<FJsonObject> LayerList = Root->GetObjectField(TEXT("layers"));
	for (const TCHAR* Layer : TerrLayers)
	{
		const TSharedPtr<FJsonObject> LayerJson = LayerList->GetObjectField(Layer);
		const bool bAsset = LayerJson->GetStringField(TEXT("source")) == TEXT("asset");
		for (const bool bNormal : {false, true})
		{
			const TCHAR* Kind = bNormal ? TEXT("normal") : TEXT("color");
			UTexture2D* Texture = nullptr;
			if (bAsset)
			{
				const FString Path = LayerJson->GetStringField(Kind);
				Texture = TerrCopyTexture(Path, FString::Printf(TEXT("T_%s_%s"), Layer, Kind), bNormal);
			}
			else
			{
				Texture = TerrImportTexture(Layer, Kind, bNormal);
			}
			if (!Texture)
			{
				return 1;
			}
			Textures.Add(FString::Printf(TEXT("%s_%s"), Layer, Kind), Texture);
		}
	}
	// The mud layer (wet muddy ground, docs/design/ground-surface.md): colour, normal and a height map. Without it the
	// mud borrows the gravel layer's textures and a flat height, so an old download still builds.
	if (LayerList->HasField(TEXT("mud")))
	{
		for (const TCHAR* Kind : {TEXT("color"), TEXT("normal"), TEXT("height")})
		{
			const bool bNormal = FCString::Strcmp(Kind, TEXT("normal")) == 0;
			const bool bHeight = FCString::Strcmp(Kind, TEXT("height")) == 0;
			if (UTexture2D* Texture = TerrImportTexture(TEXT("mud"), Kind, bNormal, bHeight))
			{
				Textures.Add(FString::Printf(TEXT("mud_%s"), Kind), Texture);
			}
		}
	}
	if (!Textures.Contains(TEXT("mud_height")))
	{
		Textures.Add(TEXT("mud_height"), TerrMakeFlat(TEXT("T_mud_height_flat"), 128, true));
	}
	Textures.Add(TEXT("ground_state_none"), TerrMakeFlat(TEXT("T_GroundStateNone"), 0, false));
	if (!Textures.Contains(TEXT("mud_color")) || !Textures.Contains(TEXT("mud_normal")))
	{
		UE_LOG(LogTerrainMaterials, Warning, TEXT("No mud textures (run python tools/terrain_textures.py): mud uses the gravel layer"));
		Textures.Add(TEXT("mud_color"), Textures.FindRef(TEXT("gravel_color")));
		Textures.Add(TEXT("mud_normal"), Textures.FindRef(TEXT("gravel_normal")));
	}
	FString WaterNormalPath;
	if (Root->GetObjectField(TEXT("water"))->TryGetStringField(TEXT("normal"), WaterNormalPath))
	{
		if (UTexture2D* WaterNormal = TerrCopyTexture(WaterNormalPath, TEXT("T_water_normal"), true))
		{
			Textures.Add(TEXT("water_normal"), WaterNormal);
		}
		else
		{
			UE_LOG(LogTerrainMaterials, Warning, TEXT("Water normal %s not found; the water stays flat"), *WaterNormalPath);
		}
	}
	const FTerrVariantPools Pools = TerrMakeVariantPools(Root, Textures);
	if (!Pools.Color || !Pools.Normal)
	{
		UE_LOG(LogTerrainMaterials, Error, TEXT("Could not make the terrain variant arrays"));
		return 1;
	}
	UTexture2DArray* const VolcanoRock = TerrMakeVolcanoRock();
	if (!VolcanoRock)
	{
		return 1;
	}
	UMaterial* Master = TerrMakeMaster(Root, Textures, Pools, VolcanoRock);
	UMaterialInstanceConstant* Instance = Master ? TerrMakeInstance(Master, Root, Textures) : nullptr;
	if (!Instance)
	{
		UE_LOG(LogTerrainMaterials, Error, TEXT("Could not make the terrain material"));
		return 1;
	}
	// Compile the shaders now, so mistakes in the material show here and not on the first frame in the game.
	if (GShaderCompilingManager)
	{
		GShaderCompilingManager->FinishAllCompilation();
	}
	bool bErrors = false;
	if (const FMaterialResource* Resource = Master->GetMaterialResource(GMaxRHIShaderPlatform))
	{
		for (const FString& Error : Resource->GetCompileErrors())
		{
			UE_LOG(LogTerrainMaterials, Error, TEXT("Material: %s"), *Error);
			bErrors = true;
		}
	}
	const bool bSaved = TerrSave(Master) && TerrSave(Instance);
	UE_LOG(LogTerrainMaterials, Display, TEXT("%s %s/MI_Terrain%s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), TerrFolder, bErrors ? TEXT(" (with errors)") : TEXT(""));
	return bSaved && !bErrors ? 0 : 1;
}
