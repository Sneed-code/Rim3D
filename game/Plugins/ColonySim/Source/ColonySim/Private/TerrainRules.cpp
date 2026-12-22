#include "ColonySim/TerrainRules.h"

#include "ColonySim/Defs.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <utility>

namespace colony {

namespace {

constexpr std::array<const char*, TerrainRules::kSurfaceCount> kTerrainRulesSurfaceKeys = {{
    "cliff_rock",
    "wet_rock",
    "scree",
    "gravel",
    "dirt",
    "dry_dirt",
    "mud",
    "forest_floor",
    "moss",
    "grass",
    "sand",
    "pebbles"
}};


float terrainRulesNum(const Def& d, const std::string& path, double fallback) {
    return static_cast<float>(d.number(path.c_str(), fallback));
}

bool terrainRulesCoastZone(const std::string& name, CoastZone& out) {
    static const std::array<std::pair<const char*, CoastZone>, 9> kZones = {{{"inland", CoastZone::Inland},
                                                                           {"back", CoastZone::Back},
                                                                           {"dune", CoastZone::Dune},
                                                                           {"beach", CoastZone::Beach},
                                                                           {"wrack", CoastZone::Wrack},
                                                                           {"lagoon", CoastZone::Lagoon},
                                                                           {"reefCrest", CoastZone::ReefCrest},
                                                                           {"foreReef", CoastZone::ForeReef},
                                                                           {"deep", CoastZone::Deep}}};
    for (const auto& z : kZones) {
        if (name == z.first) {
            out = z.second;
            return true;
        }
    }
    return false;
}

void terrainRulesReadCoast(const Def& d, TerrainRules& r) {
    if (!d.has("coast.shape")) {
        return;
    }
    MapCoast& c = r.coastShape;
    const std::string b = "coast.shape.";
    c.bayM = terrainRulesNum(d, b + "bayM", 60);
    c.baySpanM = std::max(20.0f, terrainRulesNum(d, b + "baySpanM", 420));
    c.coveM = terrainRulesNum(d, b + "coveM", 18);
    c.coveSpanM = std::max(8.0f, terrainRulesNum(d, b + "coveSpanM", 90));
    c.beachMinM = std::max(2.0f, terrainRulesNum(d, b + "beachMinM", 14));
    c.beachMaxM = std::max(c.beachMinM, terrainRulesNum(d, b + "beachMaxM", 38));
    // The beach top stays under the generator's sand line (1.2 m over the water table).
    c.beachTopM = std::clamp(terrainRulesNum(d, b + "beachTopM", 1.0), 0.3f, 1.15f);
    // The slope through the waterline (rise per metre), the same on both sides, so the water's edge falls between
    // cells wherever the shore line runs and never steps along the 1 m grid.
    c.foreshoreGrade = std::clamp(terrainRulesNum(d, b + "foreshoreGrade", 0.06), 0.01f, 0.3f);
    c.backM = std::max(4.0f, terrainRulesNum(d, b + "backM", 50));
    c.backGrade = std::clamp(terrainRulesNum(d, b + "backGrade", 0.03), 0.0f, 0.2f);
    c.duneM = std::clamp(terrainRulesNum(d, b + "duneM", 1.4), 0.0f, 4.0f);
    c.duneWidthM = std::max(2.0f, terrainRulesNum(d, b + "duneWidthM", 16));
    c.duneSpanM = std::max(4.0f, terrainRulesNum(d, b + "duneSpanM", 34));
    c.wrackM = std::max(0.5f, terrainRulesNum(d, b + "wrackM", 3));
    c.lagoonMinM = std::max(0.0f, terrainRulesNum(d, b + "lagoonMinM", 30));
    c.lagoonMaxM = std::max(c.lagoonMinM, terrainRulesNum(d, b + "lagoonMaxM", 110));
    // Lagoon and reef crest stay shallow water (wading), over the generator's deep line (1.5 m under the table).
    c.lagoonDepthMinM = std::clamp(terrainRulesNum(d, b + "lagoonDepthMinM", 0.5), 0.1f, 1.4f);
    c.lagoonDepthMaxM = std::clamp(terrainRulesNum(d, b + "lagoonDepthMaxM", 1.3), c.lagoonDepthMinM, 1.45f);
    c.reefMinM = std::max(0.0f, terrainRulesNum(d, b + "reefMinM", 10));
    c.reefMaxM = std::max(c.reefMinM, terrainRulesNum(d, b + "reefMaxM", 26));
    c.reefDepthM = std::clamp(terrainRulesNum(d, b + "reefDepthM", 0.3), 0.1f, 1.0f);
    c.reefPassSpanM = std::max(10.0f, terrainRulesNum(d, b + "reefPassSpanM", 70));
    c.reefPassShare = std::clamp(terrainRulesNum(d, b + "reefPassShare", 0.22), 0.0f, 1.0f);
    c.foreGrade = std::clamp(terrainRulesNum(d, b + "foreGrade", 0.35), 0.02f, 2.0f);
    c.seaDepthM = std::clamp(terrainRulesNum(d, b + "seaDepthM", 7), 2.0f, 12.0f);
    c.rockyShare = std::clamp(terrainRulesNum(d, b + "rockyShare", 0.25), 0.0f, 1.0f);
    c.rockySpanM = std::max(10.0f, terrainRulesNum(d, b + "rockySpanM", 160));
    c.widthSpanM = std::max(10.0f, terrainRulesNum(d, b + "widthSpanM", 140));
    r.coastShareMin = std::clamp(terrainRulesNum(d, "coast.shareMin", 0.12), 0.0f, 0.45f);
    r.coastShareMax = std::clamp(terrainRulesNum(d, "coast.shareMax", 0.3), r.coastShareMin, 0.45f);
    r.coastKeepMiddleM = std::max(0.0f, terrainRulesNum(d, "coast.keepMiddleM", 190));
    r.coastReefMinTempC = terrainRulesNum(d, "coast.reefMinTempC", 20);
    r.coastCoolShelfShare = std::clamp(terrainRulesNum(d, "coast.coolShelfShare", 0.3), 0.0f, 1.0f);

    for (const std::string& group : d.keys("coast.props")) {
        const std::string p = "coast.props." + group + ".";
        TerrainRules::ShoreProp prop;
        prop.group = group;
        for (const std::string& kind : d.keys((p + "kinds").c_str())) {
            const auto it = std::find(r.names.begin(), r.names.end(), kind);
            const std::string sizePath = p + "kinds." + kind;
            if (it == r.names.end() || d.count(sizePath.c_str()) != 3) {
                continue;
            }
            prop.kinds.push_back(static_cast<uint16_t>(it - r.names.begin()));
            prop.sizeM.push_back({static_cast<float>(d.numberAt(sizePath.c_str(), 0)), static_cast<float>(d.numberAt(sizePath.c_str(), 1)),
                                  static_cast<float>(d.numberAt(sizePath.c_str(), 2))});
        }
        for (size_t i = 0; i < d.count((p + "zones").c_str()); ++i) {
            CoastZone z{};
            if (terrainRulesCoastZone(d.textAt((p + "zones").c_str(), i), z)) {
                prop.zones.push_back(z);
            }
        }
        prop.chance = std::clamp(terrainRulesNum(d, p + "chance", 0.01), 0.0f, 1.0f);
        prop.patchSpanM = std::max(4.0f, terrainRulesNum(d, p + "patchSpanM", 20));
        prop.clusterThreshold = std::clamp(terrainRulesNum(d, p + "clusterThreshold", 0.4), 0.0f, 0.99f);
        prop.scaleMin = std::max(0.05f, terrainRulesNum(d, p + "scaleMin", 1));
        prop.scaleMax = std::max(prop.scaleMin, terrainRulesNum(d, p + "scaleMax", prop.scaleMin));
        prop.sinkFrac = std::clamp(terrainRulesNum(d, p + "sinkFrac", 0.2), 0.05f, 0.6f);
        prop.maxSpanM = std::clamp(terrainRulesNum(d, p + "maxSpanM", 0.4), 0.05f, 1.5f);
        prop.minDepthM = terrainRulesNum(d, p + "minDepthM", -100);
        prop.maxDepthM = terrainRulesNum(d, p + "maxDepthM", 100);
        prop.underwater = d.flag((p + "underwater").c_str(), false);
        prop.alongShore = d.flag((p + "alongShore").c_str(), false);
        prop.rocky = static_cast<int>(std::clamp<int64_t>(d.integer((p + "rocky").c_str(), 0), -1, 1));
        if (!prop.kinds.empty() && !prop.zones.empty()) {
            r.shoreProps.push_back(std::move(prop));
        }
    }
    c.on = true;  // the shape is read: Sim may lay a coast on a map
}

// data/defs/Rules/CliffScans.json; left out, the rock kit alone dresses the walls as before.
void terrainRulesReadCliffs(const Def& d, TerrainRules& r) {
    TerrainRules::Cliffs& c = r.cliffs;
    if (d.count("frontGrid") != 2) {
        return;
    }
    c.frontNx = std::clamp(static_cast<int>(d.numberAt("frontGrid", 0)), 1, 64);
    c.frontNz = std::clamp(static_cast<int>(d.numberAt("frontGrid", 1)), 1, 64);
    std::vector<std::string> names;
    for (const std::string& name : d.keys("scans")) {
        const std::string p = "scans." + name + ".";
        const std::string size = p + "sizeM", front = p + "front", ledges = p + "ledges";
        const size_t bins = static_cast<size_t>(c.frontNx) * static_cast<size_t>(c.frontNz);
        if (d.count(size.c_str()) != 3 || d.count(front.c_str()) != bins) {
            continue;
        }
        TerrainRules::CliffScan scan;
        scan.kind = static_cast<uint16_t>(r.names.size());
        scan.w = std::max(0.1f, static_cast<float>(d.numberAt(size.c_str(), 0)));
        scan.d = std::max(0.1f, static_cast<float>(d.numberAt(size.c_str(), 1)));
        scan.h = std::max(0.1f, static_cast<float>(d.numberAt(size.c_str(), 2)));
        scan.back = std::max(0.1f, terrainRulesNum(d, p + "backM", 1));
        for (size_t i = 0; i < bins; ++i) {
            scan.front.push_back(static_cast<float>(d.numberAt(front.c_str(), i)));
        }
        for (size_t i = 0; i + 2 < d.count(ledges.c_str()); i += 3) {
            scan.ledges.push_back({static_cast<float>(d.numberAt(ledges.c_str(), i)), static_cast<float>(d.numberAt(ledges.c_str(), i + 1)),
                                   static_cast<float>(d.numberAt(ledges.c_str(), i + 2))});
        }
        if (name.rfind("Talus_", 0) == 0 || d.flag((p + "talus").c_str(), false)) {
            c.talus.push_back(static_cast<int>(c.scans.size()));
        }
        r.names.push_back(name);
        names.push_back(name);
        c.scans.push_back(std::move(scan));
    }
    for (const std::string& rock : d.keys("rocks")) {
        std::vector<int> members;
        const std::string p = "rocks." + rock;
        for (size_t i = 0; i < d.count(p.c_str()); ++i) {
            const auto it = std::find(names.begin(), names.end(), d.textAt(p.c_str(), i));
            if (it != names.end()) {
                members.push_back(static_cast<int>(it - names.begin()));
            }
        }
        if (!members.empty()) {
            c.rocks.push_back({rock, std::move(members)});
            const std::string look = "looks." + rock + ".";
            const std::string colour = look + "color";
            std::array<float, 4> shade = {0.3f, 0.3f, 0.3f, 0.0f};
            if (d.count(colour.c_str()) == 3) {
                for (size_t i = 0; i < 3; ++i) {
                    shade[i] = std::clamp(static_cast<float>(d.numberAt(colour.c_str(), i)), 0.0f, 1.0f);
                }
                shade[3] = std::clamp(terrainRulesNum(d, look + "pull", 0.5), 0.0f, 1.0f);
            }
            c.looks.push_back(shade);
        }
    }
    c.reachPerM = std::max(0.0f, terrainRulesNum(d, "skin.reachPerM", 0.085));
    c.reachMinM = std::max(0.3f, terrainRulesNum(d, "skin.reachMinM", 1.1));
    c.reachMaxM = std::clamp(terrainRulesNum(d, "skin.reachMaxM", 3.6), c.reachMinM, 6.0f);
    c.curve = std::clamp(terrainRulesNum(d, "skin.curve", 1.5), 1.0f, 4.0f);
    c.waverM = std::clamp(terrainRulesNum(d, "skin.waverM", 0.9), 0.0f, 1.5f);
    c.waverSpanM = std::max(2.0f, terrainRulesNum(d, "skin.waverSpanM", 7));
    c.blockM = std::clamp(static_cast<int>(d.integer("lay.blockM", 4)), 2, 16);
    c.steepGrade = std::max(0.2f, terrainRulesNum(d, "lay.steepGrade", 1.05));
    c.coverage = std::clamp(terrainRulesNum(d, "lay.coverage", 1.9), 0.0f, 6.0f);
    c.scaleMin = std::max(0.1f, terrainRulesNum(d, "lay.scaleMin", 0.8));
    c.scaleMax = std::clamp(terrainRulesNum(d, "lay.scaleMax", 1.35), c.scaleMin, 3.0f);
    c.sinkMin = std::clamp(terrainRulesNum(d, "lay.sinkMin", 0.06), 0.0f, 0.8f);
    c.sinkMax = std::clamp(terrainRulesNum(d, "lay.sinkMax", 0.2), c.sinkMin, 0.8f);
    c.proudM = terrainRulesNum(d, "lay.proudM", 0.45);
    c.courseStep = std::clamp(terrainRulesNum(d, "lay.courseStep", 0.62), 0.2f, 1.0f);
    c.yawJitterDeg = std::clamp(terrainRulesNum(d, "lay.yawJitterDeg", 9), 0.0f, 45.0f);
    c.leanMaxDeg = std::clamp(terrainRulesNum(d, "lay.leanMaxDeg", 34), 0.0f, 60.0f);
    c.walkClearM = std::max(0.0f, terrainRulesNum(d, "lay.walkClearM", 2.3));
    c.walkInM = std::clamp(terrainRulesNum(d, "lay.walkInM", 0.0f), 0.0f, 0.5f);
    c.looseMax = std::clamp(terrainRulesNum(d, "lay.looseMax", 0.4f), 0.0f, 1.0f);
    c.tries = std::clamp(static_cast<int>(d.integer("lay.tries", 4)), 1, 16);
    c.pushMaxM = std::clamp(terrainRulesNum(d, "lay.pushMaxM", 3.2), 0.0f, 6.0f);
    c.footGapM = std::max(0.0f, terrainRulesNum(d, "lay.footGapM", 0.5));
    c.footGapMaxM = std::max(c.footGapM, terrainRulesNum(d, "lay.footGapMaxM", 0.9));
    c.tuckShown = std::clamp(terrainRulesNum(d, "lay.tuckShown", 0.5), 0.0f, 1.0f);
    c.patchTries = std::clamp(static_cast<int>(terrainRulesNum(d, "lay.patchTries", 3)), 0, 8);
    c.patchMinM = std::max(0.5f, terrainRulesNum(d, "lay.patchMinM", 2.0));
    c.patchMaxM = std::max(c.patchMinM, terrainRulesNum(d, "lay.patchMaxM", 4.5));
    c.patchShown = std::clamp(terrainRulesNum(d, "lay.patchShown", 0.2), 0.0f, 1.0f);
    c.patchLooseMax = std::clamp(terrainRulesNum(d, "lay.patchLooseMax", 0.45), 0.0f, 1.0f);
    c.skinBackM = std::clamp(terrainRulesNum(d, "lay.skinBackM", 0.4), 0.0f, 1.0f);
    c.dugDeepM = std::clamp(terrainRulesNum(d, "lay.dugDeepM", 0.3), 0.05f, 0.8f);
    c.fallDeepM = std::clamp(terrainRulesNum(d, "lay.fallDeepM", 0.6), 0.05f, 0.8f);
    c.bushBuriedM = std::max(0.0f, terrainRulesNum(d, "plants.bushBuriedM", 0.9));
    c.treeBuriedM = std::max(0.0f, terrainRulesNum(d, "plants.treeBuriedM", 2.2));
    c.minShown = std::clamp(terrainRulesNum(d, "lay.minShown", 0.3), 0.0f, 1.0f);
    c.talusChance = std::clamp(terrainRulesNum(d, "talus.chance", 0.3), 0.0f, 1.0f);
    c.talusScaleMin = std::max(0.1f, terrainRulesNum(d, "talus.scaleMin", 0.5));
    c.talusScaleMax = std::clamp(terrainRulesNum(d, "talus.scaleMax", 1.25), c.talusScaleMin, 3.0f);
    c.talusMinCliffM = std::max(0.0f, terrainRulesNum(d, "talus.minCliffM", 5));
    c.talusSinkMin = std::clamp(terrainRulesNum(d, "talus.sinkMin", 0.25), 0.0f, 0.8f);
    c.talusSinkMax = std::clamp(terrainRulesNum(d, "talus.sinkMax", 0.5), c.talusSinkMin, 0.8f);
    c.rubbleChance = std::clamp(terrainRulesNum(d, "talus.rubbleChance", 0), 0.0f, 1.0f);
    c.rubbleMin = std::clamp(terrainRulesNum(d, "talus.rubbleMinM", 0.5), 0.1f, 3.0f);
    c.rubbleMax = std::clamp(terrainRulesNum(d, "talus.rubbleMaxM", 1.1), c.rubbleMin, 3.0f);
    c.ledgeChance = std::clamp(terrainRulesNum(d, "plants.ledgeChance", 0.5), 0.0f, 1.0f);
    c.coastChance = std::clamp(terrainRulesNum(d, "plants.coastChance", 0.12), 0.0f, 1.0f);
    c.coastM = std::max(0.0f, terrainRulesNum(d, "plants.coastM", 7));
    c.plantScaleMin = std::max(0.1f, terrainRulesNum(d, "plants.scaleMin", 0.7));
    c.plantScaleMax = std::max(c.plantScaleMin, terrainRulesNum(d, "plants.scaleMax", 1.5));
    for (const std::string& name : d.keys("plants.kinds")) {
        const std::string p = "plants.kinds." + name + ".";
        TerrainRules::CliffPlant plant;
        plant.kind = static_cast<uint16_t>(r.names.size());
        plant.weight = std::max(0.0f, terrainRulesNum(d, p + "weight", 1));
        plant.scaleMin = std::max(0.05f, terrainRulesNum(d, p + "scaleMin", 0.8));
        plant.scaleMax = std::max(plant.scaleMin, terrainRulesNum(d, p + "scaleMax", 1.3));
        plant.tree = d.flag((p + "tree").c_str(), false);
        r.names.push_back(name);
        c.plants.push_back(plant);
    }
    c.ledgeBushShare = std::clamp(terrainRulesNum(d, "plants.ledgeBushShare", 0.4), 0.0f, 1.0f);
    c.plantSpacingM = std::clamp(terrainRulesNum(d, "plants.spacingM", 2.5), 1.0f, 16.0f);
    c.plantChance = std::clamp(terrainRulesNum(d, "plants.chance", 0.8), 0.0f, 1.0f);
    c.plantMaxGrade = std::max(0.05f, terrainRulesNum(d, "plants.maxGrade", 1.1));
    c.treeMaxGrade = std::max(0.05f, terrainRulesNum(d, "plants.treeMaxGrade", 0.8));
    c.treeInM = std::max(0.0f, terrainRulesNum(d, "plants.treeInM", 2.5));
    c.bankM = std::clamp(terrainRulesNum(d, "skin.bankM", 0), 0.0f, 3.0f);
    c.bankGrade = std::clamp(terrainRulesNum(d, "skin.bankGrade", 0.5), 0.0f, 1.0f);
    c.on = !c.rocks.empty();
}

void terrainRulesReadFarms(const Def& d, TerrainRules& r) {
    for (const std::string& plant : d.keys("farms.crops")) {
        const std::string p = "farms.crops." + plant + ".";
        r.farmCrops.push_back({plant, std::max(0.0f, terrainRulesNum(d, p + "weight", 1)), terrainRulesNum(d, p + "minTempC", -100),
                               terrainRulesNum(d, p + "maxTempC", 100)});
    }
    r.farmRingM = std::clamp(terrainRulesNum(d, "farms.ringM", 70), 0.0f, 200.0f);
    r.farmGapM = std::clamp(terrainRulesNum(d, "farms.gapM", 4), 1.0f, 40.0f);
    r.farmFieldMinM = std::clamp(terrainRulesNum(d, "farms.fieldMinM", 8), 3.0f, 60.0f);
    r.farmFieldMaxM = std::clamp(terrainRulesNum(d, "farms.fieldMaxM", 22), r.farmFieldMinM, 80.0f);
    r.farmPathM = std::clamp(terrainRulesNum(d, "farms.pathM", 2), 1.0f, 8.0f);
    r.farmMaxFields = static_cast<int>(std::clamp<int64_t>(d.integer("farms.maxFields", 10), 0, 64));
    r.farmMinFill = std::clamp(terrainRulesNum(d, "farms.minFill", 0.8), 0.3f, 1.0f);
    r.farmMaxGrade = std::clamp(terrainRulesNum(d, "farms.maxGrade", 0.12), 0.01f, 1.0f);
    r.farmGrowthMin = std::clamp(terrainRulesNum(d, "farms.growthMin", 0.15), 0.0f, 1.0f);
    r.farmGrowthMax = std::clamp(terrainRulesNum(d, "farms.growthMax", 0.95), r.farmGrowthMin, 1.0f);
    r.farmFenceChance = std::clamp(terrainRulesNum(d, "farms.fenceChance", 0.6), 0.0f, 1.0f);
    r.farmStackChance = std::clamp(terrainRulesNum(d, "farms.stackChance", 0.35), 0.0f, 1.0f);
    r.farmFallowChance = std::clamp(terrainRulesNum(d, "farms.fallowChance", 0.12), 0.0f, 1.0f);
}

} // namespace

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

    // surfaces
    r.surfaceBlendSharpness = static_cast<float>(d->number("surfaces.blendSharpness", 6.5));
    r.surfaceSlopeWeight = static_cast<float>(d->number("surfaces.slopeWeight", 0.09));
    r.surfaceWetWeight = static_cast<float>(d->number("surfaces.wetWeight", 0.09));
    r.surfaceShadeWeight = static_cast<float>(d->number("surfaces.shadeWeight", 0.08));
    for (size_t s = 0; s < kSurfaceCount; ++s) {
        const std::string base = std::string("surfaces.") + kTerrainRulesSurfaceKeys[s];
        auto& group = r.surfaces[s];
        group.patchSpanM = static_cast<float>(d->number((base + ".patchSpanM").c_str(), 30.0));
        group.detailSpanM = static_cast<float>(d->number((base + ".detailSpanM").c_str(), 12.0));
        const std::string layersPath = base + ".layers";
        const size_t n = d->count(layersPath.c_str());
        group.layers.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            group.layers.push_back(d->textAt(layersPath.c_str(), i));
        }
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
    r.faceYawJitterDeg = static_cast<float>(d->number("stone.faceYawJitterDeg", 4.5));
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
    r.courseWidthJitter = static_cast<float>(d->number("stone.courseWidthJitter", 0.14));
    r.courseJitter = static_cast<float>(d->number("stone.courseJitter"));
    r.courseShiftM = static_cast<float>(d->number("stone.courseShiftM"));
    r.seamRecessSpanM = static_cast<float>(d->number("stone.seamRecessSpanM", 6.5));
    r.seamRecessJitterM = static_cast<float>(d->number("stone.seamRecessJitterM", 0.035));
    r.seamCoverMinHeightM = static_cast<float>(d->number("stone.seamCoverMinHeightM", 2.4));
    r.seamCoverChance = static_cast<float>(d->number("stone.seamCoverChance", 0.72));
    r.seamCoverWidthMin = static_cast<float>(d->number("stone.seamCoverWidthMin", 0.30));
    r.seamCoverWidthMax = static_cast<float>(d->number("stone.seamCoverWidthMax", 0.46));
    r.seamScreeChance = static_cast<float>(d->number("stone.seamScreeChance", 0.38));
    r.clusterThreshold = static_cast<float>(d->number("stone.clusterThreshold"));
    r.clusterScale = static_cast<float>(d->number("stone.clusterScale"));

    // props
    r.propPatchSpanM = static_cast<float>(d->number("props.patchSpanM", 9.0));
    r.propClusterThreshold = static_cast<float>(d->number("props.clusterThreshold", 0.48));
    r.propMaxSpanM = static_cast<float>(d->number("props.maxSpanM", 0.30));
    r.propLargeMaxSpanM = static_cast<float>(d->number("props.largeMaxSpanM", 0.35));
    r.propLipMarginM = static_cast<float>(d->number("props.lipMarginM", 1.05));
    r.propLeanMaxDeg = static_cast<float>(d->number("props.leanMaxDeg", 2.5));

    r.mossyBoulderChance = static_cast<float>(d->number("props.mossyBoulder.chance", 0.12));
    r.mossyBoulderMinMoss = static_cast<float>(d->number("props.mossyBoulder.minMoss", 0.35));
    r.mossyBoulderMinShade = static_cast<float>(d->number("props.mossyBoulder.minShade", 0.20));
    r.mossyBoulderMaxGrade = static_cast<float>(d->number("props.mossyBoulder.maxGrade", 0.65));
    r.mossyBoulderScaleMin = static_cast<float>(d->number("props.mossyBoulder.scaleMin", 0.55));
    r.mossyBoulderScaleMax = static_cast<float>(d->number("props.mossyBoulder.scaleMax", 1.00));
    r.mossyBoulderSinkFrac = static_cast<float>(d->number("props.mossyBoulder.sinkFrac", 0.20));

    r.lichenBoulderChance = static_cast<float>(d->number("props.lichenBoulder.chance", 0.09));
    r.lichenBoulderMinBare = static_cast<float>(d->number("props.lichenBoulder.minBare", 0.48));
    r.lichenBoulderMaxGrade = static_cast<float>(d->number("props.lichenBoulder.maxGrade", 0.65));
    r.lichenBoulderScaleMin = static_cast<float>(d->number("props.lichenBoulder.scaleMin", 0.50));
    r.lichenBoulderScaleMax = static_cast<float>(d->number("props.lichenBoulder.scaleMax", 0.88));
    r.lichenBoulderSinkFrac = static_cast<float>(d->number("props.lichenBoulder.sinkFrac", 0.22));

    r.rockClusterChance = static_cast<float>(d->number("props.rockCluster.chance", 0.06));
    r.rockClusterMinBare = static_cast<float>(d->number("props.rockCluster.minBare", 0.46));
    r.rockClusterMaxGrade = static_cast<float>(d->number("props.rockCluster.maxGrade", 0.55));
    r.rockClusterScaleMin = static_cast<float>(d->number("props.rockCluster.scaleMin", 0.38));
    r.rockClusterScaleMax = static_cast<float>(d->number("props.rockCluster.scaleMax", 0.62));
    r.rockClusterSinkFrac = static_cast<float>(d->number("props.rockCluster.sinkFrac", 0.25));

    r.flatSlabChance = static_cast<float>(d->number("props.flatSlab.chance", 0.075));
    r.flatSlabMinBare = static_cast<float>(d->number("props.flatSlab.minBare", 0.36));
    r.flatSlabMaxGrade = static_cast<float>(d->number("props.flatSlab.maxGrade", 0.48));
    r.flatSlabSinkFrac = static_cast<float>(d->number("props.flatSlab.sinkFrac", 0.26));

    r.screeStoneChanceA = static_cast<float>(d->number("props.screeStone.chanceA", 0.22));
    r.screeStoneChanceB = static_cast<float>(d->number("props.screeStone.chanceB", 0.20));
    r.screeStoneMinScree = static_cast<float>(d->number("props.screeStone.minScree", 0.28));
    r.screeStoneMaxRockDist = static_cast<int>(d->integer("props.screeStone.maxRockDist", 6));
    r.screeStoneMinGrade = static_cast<float>(d->number("props.screeStone.minGrade", 0.16));
    r.screeStoneScaleMinA = static_cast<float>(d->number("props.screeStone.scaleMinA", 1.00));
    r.screeStoneScaleMaxA = static_cast<float>(d->number("props.screeStone.scaleMaxA", 2.10));
    r.screeStoneScaleMinB = static_cast<float>(d->number("props.screeStone.scaleMinB", 0.85));
    r.screeStoneScaleMaxB = static_cast<float>(d->number("props.screeStone.scaleMaxB", 1.65));
    r.screeStoneSinkFrac = static_cast<float>(d->number("props.screeStone.sinkFrac", 0.25));

    r.screePileChance = static_cast<float>(d->number("props.screePile.chance", 0.14));
    r.screePileMinScree = static_cast<float>(d->number("props.screePile.minScree", 0.34));
    r.screePileMaxRockDist = static_cast<int>(d->integer("props.screePile.maxRockDist", 5));
    r.screePileSinkFrac = static_cast<float>(d->number("props.screePile.sinkFrac", 0.26));

    r.pebbleChance = static_cast<float>(d->number("props.pebbleCluster.chance", 0.16));
    r.pebbleMaxWetDist = static_cast<int>(d->integer("props.pebbleCluster.maxWetDist", 3));
    r.pebbleMaxGrade = static_cast<float>(d->number("props.pebbleCluster.maxGrade", 0.35));
    r.pebbleSinkFrac = static_cast<float>(d->number("props.pebbleCluster.sinkFrac", 0.24));

    r.ridgeRockChance = static_cast<float>(d->number("props.ridgeRock.chance", 0.14));
    r.ridgeRockMinBare = static_cast<float>(d->number("props.ridgeRock.minBare", 0.34));
    r.ridgeRockMinGrade = static_cast<float>(d->number("props.ridgeRock.minGrade", 0.18));
    r.ridgeRockMaxWet = static_cast<float>(d->number("props.ridgeRock.maxWet", 0.52));
    r.ridgeRockScaleMin = static_cast<float>(d->number("props.ridgeRock.scaleMin", 0.75));
    r.ridgeRockScaleMax = static_cast<float>(d->number("props.ridgeRock.scaleMax", 1.12));
    r.ridgeRockRockScaleMin = static_cast<float>(d->number("props.ridgeRock.rockScaleMin", 0.90));
    r.ridgeRockRockScaleMax = static_cast<float>(d->number("props.ridgeRock.rockScaleMax", 1.65));
    r.ridgeRockSinkFrac = static_cast<float>(d->number("props.ridgeRock.sinkFrac", 0.24));

    r.cliffFernChanceA = static_cast<float>(d->number("props.cliffFern.chanceA", 0.13));
    r.cliffFernChanceB = static_cast<float>(d->number("props.cliffFern.chanceB", 0.12));
    r.cliffFernMinFern = static_cast<float>(d->number("props.cliffFern.minFern", 0.26));
    r.cliffFernMinShade = static_cast<float>(d->number("props.cliffFern.minShade", 0.20));
    r.cliffFernMinWet = static_cast<float>(d->number("props.cliffFern.minWet", 0.28));
    r.cliffFernMaxRockDist = static_cast<int>(d->integer("props.cliffFern.maxRockDist", 4));
    r.cliffFernMinRunoff = static_cast<float>(d->number("props.cliffFern.minRunoff", 0.20));
    r.cliffFernMaxGrade = static_cast<float>(d->number("props.cliffFern.maxGrade", 0.55));
    r.cliffFernWalkScaleMin = static_cast<float>(d->number("props.cliffFern.walkScaleMin", 0.30));
    r.cliffFernWalkScaleMax = static_cast<float>(d->number("props.cliffFern.walkScaleMax", 0.40));
    r.cliffFernRockScaleMin = static_cast<float>(d->number("props.cliffFern.rockScaleMin", 0.65));
    r.cliffFernRockScaleMax = static_cast<float>(d->number("props.cliffFern.rockScaleMax", 1.10));
    r.cliffFernSinkFrac = static_cast<float>(d->number("props.cliffFern.sinkFrac", 0.16));

    r.gullyPlantChance = static_cast<float>(d->number("props.gullyPlant.chance", 0.09));
    r.gullyPlantMinWet = static_cast<float>(d->number("props.gullyPlant.minWet", 0.38));
    r.gullyPlantMinFern = static_cast<float>(d->number("props.gullyPlant.minFern", 0.30));
    r.gullyPlantMaxGrade = static_cast<float>(d->number("props.gullyPlant.maxGrade", 0.48));
    r.gullyPlantSinkFrac = static_cast<float>(d->number("props.gullyPlant.sinkFrac", 0.18));

    r.mossClumpChance = static_cast<float>(d->number("props.mossClump.chance", 0.16));
    r.mossClumpMinMoss = static_cast<float>(d->number("props.mossClump.minMoss", 0.42));
    r.mossClumpMinWet = static_cast<float>(d->number("props.mossClump.minWet", 0.30));
    r.mossClumpMaxRockDist = static_cast<int>(d->integer("props.mossClump.maxRockDist", 4));
    r.mossClumpMaxGrade = static_cast<float>(d->number("props.mossClump.maxGrade", 0.60));
    r.mossClumpScaleMin = static_cast<float>(d->number("props.mossClump.scaleMin", 0.70));
    r.mossClumpScaleMax = static_cast<float>(d->number("props.mossClump.scaleMax", 1.18));
    r.mossClumpSinkFrac = static_cast<float>(d->number("props.mossClump.sinkFrac", 0.22));

    r.treeRootChance = static_cast<float>(d->number("props.treeRoot.chance", 0.048));
    r.treeRootMinMoss = static_cast<float>(d->number("props.treeRoot.minMoss", 0.30));
    r.treeRootMaxBare = static_cast<float>(d->number("props.treeRoot.maxBare", 0.48));
    r.treeRootMaxRockDist = static_cast<int>(d->integer("props.treeRoot.maxRockDist", 5));
    r.treeRootMaxGrade = static_cast<float>(d->number("props.treeRoot.maxGrade", 0.32));
    r.treeRootScaleMin = static_cast<float>(d->number("props.treeRoot.scaleMin", 0.58));
    r.treeRootScaleMax = static_cast<float>(d->number("props.treeRoot.scaleMax", 0.85));
    r.treeRootSinkFrac = static_cast<float>(d->number("props.treeRoot.sinkFrac", 0.28));

    r.fallenLogChance = static_cast<float>(d->number("props.fallenLog.chance", 0.032));
    r.fallenLogMinMoss = static_cast<float>(d->number("props.fallenLog.minMoss", 0.36));
    r.fallenLogMinWet = static_cast<float>(d->number("props.fallenLog.minWet", 0.26));
    r.fallenLogMaxGrade = static_cast<float>(d->number("props.fallenLog.maxGrade", 0.24));
    r.fallenLogWalkScaleMin = static_cast<float>(d->number("props.fallenLog.walkScaleMin", 0.42));
    r.fallenLogWalkScaleMax = static_cast<float>(d->number("props.fallenLog.walkScaleMax", 0.54));
    r.fallenLogRockScaleMin = static_cast<float>(d->number("props.fallenLog.rockScaleMin", 0.60));
    r.fallenLogRockScaleMax = static_cast<float>(d->number("props.fallenLog.rockScaleMax", 0.94));
    r.fallenLogWalkSinkFrac = static_cast<float>(d->number("props.fallenLog.walkSinkFrac", 0.42));
    r.fallenLogRockSinkFrac = static_cast<float>(d->number("props.fallenLog.rockSinkFrac", 0.28));

    r.treeStumpChance = static_cast<float>(d->number("props.treeStump.chance", 0.025));
    r.treeStumpMinMoss = static_cast<float>(d->number("props.treeStump.minMoss", 0.32));
    r.treeStumpMaxGrade = static_cast<float>(d->number("props.treeStump.maxGrade", 0.30));
    r.treeStumpSinkFrac = static_cast<float>(d->number("props.treeStump.sinkFrac", 0.30));

    r.fallenBranchChance = static_cast<float>(d->number("props.fallenBranch.chance", 0.036));
    r.fallenBranchMinMoss = static_cast<float>(d->number("props.fallenBranch.minMoss", 0.28));
    r.fallenBranchMaxGrade = static_cast<float>(d->number("props.fallenBranch.maxGrade", 0.34));
    r.fallenBranchSinkFrac = static_cast<float>(d->number("props.fallenBranch.sinkFrac", 0.26));

    r.deadTreeChance = static_cast<float>(d->number("props.deadTree.chance", 0.035));
    r.deadTreeMinBare = static_cast<float>(d->number("props.deadTree.minBare", 0.42));
    r.deadTreeMaxGrade = static_cast<float>(d->number("props.deadTree.maxGrade", 0.45));
    r.deadTreeSinkFrac = static_cast<float>(d->number("props.deadTree.sinkFrac", 0.22));

    r.driftwoodChance = static_cast<float>(d->number("props.driftwood.chance", 0.055));
    r.driftwoodMaxWetDist = static_cast<int>(d->integer("props.driftwood.maxWetDist", 3));
    r.driftwoodMaxGrade = static_cast<float>(d->number("props.driftwood.maxGrade", 0.26));
    r.driftwoodSinkFrac = static_cast<float>(d->number("props.driftwood.sinkFrac", 0.34));

    r.grassClumpChance = static_cast<float>(d->number("props.grassClump.chance", 0.018));
    r.grassClumpMinGrass = static_cast<float>(d->number("props.grassClump.minGrass", 0.42));
    r.grassClumpMaxGrade = static_cast<float>(d->number("props.grassClump.maxGrade", 0.40));
    r.grassClumpSinkFrac = static_cast<float>(d->number("props.grassClump.sinkFrac", 0.18));

    r.groundCoverChance = static_cast<float>(d->number("props.groundCover.chance", 0.016));
    r.groundCoverMinMoss = static_cast<float>(d->number("props.groundCover.minMoss", 0.34));
    r.groundCoverMaxGrade = static_cast<float>(d->number("props.groundCover.maxGrade", 0.42));
    r.groundCoverSinkFrac = static_cast<float>(d->number("props.groundCover.sinkFrac", 0.20));

    // coast and farms (docs/design/coast-farms.md). Missing sections leave them off.
    terrainRulesReadCoast(*d, r);
    terrainRulesReadFarms(*d, r);
    if (const Def* cliffs = defs.find("Rules", "CliffScans")) {
        terrainRulesReadCliffs(*cliffs, r);
    }

    // A missing scale would divide by zero. As with a missing def, keep the original generator.
    if (std::min({r.edgeFadeM,  r.footFadeM,  r.flowScale,   r.buttressSpanM, r.cliffM,     r.talusM,     r.streamFadeM, r.tableDepthM,
                  r.steepGrade, r.highM,      r.skyGrade,    r.tintSpanM,     r.weatherM,   r.fanHeightM, r.rimSpacingM, r.scaleMin,
                  r.talusGrade, r.crestStepM, r.gullyDepthM, r.ravineDepthM,  r.basinSpanM, r.spurSpanM,  r.patchSpanM,  r.shelfGrade,
                  r.propPatchSpanM, r.seamRecessSpanM}) <= 0 ||
        r.scaleMax < r.scaleMin || r.cutM < 0 || r.fillM < 0) {
        return {};
    }
    // Surface blending safety bounds.
    r.surfaceBlendSharpness = std::clamp(r.surfaceBlendSharpness, 1.0f, 16.0f);
    r.surfaceSlopeWeight = std::clamp(r.surfaceSlopeWeight, 0.0f, 0.5f);
    r.surfaceWetWeight = std::clamp(r.surfaceWetWeight, 0.0f, 0.5f);
    r.surfaceShadeWeight = std::clamp(r.surfaceShadeWeight, 0.0f, 0.5f);
    for (auto& group : r.surfaces) {
        group.patchSpanM = std::max(4.0f, group.patchSpanM);
        group.detailSpanM = std::max(2.0f, group.detailSpanM);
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
    r.courseWidthJitter = std::clamp(r.courseWidthJitter, 0.0f, 0.25f);
    r.overlapM = std::clamp(r.overlapM, 0.0f, 0.45f);
    r.courseShiftM = std::clamp(r.courseShiftM, 0.0f, 0.5f);
    r.seamRecessJitterM = std::clamp(r.seamRecessJitterM, 0.0f, 0.08f);
    r.seamCoverMinHeightM = std::clamp(r.seamCoverMinHeightM, 1.2f, 12.0f);
    r.seamCoverChance = std::clamp(r.seamCoverChance, 0.0f, 1.0f);
    r.seamCoverWidthMin = std::clamp(r.seamCoverWidthMin, 0.20f, 0.60f);
    r.seamCoverWidthMax = std::clamp(r.seamCoverWidthMax, r.seamCoverWidthMin, 0.70f);
    r.seamScreeChance = std::clamp(r.seamScreeChance, 0.0f, 1.0f);
    r.clusterScale = std::clamp(r.clusterScale, 1.0f, 2.0f);
    r.clusterThreshold = std::clamp(r.clusterThreshold, 0.0f, 0.99f);
    r.courseJitter = std::clamp(r.courseJitter, 0.0f, 0.5f);
    // Hard safety limits for the measured 1 x 0.9 m wall envelope and 46.2 mm foliage.
    r.showM = std::clamp(r.showM, 0.0f, 0.15f);
    r.faceInsetM = std::clamp(r.faceInsetM, 0.05f, 0.09f);
    r.depthJitter = std::clamp(r.depthJitter, 0.0f, 0.05f);
    r.yawJitter = std::clamp(r.yawJitter, 0.0f, 0.3f);
    r.faceYawJitterDeg = std::clamp(r.faceYawJitterDeg, r.yawJitter, 8.0f);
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
