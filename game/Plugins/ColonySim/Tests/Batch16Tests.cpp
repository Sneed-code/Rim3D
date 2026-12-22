#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Health.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include "TestPlants.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define B16_REQUIRE(...)                                   \
    do {                                                   \
        const bool b16Ok = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                \
        CHECK(b16Ok);                                      \
        if (!b16Ok) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

// Batch 16 (sneed 2026-12-01): the tech shotgun (hold to charge 1.2 s, one charged spray of slugs, then a cooldown), the
// remnant scorcher (four legs, a mini-flameblaster) and the hunter-killer drone (flies, dives in and blows up).
namespace {

std::shared_ptr<const DefDatabase> b16Defs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> b16Sim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 96;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, b16Defs()));
}

Entity b16Pawn(Sim& sim, int x, int y, const char* gun) {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    if (pawn != kNoEntity && gun != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", gun)));
    }
    return pawn;
}

struct B16Spray {
    int pellets = 0;
    float damageFactor = 0.0f;
    float widest = 0.0f;  // the widest pellet's angle off the middle of the spray, as a slope
};

// Fires the pawn's gun at (tx, ty) with the trigger held `charge` seconds and measures the slugs that come out.
B16Spray b16Fire(Sim& sim, Entity pawn, float tx, float ty, float charge) {
    ShootCommand c{pawn, kNoEntity, tx, ty, 1.0f, true};
    c.charge = charge;
    sim.submit(c);
    B16Spray out;
    for (int i = 0; i < 10 && out.pellets == 0; ++i) {
        sim.step();
        std::vector<Entity> shots;
        for (const Entity e : sim.things().registry().view<Projectile>()) {
            shots.push_back(e);
        }
        if (shots.empty()) {
            continue;
        }
        float mx = 0.0f, my = 0.0f, mz = 0.0f;
        for (const Entity e : shots) {
            const Projectile& p = sim.things().registry().get<Projectile>(e);
            const float n = std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz);
            mx += p.vx / n;
            my += p.vy / n;
            mz += p.vz / n;
            out.damageFactor = p.damageFactor;
        }
        const float mn = std::sqrt(mx * mx + my * my + mz * mz);
        for (const Entity e : shots) {
            const Projectile& p = sim.things().registry().get<Projectile>(e);
            const float n = std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz);
            const float dot = (p.vx * mx + p.vy * my + p.vz * mz) / (n * mn);
            out.widest = std::max(out.widest, std::tan(std::acos(std::min(1.0f, dot))));
        }
        out.pellets = static_cast<int>(shots.size());
        for (const Entity e : shots) {
            sim.things().registry().destroy(e);
        }
    }
    return out;
}

}  // namespace

TEST_CASE("batch 16: the new defs are there and wired") {
    const DefDatabase& db = *b16Defs();
    const Def* shotgun = db.find("Things", "Gun_TechShotgun");
    B16_REQUIRE(shotgun != nullptr);
    CHECK(shotgun->number("charge.maxSeconds") == doctest::Approx(1.2));
    CHECK(shotgun->number("charge.forceSeconds") == doctest::Approx(0.0));  // a full charge is held, never fired for you
    CHECK(shotgun->flag("keepBurst"));
    CHECK(db.find("Projectiles", "Bullet_TechShotgun")->integer("projectile.pellets") == 12);
    const Def* scorcher = db.find("Things", "Mech_Scorcher");
    B16_REQUIRE(scorcher != nullptr);
    CHECK(scorcher->text("race.weapon") == "Gun_MiniFlameblaster");
    CHECK(scorcher->text("label") == "remnant scorcher");
    const Def* drone = db.find("Things", "Mech_HunterDrone");
    B16_REQUIRE(drone != nullptr);
    CHECK(drone->number("flight.height") > 1.0);
    CHECK(drone->flag("suicide.onDeath"));
    CHECK(drone->number("explosion.radius") == doctest::Approx(3.9));
}

TEST_CASE("batch 16: a charged tech shotgun hits 2x as hard in a cone half as wide") {
    auto sim = b16Sim(11);
    const Entity hero = b16Pawn(*sim, 20, 40, "Gun_TechShotgun");
    B16_REQUIRE(hero != kNoEntity);
    const DefId gun = sim->defs().idOf("Things", "Gun_TechShotgun");
    CHECK(sim->combat().chargeFactorFor(gun, 0.6f) == doctest::Approx(1.5f));
    CHECK(sim->combat().chargeFactorFor(gun, 1.2f) == doctest::Approx(2.0f));
    CHECK(sim->combat().chargeFactorFor(gun, 9.0f) == doctest::Approx(2.0f));  // held past full: no more

    const B16Spray tap = b16Fire(*sim, hero, 40.5f, 40.5f, 0.0f);
    CHECK(tap.pellets == 12);
    // One shot, then the cooldown: it won't fire again straight away.
    CHECK(sim->combat().shotReadyIn(hero) > 0);
    sim->stepMany(200);
    const B16Spray full = b16Fire(*sim, hero, 40.5f, 40.5f, 1.2f);
    CHECK(full.pellets == 12);
    B16_REQUIRE(tap.damageFactor > 0.0f);
    CHECK(full.damageFactor == doctest::Approx(2.0f * tap.damageFactor));  // sneed 2026-12-02: a full charge is twice a regular shot
    // The charged cone is half the tap's (pelletSlope 0.16 x 0.5, sneed 2026-12-02: a bit wider than 0.13); the widest
    // pellet shows it.
    CHECK(tap.widest > 0.085f);
    CHECK(tap.widest <= 0.161f);
    CHECK(full.widest < 0.0805f);
    CHECK(full.widest < tap.widest);
}

TEST_CASE("batch 16: the hunter-killer drone flies at its target, arms, and blows up its target") {
    auto sim = b16Sim(21);
    entt::registry& reg = sim->things().registry();
    const Entity target = sim->things().spawn("Human", CellPos{40, 40, 0});
    const Entity drone = sim->things().spawn("Mech_HunterDrone", CellPos{60, 40, 0});
    B16_REQUIRE(target != kNoEntity);
    B16_REQUIRE(drone != kNoEntity);
    (void)reg.get_or_emplace<Colonist>(target);
    std::string error;
    B16_REQUIRE(sim->fighters().setFaction(drone, 2, error));
    sim->fighters().enlist(drone, "test: a drone hunting").advances = true;
    bool armed = false;
    bool savedArmed = false;
    bool blast = false;
    for (int i = 0; i < 900 && !blast; ++i) {
        reg.emplace_or_replace<Stunned>(target, Stunned{5});
        sim->step();
        for (const Event& e : sim->events()) {
            blast = blast || e.type == EventType::Explosion;
        }
        const Suicide* s = reg.valid(drone) ? reg.try_get<Suicide>(drone) : nullptr;
        if (s != nullptr && !s->fired) {
            armed = true;
            if (!savedArmed) {
                savedArmed = true;  // a save in the middle of the fuse goes off at the same step
                SaveLoadResult loaded = loadSim(saveSim(*sim), b16Defs());
                B16_REQUIRE(loaded.sim != nullptr);
                CHECK(loaded.sim->stateHash() == sim->stateHash());
                sim->stepMany(30);
                loaded.sim->stepMany(30);
                CHECK(loaded.sim->stateHash() == sim->stateHash());
                blast = true;
            }
        }
    }
    CHECK(armed);
    CHECK(blast);
    // The drone is gone up with its charge, and the people beside it are hurt.
    const Health* life = reg.valid(drone) ? reg.try_get<Health>(drone) : nullptr;
    CHECK((life == nullptr || life->dead));
    HealthReport report;
    B16_REQUIRE(sim->healthReport(target, report));
    CHECK((sim->health().incapacitated(target) || !report.injuries.empty()));
}

TEST_CASE("batch 16: a drone shot down still goes off where it falls") {
    auto sim = b16Sim(23);
    entt::registry& reg = sim->things().registry();
    const Entity drone = sim->things().spawn("Mech_HunterDrone", CellPos{30, 30, 0});
    const Entity near = sim->things().spawn("Human", CellPos{31, 30, 0});
    B16_REQUIRE(drone != kNoEntity);
    B16_REQUIRE(near != kNoEntity);
    // A blast (a grenade, say) inside a step kills it; its own charge goes off from that.
    ExplodeCommand boom;
    boom.x = 30.5f;
    boom.y = 30.5f;
    boom.radius = 3.0f;
    boom.damage = 200.0f;
    boom.damageType = "Bomb";
    sim->submit(boom);
    int blasts = 0;
    for (int i = 0; i < 3; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            blasts += e.type == EventType::Explosion ? 1 : 0;
        }
    }
    CHECK(blasts == 2);  // the grenade, then the drone's charge once (not again when its death is seen)
    const Suicide* s = reg.try_get<Suicide>(drone);
    B16_REQUIRE(s != nullptr);
    CHECK(s->fired);
    HealthReport report;
    B16_REQUIRE(sim->healthReport(near, report));
    CHECK((sim->health().incapacitated(near) || !report.injuries.empty()));
}

TEST_CASE("batch 16: the remnant scorcher walks up and sets people alight") {
    auto sim = b16Sim(31);
    entt::registry& reg = sim->things().registry();
    const Entity prey = sim->things().spawn("Human", CellPos{40, 40, 0});
    const Entity scorcher = sim->things().spawn("Mech_Scorcher", CellPos{55, 40, 0});
    B16_REQUIRE(prey != kNoEntity);
    B16_REQUIRE(scorcher != kNoEntity);
    (void)reg.get_or_emplace<Colonist>(prey);
    std::string error;
    B16_REQUIRE(sim->fighters().setFaction(scorcher, 2, error));
    sim->fighters().enlist(scorcher, "test: a scorcher attacking").advances = true;
    sim->combat().equip(scorcher, sim->things().make(sim->defs().idOf("Things", "Gun_MiniFlameblaster")));  // as SpawnThing does
    const Gear* gear = reg.try_get<Gear>(scorcher);
    B16_REQUIRE(gear != nullptr);
    B16_REQUIRE(gear->weapon != kNoEntity);
    CHECK(reg.get<Thing>(gear->weapon).def == sim->defs().idOf("Things", "Gun_MiniFlameblaster"));
    bool alight = false;
    for (int i = 0; i < 1500 && !alight; ++i) {
        reg.emplace_or_replace<Stunned>(prey, Stunned{5});
        sim->step();
        alight = reg.all_of<Burning>(prey);
    }
    CHECK(alight);
}
