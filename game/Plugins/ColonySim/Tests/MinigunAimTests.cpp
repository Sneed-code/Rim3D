#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/MechWarfare.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <memory>
#include <string>
#include <vector>

using namespace colony;

// sneed 2026-12-10: "minigun dosen't aim acucaretly at all. make it so it fires its spray at the 0 ... im not even hitting
// this robot!". The player's minigun, aimed at a remnant sentinel's chest, puts its burst on it at close range and most of
// it at middle range: no climbing kick off the crosshair, a tight cone round it.

namespace {

std::shared_ptr<const DefDatabase> minigunDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return db;
    }();
    return defs;
}

struct MinigunBurst {
    int shots = 0;
    int hits = 0;
};

MinigunBurst minigunBurstAt(float metres) {
    SimSettings settings;
    settings.seed = 9;
    settings.mapSize = 64;
    settings.flatMap = true;
    Sim sim(settings, minigunDefs());
    for (int x = 2; x < 62; ++x) {
        for (int y = 2; y < 62; ++y) {
            sim.plants().remove(CellPos{x, y, 0});
        }
    }
    const Entity me = sim.things().spawn("Human", CellPos{10, 30, 0});
    sim.things().registry().emplace<Colonist>(me);
    sim.jobs().addWorker(me);
    sim.submit(ControlPawnCommand{me});
    sim.combat().equip(me, sim.things().make(sim.defs().idOf("Things", "Gun_Minigun")));
    const Entity mech = sim.things().spawn("Mech_Legionary", CellPos{10 + static_cast<int>(metres), 30, 0});
    sim.step();
    // Its broadshield dome down for the whole burst (MechWarfare.h): this is about where the bullets go, not the dome.
    if (EnergyShield* dome = sim.things().registry().try_get<EnergyShield>(mech)) {
        dome->hp = 0.0f;
        dome->downLeft = 1 << 28;
    }
    MinigunBurst burst;
    for (int step = 0; step < 400 && burst.shots < 25; ++step) {
        float x = 0.0f;
        float y = 0.0f;
        float z = 0.0f;
        if (!sim.combat().aimPoint(mech, x, y, z) || sim.health().incapacitated(mech)) {
            break;
        }
        ShootCommand shot{me, kNoEntity, x, y, z, true};
        sim.submit(shot);
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::ShotFired && e.thing == me) {
                ++burst.shots;
            }
            if (e.type == EventType::ProjectileHit && e.target == mech &&
                (e.hit == ProjectileHitKind::Pawn || e.hit == ProjectileHitKind::Armor)) {
                ++burst.hits;
            }
        }
    }
    for (int step = 0; step < 30; ++step) {  // the last bullets land
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::ProjectileHit && e.target == mech &&
                (e.hit == ProjectileHitKind::Pawn || e.hit == ProjectileHitKind::Armor)) {
                ++burst.hits;
            }
        }
    }
    return burst;
}

}  // namespace

TEST_CASE("Minigun: the player's burst lands on a remnant sentinel aimed at, close and at middle range") {
    const MinigunBurst close = minigunBurstAt(4.0f);
    MESSAGE("4 m: " << close.hits << " of " << close.shots);
    CHECK(close.shots >= 10);
    CHECK(close.hits >= close.shots * 9 / 10);
    const MinigunBurst middle = minigunBurstAt(15.0f);
    MESSAGE("15 m: " << middle.hits << " of " << middle.shots);
    CHECK(middle.shots >= 10);
    CHECK(middle.hits >= middle.shots * 6 / 10);
}
