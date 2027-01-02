#include "SpellArtCommandlet.h"

#include "AssetToolsModule.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/Texture2DArray.h"
#include "Engine/VolumeTexture.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/FileManager.h"
#include "IAssetTools.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraPositionWS.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionConstant.h"
#include "Materials/MaterialExpressionConstant3Vector.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionEyeAdaptationInverse.h"
#include "Materials/MaterialExpressionFresnel.h"
#include "Materials/MaterialExpressionPerInstanceCustomData.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionSceneColor.h"
#include "Materials/MaterialExpressionSceneDepth.h"
#include "Materials/MaterialExpressionSceneTexture.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureObjectParameter.h"
#include "Materials/MaterialExpressionSingleLayerWaterMaterialOutput.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTransformPosition.h"
#include "Materials/MaterialExpressionTwoSidedSign.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "MeshDescription.h"
#include "Misc/Compression.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "StaticMeshAttributes.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

#include "CycloneNoise.h"
#include "LavaFxData.h"
#include "SpellFxData.h"
#include "SpellFxShader.h"
#include "SpellGas.h"
#include "SpellGasShape.h"

#include "ColonySim/VolcanoShards.h"

DEFINE_LOG_CATEGORY_STATIC(LogSpellArt, Log, All);

namespace
{
	// On the near side of the sphere, in the fire's own radii: the normal says where, so no world place is needed. What stands
	// in the fire ends the march there.
	const TCHAR* const SpellArtFireCode = TEXT(
		"float3 look = -normalize(Eye);\n"
		"float straight = max(dot(look, View.ViewForward), 0.05);\n"
		"float stop = max(0.0, Behind - Depth) / straight / max(Radius, 1.0);\n"
		"return Fx.Fire(normalize(Out) * 2.4, look, stop, Clock, Power, Drift, Seed) * Fade;\n");

	const TCHAR* const SpellArtBoltCode = TEXT("return Fx.Bolt(Place, Share.x, lerp(Branch, Lit, Share.y), Cool * Share.y, Clock, Hue);\n");
	const TCHAR* const SpellArtRayCode = TEXT("return Fx.Ray(Place, Share.x, Share.y, Clock);\n");
	const TCHAR* const SpellArtCinderCode = TEXT("return Fx.Cinder(Place, Share.x, Share.y);\n");

	// The far sides of the box the gas is in are drawn, whatever stands before them: so it is there from inside as well, once for
	// every pixel. Where the ray comes in and what it ends on is worked out in the box's own metres.
	const TCHAR* const SpellArtGasCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = float3(Eye.x / 50.0 * Box.x, Eye.y / 50.0 * Box.x, (Eye.z / 100.0 + 0.5) * Box.z);\n"
		"float3 out1 = float3(Out.x / 50.0 * Box.x, Out.y / 50.0 * Box.x, (Out.z / 100.0 + 0.5) * Box.z);\n"
		"float3 way = out1 - eye; float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return Fx.Gas(Cells, CellsSampler, TileA, TileB, TileSize, TileEdge, eye, way / far1, stop, Box.x, Box.y, Box.z, Mix, Clock, Steps, Hot, Sooty, Ground,\n"
		"  float4(Bend.x, Bend.y, Bend.z, Reach), Sun, SunLight, SkyLight, Smoke, Electric, Bright) * Fade;\n");

	// The live fire: the same, in metres seen from the burst's own place, so that nothing jumps when its box grows. The marching is
	// Plugins/LiveGas/Shaders/Private/LiveGasLook.ush, which the node includes.
	const TCHAR* const SpellArtLiveCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = Low + (Eye / 100.0 + 0.5) * Wide;\n"
		"float3 way = Low + (Out / 100.0 + 0.5) * Wide - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return LiveGas(LookCells, LookCellsSampler, MoreCells, MoreCellsSampler, eye, way / far1, stop, Low, Wide, float4(Veil, VeilTop), Grain, Age, Steps, Sooty, Bright, normalize(Sun), SunLight, SkyLight, Smoke, Dust) * Fade;\n");

	// Icy wind, the same way (LiveCold in the same file).
	const TCHAR* const SpellArtColdCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = Low + (Eye / 100.0 + 0.5) * Wide;\n"
		"float3 way = Low + (Out / 100.0 + 0.5) * Wide - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return LiveCold(LookCells, LookCellsSampler, MoreCells, MoreCellsSampler, eye, way / far1, stop, Low, Wide, Blows, Gone, Rush, Grain, Age, Steps, normalize(Sun), SunLight, SkyLight) * Fade;\n");

	// A starless maw (LiveInk in the same file).
	const TCHAR* const SpellArtInkCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = Low + (Eye / 100.0 + 0.5) * Wide;\n"
		"float3 way = Low + (Out / 100.0 + 0.5) * Wide - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return LiveInk(LookCells, LookCellsSampler, MoreCells, MoreCellsSampler, eye, way / far1, stop, Low, Wide, Grain, Age, Steps, See, Still, normalize(Sun), SunLight, SkyLight) * Fade;\n");

	// The miasma of a void rift (LiveMiasma): the cube is Wide each way and as high as its ground is uneven and the vapour above it, from a
	// little under the lowest ground up (USpellGasSubsystem::TickLive sets it so).
	const TCHAR* const SpellArtMiasmaCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 size = float3(Wide, Wide, GroundSpan + High + 0.6);\n"
		"float3 low1 = Low + float3(0.0, 0.0, GroundLow - 0.3);\n"
		"float3 eye = low1 + (Eye / 100.0 + 0.5) * size;\n"
		"float3 way = low1 + (Out / 100.0 + 0.5) * size - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return LiveMiasma(LookCells, LookCellsSampler, MoreCells, MoreCellsSampler, eye, way / far1, stop, Low, Wide, High, GroundLow, GroundSpan, Throat, Seed, Grain, Age, Steps, normalize(Sun), SunLight, SkyLight, Glow) * Fade;\n");

	// Where a shadowbolt breaks (LiveGloom).
	const TCHAR* const SpellArtGloomCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = Low + (Eye / 100.0 + 0.5) * Wide;\n"
		"float3 way = Low + (Out / 100.0 + 0.5) * Wide - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return LiveGloom(LookCells, LookCellsSampler, MoreCells, MoreCellsSampler, eye, way / far1, stop, Low, Wide, Heart, Reach, Age, Steps, normalize(Sun), SunLight, SkyLight) * Fade;\n");

	// The cold of a frost nova (LiveNova), in a box as the miasma's.
	const TCHAR* const SpellArtNovaCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 size = float3(Wide, Wide, GroundSpan + High + 0.6);\n"
		"float3 low1 = Low + float3(0.0, 0.0, GroundLow - 0.3);\n"
		"float3 eye = low1 + (Eye / 100.0 + 0.5) * size;\n"
		"float3 way = low1 + (Out / 100.0 + 0.5) * size - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return LiveNova(LookCells, LookCellsSampler, MoreCells, MoreCellsSampler, eye, way / far1, stop, Low, Wide, High, GroundLow, GroundSpan, Front, Runs, Seed, Age, Steps, normalize(Sun), SunLight, SkyLight) * Fade;\n");

	// What a spell leaves along its way (SpellStreak.ush): the cube is BoxSize metres wide each way, its middle at BoxAt as seen from where the way begins.
	const TCHAR* const SpellArtStreakCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = BoxAt + Eye / 100.0 * BoxSize;\n"
		"float3 way = BoxAt + Out / 100.0 * BoxSize - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"return SpellStreak(eye, way / far1, stop, normalize(Along), Long, Head, Tail, Pace, Room, Kind, Seed, Strong, Steps, SunLight, SkyLight);\n");

	// A twister or a cyclone (CycloneLook.ush): the cube is BoxSize metres wide each way, its middle at BoxAt as seen from the foot of the storm.
	const TCHAR* const SpellArtCycloneCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = BoxAt + Eye / 100.0 * BoxSize;\n"
		"float3 way = BoxAt + Out / 100.0 * BoxSize - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"float jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));\n"
		"return CycloneLook(Grain, GrainSampler, eye, way / far1, stop, Core, Outer, Peak, Spin, Strong, Clock, Wide, Top, Seed, Dry, Steps, jitter, normalize(Sun), SunLight, SkyLight, Dirt);\n");

	// A blizzard (BlizzardLook.ush): the cube is BoxSize metres wide each way, its middle at BoxAt as seen from the middle of the storm on the ground.
	const TCHAR* const SpellArtBlizzardCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = BoxAt + Eye / 100.0 * BoxSize;\n"
		"float3 way = BoxAt + Out / 100.0 * BoxSize - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"float jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));\n"
		"#if PIXELSHADER\n"
		"float fine = clamp(length(fwidth(way / far1)) * 0.7, 0.0002, 0.01);\n"
		"#else\n"
		"float fine = 0.001;\n"
		"#endif\n"
		"return BlizzardLook(Grain, GrainSampler, Open, OpenSampler, OpenAt, eye, way / far1, stop, Radius, High, Strong, Gather, Rime, Clock, Seed, Steps, jitter, fine, normalize(Sun), SunLight, SkyLight);\n");

	// Smoke over a volcano, or steam (VolcanoLook.ush): the cube is BoxSize of the plume's own metres each way, its middle at BoxAt as seen from the vent.
	const TCHAR* const SpellArtPlumeCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = BoxAt + Eye / 100.0 * BoxSize;\n"
		"float3 way = BoxAt + Out / 100.0 * BoxSize - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"float jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));\n"
		"return VolcanoPlume(Grain, GrainSampler, eye, way / far1, stop, Vent, Power, Smoke, Fire, Ash, float2(Blow, 0.0), Clock, Seed, Flash, Steps, jitter, normalize(Sun), SunLight, SkyLight);\n");

	// The skin of lava: how it is laid out over the ground comes with the mesh (ULavaSubsystem::BuildChunk).
	#define SPELL_ART_LAVA(At) "LavaSkin(Grain, GrainSampler, Scan, ScanSampler, " At ", Flow, Warm.x, Warm.y, Melt, Clock)"
	const TCHAR* const SpellArtLavaBodyCode = TEXT("VoSkin k = " SPELL_ART_LAVA("Place") ";\nreturn float4(k.Hue, k.Rough);\n");
	const TCHAR* const SpellArtLavaGlowCode = TEXT("VoSkin k = " SPELL_ART_LAVA("Place") ";\nreturn float4(k.Glow * Bright, 0.0);\n");
	const TCHAR* const SpellArtLavaBumpCode = TEXT(
		"float d = clamp(Far * 0.000012, 0.04, 2.0);\n"
		"VoSkin a = " SPELL_ART_LAVA("Place") ";\n"
		"VoSkin b = " SPELL_ART_LAVA("Place + float2(d, 0.0)") ";\n"
		"VoSkin c = " SPELL_ART_LAVA("Place + float2(0.0, d)") ";\n"
		"return normalize(normalize(Facing) - float3(b.Height - a.Height, c.Height - a.Height, 0.0) * (0.9 / d));\n");
	#undef SPELL_ART_LAVA

	// A singularity (SingularityLook.ush): the cube is BoxSize metres wide each way, its middle in the middle, and one metre of the look is Unit
	// metres here. Out come where on the screen the bent light comes from, how much of it is bent, and how much is black.
	const TCHAR* const SpellArtSingularityCode = TEXT(
		"if (Side > 0.0) { return float4(0.5, 0.5, 0.0, 0.0); }\n"
		"float3 eye = Eye / 100.0 * BoxSize / Unit;\n"
		"float3 way = Out / 100.0 * BoxSize / Unit - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"float jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));\n"
		"SgSeen seen = SingularityLook(float4(eye, Unit), eye, way / far1, ResolvedView.ViewForward, stop, Weight, Reach, Strong, Steps, Clock, jitter);\n"
		"return float4(seen.Behind, seen.Bent, seen.Black);\n");

	// A dimensional door (DoorLook.ush): the cube is BoxSize metres wide each way, the ball `Radius`. `Seen` is what a second camera sees that
	// stands to the other end as this one stands to this end; CamF, CamR and CamU are its axes, the last two as long as half its picture is
	// wide and high a metre ahead (so straight through it lies where it is needed). Out come the edge's own light, the picture behind, how much
	// of what lies behind the ball is left, and where on the screen that is to be taken from.
	const TCHAR* const SpellArtDoorCode = TEXT(
		"Behold = float3(0.0, 0.0, 0.0); Left = 1.0; Dim = 1.0; UvR = float2(0.5, 0.5); UvG = UvR; UvB = UvR; Bent = 0.0;\n"
		"if (Side > 0.0) { return float3(0.0, 0.0, 0.0); }\n"
		"float unit = Radius * 100.0;\n"
		"float3 eye = Eye / 100.0 * BoxSize / Radius;\n"
		"float3 way = Out / 100.0 * BoxSize / Radius - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0); way = way / far1;\n"
		"float ahead = max(dot(way, ResolvedView.ViewForward), 0.05);\n"
		"float fine = max(-dot(eye, way), 0.05) * ahead * ResolvedView.ViewSizeAndInvSize.z / ResolvedView.ViewToClip[0][0] * 2.0;\n"
		"DoorSeen seen = DoorLook(eye, way, Open, Clock, Seed, fine);\n"
		"float along = -dot(eye, way); float miss = length(seen.At);\n"
		"float deep = sqrt(max(Open * Open - miss * miss, 0.0));\n"
		"bool own = abs(StencilHere.r - 50.0) < 0.5 || abs(StencilHere.r - 49.0) < 0.5;\n"
		// What stands before it, or is on its way into it, is seen as it is.
		"if (stop < along - deep || (own && stop < along + deep)) { return float3(0.0, 0.0, 0.0); }\n"
		"float3 to = seen.At + seen.Off - eye;\n"
		"float z = max(dot(to, CamF), 0.0001);\n"
		"float2 uv = float2(0.5 + 0.5 * dot(to, CamR) / z, 0.5 - 0.5 * dot(to, CamU) / z);\n"
		"Behold = Texture2DSampleLevel(Seen, SeenSampler, clamp(uv, 0.002, 0.998), 0.0).rgb * (seen.Window * (1.0 - seen.Shade) * Ready);\n"
		"Left = 1.0 - seen.Window * Ready;\n"
		"if (dot(seen.Bend, seen.Bend) > 0.0000001 && stop > along)\n"
		"{\n"
		"  Bent = 1.0;\n"
		"  for (int k = 0; k < 3; ++k)\n"
		"  {\n"
		"    float3 p = (seen.At + seen.Bend * (1.0 + seen.Split * float(1 - k)) - eye) * unit + ResolvedView.TranslatedWorldCameraOrigin;\n"
		"    float4 clip = mul(float4(p, 1.0), ResolvedView.TranslatedWorldToClip);\n"
		"    float2 on = float2(0.5 + 0.5 * clip.x / max(clip.w, 0.0001), 0.5 - 0.5 * clip.y / max(clip.w, 0.0001));\n"
		"    on = clamp(1.0 - abs(1.0 - abs(on)), 0.001, 0.999);\n"
		"    if (k == 0) { UvR = on; } else if (k == 1) { UvG = on; } else { UvB = on; }\n"
		"  }\n"
		"}\n"
		"Dim = 1.0 - seen.Shade;\n"
		"return seen.Glow * Bright;\n");

	// Time stop (TimeStopLook.ush), over the finished picture. Where a pixel lies in the world is worked out from its depth; `Middle` is where
	// the bent space has its middle, seen from the camera, `Centre` the same on the screen. The picture and the scene's depth are not laid out
	// alike (one may be scaled up): KA and KG say how much of each a whole screen is. Whoever stopped time is marked in the custom stencil.
	const TCHAR* const SpellArtTimeStopCode = TEXT(
		"float2 vp = GetViewportUV(Parameters);\n"
		"float2 a = GetDefaultSceneTextureUV(Parameters, 14);\n"
		"float2 g = GetDefaultSceneTextureUV(Parameters, 1);\n"
		"float2 per = 1.0 / max(abs(float2(ddx(vp.x), ddy(vp.y))), 1e-7);\n"
		"float2 KA = abs(float2(ddx(a.x), ddy(a.y))) * per;\n"
		"float2 KG = abs(float2(ddx(g.x), ddy(g.y))) * per;\n"
		"float mine = 0.0;\n"
		"for (int i = 0; i < 5; ++i)\n"
		"{\n"
		"  float2 t = g + (i == 0 ? float2(0.0, 0.0) : float2(i < 3 ? -0.5 : 0.5, (i & 1) != 0 ? -0.5 : 0.5)) * View.BufferSizeAndInvSize.zw;\n"
		"  float st = floor(SceneTextureLookup(t, 25, false).r + 0.5);\n"
		"  float deep = SceneTextureLookup(t, 1, false).r;\n"
		"  mine += (st == 49.0 && SceneTextureLookup(t, 13, false).r <= deep + 12.0 + deep * 0.004) ? 0.2 : 0.0;\n"
		"}\n"
		"float depth = SceneTextureLookup(g, 1, false).r;\n"
		"float3 at = mul(float4((vp * float2(2.0, -2.0) + float2(-1.0, 1.0)) * depth, depth, 1.0), View.ScreenToTranslatedWorld).xyz - View.TranslatedWorldCameraOrigin;\n"
		"float far1 = max(length(at), 1.0);\n"
		"TsSeen seen = TimeStopSeen(Middle.xyz * -0.01, at / far1, far1 * 0.01, Field, Strong, Clock);\n"
		"float wide = View.ViewSizeAndInvSize.x * View.ViewSizeAndInvSize.w;\n"
		"float2 away = (vp - Centre.xy) * float2(wide, 1.0);\n"
		"away = away / max(length(away), 0.05);\n"
		"float2 round1 = float2(-away.y, away.x) / float2(wide, 1.0);\n"
		"away = away / float2(wide, 1.0);\n"
		"float2 off = away * seen.Out + round1 * seen.Round;\n"
		"float2 part = away * seen.Split;\n"
		"float2 lo = a - vp * KA;\n"
		"float3 own = Scene.rgb;\n"
		"float3 col = own;\n"
		"if (abs(seen.Out) + abs(seen.Round) + seen.Split > 0.0002 && mine < 0.99)\n"
		"{\n"
		// Never a second one of them beside themselves: a look that is bent on to them goes to the nearest place that isn't them.
		"  bool found = floor(SceneTextureLookup(g + (TsOn(vp + off) - vp) * KG, 25, false).r + 0.5) != 49.0;\n"
		"  float2 first = off;\n"
		"  for (int k = 1; k <= 20 && !found; ++k)\n"
		"  {\n"
		"    for (int d = 0; d < 4 && !found; ++d)\n"
		"    {\n"
		"      float2 q = first + float2(d == 0 ? 1.0 : d == 1 ? -1.0 : 0.0, d == 2 ? wide : d == 3 ? -wide : 0.0) * 0.004 * float(k);\n"
		"      if (floor(SceneTextureLookup(g + (TsOn(vp + q) - vp) * KG, 25, false).r + 0.5) != 49.0)\n"
		"      {\n"
		"        off = q;\n"
		"        found = true;\n"
		"      }\n"
		"    }\n"
		"  }\n"
		"  col.r = SceneTextureLookup(lo + TsOn(vp + off + part) * KA, 14, false).r;\n"
		"  col.g = SceneTextureLookup(lo + TsOn(vp + off) * KA, 14, false).g;\n"
		"  col.b = SceneTextureLookup(lo + TsOn(vp + off - part) * KA, 14, false).b;\n"
		"}\n"
		"col = lerp(col, TsWithout(col), Grey);\n"
		"col += seen.Pale * (0.35 + 0.65 * col);\n"
		"return lerp(col, own, mine);\n");

	// A shockwave (SurgeLook.ush): the cube is BoxSize metres wide each way, its middle at the foot the wave came out from under.
	const TCHAR* const SpellArtSurgeCode = TEXT(
		"OutUv = float2(0.5, 0.5); OutBent = 0.0;\n"
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = Eye / 100.0 * BoxSize;\n"
		"float3 way = Out / 100.0 * BoxSize - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"float jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));\n"
		"SuSeen seen = SurgeLook(Grain, GrainSampler, float4(eye, 1.0), eye, way / far1, ResolvedView.ViewForward, stop, normalize(Aim.xy), Half, Front, Force, Rush, Seed,\n"
		"  Steps, jitter, normalize(Sun), SunLight, SkyLight, Dirt, Settle);\n"
		"OutUv = seen.Behind; OutBent = seen.Bent;\n"
		"return seen.Look;\n");

	// A meteor's fire and smoke (MeteorLook.ush): the cube lies along the way it came (its x), BoxSize metres, its middle at BoxAt as seen from the rock.
	const TCHAR* const SpellArtMeteorTrailCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = BoxAt + Eye / 100.0 * BoxSize;\n"
		"float3 way = BoxAt + Out / 100.0 * BoxSize - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"float jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));\n"
		"return MeteorTrail(eye, way / far1, stop, float3(1.0, 0.0, 0.0), float3(0.0, 1.0, 0.0), float3(0.0, 0.0, 1.0), normalize(Up), Pace, Size, Track, Since, Thin, Seed, Wind,\n"
		"  Steps, jitter, Bright, normalize(Sun), SunLight, SkyLight);\n");

	// And the earth it throws up: the cube stands upright, its middle at BoxAt as seen from where it struck.
	const TCHAR* const SpellArtMeteorEarthCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = BoxAt + Eye / 100.0 * BoxSize;\n"
		"float3 way = BoxAt + Out / 100.0 * BoxSize - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"float jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));\n"
		"return MeteorEarth(eye, way / far1, stop, Since, Room, Lean, Seed, Steps, jitter, normalize(Sun), SunLight, SkyLight, Dirt, FireLight, Water);\n");

	// The dark smoke that hangs over the hollow afterwards. BoxAt: the middle of the box as seen from where the rock struck, metres.
	const TCHAR* const SpellArtMeteorPallCode = TEXT(
		"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
		"float3 eye = BoxAt + Eye / 100.0 * BoxSize;\n"
		"float3 way = BoxAt + Out / 100.0 * BoxSize - eye;\n"
		"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
		"float jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715))));\n"
		"return MeteorPall(eye, way / far1, stop, Since, Reach, Wind, Seed, Water, Steps, jitter, normalize(Sun), SunLight, SkyLight, Dirt);\n");

	template <typename T>
	T* SpellArtNode(UMaterial* Material, int32 X, int32 Y)
	{
		return Cast<T>(UMaterialEditingLibrary::CreateMaterialExpression(Material, T::StaticClass(), X, Y));
	}

	void SpellArtInput(UMaterialExpressionCustom* Custom, const TCHAR* Name, UMaterialExpression* From)
	{
		FCustomInput& Input = Custom->Inputs.AddDefaulted_GetRef();
		Input.InputName = Name;
		Input.Input.Connect(0, From);
	}

	void SpellArtScalar(UMaterial* Material, UMaterialExpressionCustom* Custom, const TCHAR* Name, float Value)
	{
		auto* Node = SpellArtNode<UMaterialExpressionScalarParameter>(Material, -900, 80 * Custom->Inputs.Num());
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		SpellArtInput(Custom, Name, Node);
	}

	UMaterial* SpellArtNew(const TCHAR* Name, EBlendMode Blend, const TCHAR* Folder = SpellFxData::Folder)
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(Name, Folder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (Material)
		{
			Material->MaterialDomain = MD_Surface;
			Material->BlendMode = Blend;
			Material->SetShadingModel(MSM_Unlit);
		}
		return Material;
	}

	UMaterialExpressionCustom* SpellArtCustom(UMaterial* Material, const TCHAR* Name, const TCHAR* Body)
	{
		auto* Custom = SpellArtNode<UMaterialExpressionCustom>(Material, -400, 0);
		Custom->Description = Name;
		Custom->OutputType = CMOT_Float4;
		// The gas leaves its texture's reading open: two of the frames laid out in it, each kept off its neighbours' cells.
		FString Functions(SpellFxFunctions);
		Functions.ReplaceInline(TEXT("GAS_ARGS "), TEXT("Texture3D Cells, SamplerState CellsSampler, float3 TileA, float3 TileB, float3 TileSize, float3 TileEdge, "), ESearchCase::CaseSensitive);
		Functions.ReplaceInline(TEXT("GAS_AT("), TEXT("GasAt(Cells, CellsSampler, TileA, TileB, TileSize, TileEdge, "), ESearchCase::CaseSensitive);
		const TCHAR* const Reading = TEXT(
			"float4 GasAt(Texture3D Cells, SamplerState CellsSampler, float3 TileA, float3 TileB, float3 TileSize, float3 TileEdge, float3 uvw, float m) {\n"
			"  float3 u = clamp(uvw, TileEdge, 1.0 - TileEdge) * TileSize;\n"
			"  return lerp(Texture3DSampleLevel(Cells, CellsSampler, TileA + u, 0.0), Texture3DSampleLevel(Cells, CellsSampler, TileB + u, 0.0), m);\n"
			"}\n");
		Custom->Code = FString(TEXT("struct FSpellFx\n{\n")) + Reading + Functions + TEXT("};\nFSpellFx Fx;\n") + Body;
		Custom->Inputs.Reset();
		return Custom;
	}

	void SpellArtVector(UMaterial* Material, UMaterialExpressionCustom* Custom, const TCHAR* Name, const FLinearColor& Value)
	{
		auto* Node = SpellArtNode<UMaterialExpressionVectorParameter>(Material, -1200, 80 * Custom->Inputs.Num());
		Node->ParameterName = Name;
		Node->DefaultValue = Value;
		SpellArtInput(Custom, Name, Node);
	}

	/** Its colour through the inverse of the camera's exposure (or it can't be seen at noon), its fourth number as what it hides. */
	void SpellArtOut(UMaterial* Material, UMaterialExpressionCustom* Custom, bool bOpacity)
	{
		const auto Mask = [Material, Custom](bool bColor, int32 Y)
		{
			auto* Node = SpellArtNode<UMaterialExpressionComponentMask>(Material, -200, Y);
			Node->Input.Connect(0, Custom);
			Node->R = Node->G = Node->B = bColor ? 1 : 0;
			Node->A = bColor ? 0 : 1;
			return Node;
		};
		auto* Unexposed = SpellArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, 0, 0);
		UMaterialExpression* Glow = Mask(true, 0);
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Glow);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Unexposed, TEXT(""), MP_EmissiveColor);
		if (bOpacity)
		{
			UMaterialEditingLibrary::ConnectMaterialProperty(Mask(false, 200), TEXT(""), MP_Opacity);
		}
	}

	/** Compiled, checked for shader errors and saved. */
	bool SpellArtFinish(UMaterial* Material)
	{
		UMaterialEditingLibrary::RecompileMaterial(Material);
		if (GShaderCompilingManager)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		bool bErrors = false;
		if (const FMaterialResource* Resource = Material->GetMaterialResource(GMaxRHIShaderPlatform))
		{
			for (const FString& Error : Resource->GetCompileErrors())
			{
				UE_LOG(LogSpellArt, Error, TEXT("%s: %s"), *Material->GetName(), *Error);
				bErrors = true;
			}
		}
		UPackage* Package = Material->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Material, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogSpellArt, Display, TEXT("%s %s%s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *Material->GetName(), bErrors ? TEXT(" (with errors)") : TEXT(""));
		return bSaved && !bErrors;
	}

	bool SpellArtFire()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_SpellFire"), BLEND_AlphaComposite);
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtCustom(Material, TEXT("SpellFire"), SpellArtFireCode);
		SpellArtInput(Custom, TEXT("Eye"), SpellArtNode<UMaterialExpressionCameraVectorWS>(Material, -900, -400));
		SpellArtInput(Custom, TEXT("Out"), SpellArtNode<UMaterialExpressionVertexNormalWS>(Material, -900, -320));
		SpellArtInput(Custom, TEXT("Depth"), SpellArtNode<UMaterialExpressionPixelDepth>(Material, -900, -240));
		SpellArtInput(Custom, TEXT("Behind"), SpellArtNode<UMaterialExpressionSceneDepth>(Material, -900, -160));
		auto* Drift = SpellArtNode<UMaterialExpressionVectorParameter>(Material, -900, -80);
		Drift->ParameterName = TEXT("Drift");
		Drift->DefaultValue = FLinearColor(0.0f, 0.0f, 1.0f, 0.0f);
		SpellArtInput(Custom, TEXT("Drift"), Drift);
		SpellArtScalar(Material, Custom, TEXT("Radius"), 20.0f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Power"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Fade"), 1.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	bool SpellArtBolt()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_SpellBolt"), BLEND_Additive);
		if (!Material)
		{
			return false;
		}
		Material->TwoSided = true;
		UMaterialExpressionCustom* Custom = SpellArtCustom(Material, TEXT("SpellBolt"), SpellArtBoltCode);
		auto* Place = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -400);
		auto* Share = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -320);
		Share->CoordinateIndex = 1;
		SpellArtInput(Custom, TEXT("Place"), Place);
		SpellArtInput(Custom, TEXT("Share"), Share);
		SpellArtScalar(Material, Custom, TEXT("Lit"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Branch"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Cool"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Hue"), 0.4f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtOut(Material, Custom, false);
		return SpellArtFinish(Material);
	}

	bool SpellArtRay()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_SpellRay"), BLEND_Additive);
		if (!Material)
		{
			return false;
		}
		Material->TwoSided = true;
		UMaterialExpressionCustom* Custom = SpellArtCustom(Material, TEXT("SpellRay"), SpellArtRayCode);
		auto* Place = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -400);
		auto* Share = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -320);
		Share->CoordinateIndex = 1;
		SpellArtInput(Custom, TEXT("Place"), Place);
		SpellArtInput(Custom, TEXT("Share"), Share);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtOut(Material, Custom, false);
		return SpellArtFinish(Material);
	}

	bool SpellArtCinder()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_SpellCinder"), BLEND_Additive);
		if (!Material)
		{
			return false;
		}
		Material->TwoSided = true;
		UMaterialExpressionCustom* Custom = SpellArtCustom(Material, TEXT("SpellCinder"), SpellArtCinderCode);
		auto* Place = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -400);
		auto* Share = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, -320);
		Share->CoordinateIndex = 1;
		SpellArtInput(Custom, TEXT("Place"), Place);
		SpellArtInput(Custom, TEXT("Share"), Share);
		SpellArtOut(Material, Custom, false);
		return SpellArtFinish(Material);
	}

	/** assets/spells/<File>.gas (tools/spellfx/gas.cpp) as one volume texture, all its frames side by side and on top of each other. */
	UVolumeTexture* SpellArtGasTexture(const TCHAR* File, const TCHAR* Name, const spellgas::Tiles& Tiles, int32 Frames, float LastHalf, float LastTall, spellgas::Head& Head)
	{
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/spells") / FString(File) + TEXT(".gas"));
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() < static_cast<int32>(sizeof(spellgas::Head)))
		{
			UE_LOG(LogSpellArt, Error, TEXT("Can't read %s"), *Path);
			return nullptr;
		}
		FMemory::Memcpy(&Head, Bytes.GetData(), sizeof(spellgas::Head));
		const int64 Start = static_cast<int64>(sizeof(spellgas::Head)) + static_cast<int64>(sizeof(spellgas::Box)) * Head.Frames;
		if (FMemory::Memcmp(Head.Magic, "GAS1", 4) != 0 || Head.Frames != Frames || Tiles.X * Tiles.Y * Tiles.Z < Frames || Bytes.Num() <= Start)
		{
			UE_LOG(LogSpellArt, Error, TEXT("%s is not the gas SpellGasShape.h describes: work it out again with tools/spellfx/gas.cpp"), *Path);
			return nullptr;
		}
		TArray<spellgas::Box> Boxes;
		Boxes.SetNumUninitialized(Head.Frames);
		FMemory::Memcpy(Boxes.GetData(), Bytes.GetData() + sizeof(spellgas::Head), sizeof(spellgas::Box) * static_cast<SIZE_T>(Head.Frames));
		if (FMath::Abs(Boxes.Last().Half - LastHalf) > 0.02f || FMath::Abs(Boxes.Last().High - LastTall) > 0.05f)
		{
			UE_LOG(LogSpellArt, Error, TEXT("%s lies in a box of %.3f x %.3f m, SpellGasShape.h says %.3f x %.3f"), *Path, Boxes.Last().Half, Boxes.Last().High, LastHalf, LastTall);
			return nullptr;
		}
		const int64 Cells = static_cast<int64>(Head.X) * Head.Y * Head.Z;
		TArray64<uint8> Raw;
		Raw.SetNumUninitialized(Cells * Head.Frames * 2);
		if (!FCompression::UncompressMemory(NAME_Zlib, Raw.GetData(), static_cast<int32>(Raw.Num()), Bytes.GetData() + Start, static_cast<int32>(Bytes.Num() - Start)))
		{
			UE_LOG(LogSpellArt, Error, TEXT("%s can't be unpacked"), *Path);
			return nullptr;
		}
		// How much sky each cell sees and how the flames light it is worked out here, once, for the game never to need to.
		TArray<std::vector<uint8_t>> Lit;
		Lit.SetNum(Head.Frames);
		for (int32 Frame = 0; Frame < Head.Frames; ++Frame)
		{
			spellgas::Light(Head, Boxes[Frame], Raw.GetData() + Cells * Frame, Raw.GetData() + Cells * (Head.Frames + Frame), Lit[Frame]);
		}
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/%s"), SpellFxData::Folder, Name));
		UVolumeTexture* Texture = NewObject<UVolumeTexture>(Package, Name, RF_Public | RF_Standalone);
		// Everything before the pixels (SkyArtCommandlet says why).
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_BC7;  // a byte a cell: 47 MB for the burst
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->NeverStream = true;
		Texture->AddressMode = TA_Clamp;
		const bool bFilled = Texture->UpdateSourceFromFunction([&Head, &Tiles, &Lit](int32 X, int32 Y, int32 Z, void* Out)
		{
			const int32 Frame = X / Head.X + Tiles.X * (Y / Head.Y + Tiles.Y * (Z / Head.Z));
			// Red, green, blue, alpha go into the texture's blue, green, red, alpha bytes.
			uint8* To = static_cast<uint8*>(Out);
			To[0] = To[1] = To[2] = To[3] = 0;
			if (Frame < Head.Frames)
			{
				const size_t Cell = ((static_cast<size_t>(Z % Head.Z) * static_cast<size_t>(Head.Y) + static_cast<size_t>(Y % Head.Y)) * static_cast<size_t>(Head.X) + static_cast<size_t>(X % Head.X)) * 4;
				const std::vector<uint8_t>& From = Lit[Frame];
				To[0] = From[Cell + 2];
				To[1] = From[Cell + 1];
				To[2] = From[Cell];
				To[3] = From[Cell + 3];
			}
		}, Head.X * Tiles.X, Head.Y * Tiles.Y, Head.Z * Tiles.Z, TSF_BGRA8);
		if (!bFilled)
		{
			UE_LOG(LogSpellArt, Error, TEXT("%s could not be filled"), Name);
			return nullptr;
		}
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Texture, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogSpellArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), Name);
		return bSaved ? Texture : nullptr;
	}

	/** What a march through a box of gas needs to know of its ray: where the eye is and where it leaves the box, both the box's own. */
	void SpellArtRay(UMaterial* Material, UMaterialExpressionCustom* Custom)
	{
		Material->TwoSided = true;
		Material->bDisableDepthTest = true;  // the march ends each ray on what stands in the gas itself
		const auto InBox = [Material, Custom](const TCHAR* InputName, UMaterialExpression* World, int32 Y)
		{
			auto* Local = SpellArtNode<UMaterialExpressionTransformPosition>(Material, -900, Y);
			Local->TransformSourceType = TRANSFORMPOSSOURCE_World;
			Local->TransformType = TRANSFORMPOSSOURCE_Local;
			Local->Input.Connect(0, World);
			SpellArtInput(Custom, InputName, Local);
		};
		InBox(TEXT("Eye"), SpellArtNode<UMaterialExpressionCameraPositionWS>(Material, -1200, -700), -700);
		InBox(TEXT("Out"), SpellArtNode<UMaterialExpressionWorldPosition>(Material, -1200, -600), -600);
		SpellArtInput(Custom, TEXT("Side"), SpellArtNode<UMaterialExpressionTwoSidedSign>(Material, -900, -500));
		SpellArtInput(Custom, TEXT("Depth"), SpellArtNode<UMaterialExpressionPixelDepth>(Material, -900, -400));
		SpellArtInput(Custom, TEXT("Behind"), SpellArtNode<UMaterialExpressionSceneDepth>(Material, -900, -300));
	}

	/** The two volumes a live gas is seen by; Stand holds their place till USpellGasSubsystem sets its own. */
	void SpellArtVolumes(UMaterial* Material, UMaterialExpressionCustom* Custom, UTexture* Stand)
	{
		for (const TCHAR* Name : {TEXT("LookCells"), TEXT("MoreCells")})
		{
			auto* Cells = SpellArtNode<UMaterialExpressionTextureObjectParameter>(Material, -900, -100 * Custom->Inputs.Num());
			Cells->ParameterName = Name;
			Cells->Texture = Stand;
			Cells->SamplerType = SAMPLERTYPE_LinearColor;
			SpellArtInput(Custom, Name, Cells);
		}
	}

	/** A custom node that uses one of Plugins/LiveGas's shader files. */
	UMaterialExpressionCustom* SpellArtIncluding(UMaterial* Material, const TCHAR* Name, const TCHAR* File, const TCHAR* Code, ECustomMaterialOutputType Type, int32 Y)
	{
		auto* Custom = SpellArtNode<UMaterialExpressionCustom>(Material, -400, Y);
		Custom->Description = Name;
		Custom->OutputType = Type;
		Custom->IncludeFilePaths.Add(File);
		Custom->Code = Code;
		Custom->Inputs.Reset();
		return Custom;
	}

	/** Icy wind (docs/design/abilities.md "Cone of cold"). */
	bool SpellArtCold()
	{
		UTexture* Stand = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("%s/T_SpellBurst.T_SpellBurst"), SpellFxData::Folder));
		UMaterial* Material = Stand ? SpellArtNew(TEXT("M_SpellCold"), BLEND_AlphaComposite) : nullptr;
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("SpellCold"), TEXT("/Plugin/LiveGas/Private/LiveGasLook.ush"), SpellArtColdCode, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		SpellArtVolumes(Material, Custom, Stand);
		SpellArtVector(Material, Custom, TEXT("Low"), FLinearColor(-4.0f, -4.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("Blows"), FLinearColor(1.0f, 0.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtScalar(Material, Custom, TEXT("Wide"), 9.6f);
		SpellArtScalar(Material, Custom, TEXT("Gone"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Rush"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Grain"), 0.084f);
		SpellArtScalar(Material, Custom, TEXT("Age"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 90.0f);
		SpellArtScalar(Material, Custom, TEXT("Fade"), 1.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	/** The black of a starless maw. */
	bool SpellArtInk()
	{
		UTexture* Stand = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("%s/T_SpellBurst.T_SpellBurst"), SpellFxData::Folder));
		UMaterial* Material = Stand ? SpellArtNew(TEXT("M_SpellInk"), BLEND_AlphaComposite) : nullptr;
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("SpellInk"), TEXT("/Plugin/LiveGas/Private/LiveGasLook.ush"), SpellArtInkCode, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		SpellArtVolumes(Material, Custom, Stand);
		SpellArtVector(Material, Custom, TEXT("Low"), FLinearColor(-7.65f, -7.65f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtScalar(Material, Custom, TEXT("Wide"), 15.3f);
		SpellArtScalar(Material, Custom, TEXT("Grain"), 0.102f);
		SpellArtScalar(Material, Custom, TEXT("Age"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 84.0f);
		SpellArtScalar(Material, Custom, TEXT("See"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Still"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Fade"), 1.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	/** The miasma of a void rift, worked out live (LiveGasFire.h). Its texture parameters are set in the game; `Stand` stands in for them. */
	bool SpellArtMiasma()
	{
		UTexture* Stand = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("%s/T_SpellBurst.T_SpellBurst"), SpellFxData::Folder));
		UMaterial* Material = Stand ? SpellArtNew(TEXT("M_SpellMiasma"), BLEND_AlphaComposite) : nullptr;
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("SpellMiasma"), TEXT("/Plugin/LiveGas/Private/LiveGasLook.ush"), SpellArtMiasmaCode, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		SpellArtVolumes(Material, Custom, Stand);
		SpellArtVector(Material, Custom, TEXT("Low"), FLinearColor(-8.625f, -8.625f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtScalar(Material, Custom, TEXT("Wide"), 17.25f);
		SpellArtScalar(Material, Custom, TEXT("High"), 2.156f);
		SpellArtScalar(Material, Custom, TEXT("GroundLow"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("GroundSpan"), 0.05f);
		SpellArtVector(Material, Custom, TEXT("Glow"), FLinearColor(0.40f, 0.21f, 0.95f));
		SpellArtScalar(Material, Custom, TEXT("Throat"), 2.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Grain"), 0.050f);
		SpellArtScalar(Material, Custom, TEXT("Age"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 84.0f);
		SpellArtScalar(Material, Custom, TEXT("Fade"), 1.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	/** What the ink of a shadowbolt's break and the cold of a frost nova have in common. */
	UMaterialExpressionCustom* SpellArtLiveOf(UMaterial*& Material, const TCHAR* Asset, const TCHAR* Node, const TCHAR* Code, float Wide)
	{
		UTexture* Stand = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("%s/T_SpellBurst.T_SpellBurst"), SpellFxData::Folder));
		Material = Stand ? SpellArtNew(Asset, BLEND_AlphaComposite) : nullptr;
		if (!Material)
		{
			return nullptr;
		}
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Node, TEXT("/Plugin/LiveGas/Private/LiveGasLook.ush"), Code, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		SpellArtVolumes(Material, Custom, Stand);
		SpellArtVector(Material, Custom, TEXT("Low"), FLinearColor(-0.5f * Wide, -0.5f * Wide, 0.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtScalar(Material, Custom, TEXT("Wide"), Wide);
		SpellArtScalar(Material, Custom, TEXT("Age"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 84.0f);
		SpellArtScalar(Material, Custom, TEXT("Fade"), 1.0f);
		return Custom;
	}

	/** Where a shadowbolt breaks. */
	bool SpellArtGloom()
	{
		UMaterial* Material = nullptr;
		UMaterialExpressionCustom* Custom = SpellArtLiveOf(Material, TEXT("M_SpellGloom"), TEXT("SpellGloom"), SpellArtGloomCode, 4.32f);
		if (!Custom)
		{
			return false;
		}
		SpellArtVector(Material, Custom, TEXT("Heart"), FLinearColor(0.0f, 0.0f, 1.2f));
		SpellArtScalar(Material, Custom, TEXT("Reach"), 1.6f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	/** The cold of a frost nova. */
	bool SpellArtNova()
	{
		UMaterial* Material = nullptr;
		UMaterialExpressionCustom* Custom = SpellArtLiveOf(Material, TEXT("M_SpellNova"), TEXT("SpellNova"), SpellArtNovaCode, 18.4f);
		if (!Custom)
		{
			return false;
		}
		SpellArtScalar(Material, Custom, TEXT("High"), 2.3f);
		SpellArtScalar(Material, Custom, TEXT("GroundLow"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("GroundSpan"), 0.05f);
		SpellArtScalar(Material, Custom, TEXT("Front"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Runs"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 1.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	/** What a knell's pulse, a frostbolt or a blink leaves along one straight stretch. */
	bool SpellArtStreak()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_SpellStreak"), BLEND_AlphaComposite);
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("SpellStreak"), TEXT("/Plugin/LiveGas/Private/SpellStreak.ush"), SpellArtStreakCode, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		SpellArtVector(Material, Custom, TEXT("BoxAt"), FLinearColor(5.0f, 0.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("BoxSize"), FLinearColor(11.0f, 2.0f, 2.0f));
		SpellArtVector(Material, Custom, TEXT("Along"), FLinearColor(1.0f, 0.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtScalar(Material, Custom, TEXT("Long"), 10.0f);
		SpellArtScalar(Material, Custom, TEXT("Head"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Tail"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Pace"), 60.0f);
		SpellArtScalar(Material, Custom, TEXT("Room"), 0.5f);
		SpellArtScalar(Material, Custom, TEXT("Kind"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Strong"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 48.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	/** The block of noise a storm is drawn from (CycloneNoise.h), as a texture that repeats. */
	UVolumeTexture* SpellArtCycloneNoise(const TCHAR* Folder = SpellFxData::CycloneFolder)
	{
		const std::vector<uint8_t> Cells = CycloneNoise::Make();
		constexpr int32 N = CycloneNoise::Cells;
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/T_CycloneNoise"), Folder));
		UVolumeTexture* Texture = NewObject<UVolumeTexture>(Package, TEXT("T_CycloneNoise"), RF_Public | RF_Standalone);
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_VectorDisplacementmap;  // four bytes a cell, as they are: 1 MB
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->NeverStream = true;
		Texture->AddressMode = TA_Wrap;
		const bool bFilled = Texture->UpdateSourceFromFunction([&Cells](int32 X, int32 Y, int32 Z, void* Out)
		{
			// Blue, green, red, alpha: the lumps are red, the billows green.
			const uint8_t* From = &Cells[(static_cast<size_t>(Z) * N * N + static_cast<size_t>(Y) * N + static_cast<size_t>(X)) * 2];
			uint8* To = static_cast<uint8*>(Out);
			To[0] = 0;
			To[1] = From[1];
			To[2] = From[0];
			To[3] = 255;
		}, N, N, N, TSF_BGRA8);
		if (!bFilled)
		{
			UE_LOG(LogSpellArt, Error, TEXT("T_CycloneNoise could not be filled"));
			return nullptr;
		}
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Texture, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogSpellArt, Display, TEXT("%s T_CycloneNoise"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"));
		return bSaved ? Texture : nullptr;
	}

	/** A twister's funnel and dirt, a cyclone's wall and rain (docs/design/cyclone.md). */
	bool SpellArtCyclone()
	{
		UVolumeTexture* Noise = SpellArtCycloneNoise();
		UMaterial* Material = Noise ? SpellArtNew(TEXT("M_Cyclone"), BLEND_AlphaComposite, SpellFxData::CycloneFolder) : nullptr;
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("Cyclone"), TEXT("/Plugin/LiveGas/Private/CycloneLook.ush"), SpellArtCycloneCode, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		auto* Grain = SpellArtNode<UMaterialExpressionTextureObjectParameter>(Material, -900, -100);
		Grain->ParameterName = TEXT("Grain");
		Grain->Texture = Noise;
		Grain->SamplerType = SAMPLERTYPE_LinearColor;
		SpellArtInput(Custom, TEXT("Grain"), Grain);
		SpellArtVector(Material, Custom, TEXT("BoxAt"), FLinearColor(0.0f, 0.0f, 40.0f));
		SpellArtVector(Material, Custom, TEXT("BoxSize"), FLinearColor(62.0f, 62.0f, 82.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtVector(Material, Custom, TEXT("Dirt"), FLinearColor(0.27f, 0.215f, 0.155f));
		SpellArtScalar(Material, Custom, TEXT("Core"), 7.0f);
		SpellArtScalar(Material, Custom, TEXT("Outer"), 42.0f);
		SpellArtScalar(Material, Custom, TEXT("Peak"), 62.0f);
		SpellArtScalar(Material, Custom, TEXT("Spin"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Strong"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Wide"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Top"), 80.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 0.3f);
		SpellArtScalar(Material, Custom, TEXT("Dry"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 72.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	/** Time stop: one material over the whole finished picture (docs/design/abilities.md "Time stop: the look"). */
	bool SpellArtTimeStop()
	{
		IAssetTools& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
		UMaterial* Material = Cast<UMaterial>(Tools.CreateAsset(TEXT("M_TimeStop"), SpellFxData::TimeStopFolder, UMaterial::StaticClass(), NewObject<UMaterialFactoryNew>()));
		if (!Material)
		{
			return false;
		}
		Material->MaterialDomain = MD_PostProcess;
		Material->BlendableLocation = BL_SceneColorAfterTonemapping;
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("TimeStop"), TEXT("/Plugin/LiveGas/Private/TimeStopLook.ush"), SpellArtTimeStopCode, CMOT_Float3, 0);
		// The picture, and the scene textures the code looks up wired in, so the shader binds them.
		const TPair<const TCHAR*, ESceneTextureId> Textures[] = {{TEXT("Scene"), PPI_PostProcessInput0}, {TEXT("UnusedDepth"), PPI_SceneDepth},
			{TEXT("UnusedCustomDepth"), PPI_CustomDepth}, {TEXT("UnusedStencil"), PPI_CustomStencil}};
		for (const TPair<const TCHAR*, ESceneTextureId>& One : Textures)
		{
			auto* Node = SpellArtNode<UMaterialExpressionSceneTexture>(Material, -900, -400 + 80 * Custom->Inputs.Num());
			Node->SceneTextureId = One.Value;
			SpellArtInput(Custom, One.Key, Node);
		}
		SpellArtVector(Material, Custom, TEXT("Middle"), FLinearColor(0.0f, 0.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("Centre"), FLinearColor(0.5f, 0.5f, 0.0f));
		SpellArtScalar(Material, Custom, TEXT("Field"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Strong"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Grey"), 0.0f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Custom, TEXT(""), MP_EmissiveColor);
		return SpellArtFinish(Material);
	}

	/** A look that bends the light behind it, on the screen: its own light over the picture so far, taken from OutUv where OutBent says so. */
	void SpellArtBent(UMaterial* Material, UMaterialExpressionCustom* Custom)
	{
		FCustomOutput& Uv = Custom->AdditionalOutputs.AddDefaulted_GetRef();
		Uv.OutputName = TEXT("OutUv");
		Uv.OutputType = CMOT_Float2;
		FCustomOutput& Bent = Custom->AdditionalOutputs.AddDefaulted_GetRef();
		Bent.OutputName = TEXT("OutBent");
		Bent.OutputType = CMOT_Float1;
		Custom->RebuildOutputs();
		// The picture so far, taken from where the bent light comes.
		auto* Scene = SpellArtNode<UMaterialExpressionSceneColor>(Material, -150, 300);
		Scene->InputMode = EMaterialSceneAttributeInputMode::Coordinates;
		Scene->Input.Connect(1, Custom);
		// Its own glow through the inverse of the camera's exposure, as SpellArtOut has it; the picture so far is as bright as it is.
		auto* Glow = SpellArtNode<UMaterialExpressionComponentMask>(Material, -200, 0);
		Glow->Input.Connect(0, Custom);
		Glow->R = Glow->G = Glow->B = 1;
		Glow->A = 0;
		auto* Unexposed = SpellArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, 0, 0);
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Glow, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Glow);
		}
		auto* Both = SpellArtNode<UMaterialExpressionCustom>(Material, 200, 100);
		Both->Description = TEXT("BentOver");
		Both->OutputType = CMOT_Float4;
		Both->Code = TEXT("float open = 1.0 - saturate(Look.a);\nreturn float4(Glow.rgb + Scene.rgb * (Bent * open), 1.0 - open * (1.0 - saturate(Bent)));\n");
		Both->Inputs.Reset();
		SpellArtInput(Both, TEXT("Glow"), Unexposed);
		SpellArtInput(Both, TEXT("Look"), Custom);
		SpellArtInput(Both, TEXT("Scene"), Scene);
		FCustomInput& BentIn = Both->Inputs.AddDefaulted_GetRef();
		BentIn.InputName = TEXT("Bent");
		BentIn.Input.Connect(2, Custom);
		for (const bool bColor : {true, false})
		{
			auto* Part = SpellArtNode<UMaterialExpressionComponentMask>(Material, 450, bColor ? 50 : 200);
			Part->Input.Connect(0, Both);
			Part->R = Part->G = Part->B = bColor ? 1 : 0;
			Part->A = bColor ? 0 : 1;
			UMaterialEditingLibrary::ConnectMaterialProperty(Part, TEXT(""), bColor ? MP_EmissiveColor : MP_Opacity);
		}
	}

	/** A singularity: the black, and all that lies behind it seen bent (docs/design/abilities.md "Singularity"). */
	bool SpellArtSingularity()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_Singularity"), BLEND_AlphaComposite, SpellFxData::SingularityFolder);
		if (!Material)
		{
			return false;
		}
		Material->bUseTranslucencyVertexFog = false;  // what is seen through it has its haze already
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("Singularity"), TEXT("/Plugin/LiveGas/Private/SingularityLook.ush"), SpellArtSingularityCode, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		SpellArtVector(Material, Custom, TEXT("BoxSize"), FLinearColor(12.0f, 12.0f, 12.0f));
		SpellArtScalar(Material, Custom, TEXT("Unit"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Weight"), 0.212f);
		SpellArtScalar(Material, Custom, TEXT("Reach"), 6.0f);
		SpellArtScalar(Material, Custom, TEXT("Strong"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 32.0f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		// The picture so far, taken from where the bent light comes. It gives no light of its own.
		auto* From = SpellArtNode<UMaterialExpressionComponentMask>(Material, -300, 300);
		From->Input.Connect(0, Custom);
		From->R = From->G = 1;
		From->B = From->A = 0;
		auto* Scene = SpellArtNode<UMaterialExpressionSceneColor>(Material, -150, 300);
		Scene->InputMode = EMaterialSceneAttributeInputMode::Coordinates;
		Scene->Input.Connect(0, From);
		auto* Both = SpellArtNode<UMaterialExpressionCustom>(Material, 200, 100);
		Both->Description = TEXT("SingularityOver");
		Both->OutputType = CMOT_Float4;
		Both->Code = TEXT("float open = 1.0 - saturate(Seen.a);\nreturn float4(Scene.rgb * (Seen.b * open), 1.0 - open * (1.0 - saturate(Seen.b)));\n");
		Both->Inputs.Reset();
		SpellArtInput(Both, TEXT("Seen"), Custom);
		SpellArtInput(Both, TEXT("Scene"), Scene);
		for (const bool bColor : {true, false})
		{
			auto* Part = SpellArtNode<UMaterialExpressionComponentMask>(Material, 450, bColor ? 50 : 200);
			Part->Input.Connect(0, Both);
			Part->R = Part->G = Part->B = bColor ? 1 : 0;
			Part->A = bColor ? 0 : 1;
			UMaterialEditingLibrary::ConnectMaterialProperty(Part, TEXT(""), bColor ? MP_EmissiveColor : MP_Opacity);
		}
		return SpellArtFinish(Material);
	}

	/** One end of a dimensional door (docs/design/abilities.md "Dimensional door"). */
	bool SpellArtDoor()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_Door"), BLEND_AlphaComposite, SpellFxData::DoorFolder);
		UTexture* Stand = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/Black.Black"));
		if (!Material || !Stand)
		{
			return false;
		}
		Material->bUseTranslucencyVertexFog = false;  // both pictures have their haze already
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("Door"), TEXT("/Plugin/LiveGas/Private/DoorLook.ush"), SpellArtDoorCode, CMOT_Float3, 0);
		SpellArtRay(Material, Custom);
		auto* Seen = SpellArtNode<UMaterialExpressionTextureObjectParameter>(Material, -900, -100);
		Seen->ParameterName = TEXT("Seen");
		Seen->Texture = Stand;
		Seen->AutoSetSampleType();
		SpellArtInput(Custom, TEXT("Seen"), Seen);
		auto* Marked = SpellArtNode<UMaterialExpressionSceneTexture>(Material, -900, 0);
		Marked->SceneTextureId = PPI_CustomStencil;
		SpellArtInput(Custom, TEXT("StencilHere"), Marked);
		SpellArtVector(Material, Custom, TEXT("BoxSize"), FLinearColor(4.8f, 4.8f, 4.8f));
		SpellArtVector(Material, Custom, TEXT("CamF"), FLinearColor(1.0f, 0.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("CamR"), FLinearColor(0.0f, 1.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("CamU"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtScalar(Material, Custom, TEXT("Radius"), 1.5f);
		SpellArtScalar(Material, Custom, TEXT("Open"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 0.17f);
		SpellArtScalar(Material, Custom, TEXT("Bright"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Ready"), 1.0f);
		const TPair<const TCHAR*, ECustomMaterialOutputType> Outs[] = {{TEXT("Behold"), CMOT_Float3}, {TEXT("Left"), CMOT_Float1}, {TEXT("UvR"), CMOT_Float2},
			{TEXT("UvG"), CMOT_Float2}, {TEXT("UvB"), CMOT_Float2}, {TEXT("Bent"), CMOT_Float1}, {TEXT("Dim"), CMOT_Float1}};
		for (const TPair<const TCHAR*, ECustomMaterialOutputType>& One : Outs)
		{
			FCustomOutput& Output = Custom->AdditionalOutputs.AddDefaulted_GetRef();
			Output.OutputName = One.Key;
			Output.OutputType = One.Value;
		}
		Custom->RebuildOutputs();
		// The edge's light through the inverse of the camera's exposure; both pictures are as bright as they are.
		auto* Unexposed = SpellArtNode<UMaterialExpressionEyeAdaptationInverse>(Material, 0, 0);
		if (!UMaterialEditingLibrary::ConnectMaterialExpressions(Custom, TEXT(""), Unexposed, TEXT("LightValue")) &&
			!UMaterialEditingLibrary::ConnectMaterialExpressions(Custom, TEXT(""), Unexposed, TEXT("LightValueInput")))
		{
			Unexposed->LightValueInput.Connect(0, Custom);
		}
		auto* Both = SpellArtNode<UMaterialExpressionCustom>(Material, 200, 100);
		Both->Description = TEXT("DoorOver");
		Both->OutputType = CMOT_Float4;
		Both->Code = TEXT("float left = Left * Bent;\nreturn float4(Glow.rgb + Behold.rgb + float3(SceneR.r, SceneG.g, SceneB.b) * (left * Dim), 1.0 - Left * (1.0 - Bent) * Dim);\n");
		Both->Inputs.Reset();
		SpellArtInput(Both, TEXT("Glow"), Unexposed);
		const TCHAR* const Names[] = {TEXT("SceneR"), TEXT("SceneG"), TEXT("SceneB")};
		for (int32 I = 0; I < 3; ++I)
		{
			auto* Scene = SpellArtNode<UMaterialExpressionSceneColor>(Material, -150, 300 + 120 * I);
			Scene->InputMode = EMaterialSceneAttributeInputMode::Coordinates;
			Scene->Input.Connect(3 + I, Custom);
			SpellArtInput(Both, Names[I], Scene);
		}
		const TPair<const TCHAR*, int32> Links[] = {{TEXT("Behold"), 1}, {TEXT("Left"), 2}, {TEXT("Bent"), 6}, {TEXT("Dim"), 7}};
		for (const TPair<const TCHAR*, int32>& Link : Links)
		{
			FCustomInput& In = Both->Inputs.AddDefaulted_GetRef();
			In.InputName = Link.Key;
			In.Input.Connect(Link.Value, Custom);
		}
		for (const bool bColor : {true, false})
		{
			auto* Part = SpellArtNode<UMaterialExpressionComponentMask>(Material, 450, bColor ? 50 : 200);
			Part->Input.Connect(0, Both);
			Part->R = Part->G = Part->B = bColor ? 1 : 0;
			Part->A = bColor ? 0 : 1;
			UMaterialEditingLibrary::ConnectMaterialProperty(Part, TEXT(""), bColor ? MP_EmissiveColor : MP_Opacity);
		}
		return SpellArtFinish(Material);
	}

	/** A shockwave: the air of its front that bends what is seen through it, and the earth it carries (docs/design/abilities.md "Shockwave"). */
	bool SpellArtSurge()
	{
		UVolumeTexture* Noise = SpellArtCycloneNoise(SpellFxData::SurgeFolder);
		UMaterial* Material = Noise ? SpellArtNew(TEXT("M_Surge"), BLEND_AlphaComposite, SpellFxData::SurgeFolder) : nullptr;
		if (!Material)
		{
			return false;
		}
		Material->bUseTranslucencyVertexFog = false;  // what is seen through it has its haze already
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("Surge"), TEXT("/Plugin/LiveGas/Private/SurgeLook.ush"), SpellArtSurgeCode, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		auto* Grain = SpellArtNode<UMaterialExpressionTextureObjectParameter>(Material, -900, -100);
		Grain->ParameterName = TEXT("Grain");
		Grain->Texture = Noise;
		Grain->SamplerType = SAMPLERTYPE_LinearColor;
		SpellArtInput(Custom, TEXT("Grain"), Grain);
		SpellArtVector(Material, Custom, TEXT("BoxSize"), FLinearColor(12.0f, 12.0f, 12.0f));
		SpellArtVector(Material, Custom, TEXT("Aim"), FLinearColor(1.0f, 0.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtVector(Material, Custom, TEXT("Dirt"), FLinearColor(0.30f, 0.235f, 0.165f));
		SpellArtScalar(Material, Custom, TEXT("Half"), 0.593f);
		SpellArtScalar(Material, Custom, TEXT("Front"), 4.0f);
		SpellArtScalar(Material, Custom, TEXT("Force"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Rush"), 3.0f);
		SpellArtScalar(Material, Custom, TEXT("Settle"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 0.3f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 60.0f);
		SpellArtBent(Material, Custom);
		return SpellArtFinish(Material);
	}

	/** A scan in Git (assets/textures/<File>.png), its numbers as they stand. */
	UTexture2D* SpellArtScan(const TCHAR* FileName, const TCHAR* Name, const TCHAR* Folder)
	{
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../assets/textures") / FileName + TEXT(".png"));
		TArray64<uint8> Bytes;
		FImage Image;
		if (!FFileHelper::LoadFileToArray(Bytes, *File) || !FImageUtils::DecompressImage(Bytes.GetData(), Bytes.Num(), Image))
		{
			UE_LOG(LogSpellArt, Error, TEXT("Could not read %s"), *File);
			return nullptr;
		}
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/%s"), Folder, Name));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, Name, RF_Public | RF_Standalone);
		Image.GammaSpace = EGammaSpace::Linear;  // heights; and what is a colour the shader turns into light itself
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(Image);
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_BC7;
		Texture->LODGroup = TEXTUREGROUP_World;
		Texture->AddressX = TA_Wrap;
		Texture->AddressY = TA_Wrap;
		Texture->PostEditChange();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Texture, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogSpellArt, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), Name);
		return bSaved ? Texture : nullptr;
	}

	void SpellArtTexture(UMaterial* Material, UMaterialExpressionCustom* Custom, const TCHAR* Name, UTexture* Texture, EMaterialSamplerType Kind = SAMPLERTYPE_LinearColor)
	{
		auto* Node = SpellArtNode<UMaterialExpressionTextureObjectParameter>(Material, -900, -100 * Custom->Inputs.Num() - 100);
		Node->ParameterName = Name;
		Node->Texture = Texture;
		Node->SamplerType = Kind;
		SpellArtInput(Custom, Name, Node);
	}

	/** One of the volcano's own models (ColonySim/VolcanoShards.h), as it is: Nanite, no solid shape (the sim has that). */
	bool SpellArtShards(const FString& Name, const colony::shards::Mesh& Shape, UMaterialInterface* Material, const TCHAR* Folder = LavaFxData::Folder)
	{
		UPackage* const Package = CreatePackage(*FString::Printf(TEXT("%s/%s"), Folder, *Name));
		UStaticMesh* const Mesh = NewObject<UStaticMesh>(Package, *Name, RF_Public | RF_Standalone);
		Mesh->InitResources();
		Mesh->SetLightingGuid();
		Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, TEXT("Rock"), TEXT("Rock")));
		Mesh->SetNumSourceModels(1);
		FStaticMeshSourceModel& Model = Mesh->GetSourceModel(0);
		Model.BuildSettings.bRecomputeNormals = false;
		Model.BuildSettings.bRecomputeTangents = false;
		Model.BuildSettings.bGenerateLightmapUVs = false;
		Model.BuildSettings.bRemoveDegenerates = true;
		FMeshDescription& Out = *Mesh->CreateMeshDescription(0);
		FStaticMeshAttributes Attributes(Out);
		Attributes.Register();
		const FPolygonGroupID Group = Out.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Rock");
		TMap<FIntVector, FVertexID> Welded;
		for (size_t I = 0; I + 2 < Shape.size(); I += 3)
		{
			TArray<FVertexInstanceID> Corners;
			TArray<FVertexID> Used;
			for (const size_t J : {I, I + 2, I + 1})  // Unreal's front is clockwise seen from outside
			{
				const colony::shards::Corner& From = Shape[J];
				const FVector3f At = FVector3f(From.at.x, From.at.y, From.at.z) * 100.0f;
				const FVector3f Normal(From.normal.x, From.normal.y, From.normal.z);
				const FIntVector Key(FMath::RoundToInt32(At.X * 200.0f), FMath::RoundToInt32(At.Y * 200.0f), FMath::RoundToInt32(At.Z * 200.0f));
				const FVertexID* Known = Welded.Find(Key);
				FVertexID Vertex;
				if (Known)
				{
					Vertex = *Known;
				}
				else
				{
					Vertex = Out.CreateVertex();
					Attributes.GetVertexPositions()[Vertex] = At;
					Welded.Add(Key, Vertex);
				}
				Used.AddUnique(Vertex);
				const FVertexInstanceID Corner = Out.CreateVertexInstance(Vertex);
				Attributes.GetVertexInstanceNormals()[Corner] = Normal;
				Attributes.GetVertexInstanceTangents()[Corner] = FVector3f::CrossProduct(Normal, FMath::Abs(Normal.Z) < 0.9f ? FVector3f::UpVector : FVector3f::ForwardVector).GetSafeNormal();
				Attributes.GetVertexInstanceBinormalSigns()[Corner] = 1.0f;
				Attributes.GetVertexInstanceColors()[Corner] = FVector4f(1.0f, 1.0f, 1.0f, 1.0f);
				Attributes.GetVertexInstanceUVs().Set(Corner, 0, FVector2f(From.at.x, From.at.y));
				Corners.Add(Corner);
			}
			if (Used.Num() == 3)
			{
				Out.CreateTriangle(Group, Corners);
			}
		}
		Mesh->CommitMeshDescription(0);
		FMeshNaniteSettings Nanite = Mesh->GetNaniteSettings();
		Nanite.bEnabled = true;
		Mesh->SetNaniteSettings(Nanite);
		Mesh->Build(true);
		Mesh->PostEditChange();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, Mesh, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
		UE_LOG(LogSpellArt, Display, TEXT("%s %s, %d triangles"), bSaved ? TEXT("Saved") : TEXT("FAILED to save"), *Name, static_cast<int32>(Shape.size() / 3));
		return bSaved;
	}

	/** Obsidian, lava rock and cinder on what stands and lies on a volcano (VolcanoRock.ush), and its models. */
	bool SpellArtVolcanoRock()
	{
		UTexture2DArray* Scan = LoadObject<UTexture2DArray>(nullptr, *FString::Printf(TEXT("%s.%s"), LavaFxData::RockScan, *FPackageName::GetShortName(FString(LavaFxData::RockScan))));
		if (!Scan)
		{
			UE_LOG(LogSpellArt, Error, TEXT("No %s: the art step terrain-materials makes it"), LavaFxData::RockScan);
			return false;
		}
		UMaterial* Material = SpellArtNew(TEXT("M_VolcanoRock"), BLEND_Opaque, LavaFxData::Folder);
		if (!Material)
		{
			return false;
		}
		Material->SetShadingModel(MSM_DefaultLit);
		Material->bTangentSpaceNormal = false;
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_InstancedStaticMeshes, bRecompile);
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_Nanite, bRecompile);
		UMaterialExpression* const Place = SpellArtNode<UMaterialExpressionWorldPosition>(Material, -1200, 0);
		UMaterialExpression* const Facing = SpellArtNode<UMaterialExpressionVertexNormalWS>(Material, -1200, 100);
		auto* Glass = SpellArtNode<UMaterialExpressionPerInstanceCustomData>(Material, -1200, 200);
		Glass->DataIndex = 0;
		Glass->ConstDefaultValue = 1.0f;  // a stack of obsidian says nothing
		const auto Node = [&](const TCHAR* Title, const TCHAR* Give, ECustomMaterialOutputType Type, int32 Y)
		{
			const FString Code = FString(TEXT(
				"#if PIXELSHADER\n"
				"float3 rockX = ddx(Place) / 100.0; float3 rockY = ddy(Place) / 100.0;\n"
				"#else\n"
				"float3 rockX = 0.0; float3 rockY = 0.0;\n"
				"#endif\n"
				"float3 facing = normalize(Facing);\n"
				"VrRock rock = VolcanoRock(Scan, ScanSampler, Place / 100.0, facing, rockX, rockY, Glass, 0.0);\n")) + Give;
			UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, TEXT("/Plugin/LiveGas/Private/VolcanoRock.ush"), *Code, Type, Y);
			SpellArtTexture(Material, Custom, TEXT("Scan"), Scan);
			SpellArtInput(Custom, TEXT("Place"), Place);
			SpellArtInput(Custom, TEXT("Facing"), Facing);
			SpellArtInput(Custom, TEXT("Glass"), Glass);
			return Custom;
		};
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RockHue"), TEXT("return rock.Hue;\n"), CMOT_Float3, 0), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RockRough"), TEXT("return rock.Rough;\n"), CMOT_Float1, 200), TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RockShine"), TEXT("return rock.Shine * (1.0 - 0.7 * rock.Hollow);\n"), CMOT_Float1, 400), TEXT(""), MP_Specular);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RockBump"), TEXT("return normalize(facing + rock.Bump);\n"), CMOT_Float3, 600), TEXT(""), MP_Normal);
		bool bDone = SpellArtFinish(Material);
		for (int32 I = 0; I < colony::shards::kObsidianModels; ++I)
		{
			bDone = SpellArtShards(FString::Printf(TEXT("%s_%d"), LavaFxData::ObsidianModel, I), colony::shards::obsidian(I), Material) && bDone;
		}
		for (int32 I = 0; I < colony::shards::kBoulderModels; ++I)
		{
			bDone = SpellArtShards(FString::Printf(TEXT("%s_%d"), LavaFxData::BoulderModel, I), colony::shards::boulder(I), Material) && bDone;
		}
		for (int32 I = 0; I < colony::shards::kSplinterModels; ++I)
		{
			bDone = SpellArtShards(FString::Printf(TEXT("%s_%d"), LavaFxData::SplinterModel, I), colony::shards::splinters(I), Material) && bDone;
		}
		return SpellArtShards(LavaFxData::HeapModel, colony::shards::heap(), Material) && bDone;
	}

	/** A box a meteor's fire or earth is marched through in (docs/design/abilities.md "Meteor"). */
	bool SpellArtMeteorBox(const TCHAR* Name, const TCHAR* Code, const TArray<TPair<const TCHAR*, FLinearColor>>& Vectors, const TArray<TPair<const TCHAR*, float>>& Scalars)
	{
		UMaterial* Material = SpellArtNew(Name, BLEND_AlphaComposite, SpellFxData::MeteorFolder);
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Name, TEXT("/Plugin/LiveGas/Private/MeteorLook.ush"), Code, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		for (const TPair<const TCHAR*, FLinearColor>& Vector : Vectors)
		{
			SpellArtVector(Material, Custom, Vector.Key, Vector.Value);
		}
		for (const TPair<const TCHAR*, float>& Scalar : Scalars)
		{
			SpellArtScalar(Material, Custom, Scalar.Key, Scalar.Value);
		}
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	/** The rock itself and all that breaks off it: scanned lava rock that turns with the stone, and what glows in its cracks (Heat). */
	bool SpellArtMeteorRock()
	{
		UTexture2DArray* Scan = LoadObject<UTexture2DArray>(nullptr, *FString::Printf(TEXT("%s.%s"), LavaFxData::RockScan, *FPackageName::GetShortName(FString(LavaFxData::RockScan))));
		if (!Scan)
		{
			UE_LOG(LogSpellArt, Error, TEXT("No %s: the art step terrain-materials makes it"), LavaFxData::RockScan);
			return false;
		}
		UMaterial* Material = SpellArtNew(TEXT("M_MeteorRock"), BLEND_Opaque, SpellFxData::MeteorFolder);
		if (!Material)
		{
			return false;
		}
		Material->SetShadingModel(MSM_DefaultLit);
		Material->bTangentSpaceNormal = false;
		bool bRecompile = false;
		UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_Nanite, bRecompile);
		// The stone's own place and facing: the pattern has to tumble with it.
		auto* Place = SpellArtNode<UMaterialExpressionTransformPosition>(Material, -1200, 0);
		Place->TransformSourceType = TRANSFORMPOSSOURCE_World;
		Place->TransformType = TRANSFORMPOSSOURCE_Local;
		Place->Input.Connect(0, SpellArtNode<UMaterialExpressionWorldPosition>(Material, -1500, 0));
		auto* Facing = SpellArtNode<UMaterialExpressionTransform>(Material, -1200, 150);
		Facing->TransformSourceType = TRANSFORMSOURCE_World;
		Facing->TransformType = TRANSFORM_Local;
		Facing->Input.Connect(0, SpellArtNode<UMaterialExpressionVertexNormalWS>(Material, -1500, 150));
		// How large this one is: a metre of the model as the world has it, so the grain is the same on a lump and on the whole rock.
		auto* Metre = SpellArtNode<UMaterialExpressionConstant3Vector>(Material, -1500, 300);
		Metre->Constant = FLinearColor(1.0f, 0.0f, 0.0f);
		auto* Wide = SpellArtNode<UMaterialExpressionTransform>(Material, -1200, 300);
		Wide->TransformSourceType = TRANSFORMSOURCE_Local;
		Wide->TransformType = TRANSFORM_World;
		Wide->Input.Connect(0, Metre);
		const auto Node = [&](const TCHAR* Title, const TCHAR* Give, ECustomMaterialOutputType Type, int32 Y)
		{
			const FString Code = FString(TEXT(
				"float3 place = Place / 100.0 * length(Wide);\n"
				"#if PIXELSHADER\n"
				"float3 rockX = ddx(place); float3 rockY = ddy(place);\n"
				"#else\n"
				"float3 rockX = 0.0; float3 rockY = 0.0;\n"
				"#endif\n"
				"float3 facing = normalize(Facing);\n"
				"VrRock rock = VolcanoRock(Scan, ScanSampler, place, facing, rockX, rockY, 0.0, 0.0);\n")) + Give;
			UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, TEXT("/Plugin/LiveGas/Private/VolcanoRock.ush"), *Code, Type, Y);
			SpellArtTexture(Material, Custom, TEXT("Scan"), Scan);
			SpellArtInput(Custom, TEXT("Place"), Place);
			SpellArtInput(Custom, TEXT("Facing"), Facing);
			SpellArtInput(Custom, TEXT("Wide"), Wide);
			return Custom;
		};
		// Burnt black on the way down.
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("MeteorHue"), TEXT("return rock.Hue * 0.55;\n"), CMOT_Float3, 0), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("MeteorRough"), TEXT("return rock.Rough;\n"), CMOT_Float1, 200), TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("MeteorShine"), TEXT("return rock.Shine * (1.0 - 0.7 * rock.Hollow);\n"), CMOT_Float1, 400), TEXT(""), MP_Specular);
		auto* Bump = SpellArtNode<UMaterialExpressionTransform>(Material, -100, 600);
		Bump->TransformSourceType = TRANSFORMSOURCE_Local;
		Bump->TransformType = TRANSFORM_World;
		Bump->Input.Connect(0, Node(TEXT("MeteorBump"), TEXT("return normalize(facing + rock.Bump);\n"), CMOT_Float3, 600));
		UMaterialEditingLibrary::ConnectMaterialProperty(Bump, TEXT(""), MP_Normal);
		UMaterialExpressionCustom* Glow = SpellArtIncluding(Material, TEXT("MeteorGlow"), TEXT("/Plugin/LiveGas/Private/MeteorLook.ush"), TEXT("return float4(MeteorGlow(Place / 50.0, Heat) * Bright, 0.0);\n"), CMOT_Float4, 900);
		SpellArtInput(Glow, TEXT("Place"), Place);
		SpellArtScalar(Material, Glow, TEXT("Heat"), 1.0f);
		SpellArtScalar(Material, Glow, TEXT("Bright"), 2.2f);
		SpellArtOut(Material, Glow, false);
		bool bDone = SpellArtFinish(Material);
		static_assert(SpellFxData::MeteorStoneModels <= colony::shards::kBoulderModels);
		for (int32 I = 0; I < SpellFxData::MeteorStoneModels; ++I)
		{
			bDone = SpellArtShards(FString::Printf(TEXT("%s_%d"), SpellFxData::MeteorStoneModel, I), colony::shards::boulder(I, 0.5f, 40), Material, SpellFxData::MeteorFolder) && bDone;
		}
		return bDone;
	}

	/** The ground a meteor broke up (UMeteorSubsystem::ShowGround says what its corners carry): the terrain's own scanned mud and gravel, burnt, baked and
	 * melted, and what still glows of it. */
	bool SpellArtMeteorGround()
	{
		const auto Scan = [](const TCHAR* Name) { return LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Rim3D/Generated/Terrain/%s.%s"), Name, Name), nullptr, LOAD_NoWarn | LOAD_Quiet); };
		UTexture2D* MudC = Scan(TEXT("T_mud_color"));
		UTexture2D* MudN = Scan(TEXT("T_mud_normal"));
		if (!MudC || !MudN)
		{
			MudC = Scan(TEXT("T_gravel_color"));
			MudN = Scan(TEXT("T_gravel_normal"));
		}
		if (!MudC || !MudN)
		{
			UE_LOG(LogSpellArt, Error, TEXT("No terrain textures: the art step terrain-materials makes them"));
			return false;
		}
		UMaterial* Material = SpellArtNew(TEXT("M_MeteorGround"), BLEND_Opaque, SpellFxData::MeteorFolder);
		if (!Material)
		{
			return false;
		}
		Material->SetShadingModel(MSM_DefaultLit);
		Material->bTangentSpaceNormal = false;
		auto* Place = SpellArtNode<UMaterialExpressionTransformPosition>(Material, -1200, 0);
		Place->TransformSourceType = TRANSFORMPOSSOURCE_World;
		Place->TransformType = TRANSFORMPOSSOURCE_Local;
		Place->Input.Connect(0, SpellArtNode<UMaterialExpressionWorldPosition>(Material, -1500, 0));
		auto* Facing = SpellArtNode<UMaterialExpressionVertexNormalWS>(Material, -1200, 150);
		UMaterialExpressionTextureCoordinate* Corner[3] = {};
		for (int32 I = 0; I < 3; ++I)
		{
			Corner[I] = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -1200, 300 + 100 * I);
			Corner[I]->CoordinateIndex = I;
		}
		const auto Node = [&](const TCHAR* Title, const TCHAR* Give, ECustomMaterialOutputType Type, int32 Y, bool bColor, bool bBump)
		{
			const FString Code = FString(TEXT(
				"float3 place = Place / 100.0;\n"
				"float3 facing = normalize(Facing);\n"
				"#if PIXELSHADER\n"
				"float3 placeX = ddx(place); float3 placeY = ddy(place);\n"
				"#else\n"
				"float3 placeX = 0.0; float3 placeY = 0.0;\n"
				"#endif\n"
				// From the side that faces it most: no stretched soil on a clod.
				"float3 turned = abs(facing);\n"
				"bool top = turned.z * 1.25 > max(turned.x, turned.y); bool front = turned.x > turned.y;\n"
				"float2 at = (top ? place.xy : (front ? place.yz : place.xz)) / 2.2;\n"
				"float2 atX = (top ? placeX.xy : (front ? placeX.yz : placeX.xz)) / 2.2; float2 atY = (top ? placeY.xy : (front ? placeY.yz : placeY.xz)) / 2.2;\n")) + Give;
			UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, TEXT("/Plugin/LiveGas/Private/MeteorLook.ush"), *Code, Type, Y);
			SpellArtInput(Custom, TEXT("Place"), Place);
			SpellArtInput(Custom, TEXT("Facing"), Facing);
			SpellArtInput(Custom, TEXT("Burnt"), Corner[0]);
			SpellArtInput(Custom, TEXT("Hot"), Corner[1]);
			SpellArtInput(Custom, TEXT("Deep"), Corner[2]);
			if (bColor)
			{
				SpellArtTexture(Material, Custom, TEXT("MudC"), MudC, SAMPLERTYPE_Color);
			}
			if (bBump)
			{
				SpellArtTexture(Material, Custom, TEXT("MudN"), MudN, SAMPLERTYPE_Normal);
			}
			return Custom;
		};
		// Close up the same picture once more, turned and six times smaller, as the terrain does it (clean-shade.md).
		UMaterialExpressionCustom* Hue = Node(TEXT("MeteorGroundHue"), TEXT(
			"const float3 lumaOf = float3(0.2126, 0.7152, 0.0722);\n"
			"float mean = max(dot(MudC.SampleLevel(MudCSampler, at, 20.0).rgb, lumaOf), 0.01);\n"
			"float3 scan = MudC.SampleGrad(MudCSampler, at, atX, atY).rgb;\n"
			"float2 near1 = float2(0.7986 * at.x - 0.6018 * at.y, 0.6018 * at.x + 0.7986 * at.y) * 5.7;\n"
			"scan *= 0.6 + 0.4 * dot(MudC.SampleGrad(MudCSampler, near1, atX * 5.7, atY * 5.7).rgb, lumaOf) / mean;\n"
			"return MeteorSoil(scan, mean, place, facing, Burnt.x, Burnt.y, Deep.x, Dirt, Black);\n"), CMOT_Float3, 0, true, false);
		SpellArtVector(Material, Hue, TEXT("Dirt"), FLinearColor(0.20f, 0.145f, 0.10f));
		SpellArtScalar(Material, Hue, TEXT("Black"), 1.0f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Hue, TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("MeteorGroundRough"), TEXT("return lerp(0.93, 0.62, Burnt.y * (0.4 + 0.6 * LgLump(place * 7.0)));\n"), CMOT_Float1, 200, false, false), TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("MeteorGroundShine"), TEXT("return 0.35 * (1.0 - 0.8 * Deep.x);\n"), CMOT_Float1, 400, false, false), TEXT(""), MP_Specular);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("MeteorGroundBump"), TEXT(
			"float2 near1 = float2(0.7986 * at.x - 0.6018 * at.y, 0.6018 * at.x + 0.7986 * at.y) * 5.7;\n"
			"float2 b = MudN.SampleGrad(MudNSampler, at, atX, atY).xy * 2.0 - 1.0;\n"
			"float2 c = MudN.SampleGrad(MudNSampler, near1, atX * 5.7, atY * 5.7).xy * 2.0 - 1.0;\n"
			"b += 0.6 * float2(0.7986 * c.x + 0.6018 * c.y, -0.6018 * c.x + 0.7986 * c.y);\n"
			"return normalize(facing + (top ? float3(b, 0.0) : (front ? float3(0.0, b) : float3(b.x, 0.0, b.y))));\n"), CMOT_Float3, 600, false, true), TEXT(""), MP_Normal);
		UMaterialExpressionCustom* Glow = Node(TEXT("MeteorGroundGlow"), TEXT("return float4(MeteorEmbers(place, Hot.x, Hot.y, Since) * Bright, 0.0);\n"), CMOT_Float4, 900, false, false);
		SpellArtScalar(Material, Glow, TEXT("Since"), 1000.0f);
		SpellArtScalar(Material, Glow, TEXT("Bright"), 3.2f);
		SpellArtOut(Material, Glow, false);
		return SpellArtFinish(Material);
	}

	bool SpellArtMeteor()
	{
		const bool bTrail = SpellArtMeteorBox(TEXT("M_MeteorTrail"), SpellArtMeteorTrailCode,
			{{TEXT("BoxAt"), FLinearColor(-50.0f, 0.0f, 0.0f)}, {TEXT("BoxSize"), FLinearColor(105.0f, 20.0f, 20.0f)}, {TEXT("Up"), FLinearColor(-0.85f, 0.0f, 0.53f)}, {TEXT("Wind"), FLinearColor(0.5f, 0.5f, 0.0f)}},
			{{TEXT("Pace"), 311.0f}, {TEXT("Size"), 1.2f}, {TEXT("Track"), 100.0f}, {TEXT("Since"), 0.0f}, {TEXT("Thin"), 1.0f}, {TEXT("Seed"), 0.3f}, {TEXT("Bright"), 3.2f}, {TEXT("Steps"), 48.0f}});
		const bool bEarth = SpellArtMeteorBox(TEXT("M_MeteorEarth"), SpellArtMeteorEarthCode,
			{{TEXT("BoxAt"), FLinearColor(0.0f, 0.0f, 10.0f)}, {TEXT("BoxSize"), FLinearColor(40.0f, 40.0f, 24.0f)}, {TEXT("Lean"), FLinearColor(0.3f, 0.0f, 0.0f)}, {TEXT("Dirt"), FLinearColor(0.20f, 0.145f, 0.10f)}, {TEXT("FireLight"), FLinearColor(0.0f, 0.0f, 0.0f)}},
			{{TEXT("Since"), 0.8f}, {TEXT("Room"), 4.4f}, {TEXT("Water"), 0.0f}, {TEXT("Seed"), 0.3f}, {TEXT("Steps"), 72.0f}});
		const bool bPall = SpellArtMeteorBox(TEXT("M_MeteorPall"), SpellArtMeteorPallCode,
			{{TEXT("BoxAt"), FLinearColor(0.0f, 0.0f, 20.0f)}, {TEXT("BoxSize"), FLinearColor(60.0f, 60.0f, 41.0f)}, {TEXT("Wind"), FLinearColor(0.8f, 0.2f, 0.0f)}, {TEXT("Dirt"), FLinearColor(0.20f, 0.145f, 0.10f)}},
			{{TEXT("Since"), 6.0f}, {TEXT("Reach"), 11.6f}, {TEXT("Water"), 0.0f}, {TEXT("Seed"), 0.3f}, {TEXT("Steps"), 56.0f}});
		const bool bGround = SpellArtMeteorGround();
		return SpellArtMeteorRock() && bTrail && bEarth && bPall && bGround;
	}

	/** The block of noise as an input of a node. */
	void SpellArtGrain(UMaterial* Material, UMaterialExpressionCustom* Custom, UVolumeTexture* Noise)
	{
		auto* Grain = SpellArtNode<UMaterialExpressionTextureObjectParameter>(Material, -900, -100);
		Grain->ParameterName = TEXT("Grain");
		Grain->Texture = Noise;
		Grain->SamplerType = SAMPLERTYPE_LinearColor;
		SpellArtInput(Custom, TEXT("Grain"), Grain);
	}

	/** Where a blizzard's wind gets to: everywhere, until the game sets its own small picture (UBlizzardSubsystem). */
	void SpellArtOpenEverywhere(UMaterial* Material, UMaterialExpressionCustom* Custom)
	{
		SpellArtTexture(Material, Custom, TEXT("Open"), LoadObject<UTexture2D>(nullptr, TEXT("/Game/Rim3D/Generated/Blizzard/T_BlizzardOpen.T_BlizzardOpen")));
		SpellArtVector(Material, Custom, TEXT("OpenAt"), FLinearColor(6.5f, 6.5f, 1.0f / 13.0f));
	}

	/** The white dot that stands for "everywhere": linear, as the picture the game puts in its place. */
	bool SpellArtWhiteDot()
	{
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/T_BlizzardOpen"), SpellFxData::BlizzardFolder));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, TEXT("T_BlizzardOpen"), RF_Public | RF_Standalone);
		TArray<uint8> White;
		White.Init(255, 4 * 4 * 4);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(4, 4, 1, 1, TSF_BGRA8, White.GetData());
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_VectorDisplacementmap;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->NeverStream = true;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->PostEditChange();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Texture, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args);
	}

	/** The rime under a blizzard: a decal, so that it lies on the ground and on all that stands there. */
	bool SpellArtBlizzardGround(UVolumeTexture* Noise)
	{
		UTexture2D* Scan = SpellArtScan(TEXT("snow_crust"), TEXT("T_SnowCrust"), SpellFxData::BlizzardFolder);
		UMaterial* Material = Scan ? SpellArtNew(TEXT("M_BlizzardGround"), BLEND_Translucent, SpellFxData::BlizzardFolder) : nullptr;
		if (!Material)
		{
			return false;
		}
		Material->MaterialDomain = MD_DeferredDecal;
		Material->DecalBlendMode = DBM_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		Material->bTangentSpaceNormal = false;
		auto* Place = SpellArtNode<UMaterialExpressionWorldPosition>(Material, -1200, 0);
		auto* Look = SpellArtNode<UMaterialExpressionCameraVectorWS>(Material, -1200, 100);
		const auto Node = [&](const TCHAR* Title, const TCHAR* Give, ECustomMaterialOutputType Type, int32 Y)
		{
			// The way a face looks comes out of the depth behind the decal: only a hint, so its steps at an outline do no harm.
			const FString Code = FString(TEXT(
				"float3 p = (Place - Middle) / 100.0;\n"
				"#if PIXELSHADER\n"
				"float3 pX = ddx(p); float3 pY = ddy(p);\n"
				"#else\n"
				"float3 pX = float3(0.01, 0.0, 0.0); float3 pY = float3(0.0, 0.01, 0.0);\n"
				"#endif\n"
				"float3 facing = normalize(cross(pX, pY) + float3(0.0, 0.0, 1.0e-9));\n"
				"facing *= dot(facing, normalize(Look)) < 0.0 ? -1.0 : 1.0;\n"
				"float open1 = Open.SampleLevel(OpenSampler, (p.xy + OpenAt.xy) * OpenAt.z, 0.0).x;\n"
				"float amount = BlGroundRime(Grain, GrainSampler, p, Radius, Rime, Seed) * smoothstep(0.25, 0.75, open1) * smoothstep(-0.35, 0.05, facing.z);\n"
				"float drift = BlDrift(Grain, GrainSampler, p, Radius, Seed);\n"
				"float2 at = p.xy / 1.7; float2 atX = clamp(pX.xy, -0.3, 0.3) / 1.7; float2 atY = clamp(pY.xy, -0.3, 0.3) / 1.7;\n"
				"float4 scan = Scan.SampleGrad(ScanSampler, at, atX, atY);\n")) + Give;
			UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, TEXT("/Plugin/LiveGas/Private/BlizzardLook.ush"), *Code, Type, Y);
			SpellArtGrain(Material, Custom, Noise);
			SpellArtOpenEverywhere(Material, Custom);
			SpellArtTexture(Material, Custom, TEXT("Scan"), Scan);
			SpellArtInput(Custom, TEXT("Place"), Place);
			SpellArtInput(Custom, TEXT("Look"), Look);
			SpellArtVector(Material, Custom, TEXT("Middle"), FLinearColor(0.0f, 0.0f, 0.0f));
			SpellArtScalar(Material, Custom, TEXT("Radius"), 5.0f);
			SpellArtScalar(Material, Custom, TEXT("Rime"), 1.0f);
			SpellArtScalar(Material, Custom, TEXT("Seed"), 0.3f);
			return Custom;
		};
		// The scan: its colour over its own mean, halved, and its height (tools/blizzard/scan.py).
		UMaterialExpressionCustom* Body = Node(TEXT("RimeBody"), TEXT("return BlRime(Grain, GrainSampler, p, facing, amount, drift, scan.xyz * 2.0);\n"), CMOT_Float4, 0);
		for (const bool bColor : {true, false})
		{
			auto* Mask = SpellArtNode<UMaterialExpressionComponentMask>(Material, -150, bColor ? 0 : 100);
			Mask->Input.Connect(0, Body);
			Mask->R = Mask->G = Mask->B = bColor ? 1 : 0;
			Mask->A = bColor ? 0 : 1;
			UMaterialEditingLibrary::ConnectMaterialProperty(Mask, TEXT(""), bColor ? MP_BaseColor : MP_Opacity);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RimeBump"), TEXT(
			"const float e = 0.012;\n"
			"float h0 = BlRimeHigh(Grain, GrainSampler, p, facing, amount, drift, scan.w);\n"
			"float hx = BlRimeHigh(Grain, GrainSampler, p + float3(e, 0.0, 0.0), facing, amount, drift, Scan.SampleGrad(ScanSampler, at + float2(e / 1.7, 0.0), atX, atY).w);\n"
			"float hy = BlRimeHigh(Grain, GrainSampler, p + float3(0.0, e, 0.0), facing, amount, drift, Scan.SampleGrad(ScanSampler, at + float2(0.0, e / 1.7), atX, atY).w);\n"
			"return normalize(facing - float3(clamp((hx - h0) / e, -1.2, 1.2), clamp((hy - h0) / e, -1.2, 1.2), 0.0) * saturate(facing.z));\n"), CMOT_Float3, 300), TEXT(""), MP_Normal);
		// Loose snow is dull, what is only glazed shines.
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RimeRough"), TEXT(
			"return lerp(0.22, 0.86, smoothstep(0.02, 0.30, BlRimeGrown(Grain, GrainSampler, p, facing, amount, drift)));\n"), CMOT_Float1, 600), TEXT(""), MP_Roughness);
		return SpellArtFinish(Material);
	}

	/** A blizzard: its cloud, its snow, and the rime it leaves (docs/design/abilities.md "Blizzard"). */
	bool SpellArtBlizzard()
	{
		UVolumeTexture* Noise = SpellArtCycloneNoise(SpellFxData::BlizzardFolder);
		UMaterial* Material = Noise && SpellArtWhiteDot() ? SpellArtNew(TEXT("M_BlizzardLook"), BLEND_AlphaComposite, SpellFxData::BlizzardFolder) : nullptr;
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("Blizzard"), TEXT("/Plugin/LiveGas/Private/BlizzardLook.ush"), SpellArtBlizzardCode, CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		SpellArtGrain(Material, Custom, Noise);
		SpellArtOpenEverywhere(Material, Custom);
		SpellArtVector(Material, Custom, TEXT("BoxAt"), FLinearColor(0.0f, 0.0f, 5.5f));
		SpellArtVector(Material, Custom, TEXT("BoxSize"), FLinearColor(17.6f, 17.6f, 12.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtScalar(Material, Custom, TEXT("Radius"), 5.0f);
		SpellArtScalar(Material, Custom, TEXT("High"), 7.0f);
		SpellArtScalar(Material, Custom, TEXT("Strong"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Gather"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Rime"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 0.3f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 40.0f);
		SpellArtOut(Material, Custom, true);
		const bool bStorm = SpellArtFinish(Material);
		return SpellArtBlizzardGround(Noise) && bStorm;
	}

	// A crushing wave (WaveLook.ush). Its places are metres from the corner of the sim's square, z above the sea.
	#define SPELL_ART_WAVE "WvWater, WvWaterSampler, WvAir, WvAirSampler, "
	#define SPELL_ART_WAVE_SHAPE "float4(Shape.xyz, 1.0 / 72.0)"  // wave::kSide

	/** The two pictures it is made of, blank till UWaveSubsystem gives its own, and what the wave is like. */
	void SpellArtWaveInputs(UMaterial* Material, UMaterialExpressionCustom* Custom, UTexture* Blank)
	{
		SpellArtTexture(Material, Custom, TEXT("WvWater"), Blank);
		SpellArtTexture(Material, Custom, TEXT("WvAir"), Blank);
		SpellArtVector(Material, Custom, TEXT("Shape"), FLinearColor(3.0f, 11.0f, 36.0f));
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Seed"), 0.3f);
	}

	/** Nothing anywhere: four dots of zero, linear. */
	UTexture2D* SpellArtWaveBlank()
	{
		UPackage* Package = CreatePackage(*FString::Printf(TEXT("%s/T_WaveBlank"), SpellFxData::WaveFolder));
		UTexture2D* Texture = NewObject<UTexture2D>(Package, TEXT("T_WaveBlank"), RF_Public | RF_Standalone);
		TArray<uint8> None;
		None.Init(0, 4 * 4 * 4);
		Texture->PreEditChange(nullptr);
		Texture->Source.Init(4, 4, 1, 1, TSF_BGRA8, None.GetData());
		Texture->SRGB = false;
		Texture->CompressionSettings = TC_VectorDisplacementmap;
		Texture->MipGenSettings = TMGS_NoMipmaps;
		Texture->NeverStream = true;
		Texture->AddressX = TA_Clamp;
		Texture->AddressY = TA_Clamp;
		Texture->PostEditChange();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		return UPackage::SavePackage(Package, Texture, *FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension()), Args) ? Texture : nullptr;
	}

	/** The water: the engine's own water shading on a mesh whose dots stand where WvPoint says. What takes many looks at the pictures is
	 *  worked out for the mesh's dots, an eighth of a metre apart, and only the bumps and the foam for each dot of the screen. */
	bool SpellArtWaveWater(UVolumeTexture* Noise, UTexture* Blank)
	{
		UMaterial* Material = SpellArtNew(TEXT("M_WaveWater"), BLEND_Masked, SpellFxData::WaveFolder);
		if (!Material)
		{
			return false;
		}
		Material->SetShadingModel(MSM_SingleLayerWater);
		Material->TwoSided = true;  // the lip is seen from below
		Material->bTangentSpaceNormal = false;
		Material->OpacityMaskClipValue = 0.5f;
		Material->NumCustomizedUVs = 4;
		auto* Place = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -1200, 0);
		const auto Node = [&](const TCHAR* Title, const TCHAR* Code, ECustomMaterialOutputType Type, int32 Y)
		{
			UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, TEXT("/Plugin/LiveGas/Private/WaveLook.ush"), Code, Type, Y);
			SpellArtInput(Custom, TEXT("Place"), Place);
			SpellArtGrain(Material, Custom, Noise);
			SpellArtWaveInputs(Material, Custom, Blank);
			return Custom;
		};
		UMaterialExpressionCustom* Stands = Node(TEXT("WaveStands"), TEXT(
			"float2 at = Place * Shape.z; float2 up;\n"
			"float3 p = WvPoint(" SPELL_ART_WAVE "Grain, GrainSampler, at, " SPELL_ART_WAVE_SHAPE ", Clock, Seed, up);\n"
			"return (p - float3(at, Base)) * 100.0;\n"), CMOT_Float3, 0);
		SpellArtScalar(Material, Stands, TEXT("Base"), 0.0f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Stands, TEXT(""), MP_WorldPositionOffset);
		// From dot to dot of the mesh: which way it looks, how far the crest leans, how high up the wave it is.
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("WaveLooks"), TEXT(
			"return WvNormal(" SPELL_ART_WAVE "Grain, GrainSampler, Place * Shape.z, " SPELL_ART_WAVE_SHAPE ", Clock, Seed).xy;\n"), CMOT_Float2, 300), TEXT(""), MP_CustomizedUVs1);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("WaveLooksUp"), TEXT(
			"float2 up; WvPoint(" SPELL_ART_WAVE "Grain, GrainSampler, Place * Shape.z, " SPELL_ART_WAVE_SHAPE ", Clock, Seed, up);\n"
			"return float2(WvNormal(" SPELL_ART_WAVE "Grain, GrainSampler, Place * Shape.z, " SPELL_ART_WAVE_SHAPE ", Clock, Seed).z, up.x);\n"), CMOT_Float2, 400), TEXT(""), MP_CustomizedUVs2);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("WaveUp"), TEXT(
			"float2 up; WvPoint(" SPELL_ART_WAVE "Grain, GrainSampler, Place * Shape.z, " SPELL_ART_WAVE_SHAPE ", Clock, Seed, up);\n"
			"return float2(up.y, 0.0);\n"), CMOT_Float2, 500), TEXT(""), MP_CustomizedUVs3);
		UMaterialExpressionTextureCoordinate* Given[3] = {};
		for (int32 I = 0; I < 3; ++I)
		{
			Given[I] = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -1200, 500 + 80 * I);
			Given[I]->CoordinateIndex = I + 1;
		}
		auto* Side = SpellArtNode<UMaterialExpressionTwoSidedSign>(Material, -1200, 800);
		const auto Seen = [&](const TCHAR* Title, const TCHAR* Give, ECustomMaterialOutputType Type, int32 Y)
		{
			const FString Code = FString(TEXT(
				"float2 at = Place * Shape.z;\n"
				"#if PIXELSHADER\n"
				"float fine = clamp(length(fwidth(at)) * 0.7, 0.0005, 0.5);\n"
				"#else\n"
				"float fine = 0.01;\n"
				"#endif\n"
				"float4 skin;\n"
				"float3 n = WvSkin(" SPELL_ART_WAVE "Grain, GrainSampler, at, normalize(float3(GivenA.xy, GivenB.x + 0.0001)), float2(GivenB.y, GivenC.x), " SPELL_ART_WAVE_SHAPE ", Clock, Seed, fine, skin);\n")) + Give;
			UMaterialExpressionCustom* Custom = Node(Title, *Code, Type, Y);
			SpellArtInput(Custom, TEXT("GivenA"), Given[0]);
			SpellArtInput(Custom, TEXT("GivenB"), Given[1]);
			SpellArtInput(Custom, TEXT("GivenC"), Given[2]);
			SpellArtInput(Custom, TEXT("Side"), Side);
			return Custom;
		};
		UMaterialEditingLibrary::ConnectMaterialProperty(Seen(TEXT("WaveBumps"), TEXT("return n * (Side < 0.0 ? -1.0 : 1.0);\n"), CMOT_Float3, 700), TEXT(""), MP_Normal);
		UMaterialExpressionCustom* Skin = Seen(TEXT("WaveSkin"), TEXT("return skin;\n"), CMOT_Float4, 900);  // foam, roughness, light through it, depth
		const auto Of = [&](UMaterialExpression* From, const TCHAR* Title, const TCHAR* Code, ECustomMaterialOutputType Type, int32 Y)
		{
			auto* Custom = SpellArtNode<UMaterialExpressionCustom>(Material, -100, Y);
			Custom->Description = Title;
			Custom->OutputType = Type;
			Custom->Code = Code;
			Custom->Inputs.Reset();
			SpellArtInput(Custom, TEXT("Skin"), From);
			return Custom;
		};
		UMaterialEditingLibrary::ConnectMaterialProperty(Of(Skin, TEXT("WaveFoamHue"), TEXT("return float3(0.80, 0.83, 0.84) * (0.82 + 0.18 * Skin.x);\n"), CMOT_Float3, 900), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Of(Skin, TEXT("WaveFoam"), TEXT("return Skin.x * 0.96;\n"), CMOT_Float1, 960), TEXT(""), MP_Opacity);
		UMaterialEditingLibrary::ConnectMaterialProperty(Of(Skin, TEXT("WaveRough"), TEXT("return Skin.y;\n"), CMOT_Float1, 1020), TEXT(""), MP_Roughness);
		UMaterialEditingLibrary::ConnectMaterialProperty(Of(Skin, TEXT("WaveIsThere"), TEXT("return Skin.w > 0.006 ? 1.0 : 0.0;\n"), CMOT_Float1, 1080), TEXT(""), MP_OpacityMask);
		// How it takes and scatters light, a metre (tools/wave/look.cpp has the same); Unreal counts in centimetres. High up in the wave, where
		// it is thin, more comes back out of it.
		auto* Water = SpellArtNode<UMaterialExpressionSingleLayerWaterMaterialOutput>(Material, 300, 1200);
		Water->ScatteringCoefficients.Connect(0, Of(Skin, TEXT("WaveScatters"), TEXT("return float3(0.085, 0.165, 0.155) * (1.0 + 2.2 * Skin.z) * 0.01;\n"), CMOT_Float3, 1200));
		Water->AbsorptionCoefficients.Connect(0, Of(Skin, TEXT("WaveTakes"), TEXT("return float3(0.95, 0.30, 0.34) * (1.0 - 0.35 * Skin.z) * 0.01;\n"), CMOT_Float3, 1300));
		auto* Ahead = SpellArtNode<UMaterialExpressionConstant>(Material, 100, 1400);
		Ahead->R = 0.35f;
		Water->PhaseG.Connect(0, Ahead);
		auto* Behind = SpellArtNode<UMaterialExpressionConstant>(Material, 100, 1460);
		Behind->R = 1.0f;
		Water->ColorScaleBehindWater.Connect(0, Behind);
		return SpellArtFinish(Material);
	}

	/** The mist off its crest and where it strikes something: the cube is BoxSize metres, its middle at BoxAt from the square's corner. */
	bool SpellArtWaveSpray(UVolumeTexture* Noise, UTexture* Blank)
	{
		UMaterial* Material = SpellArtNew(TEXT("M_WaveSpray"), BLEND_AlphaComposite, SpellFxData::WaveFolder);
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("WaveSpray"), TEXT("/Plugin/LiveGas/Private/WaveLook.ush"), TEXT(
			"if (Side > 0.0) { return float4(0.0, 0.0, 0.0, 0.0); }\n"
			"float3 eye = BoxAt + Eye / 100.0 * BoxSize;\n"
			"float3 way = BoxAt + Out / 100.0 * BoxSize - eye;\n"
			"float far1 = max(length(way), 0.0001); float stop = far1 * Behind / max(Depth, 1.0);\n"
			"float jitter = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy + 5.588238 * float(View.StateFrameIndexMod8), float2(0.06711056, 0.00583715))));\n"
			"return WvSpray(" SPELL_ART_WAVE "Grain, GrainSampler, eye, way / far1, stop, BoxAt - BoxSize * 0.5, BoxAt + BoxSize * 0.5, " SPELL_ART_WAVE_SHAPE ", Clock, Seed, Steps, jitter, normalize(Sun), SunLight, SkyLight);\n"),
			CMOT_Float4, 0);
		SpellArtRay(Material, Custom);
		SpellArtGrain(Material, Custom, Noise);
		SpellArtWaveInputs(Material, Custom, Blank);
		SpellArtVector(Material, Custom, TEXT("BoxAt"), FLinearColor(18.0f, 18.0f, 3.0f));
		SpellArtVector(Material, Custom, TEXT("BoxSize"), FLinearColor(35.0f, 35.0f, 8.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtScalar(Material, Custom, TEXT("Steps"), 40.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	/** Drops torn off it: white with the air in them, wet, each a little lumpy. */
	bool SpellArtWaveDrop(UVolumeTexture* Noise)
	{
		UMaterial* Material = SpellArtNew(TEXT("M_WaveDrop"), BLEND_Opaque, SpellFxData::WaveFolder);
		if (!Material)
		{
			return false;
		}
		Material->SetShadingModel(MSM_DefaultLit);
		Material->bUsedWithInstancedStaticMeshes = true;
		Material->bTangentSpaceNormal = false;
		auto* Place = SpellArtNode<UMaterialExpressionWorldPosition>(Material, -1200, 0);
		auto* Out = SpellArtNode<UMaterialExpressionVertexNormalWS>(Material, -1200, 100);
		const auto Node = [&](const TCHAR* Title, const TCHAR* Code, ECustomMaterialOutputType Type, int32 Y)
		{
			UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, TEXT("/Plugin/LiveGas/Private/CycloneLook.ush"), Code, Type, Y);
			SpellArtInput(Custom, TEXT("Place"), Place);
			SpellArtInput(Custom, TEXT("Out"), Out);
			SpellArtGrain(Material, Custom, Noise);
			return Custom;
		};
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("DropHue"), TEXT(
			"float2 g = Grain.SampleLevel(GrainSampler, Place * 0.03, 0.0).xy; return lerp(float3(0.30, 0.42, 0.44), float3(0.80, 0.86, 0.87), smoothstep(0.35, 0.75, g.x));\n"), CMOT_Float3, 0), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("DropBumps"), TEXT(
			"float2 g = Grain.SampleLevel(GrainSampler, Place * 0.05, 0.0).xy - 0.5; float2 h = Grain.SampleLevel(GrainSampler, Place * 0.05 + 0.31, 0.0).xy - 0.5;\n"
			"return normalize(normalize(Out) + float3(g, h.x) * 0.9);\n"), CMOT_Float3, 200), TEXT(""), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("DropRough"), TEXT(
			"return lerp(0.08, 0.35, Grain.SampleLevel(GrainSampler, Place * 0.04, 0.0).y);\n"), CMOT_Float1, 400), TEXT(""), MP_Roughness);
		return SpellArtFinish(Material);
	}

	/** The ground it leaves wet: a decal over the sim's square, dark and shining, dry again in patches as after rain. */
	bool SpellArtWaveWet(UVolumeTexture* Noise, UTexture* Blank)
	{
		UMaterial* Material = SpellArtNew(TEXT("M_WaveWet"), BLEND_Translucent, SpellFxData::WaveFolder);
		if (!Material)
		{
			return false;
		}
		Material->MaterialDomain = MD_DeferredDecal;
		Material->DecalBlendMode = DBM_Translucent;
		Material->SetShadingModel(MSM_DefaultLit);
		auto* Place = SpellArtNode<UMaterialExpressionWorldPosition>(Material, -1200, 0);
		const auto Node = [&](const TCHAR* Title, const TCHAR* Give, ECustomMaterialOutputType Type, int32 Y)
		{
			// The picture: how wet, and how high the ground is, a dot to a cell of the map.
			const FString Code = FString(TEXT(
				"float3 p = (Place - Corner) / 100.0;\n"
				"float2 wet = Wets.SampleLevel(WetsSampler, p.xy / Wide, 0.0).xy;\n"
				"float2 a = Grain.SampleLevel(GrainSampler, float3(p.xy * 0.11, 0.3), 0.0).xy;\n"
				"float2 b = Grain.SampleLevel(GrainSampler, float3(p.xy * 0.43, 0.7), 0.0).xy;\n"
				"float2 c = Grain.SampleLevel(GrainSampler, float3(p.xy * 1.9, 0.1), 0.0).xy;\n"
				"float lumps = a.x * 0.5 + b.x * 0.32 + c.x * 0.18;\n"
				// As it dries the wet draws back into patches; up walls it went a little unevenly.
				"float much = smoothstep(0.0, 0.22, wet.x - (1.0 - lumps) * 0.62) * (1.0 - smoothstep(1.2 + 1.6 * b.y, 1.7 + 1.6 * b.y, p.z - wet.y));\n"
				"float pool = much * smoothstep(0.50, 0.68, a.x * 0.6 + b.y * 0.4) * smoothstep(0.55, 0.95, wet.x);\n")) + Give;
			UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, TEXT("/Plugin/LiveGas/Private/CycloneLook.ush"), *Code, Type, Y);
			SpellArtInput(Custom, TEXT("Place"), Place);
			SpellArtGrain(Material, Custom, Noise);
			SpellArtTexture(Material, Custom, TEXT("Wets"), Blank);
			SpellArtVector(Material, Custom, TEXT("Corner"), FLinearColor(0.0f, 0.0f, 0.0f));
			SpellArtScalar(Material, Custom, TEXT("Wide"), 36.0f);
			return Custom;
		};
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("WetHue"), TEXT("return lerp(float3(0.026, 0.022, 0.017), float3(0.012, 0.013, 0.013), pool);\n"), CMOT_Float3, 0), TEXT(""), MP_BaseColor);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("WetMuch"), TEXT("return much * (0.40 + 0.10 * c.y) + pool * 0.18;\n"), CMOT_Float1, 300), TEXT(""), MP_Opacity);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("WetRough"), TEXT("return lerp(0.16, 0.03, pool);\n"), CMOT_Float1, 600), TEXT(""), MP_Roughness);
		return SpellArtFinish(Material);
	}

	/** A crushing wave (docs/design/abilities.md "Crushing wave"). */
	bool SpellArtWave()
	{
		UVolumeTexture* Noise = SpellArtCycloneNoise(SpellFxData::WaveFolder);
		UTexture2D* Blank = SpellArtWaveBlank();
		if (!Noise || !Blank)
		{
			return false;
		}
		const bool bWater = SpellArtWaveWater(Noise, Blank);
		const bool bSpray = SpellArtWaveSpray(Noise, Blank);
		const bool bDrop = SpellArtWaveDrop(Noise);
		return SpellArtWaveWet(Noise, Blank) && bWater && bSpray && bDrop;
	}

	/** Lava, the smoke over a volcano and what flies out of it (docs/design/volcano.md "The look"). */
	bool SpellArtLava()
	{
		const TCHAR* const File = TEXT("/Plugin/LiveGas/Private/VolcanoLook.ush");
		UVolumeTexture* Noise = SpellArtCycloneNoise(LavaFxData::Folder);
		UTexture2D* Scan = SpellArtScan(TEXT("lava_skin"), TEXT("T_LavaSkin"), LavaFxData::Folder);  // rope and grain of a crust
		if (!Noise || !Scan)
		{
			return false;
		}
		bool bDone = true;
		if (UMaterial* Material = SpellArtNew(TEXT("M_Lava"), BLEND_Opaque, LavaFxData::Folder))
		{
			Material->SetShadingModel(MSM_DefaultLit);
			Material->bTangentSpaceNormal = false;
			const auto Coordinate = [Material](int32 Which)
			{
				auto* Node = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -1200, 100 * Which);
				Node->CoordinateIndex = Which;
				return Node;
			};
			UMaterialExpression* Place = Coordinate(0);
			UMaterialExpression* Flow = Coordinate(1);
			UMaterialExpression* Warm = Coordinate(2);
			UMaterialExpression* Tint = SpellArtNode<UMaterialExpressionVertexColor>(Material, -1200, 300);
			auto* Clock = SpellArtNode<UMaterialExpressionScalarParameter>(Material, -1200, 400);
			Clock->ParameterName = TEXT("Clock");
			Clock->DefaultValue = 0.0f;
			const auto Node = [&](const TCHAR* Title, const TCHAR* Code, ECustomMaterialOutputType Type, int32 Y)
			{
				UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, File, Code, Type, Y);
				SpellArtTexture(Material, Custom, TEXT("Grain"), Noise);
				SpellArtTexture(Material, Custom, TEXT("Scan"), Scan);
				SpellArtInput(Custom, TEXT("Place"), Place);
				SpellArtInput(Custom, TEXT("Flow"), Flow);
				SpellArtInput(Custom, TEXT("Warm"), Warm);
				// The vertex colour's red: 1 melt, 0 rock.
				FCustomInput& Melt = Custom->Inputs.AddDefaulted_GetRef();
				Melt.InputName = TEXT("Melt");
				Melt.Input.Connect(1, Tint);
				SpellArtInput(Custom, TEXT("Clock"), Clock);
				return Custom;
			};
			UMaterialExpressionCustom* Glow = Node(TEXT("LavaGlow"), SpellArtLavaGlowCode, CMOT_Float4, 0);
			SpellArtScalar(Material, Glow, TEXT("Bright"), 1.0f);
			SpellArtOut(Material, Glow, false);
			UMaterialExpressionCustom* Body = Node(TEXT("LavaBody"), SpellArtLavaBodyCode, CMOT_Float4, 300);
			for (const bool bColor : {true, false})
			{
				auto* Mask = SpellArtNode<UMaterialExpressionComponentMask>(Material, -150, bColor ? 300 : 400);
				Mask->Input.Connect(0, Body);
				Mask->R = Mask->G = Mask->B = bColor ? 1 : 0;
				Mask->A = bColor ? 0 : 1;
				UMaterialEditingLibrary::ConnectMaterialProperty(Mask, TEXT(""), bColor ? MP_BaseColor : MP_Roughness);
			}
			UMaterialExpressionCustom* Bump = Node(TEXT("LavaBump"), SpellArtLavaBumpCode, CMOT_Float3, 600);
			SpellArtInput(Bump, TEXT("Facing"), SpellArtNode<UMaterialExpressionVertexNormalWS>(Material, -900, 600));
			SpellArtInput(Bump, TEXT("Far"), SpellArtNode<UMaterialExpressionPixelDepth>(Material, -900, 700));
			UMaterialEditingLibrary::ConnectMaterialProperty(Bump, TEXT(""), MP_Normal);
			bDone = SpellArtFinish(Material) && bDone;
		}
		else
		{
			bDone = false;
		}
		if (UMaterial* Material = SpellArtNew(TEXT("M_LavaClot"), BLEND_Opaque, LavaFxData::Folder))
		{
			Material->SetShadingModel(MSM_DefaultLit);
			bool bRecompile = false;
			UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_InstancedStaticMeshes, bRecompile);
			const auto Data = [Material](int32 Index, float Default)
			{
				auto* Node = SpellArtNode<UMaterialExpressionPerInstanceCustomData>(Material, -900, 100 + 100 * Index);
				Node->DataIndex = Index;
				Node->ConstDefaultValue = Default;
				return Node;
			};
			UMaterialExpressionCustom* Glow = SpellArtIncluding(Material, TEXT("ClotGlow"), File, TEXT("return float4(ClotGlow(Grain, GrainSampler, Uv, Heat), 0.0);\n"), CMOT_Float4, 0);
			SpellArtTexture(Material, Glow, TEXT("Grain"), Noise);
			SpellArtInput(Glow, TEXT("Uv"), SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, 0));
			SpellArtInput(Glow, TEXT("Heat"), Data(0, 0.7f));
			SpellArtOut(Material, Glow, false);
			UMaterialExpressionCustom* Body = SpellArtIncluding(Material, TEXT("ClotBody"), File, TEXT("float2 n = Grain.SampleLevel(GrainSampler, float3(Uv * 1.3, 0.7), 0.0).xy;\nreturn float3(1.0, 0.97, 0.94) * (0.42 * Light * Light * (0.6 + 0.8 * n.y));\n"), CMOT_Float3, 300);
			SpellArtTexture(Material, Body, TEXT("Grain"), Noise);
			SpellArtInput(Body, TEXT("Uv"), SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, 300));
			SpellArtInput(Body, TEXT("Light"), Data(1, 0.3f));
			UMaterialEditingLibrary::ConnectMaterialProperty(Body, TEXT(""), MP_BaseColor);
			auto* Rough = SpellArtNode<UMaterialExpressionConstant>(Material, -400, 500);
			Rough->R = 0.9f;
			UMaterialEditingLibrary::ConnectMaterialProperty(Rough, TEXT(""), MP_Roughness);
			bDone = SpellArtFinish(Material) && bDone;
		}
		else
		{
			bDone = false;
		}
		if (UMaterial* Material = SpellArtNew(TEXT("M_VolcanoPlume"), BLEND_AlphaComposite, LavaFxData::Folder))
		{
			UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, TEXT("VolcanoPlume"), File, SpellArtPlumeCode, CMOT_Float4, 0);
			SpellArtRay(Material, Custom);
			SpellArtTexture(Material, Custom, TEXT("Grain"), Noise);
			SpellArtVector(Material, Custom, TEXT("BoxAt"), FLinearColor(1596.0f, 0.0f, 662.0f));
			SpellArtVector(Material, Custom, TEXT("BoxSize"), FLinearColor(3815.0f, 2584.0f, 1336.0f));
			SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
			SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
			SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
			SpellArtScalar(Material, Custom, TEXT("Vent"), 38.0f);
			SpellArtScalar(Material, Custom, TEXT("Power"), 1.0f);
			SpellArtScalar(Material, Custom, TEXT("Smoke"), 1.0f);
			SpellArtScalar(Material, Custom, TEXT("Fire"), 1.0f);
			SpellArtScalar(Material, Custom, TEXT("Ash"), 1.0f);
			SpellArtScalar(Material, Custom, TEXT("Blow"), 6.0f);
			SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
			SpellArtScalar(Material, Custom, TEXT("Seed"), 0.3f);
			SpellArtScalar(Material, Custom, TEXT("Flash"), 0.0f);
			SpellArtScalar(Material, Custom, TEXT("Steps"), 64.0f);
			SpellArtOut(Material, Custom, true);
			bDone = SpellArtFinish(Material) && bDone;
		}
		else
		{
			bDone = false;
		}
		return bDone;
	}

	/** Roots, and the earth they throw up (RootLook.ush; docs/design/abilities.md "Entangling roots"). The bump comes from how the height changes from
	 *  one pixel to the next, so neither needs tangents. */
	bool SpellArtRoots()
	{
		UTexture2D* Bark = SpellArtScan(TEXT("root_bark"), TEXT("T_RootBark"), SpellFxData::RootsFolder);
		UTexture2D* Soil = SpellArtScan(TEXT("root_soil"), TEXT("T_RootSoil"), SpellFxData::RootsFolder);
		if (!Bark || !Soil)
		{
			return false;
		}
		const TCHAR* const Start = TEXT(
			"#if PIXELSHADER\n"
			"float3 rootX = ddx(Place) / 100.0; float3 rootY = ddy(Place) / 100.0;\n"
			"float3 ownX = ddx(Own) / 100.0; float3 ownY = ddy(Own) / 100.0;\n"
			"#else\n"
			"float3 rootX = 0.0; float3 rootY = 0.0; float3 ownX = 0.0; float3 ownY = 0.0;\n"
			"#endif\n"
			"float3 facing = normalize(Facing);\n");
		const TCHAR* const BarkCode = TEXT(
			"#if PIXELSHADER\n"
			"float2 uvX = ddx(Uv); float2 uvY = ddy(Uv);\n"
			"#else\n"
			"float2 uvX = 0.0; float2 uvY = 0.0;\n"
			"#endif\n"
			"RtLook look = RootBark(Bark, BarkSampler, Soil, SoilSampler, Uv, uvX, uvY, float3(Uv, 0.0), float3(0.0, 0.0, 1.0), float3(uvX, 0.0), float3(uvY, 0.0), Kind.x, Kind.y, Dry);\n");
		const TCHAR* const SoilCode = TEXT(
			"RtLook look = RootSoil(Bark, BarkSampler, Soil, SoilSampler, Own / 100.0, normalize(cross(ownX, ownY) + float3(0.0, 0.0, 1.0e-9)), ownX, ownY);\n");
		const TCHAR* const BumpCode = TEXT(
			"#if PIXELSHADER\n"
			"float3 r1 = cross(rootY, facing); float3 r2 = cross(facing, rootX); float det = dot(rootX, r1);\n"
			"float3 slope = (det < 0.0 ? -1.0 : 1.0) * (ddx(look.Height) * r1 + ddy(look.Height) * r2);\n"
			"return normalize(abs(det) * facing - slope + facing * 1.0e-12);\n"
			"#else\n"
			"return facing;\n"
			"#endif\n");
		bool bDone = true;
		for (const bool bSoil : {false, true})
		{
			UMaterial* Material = SpellArtNew(bSoil ? TEXT("M_RootSoil") : TEXT("M_Root"), BLEND_Opaque, SpellFxData::RootsFolder);
			if (!Material)
			{
				return false;
			}
			Material->SetShadingModel(MSM_DefaultLit);
			Material->bTangentSpaceNormal = false;
			if (bSoil)
			{
				bool bRecompile = false;
				UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_InstancedStaticMeshes, bRecompile);
			}
			UMaterialExpression* const Place = SpellArtNode<UMaterialExpressionWorldPosition>(Material, -1200, 0);
			UMaterialExpression* const Facing = SpellArtNode<UMaterialExpressionVertexNormalWS>(Material, -1200, 100);
			auto* Own = SpellArtNode<UMaterialExpressionTransformPosition>(Material, -900, 0);
			Own->TransformSourceType = TRANSFORMPOSSOURCE_World;
			Own->TransformType = bSoil ? TRANSFORMPOSSOURCE_Instance : TRANSFORMPOSSOURCE_Local;
			Own->Input.Connect(0, Place);
			auto* Uv = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -1200, 200);
			auto* Kind = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -1200, 300);
			Kind->CoordinateIndex = 1;
			auto* Dry = SpellArtNode<UMaterialExpressionScalarParameter>(Material, -1200, 400);
			Dry->ParameterName = TEXT("Dry");
			Dry->DefaultValue = 0.0f;
			const auto Node = [&](const TCHAR* Title, const TCHAR* Give, ECustomMaterialOutputType Type, int32 Y)
			{
				const FString Code = FString(Start) + (bSoil ? SoilCode : BarkCode) + Give;
				UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, TEXT("/Plugin/LiveGas/Private/RootLook.ush"), *Code, Type, Y);
				SpellArtTexture(Material, Custom, TEXT("Bark"), Bark);
				SpellArtTexture(Material, Custom, TEXT("Soil"), Soil);
				SpellArtInput(Custom, TEXT("Place"), Place);
				SpellArtInput(Custom, TEXT("Own"), Own);
				SpellArtInput(Custom, TEXT("Facing"), Facing);
				if (!bSoil)
				{
					SpellArtInput(Custom, TEXT("Uv"), Uv);
					SpellArtInput(Custom, TEXT("Kind"), Kind);
					SpellArtInput(Custom, TEXT("Dry"), Dry);
				}
				return Custom;
			};
			UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RootHue"), TEXT("return look.Hue;\n"), CMOT_Float3, 0), TEXT(""), MP_BaseColor);
			UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RootRough"), TEXT("return look.Rough;\n"), CMOT_Float1, 200), TEXT(""), MP_Roughness);
			UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RootShine"), TEXT("return 0.35 * (1.0 - 0.8 * look.Hollow);\n"), CMOT_Float1, 400), TEXT(""), MP_Specular);
			UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("RootBump"), BumpCode, CMOT_Float3, 600), TEXT(""), MP_Normal);
			bDone = SpellArtFinish(Material) && bDone;
		}
		return bDone;
	}

	/**
	 * Ice (Plugins/LiveGas/Shaders/Private/IceLook.ush). `bBits`: the splinters, an instance each, plainly see-through and cheap. Else the
	 * ice on people and things (UFrostSubsystem's meshes): UV0 how white and how deep, UV1 and the first of UV2 from where it grew to where it is (cm),
	 * the second of UV2 when it starts to grow.
	 */
	bool SpellArtIce(const TCHAR* Name, bool bBits)
	{
		UMaterial* Material = SpellArtNew(Name, BLEND_Translucent);
		if (!Material)
		{
			return false;
		}
		Material->SetShadingModel(MSM_DefaultLit);
		Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		Material->bTangentSpaceNormal = false;
		if (bBits)
		{
			bool bRecompile = false;
			UMaterialEditingLibrary::SetMaterialUsage(Material, MATUSAGE_InstancedStaticMeshes, bRecompile);
		}
		const TCHAR* const File = TEXT("/Plugin/LiveGas/Private/IceLook.ush");
		const auto Turned = [Material](UMaterialExpression* From, bool bIntoIt, int32 Y)
		{
			auto* Turn = SpellArtNode<UMaterialExpressionTransform>(Material, bIntoIt ? -900 : -150, Y);
			Turn->TransformSourceType = bIntoIt ? TRANSFORMSOURCE_World : TRANSFORMSOURCE_Local;
			Turn->TransformType = bIntoIt ? TRANSFORM_Local : TRANSFORM_World;
			Turn->Input.Connect(0, From);
			return Turn;
		};
		auto* Place = SpellArtNode<UMaterialExpressionTransformPosition>(Material, -900, 0);
		Place->TransformSourceType = TRANSFORMPOSSOURCE_World;
		Place->TransformType = TRANSFORMPOSSOURCE_Local;
		Place->Input.Connect(0, SpellArtNode<UMaterialExpressionWorldPosition>(Material, -1200, 0));
		UMaterialExpression* Look = Turned(SpellArtNode<UMaterialExpressionCameraVectorWS>(Material, -1200, 80), true, 80);
		UMaterialExpression* Facing = Turned(SpellArtNode<UMaterialExpressionVertexNormalWS>(Material, -1200, 160), true, 160);
		auto* Far = SpellArtNode<UMaterialExpressionPixelDepth>(Material, -900, 240);
		auto* Share = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, 320);
		auto* Melt = SpellArtNode<UMaterialExpressionScalarParameter>(Material, -900, 400);
		Melt->ParameterName = TEXT("Melt");
		Melt->DefaultValue = 0.0f;
		const auto Node = [&](const TCHAR* Title, const TCHAR* Code, ECustomMaterialOutputType Type, int32 Y)
		{
			UMaterialExpressionCustom* Custom = SpellArtIncluding(Material, Title, File, Code, Type, Y);
			SpellArtInput(Custom, TEXT("Place"), Place);
			SpellArtInput(Custom, TEXT("Look"), Look);
			SpellArtInput(Custom, TEXT("Facing"), Facing);
			SpellArtInput(Custom, TEXT("Far"), Far);
			SpellArtInput(Custom, TEXT("Share"), Share);
			SpellArtInput(Custom, TEXT("Melt"), Melt);
			return Custom;
		};
		// A splinter is made a tenth of a metre long and drawn smaller: its own space is about right for the grain.
		UMaterialExpressionCustom* Body = Node(TEXT("IceBody"), TEXT("return IceBody(Place / 100.0, -normalize(Look), normalize(Facing), Share.x, Share.y, Melt, Far / 100.0);\n"), CMOT_Float4, 0);
		for (const bool bColor : {true, false})
		{
			auto* Mask = SpellArtNode<UMaterialExpressionComponentMask>(Material, -150, bColor ? 0 : 100);
			Mask->Input.Connect(0, Body);
			Mask->R = Mask->G = Mask->B = bColor ? 1 : 0;
			Mask->A = bColor ? 0 : 1;
			UMaterialEditingLibrary::ConnectMaterialProperty(Mask, TEXT(""), bColor ? MP_BaseColor : MP_Opacity);
		}
		UMaterialEditingLibrary::ConnectMaterialProperty(Turned(Node(TEXT("IceBump"),
			TEXT("return IceBump(Place / 100.0, normalize(Facing), Share.x, Melt, Far / 100.0);\n"), CMOT_Float3, 200), false, 200), TEXT(""), MP_Normal);
		UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("IceRough"), TEXT("return IceRough(Place / 100.0, Share.x, Melt);\n"), CMOT_Float1, 400), TEXT(""), MP_Roughness);
		if (!bBits)
		{
			// What is behind it is seen bent, more at its rim.
			UMaterialEditingLibrary::ConnectMaterialProperty(Node(TEXT("IceBends"),
				TEXT("return lerp(1.06, 1.16, 1.0 - abs(dot(normalize(Look), normalize(Facing))));\n"), CMOT_Float1, 500), TEXT(""), MP_Refraction);
			UMaterialExpressionCustom* Grow = SpellArtIncluding(Material, TEXT("IceGrow"), File, TEXT("return IceGrow(float3(OutA.x, OutA.y, OutB.x), OutB.y, Clock, Melt);\n"), CMOT_Float3, 600);
			for (int32 Which = 1; Which <= 2; ++Which)
			{
				auto* Out = SpellArtNode<UMaterialExpressionTextureCoordinate>(Material, -900, 520 + 80 * Which);
				Out->CoordinateIndex = Which;
				SpellArtInput(Grow, Which == 1 ? TEXT("OutA") : TEXT("OutB"), Out);
			}
			SpellArtScalar(Material, Grow, TEXT("Clock"), 100.0f);
			SpellArtInput(Grow, TEXT("Melt"), Melt);
			UMaterialEditingLibrary::ConnectMaterialProperty(Turned(Grow, false, 600), TEXT(""), MP_WorldPositionOffset);
		}
		return SpellArtFinish(Material);
	}

	/** Spittle (docs/design/drool.md): one sees through its middle and hardly through its rim, and it shines like water. */
	bool SpellArtDrool()
	{
		UMaterial* Material = SpellArtNew(TEXT("M_SpellDrool"), BLEND_Translucent);
		if (!Material)
		{
			return false;
		}
		Material->SetShadingModel(MSM_DefaultLit);
		Material->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		auto* Colour = SpellArtNode<UMaterialExpressionConstant3Vector>(Material, -400, 0);
		Colour->Constant = FLinearColor(0.60f, 0.62f, 0.54f);
		UMaterialEditingLibrary::ConnectMaterialProperty(Colour, TEXT(""), MP_BaseColor);
		const auto Number = [Material](float Value, EMaterialProperty Property, int32 Y)
		{
			auto* Node = SpellArtNode<UMaterialExpressionConstant>(Material, -400, Y);
			Node->R = Value;
			UMaterialEditingLibrary::ConnectMaterialProperty(Node, TEXT(""), Property);
		};
		Number(0.05f, MP_Roughness, 120);
		Number(0.75f, MP_Specular, 200);
		auto* Rim = SpellArtNode<UMaterialExpressionFresnel>(Material, -400, 300);
		Rim->Exponent = 2.2f;
		Rim->BaseReflectFraction = 0.32f;
		UMaterialEditingLibrary::ConnectMaterialProperty(Rim, TEXT(""), MP_Opacity);
		return SpellArtFinish(Material);
	}

	/** The live fire's look. Its two volumes are the graphics card's own, set by USpellGasSubsystem; Stand holds their place till then. */
	bool SpellArtLive()
	{
		UTexture* Stand = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("%s/T_SpellBurst.T_SpellBurst"), SpellFxData::Folder));
		UMaterial* Material = Stand ? SpellArtNew(TEXT("M_SpellLive"), BLEND_AlphaComposite) : nullptr;
		if (!Material)
		{
			return false;
		}
		auto* Custom = SpellArtNode<UMaterialExpressionCustom>(Material, -400, 0);
		Custom->Description = TEXT("SpellLive");
		Custom->OutputType = CMOT_Float4;
		Custom->IncludeFilePaths.Add(TEXT("/Plugin/LiveGas/Private/LiveGasLook.ush"));
		Custom->Code = SpellArtLiveCode;
		Custom->Inputs.Reset();
		SpellArtRay(Material, Custom);
		SpellArtVolumes(Material, Custom, Stand);
		SpellArtVector(Material, Custom, TEXT("Low"), FLinearColor(-4.0f, -4.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtVector(Material, Custom, TEXT("Smoke"), FLinearColor(0.07f, 0.068f, 0.066f));
		SpellArtVector(Material, Custom, TEXT("Dust"), FLinearColor(0.42f, 0.33f, 0.24f));
		SpellArtVector(Material, Custom, TEXT("Veil"), FLinearColor(0.0f, 0.0f, 4.0f));
		SpellArtScalar(Material, Custom, TEXT("VeilTop"), 8.0f);
		SpellArtScalar(Material, Custom, TEXT("Grain"), 0.12f);
		SpellArtScalar(Material, Custom, TEXT("Wide"), 8.0f);
		SpellArtScalar(Material, Custom, TEXT("Age"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 72.0f);
		SpellArtScalar(Material, Custom, TEXT("Sooty"), 0.25f);
		SpellArtScalar(Material, Custom, TEXT("Bright"), 3.2f);
		SpellArtScalar(Material, Custom, TEXT("Fade"), 1.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}

	bool SpellArtGas(const TCHAR* File, const TCHAR* TextureName, const TCHAR* Name, const spellgas::Tiles& Tiles, int32 Frames, float Half, float Tall)
	{
		spellgas::Head Head;
		UVolumeTexture* Texture = SpellArtGasTexture(File, TextureName, Tiles, Frames, Half, Tall, Head);
		UMaterial* Material = Texture ? SpellArtNew(Name, BLEND_AlphaComposite) : nullptr;
		if (!Material)
		{
			return false;
		}
		UMaterialExpressionCustom* Custom = SpellArtCustom(Material, TEXT("SpellGas"), SpellArtGasCode);
		SpellArtRay(Material, Custom);
		auto* Cells = SpellArtNode<UMaterialExpressionTextureObjectParameter>(Material, -900, -200);
		Cells->ParameterName = TEXT("Cells");
		Cells->Texture = Texture;
		Cells->SamplerType = SAMPLERTYPE_LinearColor;
		SpellArtInput(Custom, TEXT("Cells"), Cells);
		SpellArtVector(Material, Custom, TEXT("Box"), FLinearColor(Half, Half, Tall));
		SpellArtVector(Material, Custom, TEXT("TileA"), FLinearColor(0.0f, 0.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("TileB"), FLinearColor(0.0f, 0.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("TileSize"), FLinearColor(1.0f / static_cast<float>(Tiles.X), 1.0f / static_cast<float>(Tiles.Y), 1.0f / static_cast<float>(Tiles.Z)));
		SpellArtVector(Material, Custom, TEXT("TileEdge"), FLinearColor(0.5f / static_cast<float>(Head.X), 0.5f / static_cast<float>(Head.Y), 0.5f / static_cast<float>(Head.Z)));
		SpellArtVector(Material, Custom, TEXT("Bend"), FLinearColor(0.0f, 0.0f, 0.0f));
		SpellArtVector(Material, Custom, TEXT("Sun"), FLinearColor(0.0f, 0.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SunLight"), FLinearColor(1.0f, 1.0f, 1.0f));
		SpellArtVector(Material, Custom, TEXT("SkyLight"), FLinearColor(0.2f, 0.24f, 0.3f));
		SpellArtVector(Material, Custom, TEXT("Smoke"), FLinearColor(0.075f, 0.075f, 0.075f));
		SpellArtScalar(Material, Custom, TEXT("Mix"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Clock"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Steps"), 60.0f);
		SpellArtScalar(Material, Custom, TEXT("Hot"), 1.0f);
		SpellArtScalar(Material, Custom, TEXT("Sooty"), 0.25f);
		SpellArtScalar(Material, Custom, TEXT("Ground"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Reach"), 1000.0f);
		SpellArtScalar(Material, Custom, TEXT("Electric"), 0.0f);
		SpellArtScalar(Material, Custom, TEXT("Bright"), 5.0f);
		SpellArtScalar(Material, Custom, TEXT("Fade"), 1.0f);
		SpellArtOut(Material, Custom, true);
		return SpellArtFinish(Material);
	}
}

USpellArtCommandlet::USpellArtCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 USpellArtCommandlet::Main(const FString& Params)
{
	if (Params.Contains(TEXT("-Cyclone")))
	{
		// The art step cyclone-art: its own folder, nothing else is touched.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::CycloneFolder), false, true);
		const bool bMade = SpellArtCyclone();
		UE_LOG(LogSpellArt, Display, TEXT("Cyclone art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	if (Params.Contains(TEXT("-Singularity")))
	{
		// The art step singularity-art, likewise.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::SingularityFolder), false, true);
		const bool bMade = SpellArtSingularity();
		UE_LOG(LogSpellArt, Display, TEXT("Singularity art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	if (Params.Contains(TEXT("-Door")))
	{
		// The art step door-art, likewise.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::DoorFolder), false, true);
		const bool bMade = SpellArtDoor();
		UE_LOG(LogSpellArt, Display, TEXT("Dimensional door art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	if (Params.Contains(TEXT("-TimeStop")))
	{
		// The art step time-stop-art, likewise.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::TimeStopFolder), false, true);
		const bool bMade = SpellArtTimeStop();
		UE_LOG(LogSpellArt, Display, TEXT("Time stop art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	if (Params.Contains(TEXT("-Surge")))
	{
		// The art step surge-art, likewise.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::SurgeFolder), false, true);
		const bool bMade = SpellArtSurge();
		UE_LOG(LogSpellArt, Display, TEXT("Shockwave art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	if (Params.Contains(TEXT("-Roots")))
	{
		// The art step roots-art, likewise.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::RootsFolder), false, true);
		const bool bMade = SpellArtRoots();
		UE_LOG(LogSpellArt, Display, TEXT("Roots art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	if (Params.Contains(TEXT("-Meteor")))
	{
		// The art step meteor-art, likewise.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::MeteorFolder), false, true);
		const bool bMade = SpellArtMeteor();
		UE_LOG(LogSpellArt, Display, TEXT("Meteor art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	if (Params.Contains(TEXT("-Blizzard")))
	{
		// The art step blizzard-art, likewise.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::BlizzardFolder), false, true);
		const bool bMade = SpellArtBlizzard();
		UE_LOG(LogSpellArt, Display, TEXT("Blizzard art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	if (Params.Contains(TEXT("-Wave")))
	{
		// The art step wave-art, likewise.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::WaveFolder), false, true);
		const bool bMade = SpellArtWave();
		UE_LOG(LogSpellArt, Display, TEXT("Wave art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	if (Params.Contains(TEXT("-Lava")))
	{
		// The art step lava-art, likewise.
		IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(LavaFxData::Folder), false, true);
		const bool bLavaMade = SpellArtLava();
		const bool bMade = SpellArtVolcanoRock() && bLavaMade;
		UE_LOG(LogSpellArt, Display, TEXT("Lava art %s"), bMade ? TEXT("done") : TEXT("FAILED"));
		return bMade ? 0 : 1;
	}
	IFileManager::Get().DeleteDirectory(*FPackageName::LongPackageNameToFilename(SpellFxData::Folder), false, true);
	int32 Failures = 0;
	Failures += SpellArtFire() ? 0 : 1;
	Failures += SpellArtBolt() ? 0 : 1;
	Failures += SpellArtRay() ? 0 : 1;
	Failures += SpellArtCinder() ? 0 : 1;
	Failures += SpellArtDrool() ? 0 : 1;
	Failures += SpellArtGas(TEXT("burst"), TEXT("T_SpellBurst"), TEXT("M_SpellBurst"), spellgas::BurstTiles, spellgas::BurstFrames, spellgas::BurstMostHalf, spellgas::BurstMostTall) ? 0 : 1;
	Failures += SpellArtLive() ? 0 : 1;  // after the burst: it borrows its texture
	Failures += SpellArtCold() ? 0 : 1;
	Failures += SpellArtInk() ? 0 : 1;
	Failures += SpellArtMiasma() ? 0 : 1;
	Failures += SpellArtGloom() ? 0 : 1;
	Failures += SpellArtNova() ? 0 : 1;
	Failures += SpellArtStreak() ? 0 : 1;
	Failures += SpellArtIce(TEXT("M_SpellIce"), false) ? 0 : 1;
	Failures += SpellArtIce(TEXT("M_SpellIceBit"), true) ? 0 : 1;
	Failures += SpellArtGas(TEXT("flight"), TEXT("T_SpellFlight"), TEXT("M_SpellFlight"), spellgas::FlightTiles, spellgas::FlightFrames, spellgas::FlightHalf, spellgas::FlightTall) ? 0 : 1;
	UE_LOG(LogSpellArt, Display, TEXT("Spell art done, %d failures"), Failures);
	return Failures == 0 ? 0 : 1;
}
