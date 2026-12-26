// The one start location of every new game (docs/design/start-location.md): the same world, the same tile, the same land.
#include "ColonySim/Areas.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Map.h"
#include "ColonySim/MapPlan.h"
#include "ColonySim/Oil.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Procgen.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Sites.h"
#include "ColonySim/SkyRocks.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <queue>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> homeDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

SimSettings homeSettings(uint64_t seed, int size) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = size;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.generator = World::kHomeGenerator;
    return s;
}

const Sim& homeSim(int size) {
    static std::unique_ptr<Sim> big;
    static std::unique_ptr<Sim> small;
    std::unique_ptr<Sim>& sim = size == 1000 ? big : small;
    if (sim == nullptr) {
        sim = std::make_unique<Sim>(homeSettings(42, size), homeDefs());
    }
    return *sim;
}

}  // namespace

TEST_CASE("Home world: whatever the seed, the same planet, start tile and towns") {
    const World a = World::generate(*homeDefs(), 1, 0, 0, World::kHomeGenerator);
    const World b = World::generate(*homeDefs(), 99, 0, 0, World::kHomeGenerator);
    CHECK(a.hash() == b.hash());
    const int home = a.homeTile();
    CHECK(home >= 0);
    CHECK(a.canStartAt(home));
    const WorldTile& t = a.tile(home);
    CHECK(a.biomeName(t) == "TropicalRainforest");
    CHECK_FALSE(t.water);
    // On the shore (sneed 2026-12-26): the sea over both sides to the north, land on the other four, and its river runs out to sea.
    for (int side = 0; side < 6; ++side) {
        CAPTURE(side);
        CHECK(a.tile(a.hexNeighbour(home, side)).water == (side >= 4));
    }
    CHECK(t.river != RiverSize::None);
    CHECK(a.tile(a.neighbour(home, t.riverFlowsTo)).water);
    CHECK(t.elevation < 40);
    // The big range to the south, a tile or more behind.
    int high = 0;
    for (int dy = 2; dy <= 4; ++dy) {
        high += static_cast<int>(a.tile(a.index(a.tileX(home), a.tileY(home) + dy)).hilliness) >= static_cast<int>(Hilliness::Mountainous) ? 1 : 0;
    }
    CHECK(high >= 2);
    // Thalassa on the ocean coast of the same land, and the city's own ground.
    const int city = a.cityTile();
    CHECK(city >= 0);
    CHECK(cityTile(a, *homeDefs()) == city);
    bool coast = false;
    for (int dir = 0; dir < 8; ++dir) {
        const int n = a.neighbour(city, dir);
        coast = coast || (n >= 0 && a.tile(n).water);
    }
    CHECK(coast);
    std::vector<uint8_t> seen(static_cast<size_t>(a.tileCount()), 0);
    std::queue<int> open;
    open.push(home);
    seen[static_cast<size_t>(home)] = 1;
    int land = 1;
    while (!open.empty()) {
        const int at = open.front();
        open.pop();
        for (int dir = 0; dir < 8; ++dir) {
            const int n = a.neighbour(at, dir);
            if (n >= 0 && seen[static_cast<size_t>(n)] == 0 && !a.tile(n).water) {
                seen[static_cast<size_t>(n)] = 1;
                ++land;
                open.push(n);
            }
        }
    }
    CHECK(seen[static_cast<size_t>(city)] == 1);
    int allLand = 0;
    for (int i = 0; i < a.tileCount(); ++i) {
        allLand += a.tile(i).water ? 0 : 1;
    }
    CHECK(land * 100 > allLand * 75);  // one supercontinent, the rest islands
    CHECK(land < allLand);
    for (const char* name : {"Thalassa", "Saltreach", "Mossgate", "Gallows Cay", "Ashfen"}) {
        bool found = false;
        for (const WorldSettlement& s : a.settlements()) {
            found = found || s.name == name;
        }
        CHECK_MESSAGE(found, name);
    }
}

TEST_CASE("Home map: the same land whatever the seed; the people differ") {
    const Sim& a = homeSim(500);
    const Sim b(homeSettings(7, 500), homeDefs());
    CHECK(a.setupErrors().empty());
    CHECK(a.site()->home);
    CHECK(a.map().plan() != nullptr);
    CHECK(a.stateHash() != b.stateHash());
    int differ = 0;
    for (int i = 0; i < a.map().width() * a.map().height(); ++i) {
        const CellPos c = a.map().cellAt(i);
        // (Not contentHash: it has the buildings' entity numbers, which depend on how many people landed first.)
        const bool same = a.map().terrain(c) == b.map().terrain(c) && a.map().groundHeight(c) == b.map().groundHeight(c) &&
                          a.map().rockHeight(c) == b.map().rockHeight(c) &&
                          (a.map().buildingAt(c) == kNoEntity) == (b.map().buildingAt(c) == kNoEntity) &&
                          a.plants().isTree(c) == b.plants().isTree(c);
        differ += same ? 0 : 1;
    }
    CHECK(differ == 0);
}

TEST_CASE("Home map: open, dry, level ground to build on, room for the ship and the lair, water, hills and mountains") {
    for (const int size : {500, 1000}) {
        CAPTURE(size);
        const Sim& sim = homeSim(size);
        const Map& map = sim.map();
        const MapPlan* plan = map.plan();
        CHECK(plan != nullptr);
        if (plan == nullptr) {
            return;
        }
        const float scale = static_cast<float>(size) / 1000.0f;
        for (const char* name : {"landing", "fields", "north meadow", "ship", "lair", "oil"}) {
            CAPTURE(name);
            const PlanArea* a = plan->area(name);
            CHECK(a != nullptr);
            if (a == nullptr) {
                continue;
            }
            int cells = 0;
            int dry = 0;
            int trees = 0;
            float low = 1.0e9f;
            float high = -1.0e9f;
            for (int y = static_cast<int>(a->y - a->ry); y <= static_cast<int>(a->y + a->ry); ++y) {
                for (int x = static_cast<int>(a->x - a->rx); x <= static_cast<int>(a->x + a->rx); ++x) {
                    const float dx = (static_cast<float>(x) - a->x) / a->rx;
                    const float dy = (static_cast<float>(y) - a->y) / a->ry;
                    const CellPos c{x, y, 0};
                    if (dx * dx + dy * dy > 0.8f || !map.inBounds(c)) {
                        continue;
                    }
                    ++cells;
                    dry += map.terrain(c) == Terrain::Soil || map.terrain(c) == Terrain::Sand ? 1 : 0;
                    trees += sim.plants().isTree(c) ? 1 : 0;
                    low = std::min(low, map.groundHeight(c));
                    high = std::max(high, map.groundHeight(c));
                }
            }
            CHECK(dry * 100 >= cells * 95);
            CHECK(trees * 100 <= cells * 2);
            CHECK(high - low < 3.0f);
        }
        // Rock to mine inside the hand-made middle, but none by the landing; the range along the south.
        int middleRock = 0;
        int southTop = 0;
        int river = 0;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const CellPos c{x, y, 0};
                const bool rock = map.terrain(c) == Terrain::Rock;
                const float fx = static_cast<float>(x) / scale;
                const float fy = static_cast<float>(y) / scale;
                middleRock += rock && fx > 250 && fx < 750 && fy > 250 && fy < 750 ? 1 : 0;
                southTop = std::max(southTop, rock && fy > 850 ? static_cast<int>(map.rockHeight(c)) : 0);
                river += map.flowing(c) ? 1 : 0;
                if (rock && std::hypot(fx - 500.0f, fy - 500.0f) < 90.0f) {
                    FAIL_CHECK("rock at the landing");
                    return;
                }
            }
        }
        CHECK(static_cast<float>(middleRock) > 2500.0f * scale * scale);
        CHECK(southTop > (size == 1000 ? 60 : 35));
        CHECK(static_cast<float>(river) > 1500.0f * scale * scale);
        // Everywhere kept clear stays clear of ruins and geysers.
        for (int i = 0; i < size * size; ++i) {
            const CellPos c = map.cellAt(i);
            const float fx = static_cast<float>(c.x);
            const float fy = static_cast<float>(c.y);
            const PlanArea* lair = plan->area("lair");
            if (std::hypot(fx - lair->x, fy - lair->y) < lair->rx && (map.buildingAt(c) != kNoEntity || map.geyser(c))) {
                FAIL_CHECK("something stands where the lair goes");
                return;
            }
        }
    }
}

TEST_CASE("Home map: a beach and the sea along the north, a short walk from the landing") {
    for (const int size : {500, 1000}) {
        CAPTURE(size);
        const Sim& sim = homeSim(size);
        const Map& map = sim.map();
        CHECK(map.coast().on);
        CHECK(sim.site()->waterEdges[0]);
        const int cells = size * size;
        int sea = 0;
        int sand = 0;
        int stone = 0;
        int southSea = 0;
        for (int i = 0; i < cells; ++i) {
            const CellPos c = map.cellAt(i);
            const MapCoast::Here h = map.coast().at(static_cast<float>(c.x), static_cast<float>(c.y));
            const bool wet = map.terrain(c) == Terrain::Water || map.terrain(c) == Terrain::ShallowWater;
            sea += wet && h.s > 0.0f ? 1 : 0;
            southSea += h.s > 0.0f && c.y > size * 2 / 5 ? 1 : 0;
            sand += map.terrain(c) == Terrain::Sand && h.s < 0.0f && h.s > -h.beachW ? 1 : 0;
            stone += map.terrain(c) == Terrain::RoughStone && h.s < 0.0f && h.s > -h.beachW ? 1 : 0;
        }
        MESSAGE("sea ", 100 * sea / cells, " %, beach sand ", sand, " cells, rocky shore ", stone);
        CHECK(sea * 100 > cells * 12);
        CHECK(sea * 100 < cells * 30);
        CHECK(southSea == 0);
        CHECK(sand > 8 * size);  // a beach over most of the width
        CHECK(stone > 0);
        // On foot from the landing to the water's edge, and on to the wreck, the lair's hole and the oil.
        const MapPlan* plan = map.plan();
        const PlanArea* glade = plan != nullptr ? plan->area("beach glade") : nullptr;
        CHECK(glade != nullptr);
        if (glade == nullptr) {
            return;
        }
        const CellPos landing{size / 2, size / 2, 0};
        CellPos beach{static_cast<int>(glade->x), static_cast<int>(glade->y), 0};
        while (beach.y > 0 && map.terrain(beach) != Terrain::Sand) {
            --beach.y;
        }
        CHECK(beach.y > 0);
        CHECK(landing.y - beach.y < size * 3 / 10);
        CHECK(const_cast<Map&>(map).regions().canReach(landing, beach));
        const PlanArea* oil = plan->area("oil");
        CHECK(const_cast<Map&>(map).regions().canReach(landing, CellPos{static_cast<int>(oil->x), static_cast<int>(oil->y), 0}));
    }
}

TEST_CASE("Home map: the ship the colony came on lies on the spot the plan keeps for it, and she can be walked to") {
    for (const int size : {1000, 500}) {
        CAPTURE(size);
        SimSettings settings = homeSettings(42, size);
        settings.scenario = "CrashLanded";  // the one with the story
        const Sim sim(settings, homeDefs());
        const PlanArea* spot = sim.map().plan() != nullptr ? sim.map().plan()->area("ship") : nullptr;
        const auto& sites = sim.sites().sites();
        const auto wreck = std::find_if(sites.begin(), sites.end(), [](const Site& s) { return s.key == "story.long_mercy"; });
        const bool there = spot != nullptr && wreck != sites.end();
        CHECK(there);
        if (!there) {
            continue;
        }
        const float x = static_cast<float>(wreck->rect.minX) + static_cast<float>(wreck->rect.sizeX) * 0.5f;
        const float y = static_cast<float>(wreck->rect.minY) + static_cast<float>(wreck->rect.sizeY) * 0.5f;
        MESSAGE("the wreck, ", wreck->rect.sizeX, " by ", wreck->rect.sizeY, " m, lies at ", x, ", ", y, "; its spot is ", spot->x, ", ", spot->y);
        CHECK(std::hypot(x - spot->x, y - spot->y) <= std::max(spot->rx, spot->ry));
    }
}

TEST_CASE("Home map: the oil field lies on the place kept for it") {
    for (const int size : {1000, 500}) {
        CAPTURE(size);
        const Sim& sim = homeSim(size);
        const PlanArea* kept = sim.map().plan() != nullptr ? sim.map().plan()->area("oil") : nullptr;
        CHECK(kept != nullptr);
        if (kept == nullptr) {
            return;
        }
        CHECK(sim.oil().patches().size() == 3);
        for (const TarPatch& patch : sim.oil().patches()) {
            CHECK(std::hypot(patch.x - kept->x, patch.y - kept->y) < 25.0f);
        }
    }
}

TEST_CASE("Home map: the biggest floating rock hangs over the south lake, and none over the places kept free") {
    for (const int size : {1000, 500}) {
        CAPTURE(size);
        const Map& map = homeSim(size).map();
        const std::vector<SkyRock>& rocks = map.skyRocks().rocks();
        CHECK(map.plan() != nullptr);
        CHECK(rocks.size() > 5);
        if (map.plan() == nullptr || rocks.empty()) {
            continue;
        }
        CHECK(rocks[0].kind == SkyRockKind::Main);
        CHECK(std::hypot(rocks[0].x - map.plan()->skyRockX, rocks[0].y - map.plan()->skyRockY) < 1.0f);
        for (const SkyRock& r : rocks) {
            bool kept = false;
            for (float dy = -r.radiusM; dy <= r.radiusM && !kept; dy += 1.0f) {
                for (float dx = -r.radiusM; dx <= r.radiusM && !kept; dx += 1.0f) {
                    kept = dx * dx + dy * dy <= r.radiusM * r.radiusM && map.plan()->keepClear(r.x + dx, r.y + dy);
                }
            }
            CHECK_FALSE(kept);
        }
    }
}

TEST_CASE("Home map: the range to the south and the sea to the north can be seen") {
    const Sim& sim = homeSim(1000);
    OuterLand land;
    land.setup(sim.map(), nullptr, sim.world(), sim.site()->tile, sim.site()->mapSeed,
               outerLandSettingsFor(sim.world(), sim.site()->tile, *homeDefs()));
    double steepest = 0.0;
    for (double d = 1000.0; d < 15000.0; d += 100.0) {
        steepest = std::max(steepest, (land.at(500.0, 1000.0 + d).ground - land.plainHeight()) / (d + 500.0));
    }
    CHECK(steepest > 0.14);  // about 8 degrees and more over the horizon
    bool sea = false;
    double northTop = 0.0;
    int dry = 0;
    for (double d = 500.0; d < 12000.0; d += 100.0) {
        const OuterLandPoint p = land.at(400.0, -d);
        sea = sea || (p.hasWater() && d > 2500.0);
        dry += p.hasWater() ? 0 : 1;
        CHECK((!p.hasWater() || std::fabs(p.waterLevel - sim.map().waterTable()) < 0.01f));  // one sea, no step in it
        northTop = std::max(northTop, static_cast<double>(p.ground - land.plainHeight()));
    }
    CHECK(sea);
    CHECK(dry <= 5);  // open water from the beach to the horizon but for an islet or two
    CHECK(northTop < 120.0);
}

TEST_CASE("Home map: the work square is on, and a save comes back on the same start") {
    SimSettings s = homeSettings(3, 1000);
    s.pawns = 0;
    Sim sim(s, homeDefs());
    CHECK(sim.areas().workHalf() == 250);
    CHECK(homeSim(500).areas().workHalf() == 0);  // the square is the whole of a 500 m map
    sim.stepMany(60);
    SaveLoadResult loaded = loadSim(saveSim(sim), homeDefs());
    CHECK_MESSAGE(loaded.error.empty(), loaded.error);
    if (loaded.sim == nullptr) {
        return;
    }
    CHECK(loaded.sim->site()->home);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->areas().workHalf() == 250);
}
