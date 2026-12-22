// Sea coasts, reefs and crop fields round settlements (docs/design/coast-farms.md).
#include "ColonySim/Defs.h"
#include "ColonySim/Farmland.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/TerrainDress.h"
#include "ColonySim/TerrainRules.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

#define COAST_REQUIRE(cond) \
    do {                    \
        CHECK((cond));      \
        if (!(cond)) {      \
            return;         \
        }                   \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> coastFarmDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

const TerrainRules& coastFarmRules() {
    static const TerrainRules rules = TerrainRules::read(*coastFarmDefs());
    return rules;
}

std::unique_ptr<Map> coastFarmMap(uint64_t seed, float deg) {
    MapSettings s{1024, 1024, seed};
    s.terrainRules = &coastFarmRules();
    s.coastDeg = deg;
    s.coastShare = 0.25f;
    return std::make_unique<Map>(s);
}

}  // namespace

TEST_CASE("a coast map has beach, lagoon, reef and deep sea on its sea side, and land in the middle") {
    COAST_REQUIRE(coastFarmRules().coastShape.on);
    for (const float deg : {0.0f, 135.0f}) {
        const auto map = coastFarmMap(42, deg);
        const MapCoast& coast = map->coast();
        COAST_REQUIRE(coast.on);
        const float wt = map->waterTable();
        int deep = 0, shallow = 0, sand = 0, crest = 0, inlandChanged = 0;
        for (int y = 0; y < map->height(); ++y) {
            for (int x = 0; x < map->width(); ++x) {
                const CellPos c{x, y};
                const MapCoast::Here h = coast.at(static_cast<float>(x), static_cast<float>(y));
                const Terrain t = map->terrain(c);
                if (h.zone == CoastZone::Deep && t == Terrain::Water) {
                    ++deep;
                }
                if (h.zone == CoastZone::Lagoon && t == Terrain::ShallowWater) {
                    ++shallow;
                }
                if (h.zone == CoastZone::Beach && (t == Terrain::Sand || t == Terrain::RoughStone)) {
                    ++sand;
                }
                if (h.zone == CoastZone::ReefCrest && t == Terrain::ShallowWater && wt - map->groundHeight(c) <= coast.reefDepthM + 0.05f) {
                    ++crest;  // the crest top, at the reef's depth (its edges slope to the lagoon floor)
                }
                if (h.zone == CoastZone::Beach && (t == Terrain::Sand || t == Terrain::RoughStone)) {
                    // The beach is dry sand over the water, under the generator's sand line (rivers cut through it).
                    CHECK(map->groundHeight(c) >= wt);
                    CHECK(map->groundHeight(c) < wt + 1.2f);
                }
                if (h.s < -(h.beachW + coast.backM) - 1.0f && map->terrain(c) == Terrain::Water && h.zone != CoastZone::Inland) {
                    ++inlandChanged;
                }
            }
        }
        CHECK(deep > 2000);
        CHECK(shallow > 2000);
        CHECK(sand > 1000);
        CHECK(crest > 200);
        CHECK(inlandChanged == 0);
        // The colony's start stays dry land.
        const CellPos middle{map->width() / 2, map->height() / 2};
        CHECK(map->groundHeight(middle) > wt + 1.0f);
        CHECK(coast.at(static_cast<float>(middle.x), static_cast<float>(middle.y)).zone == CoastZone::Inland);
    }
}

TEST_CASE("a cool sea has no reef: a narrow wading shelf, then the slope down") {
    COAST_REQUIRE(coastFarmRules().coastShape.on);
    CHECK(coastFarmRules().coastReefMinTempC > 15.0f);
    MapSettings s{1024, 1024, 42};
    s.terrainRules = &coastFarmRules();
    s.coastDeg = 0.0f;
    s.coastShare = 0.25f;
    s.coastReefs = false;
    const Map cool(s);
    const MapCoast& coast = cool.coast();
    COAST_REQUIRE(coast.on);
    CHECK(coast.reefMaxM == 0.0f);
    CHECK(coast.lagoonMaxM < coastFarmRules().coastShape.lagoonMaxM);
    int reef = 0, deep = 0;
    for (int y = 0; y < cool.height(); y += 4) {
        for (int x = 0; x < cool.width(); x += 4) {
            const CoastZone z = coast.at(static_cast<float>(x), static_cast<float>(y)).zone;
            reef += z == CoastZone::ReefCrest || z == CoastZone::ForeReef;
            deep += z == CoastZone::Deep;
        }
    }
    CHECK(reef == 0);
    CHECK(deep > 1000);
}

TEST_CASE("a coast is the same every time and goes on past the map's edge") {
    const auto a = coastFarmMap(7, 90.0f);
    const auto b = coastFarmMap(7, 90.0f);
    bool same = true;
    for (int y = 0; y < a->height() && same; ++y) {
        for (int x = 0; x < a->width(); ++x) {
            if (a->groundHeight(x, y) != b->groundHeight(x, y) || a->terrain({x, y}) != b->terrain({x, y})) {
                same = false;
                break;
            }
        }
    }
    CHECK(same);
    // North is the sea: past the top edge it is sea, past the bottom edge land.
    const MapGenField field = a->genField();
    COAST_REQUIRE(field.valid());
    const MapGenLand north = field.at(512.0, 1110.0);
    const MapGenLand south = field.at(512.0, -80.0);
    CHECK(north.ground < north.waterTable);
    CHECK(south.ground > south.waterTable);
    // Deep sea cells on the map match the field there (no seam at the edge).
    int deep = 0, match = 0;
    for (int x = 0; x < a->width(); x += 3) {
        const int y = a->height() - 2;
        if (a->terrain({x, y}) == Terrain::Water) {
            ++deep;
            if (std::fabs(field.at(x, y).ground - a->groundHeight(x, y)) < 0.05f) {
                ++match;
            }
        }
    }
    CHECK(deep > 50);
    CHECK(match >= deep * 9 / 10);
}

TEST_CASE("a map without a coast keeps its land") {
    MapSettings s{512, 512, 42};
    s.terrainRules = &coastFarmRules();
    const Map plain(s);
    CHECK_FALSE(plain.coast().on);
    s.coastDeg = 0.0f;
    s.coastShare = 0.25f;
    const Map coast(s);
    CHECK(coast.coast().on);
    // The far side from the sea is untouched.
    int differ = 0;
    for (int y = 0; y < 512; y += 4) {
        for (int x = 0; x < 120; x += 4) {
            if (plain.groundHeight(x, y) != coast.groundHeight(x, y)) {
                ++differ;
            }
        }
    }
    CHECK(differ == 0);
}

TEST_CASE("shore and reef props sit on the ground, reef rubble under the water") {
    const auto map = coastFarmMap(42, 0.0f);
    TerrainDress dress;
    dress.build(*map, coastFarmRules(), map->seed());
    COAST_REQUIRE(dress.dressed());
    const auto& names = dress.pieceNames();
    const size_t firstShore = static_cast<size_t>(std::find(names.begin(), names.end(), "Coast_Rocks_03") - names.begin());
    COAST_REQUIRE(firstShore < names.size());
    std::set<uint16_t> kinds;
    int shore = 0;
    const float wt = map->waterTable();
    for (int cy = 0; cy < dress.chunksY(); ++cy) {
        for (int cx = 0; cx < dress.chunksX(); ++cx) {
            for (const TerrainPiece& p : dress.chunk(cx, cy)) {
                if (p.kind < firstShore || p.kind >= firstShore + 8) {  // the scanned cliffs' kinds follow the 8 shore props
                    continue;
                }
                ++shore;
                kinds.insert(p.kind);
                const CellPos c{static_cast<int>(p.x), static_cast<int>(p.y)};
                // Never floating: the bottom is at or under the ground at its middle (heights between cell points,
                // as the dressing reads them).
                const int x0 = std::min(static_cast<int>(p.x), map->width() - 1);
                const int y0 = std::min(static_cast<int>(p.y), map->height() - 1);
                const int x1 = std::min(x0 + 1, map->width() - 1);
                const int y1 = std::min(y0 + 1, map->height() - 1);
                const float fx = p.x - static_cast<float>(x0);
                const float fy = p.y - static_cast<float>(y0);
                const float ground = (map->groundHeight(x0, y0) * (1 - fx) + map->groundHeight(x1, y0) * fx) * (1 - fy) +
                                     (map->groundHeight(x0, y1) * (1 - fx) + map->groundHeight(x1, y1) * fx) * fy;
                CHECK(p.z <= ground + 0.01f);
                const Terrain t = map->terrain(c);
                if (t == Terrain::ShallowWater || t == Terrain::Water) {
                    CHECK(p.z <= wt);  // seated on the bed, under the surface
                }
            }
        }
    }
    CHECK(shore > 300);
    CHECK(kinds.size() >= 5);
}

TEST_CASE("crop fields are laid round a base on good ground, apart, with crops that suit the climate") {
    MapSettings s{240, 240, 3};
    s.flat = true;
    const Map map(s);
    const TerrainRules& rules = coastFarmRules();
    const CellRect base{100, 100, 40, 40, 0};
    const auto known = [](const std::string& plant) { return coastFarmDefs()->find("Things", plant) != nullptr; };
    const auto fields = planFarmFields(map, base, rules, 26.0f, 99, [](CellPos) { return true; }, known);
    COAST_REQUIRE(!fields.empty());
    CHECK(static_cast<int>(fields.size()) <= rules.farmMaxFields);
    std::set<std::string> crops;
    for (size_t i = 0; i < fields.size(); ++i) {
        const CellRect& r = fields[i].rect;
        CHECK(r.sizeX >= static_cast<int>(rules.farmFieldMinM));
        CHECK(r.sizeX <= static_cast<int>(rules.farmFieldMaxM));
        // Outside the base by the gap, within the ring.
        const int gapX = std::max(base.minX - (r.minX + r.sizeX), r.minX - (base.minX + base.sizeX));
        const int gapY = std::max(base.minY - (r.minY + r.sizeY), r.minY - (base.minY + base.sizeY));
        CHECK(std::max(gapX, gapY) >= static_cast<int>(rules.farmGapM));
        CHECK(std::max(gapX, gapY) <= static_cast<int>(rules.farmRingM) + 1);
        for (size_t j = i + 1; j < fields.size(); ++j) {
            const CellRect& o = fields[j].rect;
            const bool apart = r.minX + r.sizeX + 2 <= o.minX || o.minX + o.sizeX + 2 <= r.minX || r.minY + r.sizeY + 2 <= o.minY ||
                               o.minY + o.sizeY + 2 <= r.minY;
            CHECK(apart);
        }
        if (!fields[i].plant.empty()) {
            crops.insert(fields[i].plant);
            CHECK(fields[i].growth >= rules.farmGrowthMin);
            CHECK(fields[i].growth <= rules.farmGrowthMax);
        }
    }
    CHECK(!crops.empty());
    // A cold tile sows no rice.
    for (const FarmField& f : planFarmFields(map, base, rules, 2.0f, 99, [](CellPos) { return true; }, known)) {
        CHECK(f.plant != "Plant_Rice");
    }
    // The same inputs give the same fields.
    const auto again = planFarmFields(map, base, rules, 26.0f, 99, [](CellPos) { return true; }, known);
    COAST_REQUIRE(again.size() == fields.size());
    for (size_t i = 0; i < fields.size(); ++i) {
        CHECK(again[i].rect.minX == fields[i].rect.minX);
        CHECK(again[i].plant == fields[i].plant);
    }
}

TEST_CASE("a settlement's map has crop fields round its base") {
    SimSettings colonySettings;
    colonySettings.seed = 42;
    colonySettings.mapSize = 64;
    colonySettings.scenario = "Crashlanded";
    colonySettings.world.enabled = true;
    Sim colony(colonySettings, coastFarmDefs());
    int tile = -1;
    for (const WorldSettlement& w : colony.world()->settlements()) {
        if (w.faction == "FrayCompact") {
            tile = w.tile;
            break;
        }
    }
    COAST_REQUIRE(tile >= 0);
    SimSettings s;
    s.seed = 7;
    s.mapSize = 384;
    s.world = colony.settings().world;
    s.world.startTile = tile;
    s.world.visit = true;
    s.startSecond = colony.time().seconds;
    Sim map(s, coastFarmDefs());
    map.trade().setGoodwillOwner(&colony.trade());
    std::string error;
    COAST_REQUIRE(map.buildSettlement(error));
    std::set<std::string> cropNames;
    for (const TerrainRules::FarmCrop& c : coastFarmRules().farmCrops) {
        cropNames.insert(c.plant);
    }
    int crops = 0;
    for (int y = 0; y < map.map().height(); ++y) {
        for (int x = 0; x < map.map().width(); ++x) {
            const CellPos c{x, y};
            if (map.plants().has(c) && cropNames.count(map.defs().get(map.plants().defAt(c)).defName()) > 0) {
                ++crops;
            }
        }
    }
    CHECK(crops > 100);
}
