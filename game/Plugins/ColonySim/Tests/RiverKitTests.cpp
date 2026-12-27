// RiverKit (Public/RiverKit): river currents, standing waves, vortex shedding, ripples and hull ride; and the river
// model the Flood builds from it (docs/design/flood.md, River currents).
#include "RiverKit/RiverKit.h"

#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Map.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

#define RIVERKIT_REQUIRE(...)                                   \
    do {                                                        \
        const bool riverkitOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(riverkitOk, #__VA_ARGS__);                \
        if (!riverkitOk) {                                      \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

// A straight channel along +x, `width` cells wide in the middle of a `ny` tall grid, 1 m deep, flowing at 1 m/s.
struct RiverKitChannel {
    riverkit::Field field;
    std::vector<float> baseX, baseY;
    int y0 = 0, y1 = 0;

    RiverKitChannel(int nx, int ny, int width) {
        field.resize(nx, ny, 1.0f);
        field.solid.assign(field.size(), 0);
        baseX.assign(field.size(), 0.0f);
        baseY.assign(field.size(), 0.0f);
        y0 = (ny - width) / 2;
        y1 = y0 + width - 1;
        for (int y = y0; y <= y1; ++y) {
            for (int x = 0; x < nx; ++x) {
                field.depth[field.at(x, y)] = 1.0f;
                baseX[field.at(x, y)] = 1.0f;
            }
        }
    }
    void block(int x, int y) { field.solid[field.at(x, y)] = 1; }
    float speed(int x, int y) const {
        const size_t i = field.at(x, y);
        return std::sqrt(field.vx[i] * field.vx[i] + field.vy[i] * field.vy[i]);
    }
    // Discharge through a column (m^3/s per the channel), summed over the wet cells.
    float discharge(int x) const {
        float q = 0.0f;
        for (int y = y0; y <= y1; ++y) {
            if (field.wet(x, y)) {
                q += field.vx[field.at(x, y)] * field.depth[field.at(x, y)];
            }
        }
        return q;
    }
};

}  // namespace

TEST_CASE("RiverKit: an empty channel keeps its own current") {
    RiverKitChannel c(40, 20, 8);
    riverkit::solveCurrents(c.field, c.baseX, c.baseY);
    CHECK(c.speed(20, 10) == doctest::Approx(1.0f).epsilon(0.02));
    CHECK(std::fabs(c.field.vy[c.field.at(20, 10)]) < 0.02f);
    CHECK(c.field.vx[c.field.at(20, 2)] == 0.0f);  // dry bank
}

TEST_CASE("RiverKit: water squeezes past a pier faster, slows behind it, and none is lost") {
    RiverKitChannel c(48, 20, 8);
    for (int y = c.y0; y <= c.y0 + 4; ++y) {
        c.block(24, y);  // a pier across five of the eight cells
    }
    riverkit::solveCurrents(c.field, c.baseX, c.baseY);
    const int gap = c.y1 - 1;
    CHECK(c.speed(24, gap) > 1.6f);       // the gap carries the whole river: a jet
    CHECK(c.speed(25, c.y0 + 1) < 0.6f);  // slack water in the pier's lee
    CHECK(c.speed(23, c.y0 + 1) < 0.6f);  // and in front of it
    // The same water passes every section (within the solver's tolerance).
    const float upstream = c.discharge(8);
    CHECK(upstream == doctest::Approx(8.0f).epsilon(0.05));
    CHECK(c.discharge(24) == doctest::Approx(upstream).epsilon(0.08));
    CHECK(c.discharge(40) == doctest::Approx(upstream).epsilon(0.05));
}

TEST_CASE("RiverKit: the current solve is repeatable to the bit") {
    RiverKitChannel a(32, 16, 6), b(32, 16, 6);
    a.block(16, 7);
    b.block(16, 7);
    riverkit::solveCurrents(a.field, a.baseX, a.baseY);
    riverkit::solveCurrents(b.field, b.baseX, b.baseY);
    CHECK(a.field.vx == b.field.vx);
    CHECK(a.field.vy == b.field.vy);
}

TEST_CASE("RiverKit: a bow wave stands in front of an obstacle, a dip behind, churn in its wake") {
    RiverKitChannel c(40, 20, 10);
    for (int y = 0; y < c.field.ny; ++y) {
        for (int x = 0; x < c.field.nx; ++x) {
            c.baseX[c.field.at(x, y)] *= 2.5f;  // a fast river
        }
    }
    c.block(20, 9);
    c.block(20, 10);
    riverkit::solveCurrents(c.field, c.baseX, c.baseY);
    riverkit::Relief r;
    riverkit::surfaceRelief(c.field, r);
    // Something dead ahead stops the water: a little slower in front, and the pile-up is its stagnation head or less.
    CHECK(r.height[c.field.at(18, 9)] > 0.0f);
    CHECK(r.height[c.field.at(18, 9)] <= 0.32f);
    CHECK(r.height[c.field.at(21, 9)] < 0.0f);
    CHECK(r.churn[c.field.at(21, 9)] > r.churn[c.field.at(8, 12)]);
    // A fast shallow river (Froude 0.8) has standing waves of its own; a calm one (1 m/s, 1 m deep) is all but flat.
    float most = 0.0f;
    for (const float hh : r.height) {
        most = std::max(most, std::fabs(hh));
    }
    CHECK(most <= 0.32f);
    RiverKitChannel calm(40, 20, 10);
    riverkit::solveCurrents(calm.field, calm.baseX, calm.baseY);
    riverkit::surfaceRelief(calm.field, r);
    CHECK(std::fabs(r.height[calm.field.at(5, 10)]) < 0.01f);
}

TEST_CASE("RiverKit: a pier sheds swirls from alternate sides that ride downstream and fade") {
    RiverKitChannel c(60, 24, 14);
    c.block(15, 11);
    c.block(15, 12);
    riverkit::solveCurrents(c.field, c.baseX, c.baseY);
    riverkit::Shedding s;
    s.build(c.field);
    RIVERKIT_REQUIRE(s.obstacles().size() == 1);
    CHECK(s.obstacles()[0].diameter == doctest::Approx(2.0f));
    // f = 0.21 U / d: a swirl about every five seconds for 1 m/s round a 2 m pier; run twenty seconds.
    std::vector<riverkit::Swirl> list;
    for (int i = 0; i < 600; ++i) {
        s.advance(1.0f / 30.0f);
    }
    s.swirls(list);
    RIVERKIT_REQUIRE(list.size() >= 3);
    bool left = false, right = false;
    for (const riverkit::Swirl& w : list) {
        CHECK(w.x > 15.0f);  // downstream of the pier
        CHECK(w.x < 15.0f + 6.0f * 2.0f + 1.0f);
        left = left || w.y > 12.0f;
        right = right || w.y < 12.0f;
    }
    CHECK(left);
    CHECK(right);
    float dvx = 0.0f, dvy = 0.0f;
    s.velocityAt(list.front().x + 0.3f, list.front().y, dvx, dvy);
    CHECK(std::fabs(dvy) > 0.0f);
}

TEST_CASE("RiverKit: ripples keep their water, spread, drift downstream and die away") {
    RiverKitChannel c(64, 24, 16);
    riverkit::solveCurrents(c.field, c.baseX, c.baseY);
    riverkit::Ripples r;
    r.reset(c.field);
    RIVERKIT_REQUIRE(r.disturb(c.field, 20.5f, 12.0f, 0.1f, 1.0f));
    float sum = 0.0f;
    for (const float h : r.height()) {
        sum += h;
    }
    CHECK(std::fabs(sum) < 1e-3f);  // a splash never raises the river
    for (int i = 0; i < 30; ++i) {
        r.advance(c.field, 1.0f / 30.0f);
    }
    // After a second the rings have spread and the whole pattern has moved downstream (+x).
    float weight = 0.0f, mx = 0.0f;
    for (int y = 0; y < c.field.ny; ++y) {
        for (int x = 0; x < c.field.nx; ++x) {
            const float a = std::fabs(r.height()[c.field.at(x, y)]);
            weight += a;
            mx += a * (static_cast<float>(x) + 0.5f);
        }
    }
    RIVERKIT_REQUIRE(weight > 0.0f);
    CHECK(mx / weight > 20.9f);
    for (int i = 0; i < 30 * 40; ++i) {
        r.advance(c.field, 1.0f / 30.0f);
    }
    CHECK(!r.active());
}

TEST_CASE("RiverKit: a hull settles on still water and pitches bow-up on a slope, without overshooting wildly") {
    riverkit::HullRide ride;
    riverkit::HullShape hull;
    const auto flat = [](void*, float, float) { return 0.1f; };
    riverkit::HullPose p = ride.update(hull, 0.0f, 0.0f, 0.0f, 0.0f, flat, nullptr);
    CHECK(p.heave == doctest::Approx(0.1f));
    CHECK(p.pitch == doctest::Approx(0.0f));
    const auto slope = [](void*, float x, float) { return 0.05f * x; };  // rising toward +x, where the bow points
    float most = 0.0f;
    for (int i = 0; i < 120; ++i) {
        p = ride.update(hull, 0.0f, 0.0f, 0.0f, 1.0f / 60.0f, slope, nullptr);
        most = std::max(most, p.pitch);
    }
    CHECK(p.pitch > 0.03f);
    CHECK(most < 0.19f);
    // Facing the other way the bow goes down.
    riverkit::HullRide back;
    p = back.update(hull, 0.0f, 0.0f, 3.14159265f, 0.0f, slope, nullptr);
    CHECK(p.pitch < -0.03f);
}

TEST_CASE("RiverKit: wind chop is calm without wind and grows with it") {
    CHECK(riverkit::windChop(3.0f, 4.0f, 1.0f, 0.0f, 0.0f) == 0.0f);
    float calm = 0.0f, windy = 0.0f;
    for (int i = 0; i < 50; ++i) {
        calm = std::max(calm, std::fabs(riverkit::windChop(0.37f * static_cast<float>(i), 0.0f, 0.0f, 2.0f, 0.0f)));
        windy = std::max(windy, std::fabs(riverkit::windChop(0.37f * static_cast<float>(i), 0.0f, 0.0f, 10.0f, 0.0f)));
    }
    CHECK(windy > calm);
    CHECK(windy < 0.15f);
}

namespace {

std::shared_ptr<const colony::DefDatabase> riverKitTestDefs() {
    static std::shared_ptr<const colony::DefDatabase> defs = [] {
        auto db = std::make_shared<colony::DefDatabase>();
        std::vector<std::string> errors;
        colony::DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const colony::DefDatabase>(db);
    }();
    return defs;
}

// A flat test map with a hand-made river along +x through its middle: 6 cells of shallow water (walls can stand in it), 1 m/s.
struct RiverKitMap {
    std::unique_ptr<colony::Sim> sim;
    RiverKitMap() : sim(std::make_unique<colony::Sim>(colony::SimSettings{7, 48, 0, 0, true, "Human", "Steel", 0}, riverKitTestDefs())) {
        colony::Map& m = sim->editMap();
        m.setWaterTable(0.6f);
        for (int y = 0; y < m.height(); ++y) {
            for (int x = 0; x < m.width(); ++x) {
                const colony::CellPos c{x, y, 0};
                const bool river = y >= 21 && y <= 26;
                m.setGroundHeight(c, river ? 0.0f : 0.8f);
                if (river) {
                    m.setTerrain(c, colony::Terrain::ShallowWater);
                    m.setFlow(c, 1.0f, 0.0f);
                }
            }
        }
    }
};

}  // namespace

TEST_CASE("River currents: the map's current bends round a wall built in the river; swimmers feel it") {
    RiverKitMap r;
    colony::Map& m = r.sim->editMap();
    float vx = 0.0f, vy = 0.0f;
    m.flowAt(colony::CellPos{24, 23, 0}, vx, vy);
    CHECK(vx == doctest::Approx(1.0f).epsilon(0.05));
    const colony::RiverModel* model = r.sim->flood().river();
    RIVERKIT_REQUIRE(model != nullptr);
    const uint64_t before = model->version;
    // A wall across the south four cells of the six.
    for (int y = 21; y <= 24; ++y) {
        CHECK(r.sim->things().spawn("Wall", colony::CellPos{24, y, 0}) != colony::kNoEntity);
    }
    m.flowAt(colony::CellPos{24, 26, 0}, vx, vy);
    CHECK(vx > 1.8f);  // the two open cells carry the river
    m.flowAt(colony::CellPos{24, 22, 0}, vx, vy);
    CHECK(vx == 0.0f);  // the wall's own cell
    m.flowAt(colony::CellPos{25, 22, 0}, vx, vy);
    CHECK(std::fabs(vx) < 0.6f);  // its lee
    model = r.sim->flood().river();
    RIVERKIT_REQUIRE(model != nullptr);
    CHECK(model->version > before);
    // A swimmer in the gap is carried by the jet.
    const colony::WaterContact w = colony::waterContactAt(m, 24.5f, 26.5f, 0);
    CHECK(w.flowX > 1.8f);
    // Building on dry land far from the water leaves the model alone.
    const uint64_t solved = model->version;
    r.sim->things().spawn("Wall", colony::CellPos{5, 5, 0});
    CHECK(r.sim->flood().river()->version == solved);
    // Nor does what happens in the water without standing in its way: a body put down, a cell set to what it is already.
    r.sim->things().spawn("Steel", colony::CellPos{30, 24, 0});
    m.setTerrain(colony::CellPos{31, 24, 0}, colony::Terrain::ShallowWater);
    m.setGroundHeight(colony::CellPos{32, 23, 0}, 0.0f);
    m.setObstacle(colony::CellPos{33, 23, 0}, 0);
    CHECK(r.sim->flood().river()->version == solved);
    // The bed dug deeper does count.
    m.setGroundHeight(colony::CellPos{32, 23, 0}, -0.5f);
    CHECK(r.sim->flood().river()->version > solved);
}

TEST_CASE("River currents: the model is a pure function of the map (a fresh solve matches)") {
    RiverKitMap a, b;
    a.sim->things().spawn("Wall", colony::CellPos{20, 23, 0});
    b.sim->things().spawn("Wall", colony::CellPos{20, 23, 0});
    // a solved before and after; b only after.
    (void)a.sim->flood().river();
    a.sim->things().spawn("Wall", colony::CellPos{30, 25, 0});
    b.sim->things().spawn("Wall", colony::CellPos{30, 25, 0});
    const colony::RiverModel* ma = a.sim->flood().river();
    const colony::RiverModel* mb = b.sim->flood().river();
    RIVERKIT_REQUIRE(ma != nullptr);
    RIVERKIT_REQUIRE(mb != nullptr);
    CHECK(ma->field.vx == mb->field.vx);
    CHECK(ma->field.vy == mb->field.vy);
    CHECK(ma->relief.height == mb->relief.height);
}

TEST_CASE("River currents: on a generated map the routed river keeps the generator's current where nothing is in it") {
    colony::Sim sim(colony::SimSettings{42, 512, 0, 0, false, "Human", "Steel", 0}, riverKitTestDefs());
    const colony::Map& map = sim.map();
    RIVERKIT_REQUIRE(map.hasFlow());
    const colony::RiverModel* model = sim.flood().river();
    RIVERKIT_REQUIRE(model != nullptr);
    int flowing = 0;
    double off = 0.0;
    float fastest = 0.0f;
    for (int y = 0; y < map.height(); ++y) {
        for (int x = 0; x < map.width(); ++x) {
            const colony::CellPos c{x, y, 0};
            float bx = 0.0f, by = 0.0f, vx = 0.0f, vy = 0.0f;
            map.baseFlowAt(c, bx, by);
            if (bx == 0.0f && by == 0.0f) {
                continue;
            }
            map.flowAt(c, vx, vy);
            ++flowing;
            off += std::sqrt((vx - bx) * (vx - bx) + (vy - by) * (vy - by));
            fastest = std::max(fastest, std::sqrt(vx * vx + vy * vy));
        }
    }
    RIVERKIT_REQUIRE(flowing > 500);
    MESSAGE("river cells " << flowing << ", mean change " << off / flowing << " m/s, fastest " << fastest);
    CHECK(off / flowing < 0.15);
    CHECK(fastest > 0.8f);
    CHECK(fastest < 2.0f);
}

TEST_CASE("River currents: sandbags spawned by command in the shallows remake the currents (the flood smoke's river_piers)") {
    RiverKitMap r;
    const colony::RiverModel* model = r.sim->flood().river();
    RIVERKIT_REQUIRE(model != nullptr);
    const uint64_t before = model->version;
    const colony::CellPos c{24, 23, 0};
    r.sim->submit(colony::SpawnThingCommand{"Sandbags", c});
    r.sim->step();
    CHECK(r.sim->map().buildingAt(c) != colony::kNoEntity);
    model = r.sim->flood().river();
    RIVERKIT_REQUIRE(model != nullptr);
    CHECK(model->version > before);
    float vx = 0.0f, vy = 0.0f;
    r.sim->map().flowAt(c, vx, vy);
    CHECK(vx == 0.0f);  // sandbags block the current like a wall
}
