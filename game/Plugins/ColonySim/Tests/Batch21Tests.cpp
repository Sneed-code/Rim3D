// Batch 21 (sneed 2026-12-06): the motorcycle leans into turns and rests on its stand; the technical's turret follows
// the driver's look and its gun fires along it; the new furniture is in the data (docs/design/vehicles.md).

#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define B21_REQUIRE(...)                                   \
    do {                                                   \
        const bool b21Ok = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(b21Ok, #__VA_ARGS__);                \
        if (!b21Ok) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> b21Defs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> b21Sim(int size = 160) { return std::make_unique<Sim>(SimSettings{21, size, 0, 0, true}, b21Defs()); }

Entity b21Player(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    return pawn;
}

uint32_t b21Vehicle(Sim& sim, const char* def, float x, float y) {
    AircraftCommand c;
    c.action = AircraftAction::Spawn;
    c.def = def;
    c.x = x;
    c.y = y;
    sim.submit(c);
    sim.step();
    return sim.aircraft().all().empty() ? 0 : sim.aircraft().all().back().id;
}

void b21Mount(Sim& sim, uint32_t id, Entity pawn) {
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

void b21Pilot(Sim& sim, PilotCommand p, int steps) {
    for (int i = 0; i < steps; ++i) {
        sim.submit(p);
        sim.step();
    }
}

}  // namespace

TEST_CASE("batch 21: the vehicles and furniture read their data") {
    const DefDatabase& defs = *b21Defs();
    for (const char* name : {"Vehicle_Motorcycle", "Vehicle_Buggy", "Vehicle_Technical"}) {
        const DefId id = defs.idOf("Things", name);
        B21_REQUIRE(id.valid());
        const AircraftSpec s = AircraftSpec::read(defs.get(id), defs);
        CHECK(s.valid);
        CHECK(s.ground);
        CHECK(s.rideable);
    }
    const AircraftSpec bike = AircraftSpec::read(defs.get(defs.idOf("Things", "Vehicle_Motorcycle")), defs);
    CHECK(bike.lean);
    CHECK(bike.parkRoll < 0.0f);
    const AircraftSpec truck = AircraftSpec::read(defs.get(defs.idOf("Things", "Vehicle_Technical")), defs);
    CHECK(truck.groundGun);
    CHECK_FALSE(bike.groundGun);
    for (const char* name : {"Bookcase", "Book", "GameOfUrBoard", "AltarSmall", "Ideogram", "Toolkit"}) {
        CHECK(defs.idOf("Things", name).valid());
    }
}

TEST_CASE("motorcycle: leans into a turn and rests tipped on its stand when parked") {
    auto sim = b21Sim();
    const Entity pawn = b21Player(*sim, CellPos{40, 80, 0});
    const uint32_t id = b21Vehicle(*sim, "Vehicle_Motorcycle", 41.5f, 80.5f);
    B21_REQUIRE(id != 0);
    // Parked with nobody on it: on its stand.
    for (int i = 0; i < 60; ++i) {
        sim->step();
    }
    const Aircraft* a = sim->aircraft().find(id);
    B21_REQUIRE(a != nullptr);
    CHECK(a->roll < -5.0f);
    b21Mount(*sim, id, pawn);
    PilotCommand p;
    p.pawn = pawn;
    p.fx = 1.0f;
    b21Pilot(*sim, p, 30 * 3);  // straight east: upright
    a = sim->aircraft().find(id);
    CHECK(std::fabs(a->roll) < 3.0f);
    CHECK(a->x > 50.0f);
    // A bend to the left (north): a quad rolls out to the right (positive); the bike leans in, to the left.
    p.fx = 0.85f;
    p.fy = 0.5f;
    float most = 0.0f;
    for (int i = 0; i < 30 * 2; ++i) {
        b21Pilot(*sim, p, 1);
        most = std::min(most, sim->aircraft().find(id)->roll);
    }
    CHECK(most < -5.0f);
    CHECK(sim->aircraft().rollovers() == 0);
}

TEST_CASE("technical: the turret follows the driver's look and the gun fires along it") {
    auto sim = b21Sim();
    const Entity pawn = b21Player(*sim, CellPos{40, 80, 0});
    const uint32_t id = b21Vehicle(*sim, "Vehicle_Technical", 43.5f, 80.5f);
    B21_REQUIRE(id != 0);
    b21Mount(*sim, id, pawn);
    const Aircraft* a = sim->aircraft().find(id);
    B21_REQUIRE(a != nullptr && a->rider == pawn);
    PilotCommand p;
    p.pawn = pawn;
    p.steerYaw = a->yaw + 1.5f;  // looking about 86 degrees to the left
    p.steerPitch = 10.0f;
    b21Pilot(*sim, p, 60);
    a = sim->aircraft().find(id);
    CHECK(a->turretYaw == doctest::Approx(1.5f).epsilon(0.05));
    CHECK(a->aimPitch == doctest::Approx(10.0f).epsilon(0.05));
    const uint64_t before = sim->aircraft().shotsFired();
    p.fire = true;
    b21Pilot(*sim, p, 30);
    CHECK(sim->aircraft().shotsFired() > before);
}
