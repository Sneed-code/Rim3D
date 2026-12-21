// Danger-aware paths (docs/design/danger-paths.md): the shared danger maps and the pathfinder paying for them.

#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/DangerMap.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Random.h"
#include "ColonySim/Regions.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

#include "TestDefs.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define DANGER_REQUIRE(...)    \
    do {                       \
        CHECK(__VA_ARGS__);    \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

// A flat map with things on it, the shared danger maps and a pathfinder that pays for them.
struct DangerTestWorld {
    explicit DangerTestWorld(int size) : map(MapSettings{size, size, 1, true}), things(map, testDefs()), danger(map), finder(map) {
        finder.setDanger(&danger);
    }
    Map map;
    Things things;
    DangerMaps danger;
    Pathfinder finder;

    void wall(int x0, int y0, int x1, int y1) {
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                things.spawn("Wall", CellPos{x, y, 0});
            }
        }
    }
};

int dangerTestExposed(const DangerMaps& danger, FactionId side, const std::vector<CellPos>& path) {
    int exposed = 0;
    for (const CellPos& c : path) {
        exposed += danger.dangerAt(side, c) > 0 ? 1 : 0;
    }
    return exposed;
}

float dangerTestLength(CellPos start, const std::vector<CellPos>& path) {
    float length = 0.0f;
    CellPos prev = start;
    for (const CellPos& c : path) {
        length += (c.x != prev.x && c.y != prev.y) ? 1.41421356f : 1.0f;
        prev = c;
    }
    return length;
}

bool dangerTestValid(const Map& map, CellPos start, const std::vector<CellPos>& path) {
    CellPos prev = start;
    for (const CellPos& c : path) {
        if (std::abs(c.x - prev.x) > 1 || std::abs(c.y - prev.y) > 1 || !map.walkable(c)) {
            return false;
        }
        prev = c;
    }
    return true;
}

constexpr FactionId kDangerTestSide = 1;

// The game's real data (its guns) plus a test wall, as in FighterTests.cpp.
std::shared_ptr<const DefDatabase> dangerTestRealDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        std::vector<DefSource> sources;
        for (const fs::path& file : files) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), text.str()});
        }
        sources.push_back(DefSource{"Things", "zz_danger_test.json", R"([
            {"defName": "DangerTestWall", "category": "Building", "passability": "Impassable", "fillPercent": 1.0, "stats": {"maxHitPoints": 3000}}
        ])"});
        std::ifstream tuningFile(root / "tuning.json", std::ios::binary);
        std::stringstream tuning;
        tuning << tuningFile.rdbuf();
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, tuning.str(), *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return db;
    }();
    return defs;
}

}  // namespace

TEST_CASE("Danger paths: a gun marks the ground it sees in range, not what a wall hides") {
    DangerTestWorld w(96);
    w.wall(28, 60, 71, 60);
    w.danger.rebuild(kDangerTestSide, {DangerSource{50.5f, 90.5f, 40.0f, 1}});
    CHECK(w.danger.dangerAt(kDangerTestSide, CellPos{50, 62, 0}) == kDangerPerSource);  // open ground in front of the gun
    CHECK(w.danger.dangerAt(kDangerTestSide, CellPos{50, 57, 0}) == 0);                 // behind the wall
    CHECK(w.danger.dangerAt(kDangerTestSide, CellPos{10, 20, 0}) == 0);                 // out of range
    CHECK(w.danger.dangerAt(2, CellPos{50, 62, 0}) == 0);                               // the other side has no map
    CHECK(w.danger.dangerAt(kDangerTestSide, CellPos{50, 62, 1}) == 0);                 // level 0 only

    // Two guns in one block share a sight check and add up; a third elsewhere adds its own.
    const uint64_t checks = w.danger.sightChecks();
    w.danger.rebuild(kDangerTestSide, {DangerSource{50.5f, 90.5f, 40.0f, 1}, DangerSource{51.5f, 91.5f, 40.0f, 1}});
    const uint64_t oneGroup = w.danger.sightChecks() - checks;
    CHECK(w.danger.dangerAt(kDangerTestSide, CellPos{50, 62, 0}) == 2 * kDangerPerSource);
    w.danger.rebuild(kDangerTestSide, {DangerSource{50.5f, 90.5f, 40.0f, 1}, DangerSource{51.5f, 91.5f, 40.0f, 1},
                                       DangerSource{60.5f, 90.5f, 40.0f, 1}});
    CHECK(w.danger.dangerAt(kDangerTestSide, CellPos{55, 70, 0}) == 3 * kDangerPerSource);
    CHECK(w.danger.sightChecks() - checks > 2 * oneGroup - 1);

    // Six guns saturate.
    std::vector<DangerSource> many(6, DangerSource{50.5f, 90.5f, 40.0f, 1});
    w.danger.rebuild(kDangerTestSide, many);
    CHECK(w.danger.dangerAt(kDangerTestSide, CellPos{50, 62, 0}) == 255);

    // No guns: the map goes, and the change is counted once.
    const uint64_t changes = w.danger.changeCount();
    w.danger.rebuild(kDangerTestSide, {});
    CHECK(w.danger.blocks(kDangerTestSide) == nullptr);
    CHECK(w.danger.changeCount() == changes + 1);
    w.danger.clear(kDangerTestSide);
    CHECK(w.danger.changeCount() == changes + 1);
}

TEST_CASE("Danger paths: a path that pays for danger goes behind the wall instead of along the open side") {
    DangerTestWorld w(96);
    w.wall(28, 60, 71, 60);
    w.danger.rebuild(kDangerTestSide, {DangerSource{50.5f, 90.5f, 40.0f, 1}});
    const CellPos start{24, 62, 0};
    const CellPos goal{76, 62, 0};
    std::vector<CellPos> plain;
    std::vector<CellPos> covered;
    DANGER_REQUIRE(w.finder.findPath(start, goal, plain));
    DANGER_REQUIRE(w.finder.findPath(start, goal, covered, kDangerTestSide));
    CHECK(dangerTestValid(w.map, start, plain));
    CHECK(dangerTestValid(w.map, start, covered));
    CHECK(covered.back() == goal);
    const int plainExposed = dangerTestExposed(w.danger, kDangerTestSide, plain);
    const int coveredExposed = dangerTestExposed(w.danger, kDangerTestSide, covered);
    const float plainLength = dangerTestLength(start, plain);
    const float coveredLength = dangerTestLength(start, covered);
    MESSAGE("plain path " << plainLength << " m with " << plainExposed << " cells under fire; danger-aware " << coveredLength
                          << " m with " << coveredExposed);
    CHECK(plainExposed >= 40);
    CHECK(coveredExposed * 4 < plainExposed);
    CHECK(coveredLength < plainLength + 16.0f);  // a short detour, not round the map

    // A side with no danger, or no avoid at all, walks the shortest way.
    std::vector<CellPos> other;
    DANGER_REQUIRE(w.finder.findPath(start, goal, other, 2));
    CHECK(other == plain);
}

TEST_CASE("Danger paths: a queued search that pays for danger starts again when the maps are rebuilt") {
    DangerTestWorld w(96);
    w.wall(28, 60, 71, 60);
    w.danger.rebuild(kDangerTestSide, {DangerSource{50.5f, 90.5f, 40.0f, 1}});
    const CellPos start{24, 62, 0};
    const CellPos goal{76, 62, 0};
    const PathTicket ticket = w.finder.request(start, goal, kDangerTestSide);
    w.finder.update(20);  // a little work, not done
    DANGER_REQUIRE(w.finder.status(ticket) == PathStatus::Queued);
    const uint64_t restarts = w.finder.stats().restarts;
    w.danger.rebuild(kDangerTestSide, {DangerSource{50.5f, 90.5f, 40.0f, 2}});
    w.finder.update(20);
    CHECK(w.finder.stats().restarts == restarts + 1);
    for (int i = 0; i < 200 && w.finder.status(ticket) == PathStatus::Queued; ++i) {
        w.finder.update(20);
    }
    std::vector<CellPos> queued;
    DANGER_REQUIRE(w.finder.takePath(ticket, queued));
    std::vector<CellPos> direct;
    DANGER_REQUIRE(w.finder.findPath(start, goal, direct, kDangerTestSide));
    CHECK(queued == direct);  // the same as a search on the new map alone
}

TEST_CASE("Danger paths: a side's map comes from the enemy guns its fighters know of, and survives a save") {
    SimSettings settings;
    settings.seed = 4;
    settings.mapSize = 96;
    settings.flatMap = true;
    auto sim = std::make_unique<Sim>(settings, dangerTestRealDefs());
    for (int x = 28; x <= 71; ++x) {
        sim->things().spawn("DangerTestWall", CellPos{x, 60, 0});
    }
    const Entity colonist = sim->things().spawn("Human", CellPos{24, 62, 0});
    const Entity raider = sim->things().spawn("Human", CellPos{50, 88, 0});
    const DefId rifle = sim->defs().idOf("Things", "Gun_AssaultRifle");
    DANGER_REQUIRE(rifle.valid());
    sim->combat().equip(colonist, sim->things().make(rifle));
    sim->combat().equip(raider, sim->things().make(rifle));
    sim->submit(DraftCommand{colonist, true});
    sim->submit(SetFactionCommand{raider, 2});
    const auto heal = [&] {
        for (const Entity p : {colonist, raider}) {
            sim->things().registry().replace<Health>(p, Health{});
            sim->health().refresh(p);
            sim->things().registry().remove<Stamina, PoiseMeter>(p);
        }
    };
    for (int i = 0; i < 2 * kDangerRebuildSteps; ++i) {
        heal();
        sim->step();
    }
    const DangerMaps& danger = sim->dangerMaps();
    DANGER_REQUIRE(danger.blocks(kPlayerFaction) != nullptr);  // the colonist knows the raider
    const Position& at = sim->things().registry().get<Position>(raider);
    CHECK(danger.dangerAt(kPlayerFaction, CellPos{static_cast<int>(at.x), static_cast<int>(at.y) - 6, 0}) > 0);
    CHECK(danger.dangerAt(kPlayerFaction, CellPos{50, 50, 0}) == 0);  // behind the wall
    CHECK(sim->fighters().avoidFor(colonist) == kPlayerFaction);

    SaveLoadResult loaded = loadSim(saveSim(*sim), dangerTestRealDefs());
    DANGER_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->dangerMaps().dangerAt(kPlayerFaction, CellPos{50, 70, 0}) == danger.dangerAt(kPlayerFaction, CellPos{50, 70, 0}));
    for (int i = 0; i < kDangerRebuildSteps + 5; ++i) {
        heal();
        sim->step();
        for (const Entity p : {colonist, raider}) {
            loaded.sim->things().registry().replace<Health>(p, Health{});
            loaded.sim->health().refresh(p);
            loaded.sim->things().registry().remove<Stamina, PoiseMeter>(p);
        }
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Danger paths: rebuilding for 200 guns over a battlefield is cheap") {
    DangerTestWorld w(256);
    Rng rng(11);
    // Scattered walls, as in a battle.
    for (int i = 0; i < 60; ++i) {
        const int x = 20 + static_cast<int>(rng.below(216));
        const int y = 20 + static_cast<int>(rng.below(216));
        if (rng.below(2) == 0) {
            w.wall(x, y, x + 5, y);
        } else {
            w.wall(x, y, x, y + 5);
        }
    }
    // 200 raiders spread over a 120 by 40 m front, rifles of 30 to 40 m.
    std::vector<DangerSource> guns;
    for (int i = 0; i < 200; ++i) {
        const float x = 68.0f + static_cast<float>(rng.below(120)) + 0.5f;
        const float y = 180.0f + static_cast<float>(rng.below(40)) + 0.5f;
        if (w.map.walkable(CellPos{static_cast<int>(x), static_cast<int>(y), 0})) {
            guns.push_back(DangerSource{x, y, 30.0f + static_cast<float>(rng.below(11)), 1});
        }
    }
    w.danger.rebuild(kDangerTestSide, guns);  // warm the cover layer
    const uint64_t checks = w.danger.sightChecks();
    const auto start = std::chrono::steady_clock::now();
    w.danger.rebuild(kDangerTestSide, guns);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    MESSAGE(guns.size() << " guns: rebuild " << ms << " ms, " << (w.danger.sightChecks() - checks)
                        << " sight checks (one side; every 60 steps, so about " << ms / 60.0 << " ms a step)");
    CHECK(w.danger.blocks(kDangerTestSide) != nullptr);

    // Paths across the field toward the guns: the work the danger costs the pathfinder.
    uint64_t plainWork = 0;
    uint64_t dangerWork = 0;
    std::vector<CellPos> path;
    int paths = 0;
    for (int i = 0; i < 40; ++i) {
        const CellPos a{20 + static_cast<int>(rng.below(216)), 40 + static_cast<int>(rng.below(60)), 0};
        const CellPos b{20 + static_cast<int>(rng.below(216)), 130 + static_cast<int>(rng.below(40)), 0};
        if (!w.map.regions().canReach(a, b)) {
            continue;
        }
        ++paths;
        uint64_t before = w.finder.stats().cellsExpanded + w.finder.stats().regionsExpanded;
        CHECK(w.finder.findPath(a, b, path));
        plainWork += w.finder.stats().cellsExpanded + w.finder.stats().regionsExpanded - before;
        before = w.finder.stats().cellsExpanded + w.finder.stats().regionsExpanded;
        CHECK(w.finder.findPath(a, b, path, kDangerTestSide));
        CHECK(dangerTestValid(w.map, a, path));
        dangerWork += w.finder.stats().cellsExpanded + w.finder.stats().regionsExpanded - before;
    }
    MESSAGE(paths << " paths of about 100 m: " << plainWork / std::max(1, paths) << " work each plain, "
                  << dangerWork / std::max(1, paths) << " paying for danger");
}
