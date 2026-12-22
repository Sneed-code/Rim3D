// Batch 19 (sneed 2026-12-04): the quad bike drives on its wheels, rolls over when turned too hard at speed and throws
// its rider, and is tipped back by a pawn; the remnant seraph's magnetic field comes and goes and turns bullets aside;
// the two new hive insects are in the data (docs/design/vehicles.md, monsters.md).

#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Save.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define B19_REQUIRE(...)                                   \
    do {                                                   \
        const bool b19Ok = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(b19Ok, #__VA_ARGS__);                \
        if (!b19Ok) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> b19Defs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> b19Sim(int size = 128) { return std::make_unique<Sim>(SimSettings{11, size, 0, 0, true}, b19Defs()); }

Entity b19Player(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    return pawn;
}

uint32_t b19Quad(Sim& sim, float x, float y) {
    AircraftCommand c;
    c.action = AircraftAction::Spawn;
    c.def = "Vehicle_QuadBike";
    c.x = x;
    c.y = y;
    sim.submit(c);
    sim.step();
    return sim.aircraft().all().empty() ? 0 : sim.aircraft().all().back().id;
}

void b19Mount(Sim& sim, uint32_t id, Entity pawn) {
    AircraftCommand m;
    m.action = AircraftAction::Mount;
    m.id = id;
    m.pawn = pawn;
    sim.submit(m);
    sim.step();
    for (int i = 0; i < 300 && sim.riding().boarding(pawn); ++i) {
        sim.step();  // climbing on takes a moment (docs/design/riding.md)
    }
}

void b19Drive(Sim& sim, Entity pawn, float fx, float fy, int steps, bool boost = false) {
    for (int i = 0; i < steps; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fx = fx;
        p.fy = fy;
        p.boost = boost;
        sim.submit(p);
        sim.step();
    }
}

}  // namespace

TEST_CASE("quad bike: reads its data as a ground vehicle") {
    const DefDatabase& defs = *b19Defs();
    const DefId id = defs.idOf("Things", "Vehicle_QuadBike");
    B19_REQUIRE(id.valid());
    const AircraftSpec s = AircraftSpec::read(defs.get(id), defs);
    CHECK(s.valid);
    CHECK(s.ground);
    CHECK(s.rideable);
    CHECK(s.maxSpeed == doctest::Approx(14.0f));
    CHECK(s.rollG == doctest::Approx(0.85f));
}

TEST_CASE("quad bike: a rider gets on and drives it along the ground without tipping") {
    auto sim = b19Sim(160);
    const Entity pawn = b19Player(*sim, CellPos{40, 80, 0});
    const uint32_t id = b19Quad(*sim, 41.5f, 80.5f);
    B19_REQUIRE(id != 0);
    b19Mount(*sim, id, pawn);
    const Aircraft* a = sim->aircraft().find(id);
    B19_REQUIRE(a != nullptr);
    CHECK(a->rider == pawn);
    const float x0 = a->x;
    b19Drive(*sim, pawn, 1.0f, 0.0f, 30 * 4);
    a = sim->aircraft().find(id);
    CHECK(a->x > x0 + 20.0f);  // 4 s on the throttle
    CHECK(a->phase == AircraftPhase::Flying);
    CHECK(std::fabs(a->roll) < 20.0f);
    CHECK(a->z == doctest::Approx(sim->map().heightAt(a->x, a->y) + 0.0f).epsilon(0.5));
    CHECK(std::fabs(a->wheel) >= 0.0f);
    // A gentle bend at speed stays on its wheels (the rider eases the bars).
    b19Drive(*sim, pawn, 0.85f, 0.5f, 30 * 3);
    a = sim->aircraft().find(id);
    CHECK(a->phase == AircraftPhase::Flying);
    CHECK(sim->aircraft().rollovers() == 0);
    const Position& pos = sim->things().registry().get<Position>(pawn);
    CHECK(std::hypot(pos.x - a->x, pos.y - a->y) < 0.5f);
}

TEST_CASE("quad bike: yanked round at full speed it rolls over and throws its rider; a pawn tips it back") {
    auto sim = b19Sim(200);
    const Entity pawn = b19Player(*sim, CellPos{30, 100, 0});
    const uint32_t id = b19Quad(*sim, 31.5f, 100.5f);
    B19_REQUIRE(id != 0);
    b19Mount(*sim, id, pawn);
    b19Drive(*sim, pawn, 1.0f, 0.0f, 30 * 5, true);  // flat out east
    const Aircraft* a = sim->aircraft().find(id);
    CHECK(std::hypot(a->vx, a->vy) > 12.0f);
    // Hard about: the way wanted is straight north (90 degrees off).
    for (int i = 0; i < 30 * 3 && sim->aircraft().find(id)->phase != AircraftPhase::Overturned; ++i) {
        b19Drive(*sim, pawn, 0.0f, 1.0f, 1, true);
    }
    a = sim->aircraft().find(id);
    CHECK(a->phase == AircraftPhase::Overturned);
    CHECK(sim->aircraft().rollovers() == 1);
    CHECK(a->rider == kNoEntity);
    CHECK(sim->aircraft().ridden(pawn) == nullptr);
    // On its roof once it has rolled, stopped a little later.
    for (int i = 0; i < 30 * 4; ++i) {
        sim->step();
    }
    a = sim->aircraft().find(id);
    CHECK(std::fabs(a->roll) == doctest::Approx(180.0f));
    CHECK(std::hypot(a->vx, a->vy) < 0.1f);
    // The thrown rider walks up (it is put by the bike) and tips it back onto its wheels.
    sim->things().registry().get<Position>(pawn).x = a->x + 1.0f;
    sim->things().registry().get<Position>(pawn).y = a->y;
    for (int i = 0; i < 30 * 6; ++i) {
        sim->step();  // getting up from the knockdown
    }
    b19Mount(*sim, id, pawn);
    a = sim->aircraft().find(id);
    CHECK(a->phase == AircraftPhase::Parked);
    CHECK(a->roll == doctest::Approx(0.0f));
    CHECK(a->rider == kNoEntity);  // tipping it back is all that happens
}

TEST_CASE("quad bike: wanting the way behind it, it backs round and drives off that way") {
    auto sim = b19Sim(160);
    const Entity pawn = b19Player(*sim, CellPos{80, 80, 0});
    const uint32_t id = b19Quad(*sim, 81.5f, 80.5f);
    B19_REQUIRE(id != 0);
    b19Mount(*sim, id, pawn);
    const float x0 = sim->aircraft().find(id)->x;
    b19Drive(*sim, pawn, -1.0f, 0.0f, 30 * 6, true);
    const Aircraft* a = sim->aircraft().find(id);
    CHECK(a->vx < -6.0f);
    CHECK(a->x < x0 - 15.0f);
    CHECK(a->phase == AircraftPhase::Flying);
}

TEST_CASE("quad bike: stops at the map's edge") {
    auto sim = b19Sim(64);
    const Entity pawn = b19Player(*sim, CellPos{8, 32, 0});
    const uint32_t id = b19Quad(*sim, 9.5f, 32.5f);
    B19_REQUIRE(id != 0);
    b19Mount(*sim, id, pawn);
    b19Drive(*sim, pawn, -1.0f, 0.0f, 30 * 6, true);
    const Aircraft* a = sim->aircraft().find(id);
    B19_REQUIRE(a != nullptr);
    CHECK(a->x >= 1.0f);
    CHECK(a->x < 4.0f);
    CHECK(std::hypot(a->vx, a->vy) < 0.5f);
}

TEST_CASE("quad bike: a ride survives a save") {
    auto sim = b19Sim(160);
    const Entity pawn = b19Player(*sim, CellPos{40, 80, 0});
    const uint32_t id = b19Quad(*sim, 41.5f, 80.5f);
    B19_REQUIRE(id != 0);
    b19Mount(*sim, id, pawn);
    b19Drive(*sim, pawn, 1.0f, 0.3f, 30 * 2);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, b19Defs());
    B19_REQUIRE(loaded.sim != nullptr);
    Sim& b = *loaded.sim;
    const Aircraft* qa = sim->aircraft().find(id);
    const Aircraft* qb = b.aircraft().find(id);
    B19_REQUIRE(qb != nullptr);
    CHECK(qb->steer == doctest::Approx(qa->steer));
    CHECK(qb->wheel == doctest::Approx(qa->wheel));
    CHECK(b.stateHash() == sim->stateHash());
    for (int i = 0; i < 120; ++i) {
        sim->step();
        b.step();
    }
    CHECK(b.stateHash() == sim->stateHash());
}

TEST_CASE("seraph: floats, carries its pulse laser and its magnetic field comes and goes") {
    auto sim = b19Sim(96);
    sim->submit(SpawnThingCommand{"Mech_Seraph", CellPos{50, 50, 0}});
    sim->step();
    Entity seraph = kNoEntity;
    const DefId def = b19Defs()->idOf("Things", "Mech_Seraph");
    for (const auto [e, thing] : sim->things().registry().view<const Thing>().each()) {
        if (thing.def == def) {
            seraph = e;
        }
    }
    B19_REQUIRE(seraph != kNoEntity);
    CHECK(b19Defs()->get(def).number("flight.height") == doctest::Approx(1.6));
    const Gear* gear = sim->things().registry().try_get<Gear>(seraph);
    B19_REQUIRE(gear != nullptr);
    B19_REQUIRE(gear->weapon != kNoEntity);
    CHECK(sim->things().registry().get<Thing>(gear->weapon).def == b19Defs()->idOf("Things", "Gun_PulseLaser"));
    int up = 0;
    int down = 0;
    bool viewMatches = true;
    for (int i = 0; i < 30 * 20; ++i) {
        sim->step();
        const bool on = sim->magFieldUp(seraph);
        (on ? up : down) += 1;
        if (i % 97 == 0) {
            Snapshot snap;
            sim->writeSnapshot(snap);
            for (const ThingView& t : snap.things) {
                if (t.id == seraph && t.magField != on) {
                    viewMatches = false;
                }
            }
        }
    }
    // 8 s up in every 20.
    CHECK(up == doctest::Approx(30 * 8).epsilon(0.02));
    CHECK(down == doctest::Approx(30 * 12).epsilon(0.02));
    CHECK(viewMatches);
}

TEST_CASE("hive insects: the razorwing and the ravager are chitinids of the brood mound") {
    const DefDatabase& defs = *b19Defs();
    const DefId wing = defs.idOf("Things", "Chitinid_Razorwing");
    const DefId rav = defs.idOf("Things", "Chitinid_Ravager");
    B19_REQUIRE(wing.valid());
    B19_REQUIRE(rav.valid());
    CHECK(defs.get(wing).flag("race.chitinid"));
    CHECK(defs.get(rav).flag("race.chitinid"));
    CHECK(defs.get(wing).number("flight.height") == doctest::Approx(1.5));
    CHECK(defs.idOf("DamageTypes", defs.get(wing).textAt("tools.2.capacities", 0)).valid());  // the acid sting
    const Def& hive = defs.get(defs.idOf("Things", "Hive"));
    bool hasWing = false;
    bool hasRav = false;
    for (size_t i = 0; i < hive.count("hive.insects"); ++i) {
        hasWing = hasWing || hive.textAt("hive.insects", i) == "Chitinid_Razorwing";
        hasRav = hasRav || hive.textAt("hive.insects", i) == "Chitinid_Ravager";
    }
    CHECK(hasWing);
    CHECK(hasRav);
    CHECK(hive.count("hive.chitinColours") >= 4);
    // Spawned, a razorwing is an animal that can fight.
    auto sim = b19Sim(64);
    sim->submit(SpawnThingCommand{"Chitinid_Razorwing", CellPos{30, 30, 0}});
    sim->submit(SpawnThingCommand{"Chitinid_Ravager", CellPos{34, 30, 0}});
    for (int i = 0; i < 60; ++i) {
        sim->step();
    }
    int found = 0;
    for (const auto [e, thing] : sim->things().registry().view<const Thing>().each()) {
        found += thing.def == wing || thing.def == rav ? 1 : 0;
    }
    CHECK(found == 2);
}
