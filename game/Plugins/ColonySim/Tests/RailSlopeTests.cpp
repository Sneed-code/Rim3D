// No railway or highway of the joined home world is steeper than its rules allow (docs/design/railway.md "Slopes").
#include "ColonySim/CityGround.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Highway.h"
#include "ColonySim/JoinedWorld.h"
#include "ColonySim/Map.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Railway.h"
#include "ColonySim/RouteGates.h"
#include "ColonySim/Sim.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

#define SLOPE_REQUIRE(...)                                   \
    do {                                                     \
        const bool slopeOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(slopeOk, #__VA_ARGS__);                \
        if (!slopeOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> slopeDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> slopeWorld() {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 256;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.seed = 42;
    s.world.generator = World::kHomeGenerator;
    s.world.joined = true;
    s.checkpointEvery = 0;
    return std::make_unique<Sim>(s, slopeDefs());
}

float slopeSteepest(const RailRoute& r) {
    float most = 0.0f;
    for (size_t i = 1; i < r.z.size(); ++i) {
        most = std::max(most, std::fabs(r.z[i] - r.z[i - 1]) / std::max(0.5f, std::hypot(r.x[i] - r.x[i - 1], r.y[i] - r.y[i - 1])));
    }
    return most;
}

// What of a tile's lines is wrong: too steep anywhere, or at another height at the tile's side than was planned for both tiles.
void slopeCheck(Sim& sim, int tile, int& lines, int& tunnels) {
    CAPTURE(sim.world()->tileX(tile));
    CAPTURE(sim.world()->tileY(tile));
    const Sim* const there = sim.holdJoinedMap(tile);
    CHECK(there != nullptr);
    int x = 0, y = 0, size = 0;
    if (there == nullptr || !sim.tilePlace(tile, x, y, size)) {
        return;
    }
    const float rise = sim.tileRise(tile);
    const auto look = [&](const RailRoute& r, float allowed, bool rails) {
        CAPTURE(r.from);
        CAPTURE(r.to);
        ++lines;
        CHECK(slopeSteepest(r) < allowed * 1.05f);
        for (const bool end : {false, true}) {
            if ((end ? r.to : r.from) < 0) {
                continue;
            }
            const size_t i = end ? r.x.size() - 1 : 0;
            const RouteGate* const gate = sim.outerLand()->gateAt(x + static_cast<double>(r.x[i]), y + static_cast<double>(r.y[i]), rails);
            CHECK(gate != nullptr);
            CHECK((gate == nullptr || std::fabs(gate->z - rise - r.z[i]) < 0.35f));
        }
        for (size_t i = 1; i < r.deck.size(); ++i) {
            tunnels += r.deck[i] == kRailTunnel && r.deck[i - 1] != kRailTunnel ? 1 : 0;
        }
        if (rails && r.stopAt >= 0.0f) {  // nobody waits for a train in a tunnel
            const size_t stop = std::min(r.deck.size() - 1, static_cast<size_t>(r.stopAt / kRailStepM));
            CHECK(r.deck[stop] == kRailOnGround);
        }
    };
    if (there->railway() != nullptr) {
        for (const RailRoute& r : there->railway()->routes) {
            look(r, RailRules::read(*slopeDefs()).steepGrade, true);
        }
    }
    if (there->highway() != nullptr) {
        for (const RailRoute& r : there->highway()->lines) {
            look(r, HighwayRules::read(*slopeDefs()).steepGrade, false);
        }
    }
}

}  // namespace

TEST_CASE("rail slopes: heights along a line are never steeper than asked, keep what is held and leave room for water") {
    std::vector<GradePoint> points(201);
    std::vector<GradeLink> links;
    for (size_t i = 0; i < points.size(); ++i) {
        points[i].land = 20.0f + 40.0f * std::exp(-0.004f * (static_cast<float>(i) - 90.0f) * (static_cast<float>(i) - 90.0f));  // a hill 40 m high
        if (i > 0) {
            links.push_back(GradeLink{i - 1, i, 2.0f});
        }
    }
    points[150].least = 24.0f;  // a river
    points.front().pinned = points.back().pinned = true;
    points.back().land = 27.0f;
    planGrades(points, links, 0.04f);
    CHECK(points.front().z == doctest::Approx(20.0f));
    CHECK(points.back().z == doctest::Approx(27.0f));
    CHECK(points[150].z >= 23.99f);
    float most = 0.0f;
    for (size_t i = 1; i < points.size(); ++i) {
        most = std::max(most, std::fabs(points[i].z - points[i - 1].z) / 2.0f);
    }
    CHECK(most <= 0.0402f);
    CHECK(points[90].z < 40.0f);  // through the hill

    // With no lift it lies nowhere over its own land, but for what is held or wet.
    std::vector<GradePoint> low(60);
    std::vector<GradeLink> way;
    for (size_t i = 0; i < low.size(); ++i) {
        low[i].land = i % 20 < 10 ? 50.0f : 10.0f;
        if (i > 0) {
            way.push_back(GradeLink{i - 1, i, 50.0f});
        }
    }
    planGrades(low, way, 0.04f, 0.0f);
    for (const GradePoint& p : low) {
        CHECK(p.z <= p.land + 0.01f);
    }
}

TEST_CASE("rail slopes: over the whole home world no leg from one tile's side to the next is too steep") {
    const std::unique_ptr<Sim> sim = slopeWorld();
    SLOPE_REQUIRE(sim->world() != nullptr);
    SLOPE_REQUIRE(sim->outerLand() != nullptr);
    const World& world = *sim->world();
    const RailRules rail = RailRules::read(*slopeDefs());
    const HighwayRules highway = HighwayRules::read(*slopeDefs());
    const double pitch = sim->outerLand()->settings().tileSpanM;
    int legs = 0;
    for (int tile = 0; tile < world.tileCount(); ++tile) {
        if ((!world.tile(tile).rail && world.tile(tile).road != RoadKind::Highway) || tile == world.startTile()) {
            continue;
        }
        WorldSite site = world.siteFor(tile);
        joinedRouteSides(world, tile, site);
        int x = 0, y = 0, size = 0;
        if (!sim->tilePlace(tile, x, y, size)) {
            continue;
        }
        for (const bool rails : {true, false}) {
            std::vector<const RouteGate*> gates;
            for (int dir = 0; dir < 8; ++dir) {
                const size_t d = static_cast<size_t>(dir);
                if (world.neighbour(tile, dir) < 0 || (rails ? !site.railEdges[d] : site.roadEdges[d] != RoadKind::Highway)) {
                    continue;
                }
                const bool across = World::kNeighbourDy[dir] == 0;
                const double share = static_cast<double>((rails ? site.railCross : site.roadCross)[d]) * pitch;
                const double gx = x + 0.5 * size - 0.5 * pitch + (across ? (World::kNeighbourDx[dir] > 0 ? pitch : 0.0) : share);
                const double gy = y + 0.5 * size - 0.5 * pitch + (across ? share : (World::kNeighbourDy[dir] > 0 ? pitch : 0.0));
                gates.push_back(sim->outerLand()->gateAt(gx, gy, rails));
                CHECK(gates.back() != nullptr);
            }
            for (size_t i = 0; i < gates.size(); ++i) {
                for (size_t k = i + 1; k < gates.size(); ++k) {
                    if (gates[i] == nullptr || gates[k] == nullptr) {
                        continue;
                    }
                    CAPTURE(world.tileX(tile));
                    CAPTURE(world.tileY(tile));
                    ++legs;
                    // The way between is longer than the straight line, by up to half again.
                    const double far = std::hypot(gates[i]->x - gates[k]->x, gates[i]->y - gates[k]->y);
                    CHECK(static_cast<double>(std::fabs(gates[i]->z - gates[k]->z)) <= static_cast<double>(rails ? rail.steepGrade : highway.steepGrade) * far * 1.5);
                }
            }
        }
    }
    CHECK(legs > 100);
}

TEST_CASE("rail slopes: through the mountains the lines on the ground keep to it, with a tunnel where a hill is too high") {
    const std::unique_ptr<Sim> sim = slopeWorld();
    SLOPE_REQUIRE(sim->world() != nullptr);
    int lines = 0, tunnels = 0;
    // Mossgate in the high hills, the passes behind it, two highways over the southern ranges.
    for (const auto& [x, y] : std::vector<std::pair<int, int>>{{79, 29}, {80, 30}, {82, 29}, {83, 27}, {90, 33}, {80, 36}}) {
        slopeCheck(*sim, sim->world()->index(x, y), lines, tunnels);
    }
    CHECK(lines >= 8);
    CHECK(tunnels > 0);
}

TEST_CASE("rail slopes: out of Thalassa's station and over its districts the rails climb gently and meet at the tiles' sides") {
    const std::unique_ptr<Sim> sim = slopeWorld();
    SLOPE_REQUIRE(sim->world() != nullptr);
    int lines = 0, tunnels = 0;
    for (const auto& [x, y] : std::vector<std::pair<int, int>>{{75, 27}, {75, 28}, {74, 28}, {76, 28}}) {
        slopeCheck(*sim, sim->world()->index(x, y), lines, tunnels);
    }
    CHECK(lines >= 6);
    const Sim* const city = sim->holdJoinedMap(sim->world()->index(75, 27));
    SLOPE_REQUIRE(city != nullptr);
    SLOPE_REQUIRE(city->railway() != nullptr);
    int leaving = 0;
    for (const RailRoute& r : city->railway()->routes) {
        if (r.to < 0) {
            continue;
        }
        ++leaving;
        CHECK(r.stopAt > 0.0f);
        CHECK(r.z.back() > 6.0f);  // over the streets
        float turned = 0.0f;       // and by a bend a train can take, not back on itself
        for (size_t i = 1; i < r.x.size(); ++i) {
            const RailPose a = r.at(static_cast<float>(i - 1) * kRailStepM);
            const RailPose b = r.at(static_cast<float>(i) * kRailStepM);
            turned = std::max(turned, std::acos(std::clamp(a.dirX * b.dirX + a.dirY * b.dirY, -1.0f, 1.0f)));
        }
        CHECK(turned < kRailStepM / 45.0f);
    }
    CHECK(leaving == 2);
}
