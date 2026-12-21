#pragma once

// Procedural ruins and wrecks generator for CRASHLANDED (colony::ruins, Pass 1).
//
// Plain C++20, no Unreal code, no exceptions, no RTTI, unity-build safe.
// Deterministic across platforms via colony::Rng (own stream per pass).
// All numbers are loaded from RuinRules.json, ruin_textures.json, and ruin_props.json.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "ColonySim/Api.h"

namespace colony {
namespace ruins {

enum class RuinKind : uint8_t {
    LegacyRuin = 0,
    ColonyHouse,
    PreWarBunker,
    OvergrownTemple,
    IndustrialYard,
    DerelictOutpost,
    CrashSite,
    VehicleWreck,
    MechWreck,
    BattlefieldRemnant,
    Count
};

enum class EraKind : uint8_t {
    PreLattice = 0,
    Lattice,
    EarlyFray,
    RecentReach,
    Count
};

enum class DamagedMaterialFlag : uint8_t {
    None = 0,
    Damaged = 1,
    Burnt = 2
};

struct COLONY_API TerrainGrid {
    int width_ = 0;
    int height_ = 0;
    float cellSizeM_ = 1.0f;
    float windDirDeg_ = 235.0f;
    std::vector<float> heights_;     // width_ * height_, ground elevation in metres
    std::vector<float> moisture_;    // width_ * height_, [0..1]
    std::vector<uint8_t> waterMask_; // width_ * height_, 1 = water/shallow/deep
    std::vector<uint8_t> roadMask_;  // width_ * height_, 1 = road/pavement
    std::vector<uint8_t> cliffMask_; // width_ * height_, 1 = rock/cliff/impassable

    bool inBounds(int x, int y) const { return x >= 0 && x < width_ && y >= 0 && y < height_; }
    size_t idx(int x, int y) const { return static_cast<size_t>(y * width_ + x); }
    float heightAtCell(int x, int y) const;
    float heightAtWorld(float wx, float wy) const;
    float moistureAtCell(int x, int y) const;
    float slopeDegAtCell(int x, int y) const;
};

struct COLONY_API PropDef {
    std::string kind_;
    int index_ = -1;
    std::string group_;
    std::string source_;
    std::string meshPath_;
    float sizeX_ = 1.0f;
    float sizeY_ = 1.0f;
    float sizeZ_ = 1.0f;
    DamagedMaterialFlag damagedMaterial_ = DamagedMaterialFlag::None;
};

struct COLONY_API TextureGroupDef {
    std::string name_;
    std::vector<std::string> layers_;
    float patchSpanM_ = 18.0f;
    float detailSpanM_ = 7.0f;
};

struct COLONY_API EraProfile {
    EraKind kind_ = EraKind::EarlyFray;
    std::string id_;
    std::string label_;
    int yearMin_ = 6312;
    int yearMax_ = 6580;
    float ageMin_ = 0.25f;
    float ageMax_ = 0.6f;
    std::vector<std::string> defaultMaterials_;
    std::string surfacePool_;
    std::string floorSurface_;
    float overgrowthMult_ = 1.0f;
    float rebarChance_ = 0.2f;
    float fireChance_ = 0.4f;
};

struct COLONY_API MaterialProfile {
    std::string defName_;
    std::string wallDef_ = "Wall";
    std::string floorDef_ = "StoneTile";
    std::string surfaceGroup_ = "weathered_concrete";
    std::string rubbleGroup_ = "rubble_concrete";
    float decayResistance_ = 0.75f;
    float flammability_ = 0.0f;
    bool hasRebar_ = false;
    float hpFactor_ = 1.0f;
};

struct COLONY_API ArchetypeProfile {
    RuinKind kind_ = RuinKind::LegacyRuin;
    std::string id_;
    std::string label_;
    int weight_ = 10;
    EraKind era_ = EraKind::EarlyFray;
    std::vector<std::string> materials_;
    int footprintMinW_ = 8;
    int footprintMinH_ = 8;
    int footprintMaxW_ = 14;
    int footprintMaxH_ = 12;
    float maxRiseM_ = 1.5f;
    std::string lootTable_;
    float lootChance_ = 0.5f;
    float ancientDangerChance_ = 0.0f;
};

struct COLONY_API RuinRules {
    int version_ = 1;
    // Placement
    int minMapSize_ = 256;
    int edgeMarginM_ = 12;
    float centreClearRadiusM_ = 45.0f;
    float minSiteSpacingM_ = 25.0f;
    float maxSlopeDeg_ = 18.0f;
    int ruinSitesPerCells_ = 32000;
    int maxSitesPerMap_ = 14;
    int minSitesPerMap_ = 4;
    int placementAttempts_ = 80;
    float cellSizeM_ = 1.0f;
    float storeyHeightM_ = 3.0f;
    float wallThicknessM_ = 0.25f;
    float defaultWindDirDeg_ = 235.0f;

    // Legacy MapFeatures compatibility
    std::string legacyWallDef_ = "AncientWall";
    int legacyWallMaxHp_ = 200;
    int legacyKeepPercent_ = 68;
    int legacyMinW_ = 7;
    int legacyMaxW_ = 13;
    int legacyMinH_ = 6;
    int legacyMaxH_ = 10;
    float legacyMaxRiseM_ = 1.5f;
    int legacyDoorGapWidth_ = 2;
    int legacyDoorGapCount_ = 2;
    float legacyPartitionChance_ = 0.5f;

    // RimWorld stats baseline
    int wallBaseHp_ = 300;
    int ancientWallHp_ = 200;
    int doorBaseHp_ = 160;
    int autodoorHp_ = 160;
    int columnHp_ = 200;
    int barricadeHp_ = 300;
    int sandbagsHp_ = 300;
    int roofHp_ = 60;
    int cryptosleepCasketHp_ = 250;
    int table1x2Hp_ = 75;
    int table2x2Hp_ = 100;
    int bedHp_ = 140;
    int shelfHp_ = 100;
    int batteryHp_ = 150;
    int generatorHp_ = 100;
    int miniTurretHp_ = 100;
    int autocannonTurretHp_ = 380;
    int shipChunkHp_ = 300;
    float roofSupportSpanM_ = 6.0f;

    // Collapse physics
    float cornerStiffnessBonus_ = 0.42f;
    float junctionStiffnessBonus_ = 0.34f;
    float columnSupportBonus_ = 0.25f;
    float freeEndPenalty_ = 0.18f;
    float isolatedPenalty_ = 0.32f;
    int epicentreMinCount_ = 1;
    int epicentreMaxCount_ = 3;
    float epicentreRadiusMinM_ = 2.4f;
    float epicentreRadiusMaxM_ = 5.2f;
    float minStandingHeightM_ = 0.55f;
    float fullWallHeightM_ = 3.0f;
    float roofSupportMinWallHeightM_ = 2.1f;
    float minHpFraction_ = 0.18f;
    float maxHpFraction_ = 0.9f;
    float rubbleOutwardBiasM_ = 0.85f;
    float rubbleSpreadJitterM_ = 0.35f;
    float rubblePerFallenWallChance_ = 0.82f;
    float rebarMinWallHeightM_ = 0.65f;
    float rebarMaxWallHeightM_ = 2.45f;
    float floorBreakNearFallenChance_ = 0.68f;
    float floorBreakBaseChance_ = 0.14f;
    float roofCollapsedSlabChance_ = 0.38f;

    // Weathering & overgrowth
    float mossMinAge_ = 0.18f;
    float fernMinAge_ = 0.32f;
    float vineMinAge_ = 0.46f;
    float rootMinAge_ = 0.60f;
    float treeThroughFloorMinAge_ = 0.68f;
    float treeWallClearanceM_ = 1.5f;
    float sootPlumeLengthM_ = 4.2f;
    float sootPlumeWidthM_ = 2.6f;
    float windDriftChance_ = 0.52f;
    float windDriftOffsetM_ = 0.68f;
    float puddleMinMoisture_ = 0.35f;
    float puddleChanceUnroofed_ = 0.22f;
    float puddleLiftM_ = 0.012f;
    float decalLiftM_ = 0.015f;
    float maxSootOnBurntWreck_ = 0.92f;

    // Crash site
    float trenchLengthMinM_ = 16.0f;
    float trenchLengthMaxM_ = 28.0f;
    float trenchWidthMinM_ = 3.8f;
    float trenchWidthMaxM_ = 6.4f;
    float trenchDepthMinM_ = 0.55f;
    float trenchDepthMaxM_ = 1.25f;
    float bermHeightMinM_ = 0.22f;
    float bermHeightMaxM_ = 0.48f;
    int debrisCountMin_ = 12;
    int debrisCountMax_ = 24;
    float debrisSpreadAngleDeg_ = 28.0f;
    float hullPitchMinDeg_ = 5.0f;
    float hullPitchMaxDeg_ = 13.0f;
    float hullRollMinDeg_ = 8.0f;
    float hullRollMaxDeg_ = 22.0f;
    float hullSinkMinM_ = 0.18f;
    float hullSinkMaxM_ = 0.42f;

    // Vehicle wreck
    float vehRollMinDeg_ = 10.0f;
    float vehRollMaxDeg_ = 170.0f;
    float vehPitchMinDeg_ = 3.0f;
    float vehPitchMaxDeg_ = 16.0f;
    float vehSinkMinM_ = 0.06f;
    float vehSinkMaxM_ = 0.20f;
    float vehScorchRadiusM_ = 3.6f;
    float vehDetachedTireChance_ = 0.65f;
    int vehSlagCountMin_ = 3;
    int vehSlagCountMax_ = 7;

    // Mech wreck
    float mechSinkFracMin_ = 0.16f;
    float mechSinkFracMax_ = 0.34f;
    float mechPitchMinDeg_ = 12.0f;
    float mechPitchMaxDeg_ = 36.0f;
    float mechRollMinDeg_ = 15.0f;
    float mechRollMaxDeg_ = 58.0f;
    float mechHollowDepthM_ = 0.35f;
    float mechHollowRadiusM_ = 2.6f;
    float mechScorchRadiusM_ = 3.4f;
    int mechSlagCountMin_ = 4;
    int mechSlagCountMax_ = 9;

    // Battlefield
    int bfCraterCountMin_ = 2;
    int bfCraterCountMax_ = 5;
    float bfCraterRadiusMinM_ = 1.8f;
    float bfCraterRadiusMaxM_ = 3.2f;
    float bfCraterDepthMinM_ = 0.35f;
    float bfCraterDepthMaxM_ = 0.72f;
    int bfBarricadeSegMin_ = 5;
    int bfBarricadeSegMax_ = 11;
    float bfTurretChance_ = 0.65f;
    float bfDownedUnitChance_ = 0.55f;

    // Tables loaded from JSON
    std::map<EraKind, EraProfile> eras_;
    std::map<std::string, MaterialProfile> materials_;
    std::vector<ArchetypeProfile> archetypes_;
    std::vector<PropDef> props_;
    std::map<std::string, int> propByKind_;
    std::map<std::string, std::vector<int>> propsByGroup_;
    std::map<std::string, TextureGroupDef> textureGroups_;
    std::map<std::string, std::vector<std::string>> overlayDecals_;
    std::vector<std::string> allTextureLayers_;
    float texturePatchMetres_ = 18.0f;

    bool valid_ = false;
};

struct COLONY_API PlacedWall {
    std::string defName_;
    std::string stuffDef_;
    int cellX_ = 0;
    int cellY_ = 0;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float z_ = 0.0f;
    float heightM_ = 3.0f;
    float thicknessM_ = 0.25f;
    int hp_ = 200;
    int maxHp_ = 200;
    std::string surfaceGroup_;
    std::string surfaceVariant_;
    float moss_ = 0.0f;
    float wet_ = 0.0f;
    float soot_ = 0.0f;
    bool isCorner_ = false;
    bool isJunction_ = false;
    bool isSealedVault_ = false;
    bool hasRebar_ = false;
    bool unowned_ = true;
};

struct COLONY_API PlacedFloor {
    std::string floorDef_;
    int cellX_ = 0;
    int cellY_ = 0;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float z_ = 0.0f;
    bool intact_ = true;
    bool cracked_ = false;
    bool roofed_ = false;
    std::string surfaceGroup_;
    std::string surfaceVariant_;
    float moss_ = 0.0f;
    float wet_ = 0.0f;
    float soot_ = 0.0f;
};

struct COLONY_API PlacedRoof {
    int cellX_ = 0;
    int cellY_ = 0;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float z_ = 3.0f;
    float sagDeg_ = 0.0f;
    std::string stuffDef_;
    std::string surfaceVariant_;
    int hp_ = 60;
    int maxHp_ = 60;
};

struct COLONY_API PlacedThing {
    std::string defName_;
    std::string stuffDef_;
    int cellX_ = 0;
    int cellY_ = 0;
    int sizeX_ = 1;
    int sizeY_ = 1;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float z_ = 0.0f;
    float yawDeg_ = 0.0f;
    int hp_ = 100;
    int maxHp_ = 100;
    bool blocksWalk_ = true;
    bool unowned_ = true;
    DamagedMaterialFlag damagedMaterial_ = DamagedMaterialFlag::Damaged;
};

struct COLONY_API PlacedProp {
    int propIndex_ = -1;
    std::string propKind_;
    std::string group_;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float z_ = 0.0f;
    float yawDeg_ = 0.0f;
    float pitchDeg_ = 0.0f;
    float rollDeg_ = 0.0f;
    float sx_ = 1.0f;
    float sy_ = 1.0f;
    float sz_ = 1.0f;
    float sinkM_ = 0.0f;
    float moss_ = 0.0f;
    float wet_ = 0.0f;
    float soot_ = 0.0f;
    float rust_ = 0.0f;
    DamagedMaterialFlag damagedMaterial_ = DamagedMaterialFlag::None;
    std::string surfaceVariant_;
    bool isOverlay_ = false;     // decals, puddles, soot, moss patches, wall-attached vines, rebar
    bool wallAttached_ = false;  // mounted on wall top or wall face
    bool blocksWalk_ = false;
};

struct COLONY_API TrenchCarve {
    int cellX_ = 0;
    int cellY_ = 0;
    float deltaZ_ = 0.0f;  // negative = gouge/crater, positive = displaced berm
    float scorch_ = 0.0f;  // [0..1]
};

struct COLONY_API LootHook {
    std::string lootTable_;
    int cellX_ = 0;
    int cellY_ = 0;
    float x_ = 0.0f;
    float y_ = 0.0f;
    float z_ = 0.0f;
    float pointsHint_ = 150.0f;
    bool sealed_ = false;
};

struct COLONY_API DangerRoomHook {
    std::string lootTable_ = "AncientDanger";
    int originX_ = 0;
    int originY_ = 0;
    int width_ = 0;
    int height_ = 0;
    int casketCount_ = 0;
    int breachCellX_ = 0;
    int breachCellY_ = 0;
};

struct COLONY_API RuinSite {
    int id_ = 0;
    uint64_t seed_ = 0;
    RuinKind kind_ = RuinKind::LegacyRuin;
    EraKind era_ = EraKind::EarlyFray;
    std::string materialDef_;
    float age01_ = 0.5f;
    int originX_ = 0;
    int originY_ = 0;
    int width_ = 0;
    int height_ = 0;
    float centerX_ = 0.0f;
    float centerY_ = 0.0f;
    float baseElevation_ = 0.0f;
    float approachYawDeg_ = 0.0f;
    float windDirDeg_ = 235.0f;
    std::string primarySurfaceGroup_;
    std::vector<PlacedWall> walls_;
    std::vector<PlacedFloor> floors_;
    std::vector<PlacedRoof> roofs_;
    std::vector<PlacedThing> things_;
    std::vector<PlacedProp> props_;
    std::vector<TrenchCarve> carves_;
    std::vector<LootHook> lootHooks_;
    std::vector<DangerRoomHook> dangerHooks_;
};

struct COLONY_API SiteRequest {
    bool forceKind_ = false;
    RuinKind kind_ = RuinKind::ColonyHouse;
    bool forceEra_ = false;
    EraKind era_ = EraKind::EarlyFray;
    bool forceAge_ = false;
    float age01_ = 0.5f;
    bool forceMaterial_ = false;
    std::string materialDef_;
    bool forceOrigin_ = false;
    int originX_ = 0;
    int originY_ = 0;
    bool allowSmallMap_ = false;
};

struct COLONY_API RuinPlan {
    uint64_t seed_ = 0;
    int mapWidth_ = 0;
    int mapHeight_ = 0;
    float windDirDeg_ = 235.0f;
    std::vector<RuinSite> sites_;
    int totalWalls_ = 0;
    int totalFloors_ = 0;
    int totalRoofs_ = 0;
    int totalThings_ = 0;
    int totalProps_ = 0;
    int totalCarves_ = 0;
    int totalLootHooks_ = 0;
    int totalDangerHooks_ = 0;
};

// Metadata helpers
COLONY_API const char* ruinKindName(RuinKind kind);
COLONY_API bool parseRuinKind(const std::string& name, RuinKind& out);
COLONY_API const char* eraKindName(EraKind era);
COLONY_API bool parseEraKind(const std::string& name, EraKind& out);
COLONY_API const char* damagedMaterialName(DamagedMaterialFlag flag);

// Load rules, textures, and props from JSON files (no exceptions; returns false on error).
COLONY_API bool loadRules(const std::string& rulesPath,
                          const std::string& texturesPath,
                          const std::string& propsPath,
                          RuinRules& outRules,
                          std::string* outError = nullptr);

// Surface variant query: blends 6-10 scans over 18 m world patches, deterministic from world coords + seed.
COLONY_API std::string pickSurfaceVariant(const RuinRules& rules,
                                          const std::string& groupName,
                                          float wx,
                                          float wy,
                                          uint64_t seed);

// Effective ground elevation after applying any TrenchCarve height deltas on a site.
COLONY_API float effectiveGroundHeight(const TerrainGrid& grid,
                                       const std::vector<TrenchCarve>& carves,
                                       float wx,
                                       float wy);

// Generate a single ruin/wreck site at a requested or auto-found flat clearing.
COLONY_API bool generateSite(const TerrainGrid& grid,
                             const RuinRules& rules,
                             uint64_t seed,
                             const SiteRequest& request,
                             RuinSite& outSite);

// Scatter multiple varied ruins and wrecks across a full map (avoiding water, roads, cliffs, centre spawn).
COLONY_API RuinPlan generateMapRuins(const TerrainGrid& grid,
                                     const RuinRules& rules,
                                     uint64_t seed,
                                     int requestedSiteCount = 0);

// Deterministic JSON export for Blender previewer and downstream Unreal/sim tools.
COLONY_API std::string toJson(const RuinPlan& plan, const TerrainGrid* optionalGrid = nullptr);

}  // namespace ruins
}  // namespace colony
