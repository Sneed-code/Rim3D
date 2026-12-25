#pragma once

// Procedural tropical forest and jungle generator for CRASHLANDED (colony::forest).
// Plain C++20, no Unreal code, no exceptions, no RTTI. Deterministic via colony::Rng and splitMix64.
//
// Six seeded passes (each on its own RNG stream):
//   1. Site & ecology analysis: slope, aspect (+Y north sunny), moisture, distances, stand classification,
//      succession age patches, and clearing-to-forest edge bands.
//   2. Treefall gaps: natural giant-tree collapse sites in mature/old-growth forest (stump, root plate,
//      fallen trunk, shattered branches, sunlit gap mask).
//   3. Canopy strata: Emergent -> Canopy -> SubCanopy sim plants with spacing, walkability, and shade stamping.
//   4. Understory & ground plants: shade/light/gap/edge-modulated sim plants (ferns, alocasia, bushes, vines, grass).
//   5. Cosmetic dressing (32 m chunks): tree-anchored pieces (buttress roots, mangrove stilts, epiphytes,
//      bracket fungi, climbing/hanging lianas, trunk moss) + floor pieces (fallen logs, stumps, branches,
//      leaf litter decals, moss mounds, canopy rocks, bamboo debris, coastal drift).
//   6. Floor surface blends: 6 forest-floor variantGroups (8-variant smooth SurfaceBlend matching TerrainDress).

#include "ColonySim/Api.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace colony {
namespace forest {

static constexpr int kForestChunkSize = 32;
static constexpr size_t kMaxSurfaceVariants = 8;

enum class TerrainKind : uint8_t {
    Water = 0,
    Sand = 1,
    Soil = 2,
    Rock = 3,
    RoughStone = 4,
    ShallowWater = 5,
    Marsh = 6,
    Mud = 7
};

enum class StandKind : uint8_t {
    Clearing = 0,
    ForestEdge,
    PrimaryRainforest,
    SecondaryRegrowth,
    OldGrowthEmergent,
    BambooGrove,
    PalmCoast,
    MangroveSwamp,
    RiverGallery,
    CloudForest,
    RangePineRidge,
    Count
};

inline constexpr size_t kStandCount = static_cast<size_t>(StandKind::Count);

enum class ForestLayer : uint8_t {
    Emergent = 0,
    Canopy,
    SubCanopy,
    Understory,
    Ground,
    Count
};

inline constexpr size_t kLayerCount = static_cast<size_t>(ForestLayer::Count);

enum class FloorSurface : uint8_t {
    LitterDry = 0,
    LitterWet,
    MudSwamp,
    MossFloor,
    RootsFloor,
    PineNeedles,
    Count
};

inline constexpr size_t kFloorSurfaceCount = static_cast<size_t>(FloorSurface::Count);

enum class PropGroup : uint8_t {
    ButtressRoot = 0,
    MangroveRoot,
    FallenLog,
    TreeStump,
    DeadfallBranch,
    LianaVine,
    Epiphyte,
    BracketFungi,
    TrunkMoss,
    LeafLitterDecal,
    UnderstoryAccent,
    CanopyRock,
    BambooDebris,
    CoastalDrift,
    Count
};

inline constexpr size_t kPropGroupCount = static_cast<size_t>(PropGroup::Count);

enum class AttachMode : uint8_t {
    Ground = 0,
    TrunkBase,
    TrunkSide,
    CanopyHang,
    LogTop
};

struct COLONY_API ForestCover {
    uint8_t bareRock = 0;
    uint8_t scree = 0;
    uint8_t moss = 0;
    uint8_t fern = 0;
    uint8_t grass = 0;
    uint8_t wet = 0;
};

struct COLONY_API SurfaceBlend {
    uint8_t count = 0;
    std::array<uint8_t, kMaxSurfaceVariants> weights{};

    uint8_t dominant() const {
        uint8_t best = 0;
        for (uint8_t i = 1; i < count; ++i) {
            if (weights[i] > weights[best]) {
                best = i;
            }
        }
        return best;
    }

    int activeCount(uint8_t minWeight = 16) const {
        int active = 0;
        for (uint8_t i = 0; i < count; ++i) {
            if (weights[i] >= minWeight) {
                ++active;
            }
        }
        return active;
    }

    bool operator==(const SurfaceBlend&) const = default;
};

struct COLONY_API PropMeta {
    std::string kind;
    PropGroup group = PropGroup::DeadfallBranch;
    float sizeX = 1.0f;
    float sizeY = 1.0f;
    float sizeZ = 1.0f;
    std::string meshPath;
};

struct COLONY_API PlantSpec {
    std::string defName;
    bool isTree = false;
    ForestLayer layer = ForestLayer::Ground;
    float trunkRadius = 0.0f;
    float trunkHeight = 0.0f;
    float crownRadius = 0.4f;
    float crownHeight = 0.5f;
    float heightFactor = 1.0f;   // share of the layer's height range this species reaches
    float fertilityMin = 0.0f;
    float growDays = 3.0f;
};

struct COLONY_API WeightedChoice {
    uint16_t id = 0;
    float weight = 0.0f;
};

struct COLONY_API StandRule {
    float canopyChance = 0.0f;
    float subCanopyChance = 0.0f;
    float understoryChance = 0.0f;
    float groundChance = 0.0f;
    float emergentFactor = 0.0f;
    FloorSurface floorSurface = FloorSurface::LitterDry;
    std::vector<WeightedChoice> canopyWeights;
    std::vector<WeightedChoice> subCanopyWeights;
    std::vector<WeightedChoice> understoryWeights;
    std::vector<WeightedChoice> groundWeights;
};

struct COLONY_API FloorSurfaceGroupRule {
    float patchSpanM = 24.0f;
    float detailSpanM = 10.0f;
    std::vector<std::string> layers;
};

struct COLONY_API ForestRules {
    int version = 1;

    // climate
    float sunnyDirX = 0.0f;
    float sunnyDirY = 1.0f;
    float aspectWarmthGain = 0.0f;
    float aspectMoistureGain = 0.0f;
    float coastMaxAltM = 0.0f;
    float coastMaxWaterDistM = 0.0f;
    float mangroveMaxAltM = 0.0f;
    float mangroveMaxBrackishDistM = 0.0f;
    float riverMaxFreshDistM = 0.0f;
    float cloudForestMinAltM = 0.0f;
    float pineRidgeMinAltM = 0.0f;
    float pineRidgeMinGrade = 0.0f;
    float pineRidgeMinAspectWarmth = 0.0f;
    float maxTreeGrade = 0.0f;
    float maxShrubGrade = 0.0f;
    float maxPropGrade = 0.0f;
    float waterTableMoistureM = 1.0f;
    float windDirX = 0.86f;            // where the trade wind blows to; mountain trees flag this way
    float windDirY = -0.51f;
    float treeLineAltM = 34.0f;        // no canopy trees above this
    float treeLineFadeM = 8.0f;        // trees thin out over this band below the tree line
    float cloudStuntAtLine = 0.42f;    // tree height share left at the tree line
    float cloudWindLeanDeg = 13.0f;    // lean at the tree line

    // patches
    float clearingSpanM = 64.0f;
    float clearingDetailSpanM = 22.0f;
    float clearingOpenShare = 0.32f;
    float edgeWidthM = 7.5f;
    float successionSpanM = 78.0f;
    float successionDetailSpanM = 26.0f;
    float oldGrowthThreshold = 0.70f;
    float matureThreshold = 0.42f;
    float secondaryThreshold = 0.18f;
    float bambooSpanM = 34.0f;
    float bambooThreshold = 0.74f;
    float bambooMinMoisture = 0.46f;
    float bambooMinFertility = 0.70f;
    float bambooMaxAltM = 15.0f;
    float bambooMaxGrade = 0.38f;

    // treefall gaps
    int gapGridStepM = 28;
    float gapChanceMature = 0.0f;
    float gapChanceOldGrowth = 0.0f;
    float gapChanceCloudForest = 0.0f;
    float gapMinRadiusM = 5.0f;
    float gapMaxRadiusM = 9.5f;
    float gapLogLengthMinM = 7.5f;
    float gapLogLengthMaxM = 14.0f;
    float gapLogScaleMin = 1.15f;
    float gapLogScaleMax = 1.65f;
    float gapSaplingFlushDensity = 0.5f;
    float gapSaplingGrowthMin = 0.12f;
    float gapSaplingGrowthMax = 0.48f;
    int gapDeadfallMin = 4;
    int gapDeadfallMax = 8;
    float gapMinPathClearanceM = 4.0f;
    float gapMinWaterClearanceM = 3.0f;

    // walkability
    float pathTreeClearanceM = 1.6f;
    float pathPropClearanceM = 0.8f;
    float footprintTreeClearanceM = 1.8f;
    float footprintPropClearanceM = 0.9f;
    float maxMapTreeShare = 0.22f;
    float maxClearingPropHeightM = 0.15f;
    float minLogSpacingM = 5.5f;
    float minBoulderSpacingM = 4.5f;
    float minStumpSpacingM = 5.0f;
    float minFloorPropSpacingM = 0.75f;

    // layers
    float emergentMinSpacingM = 11.5f;
    float emergentShadeRadiusM = 6.5f;
    float emergentShadeStrength = 0.62f;
    float emergentMinFertility = 0.85f;
    float emergentMaxGrade = 0.40f;
    float emergentBaseChance = 0.14f;
    float emergentOldGrowthBoost = 2.1f;
    float emergentMoistureBoost = 0.45f;
    float emergentHeightMinM = 15.0f;
    float emergentHeightMaxM = 21.0f;
    float emergentCrownMinM = 4.4f;
    float emergentCrownMaxM = 6.2f;
    float trunkScaleMax = 1.35f;       // tall trees thicken only this far, so a trunk stays inside its cell ring
    float crownAspectMin = 0.78f;      // crown width varies on its own, so no two crowns are the same ball
    float crownAspectMax = 1.28f;

    float canopyMinSpacingM = 3.2f;
    float canopyShadeRadiusM = 3.8f;
    float canopyShadeStrength = 0.52f;
    float canopyMaxGrade = 0.58f;
    float canopyHeightMinM = 6.5f;
    float canopyHeightMaxM = 12.5f;
    float canopyCrownMinM = 2.0f;
    float canopyCrownMaxM = 3.8f;

    float subCanopyMinSpacingM = 1.8f;
    float bambooMinSpacingM = 1.25f;
    float subCanopyShadeRadiusM = 2.0f;
    float subCanopyShadeStrength = 0.30f;
    float subCanopyMaxGrade = 0.62f;
    float subCanopyHeightMinM = 2.8f;
    float subCanopyHeightMaxM = 6.0f;
    float subCanopyCrownMinM = 0.9f;
    float subCanopyCrownMaxM = 1.9f;

    float understoryBaseDensity = 0.34f;
    float understoryEdgeBoost = 1.85f;
    float understoryGapBoost = 1.55f;
    float understoryDeepShadeFactor = 0.78f;
    float deepShadeStart = 0.55f;

    float groundBaseDensity = 0.44f;
    float groundGrassShadeSuppression = 0.88f;
    float groundMossShadeBoost = 1.95f;
    float groundFernShadeBoost = 1.50f;

    // dressing
    int chunkSizeM = kForestChunkSize;

    int buttressEmergentMin = 4;
    int buttressEmergentMax = 6;
    float buttressCanopyChance = 0.42f;
    int buttressCanopyMin = 2;
    int buttressCanopyMax = 4;
    float buttressScaleMin = 0.85f;
    float buttressScaleMax = 1.35f;
    float buttressSinkFrac = 0.16f;
    std::vector<uint16_t> buttressKinds;

    int mangroveArchMin = 4;
    int mangroveArchMax = 6;
    int mangrovePneumMin = 2;
    int mangrovePneumMax = 4;
    float mangroveScaleMin = 0.80f;
    float mangroveScaleMax = 1.25f;
    float mangroveSinkFrac = 0.20f;
    std::vector<uint16_t> mangroveKinds;

    int lianaEmergentMin = 2;
    int lianaEmergentMax = 5;
    float lianaCanopyClimbChance = 0.36f;
    float lianaCanopyHangChance = 0.26f;
    float lianaEdgeChance = 0.48f;
    float lianaMinMoisture = 0.30f;
    float lianaScaleMin = 0.75f;
    float lianaScaleMax = 1.30f;
    std::vector<uint16_t> lianaKinds;

    int epiphyteEmergentMin = 3;
    int epiphyteEmergentMax = 6;
    float epiphyteCanopyChance = 0.38f;
    float epiphyteCloudBoost = 1.85f;
    float epiphyteMinMoisture = 0.35f;
    float epiphyteHeightFracMin = 0.35f;
    float epiphyteHeightFracMax = 0.85f;
    float epiphyteScaleMin = 0.70f;
    float epiphyteScaleMax = 1.25f;
    std::vector<uint16_t> epiphyteKinds;

    float fungiTrunkChance = 0.28f;
    float fungiLogChance = 0.65f;
    float fungiCloudLichenBoost = 1.75f;
    float fungiMinMoisture = 0.38f;
    float fungiHeightFracMin = 0.12f;
    float fungiHeightFracMax = 0.55f;
    float fungiScaleMin = 0.70f;
    float fungiScaleMax = 1.30f;
    std::vector<uint16_t> fungiKinds;

    float trunkMossBaseChance = 0.52f;
    float trunkMossFloorChance = 0.042f;
    float trunkMossCloudBoost = 2.2f;
    float trunkMossMinShade = 0.22f;
    float trunkMossScaleMin = 0.75f;
    float trunkMossScaleMax = 1.35f;
    float trunkMossSinkFrac = 0.18f;
    std::vector<uint16_t> trunkMossKinds;

    float fallenLogChance = 0.0085f;
    float fallenLogOldGrowthBoost = 2.0f;
    float fallenLogMaxGrade = 0.26f;
    float fallenLogScaleMin = 0.70f;
    float fallenLogScaleMax = 1.25f;
    float fallenLogSinkFrac = 0.24f;
    std::vector<uint16_t> fallenLogKinds;

    float stumpChance = 0.0075f;
    float stumpOldGrowthBoost = 1.8f;
    float stumpMaxGrade = 0.32f;
    float stumpScaleMin = 0.65f;
    float stumpScaleMax = 1.15f;
    float stumpSinkFrac = 0.22f;
    std::vector<uint16_t> stumpKinds;

    float branchChance = 0.036f;
    float branchMaxGrade = 0.42f;
    float branchScaleMin = 0.70f;
    float branchScaleMax = 1.30f;
    float branchSinkFrac = 0.18f;
    std::vector<uint16_t> branchKinds;

    float litterChance = 0.075f;
    float litterMaxGrade = 0.48f;
    float litterScaleMin = 0.80f;
    float litterScaleMax = 1.35f;
    float litterSinkFrac = 0.05f;
    std::vector<uint16_t> litterKinds;

    float accentChance = 0.052f;
    float accentEdgeBoost = 1.8f;
    float accentMaxGrade = 0.48f;
    float accentScaleMin = 0.70f;
    float accentScaleMax = 1.20f;
    float accentSinkFrac = 0.14f;
    std::vector<uint16_t> accentKinds;

    float rockChance = 0.011f;
    float rockSlopeBoost = 1.8f;
    float rockMaxGrade = 0.56f;
    float rockScaleMin = 0.55f;
    float rockScaleMax = 1.10f;
    float rockSinkFrac = 0.26f;
    std::vector<uint16_t> rockKinds;

    float bambooDebrisChance = 0.068f;
    float bambooDebrisMaxGrade = 0.36f;
    float bambooDebrisScaleMin = 0.75f;
    float bambooDebrisScaleMax = 1.25f;
    float bambooDebrisSinkFrac = 0.16f;
    std::vector<uint16_t> bambooDebrisKinds;

    float coastalDriftChance = 0.032f;
    float coastalDriftMaxGrade = 0.30f;
    float coastalDriftScaleMin = 0.75f;
    float coastalDriftScaleMax = 1.25f;
    float coastalDriftSinkFrac = 0.22f;
    std::vector<uint16_t> coastalDriftKinds;

    // floor surfaces
    float surfaceBlendSharpness = 6.5f;
    float surfaceSlopeWeight = 0.09f;
    float surfaceWetWeight = 0.10f;
    float surfaceShadeWeight = 0.09f;
    std::array<FloorSurfaceGroupRule, kFloorSurfaceCount> floorGroups;

    // tables populated from JSON
    std::array<StandRule, kStandCount> stands;
    std::vector<PlantSpec> plantSpecs;
    std::vector<PropMeta> propCatalog;

    // cached special plant IDs resolved on load
    uint16_t plantKapok = 0;
    uint16_t plantCecropia = 0;
    uint16_t plantTeak = 0;
    uint16_t plantMangrove = 0;
    uint16_t plantBamboo = 0;
    uint16_t plantPalm = 0;
    uint16_t plantPine = 0;
    uint16_t plantCloudLaurel = 0;
    uint16_t plantGrass = 0;
    uint16_t plantMoss = 0;
    uint16_t plantFern = 0;
    uint16_t plantAlocasia = 0;
    uint16_t plantBush = 0;

    int findPlantId(const std::string& defName) const;
    int findPropId(const std::string& kind) const;
};

struct COLONY_API ForestMapInput {
    int width = 0;
    int height = 0;
    uint64_t seed = 1;
    std::string biome = "TropicalRainforest";
    std::vector<TerrainKind> terrain;
    std::vector<float> elevation;
    std::vector<uint8_t> runoff;
    std::vector<float> fertility;
    std::vector<ForestCover> cover;
    std::vector<uint8_t> brackishMask;
    std::vector<uint8_t> pathMask;
    std::vector<uint8_t> footprintMask;
    // A planned map's clearings (docs/design/start-location.md): 100 no trees but the odd one, -100 thick jungle, empty none.
    std::vector<int8_t> open;
};

struct COLONY_API SimPlantInstance {
    int cellX = 0;
    int cellY = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    uint16_t plantId = 0;
    ForestLayer layer = ForestLayer::Ground;
    StandKind stand = StandKind::PrimaryRainforest;
    float growth = 1.0f;
    uint32_t ageHours = 0;
    float yawDeg = 0.0f;
    float leanDeg = 0.0f;
    float scale = 1.0f;
    float trunkRadius = 0.0f;
    float trunkHeight = 0.0f;
    float crownRadius = 0.0f;
    float crownHeight = 0.0f;
    bool isTree = false;

    bool operator==(const SimPlantInstance&) const = default;
};

struct COLONY_API ForestPiece {
    uint16_t kind = 0;
    PropGroup group = PropGroup::DeadfallBranch;
    AttachMode attach = AttachMode::Ground;
    int32_t parentTree = -1;
    uint8_t flags = 0;  // bit 0 = mirror local X
    uint8_t moss = 0;
    uint8_t wet = 0;
    uint8_t weather = 0;
    uint8_t tint = 128;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float yawDeg = 0.0f;
    float leanDeg = 0.0f;
    float sx = 1.0f;
    float sy = 1.0f;
    float sz = 1.0f;

    bool operator==(const ForestPiece&) const = default;
};

struct COLONY_API ForestChunk {
    int cx = 0;
    int cy = 0;
    uint32_t version = 1;
    std::vector<ForestPiece> pieces;

    bool operator==(const ForestChunk&) const = default;
};

struct COLONY_API TreefallGap {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float radiusM = 0.0f;
    float fallYawDeg = 0.0f;
    float logLengthM = 0.0f;
    StandKind stand = StandKind::PrimaryRainforest;

    bool operator==(const TreefallGap&) const = default;
};

struct COLONY_API ForestStats {
    double totalMs = 0.0;
    std::array<double, 6> passMs{};
    size_t totalPlants = 0;
    size_t totalTrees = 0;
    size_t totalProps = 0;
    size_t totalGaps = 0;
    float treeShare = 0.0f;
    std::array<size_t, kLayerCount> plantsByLayer{};
    std::array<size_t, kStandCount> cellsByStand{};
    std::array<size_t, kStandCount> treesByStand{};
    // Share of a stand's cells with a solid trunk in them (what a walking pawn has to go round).
    float blockedShare(StandKind stand) const {
        const size_t cells = cellsByStand[static_cast<size_t>(stand)];
        return cells == 0 ? 0.0f
                          : static_cast<float>(treesByStand[static_cast<size_t>(stand)]) / static_cast<float>(cells);
    }
    std::array<size_t, kPropGroupCount> propsByGroup{};
};

struct COLONY_API ForestResult {
    int width = 0;
    int height = 0;
    int chunksX = 0;
    int chunksY = 0;
    uint64_t seed = 0;
    std::vector<StandKind> standGrid;
    std::vector<FloorSurface> floorGrid;
    std::vector<uint8_t> shadeGrid;      // 0..255 canopy shade at 1 m
    std::vector<uint8_t> successionGrid; // 0..255 stand age at 1 m
    std::vector<uint8_t> moistureGrid;   // 0..255 combined moisture at 1 m
    std::vector<float> slopeGrid;        // grade m/m at 1 m
    std::vector<SimPlantInstance> simPlants;
    std::vector<ForestChunk> chunks;
    std::vector<TreefallGap> gaps;
    ForestStats stats;

    const ForestChunk& chunk(int cx, int cy) const {
        return chunks[static_cast<size_t>(cy * chunksX + cx)];
    }

    SurfaceBlend floorSurfaceBlend(const ForestRules& rules, int x, int y) const;
};

// Name helpers
COLONY_API const char* standKindName(StandKind stand);
COLONY_API const char* forestLayerName(ForestLayer layer);
COLONY_API const char* floorSurfaceName(FloorSurface surface);
COLONY_API const char* propGroupName(PropGroup group);
COLONY_API const char* attachModeName(AttachMode mode);

// JSON loaders (no exceptions)
// From the text of the rule and prop defs (data/defs/Rules/ForestRules.json holds both), or from files with them in.
COLONY_API bool loadForestRulesFromText(const std::string& rulesText, const std::string& propsText,
                                        ForestRules& outRules, std::string& outError);
COLONY_API bool loadForestRules(const std::string& rulesPath, const std::string& propsPath,
                                ForestRules& outRules, std::string& outError);

// Main generator
COLONY_API ForestResult generateForest(const ForestMapInput& input, const ForestRules& rules);

// Synthetic map scenario builders for standalone CLI, tests, and Blender previews
COLONY_API ForestMapInput makeScenarioMap(const std::string& scenario, int width, int height, uint64_t seed);

// Export to JSON for preview.py (exports full map or a sub-region [rx, ry, rw, rh])
COLONY_API std::string exportForestJson(const ForestMapInput& input, const ForestResult& result,
                                        const ForestRules& rules, int rx = 0, int ry = 0,
                                        int rw = 0, int rh = 0);

}  // namespace forest
}  // namespace colony
