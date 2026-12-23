#pragma once

// Natural caves, tropical karst, abandoned/working mines, and quarry pits (CV Pass 1).
//
// Plain C++20, no Unreal code, no exceptions, no RTTI, unity-build safe. Deterministic across platforms using
// colony::Rng and colony::splitMix64 with an independent random stream per pass.
//
// Passes:
//   1. Site & geology analysis: mountain rock clusters (>= 300 cells), cliff feet, river/waterfall exclusion masks,
//                               coastal cliffs, thin-roof skylight zones
//   2. Natural cave tunnels:    RimWorld GenStep_Caves branching worm tunnels, chambers, natural roof-support columns
//                               (every Roof::Thick cell guaranteed within 6.9 m of rock or a support column)
//   3. Tropical karst:          sinkholes/cenotes with water, river caves (non-destructive to main river/waterfalls),
//                               sea caves at coastal cliffs, collapsed entrances, skylights with sun shafts & flora
//   4. Mines & quarries:        abandoned/working adits with timber sets every 1.5 m, narrow-gauge rails, ore carts,
//                               lamps, collapsed sections, exterior spoil heaps & shaft headframes; benched quarries
//   5. Cave dressing & blend:   stalactites (strictly under Roof::Thick), stalagmites, flowstone draperies, wet walls,
//                               pools, guano, rubble, exposed ore/crystal glints, Chitinid brood mound spots (Hive),
//                               and multi-scale photo-scanned surface texture blends (<= 25% per scan over large areas)
//   6. Unreal lighting & fog:   darkness falloff, point/spot light emitters (lamps, torches, hive glow pods, skylights),
//                               and volumetric fog boxes
//
// Coordinates: metres, X east, Y north, Z up. Piece origins are bottom-centre (x, y, z) with size (sx, sy, sz).
// Yaw is CCW degrees about +Z from -Y front. Chunk grid is 32 m (matching TerrainDress::kChunk).

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ColonySim/Api.h"

namespace colony {
namespace caves {

inline constexpr int kCaveChunkM = 32;

// Mirrors colony::Terrain (Map.h) for standalone compilation.
enum class CellTerrain : uint8_t {
    Water = 0,
    Sand,
    Soil,
    Rock,
    RoughStone,
    Air,
    UpperFloor,
    ShallowWater,
    Marsh,
    Mud
};

// Mirrors colony::Roof (Map.h).
enum class CellRoof : uint8_t {
    None = 0,
    Thin,
    Thick
};

// Mirrors Mineables ore kinds (Rocks.json).
enum class OreKind : uint8_t {
    None = 0,
    Steel,
    Copper,
    Silver,
    Components,
    Gold,
    Jade,
    Plasteel,
    Uranium
};

// Mirrors Mineables rock types (Rocks.json).
enum class RockKind : uint8_t {
    Granite = 0,
    Limestone,
    Sandstone,
    Slate,
    Marble
};

enum class CaveZone : uint8_t {
    None = 0,
    NaturalTunnel,
    Chamber,
    Cenote,
    RiverCave,
    SeaCave,
    Skylight,
    MineAdit,
    MineCollapse,
    MineVentShaft,
    QuarryBench,
    QuarryRamp
};

enum class CaveSurface : uint8_t {
    CaveMud = 0,
    WetLimestone,
    Flowstone,
    CaveBasalt,
    Guano,
    MineTimber,
    RustyRails,
    CaveRubble,
    Count
};

inline constexpr size_t kCaveSurfaceCount = static_cast<size_t>(CaveSurface::Count);

enum class PropAnchor : uint8_t {
    Floor = 0,
    Ceiling,
    Wall,
    Rail,
    Decal,
    RockTop
};

enum class CaveLightKind : uint8_t {
    MineLamp = 0,
    Torch,
    HiveGlow,
    CrystalGlint,
    SkylightShaft
};

enum class CaveFogKind : uint8_t {
    DeepCave = 0,
    WetMist,
    MineDust,
    CenoteMist
};

enum class FeatureKind : uint8_t {
    NaturalCave = 0,
    Cenote,
    RiverCave,
    SeaCave,
    Skylight,
    MineWorking,
    MineAbandoned,
    Quarry
};

struct COLONY_API PropDef {
    std::string kind_;
    std::string group_;
    std::string source_;
    std::string meshPath_;
    std::string shape_;
    PropAnchor anchor_ = PropAnchor::Floor;
    bool blocksWalk_ = false;
    bool emitsLight_ = false;
    bool reused_ = false;
    float sizeX_ = 1.0f;
    float sizeY_ = 1.0f;
    float sizeZ_ = 1.0f;
    std::array<float, 3> color_{{0.45f, 0.43f, 0.40f}};
};

struct COLONY_API SurfaceGroupDef {
    float patchSpanM_ = 16.0f;
    float detailSpanM_ = 6.0f;
    std::vector<std::string> layers_;
};

// Every numerical parameter is populated from CaveRules.json and cave_props.json (no hard-coded gameplay constants).
struct COLONY_API CaveRules {
    // RimWorld GenStep_Caves & RoomRules baseline
    int minRockClusterCells_ = 0;
    float tunnelsPerRockCells_ = 0.0f;
    int maxTunnelsPerCluster_ = 0;
    int maxTotalTunnels_ = 0;
    int maxBranchesPerTunnel_ = 0;
    int maxBranchDepth_ = 0;
    float branchChancePerStep_ = 0.0f;
    float minDistBeforeBranchM_ = 0.0f;
    float initialWidthMinM_ = 0.0f;
    float initialWidthMaxM_ = 0.0f;
    float branchWidthFactor_ = 0.0f;
    float minTunnelWidthM_ = 0.0f;
    float maxTunnelWidthM_ = 0.0f;
    float widthDecayPerStepM_ = 0.0f;
    float widthNoiseAmpM_ = 0.0f;
    float widthNoiseSpanM_ = 0.0f;
    float directionChangeSpeedRad_ = 0.0f;
    float directionNoiseSpanM_ = 0.0f;
    float stepLengthM_ = 0.0f;
    int maxTunnelSteps_ = 0;
    float minTunnelSeparationM_ = 0.0f;
    float chamberChance_ = 0.0f;
    float chamberRadiusMinM_ = 0.0f;
    float chamberRadiusMaxM_ = 0.0f;
    float chamberMinDistFromEntranceM_ = 0.0f;
    float roofSupportRadiusM_ = 0.0f;
    float safeSpanMaxRadiusM_ = 0.0f;
    float ceilingHeightM_ = 0.0f;
    float riverBufferM_ = 0.0f;
    float waterfallBufferM_ = 0.0f;
    int mapEdgeMarginM_ = 0;
    float naturalMinCliffHeightM_ = 0.0f;
    float entranceMaxGroundStepM_ = 0.0f;

    // Wall dressing & noise rules (assets/rock_kit.json)
    float wallYawJitterDeg_ = 0.0f;
    float wallLeanMaxDeg_ = 0.0f;
    float wallScaleMin_ = 0.0f;
    float wallScaleMax_ = 0.0f;
    float naturalWallCoverage_ = 0.0f;
    float mineWallCoverage_ = 0.0f;
    float footChance_ = 0.0f;
    float lipChance_ = 0.0f;
    std::vector<std::string> wallFaceKinds_;
    std::string wallCornerKind_;
    std::vector<std::string> footPieceKinds_;
    std::vector<std::string> lipPieceKinds_;

    // Karst: cenotes
    int cenoteMaxCount_ = 0;
    float cenoteMinRockMarginM_ = 0.0f;
    float cenoteRadiusMinM_ = 0.0f;
    float cenoteRadiusMaxM_ = 0.0f;
    float cenoteShallowRimWidthM_ = 0.0f;
    float cenoteWalkRimWidthM_ = 0.0f;
    float cenotePoolDepthBelowTableM_ = 0.0f;
    float cenoteConnectTunnelChance_ = 0.0f;
    float cenoteFloraDensity_ = 0.0f;

    // Karst: river caves
    int riverCaveMaxCount_ = 0;
    float riverCaveMinRockDepthM_ = 0.0f;
    float riverCaveWidthMinM_ = 0.0f;
    float riverCaveWidthMaxM_ = 0.0f;
    float riverCaveLengthMinM_ = 0.0f;
    float riverCaveLengthMaxM_ = 0.0f;
    float riverCaveWaterDepthM_ = 0.0f;
    float riverCaveBankWidthM_ = 0.0f;
    float riverCaveWaterfallExclusionM_ = 0.0f;

    // Karst: sea caves
    int seaCaveMaxCount_ = 0;
    float seaCaveMinCliffHeightM_ = 0.0f;
    float seaCaveWidthMinM_ = 0.0f;
    float seaCaveWidthMaxM_ = 0.0f;
    float seaCaveDepthMinM_ = 0.0f;
    float seaCaveDepthMaxM_ = 0.0f;
    float seaCaveTidalWaterShare_ = 0.0f;

    // Karst: collapsed entrances & skylights
    float collapsedEntranceChance_ = 0.0f;
    int collapsedRubbleMin_ = 0;
    int collapsedRubbleMax_ = 0;
    float collapsedPassableGapM_ = 0.0f;

    int skylightMaxCount_ = 0;
    float skylightMaxRockHeightM_ = 0.0f;
    float skylightMinDistFromEntranceM_ = 0.0f;
    float skylightMinSeparationM_ = 0.0f;
    float skylightRadiusMinM_ = 0.0f;
    float skylightRadiusMaxM_ = 0.0f;
    int skylightFloraMin_ = 0;
    int skylightFloraMax_ = 0;
    float skylightSunShaftRadiusM_ = 0.0f;
    float skylightSunShaftIntensity_ = 0.0f;

    // Mines: adits
    int aditMaxCount_ = 0;
    float aditWorkingChance_ = 0.0f;
    float aditDriftWidthM_ = 0.0f;
    float aditDriftHeightM_ = 0.0f;
    float aditLengthMinM_ = 0.0f;
    float aditLengthMaxM_ = 0.0f;
    float aditCrossCutChance_ = 0.0f;
    float aditCrossCutLengthMinM_ = 0.0f;
    float aditCrossCutLengthMaxM_ = 0.0f;
    float aditTimberSpacingM_ = 0.0f;
    float aditRailSpacingM_ = 0.0f;
    float aditLampSpacingWorkingM_ = 0.0f;
    float aditLampSpacingAbandonedM_ = 0.0f;
    float aditLampLitChanceWorking_ = 0.0f;
    float aditLampLitChanceAbandoned_ = 0.0f;
    float aditDamagedTimberWorking_ = 0.0f;
    float aditDamagedTimberAbandoned_ = 0.0f;
    float aditCollapseChanceAbandoned_ = 0.0f;
    float aditCollapseDistFromEndM_ = 0.0f;
    float aditCartChance_ = 0.0f;
    float aditDerailedChanceAbandoned_ = 0.0f;
    float aditExteriorRailRunM_ = 0.0f;
    float aditSpoilHeapOffsetM_ = 0.0f;
    int aditSpoilChunkMin_ = 0;
    int aditSpoilChunkMax_ = 0;
    float aditSpoilSwellFactor_ = 0.0f;
    float aditSpoilRetainedShare_ = 0.0f;
    float aditSpoilSlopeAngleDeg_ = 0.0f;
    float aditSpoilRadiusMinM_ = 0.0f;
    float aditSpoilRadiusMaxM_ = 0.0f;
    float aditSpoilChunksPer100M3_ = 0.0f;
    float aditCollapseConeHeightMinM_ = 0.0f;
    float aditCollapseConeHeightMaxM_ = 0.0f;
    float aditExteriorSpurChance_ = 0.0f;
    float aditExteriorSpurLengthMinM_ = 0.0f;
    float aditExteriorSpurLengthMaxM_ = 0.0f;
    float aditVentShaftChance_ = 0.0f;
    float aditVentShaftMinDriftLenM_ = 0.0f;
    float aditVentShaftRadiusM_ = 0.0f;
    float aditHeadframeChance_ = 0.0f;
    float aditHeadframeOffsetM_ = 0.0f;
    float aditMinCliffHeightM_ = 0.0f;

    // Mines: quarries
    int quarryMaxCount_ = 0;
    float quarryRadiusMinM_ = 0.0f;
    float quarryRadiusMaxM_ = 0.0f;
    int quarryBenchMin_ = 0;
    int quarryBenchMax_ = 0;
    float quarryBenchStepHeightM_ = 0.0f;
    float quarryBenchWidthM_ = 0.0f;
    float quarryRampWidthM_ = 0.0f;
    float quarryCliffPropSpacingM_ = 0.0f;
    int quarryChunkMin_ = 0;
    int quarryChunkMax_ = 0;

    // Dressing & hives
    float stalactiteDensity_ = 0.0f;
    float stalactiteWallBias_ = 0.0f;
    float stalactiteClearanceFloorM_ = 0.0f;
    float stalagmiteDensity_ = 0.0f;
    float stalagmiteMinCorridorClearanceM_ = 0.0f;
    float flowstoneWallChance_ = 0.0f;
    float flowstoneColumnSpanThresholdM_ = 0.0f;
    float wetWallChance_ = 0.0f;
    float wetDecalChance_ = 0.0f;
    float poolChancePerChamber_ = 0.0f;
    float poolRadiusMinM_ = 0.0f;
    float poolRadiusMaxM_ = 0.0f;
    float guanoChancePerDarkChamber_ = 0.0f;
    float guanoMinEntranceDistM_ = 0.0f;
    float rubbleToeChance_ = 0.0f;
    float oreGlintChance_ = 0.0f;
    float crystalClusterChance_ = 0.0f;
    // "roughing": the skin of rock over flat ceilings and floors (docs/design/cave-kit.md)
    std::vector<std::string> ceilingKinds_;
    std::vector<std::string> floorKinds_;
    std::vector<std::string> pebbleKinds_;    // loose stones on the open floor
    std::vector<std::string> wallFootKinds_;  // what has crumbled off a wall, along its foot
    float skinSpacingM_ = 2.0f;
    float ceilingCoverage_ = 0.0f;
    float ceilingDropM_ = 0.0f;
    float floorCoverage_ = 0.0f;
    float strawChance_ = 0.0f;
    float pebbleChance_ = 0.0f;    // per floor cell, on average
    float wallFootChance_ = 0.0f;  // per piece of wall
    float breakdownChance_ = 0.0f;
    float bigBreakdownChancePerChamber_ = 0.0f;
    float rimstoneChancePerPool_ = 0.0f;
    float hiveSpotChancePerDeepChamber_ = 0.0f;
    float hiveMinEntranceDistM_ = 0.0f;
    int hivePropsPerSpot_ = 0;
    float hivePropRadiusM_ = 0.0f;
    int hiveMaxSpotsPerMap_ = 0;
    std::vector<std::string> hivePropKinds_;

    // Player mining reuse
    float playerMineOreGlintChance_ = 0.0f;
    float playerMineRubbleToeChance_ = 0.0f;
    float playerMineWetDecalChance_ = 0.0f;
    float playerMineTimberHintSpacingM_ = 0.0f;

    // Lighting & fog
    float entranceDarknessFalloffM_ = 0.0f;
    float deepAmbientIntensity_ = 0.0f;
    float mineLampRadiusM_ = 0.0f;
    float mineLampIntensity_ = 0.0f;
    std::array<float, 3> mineLampColor_{{1.0f, 0.72f, 0.34f}};
    int mineLampTempK_ = 0;
    float torchRadiusM_ = 0.0f;
    float torchIntensity_ = 0.0f;
    std::array<float, 3> torchColor_{{1.0f, 0.54f, 0.18f}};
    float hiveGlowRadiusM_ = 0.0f;
    float hiveGlowIntensity_ = 0.0f;
    std::array<float, 3> hiveGlowColor_{{0.42f, 0.90f, 0.36f}};
    float crystalGlintRadiusM_ = 0.0f;
    float crystalGlintIntensity_ = 0.0f;
    std::array<float, 3> crystalGlintColor_{{0.48f, 0.82f, 0.95f}};
    float skylightRadiusM_ = 0.0f;
    float skylightIntensity_ = 0.0f;
    std::array<float, 3> skylightColor_{{0.95f, 0.98f, 1.0f}};

    float fogDeepDensity_ = 0.0f;
    std::array<float, 3> fogDeepColor_{{0.03f, 0.04f, 0.05f}};
    float fogWetDensity_ = 0.0f;
    std::array<float, 3> fogWetColor_{{0.16f, 0.22f, 0.23f}};
    float fogMineDensity_ = 0.0f;
    std::array<float, 3> fogMineColor_{{0.18f, 0.14f, 0.10f}};
    float fogCenoteDensity_ = 0.0f;
    std::array<float, 3> fogCenoteColor_{{0.22f, 0.32f, 0.30f}};

    // Surface variant groups
    float surfaceBlendSharpness_ = 0.0f;
    float surfaceWetWeight_ = 0.0f;
    float surfaceDepthWeight_ = 0.0f;
    std::array<SurfaceGroupDef, kCaveSurfaceCount> surfaces_;

    // Prop registry from cave_props.json
    std::vector<PropDef> props_;

    int findPropIndex(const std::string& kind) const;
};

struct COLONY_API WaterfallZone {
    float lipX_ = 0.0f;
    float lipY_ = 0.0f;
    float poolX_ = 0.0f;
    float poolY_ = 0.0f;
    float poolRadiusM_ = 5.0f;
};

struct COLONY_API CaveMapInput {
    int width_ = 0;
    int height_ = 0;
    uint64_t seed_ = 1;
    float waterTable_ = 13.2f;
    bool enableKarst_ = true;
    bool enableMines_ = true;
    bool enableQuarry_ = true;
    bool forceWorkingMine_ = false;
    bool forceAbandonedMine_ = false;
    std::vector<CellTerrain> terrain_;
    std::vector<CellRoof> roof_;
    std::vector<float> groundHeight_;
    std::vector<float> rockHeight_;
    std::vector<uint8_t> riverMask_;
    std::vector<uint8_t> coastalMask_;
    std::vector<OreKind> oreKind_;
    std::vector<RockKind> rockKind_;
    std::vector<WaterfallZone> waterfalls_;
};

// Matches TerrainPiece (TerrainDress.h) so Unreal can share one instanced loader.
struct COLONY_API CavePiece {
    uint16_t kind_ = 0;
    uint8_t flags_ = 0;
    uint8_t moss_ = 0;
    uint8_t wet_ = 0;
    uint8_t weather_ = 0;
    uint8_t tint_ = 128;
    uint8_t pad_ = 0;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float z_ = 0.0f;       // bottom-centre Z in metres
    float yawDeg_ = 0.0f;
    float leanDeg_ = 0.0f;
    float sx_ = 1.0f;
    float sy_ = 1.0f;
    float sz_ = 1.0f;
    PropAnchor anchor_ = PropAnchor::Floor;
    bool blocksWalk_ = false;
    bool emitsLight_ = false;
    bool operator==(const CavePiece&) const = default;
};

struct COLONY_API CaveSurfaceBlend {
    static constexpr size_t kMaxVariants = 8;
    uint8_t count_ = 0;
    std::array<uint8_t, kMaxVariants> weights_{};

    uint8_t dominant() const {
        uint8_t best = 0;
        for (uint8_t i = 1; i < count_; ++i) {
            if (weights_[i] > weights_[best]) {
                best = i;
            }
        }
        return best;
    }

    bool operator==(const CaveSurfaceBlend&) const = default;
};

struct COLONY_API CaveLight {
    CaveLightKind kind_ = CaveLightKind::MineLamp;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float z_ = 0.0f;
    float radiusM_ = 6.0f;
    float intensity_ = 1.0f;
    std::array<float, 3> color_{{1.0f, 0.72f, 0.34f}};
    int tempK_ = 2400;
    bool castsShadows_ = true;
    bool operator==(const CaveLight&) const = default;
};

struct COLONY_API CaveFogVolume {
    CaveFogKind kind_ = CaveFogKind::DeepCave;
    float cx_ = 0.0f;
    float cy_ = 0.0f;
    float cz_ = 0.0f;
    float hx_ = 4.0f;
    float hy_ = 4.0f;
    float hz_ = 2.0f;
    float density_ = 0.03f;
    std::array<float, 3> color_{{0.04f, 0.05f, 0.06f}};
    bool operator==(const CaveFogVolume&) const = default;
};

struct COLONY_API HiveSpot {
    std::string defName_ = "Hive";
    int cellX_ = 0;
    int cellY_ = 0;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float z_ = 0.0f;
    std::vector<size_t> propPieceIndices_;
    bool operator==(const HiveSpot&) const = default;
};

struct COLONY_API CaveEntrance {
    FeatureKind featureKind_ = FeatureKind::NaturalCave;
    int exteriorX_ = 0;
    int exteriorY_ = 0;
    int portalX_ = 0;
    int portalY_ = 0;
    float yawDeg_ = 0.0f;
    bool collapsed_ = false;
    bool operator==(const CaveEntrance&) const = default;
};

struct COLONY_API CaveFeatureSummary {
    FeatureKind kind_ = FeatureKind::NaturalCave;
    float centerX_ = 0.0f;
    float centerY_ = 0.0f;
    float radiusM_ = 0.0f;
    int cellsCarved_ = 0;
    bool working_ = false;
    bool hasHeadframe_ = false;
    bool hasCollapse_ = false;
    bool hasVentShaft_ = false;
    bool hasRailSpur_ = false;
    float excavatedVolumeM3_ = 0.0f;
    float spoilVolumeM3_ = 0.0f;
    float spoilRadiusM_ = 0.0f;
    float ventShaftX_ = 0.0f;
    float ventShaftY_ = 0.0f;
    bool operator==(const CaveFeatureSummary&) const = default;
};

struct COLONY_API CaveChunk {
    uint32_t version_ = 0;
    std::vector<CavePiece> pieces_;
    bool operator==(const CaveChunk&) const = default;
};

struct COLONY_API CaveOutput {
    int width_ = 0;
    int height_ = 0;
    int chunksX_ = 0;
    int chunksY_ = 0;
    uint64_t seed_ = 0;
    float waterTable_ = 13.2f;

    // Real map changes
    std::vector<CellTerrain> terrain_;
    std::vector<CellRoof> roof_;
    std::vector<float> groundHeight_;
    std::vector<float> rockHeight_;
    std::vector<CaveZone> cellZone_;
    std::vector<uint8_t> darkness_;         // 0 = full daylight, 255 = pitch black deep cave
    std::vector<float> distFromEntrance_;   // metres to nearest open exterior walkable cell
    std::vector<CaveSurface> surfaceGroup_;
    std::vector<CaveSurfaceBlend> surfaceBlend_;

    // Cosmetic dressing, lights, fog, hives, entrances & chunked pieces (TerrainDress compatible)
    std::vector<CavePiece> pieces_;
    std::vector<CaveChunk> chunks_;
    std::vector<CaveLight> lights_;
    std::vector<CaveFogVolume> fogVolumes_;
    std::vector<HiveSpot> hiveSpots_;
    std::vector<CaveEntrance> entrances_;
    std::vector<CaveFeatureSummary> features_;

    const std::vector<CavePiece>& chunk(int cx, int cy) const {
        return chunks_[static_cast<size_t>(cy * chunksX_ + cx)].pieces_;
    }
    uint32_t chunkVersion(int cx, int cy) const {
        return chunks_[static_cast<size_t>(cy * chunksX_ + cx)].version_;
    }
};

// Load rules & prop registry from JSON files (no exceptions; returns false with error message on failure).
// The text form takes the rule and prop defs (data/defs/Rules/CaveRules.json holds both).
COLONY_API bool loadCaveRulesFromText(const std::string& rulesText, const std::string& propsText,
                                      CaveRules& outRules, std::string* outError = nullptr);
COLONY_API bool loadCaveRules(const std::string& rulesPath, const std::string& propsPath,
                              CaveRules& outRules, std::string* outError = nullptr);

// Load a real simrun --dress-json region export directly into a CaveMapInput.
COLONY_API bool loadDressJson(const std::string& dressJsonPath, uint64_t seed,
                              CaveMapInput& outInput, std::string* outError = nullptr);

// Main deterministic generator.
COLONY_API CaveOutput generate(const CaveMapInput& input, const CaveRules& rules);

// Player mining reuse: when a player mines a solid rock cell (x, y) into RoughStone, generate deterministic
// wall ore glints, rubble toe, moisture decals, and optional timber-set placement hint at that cell.
COLONY_API std::vector<CavePiece> dressMinedCell(const CaveMapInput& originalInput,
                                                 CaveOutput& liveOutput,
                                                 const CaveRules& rules,
                                                 int x, int y, uint64_t seed);

// Metadata helpers
COLONY_API const char* caveZoneName(CaveZone zone);
COLONY_API const char* caveSurfaceName(CaveSurface surface);
COLONY_API const char* featureKindName(FeatureKind kind);
COLONY_API const char* lightKindName(CaveLightKind kind);
COLONY_API const char* fogKindName(CaveFogKind kind);
COLONY_API const char* propAnchorName(PropAnchor anchor);
COLONY_API const char* terrainName(CellTerrain terrain);
COLONY_API const char* roofName(CellRoof roof);

// Export full deterministic JSON for Blender preview & tooling.
COLONY_API std::string toJson(const CaveOutput& output, const CaveRules& rules, const CaveMapInput* originalInput = nullptr);

}  // namespace caves
}  // namespace colony
