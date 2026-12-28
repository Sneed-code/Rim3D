#include "ColonySim/CityDistrict.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Map.h"
#include "ColonySim/RailDress.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Solids.h"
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

// The land a tile lies on that one can walk, by the lowest tile of it.
std::vector<int> railLands(const World& w) {
    std::vector<int> land(static_cast<size_t>(w.tileCount()), -1);
    for (int i = 0; i < w.tileCount(); ++i) {
        const auto shut = [&](int t) { return w.tile(t).water || w.tile(t).hilliness == Hilliness::Impassable; };
        if (land[static_cast<size_t>(i)] >= 0 || shut(i)) {
            continue;
        }
        std::vector<int> open{i};
        land[static_cast<size_t>(i)] = i;
        while (!open.empty()) {
            const int at = open.back();
            open.pop_back();
            for (int d = 0; d < 6; ++d) {
                const int n = w.hexNeighbour(at, d);
                if (n >= 0 && !shut(n) && land[static_cast<size_t>(n)] < 0) {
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

// Where one stands: a bridge's or a quay's deck, or the ground.
float railStandAt(const Map& map, CellPos c) { return map.hasDeck(c) ? map.deckHeight(c) : map.groundHeight(c); }

}  // namespace

TEST_CASE("railway: every world has one from the city to its towns, one of them a port") {
    int shut = 0;
    for (const World& w : railWorlds()) {
        CAPTURE(w.seed());
        if (w.railStops().empty()) {
            // Only where sea or impassable mountains shut the city off from every town.
            const std::vector<int> land = railLands(w);
            const int city = cityTile(w, *railDefs());
            int others = 0;
            for (const WorldSettlement& s : w.settlements()) {
                others += s.tile != city && land[static_cast<size_t>(s.tile)] == land[static_cast<size_t>(city)] ? 1 : 0;
            }
            CHECK(others == 0);
            ++shut;
            continue;
        }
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
    CHECK(shut <= 3);
}

TEST_CASE("railway: roads join all the towns that stand on the same land") {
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
            if (s.faction == "Pantiles" || s.faction == "WeatherOffice") continue;  // towns in the air (docs/design/sky-towns.md)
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
            if (railOffGround(r.wayAt(s)) || railOffGround(r.wayAt(s - 2.0f)) || railOffGround(r.wayAt(std::min(s + 2.0f, r.length() - 1.0f)))) {
                continue;  // under a hill, or high over the land
            }
            for (const float side : {-3.4f, 0.0f, 3.4f}) {
                const RailPose p = r.at(s, side);
                const CellPos c{static_cast<int>(p.x), static_cast<int>(p.y), 0};
                if (map.inBounds(c)) {
                    CHECK(map.walkable(c));
                    CHECK(std::fabs((map.hasDeck(c) ? map.deckHeight(c) : map.heightAt(p.x, p.y)) - p.z) < 0.7f);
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
    // In a loaded game it stands there from the start: nobody sets off through it in the first step.
    const SaveLoadResult loaded = loadSim(saveSim(*sim), railDefs());
    RAIL_NEED(loaded.sim != nullptr);
    const Sim* again = loaded.sim->otherMap(stop.tile);
    RAIL_NEED(again != nullptr && again->trains() != nullptr);
    CHECK(again->trains()->trains().size() == there->trains()->trains().size());
    int cells = 0;
    int differ = 0;
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            const CellPos c{x, y, 0};
            cells += map.solids().platesInCell(c).empty() ? 0 : 1;
            differ += map.solids().platesInCell(c).size() != again->map().solids().platesInCell(c).size() ? 1 : 0;
        }
    }
    CHECK(cells > 0);
    CHECK(differ == 0);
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

TEST_CASE("railway: the home world's line keeps off the start tile and its port has a quay with room") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 192;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.generator = World::kHomeGenerator;
    s.checkpointEvery = 0;
    const std::unique_ptr<Sim> sim = std::make_unique<Sim>(s, railDefs());
    RAIL_NEED(sim->world() != nullptr);
    const World& w = *sim->world();
    RAIL_NEED(w.homeTile() >= 0 && w.portTile() >= 0);
    CHECK_FALSE(w.tile(w.homeTile()).rail);
    RAIL_NEED(!w.railStops().empty());
    CHECK(w.railStops().front().tile == w.cityTile());

    Sim* port = railVisit(*sim, w.portTile());
    RAIL_NEED(port != nullptr && port->railway() != nullptr);
    const RailLayout& rail = *port->railway();
    RAIL_NEED(rail.port && rail.harbour.any());
    const RailHarbour& q = rail.harbour;
    CHECK(q.z > q.water);
    const Map& map = port->map();
    int paved = 0;
    int looked = 0;
    for (float u = -q.lengthM * 0.5f + 2.0f; u < q.lengthM * 0.5f; u += 4.0f) {
        for (float v = 2.0f; v < q.deepM - 1.0f; v += 4.0f) {
            const CellPos c{static_cast<int>(q.x + q.dirX * u - q.dirY * v), static_cast<int>(q.y + q.dirY * u + q.dirX * v), 0};
            RAIL_NEED(map.inBounds(c));
            ++looked;
            paved += std::fabs(railStandAt(map, c) - q.z) < 0.3f ? 1 : 0;
        }
    }
    CHECK(paved * 10 >= looked * 9);
    CHECK_FALSE(port->trains()->blocked());

    // No line runs over itself: two points far apart along it are never close on the ground.
    for (const RailRoute& r : rail.routes) {
        for (size_t i = 0; i < r.x.size(); i += 4) {
            for (size_t j = i + 40; j < r.x.size(); j += 4) {
                CHECK(std::hypot(r.x[i] - r.x[j], r.y[i] - r.y[j]) > 14.0f);
            }
        }
    }

    // What stands along the line is the same every time, and leaves the tracks free.
    const RailRules rules = RailRules::read(*railDefs());
    const district::Output a = railStands(map, rail, rules, 7);
    const district::Output b = railStands(map, rail, rules, 7);
    RAIL_NEED(a.pieces.count("VN_PO_Crane") == 1 && a.pieces.count("VN_RW_Shelter") == 1);
    CHECK(a.pieces.at("VN_PO_Crane").size() == b.pieces.at("VN_PO_Crane").size());
    CHECK(a.pieces.at("VN_PO_Crane").front().x == b.pieces.at("VN_PO_Crane").front().x);
}

TEST_CASE("railway: Thalassa's station stands over its line and trains get through") {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 192;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.generator = World::kHomeGenerator;
    s.checkpointEvery = 0;
    const std::unique_ptr<Sim> sim = std::make_unique<Sim>(s, railDefs());
    RAIL_NEED(sim->world() != nullptr && sim->world()->cityTile() >= 0);
    Sim* city = railVisit(*sim, sim->world()->cityTile());
    RAIL_NEED(city != nullptr && city->railway() != nullptr && city->trains() != nullptr);
    CHECK(city->railway()->city);
    CHECK(city->railway()->station);
    CHECK_FALSE(city->trains()->blocked());
    // One can stand all along both platforms.
    const RailRoute& line = city->railway()->routes.front();
    int room = 0;
    int looked = 0;
    for (float along = -60.0f; along <= 60.0f; along += 2.0f) {
        for (const float side : {-9.0f, -5.5f, 5.5f, 9.0f}) {
            const RailPose stand = line.at(line.stopAt + along, side);
            ++looked;
            room += city->map().walkable(CellPos{static_cast<int>(stand.x), static_cast<int>(stand.y), 0}) ? 1 : 0;
        }
    }
    CHECK(room * 10 >= looked * 9);
}
