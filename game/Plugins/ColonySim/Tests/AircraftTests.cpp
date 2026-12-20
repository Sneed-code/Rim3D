// Flying machines and jump packs (sneed 2026-12-03, docs/design/aircraft.md): the kestrel gunship takes off from its
// pad, patrols and shoots, comes home and lands; the skyrider drone carries a rider who flies it and fires its guns;
// a worn jump pack leaps the wearer through the air on chemfuel and refills from chemfuel carried.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define AIR_REQUIRE(...)                                 \
    do {                                                 \
        const bool airOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(airOk, #__VA_ARGS__);              \
        if (!airOk) {                                    \
            return;                                      \
        }                                                \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> airDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> airSim(int size = 128) { return std::make_unique<Sim>(SimSettings{7, size, 0, 0, true}, airDefs()); }

Entity airPlayer(Sim& sim, CellPos cell) {
    const Entity pawn = sim.things().spawn("Human", cell);
    sim.things().registry().emplace<Colonist>(pawn);
    sim.jobs().addWorker(pawn);
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
    return pawn;
}

// The newest machine, spawned by command.
const Aircraft* airSpawn(Sim& sim, const char* def, float x, float y, uint32_t faction = 1) {
    AircraftCommand c;
    c.action = AircraftAction::Spawn;
    c.def = def;
    c.x = x;
    c.y = y;
    c.faction = faction;
    sim.submit(c);
    sim.step();
    const std::vector<Aircraft>& all = sim.aircraft().all();
    return all.empty() ? nullptr : &all.back();
}

void airOrder(Sim& sim, uint32_t id, AircraftAction action, float x = 0.0f, float y = 0.0f) {
    AircraftCommand c;
    c.action = action;
    c.id = id;
    c.x = x;
    c.y = y;
    sim.submit(c);
    sim.step();
}

void airSteps(Sim& sim, int steps) {
    for (int i = 0; i < steps; ++i) {
        sim.step();
    }
}

Entity airWearPack(Sim& sim, Entity pawn) {
    const DefId def = sim.defs().idOf("Things", "Apparel_PackJump");
    const Position& at = sim.things().registry().get<Position>(pawn);
    const Entity item = sim.apparel().make(def, DefId{}, -1, CellPos{static_cast<int>(at.x), static_cast<int>(at.y), 0});
    std::string why;
    CHECK_MESSAGE(sim.apparel().putOn(pawn, item, why), why);
    return item;
}

}  // namespace

TEST_CASE("aircraft: the gunship and the skyrider read their data") {
    auto sim = airSim(64);
    const AircraftSpec* gunship = sim->aircraft().spec(sim->defs().idOf("Things", "Gunship_Kestrel"));
    const AircraftSpec* drone = sim->aircraft().spec(sim->defs().idOf("Things", "Drone_Skyrider"));
    AIR_REQUIRE(gunship != nullptr);
    AIR_REQUIRE(drone != nullptr);
    CHECK_FALSE(gunship->rideable);
    CHECK(drone->rideable);
    CHECK(gunship->gun.valid());
    CHECK(gunship->rocket.valid());
    CHECK(drone->gun.valid());
    CHECK(gunship->hitSpheres.size() == 24);
    CHECK(gunship->muzzles.size() == 3);
    CHECK(drone->muzzles.size() == 6);
    CHECK(sim->aircraft().spec(sim->defs().idOf("Things", "Steel")) == nullptr);
}

TEST_CASE("aircraft: the gunship spools up, lifts off, patrols, comes home and lands") {
    auto sim = airSim(160);
    const Aircraft* a = airSpawn(*sim, "Gunship_Kestrel", 80.0f, 80.0f);
    AIR_REQUIRE(a != nullptr);
    const uint32_t id = a->id;
    CHECK(a->phase == AircraftPhase::Parked);
    CHECK(a->gear == doctest::Approx(1.0f));
    airOrder(*sim, id, AircraftAction::Patrol, 80.0f, 80.0f);
    a = sim->aircraft().find(id);
    CHECK(a->phase == AircraftPhase::Spooling);
    CHECK(a->z == doctest::Approx(0.0f).epsilon(0.05));
    // It spools for seconds before it leaves the ground (no instant lift).
    airSteps(*sim, 30);
    a = sim->aircraft().find(id);
    CHECK(a->z < 0.5f);
    airSteps(*sim, 30 * 25);
    a = sim->aircraft().find(id);
    CHECK(a->phase == AircraftPhase::Flying);
    CHECK(a->z > 15.0f);
    CHECK(a->gear < 0.1f);  // gear up in flight
    // It flies on wings and fans: moving, banking in its orbit, rings tilted forward.
    float maxSpeed = 0.0f;
    float maxRoll = 0.0f;
    float maxTilt = 0.0f;
    for (int i = 0; i < 30 * 20; ++i) {
        sim->step();
        a = sim->aircraft().find(id);
        maxSpeed = std::max(maxSpeed, std::hypot(a->vx, a->vy));
        maxRoll = std::max(maxRoll, std::fabs(a->roll));
        maxTilt = std::max(maxTilt, a->tilt);
        CHECK(a->z > 2.0f);
    }
    CHECK(maxSpeed > 15.0f);
    CHECK(maxRoll > 5.0f);
    CHECK(maxTilt > 0.5f);
    airOrder(*sim, id, AircraftAction::Return);
    bool landed = false;
    for (int i = 0; i < 30 * 120 && !landed; ++i) {
        sim->step();
        a = sim->aircraft().find(id);
        landed = a->phase == AircraftPhase::Parked;
    }
    AIR_REQUIRE(landed);
    CHECK(std::hypot(a->x - 80.0f, a->y - 80.0f) < 3.0f);  // back on its pad
    CHECK(a->gear == doctest::Approx(1.0f));
    CHECK(a->z < 0.2f);
}

TEST_CASE("aircraft: a patrolling gunship shoots an enemy and bullets can bring it down") {
    auto sim = airSim(160);
    const Aircraft* a = airSpawn(*sim, "Gunship_Kestrel", 80.0f, 80.0f);
    AIR_REQUIRE(a != nullptr);
    const uint32_t id = a->id;
    const Entity raider = sim->things().spawn("Human", CellPos{100, 80, 0});
    std::string error;
    AIR_REQUIRE(sim->fighters().setFaction(raider, 2, error));
    airOrder(*sim, id, AircraftAction::Patrol, 80.0f, 80.0f);
    airSteps(*sim, 30 * 60);
    CHECK(sim->aircraft().shotsFired() > 0);
    // Wreck it: it falls, bursts on the ground and stays a wreck.
    a = sim->aircraft().find(id);
    AIR_REQUIRE(a != nullptr);
    const float hp = a->hp;
    sim->aircraft().damage(id, hp * 10.0f, kNoEntity);
    a = sim->aircraft().find(id);
    CHECK(a->phase == AircraftPhase::Crashing);
    bool wreck = false;
    for (int i = 0; i < 30 * 30 && !wreck; ++i) {
        sim->step();
        a = sim->aircraft().find(id);
        wreck = a != nullptr && a->phase == AircraftPhase::Wreck;
    }
    CHECK(wreck);
}

TEST_CASE("aircraft: a pawn mounts the skyrider, flies it, fires and gets off") {
    auto sim = airSim(96);
    const Entity pawn = airPlayer(*sim, CellPos{40, 40, 0});
    const Aircraft* a = airSpawn(*sim, "Drone_Skyrider", 41.5f, 40.5f);
    AIR_REQUIRE(a != nullptr);
    const uint32_t id = a->id;
    AircraftCommand mount;
    mount.action = AircraftAction::Mount;
    mount.id = id;
    mount.pawn = pawn;
    sim->submit(mount);
    sim->step();
    a = sim->aircraft().find(id);
    CHECK(a->rider == pawn);
    CHECK(sim->aircraft().ridden(pawn) == a);
    // Up and forward.
    for (int i = 0; i < 30 * 6; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fx = 1.0f;
        p.up = 1.0f;
        sim->submit(p);
        sim->step();
    }
    a = sim->aircraft().find(id);
    CHECK(a->z > 2.0f);
    CHECK(a->x > 46.0f);
    const Position& pos = sim->things().registry().get<Position>(pawn);
    CHECK(std::hypot(pos.x - a->x, pos.y - a->y) < 1.0f);  // the rider goes with it
    Snapshot snap;
    sim->writeSnapshot(snap);
    bool seen = false;
    for (const ThingView& t : snap.things) {
        if (t.id == pawn) {
            seen = t.riding == id;
        }
    }
    CHECK(seen);
    // Fire while hovering.
    const uint64_t before = sim->aircraft().shotsFired();
    for (int i = 0; i < 30 * 2; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fire = true;
        p.hasAim = true;
        p.aimX = a->x + 20.0f;
        p.aimY = a->y;
        p.aimZ = 0.0f;
        sim->submit(p);
        sim->step();
        a = sim->aircraft().find(id);
    }
    CHECK(sim->aircraft().shotsFired() > before);
    // Down and off.
    for (int i = 0; i < 30 * 8; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.up = -1.0f;
        sim->submit(p);
        sim->step();
    }
    AircraftCommand off;
    off.action = AircraftAction::Dismount;
    off.pawn = pawn;
    sim->submit(off);
    for (int i = 0; i < 30 * 15 && sim->aircraft().ridden(pawn) != nullptr; ++i) {
        sim->step();  // it sets down first, then lets the rider off
    }
    CHECK(sim->aircraft().ridden(pawn) == nullptr);
    CHECK(sim->things().registry().get<Position>(pawn).level == 0);
}

TEST_CASE("aircraft: right mouse steers the skyrider's nose and pitch; let go it levels and keeps the heading") {
    auto sim = airSim(96);
    const Entity pawn = airPlayer(*sim, CellPos{40, 40, 0});
    const Aircraft* a = airSpawn(*sim, "Drone_Skyrider", 41.5f, 40.5f);
    AIR_REQUIRE(a != nullptr);
    const uint32_t id = a->id;
    AircraftCommand mount;
    mount.action = AircraftAction::Mount;
    mount.id = id;
    mount.pawn = pawn;
    sim->submit(mount);
    sim->step();
    for (int i = 0; i < 30 * 4; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.up = 1.0f;
        sim->submit(p);
        sim->step();
    }
    a = sim->aircraft().find(id);
    const float startYaw = a->yaw;
    // Moving without steering never turns the nose.
    for (int i = 0; i < 30 * 2; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fy = 1.0f;
        sim->submit(p);
        sim->step();
    }
    a = sim->aircraft().find(id);
    CHECK(std::fabs(a->yaw - startYaw) < 0.02f);
    // Steered: turns to the look and pitches down with it.
    const float wantYaw = 1.2f;
    for (int i = 0; i < 30 * 2; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.steer = true;
        p.steerYaw = wantYaw;
        p.steerPitch = -30.0f;
        sim->submit(p);
        sim->step();
    }
    a = sim->aircraft().find(id);
    CHECK(std::fabs(a->yaw - wantYaw) < 0.05f);
    CHECK(a->aimPitch == doctest::Approx(-30.0f).epsilon(0.02));
    CHECK(a->pitch < -5.0f);
    float dx = 0.0f;
    float dy = 0.0f;
    float dz = 0.0f;
    AircraftSystem::riderAim(*a, dx, dy, dz);
    CHECK(dz < -0.4f);  // the gun's line, and so the crosshair, looks down with it
    // Let go: level again, still facing the steered way.
    for (int i = 0; i < 30 * 3; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        sim->submit(p);
        sim->step();
    }
    a = sim->aircraft().find(id);
    CHECK(std::fabs(a->aimPitch) < 0.5f);
    CHECK(std::fabs(a->pitch) < 3.0f);
    CHECK(std::fabs(a->yaw - wantYaw) < 0.05f);
}

TEST_CASE("aircraft: the skyrider's minigun winds up, streams and spreads as it heats") {
    auto sim = airSim(96);
    const Entity pawn = airPlayer(*sim, CellPos{40, 40, 0});
    const Aircraft* a = airSpawn(*sim, "Drone_Skyrider", 41.5f, 40.5f);
    AIR_REQUIRE(a != nullptr);
    const uint32_t id = a->id;
    const AircraftSpec* s = sim->aircraft().spec(a->def);
    AIR_REQUIRE(s != nullptr);
    CHECK(s->spinUpSteps > 0);
    CHECK(s->gunSpreadMax > s->gunSpread);
    AircraftCommand mount;
    mount.action = AircraftAction::Mount;
    mount.id = id;
    mount.pawn = pawn;
    sim->submit(mount);
    sim->step();
    for (int i = 0; i < 30 * 3; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.up = 1.0f;
        sim->submit(p);
        sim->step();
    }
    const uint64_t before = sim->aircraft().shotsFired();
    for (int i = 0; i < s->spinUpSteps - 1; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fire = true;
        sim->submit(p);
        sim->step();
    }
    CHECK(sim->aircraft().shotsFired() == before);  // still winding up
    for (int i = 0; i < 30 * 2; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fire = true;
        sim->submit(p);
        sim->step();
    }
    const uint64_t fired = sim->aircraft().shotsFired() - before;
    CHECK(fired >= 25);  // a steady stream, no bursts and rests
    a = sim->aircraft().find(id);
    CHECK(a->heat > 0.5f);
    Snapshot snap;
    sim->writeSnapshot(snap);
    AIR_REQUIRE(!snap.aircraft.empty());
    CHECK(snap.aircraft[0].spread > s->gunSpread);
    // Let go: it cools.
    for (int i = 0; i < 30 * 3; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        sim->submit(p);
        sim->step();
    }
    CHECK(sim->aircraft().find(id)->heat < 0.05f);
}

TEST_CASE("aircraft: a pawn too far away cannot get on") {
    auto sim = airSim(64);
    const Entity pawn = airPlayer(*sim, CellPos{10, 10, 0});
    const Aircraft* a = airSpawn(*sim, "Drone_Skyrider", 30.5f, 30.5f);
    AIR_REQUIRE(a != nullptr);
    AircraftCommand mount;
    mount.action = AircraftAction::Mount;
    mount.id = a->id;
    mount.pawn = pawn;
    sim->submit(mount);
    sim->step();
    CHECK(sim->aircraft().ridden(pawn) == nullptr);
}

TEST_CASE("jump pack: fuel is air time (200 s a tank) and refills from chemfuel carried") {
    auto sim = airSim(96);
    const Entity pawn = airPlayer(*sim, CellPos{20, 20, 0});
    // No pack: no jump.
    sim->submit(JetJumpCommand{pawn, 30.0f, 20.5f});
    sim->step();
    CHECK_FALSE(sim->things().registry().all_of<Traverse>(pawn));
    const Entity pack = airWearPack(*sim, pawn);
    sim->submit(JetJumpCommand{pawn, 35.5f, 20.5f});
    sim->step();
    entt::registry& reg = sim->things().registry();
    AIR_REQUIRE(reg.all_of<Traverse>(pawn));
    const Traverse flight = reg.get<Traverse>(pawn);
    CHECK(flight.kind == TraverseKind::Jet);
    AIR_REQUIRE(reg.all_of<JumpPackFuel>(pack));
    const float airSeconds = static_cast<float>(flight.steps - flight.catchSteps) / 30.0f;
    CHECK(reg.get<JumpPackFuel>(pack).fuel == doctest::Approx(200.0f - airSeconds));
    airSteps(*sim, 30 * 5);
    const Position& pos = reg.get<Position>(pawn);
    CHECK(std::fabs(pos.x - 35.5f) < 1.5f);
    CHECK(flight.topZ > 1.0f);  // it went up, not just along
    // Nearly empty: not enough for any flight.
    reg.get<JumpPackFuel>(pack).fuel = 0.3f;
    sim->submit(JetJumpCommand{pawn, 25.5f, 20.5f});
    sim->step();
    CHECK_FALSE(reg.all_of<Traverse>(pawn));
    // Carried chemfuel refills it, a unit a second of air.
    const Entity fuel = sim->things().spawn("Chemfuel", CellPos{20, 21, 0});
    if (StackCount* stack = reg.try_get<StackCount>(fuel)) {
        stack->count = 250;
    }
    reg.get<Gear>(pawn).inventory.push_back(fuel);
    airSteps(*sim, 60);
    CHECK(reg.get<JumpPackFuel>(pack).fuel == doctest::Approx(200.0f).epsilon(0.01));
    AIR_REQUIRE(reg.valid(fuel));
    CHECK(reg.get<StackCount>(fuel).count == 50);
}

TEST_CASE("jump pack: a heroic leap goes as far as you aim, arcing high") {
    auto sim = airSim(128);
    const Entity pawn = airPlayer(*sim, CellPos{10, 60, 0});
    airWearPack(*sim, pawn);
    sim->submit(JetJumpCommand{pawn, 100.5f, 60.5f});
    sim->step();
    entt::registry& reg = sim->things().registry();
    AIR_REQUIRE(reg.all_of<Traverse>(pawn));
    CHECK(reg.get<Traverse>(pawn).topZ > 10.0f);
    airSteps(*sim, 30 * 10);
    const Position& pos = reg.get<Position>(pawn);
    CHECK(std::fabs(pos.x - 100.5f) < 2.0f);
}

TEST_CASE("jump pack: a short tank lands short") {
    auto sim = airSim(128);
    const Entity pawn = airPlayer(*sim, CellPos{10, 60, 0});
    const Entity pack = airWearPack(*sim, pawn);
    sim->things().registry().emplace_or_replace<JumpPackFuel>(pack, JumpPackFuel{2.0f});
    sim->submit(JetJumpCommand{pawn, 110.5f, 60.5f});
    airSteps(*sim, 30 * 10);
    const Position& pos = sim->things().registry().get<Position>(pawn);
    CHECK(pos.x > 15.0f);
    CHECK(pos.x < 60.0f);  // 20 m/s for 2 s of fuel
}

TEST_CASE("aircraft: machines, riders and jump pack fuel survive a save") {
    auto sim = airSim(160);
    const Entity pawn = airPlayer(*sim, CellPos{40, 40, 0});
    const Entity pack = airWearPack(*sim, pawn);
    sim->submit(JetJumpCommand{pawn, 45.5f, 40.5f});
    airSteps(*sim, 30 * 4);
    const Aircraft* g = airSpawn(*sim, "Gunship_Kestrel", 100.0f, 100.0f);
    AIR_REQUIRE(g != nullptr);
    airOrder(*sim, g->id, AircraftAction::Patrol, 100.0f, 100.0f);
    airSteps(*sim, 30 * 20);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, airDefs());
    AIR_REQUIRE(loaded.sim != nullptr);
    Sim& b = *loaded.sim;
    CHECK(b.aircraft().all().size() == sim->aircraft().all().size());
    const Aircraft& ga = sim->aircraft().all().back();
    const Aircraft& gb = b.aircraft().all().back();
    CHECK(gb.def == ga.def);
    CHECK(gb.phase == ga.phase);
    CHECK(gb.z == doctest::Approx(ga.z));
    CHECK(b.things().registry().get<JumpPackFuel>(pack).fuel == doctest::Approx(sim->things().registry().get<JumpPackFuel>(pack).fuel));
    CHECK(b.things().registry().get<JumpPackFuel>(pack).fuel < 200.0f);
    CHECK(b.stateHash() == sim->stateHash());
    for (int i = 0; i < 300; ++i) {
        sim->step();
        b.step();
    }
    CHECK(b.stateHash() == sim->stateHash());
}

TEST_CASE("aircraft: the Goliath walker turns on the spot, walks, never tips over and fires both guns") {
    auto sim = airSim(96);
    const Entity pawn = airPlayer(*sim, CellPos{40, 40, 0});
    const Aircraft* a = airSpawn(*sim, "Mech_Goliath", 42.5f, 40.5f);
    AIR_REQUIRE(a != nullptr);
    const uint32_t id = a->id;
    const AircraftSpec* spec = sim->aircraft().spec(a->def);
    AIR_REQUIRE(spec != nullptr);
    CHECK(spec->walker);
    CHECK(spec->groundGun);
    AircraftCommand mount;
    mount.action = AircraftAction::Mount;
    mount.id = id;
    mount.pawn = pawn;
    sim->submit(mount);
    sim->step();
    a = sim->aircraft().find(id);
    AIR_REQUIRE(a->rider == pawn);
    const float startX = a->x;
    const float startY = a->y;
    // The way wanted is straight behind it: it turns on the spot first (barely moving), then walks off that way.
    for (int i = 0; i < 30; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fx = -1.0f;
        sim->submit(p);
        sim->step();
    }
    a = sim->aircraft().find(id);
    CHECK(std::hypot(a->x - startX, a->y - startY) < 0.2f);
    CHECK(std::fabs(a->steer) > 0.3f);  // turning, fast
    for (int i = 0; i < 30 * 10; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fx = -1.0f;
        p.boost = true;
        sim->submit(p);
        sim->step();
    }
    a = sim->aircraft().find(id);
    CHECK(std::fabs(std::fabs(a->yaw) - 3.14159f) < 0.1f);  // facing the way
    CHECK(a->x < startX - 10.0f);                           // and well on its way
    CHECK(a->phase != AircraftPhase::Overturned);
    CHECK(std::fabs(a->roll) < 1.0f);
    // A hard turn at full stride does not tip it over.
    for (int i = 0; i < 30 * 4; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fy = 1.0f;
        p.boost = true;
        sim->submit(p);
        sim->step();
    }
    a = sim->aircraft().find(id);
    CHECK(a->phase != AircraftPhase::Overturned);
    CHECK(sim->aircraft().ridden(pawn) == a);
    // Both guns: it fires along the look once wound up.
    const uint64_t before = sim->aircraft().shotsFired();
    for (int i = 0; i < 30 * 2; ++i) {
        PilotCommand p;
        p.pawn = pawn;
        p.fire = true;
        p.steer = true;
        p.steerYaw = a->yaw;
        sim->submit(p);
        sim->step();
        a = sim->aircraft().find(id);
    }
    CHECK(sim->aircraft().shotsFired() > before + 10);
}

namespace {

void airSuitPilot(Sim& sim, Entity pawn, int steps, bool fire, bool heavy = false, bool reload = false, float fx = 0.0f) {
    for (int i = 0; i < steps; ++i) {
        const Aircraft* a = sim.aircraft().ridden(pawn);
        PilotCommand p;
        p.pawn = pawn;
        p.fx = fx;
        p.fire = fire;
        p.heavy = heavy;
        p.reload = reload;
        p.steer = true;
        p.steerYaw = a != nullptr ? a->yaw : 0.0f;
        sim.submit(p);
        sim.step();
    }
}

Entity airEnemy(Sim& sim, CellPos cell) {
    const Entity e = sim.things().spawn("Human", cell);
    std::string error;
    CHECK(sim.fighters().setFaction(e, 2, error));
    return e;
}

}  // namespace

TEST_CASE("warsuit: the pilot climbs in through the back, swings a string of blows, and is thrown out the back when it breaks") {
    auto sim = airSim(96);
    const Entity pawn = airPlayer(*sim, CellPos{40, 40, 0});
    const Aircraft* a = airSpawn(*sim, "Mech_Vanguard_Sword", 41.5f, 40.5f);
    AIR_REQUIRE(a != nullptr);
    const uint32_t id = a->id;
    const AircraftSpec* spec = sim->aircraft().spec(a->def);
    AIR_REQUIRE(spec != nullptr && spec->suit.valid);
    CHECK(spec->suit.weapon.melee);
    CHECK(spec->suit.weapon.name == "Sword");
    AircraftCommand mount;
    mount.action = AircraftAction::Mount;
    mount.id = id;
    mount.pawn = pawn;
    sim->submit(mount);
    sim->step();
    a = sim->aircraft().find(id);
    AIR_REQUIRE(a->rider == pawn);
    CHECK(a->boardKind == SuitBoard::Enter);
    // Climbing in, it stands still whatever the pilot asks.
    const float x0 = a->x;
    airSuitPilot(*sim, pawn, 30 * 3, false, false, false, 1.0f);
    a = sim->aircraft().find(id);
    CHECK(std::fabs(a->x - x0) < 0.01f);
    CHECK(a->boardKind == SuitBoard::Enter);
    airSuitPilot(*sim, pawn, static_cast<int>(spec->suit.enterSeconds * 30) - 30 * 3 + 2, false);
    a = sim->aircraft().find(id);
    CHECK(a->boardKind == SuitBoard::None);
    // An enemy right in front: a press is one light blow (holding does not repeat it); three presses are the string.
    const Entity enemy = airEnemy(*sim, CellPos{static_cast<int>(a->x + std::cos(a->yaw) * 2.0f), static_cast<int>(a->y + std::sin(a->yaw) * 2.0f), 0});
    sim->step();
    airSuitPilot(*sim, pawn, 2, true);
    a = sim->aircraft().find(id);
    CHECK(a->act == SuitAct::Light);
    airSuitPilot(*sim, pawn, 40, true);  // held through the swing: no second blow
    a = sim->aircraft().find(id);
    CHECK(a->act == SuitAct::None);
    CHECK(a->combo == 1);
    CHECK(a->blowsLanded >= 1);
    CHECK(sim->aircraft().suitBlows() >= 1);
    airSuitPilot(*sim, pawn, 1, false);
    airSuitPilot(*sim, pawn, 2, true);
    for (int i = 0; i < 120 && sim->aircraft().find(id)->act != SuitAct::None; ++i) {
        airSuitPilot(*sim, pawn, 1, true);  // held to the end of the swing, then let go within the string's window
    }
    airSuitPilot(*sim, pawn, 5, false);
    a = sim->aircraft().find(id);
    CHECK(a->combo == 2);
    (void)enemy;
    // A heavy blow roots it.
    airSuitPilot(*sim, pawn, 2, false, true);
    a = sim->aircraft().find(id);
    CHECK(a->act == SuitAct::Heavy);
    const float hx = a->x;
    airSuitPilot(*sim, pawn, 20, false, true, false, 1.0f);
    a = sim->aircraft().find(id);
    CHECK(std::fabs(a->x - hx) < 0.05f);
    // Saved mid-swing, it plays on the same.
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, airDefs());
    AIR_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    for (int i = 0; i < 60; ++i) {
        sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    // Broken: the back blows open and the pilot lands behind it.
    a = sim->aircraft().find(id);
    const float yaw = a->yaw;
    const float sx = a->x;
    const float sy = a->y;
    sim->aircraft().damage(id, 1.0e6f, kNoEntity);
    a = sim->aircraft().find(id);
    CHECK(a->phase == AircraftPhase::Wreck);
    CHECK(a->rider == kNoEntity);
    CHECK(sim->aircraft().ejections() == 1);
    const Position& pos = sim->things().registry().get<Position>(pawn);
    const float behind = -((pos.x - sx) * std::cos(yaw) + (pos.y - sy) * std::sin(yaw));
    CHECK(behind > 1.0f);
}

TEST_CASE("warsuit: the rifle empties its magazine and reloads; the plasma cannon charges before each shot; climbing out takes time") {
    auto sim = airSim(96);
    const Entity pawn = airPlayer(*sim, CellPos{40, 40, 0});
    const Aircraft* a = airSpawn(*sim, "Mech_Vanguard_Rifle", 41.5f, 40.5f);
    AIR_REQUIRE(a != nullptr);
    const uint32_t id = a->id;
    const AircraftSpec* spec = sim->aircraft().spec(a->def);
    AIR_REQUIRE(spec != nullptr && spec->suit.valid && !spec->suit.weapon.melee);
    CHECK(a->ammo == spec->suit.weapon.magazine);
    AircraftCommand mount;
    mount.action = AircraftAction::Mount;
    mount.id = id;
    mount.pawn = pawn;
    sim->submit(mount);
    sim->step();
    airSuitPilot(*sim, pawn, static_cast<int>(spec->suit.enterSeconds * 30) + 2, false);
    const uint64_t before = sim->aircraft().shotsFired();
    airSuitPilot(*sim, pawn, spec->suit.weapon.fireEvery * spec->suit.weapon.magazine + 5, true);
    a = sim->aircraft().find(id);
    CHECK(sim->aircraft().shotsFired() >= before + static_cast<uint64_t>(spec->suit.weapon.magazine) - 1);
    CHECK(a->act == SuitAct::Reload);
    airSuitPilot(*sim, pawn, static_cast<int>(spec->suit.weapon.reloadSeconds * 30) + 2, false);
    a = sim->aircraft().find(id);
    CHECK(a->ammo == spec->suit.weapon.magazine);
    // Out: the pilot stays aboard while the back opens, then stands behind it.
    AircraftCommand off;
    off.action = AircraftAction::Dismount;
    off.pawn = pawn;
    sim->submit(off);
    sim->step();
    a = sim->aircraft().find(id);
    CHECK(a->rider == pawn);
    CHECK(a->boardKind == SuitBoard::Exit);
    airSteps(*sim, static_cast<int>(spec->suit.exitSeconds * 30) + 2);
    a = sim->aircraft().find(id);
    CHECK(a->rider == kNoEntity);
    CHECK(sim->aircraft().ridden(pawn) == nullptr);

    const Aircraft* p = airSpawn(*sim, "Mech_Vanguard_Plasma", 50.5f, 40.5f);
    AIR_REQUIRE(p != nullptr);
    const uint32_t pid = p->id;
    const AircraftSpec* ps = sim->aircraft().spec(p->def);
    AIR_REQUIRE(ps != nullptr && ps->suit.weapon.chargeSeconds > 0.0f);
    const Entity pilot2 = airPlayer(*sim, CellPos{49, 40, 0});
    AircraftCommand m2;
    m2.action = AircraftAction::Mount;
    m2.id = pid;
    m2.pawn = pilot2;
    sim->submit(m2);
    sim->step();
    airSuitPilot(*sim, pilot2, static_cast<int>(ps->suit.enterSeconds * 30) + 2, false);
    const uint64_t b2 = sim->aircraft().shotsFired();
    airSuitPilot(*sim, pilot2, 15, true);  // half a charge: nothing yet
    CHECK(sim->aircraft().shotsFired() == b2);
    p = sim->aircraft().find(pid);
    CHECK(p->act == SuitAct::Charge);
    airSuitPilot(*sim, pilot2, 20, true);
    CHECK(sim->aircraft().shotsFired() == b2 + 1);
    airSuitPilot(*sim, pilot2, 10, false);
    airSuitPilot(*sim, pilot2, 10, true);  // let go part way through a charge: it is dropped
    airSuitPilot(*sim, pilot2, 3, false);
    CHECK(sim->aircraft().shotsFired() == b2 + 1);
}
