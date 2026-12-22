#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include "TestPlants.h"

#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define B17_REQUIRE(...)                                   \
    do {                                                   \
        const bool b17Ok = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(b17Ok, #__VA_ARGS__);                \
        if (!b17Ok) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

// Batch 17 (sneed 2026-12-02): the remnant borer (RimWorld's termite: a thump cannon that smashes walls), the remnant
// breacher (the tunneler: huge power claws, very tough), projectile models for every gun, seven new buildings.
namespace {

std::shared_ptr<const DefDatabase> b17Defs() {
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

std::unique_ptr<Sim> b17Sim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 96;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, b17Defs()));
}

// Lets `mech` (on faction 2) attack, with its race weapon in hand as SpawnThing gives it, and returns whether `prey`
// (held still) is hurt within `steps`.
bool b17Attacks(Sim& sim, Entity mech, Entity prey, int steps, int* blastsOut) {
    entt::registry& reg = sim.things().registry();
    (void)reg.get_or_emplace<Colonist>(prey);
    std::string error;
    if (!sim.fighters().setFaction(mech, 2, error)) {
        return false;
    }
    sim.fighters().enlist(mech, "test: a remnant attacking").advances = true;
    const std::string weapon = sim.defs().get(reg.get<Thing>(mech).def).text("race.weapon");
    if (!weapon.empty()) {
        sim.combat().equip(mech, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    int blasts = 0;
    for (int i = 0; i < steps; ++i) {
        reg.emplace_or_replace<Stunned>(prey, Stunned{5});
        sim.step();
        for (const Event& e : sim.events()) {
            blasts += e.type == EventType::Explosion ? 1 : 0;
        }
        HealthReport report;
        if (sim.healthReport(prey, report) && !report.injuries.empty()) {
            if (blastsOut != nullptr) {
                *blastsOut = blasts;
            }
            return true;
        }
    }
    if (blastsOut != nullptr) {
        *blastsOut = blasts;
    }
    return false;
}

}  // namespace

TEST_CASE("batch 17: the borer, the breacher, the thump cannon and the buildings are there and wired") {
    const DefDatabase& db = *b17Defs();
    const Def* borer = db.find("Things", "Mech_Termite");
    B17_REQUIRE(borer != nullptr);
    CHECK(borer->text("label") == "remnant borer");
    CHECK(borer->text("race.weapon") == "Gun_ThumpCannon");
    CHECK(borer->number("race.combatPower") == doctest::Approx(110.0));
    CHECK(borer->number("race.baseHealthScale") == doctest::Approx(2.16));
    const Def* breacher = db.find("Things", "Mech_Tunneler");
    B17_REQUIRE(breacher != nullptr);
    CHECK(breacher->text("label") == "remnant breacher");
    CHECK(breacher->text("race.weapon").empty());
    CHECK(breacher->number("race.combatPower") == doctest::Approx(250.0));
    CHECK(breacher->number("naturalMitigation.sharp") == doctest::Approx(80.0));
    const Def* cannon = db.find("Things", "Gun_ThumpCannon");
    B17_REQUIRE(cannon != nullptr);
    CHECK(cannon->flag("mechOnly"));
    const Def* shell = db.find("Projectiles", "Bullet_Thump");
    B17_REQUIRE(shell != nullptr);
    CHECK(shell->text("explosion.damageDef") == "Thump");
    CHECK(shell->number("explosion.radius") == doctest::Approx(1.1));
    const Def* thump = db.find("DamageTypes", "Thump");
    B17_REQUIRE(thump != nullptr);
    CHECK(thump->number("explosion.buildingFactor") * thump->number("explosion.impassableFactor") == doctest::Approx(15.0));
    for (const char* name : {"Grave", "MechGestator", "SubcoreEncoder", "BandNode", "ToxifierGenerator", "WastepackAtomizer", "SleepAccelerator"}) {
        const Def* building = db.find("Things", name);
        CHECK_MESSAGE(building != nullptr, name);
        if (building != nullptr) {
            CHECK_MESSAGE(!building->text("visual.mesh").empty(), name);
        }
    }
}

TEST_CASE("batch 17: every gun's shot is drawn as a model, and bullets don't stick where they land") {
    const DefDatabase& db = *b17Defs();
    int guns = 0;
    for (const DefId id : db.idsOfKind("Things")) {
        const Def& gun = db.get(id);
        const std::string projectile = gun.text("verbs.0.defaultProjectile");
        if (gun.defName().rfind("Gun_", 0) != 0 || projectile.empty()) {
            continue;
        }
        const Def* shot = db.find("Projectiles", projectile);
        CHECK_MESSAGE(shot != nullptr, gun.defName());
        if (shot == nullptr) {
            continue;
        }
        ++guns;
        if (shot->text("visual.trail") == "flame" || shot->flag("visual.payload")) {
            continue;  // the mini-flameblaster's burst is drawn as fire; a magnet fling as the thing flung
        }
        CHECK_MESSAGE(!shot->text("visual.mesh").empty(), std::string(gun.defName() + " fires " + projectile + " with no model"));
        // An arrow or pila stays stuck where it lands; a bullet, bolt or slug doesn't.
        if (projectile.rfind("Bullet_", 0) == 0 && !shot->has("explosion")) {
            CHECK_MESSAGE(!shot->flag("visual.stick", true), projectile);
            CHECK_MESSAGE(shot->number("visual.length") > 0.2, projectile);
        }
    }
    CHECK(guns >= 30);
    // The charge lance's shot is now its bolt in flight, not an instant beam.
    CHECK_FALSE(db.find("Things", "Gun_ChargeLance")->has("visual.beam"));
}

TEST_CASE("batch 17: thump does 30x to a wall, as much as a bomb's 8x scaled") {
    auto sim = b17Sim(41);
    entt::registry& reg = sim->things().registry();
    const Entity a = sim->things().spawn("Wall", CellPos{20, 20, 0});
    const Entity b = sim->things().spawn("Wall", CellPos{60, 20, 0});
    B17_REQUIRE(a != kNoEntity);
    B17_REQUIRE(b != kNoEntity);
    B17_REQUIRE(reg.all_of<HitPoints>(a));
    const int full = reg.get<HitPoints>(a).current;
    ExplodeCommand thump;
    thump.x = 21.6f;
    thump.y = 20.5f;
    thump.radius = 1.1f;
    thump.damage = 1.0f;
    thump.damageType = "Thump";
    thump.penetration = 0.13f;
    ExplodeCommand bomb = thump;
    bomb.x = 61.6f;
    bomb.damageType = "Bomb";
    sim->submit(thump);
    sim->submit(bomb);
    sim->step();
    const int thumpLoss = full - (reg.valid(a) ? reg.get<HitPoints>(a).current : 0);
    const int bombLoss = full - (reg.valid(b) ? reg.get<HitPoints>(b).current : 0);
    CHECK(thumpLoss > 0);
    CHECK(bombLoss > 0);
    CHECK(thumpLoss > bombLoss * 3);  // 7.5 x 2 x 2 = 30 against the bomb's 2 x 2 x 2 = 8
}

TEST_CASE("batch 17: the remnant borer shells a person with its thump cannon") {
    auto sim = b17Sim(43);
    const Entity prey = sim->things().spawn("Human", CellPos{40, 40, 0});
    const Entity borer = sim->things().spawn("Mech_Termite", CellPos{58, 40, 0});
    B17_REQUIRE(prey != kNoEntity);
    B17_REQUIRE(borer != kNoEntity);
    int blasts = 0;
    CHECK(b17Attacks(*sim, borer, prey, 2400, &blasts));
    CHECK(blasts > 0);  // its shells burst; the head-butt alone wouldn't explode
}

TEST_CASE("batch 17: the remnant breacher walks up and claws a person") {
    auto sim = b17Sim(47);
    const Entity prey = sim->things().spawn("Human", CellPos{40, 40, 0});
    const Entity breacher = sim->things().spawn("Mech_Tunneler", CellPos{52, 40, 0});
    B17_REQUIRE(prey != kNoEntity);
    B17_REQUIRE(breacher != kNoEntity);
    CHECK(b17Attacks(*sim, breacher, prey, 2400, nullptr));
}
