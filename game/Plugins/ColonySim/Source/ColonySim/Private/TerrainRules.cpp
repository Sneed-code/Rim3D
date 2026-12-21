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
    // A missing scale would divide by zero. As with a missing def, keep the original generator.
    if (std::min({r.edgeFadeM,  r.footFadeM,  r.flowScale,   r.buttressSpanM, r.cliffM,     r.talusM,     r.streamFadeM, r.tableDepthM,
                  r.steepGrade, r.highM,      r.skyGrade,    r.tintSpanM,     r.weatherM,   r.fanHeightM, r.rimSpacingM, r.scaleMin,
                  r.talusGrade, r.crestStepM, r.gullyDepthM, r.ravineDepthM,  r.basinSpanM, r.spurSpanM,  r.patchSpanM,  r.shelfGrade}) <=
            0 ||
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
    return r;
}

} // namespace colony
