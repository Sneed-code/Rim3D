// Guard robots and gun drones (sneed 2026-12-22, docs/design/robots.md): they hold their post, shoot what comes, fly as
// multirotors do (leaning to push, drifting, sinking when hurt), are shot back at, and go down in different ways.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Save.h"
#include "ColonySim/Map.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Solids.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> robotDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> robotSim() { return std::make_unique<Sim>(SimSettings{7, 128, 0, 0, true}, robotDefs()); }

uint32_t robotSpawn(Sim& sim, const char* def, float x, float y, uint32_t faction = 1) {
    AircraftCommand c;
    c.action = AircraftAction::Spawn;
    c.def = def;
    c.x = x;
    c.y = y;
    c.faction = faction;
    sim.submit(c);
    sim.step();
    return sim.aircraft().all().empty() ? 0U : sim.aircraft().all().back().id;
}

Entity robotFoe(Sim& sim, int x, int y, const char* gun, FactionId side = 2) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    std::string error;
    if (gun != nullptr) {
        sim.combat().equip(pawn, sim.things().spawn(gun, CellPos{x, y, 0}), &error);
    }
    sim.fighters().setFaction(pawn, side, error);
    return pawn;
}

const char* const kRobotMachines[] = {"Robot_Picket", "Robot_Akrite", "Drone_Magpie", "Drone_Buzzard", "Drone_Halcyon", "Robot_Warden"};

}  // namespace

TEST_CASE("robots: every machine's def is whole, and they are never ridden") {
    auto sim = robotSim();
    for (const char* name : kRobotMachines) {
        CAPTURE(name);
        const AircraftSpec* s = sim->aircraft().spec(robotDefs()->idOf("Things", name));
        CHECK(s != nullptr);
        if (!(s != nullptr)) {
            return;
        }
        CHECK(s->robot);
        CHECK(s->ground != s->rotor);
        CHECK(s->gun.valid());
        CHECK(s->muzzles.size() >= 3);
        CHECK(s->hitBound > 0.2f);
        CHECK(!s->rideable);
        CHECK(s->crashBlastType.valid());
    }
}

TEST_CASE("robots: each one shoots an enemy that comes near its post, and leaves its own side alone") {
    for (const char* name : kRobotMachines) {
        CAPTURE(name);
        auto sim = robotSim();
        const uint32_t id = robotSpawn(*sim, name, 40.0f, 60.0f);
        const Entity friendly = robotFoe(*sim, 46, 66, nullptr, kPlayerFaction);
        for (int i = 0; i < 300; ++i) {
            sim->step();
        }
        const Aircraft* a = sim->aircraft().find(id);
        CHECK(a != nullptr);
        if (!(a != nullptr)) {
            return;
        }
        CHECK(a->shotsFired == 0);
        CHECK(a->target == kNoEntity);
        const Entity foe = robotFoe(*sim, 62, 60, nullptr);
        for (int i = 0; i < 3000 && !sim->health().incapacitated(foe); ++i) {  // 100 s: a runner can take a while to drop
            Position& at = sim->things().registry().get<Position>(foe);
            if (std::hypot(at.x - 40.0f, at.y - 60.0f) > 35.0f) {
                at = Position{62.5f, 60.5f, 0};  // it got away and hid: send it back in
            }
            sim->step();
        }
        a = sim->aircraft().find(id);
        CHECK(a != nullptr);
        if (!(a != nullptr)) {
            return;
        }
        CHECK(a->shotsFired > 0);
        CHECK(sim->health().incapacitated(foe));
        CHECK(!sim->health().incapacitated(friendly));
    }
}

TEST_CASE("robots: a drone sits by its post, takes off for an enemy and comes home to land") {
    auto sim = robotSim();
    const uint32_t id = robotSpawn(*sim, "Drone_Magpie", 50.0f, 50.0f);
    for (int i = 0; i < 90; ++i) {
        sim->step();
    }
    CHECK(sim->aircraft().find(id) != nullptr);
    if (!(sim->aircraft().find(id) != nullptr)) {
        return;
    }
    CHECK(sim->aircraft().find(id)->phase == AircraftPhase::Parked);
    const Entity foe = robotFoe(*sim, 70, 58, nullptr);
    float highest = 0.0f;
    float lean = 0.0f;
    for (int i = 0; i < 2400; ++i) {
        sim->step();
        const Aircraft* a = sim->aircraft().find(id);
        CHECK(a != nullptr);
        if (!(a != nullptr)) {
            return;
        }
        highest = std::max(highest, a->z - sim->map().heightAt(a->x, a->y));
        lean = std::max(lean, std::max(std::fabs(a->pitch), std::fabs(a->roll)));
    }
    CHECK(sim->health().incapacitated(foe));
    CHECK(highest > 3.0f);
    CHECK(lean > 10.0f);
    const Aircraft* a = sim->aircraft().find(id);
    CHECK(a->phase == AircraftPhase::Parked);
    CHECK(std::hypot(a->x - 50.0f, a->y - 50.0f) < 1.5f);
}

TEST_CASE("robots: a drone leans the way it speeds up, drifts wide of a turn and never jumps") {
    auto sim = robotSim();
    const uint32_t id = robotSpawn(*sim, "Drone_Halcyon", 60.0f, 60.0f);
    AircraftCommand c;
    c.action = AircraftAction::Patrol;
    c.id = id;
    c.x = 60.0f;
    c.y = 60.0f;
    sim->submit(c);
    float drift = 0.0f;
    int leansIn = 0;
    int leans = 0;
    Aircraft last;
    bool flown = false;
    for (int i = 0; i < 1800; ++i) {
        sim->step();
        const Aircraft* a = sim->aircraft().find(id);
        CHECK(a != nullptr);
        if (!(a != nullptr)) {
            return;
        }
        if (a->phase != AircraftPhase::Flying) {
            flown = false;
            continue;
        }
        if (flown) {
            CHECK(std::hypot(a->x - last.x, a->y - last.y) < 1.2f);
            CHECK(std::fabs(a->roll - last.roll) < 9.0f);
            CHECK(std::fabs(a->pitch - last.pitch) < 9.0f);
            // Left lean (roll below zero) goes with a push to the left.
            const float ax = (a->vx - last.vx) * 30.0f;
            const float ay = (a->vy - last.vy) * 30.0f;
            const float left = -ax * std::sin(a->yaw) + ay * std::cos(a->yaw);
            if (std::fabs(left) > 1.5f) {
                ++leans;
                leansIn += (left > 0.0f) == (a->roll < 0.0f) ? 1 : 0;
            }
            const float way = std::atan2(a->vy, a->vx);
            if (std::hypot(a->vx, a->vy) > 4.0f) {
                drift = std::max(drift, std::fabs(std::remainder(way - a->yaw, 6.2831853f)));
            }
        }
        last = *a;
        flown = true;
    }
    CHECK(leans > 50);
    CHECK(leansIn > leans * 9 / 10);
    CHECK(drift > 0.1f);  // it slides: the nose and the way it goes are not the same
}

TEST_CASE("robots: a raider with a gun shoots a robot, and enough of it makes a wreck") {
    auto sim = robotSim();
    const uint32_t id = robotSpawn(*sim, "Robot_Picket", 60.0f, 60.0f);
    for (int i = 0; i < 4; ++i) {
        robotFoe(*sim, 74, 52 + i * 5, "Gun_AssaultRifle");
    }
    const float full = sim->aircraft().spec(robotDefs()->idOf("Things", "Robot_Picket"))->maxHp;
    float least = full;
    for (int i = 0; i < 1500; ++i) {
        sim->step();
        if (const Aircraft* a = sim->aircraft().find(id)) {
            least = std::min(least, a->hp);
        }
    }
    CHECK(least < full);
    sim->aircraft().damage(id, 1.0e5f, kNoEntity);
    CHECK(sim->aircraft().find(id) != nullptr);
    if (!(sim->aircraft().find(id) != nullptr)) {
        return;
    }
    CHECK(sim->aircraft().find(id)->phase == AircraftPhase::Wreck);
}

TEST_CASE("robots: people of an allied faction leave the colony's robots alone, and the robots them") {
    auto sim = robotSim();
    std::string error;
    sim->trade().adjustGoodwill("FrayCompact", 95.0f - sim->trade().goodwill("FrayCompact"), error);
    const FactionId friends = sim->raids().factionId("FrayCompact");
    const uint32_t id = robotSpawn(*sim, "Robot_Picket", 60.0f, 60.0f);
    std::vector<Entity> people;
    for (int i = 0; i < 4; ++i) {
        people.push_back(robotFoe(*sim, 74, 52 + i * 5, "Gun_AssaultRifle", friends));
    }
    for (int i = 0; i < 600; ++i) {
        sim->step();
    }
    CHECK(sim->fighters().alliedWithPlayer(friends));
    const Aircraft* a = sim->aircraft().find(id);
    CHECK(a != nullptr);
    if (a != nullptr) {
        CHECK(a->hp == doctest::Approx(sim->aircraft().spec(a->def)->maxHp));
    }
    for (const Entity pawn : people) {
        CHECK_FALSE(sim->health().incapacitated(pawn));
    }
}

TEST_CASE("robots: shot-down drones fall in different ways and end as wrecks on the ground") {
    auto sim = robotSim();
    bool seen[3] = {false, false, false};
    for (int n = 0; n < 14; ++n) {
        const uint32_t id = robotSpawn(*sim, "Drone_Buzzard", 40.0f + 3.0f * static_cast<float>(n), 60.0f);
        AircraftCommand c;
        c.action = AircraftAction::Patrol;
        c.id = id;
        c.x = 64.0f;
        c.y = 64.0f;
        sim->submit(c);
        for (int i = 0; i < 420; ++i) {
            sim->step();
        }
        sim->aircraft().damage(id, 1.0e5f, kNoEntity);
        const Aircraft* a = sim->aircraft().find(id);
        CHECK(a != nullptr);
        if (!(a != nullptr)) {
            return;
        }
        CHECK(a->phase == AircraftPhase::Crashing);
        seen[a->run] = true;
        for (int i = 0; i < 600 && a->phase == AircraftPhase::Crashing; ++i) {
            sim->step();
            a = sim->aircraft().find(id);
        }
        CHECK(a->phase == AircraftPhase::Wreck);
        for (int i = 0; i < 60; ++i) {
            sim->step();
        }
        a = sim->aircraft().find(id);
        CHECK(a != nullptr);
        if (!(a != nullptr)) {
            return;
        }
        CHECK(std::hypot(a->vx, a->vy) < 0.01f);
        sim->aircraft().remove(id);
    }
    CHECK(seen[0]);
    CHECK(seen[1]);
    CHECK(seen[2]);
}

TEST_CASE("robots: a ground robot goes to a new post round a wall and turns to face its way") {
    auto sim = robotSim();
    const uint32_t id = robotSpawn(*sim, "Robot_Akrite", 40.0f, 60.0f);
    for (int y = 55; y <= 63; ++y) {
        sim->things().spawn("Wall", CellPos{48, y, 0});
    }
    AircraftCommand c;
    c.action = AircraftAction::Guard;
    c.id = id;
    c.x = 58.0f;
    c.y = 60.0f;
    c.yaw = 1.5f;
    sim->submit(c);
    for (int i = 0; i < 1500; ++i) {
        sim->step();
    }
    const Aircraft* a = sim->aircraft().find(id);
    CHECK(a != nullptr);
    if (!(a != nullptr)) {
        return;
    }
    CHECK(std::hypot(a->x - 58.0f, a->y - 60.0f) < 1.5f);
    CHECK(std::fabs(a->yaw - 1.5f) < 0.1f);
}

TEST_CASE("robots: standing machines are solid by their measured shape, flying ones are not") {
    auto sim = robotSim();
    const uint32_t id = robotSpawn(*sim, "Robot_Picket", 60.0f, 60.0f);
    const uint32_t drone = robotSpawn(*sim, "Drone_Buzzard", 40.0f, 40.0f);
    sim->step();
    const SolidLayer& solids = sim->map().solids();
    CHECK(solids.hits(60.0f, 60.0f, 0.2f, 0));          // in its hull
    CHECK(solids.hits(60.7f, 60.0f, 0.2f, 0));          // its nose, 0.8 m ahead of the middle
    CHECK_FALSE(solids.hits(60.0f, 60.9f, 0.2f, 0));    // beside it, half a metre of hull and the body's own radius
    CHECK(solids.hits(40.0f, 40.0f, 0.2f, 0));
    sim->aircraft().remove(id);
    sim->step();
    CHECK_FALSE(solids.hits(60.0f, 60.0f, 0.2f, 0));
    CHECK(sim->aircraft().find(drone) != nullptr);
    robotFoe(*sim, 60, 40, "Gun_AssaultRifle");
    for (int i = 0; i < 300; ++i) {
        sim->step();
    }
    CHECK_FALSE(solids.hits(40.0f, 40.0f, 0.2f, 0));    // it took off
}

TEST_CASE("robots: a saved fight plays on the same") {
    auto sim = robotSim();
    for (int i = 0; i < 3; ++i) {
        robotSpawn(*sim, kRobotMachines[i + 1], 40.0f + 4.0f * static_cast<float>(i), 60.0f);
        robotFoe(*sim, 64, 50 + i * 8, "Gun_AssaultRifle");
    }
    for (int i = 0; i < 203; ++i) {
        sim->step();
    }
    SaveLoadResult loaded = loadSim(saveSim(*sim), robotDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    if (!(loaded.sim != nullptr)) {
        return;
    }
    for (int i = 0; i < 300; ++i) {
        sim->step();
        loaded.sim->step();
    }
    CHECK(sim->stateHash() == loaded.sim->stateHash());
}

TEST_CASE("robots: a hundred on guard cost next to nothing") {
    auto sim = robotSim();
    for (int i = 0; i < 100; ++i) {
        robotSpawn(*sim, kRobotMachines[i % 5], 20.0f + 4.0f * static_cast<float>(i % 20), 30.0f + 5.0f * static_cast<float>(i / 20));
    }
    const auto run = [&](int steps) {
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < steps; ++i) {
            sim->aircraft().step(sim->time().steps + i);
        }
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / steps;
    };
    run(60);
    const double idle = run(300);
    MESSAGE("100 robots on guard: " << idle << " ms a step");
    CHECK(idle < 2.0);
}

TEST_CASE("robots: guns set wide apart meet at the target") {
    // The warden's stand 0.43 m each side of its middle: fired straight ahead they would pass a person on both sides.
    int steps = 0;
    for (const uint64_t seed : {1, 2, 4, 6}) {
        Sim sim(SimSettings{seed, 128, 0, 0, true}, robotDefs());
        robotSpawn(sim, "Robot_Warden", 40.0f, 60.0f);
        const Entity foe = robotFoe(sim, 62, 60, nullptr);
        for (int i = 0; i < 1200 && !sim.health().incapacitated(foe); ++i) {
            sim.step();
            ++steps;
        }
    }
    MESSAGE("four people at 22 m dropped in " << steps << " steps");
    CHECK(steps < 1500);
}
