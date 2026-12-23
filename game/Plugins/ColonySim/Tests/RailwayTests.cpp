#include "ColonySim/CityGround.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trains.h"
#include "ColonySim/World.h"
#include "ColonySim/WorldRailMap.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

// The railway, the roads between the towns and the trains (docs/design/railway.md).

namespace {

#define RAIL_NEED(...)            \
    do {                          \
        const bool ok = (__VA_ARGS__); \
        CHECK(ok);                \
        if (!ok) return;          \
    } while (false)

std::shared_ptr<const DefDatabase> railDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (db == nullptr) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

const std::vector<World>& railWorlds() {
    static std::vector<World> worlds;
    if (worlds.empty()) {
        for (uint64_t seed = 1; seed <= 24; ++seed) {
            worlds.push_back(World::generate(*railDefs(), seed));
        }
    }
    return worlds;
}

// The land a tile lies on, by the lowest tile of it.
std::vector<int> railLands(const World& w) {
    std::vector<int> land(static_cast<size_t>(w.tileCount()), -1);
    for (int i = 0; i < w.tileCount(); ++i) {
        if (land[static_cast<size_t>(i)] >= 0 || w.tile(i).water) {
            continue;
        }
        std::vector<int> open{i};
        land[static_cast<size_t>(i)] = i;
        while (!open.empty()) {
            const int at = open.back();
            open.pop_back();
            for (int d = 0; d < 6; ++d) {
                const int n = w.hexNeighbour(at, d);
                if (n >= 0 && !w.tile(n).water && land[static_cast<size_t>(n)] < 0) {
                    land[static_cast<size_t>(n)] = i;
                    open.push_back(n);
                }
            }
        }
    }
    return land;
}

std::unique_ptr<Sim> railColony(uint64_t seed) {
    SimSettings s;
    s.seed = seed;
    s.mapSize = 192;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.seed = seed;
    s.checkpointEvery = 0;
    return std::make_unique<Sim>(s, railDefs());
}

Sim* railVisit(Sim& sim, int tile) {
    GodModeCommand go;
    go.action = GodModeAction::Travel;
    go.recipe = std::to_string(tile);
    sim.submit(go);
    sim.step();
    return sim.otherMap(tile);
}

}  // namespace

TEST_CASE("railway: every world has one from the city to its towns, one of them a port") {
    for (const World& w : railWorlds()) {
        CAPTURE(w.seed());
        RAIL_NEED(w.railStops().size() >= 3);
        CHECK(w.railStops().front().city);
        CHECK(w.railStops().front().tile == cityTile(w, *railDefs()));
        int ports = 0;
        for (const WorldRailStop& s : w.railStops()) {
            CHECK(w.tile(s.tile).settlement != kNoSettlement);
            CHECK(w.tile(s.tile).rail);
            ports += s.port ? 1 : 0;
            if (s.port) {
                CHECK_FALSE(s.city);
                CHECK(s.tile == w.portTile());
                bool sea = false;
                for (int d = 0; d < 6; ++d) {
                    const int n = w.hexNeighbour(s.tile, d);
                    sea = sea || (n >= 0 && w.tile(n).water);
                }
                CHECK(sea);
            }
        }
        CHECK(ports == 1);
        // Every stop is on a line, every line starts in the city and goes from neighbour to neighbour over dry land.
        std::set<int> served;
        for (const std::vector<int>& line : w.railLines()) {
            RAIL_NEED(line.size() >= 2);
            CHECK(line.front() == w.railStops().front().tile);
            for (size_t i = 0; i < line.size(); ++i) {
                served.insert(line[i]);
                CHECK_FALSE(w.tile(line[i]).water);
                if (i > 0) {
                    CHECK(w.directionTo(line[i - 1], line[i]) >= 0);
                }
                if (i > 1) {  // no turning back on itself
                    const int in = w.directionTo(line[i - 1], line[i - 2]);
                    const int out = w.directionTo(line[i - 1], line[i]);
                    const int turn = std::abs(in - out);
                    CHECK(std::min(turn, 8 - turn) >= 2);
                }
            }
        }
        for (const WorldRailStop& s : w.railStops()) {
            CHECK(served.count(s.tile) == 1);
        }
        CHECK_FALSE(worldRailCurves(w).empty());
    }
}

TEST_CASE("railway: roads join all the towns on the same land") {
    for (const World& w : railWorlds()) {
        CAPTURE(w.seed());
        std::vector<int> net(static_cast<size_t>(w.tileCount()));
        for (int i = 0; i < w.tileCount(); ++i) {
            net[static_cast<size_t>(i)] = i;
        }
        const auto root = [&](int i) {
            while (net[static_cast<size_t>(i)] != i) {
                i = net[static_cast<size_t>(i)];
            }
            return i;
        };
        for (const WorldRoad& r : w.roads()) {
            net[static_cast<size_t>(root(r.tileA))] = root(r.tileB);
        }
        const std::vector<int> land = railLands(w);
        std::map<int, int> first;
        int apart = 0;
        for (const WorldSettlement& s : w.settlements()) {
            const auto at = first.emplace(land[static_cast<size_t>(s.tile)], s.tile);
            apart += root(at.first->second) == root(s.tile) ? 0 : 1;
        }
        CHECK(apart == 0);
    }
}

TEST_CASE("railway: neighbouring tiles have road and rail at the same place on the side they share") {
    for (const World& w : railWorlds()) {
        CAPTURE(w.seed());
        const auto shared = [&](int a, int b, const auto& cross) {
            const int ab = w.directionTo(a, b);
            const int ba = w.directionTo(b, a);
            RAIL_NEED(ab >= 0 && ba >= 0);
            const float ca = cross(w.siteFor(a), ab);
            const float cb = cross(w.siteFor(b), ba);
            CHECK(ca > 0.0f);
            CHECK(ca < 1.0f);
            const bool slanting = ab % 2 == 1;
            CHECK(cb == doctest::Approx(slanting ? 1.0f - ca : ca).epsilon(0.001));
        };
        for (const WorldRail& r : w.rails()) {
            shared(r.tileA, r.tileB, [](const WorldSite& s, int d) { return s.railCross[static_cast<size_t>(d)]; });
        }
        for (const WorldRoad& r : w.roads()) {
            shared(r.tileA, r.tileB, [](const WorldSite& s, int d) { return s.roadCross[static_cast<size_t>(d)]; });
        }
    }
}

TEST_CASE("railway: trains keep to their timetable, stop at every station and never meet on one track") {
    const RailRules rules = RailRules::read(*railDefs());
    for (size_t k = 0; k < 6; ++k) {
        const World& w = railWorlds()[k];
        CAPTURE(w.seed());
        const RailTimetable table(w, rules);
        RAIL_NEED(table.any());
        std::vector<TrainPass> here;
        for (const WorldRailStop& s : w.railStops()) {
            const int64_t next = table.nextAt(s.tile, 5000);
            RAIL_NEED(next >= 0);
            table.near(s.tile, 5000 + next + 1, 5.0f, here);
            CHECK(std::any_of(here.begin(), here.end(), [](const TrainPass& p) { return p.standing && std::fabs(p.s) < 0.01f; }));
            if (!s.city) {
                CHECK(table.travelSteps(w.railStops().front().tile, s.tile) > 0);
                CHECK(table.travelSteps(w.railStops().front().tile, s.tile) == table.travelSteps(s.tile, w.railStops().front().tile));
            }
        }
        // Smoothly: never faster than its speed, never a jump; and two of one direction are never within a train's length.
        const int tile = w.railLines().front()[1];
        std::vector<TrainPass> before;
        int close = 0;
        for (int64_t step = 0; step < 24000; step += 5) {
            table.near(tile, step, 1500.0f, here);
            for (size_t i = 0; i < here.size(); ++i) {
                CHECK(std::fabs(here[i].speed) <= rules.speed * 1.1f);
                for (const TrainPass& p : before) {
                    if (p.line == here[i].line && p.number == here[i].number) {
                        CHECK(std::fabs(p.s - here[i].s) <= rules.speed / 6.0f * 1.1f);
                    }
                }
                for (size_t j = 0; j < i; ++j) {
                    close += here[i].outward == here[j].outward && std::fabs(here[i].s - here[j].s) < rules.trainM() ? 1 : 0;
                }
            }
            before = here;
        }
        CHECK(close == 0);
    }
}

TEST_CASE("railway: over a visited town's map the line is level, gently curved, clear, and trains come") {
    const std::unique_ptr<Sim> sim = railColony(3);
    const World& w = *sim->world();
    const RailRules rules = RailRules::read(*railDefs());
    RAIL_NEED(w.railStops().size() >= 3);
    const WorldRailStop stop = w.railStops()[1];
    Sim* there = railVisit(*sim, stop.tile);
    RAIL_NEED(there != nullptr);
    CHECK(there->map().width() == rules.mapSize);
    const RailLayout* rail = there->railway();
    RAIL_NEED(rail != nullptr && rail->any() && there->trains() != nullptr);
    CHECK(rail->station);
    const Map& map = there->map();
    for (const RailRoute& r : rail->routes) {
        for (size_t i = 2; i < r.x.size(); ++i) {
            CHECK(std::fabs(r.z[i] - r.z[i - 1]) <= rules.grade * kRailStepM * 1.6f);
            const RailPose a = r.at(static_cast<float>(i - 1) * kRailStepM);
            const RailPose b = r.at(static_cast<float>(i) * kRailStepM);
            CHECK(a.dirX * b.dirX + a.dirY * b.dirY > std::cos(kRailStepM / 45.0f));  // no bend tighter than 45 m
        }
        // The town, and everything else that stands, is off the line.
        for (float s = 1.0f; s < r.length() - 1.0f; s += 1.0f) {
            for (const float side : {-3.4f, 0.0f, 3.4f}) {
                const RailPose p = r.at(s, side);
                const CellPos c{static_cast<int>(p.x), static_cast<int>(p.y), 0};
                if (map.inBounds(c)) {
                    CHECK(map.walkable(c));
                    CHECK(std::fabs(map.heightAt(p.x, p.y) - p.z) < 0.7f);
                }
            }
        }
    }
    CHECK_FALSE(there->trains()->blocked());
    // The next train comes in, stands at the platforms and goes again.
    const int64_t wait = there->trains()->timetable().nextAt(stop.tile, there->time().steps);
    RAIL_NEED(wait >= 0 && wait < 40000);
    int standing = 0;
    for (int64_t i = 0; i < std::min<int64_t>(wait + 60, 40000); ++i) {
        sim->step();
    }
    for (const TrainView& v : there->trains()->trains()) {
        standing += v.standing ? 1 : 0;
        CHECK(static_cast<int>(v.cars.size()) == rules.cars);
    }
    CHECK(standing >= 1);
}

TEST_CASE("railway: the same tile gives the same line") {
    const std::unique_ptr<Sim> sim = railColony(5);
    const World& w = *sim->world();
    RAIL_NEED(!w.railLines().empty() && w.railLines().front().size() >= 3);
    const int tile = w.railLines().front()[1];
    const WorldSite site = w.siteFor(tile);
    MapSettings settings;
    settings.width = settings.height = 256;
    settings.seed = site.mapSeed;
    Map a(settings);
    Map b(settings);
    const RailRules rules = RailRules::read(*railDefs());
    RailLayout la = planRailway(a, site, rules, 0);
    RailLayout lb = planRailway(b, site, rules, 0);
    RAIL_NEED(la.any());
    shapeRailway(a, la, rules);
    shapeRailway(b, lb, rules);
    CHECK(la.routes.front().x == lb.routes.front().x);
    CHECK(la.routes.front().z == lb.routes.front().z);
    CHECK(a.contentHash() == b.contentHash());
    CHECK(a.railExits().size() == b.railExits().size());
}
