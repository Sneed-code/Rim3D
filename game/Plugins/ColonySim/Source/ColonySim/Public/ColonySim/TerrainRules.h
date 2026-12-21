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
};

} // namespace colony
