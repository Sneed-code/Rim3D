#pragma once

#include "ColonySim/Api.h"

#include <string>
#include <vector>

namespace colony {

class DefDatabase;

struct COLONY_API TerrainRules {
    static TerrainRules read(const DefDatabase& defs);
    std::vector<std::string> names;
    struct Affinity {
        std::string plant;
        int channel;
        float boost;
    };
    std::vector<Affinity> affinities;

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
    float courseJitter = 0;
    float courseShiftM = 0;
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
};

} // namespace colony
