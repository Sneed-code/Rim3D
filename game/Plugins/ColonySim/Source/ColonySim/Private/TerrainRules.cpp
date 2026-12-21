#include "ColonySim/TerrainRules.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <cstddef>
#include <string>

namespace colony {

TerrainRules TerrainRules::read(const DefDatabase& defs) {
    TerrainRules r;
    const Def* d = defs.find("Rules", "TerrainRules");
    if (!d) {
        return r;
    }
    for (size_t i = 0; i < d->count("kit.names"); ++i) {
        r.names.push_back(d->textAt("kit.names", i));
    }
    int channel = 0;
    for (const std::string path : {"plants.fern", "plants.moss", "plants.grass", "plants.flat"}) {
        for (const auto& plant : d->keys(path.c_str())) {
            r.affinities.push_back({plant, channel, static_cast<float>(d->number((path + "." + plant).c_str()))});
        }
        ++channel;
    }
    r.edgeFadeM = static_cast<float>(d->number("hills.edgeFadeM"));
    r.footFadeM = static_cast<float>(d->number("hills.footFadeM"));
    r.waterBufferM = static_cast<float>(d->number("hills.waterBufferM"));
    r.dropsPerCell = static_cast<float>(d->number("hills.dropsPerCell"));
    r.steps = static_cast<int>(d->integer("hills.steps"));
    r.capacity = static_cast<float>(d->number("hills.capacity"));
    r.erosion = static_cast<float>(d->number("hills.erosion"));
    r.deposition = static_cast<float>(d->number("hills.deposition"));
    r.evaporation = static_cast<float>(d->number("hills.evaporation"));
    r.cutM = static_cast<float>(d->number("hills.cutM"));
    r.fillM = static_cast<float>(d->number("hills.fillM"));
    r.creepPasses = static_cast<int>(d->integer("hills.creepPasses"));
    r.talusGrade = static_cast<float>(d->number("hills.talusGrade"));
    r.creep = static_cast<float>(d->number("hills.creep"));
    r.gradeLimit = static_cast<float>(d->number("hills.gradeLimit"));
    r.flowScale = static_cast<float>(d->number("hills.flowScale"));
    r.rillM = static_cast<float>(d->number("hills.rillM"));
    r.fanM = static_cast<float>(d->number("hills.fanM"));
    r.basinSpanM = static_cast<float>(d->number("hills.basinSpanM"));
    r.projectionPasses = static_cast<int>(d->integer("hills.projectionPasses"));
    r.channelM = static_cast<float>(d->number("ranges.channelM"));
    r.ridgeM = static_cast<float>(d->number("ranges.ridgeM"));
    r.buttressM = static_cast<float>(d->number("ranges.buttressM"));
    r.buttressSpanM = static_cast<float>(d->number("ranges.buttressSpanM"));
    r.cliffM = static_cast<float>(d->number("ranges.cliffM"));
    r.talusM = static_cast<float>(d->number("ranges.talusM"));
    r.streamBufferM = static_cast<float>(d->number("ranges.streamBufferM"));
    r.streamFadeM = static_cast<float>(d->number("ranges.streamFadeM"));
    r.spurSpanM = static_cast<float>(d->number("ranges.spurSpanM"));
    r.spurM = static_cast<float>(d->number("ranges.spurM"));
    r.crestRadius = static_cast<int>(d->integer("ranges.crestRadius"));
    r.crestStepM = static_cast<float>(d->number("ranges.crestStepM"));
    r.radius = static_cast<int>(d->integer("cover.radius"));
    r.tableDepthM = static_cast<float>(d->number("cover.tableDepthM"));
    r.tableWet = static_cast<float>(d->number("cover.tableWet"));
    r.flowWet = static_cast<float>(d->number("cover.flowWet"));
    r.steepGrade = static_cast<float>(d->number("cover.steepGrade"));
    r.highM = static_cast<float>(d->number("cover.highM"));
    r.rockBase = static_cast<float>(d->number("cover.rockBase"));
    r.highBare = static_cast<float>(d->number("cover.highBare"));
    r.skyGrade = static_cast<float>(d->number("cover.skyGrade"));
    r.shadeGain = static_cast<float>(d->number("cover.shadeGain"));
    r.aspectGain = static_cast<float>(d->number("cover.aspectGain"));
    r.wetMoss = static_cast<float>(d->number("cover.wetMoss"));
    r.footMoss = static_cast<float>(d->number("cover.footMoss"));
    r.fernShade = static_cast<float>(d->number("cover.fernShade"));
    r.grassShade = static_cast<float>(d->number("cover.grassShade"));
    r.slopeScree = static_cast<float>(d->number("cover.slopeScree"));
    r.blurRadius = static_cast<int>(d->integer("cover.blurRadius"));
    r.shelfGrade = static_cast<float>(d->number("cover.shelfGrade"));
    r.gullyWet = static_cast<float>(d->number("cover.gullyWet"));
    r.apronScree = static_cast<float>(d->number("cover.apronScree"));
    r.gullyMoss = static_cast<float>(d->number("cover.gullyMoss"));
    r.gullyDepthM = static_cast<float>(d->number("cover.gullyDepthM"));
    r.ravineDepthM = static_cast<float>(d->number("cover.ravineDepthM"));
    r.ridgeDry = static_cast<float>(d->number("cover.ridgeDry"));
    r.tintSpanM = static_cast<float>(d->number("stone.tintSpanM"));
    r.tintContrast = static_cast<float>(d->number("stone.tintContrast"));
    r.tintJitter = static_cast<float>(d->number("stone.tintJitter"));
    r.weatherM = static_cast<float>(d->number("stone.weatherM"));
    r.exposure = static_cast<float>(d->number("stone.exposure"));
    r.faceMoss = static_cast<float>(d->number("stone.faceMoss"));
    r.faceWet = static_cast<float>(d->number("stone.faceWet"));
    r.faceInsetM = static_cast<float>(d->number("stone.faceInsetM"));
    r.depthJitter = static_cast<float>(d->number("stone.depthJitter"));
    r.yawJitter = static_cast<float>(d->number("stone.yawJitter"));
    r.lipGrade = static_cast<float>(d->number("stone.lipGrade"));
    r.stagger = static_cast<float>(d->number("stone.stagger"));
    r.faceGrade = static_cast<float>(d->number("stone.faceGrade"));
    r.slopeReliefM = static_cast<float>(d->number("stone.slopeReliefM"));
    r.outcropGrade = static_cast<float>(d->number("stone.outcropGrade"));
    r.outcropChance = static_cast<float>(d->number("stone.outcropChance"));
    r.crownChance = static_cast<float>(d->number("stone.crownChance"));
    r.fanChance = static_cast<float>(d->number("stone.fanChance"));
    r.fanHeightM = static_cast<float>(d->number("stone.fanHeightM"));
    r.fanBase = static_cast<float>(d->number("stone.fanBase"));
    r.scaleMin = static_cast<float>(d->number("stone.scaleMin"));
    r.scaleMax = static_cast<float>(d->number("stone.scaleMax"));
    r.largeChance = static_cast<float>(d->number("stone.largeChance"));
    r.showM = static_cast<float>(d->number("stone.showM"));
    r.sink = static_cast<float>(d->number("stone.sink"));
    r.faceSinkM = static_cast<float>(d->number("stone.faceSinkM", 0.04));
    r.boulderSinkFrac = static_cast<float>(d->number("stone.boulderSinkFrac", 0.18));
    r.rimSinkFrac = static_cast<float>(d->number("stone.rimSinkFrac", 0.14));
    r.boulderMaxSpanM = static_cast<float>(d->number("stone.boulderMaxSpanM", 0.35));
    r.rimMaxSpanM = static_cast<float>(d->number("stone.rimMaxSpanM", 0.45));
    r.lipMarginM = static_cast<float>(d->number("stone.lipMarginM", 1.0));
    r.rimSpacingM = static_cast<float>(d->number("stone.rimSpacingM"));
    r.insetRangeM = static_cast<float>(d->number("stone.insetRangeM"));
    r.leanChance = static_cast<float>(d->number("stone.leanChance"));
    r.leanMinDeg = static_cast<float>(d->number("stone.leanMinDeg"));
    r.leanMaxDeg = static_cast<float>(d->number("stone.leanMaxDeg"));
    r.patchSpanM = static_cast<float>(d->number("stone.patchSpanM"));
    r.normalRadius = static_cast<int>(d->integer("stone.normalRadius"));
    r.overlapM = static_cast<float>(d->number("stone.overlapM"));
    r.widthJitter = static_cast<float>(d->number("stone.widthJitter"));
    r.courseJitter = static_cast<float>(d->number("stone.courseJitter"));
    r.courseShiftM = static_cast<float>(d->number("stone.courseShiftM"));
    r.clusterThreshold = static_cast<float>(d->number("stone.clusterThreshold"));
    r.clusterScale = static_cast<float>(d->number("stone.clusterScale"));

    // props
    r.propPatchSpanM = static_cast<float>(d->number("props.patchSpanM", 9.0));
    r.propClusterThreshold = static_cast<float>(d->number("props.clusterThreshold", 0.48));
    r.propMaxSpanM = static_cast<float>(d->number("props.maxSpanM", 0.30));
    r.propLargeMaxSpanM = static_cast<float>(d->number("props.largeMaxSpanM", 0.35));
    r.propLipMarginM = static_cast<float>(d->number("props.lipMarginM", 1.05));
    r.propLeanMaxDeg = static_cast<float>(d->number("props.leanMaxDeg", 2.5));

    r.mossyBoulderChance = static_cast<float>(d->number("props.mossyBoulder.chance", 0.11));
    r.mossyBoulderMinMoss = static_cast<float>(d->number("props.mossyBoulder.minMoss", 0.38));
    r.mossyBoulderMinShade = static_cast<float>(d->number("props.mossyBoulder.minShade", 0.25));
    r.mossyBoulderMaxGrade = static_cast<float>(d->number("props.mossyBoulder.maxGrade", 0.65));
    r.mossyBoulderScaleMin = static_cast<float>(d->number("props.mossyBoulder.scaleMin", 0.55));
    r.mossyBoulderScaleMax = static_cast<float>(d->number("props.mossyBoulder.scaleMax", 1.00));
    r.mossyBoulderSinkFrac = static_cast<float>(d->number("props.mossyBoulder.sinkFrac", 0.20));

    r.lichenBoulderChance = static_cast<float>(d->number("props.lichenBoulder.chance", 0.08));
    r.lichenBoulderMinBare = static_cast<float>(d->number("props.lichenBoulder.minBare", 0.52));
    r.lichenBoulderMaxGrade = static_cast<float>(d->number("props.lichenBoulder.maxGrade", 0.65));
    r.lichenBoulderScaleMin = static_cast<float>(d->number("props.lichenBoulder.scaleMin", 0.50));
    r.lichenBoulderScaleMax = static_cast<float>(d->number("props.lichenBoulder.scaleMax", 0.88));
    r.lichenBoulderSinkFrac = static_cast<float>(d->number("props.lichenBoulder.sinkFrac", 0.22));

    r.rockClusterChance = static_cast<float>(d->number("props.rockCluster.chance", 0.055));
    r.rockClusterMinBare = static_cast<float>(d->number("props.rockCluster.minBare", 0.50));
    r.rockClusterMaxGrade = static_cast<float>(d->number("props.rockCluster.maxGrade", 0.50));
    r.rockClusterScaleMin = static_cast<float>(d->number("props.rockCluster.scaleMin", 0.38));
    r.rockClusterScaleMax = static_cast<float>(d->number("props.rockCluster.scaleMax", 0.62));
    r.rockClusterSinkFrac = static_cast<float>(d->number("props.rockCluster.sinkFrac", 0.25));

    r.screeStoneChanceA = static_cast<float>(d->number("props.screeStone.chanceA", 0.26));
    r.screeStoneChanceB = static_cast<float>(d->number("props.screeStone.chanceB", 0.20));
    r.screeStoneMinScree = static_cast<float>(d->number("props.screeStone.minScree", 0.30));
    r.screeStoneMaxRockDist = static_cast<int>(d->integer("props.screeStone.maxRockDist", 6));
    r.screeStoneMinGrade = static_cast<float>(d->number("props.screeStone.minGrade", 0.18));
    r.screeStoneScaleMinA = static_cast<float>(d->number("props.screeStone.scaleMinA", 1.00));
    r.screeStoneScaleMaxA = static_cast<float>(d->number("props.screeStone.scaleMaxA", 2.20));
    r.screeStoneScaleMinB = static_cast<float>(d->number("props.screeStone.scaleMinB", 0.85));
    r.screeStoneScaleMaxB = static_cast<float>(d->number("props.screeStone.scaleMaxB", 1.65));
    r.screeStoneSinkFrac = static_cast<float>(d->number("props.screeStone.sinkFrac", 0.25));

    r.ridgeRockChance = static_cast<float>(d->number("props.ridgeRock.chance", 0.16));
    r.ridgeRockMinBare = static_cast<float>(d->number("props.ridgeRock.minBare", 0.35));
    r.ridgeRockMinGrade = static_cast<float>(d->number("props.ridgeRock.minGrade", 0.20));
    r.ridgeRockMaxWet = static_cast<float>(d->number("props.ridgeRock.maxWet", 0.50));
    r.ridgeRockScaleMin = static_cast<float>(d->number("props.ridgeRock.scaleMin", 0.75));
    r.ridgeRockScaleMax = static_cast<float>(d->number("props.ridgeRock.scaleMax", 1.15));
    r.ridgeRockRockScaleMin = static_cast<float>(d->number("props.ridgeRock.rockScaleMin", 0.90));
    r.ridgeRockRockScaleMax = static_cast<float>(d->number("props.ridgeRock.rockScaleMax", 1.70));
    r.ridgeRockSinkFrac = static_cast<float>(d->number("props.ridgeRock.sinkFrac", 0.24));

    r.cliffFernChanceA = static_cast<float>(d->number("props.cliffFern.chanceA", 0.14));
    r.cliffFernChanceB = static_cast<float>(d->number("props.cliffFern.chanceB", 0.12));
    r.cliffFernMinFern = static_cast<float>(d->number("props.cliffFern.minFern", 0.28));
    r.cliffFernMinShade = static_cast<float>(d->number("props.cliffFern.minShade", 0.22));
    r.cliffFernMinWet = static_cast<float>(d->number("props.cliffFern.minWet", 0.30));
    r.cliffFernMaxRockDist = static_cast<int>(d->integer("props.cliffFern.maxRockDist", 4));
    r.cliffFernMinRunoff = static_cast<float>(d->number("props.cliffFern.minRunoff", 0.22));
    r.cliffFernMaxGrade = static_cast<float>(d->number("props.cliffFern.maxGrade", 0.55));
    r.cliffFernWalkScaleMin = static_cast<float>(d->number("props.cliffFern.walkScaleMin", 0.30));
    r.cliffFernWalkScaleMax = static_cast<float>(d->number("props.cliffFern.walkScaleMax", 0.40));
    r.cliffFernRockScaleMin = static_cast<float>(d->number("props.cliffFern.rockScaleMin", 0.65));
    r.cliffFernRockScaleMax = static_cast<float>(d->number("props.cliffFern.rockScaleMax", 1.10));
    r.cliffFernSinkFrac = static_cast<float>(d->number("props.cliffFern.sinkFrac", 0.16));

    r.mossClumpChance = static_cast<float>(d->number("props.mossClump.chance", 0.18));
    r.mossClumpMinMoss = static_cast<float>(d->number("props.mossClump.minMoss", 0.45));
    r.mossClumpMinWet = static_cast<float>(d->number("props.mossClump.minWet", 0.32));
    r.mossClumpMaxRockDist = static_cast<int>(d->integer("props.mossClump.maxRockDist", 4));
    r.mossClumpMaxGrade = static_cast<float>(d->number("props.mossClump.maxGrade", 0.60));
    r.mossClumpScaleMin = static_cast<float>(d->number("props.mossClump.scaleMin", 0.70));
    r.mossClumpScaleMax = static_cast<float>(d->number("props.mossClump.scaleMax", 1.20));
    r.mossClumpSinkFrac = static_cast<float>(d->number("props.mossClump.sinkFrac", 0.22));

    r.treeRootChance = static_cast<float>(d->number("props.treeRoot.chance", 0.045));
    r.treeRootMinMoss = static_cast<float>(d->number("props.treeRoot.minMoss", 0.32));
    r.treeRootMaxBare = static_cast<float>(d->number("props.treeRoot.maxBare", 0.48));
    r.treeRootMaxRockDist = static_cast<int>(d->integer("props.treeRoot.maxRockDist", 5));
    r.treeRootMaxGrade = static_cast<float>(d->number("props.treeRoot.maxGrade", 0.32));
    r.treeRootScaleMin = static_cast<float>(d->number("props.treeRoot.scaleMin", 0.55));
    r.treeRootScaleMax = static_cast<float>(d->number("props.treeRoot.scaleMax", 0.82));
    r.treeRootSinkFrac = static_cast<float>(d->number("props.treeRoot.sinkFrac", 0.28));

    r.fallenLogChance = static_cast<float>(d->number("props.fallenLog.chance", 0.03));
    r.fallenLogMinMoss = static_cast<float>(d->number("props.fallenLog.minMoss", 0.38));
    r.fallenLogMinWet = static_cast<float>(d->number("props.fallenLog.minWet", 0.28));
    r.fallenLogMaxGrade = static_cast<float>(d->number("props.fallenLog.maxGrade", 0.24));
    r.fallenLogWalkScaleMin = static_cast<float>(d->number("props.fallenLog.walkScaleMin", 0.42));
    r.fallenLogWalkScaleMax = static_cast<float>(d->number("props.fallenLog.walkScaleMax", 0.56));
    r.fallenLogRockScaleMin = static_cast<float>(d->number("props.fallenLog.rockScaleMin", 0.65));
    r.fallenLogRockScaleMax = static_cast<float>(d->number("props.fallenLog.rockScaleMax", 0.98));
    r.fallenLogWalkSinkFrac = static_cast<float>(d->number("props.fallenLog.walkSinkFrac", 0.42));
    r.fallenLogRockSinkFrac = static_cast<float>(d->number("props.fallenLog.rockSinkFrac", 0.28));

    // A missing scale would divide by zero. As with a missing def, keep the original generator.
    if (std::min({r.edgeFadeM,  r.footFadeM,  r.flowScale,   r.buttressSpanM, r.cliffM,     r.talusM,     r.streamFadeM, r.tableDepthM,
                  r.steepGrade, r.highM,      r.skyGrade,    r.tintSpanM,     r.weatherM,   r.fanHeightM, r.rimSpacingM, r.scaleMin,
                  r.talusGrade, r.crestStepM, r.gullyDepthM, r.ravineDepthM,  r.basinSpanM, r.spurSpanM,  r.patchSpanM,  r.shelfGrade,
                  r.propPatchSpanM}) <= 0 ||
        r.scaleMax < r.scaleMin || r.cutM < 0 || r.fillM < 0) {
        return {};
    }
    // Keep all dependencies within the dirty-block halo.
    r.blurRadius = std::clamp(r.blurRadius, 1, 3);
    r.radius = std::clamp(r.radius, 1, 16 - r.blurRadius);
    r.normalRadius = std::clamp(r.normalRadius, 1, 2);
    r.crestRadius = std::clamp(r.crestRadius, 1, 3);
    r.insetRangeM = std::clamp(r.insetRangeM, 0.0f, 0.25f);
    r.leanMinDeg = std::clamp(r.leanMinDeg, 1.0f, 3.0f);
    r.leanMaxDeg = std::clamp(r.leanMaxDeg, r.leanMinDeg, 3.0f);
    r.widthJitter = std::clamp(r.widthJitter, 0.0f, 0.25f);
    r.overlapM = std::clamp(r.overlapM, 0.0f, 0.25f);
    r.courseShiftM = std::clamp(r.courseShiftM, 0.0f, 0.5f);
    r.clusterScale = std::clamp(r.clusterScale, 1.0f, 2.0f);
    r.clusterThreshold = std::clamp(r.clusterThreshold, 0.0f, 0.99f);
    r.courseJitter = std::clamp(r.courseJitter, 0.0f, 0.5f);
    // Hard safety limits for the measured 1 x 0.9 m wall envelope and 46.2 mm foliage.
    r.showM = std::clamp(r.showM, 0.0f, 0.15f);
    r.faceInsetM = std::clamp(r.faceInsetM, 0.05f, 0.09f);
    r.depthJitter = std::clamp(r.depthJitter, 0.0f, 0.05f);
    r.yawJitter = std::clamp(r.yawJitter, 0.0f, 0.3f);
    // Seating safety bounds.
    r.faceSinkM = std::clamp(r.faceSinkM, 0.02f, 0.15f);
    r.boulderSinkFrac = std::clamp(r.boulderSinkFrac, 0.12f, 0.35f);
    r.rimSinkFrac = std::clamp(r.rimSinkFrac, 0.08f, 0.35f);
    r.boulderMaxSpanM = std::clamp(r.boulderMaxSpanM, 0.10f, 1.0f);
    r.rimMaxSpanM = std::clamp(r.rimMaxSpanM, 0.10f, 1.5f);
    r.lipMarginM = std::clamp(r.lipMarginM, 0.5f, 4.0f);
    r.propClusterThreshold = std::clamp(r.propClusterThreshold, 0.0f, 0.99f);
    r.propMaxSpanM = std::clamp(r.propMaxSpanM, 0.10f, 1.0f);
    r.propLargeMaxSpanM = std::clamp(r.propLargeMaxSpanM, 0.10f, 1.0f);
    r.propLipMarginM = std::clamp(r.propLipMarginM, r.lipMarginM, 4.0f);
    r.propLeanMaxDeg = std::clamp(r.propLeanMaxDeg, 0.0f, 3.0f);
    r.mossyBoulderScaleMax = std::max(r.mossyBoulderScaleMin, r.mossyBoulderScaleMax);
    r.lichenBoulderScaleMax = std::max(r.lichenBoulderScaleMin, r.lichenBoulderScaleMax);
    r.rockClusterScaleMax = std::max(r.rockClusterScaleMin, r.rockClusterScaleMax);
    r.screeStoneScaleMaxA = std::max(r.screeStoneScaleMinA, r.screeStoneScaleMaxA);
    r.screeStoneScaleMaxB = std::max(r.screeStoneScaleMinB, r.screeStoneScaleMaxB);
    r.ridgeRockScaleMax = std::max(r.ridgeRockScaleMin, r.ridgeRockScaleMax);
    r.ridgeRockRockScaleMax = std::max(r.ridgeRockRockScaleMin, r.ridgeRockRockScaleMax);
    r.cliffFernWalkScaleMax = std::max(r.cliffFernWalkScaleMin, r.cliffFernWalkScaleMax);
    r.cliffFernRockScaleMax = std::max(r.cliffFernRockScaleMin, r.cliffFernRockScaleMax);
    r.mossClumpScaleMax = std::max(r.mossClumpScaleMin, r.mossClumpScaleMax);
    r.treeRootScaleMax = std::max(r.treeRootScaleMin, r.treeRootScaleMax);
    r.fallenLogWalkScaleMax = std::max(r.fallenLogWalkScaleMin, r.fallenLogWalkScaleMax);
    r.fallenLogRockScaleMax = std::max(r.fallenLogRockScaleMin, r.fallenLogRockScaleMax);
    return r;
}

} // namespace colony
