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

#define MTR_REQUIRE(...)                                   \
    do {                                                   \
        const bool mtrOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(mtrOk, #__VA_ARGS__);                \
        if (!mtrOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

// Three new Remnant machines from sneed's concept art (2026-12-10): the remnant juggernaut (ours: a clawed super-heavy on
// the centurion's frame with the tunneler's claws, and a leap), the remnant sentinel (RimWorld's legionary, needle
// launcher) and the remnant bastion (the centurion, charge blaster turret).
namespace {

std::shared_ptr<const DefDatabase> mtrDefs() {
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

std::unique_ptr<Sim> mtrSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 96;
    settings.flatMap = true;
    return withoutPlants(std::make_unique<Sim>(settings, mtrDefs()));
}

// Lets `mech` (on faction 2) attack, with its race weapon in hand as SpawnThing gives it, and returns whether `prey`
// (held still) is hurt within `steps`.
bool mtrAttacks(Sim& sim, Entity mech, Entity prey, int steps, int* blastsOut) {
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

TEST_CASE("remnant trio: juggernaut, sentinel and bastion are there with RimWorld's numbers") {
    const DefDatabase& db = *mtrDefs();
    const Def* jug = db.find("Things", "Mech_Juggernaut");
    MTR_REQUIRE(jug != nullptr);
    CHECK(jug->text("label") == "remnant juggernaut");
    CHECK(jug->text("race.weapon").empty());
    CHECK(jug->number("race.baseHealthScale") == doctest::Approx(3.0));
    CHECK(jug->number("tools.0.power") == doctest::Approx(22.0));
    CHECK(jug->has("pounce"));
    const Def* sentinel = db.find("Things", "Mech_Legionary");
    MTR_REQUIRE(sentinel != nullptr);
    CHECK(sentinel->text("label") == "remnant sentinel");
    CHECK(sentinel->text("race.weapon") == "Gun_NeedleLauncher");
    CHECK(sentinel->number("race.combatPower") == doctest::Approx(150.0));
    CHECK(sentinel->number("stats.moveSpeed") * 30.0 == doctest::Approx(4.3));
    const Def* bastion = db.find("Things", "Mech_Centurion");
    MTR_REQUIRE(bastion != nullptr);
    CHECK(bastion->text("label") == "remnant bastion");
    CHECK(bastion->text("race.weapon") == "Gun_ChargeBlasterTurret");
    CHECK(bastion->number("naturalMitigation.sharp") == doctest::Approx(75.0));
    CHECK(bastion->number("stats.moveSpeed") * 30.0 == doctest::Approx(1.6));
    const Def* launcher = db.find("Things", "Gun_NeedleLauncher");
    MTR_REQUIRE(launcher != nullptr);
    CHECK(launcher->flag("mechOnly"));
    CHECK(launcher->number("verbs.0.range") == doctest::Approx(24.9));
    const Def* turret = db.find("Things", "Gun_ChargeBlasterTurret");
    MTR_REQUIRE(turret != nullptr);
    CHECK(turret->number("verbs.0.range") == doctest::Approx(44.9));
}

TEST_CASE("remnant trio: each one hurts a person") {
    int seed = 61;
    for (const char* name : {"Mech_Juggernaut", "Mech_Legionary", "Mech_Centurion"}) {
        auto sim = mtrSim(static_cast<uint64_t>(seed++));
        const Entity prey = sim->things().spawn("Human", CellPos{40, 40, 0});
        const Entity mech = sim->things().spawn(name, CellPos{54, 40, 0});
        MTR_REQUIRE(prey != kNoEntity);
        MTR_REQUIRE(mech != kNoEntity);
        CHECK_MESSAGE(mtrAttacks(*sim, mech, prey, 2400, nullptr), name);
    }
}
