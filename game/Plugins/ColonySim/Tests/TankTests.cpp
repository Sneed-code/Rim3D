// The Bulwark main battle tank (sneed 2026-12-15, docs/design/tank.md): tracks that turn on the spot, a turret that
// turns at its traverse rate, a main gun that loads one round in 6 s, smoke, heavy armour, a cook-off when knocked out,
// driving through walls, and the vehicle yard under the workshop's gantry crane that builds it.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Sim.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define TANK_REQUIRE(...)                                    \
    do {                                                     \
        const bool tankOk = static_cast<bool>(__VA_ARGS__);  \
        CHECK_MESSAGE(tankOk, #__VA_ARGS__);                 \
        if (!tankOk) {                                       \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> tankDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> tankSim(int size = 160) { return std::make_unique<Sim>(SimSettings{15, size, 0, 0, true}, tankDefs()); }

Entity tankPlayer(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    return pawn;
}

uint32_t tankSpawn(Sim& sim, float x, float y, float yaw = 0.0f) {
    AircraftCommand c;
    c.action = AircraftAction::Spawn;
    c.def = "Vehicle_TankBulwark";
    c.x = x;
    c.y = y;
    c.yaw = yaw;
    sim.submit(c);
    sim.step();
    return sim.aircraft().all().empty() ? 0 : sim.aircraft().all().back().id;
}

void tankMount(Sim& sim, uint32_t id, Entity pawn) {
    AircraftCommand m;
    m.action = AircraftAction::Mount;
    m.id = id;
    m.pawn = pawn;
    sim.submit(m);
    sim.step();
}

void tankDrive(Sim& sim, const PilotCommand& p, int steps) {
    for (int i = 0; i < steps; ++i) {
        sim.submit(p);
        sim.step();
    }
}

// Mounted, the tank at (60.5, 80.5) facing east (+x).
struct TankRig {
    std::unique_ptr<Sim> sim;
    Entity pawn = kNoEntity;
    uint32_t id = 0;
};

TankRig tankRig() {
    TankRig r;
    r.sim = tankSim();
    r.pawn = tankPlayer(*r.sim, CellPos{58, 80, 0});
    r.id = tankSpawn(*r.sim, 60.5f, 80.5f);
    if (r.id != 0) {
        tankMount(*r.sim, r.id, r.pawn);
    }
    return r;
}

PilotCommand tankHands(const TankRig& r) {
    PilotCommand p;
    p.pawn = r.pawn;
    p.steerYaw = r.sim->aircraft().find(r.id)->yaw;
    return p;
}

}  // namespace

TEST_CASE("tank: the Bulwark reads as a heavy tracked machine with a main gun") {
    auto sim = tankSim(64);
    const DefId def = sim->defs().idOf("Things", "Vehicle_TankBulwark");
    TANK_REQUIRE(def.valid());
    const AircraftSpec* s = sim->aircraft().spec(def);
    TANK_REQUIRE(s != nullptr);
    CHECK(s->ground);
    CHECK(s->tracked);
    CHECK(s->crushes);
    CHECK(s->cannon.valid());
    CHECK(s->cannonAmmo == 40);
    CHECK(s->cannonReloadSteps == 180);
    CHECK(s->mass == doctest::Approx(62000.0f));
    CHECK(s->smokeSalvos == 3);
    CHECK(s->hitSpheres.size() % 4 == 0);
    CHECK(sim->defs().idOf("Recipes", "MakeTankBulwark").valid());
}

TEST_CASE("tank: it turns on the spot to a way off its nose, then drives off; a way behind it backs up straight") {
    TankRig r = tankRig();
    TANK_REQUIRE(r.id != 0 && r.sim->aircraft().find(r.id)->rider == r.pawn);
    PilotCommand p = tankHands(r);
    p.fx = 0.0f;
    p.fy = 1.0f;  // north: 90 degrees to its left
    tankDrive(*r.sim, p, 30);
    const Aircraft* a = r.sim->aircraft().find(r.id);
    CHECK(a->yaw > 0.15f);                                        // turning left
    CHECK(std::fabs(a->x - 60.5f) + std::fabs(a->y - 80.5f) < 0.3f);  // on the spot
    CHECK(a->trackL * a->trackR < 0.0f);                          // the tracks running against each other
    tankDrive(*r.sim, p, 150);
    a = r.sim->aircraft().find(r.id);
    CHECK(a->yaw == doctest::Approx(1.5708f).epsilon(0.05));
    CHECK(a->y > 82.0f);  // driven off north

    // The way wanted behind it: it reverses without turning round.
    const float yaw = a->yaw;
    p.fy = -1.0f;
    tankDrive(*r.sim, p, 180);  // braking from its run north first
    a = r.sim->aircraft().find(r.id);
    CHECK(a->vx * std::cos(a->yaw) + a->vy * std::sin(a->yaw) < -0.5f);
    CHECK(a->yaw == doctest::Approx(yaw).epsilon(0.05));
}

TEST_CASE("tank: the turret turns at its traverse rate, the gun fires one round and loads the next in 6 s") {
    TankRig r = tankRig();
    TANK_REQUIRE(r.id != 0);
    PilotCommand p = tankHands(r);
    p.steerYaw = r.sim->aircraft().find(r.id)->yaw + 1.5708f;  // looking left
    tankDrive(*r.sim, p, 30);
    const Aircraft* a = r.sim->aircraft().find(r.id);
    CHECK(a->turretYaw == doctest::Approx(0.698f).epsilon(0.08));  // 40 degrees in a second, not all 90
    tankDrive(*r.sim, p, 45);
    a = r.sim->aircraft().find(r.id);
    CHECK(a->turretYaw == doctest::Approx(1.5708f).epsilon(0.03));

    p.fire = true;
    r.sim->submit(p);
    r.sim->step();
    a = r.sim->aircraft().find(r.id);
    CHECK(a->ammo == 39);
    CHECK(a->cannonShots == 1);
    CHECK(a->reload > 0);
    // The muzzle is out to the tank's left now (5 m of barrel past the trunnions).
    float mx = 0.0f;
    float my = 0.0f;
    float mz = 0.0f;
    float dx = 0.0f;
    float dy = 0.0f;
    float dz = 0.0f;
    r.sim->aircraft().cannonMuzzle(*a, *r.sim->aircraft().spec(a->def), mx, my, mz, dx, dy, dz);
    CHECK(my - a->y > 5.0f);
    CHECK(dy > 0.95f);
    tankDrive(*r.sim, p, 170);  // holding the trigger while it loads
    CHECK(r.sim->aircraft().find(r.id)->cannonShots == 1);
    tankDrive(*r.sim, p, 15);
    CHECK(r.sim->aircraft().find(r.id)->cannonShots == 2);

    // The coax on the second trigger.
    const uint32_t before = r.sim->aircraft().find(r.id)->shotsFired;
    p.fire = false;
    p.fireAlt = true;
    tankDrive(*r.sim, p, 30);
    CHECK(r.sim->aircraft().find(r.id)->shotsFired > before + 3);
    CHECK(r.sim->aircraft().find(r.id)->cannonShots == 2);

    // Smoke: a salvo, then the dischargers reload.
    p.fireAlt = false;
    p.smoke = true;
    r.sim->submit(p);
    r.sim->step();
    CHECK(r.sim->aircraft().find(r.id)->smokeLeft == 2);
    tankDrive(*r.sim, p, 30);
    CHECK(r.sim->aircraft().find(r.id)->smokeLeft == 2);
}

TEST_CASE("tank: bullets scratch its armour, big hits hurt, and knocked out the crew bails out before it cooks off") {
    TankRig r = tankRig();
    TANK_REQUIRE(r.id != 0);
    const float full = r.sim->aircraft().find(r.id)->hp;
    r.sim->aircraft().damage(r.id, 12.0f, kNoEntity);  // an LMG bullet
    CHECK(full - r.sim->aircraft().find(r.id)->hp == doctest::Approx(0.48f).epsilon(0.01));
    r.sim->aircraft().damage(r.id, 100.0f, kNoEntity);  // a big blast
    CHECK(full - r.sim->aircraft().find(r.id)->hp == doctest::Approx(60.48f).epsilon(0.01));

    r.sim->aircraft().damage(r.id, 100000.0f, kNoEntity);
    r.sim->step();
    const Aircraft* a = r.sim->aircraft().find(r.id);
    TANK_REQUIRE(a != nullptr);
    CHECK(a->phase == AircraftPhase::Wreck);
    CHECK(a->rider == kNoEntity);
    CHECK(a->blastAt > 0);
    for (int i = 0; i < 200; ++i) {
        r.sim->step();
    }
    CHECK(r.sim->aircraft().find(r.id)->blastAt == -1);  // cooked off
}

TEST_CASE("tank: it drives through a wall in its way") {
    TankRig r = tankRig();
    TANK_REQUIRE(r.id != 0);
    // A wall across its way 8 m ahead (east).
    std::vector<Entity> walls;
    for (int y = 77; y <= 84; ++y) {
        walls.push_back(r.sim->things().spawn("Wall", CellPos{68, y, 0}));
    }
    TANK_REQUIRE(walls.front() != kNoEntity);
    PilotCommand p = tankHands(r);
    p.fx = 1.0f;
    tankDrive(*r.sim, p, 300);
    const Aircraft* a = r.sim->aircraft().find(r.id);
    CHECK(a->x > 72.0f);  // through it
    int standing = 0;
    for (const Entity w : walls) {
        standing += r.sim->things().exists(w) ? 1 : 0;
    }
    CHECK(standing < static_cast<int>(walls.size()));
}

TEST_CASE("tank: the workshop's gantry crane builds it on the vehicle yard under it") {
    auto sim = tankSim(96);
    const Entity crane = sim->things().spawn("WS_P_Crane", CellPos{40, 60, 0}, 1, Rot4::North);
    TANK_REQUIRE(crane != kNoEntity);
    StarPad yard;
    TANK_REQUIRE(sim->starPorts().padOf(crane, yard));
    CHECK(yard.cells == 96);
    CHECK(yard.minX == 36);  // centred on it: 8 across, 12 deep along the way it faces
    CHECK(yard.maxY == 65);
    CHECK(yard.contains(40.5f, 54.0f));
    GodModeCommand on;
    on.action = GodModeAction::On;
    sim->submit(on);
    GodModeCommand make;
    make.action = GodModeAction::Make;
    make.building = crane;
    make.recipe = "MakeTankBulwark";
    sim->submit(make);
    sim->step();
    TANK_REQUIRE(sim->aircraft().all().size() == 1);
    const Aircraft& tank = sim->aircraft().all().back();
    CHECK(sim->defs().get(tank.def).defName() == "Vehicle_TankBulwark");
    CHECK(yard.contains(tank.x, tank.y));
    CHECK(tank.ammo == 40);
    CHECK(sim->starPorts().serviced(tank.x, tank.y));
}
