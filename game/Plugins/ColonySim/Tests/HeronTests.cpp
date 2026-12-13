// The Heron helicopter and the new buggy (sneed 2026-12-13): crew seats past the pilot's, colonists boarding and getting
// out where it sets down, the door gunner firing on his own, the crew thrown out hurt when it is shot down, and the
// buggy's springs squeezing over a bump (docs/design/aircraft.md, vehicles.md).

#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define HERON_REQUIRE(...)                                   \
    do {                                                     \
        const bool heronOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(heronOk, #__VA_ARGS__);                \
        if (!heronOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> heronDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> heronSim(int size = 160) { return std::make_unique<Sim>(SimSettings{17, size, 0, 0, true}, heronDefs()); }

Entity heronColonist(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    return pawn;
}

uint32_t heronSpawn(Sim& sim, const char* def, float x, float y) {
    AircraftCommand c;
    c.action = AircraftAction::Spawn;
    c.def = def;
    c.x = x;
    c.y = y;
    sim.submit(c);
    sim.step();
    return sim.aircraft().all().empty() ? 0 : sim.aircraft().all().back().id;
}

void heronAir(Sim& sim, AircraftAction action, uint32_t id, Entity pawn = kNoEntity, int seat = -1) {
    AircraftCommand c;
    c.action = action;
    c.id = id;
    c.pawn = pawn;
    c.tile = seat;
    sim.submit(c);
    sim.step();
}

void heronFly(Sim& sim, Entity pilot, float fx, float fy, float up, int steps) {
    for (int i = 0; i < steps; ++i) {
        PilotCommand p;
        p.pawn = pilot;
        p.fx = fx;
        p.fy = fy;
        p.up = up;
        sim.submit(p);
        sim.step();
    }
}

int heronCrew(const Aircraft& a) {
    return static_cast<int>(std::count_if(a.crew.begin(), a.crew.end(), [](Entity e) { return e != kNoEntity; }));
}

}  // namespace

TEST_CASE("heron: reads its seats, door gun and flight") {
    const DefDatabase& defs = *heronDefs();
    const DefId id = defs.idOf("Things", "Helicopter_Heron");
    HERON_REQUIRE(id.valid());
    const AircraftSpec s = AircraftSpec::read(defs.get(id), defs);
    CHECK(s.rideable);
    CHECK_FALSE(s.ground);
    CHECK(s.crewSeats.size() == 8 * 3);
    CHECK(s.gunnerSeat == 0);
    CHECK(s.doorGun.valid());
    CHECK(s.doorBurst == 6);
    const DefId buggy = defs.idOf("Things", "Vehicle_Buggy");
    HERON_REQUIRE(buggy.valid());
    const AircraftSpec b = AircraftSpec::read(defs.get(buggy), defs);
    CHECK(b.suspTravel == doctest::Approx(0.32f));
    CHECK(b.crewSeats.size() == 3);
    CHECK(b.gunnerSeat == -1);
}

TEST_CASE("heron: a pilot flies colonists across the map and they get out where it lands") {
    auto sim = heronSim(200);
    const Entity pilot = heronColonist(*sim, CellPos{60, 100, 0});
    sim->submit(ControlPawnCommand{pilot});
    sim->step();
    std::vector<Entity> riders;
    for (int i = 0; i < 4; ++i) {
        riders.push_back(heronColonist(*sim, CellPos{62 + i, 103, 0}));
    }
    const uint32_t id = heronSpawn(*sim, "Helicopter_Heron", 61.5f, 100.5f);
    HERON_REQUIRE(id != 0);
    heronAir(*sim, AircraftAction::Mount, id, pilot);
    const Aircraft* a = sim->aircraft().find(id);
    HERON_REQUIRE(a != nullptr);
    CHECK(a->rider == pilot);
    // A second mount with the pilot's seat taken boards a crew seat (the door gun first).
    heronAir(*sim, AircraftAction::Mount, id, riders[0]);
    a = sim->aircraft().find(id);
    HERON_REQUIRE(a->crew.size() == 8);
    CHECK(a->crew[0] == riders[0]);
    // The rest come in together.
    heronAir(*sim, AircraftAction::BoardAll, id);
    a = sim->aircraft().find(id);
    CHECK(heronCrew(*a) == 4);
    CHECK(sim->things().registry().all_of<Aboard>(riders[3]));
    // Up and away east; the crew ride along in their seats.
    heronFly(*sim, pilot, 0.0f, 0.0f, 1.0f, 30 * 14);
    heronFly(*sim, pilot, 1.0f, 0.0f, 0.0f, 30 * 3);
    a = sim->aircraft().find(id);
    CHECK(a->z - sim->map().heightAt(a->x, a->y) > 6.0f);
    CHECK(a->x > 70.0f);
    const Position& p3 = sim->things().registry().get<Position>(riders[3]);
    CHECK(std::hypot(p3.x - a->x, p3.y - a->y) < 3.0f);
    // A passenger can't jump out up there.
    AircraftCommand out;
    out.action = AircraftAction::Dismount;
    out.pawn = riders[2];
    sim->submit(out);
    sim->step();
    a = sim->aircraft().find(id);
    CHECK(heronCrew(*a) == 4);
    // The snapshot sits them in their seats.
    Snapshot snap;
    sim->writeSnapshot(snap);
    const ThingView* tv = snap.find(riders[1]);
    HERON_REQUIRE(tv != nullptr);
    CHECK(tv->riding == id);
    CHECK(tv->ridingSeat >= 0);
    // The pilot sets it down: everybody out beside it.
    heronAir(*sim, AircraftAction::Dismount, id, pilot);
    bool down = false;
    for (int i = 0; i < 30 * 60 && !down; ++i) {
        sim->step();
        a = sim->aircraft().find(id);
        down = a->rider == kNoEntity;
    }
    HERON_REQUIRE(down);
    CHECK(heronCrew(*a) == 0);
    for (const Entity r : riders) {
        CHECK_FALSE(sim->things().registry().all_of<Aboard>(r));
        const Position& p = sim->things().registry().get<Position>(r);
        CHECK(std::hypot(p.x - a->x, p.y - a->y) < 6.0f);
    }
}

TEST_CASE("heron: the door gunner fires on an enemy by himself; shot down, the crew are thrown out") {
    auto sim = heronSim(160);
    const Entity gunner = heronColonist(*sim, CellPos{80, 80, 0});
    const uint32_t id = heronSpawn(*sim, "Helicopter_Heron", 80.5f, 81.5f);
    HERON_REQUIRE(id != 0);
    heronAir(*sim, AircraftAction::Board, id, gunner, 0);
    const Aircraft* a = sim->aircraft().find(id);
    HERON_REQUIRE(a != nullptr && !a->crew.empty() && a->crew[0] == gunner);
    // An enemy off the left door (the nose points east, so left is north).
    const Entity raider = sim->things().spawn("Human", CellPos{80, 100, 0});
    std::string error;
    HERON_REQUIRE(sim->fighters().setFaction(raider, 2, error));
    bool fired = false;
    for (int i = 0; i < 30 * 8 && !fired; ++i) {
        sim->step();
        fired = sim->aircraft().find(id)->shotsFired > 0;
    }
    CHECK(fired);
    a = sim->aircraft().find(id);
    CHECK(std::fabs(a->doorYaw) < 0.6f);  // swung about straight out of the door
    // An enemy behind it is out of the gun's arc: no turning through the cabin.
    // Wrecked on the ground: the crew are thrown clear.
    sim->aircraft().damage(id, 1.0e6f, kNoEntity);
    for (int i = 0; i < 30 * 5; ++i) {
        sim->step();
    }
    a = sim->aircraft().find(id);
    HERON_REQUIRE(a != nullptr);
    CHECK(a->phase == AircraftPhase::Wreck);
    CHECK(heronCrew(*a) == 0);
    CHECK_FALSE(sim->things().registry().all_of<Aboard>(gunner));
}

TEST_CASE("buggy: a passenger rides along and the springs squeeze over rough ground") {
    auto sim = heronSim(160);
    const Entity driver = heronColonist(*sim, CellPos{40, 80, 0});
    sim->submit(ControlPawnCommand{driver});
    sim->step();
    const Entity mate = heronColonist(*sim, CellPos{41, 82, 0});
    const uint32_t id = heronSpawn(*sim, "Vehicle_Buggy", 41.5f, 80.5f);
    HERON_REQUIRE(id != 0);
    heronAir(*sim, AircraftAction::Mount, id, driver);
    heronAir(*sim, AircraftAction::Mount, id, mate);
    const Aircraft* a = sim->aircraft().find(id);
    HERON_REQUIRE(a != nullptr);
    CHECK(a->rider == driver);
    CHECK(heronCrew(*a) == 1);
    float most = 0.0f;
    for (int i = 0; i < 30 * 6; ++i) {
        heronFly(*sim, driver, 1.0f, 0.15f * std::sin(static_cast<float>(i) * 0.05f), 0.0f, 1);
        a = sim->aircraft().find(id);
        for (int w = 0; w < 4; ++w) {
            most = std::max(most, std::fabs(a->susp[w]));
            CHECK(a->susp[w] <= 0.32f * 0.6f + 1e-4f);
            CHECK(a->susp[w] >= -0.32f * 0.4f - 1e-4f);
        }
    }
    CHECK(a->x > 55.0f);
    CHECK(most > 0.0f);  // the ground is never quite flat: the springs work
    const Position& p = sim->things().registry().get<Position>(mate);
    CHECK(std::hypot(p.x - a->x, p.y - a->y) < 2.0f);
    // A save mid-ride plays on the same.
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, heronDefs());
    HERON_REQUIRE(loaded.sim != nullptr);
    Sim& b = *loaded.sim;
    CHECK(b.stateHash() == sim->stateHash());
    HERON_REQUIRE(b.aircraft().find(id) != nullptr);
    CHECK(heronCrew(*b.aircraft().find(id)) == 1);
    CHECK(b.things().registry().all_of<Aboard>(mate));
    for (int i = 0; i < 60; ++i) {
        sim->step();
        b.step();
    }
    CHECK(b.stateHash() == sim->stateHash());
    // Stopped, the passenger gets out on the right.
    heronFly(*sim, driver, 0.0f, 0.0f, 0.0f, 30 * 4);
    heronAir(*sim, AircraftAction::Dismount, id, mate);
    a = sim->aircraft().find(id);
    CHECK(heronCrew(*a) == 0);
}
