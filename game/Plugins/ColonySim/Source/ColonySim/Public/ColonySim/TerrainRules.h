#pragma once

#include "ColonySim/Api.h"
#include "ColonySim/Map.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace colony {

class DefDatabase;

enum class TerrainSurface : uint8_t {
    CliffRock,
    WetRock,
    Scree,
    Gravel,
    Dirt,
    DryDirt,
    Mud,
    ForestFloor,
    Moss,
    Grass,
    Sand,
    Pebbles,
    kCount
};

struct COLONY_API TerrainRules {
    static TerrainRules read(const DefDatabase& defs);
    static constexpr size_t kSurfaceCount = static_cast<size_t>(TerrainSurface::kCount);

    std::vector<std::string> names;
    struct Affinity {
        std::string plant;
        int channel;
        float boost;
    };
    std::vector<Affinity> affinities;

    struct SurfaceGroup {
        std::vector<std::string> layers;
        float patchSpanM = 30.0f;
        float detailSpanM = 12.0f;
    };
    std::array<SurfaceGroup, kSurfaceCount> surfaces;
    float surfaceBlendSharpness = 0.0f;
    float surfaceSlopeWeight = 0.0f;
    float surfaceWetWeight = 0.0f;
    float surfaceShadeWeight = 0.0f;

    // hills
    float edgeFadeM = 0;
    float footFadeM = 0;
    float waterBufferM = 0;
    float dropsPerCell = 0;
    int steps = 0;
    float capacity = 0;
    float erosion = 0;
    float deposition = 0;
    float evaporation = 0;
    float cutM = 0;
    float fillM = 0;
    int creepPasses = 0;
    float talusGrade = 0;
    float creep = 0;
    float gradeLimit = 0;
    float flowScale = 0;
    float rillM = 0;
    float fanM = 0;
    float basinSpanM = 0;
    int projectionPasses = 0;

    // ranges
    float channelM = 0;
    float ridgeM = 0;
    float buttressM = 0;
    float buttressSpanM = 0;
    float cliffM = 0;
    float talusM = 0;
    float streamBufferM = 0;
    float streamFadeM = 0;
    float spurSpanM = 0;
    float spurM = 0;
    int crestRadius = 0;
    float crestStepM = 0;

    // cover
    int radius = 0;
    float tableDepthM = 0;
    float tableWet = 0;
    float flowWet = 0;
    float steepGrade = 0;
    float highM = 0;
    float rockBase = 0;
    float highBare = 0;
    float skyGrade = 0;
    float shadeGain = 0;
    float aspectGain = 0;
    float wetMoss = 0;
    float footMoss = 0;
    float fernShade = 0;
    float grassShade = 0;
    float slopeScree = 0;
    int blurRadius = 0;
    float shelfGrade = 0;
    float gullyWet = 0;
    float apronScree = 0;
    float gullyMoss = 0;
    float gullyDepthM = 0;
    float ravineDepthM = 0;
    float ridgeDry = 0;

    // stone
    float tintSpanM = 0;
    float tintContrast = 0;
    float tintJitter = 0;
    float weatherM = 0;
    float exposure = 0;
    float faceMoss = 0;
    float faceWet = 0;
    float faceInsetM = 0;
    float depthJitter = 0;
    float yawJitter = 0;
    float faceYawJitterDeg = 0;
    float lipGrade = 0;
    float stagger = 0;
    float faceGrade = 0;
    float slopeReliefM = 0;
    float outcropGrade = 0;
    float outcropChance = 0;
    float crownChance = 0;
    float fanChance = 0;
    float fanHeightM = 0;
    float fanBase = 0;
    float scaleMin = 0;
    float scaleMax = 0;
    float largeChance = 0;
    float showM = 0;
    float sink = 0;
    float faceSinkM = 0;
    float boulderSinkFrac = 0;
    float rimSinkFrac = 0;
    float boulderMaxSpanM = 0;
    float rimMaxSpanM = 0;
    float lipMarginM = 0;
    float rimSpacingM = 0;
    float insetRangeM = 0;
    float leanChance = 0;
    float leanMinDeg = 0;
    float leanMaxDeg = 0;
    float patchSpanM = 0;
    int normalRadius = 0;
    float overlapM = 0;
    float widthJitter = 0;
    float courseWidthJitter = 0;
    float courseJitter = 0;
    float courseShiftM = 0;
    float seamRecessSpanM = 0;
    float seamRecessJitterM = 0;
    float seamCoverMinHeightM = 0;
    float seamCoverChance = 0;
    float seamCoverWidthMin = 0;
    float seamCoverWidthMax = 0;
    float seamScreeChance = 0;
    float clusterThreshold = 0;
    float clusterScale = 0;

    // props
    float propPatchSpanM = 0;
    float propClusterThreshold = 0;
    float propMaxSpanM = 0;
    float propLargeMaxSpanM = 0;
    float propLipMarginM = 0;
    float propLeanMaxDeg = 0;

    float mossyBoulderChance = 0;
    float mossyBoulderMinMoss = 0;
    float mossyBoulderMinShade = 0;
    float mossyBoulderMaxGrade = 0;
    float mossyBoulderScaleMin = 0;
    float mossyBoulderScaleMax = 0;
    float mossyBoulderSinkFrac = 0;

    float lichenBoulderChance = 0;
    float lichenBoulderMinBare = 0;
    float lichenBoulderMaxGrade = 0;
    float lichenBoulderScaleMin = 0;
    float lichenBoulderScaleMax = 0;
    float lichenBoulderSinkFrac = 0;

    float rockClusterChance = 0;
    float rockClusterMinBare = 0;
    float rockClusterMaxGrade = 0;
    float rockClusterScaleMin = 0;
    float rockClusterScaleMax = 0;
    float rockClusterSinkFrac = 0;

    float flatSlabChance = 0;
    float flatSlabMinBare = 0;
    float flatSlabMaxGrade = 0;
    float flatSlabSinkFrac = 0;

    float screeStoneChanceA = 0;
    float screeStoneChanceB = 0;
    float screeStoneMinScree = 0;
    int screeStoneMaxRockDist = 0;
    float screeStoneMinGrade = 0;
    float screeStoneScaleMinA = 0;
    float screeStoneScaleMaxA = 0;
    float screeStoneScaleMinB = 0;
    float screeStoneScaleMaxB = 0;
    float screeStoneSinkFrac = 0;

    float screePileChance = 0;
    float screePileMinScree = 0;
    int screePileMaxRockDist = 0;
    float screePileSinkFrac = 0;

    float pebbleChance = 0;
    int pebbleMaxWetDist = 0;
    float pebbleMaxGrade = 0;
    float pebbleSinkFrac = 0;

    float ridgeRockChance = 0;
    float ridgeRockMinBare = 0;
    float ridgeRockMinGrade = 0;
    float ridgeRockMaxWet = 0;
    float ridgeRockScaleMin = 0;
    float ridgeRockScaleMax = 0;
    float ridgeRockRockScaleMin = 0;
    float ridgeRockRockScaleMax = 0;
    float ridgeRockSinkFrac = 0;

    float cliffFernChanceA = 0;
    float cliffFernChanceB = 0;
    float cliffFernMinFern = 0;
    float cliffFernMinShade = 0;
    float cliffFernMinWet = 0;
    int cliffFernMaxRockDist = 0;
    float cliffFernMinRunoff = 0;
    float cliffFernMaxGrade = 0;
    float cliffFernWalkScaleMin = 0;
    float cliffFernWalkScaleMax = 0;
    float cliffFernRockScaleMin = 0;
    float cliffFernRockScaleMax = 0;
    float cliffFernSinkFrac = 0;

    float gullyPlantChance = 0;
    float gullyPlantMinWet = 0;
    float gullyPlantMinFern = 0;
    float gullyPlantMaxGrade = 0;
    float gullyPlantSinkFrac = 0;

    float mossClumpChance = 0;
    float mossClumpMinMoss = 0;
    float mossClumpMinWet = 0;
    int mossClumpMaxRockDist = 0;
    float mossClumpMaxGrade = 0;
    float mossClumpScaleMin = 0;
    float mossClumpScaleMax = 0;
    float mossClumpSinkFrac = 0;

    float treeRootChance = 0;
    float treeRootMinMoss = 0;
    float treeRootMaxBare = 0;
    int treeRootMaxRockDist = 0;
    float treeRootMaxGrade = 0;
    float treeRootScaleMin = 0;
    float treeRootScaleMax = 0;
    float treeRootSinkFrac = 0;

    float fallenLogChance = 0;
    float fallenLogMinMoss = 0;
    float fallenLogMinWet = 0;
    float fallenLogMaxGrade = 0;
    float fallenLogWalkScaleMin = 0;
    float fallenLogWalkScaleMax = 0;
    float fallenLogRockScaleMin = 0;
    float fallenLogRockScaleMax = 0;
    float fallenLogWalkSinkFrac = 0;
    float fallenLogRockSinkFrac = 0;

    float treeStumpChance = 0;
    float treeStumpMinMoss = 0;
    float treeStumpMaxGrade = 0;
    float treeStumpSinkFrac = 0;

    float fallenBranchChance = 0;
    float fallenBranchMinMoss = 0;
    float fallenBranchMaxGrade = 0;
    float fallenBranchSinkFrac = 0;

    float deadTreeChance = 0;
    float deadTreeMinBare = 0;
    float deadTreeMaxGrade = 0;
    float deadTreeSinkFrac = 0;

    float driftwoodChance = 0;
    int driftwoodMaxWetDist = 0;
    float driftwoodMaxGrade = 0;
    float driftwoodSinkFrac = 0;

    float grassClumpChance = 0;
    float grassClumpMinGrass = 0;
    float grassClumpMaxGrade = 0;
    float grassClumpSinkFrac = 0;

    float groundCoverChance = 0;
    float groundCoverMinMoss = 0;
    float groundCoverMaxGrade = 0;
    float groundCoverSinkFrac = 0;

    // coast (docs/design/coast-farms.md): the shape numbers (on, seed, direction and shoreline are set per map), how
    // much of a map the sea takes, and the props laid along the shore and on the reef by zone.
    MapCoast coastShape;
    float coastShareMin = 0;
    float coastShareMax = 0;
    float coastKeepMiddleM = 0;
    float coastReefMinTempC = 0;      // reefs only on tiles at least this warm (yearly mean, degrees C)
    float coastCoolShelfShare = 0;    // a cool coast's wading shelf, as a share of the lagoon width
    struct ShoreProp {
        std::string group;
        std::vector<uint16_t> kinds;               // indexes into names
        std::vector<std::array<float, 3>> sizeM;  // per kind: measured mesh size at scale 1 (x, y, z; base at z 0)
        std::vector<CoastZone> zones;
        float chance = 0;       // per cell, before the patch mask
        float patchSpanM = 20;  // noise patches the props gather in
        float clusterThreshold = 0.4f;
        float scaleMin = 1, scaleMax = 1;
        float sinkFrac = 0.2f;  // share of the height pushed into the ground (never floating)
        float maxSpanM = 0.4f;  // largest ground height difference under the footprint
        float minDepthM = -100, maxDepthM = 100;  // water depth range (negative: above the water)
        bool underwater = false;  // the top stays under the water surface (reef rocks)
        bool alongShore = false;  // turned along the shoreline (wrack lines, logs, beached boats)
        int rocky = 0;            // 1: rocky stretches only, -1: sandy only, 0: both
    };
    std::vector<ShoreProp> shoreProps;

    // Natural cliffs from scanned rock (docs/design/natural-cliffs.md, data/defs/Rules/CliffScans.json).
    struct CliffScan {
        uint16_t kind = 0;                 // index into names
        float w = 1, d = 1, h = 1;         // size at scale 1; x centred, z from the bottom, y 0 at the face's mean plane
        float back = 1;                    // how far behind that plane it goes
        std::vector<float> front;          // frontNx x frontNz: where the face stands (y, front is negative), 99: nothing there
        std::vector<std::array<float, 3>> ledges;  // spots plants root on
    };
    // A plant grown on the rock itself: tops, ledges and the bank at a wall's foot. Looks only.
    struct CliffPlant {
        uint16_t kind = 0;
        float weight = 1, scaleMin = 1, scaleMax = 1;
        bool tree = false;
    };
    struct Cliffs {
        bool on = false;
        int frontNx = 0, frontNz = 0;
        std::vector<CliffScan> scans;
        std::vector<std::pair<std::string, std::vector<int>>> rocks;  // a rock's name and its scans (indexes)
        std::vector<std::array<float, 4>> looks;  // each rock's colour (linear) and how far its scans are pulled to it
        std::vector<int> talus;            // loose blocks at a cliff's foot (indexes)
        float reachPerM = 0, reachMinM = 1, reachMaxM = 3, curve = 1.5f, waverM = 0, waverSpanM = 7;
        float bankM = 0, bankGrade = 0.5f;  // a low bank this wide lies along a wall's foot, inside the rock's edge
        int blockM = 4;
        float steepGrade = 1, coverage = 1.5f, scaleMin = 1, scaleMax = 1, sinkMin = 0, sinkMax = 0.2f, proudM = 0.4f, courseStep = 0.6f;
        float yawJitterDeg = 0, leanMaxDeg = 30, walkClearM = 2.3f, walkInM = 0, pushMaxM = 3, minShown = 0.3f;
        float footGapM = 9, footGapMaxM = 9, tuckShown = 0.5f;     // a scan whose lower edge hangs out further is tucked in while it still shows
        int patchTries = 0;                      // small scans over the steep spots the courses left bare
        float patchMinM = 2, patchMaxM = 4, patchShown = 0.2f, patchLooseMax = 0.45f;
        float skinBackM = 0;                     // the drawn rock keeps this far behind the scans on it
        float dugDeepM = 0.3f, fallDeepM = 0.6f;  // how deep a scan's relief goes into a dug wall, and the wall behind a waterfall
        float bushBuriedM = 9, treeBuriedM = 9;  // no plant roots deeper than this behind a scan's face
        float looseMax = 0.4f;  // the share of a scan's cut back that may stand outside the rock
        int tries = 4;          // scans tried at a spot before it is left bare
        float talusChance = 0, talusScaleMin = 0.5f, talusScaleMax = 1, talusMinCliffM = 5, talusSinkMin = 0.2f, talusSinkMax = 0.4f;
        float rubbleChance = 0, rubbleMin = 0.5f, rubbleMax = 1;  // small blocks along a wall's foot, metres across
        float ledgeChance = 0, coastChance = 0, coastM = 6, plantScaleMin = 1, plantScaleMax = 1;
        std::vector<CliffPlant> plants;
        float ledgeBushShare = 0;
        float plantSpacingM = 3, plantChance = 0, plantMaxGrade = 0.9f, treeMaxGrade = 0.7f, treeInM = 2.5f;
    } cliffs;

    // farms round settlements (docs/design/coast-farms.md)
    struct FarmCrop {
        std::string plant;
        float weight = 1;
        float minTempC = -100, maxTempC = 100;  // the tile's mean temperature range it is sown in
    };
    std::vector<FarmCrop> farmCrops;
    float farmRingM = 0;       // fields lie up to this far out from the base's wall
    float farmGapM = 0;        // gap between the base and the first fields
    float farmFieldMinM = 0;   // field side lengths
    float farmFieldMaxM = 0;
    float farmPathM = 0;       // paths between fields
    int farmMaxFields = 0;
    float farmMinFill = 0;     // share of a field's cells that must be good soil
    float farmMaxGrade = 0;    // steepest ground a field is laid on
    float farmGrowthMin = 0, farmGrowthMax = 0;
    float farmFenceChance = 0;  // a fence round a field
    float farmStackChance = 0;  // a harvested stack at a field's corner
    float farmFallowChance = 0; // a field left fallow (bare tilled soil, no crop)
};

} // namespace colony
