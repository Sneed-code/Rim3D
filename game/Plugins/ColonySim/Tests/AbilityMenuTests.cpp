// The master menu of spells, moves, powers and talents (docs/design/ability-tuning.md): that every number of every one of them is in it, does
// something, and can stand at either end of its slider without harm. A new spell is in all of these tests by itself.

#include "ColonySim/Abilities.h"
#include "ColonySim/AbilityTuning.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Dread.h"
#include "ColonySim/Map.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Meteors.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> menuTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

void menuTune(Sim& sim, std::vector<AbilityTune> set) {
    AbilityTuningCommand c;
    c.set = std::move(set);
    sim.submit(std::move(c));
    sim.step();
}

// Each ability cast by somebody new at an enemy near by; it runs for a while. How many of them went off.
int menuCastAll(Sim& sim) {
    entt::registry& reg = sim.things().registry();
    int went = 0;
    for (const AbilityDef& a : std::vector<AbilityDef>(sim.abilities().abilities())) {
        CAPTURE(a.defName);
        const Entity hero = sim.things().spawn("Human", CellPos{40, 40, 0}, 1);
        (void)reg.get_or_emplace<Colonist>(hero);
        sim.submit(DraftCommand{hero, true});
        sim.combat().equip(hero, sim.things().make(sim.defs().idOf("Things", "Melee_Longsword")));
        const Entity foe = sim.things().spawn("Human", CellPos{43, 40, 0}, 1);
        sim.submit(SetFactionCommand{foe, 3});
        AbilityCommand c;
        c.pawn = hero;
        c.key = a.defName;
        c.action = AbilityAction::Grant;
        sim.submit(c);
        sim.step();
        c.action = AbilityAction::Cast;
        c.aimX = 43.5f;
        c.aimY = 40.5f;
        c.aimZ = sim.map().heightAt(43.5f, 40.5f) + 1.0f;
        sim.submit(c);
        bool cast = false;
        for (int i = 0; i < 90; ++i) {
            sim.step();
            cast = cast || sim.spells().castOf(hero) != nullptr || sim.martial().moveOf(hero) != nullptr;
        }
        went += cast ? 1 : 0;
        for (const Entity e : reg.view<Position>()) {
            const Position& at = reg.get<Position>(e);
            if (!std::isfinite(at.x + at.y)) {
                FAIL_CHECK("a thing is nowhere");
                return went;
            }
        }
        for (const Entity e : {hero, foe}) {
            if (sim.things().exists(e)) {
                sim.things().destroy(e);
            }
        }
    }
    return went;
}

}  // namespace

TEST_CASE("the master menu: every number of it reaches whoever uses it") {
    Sim sim(SimSettings{5, 64, 0, 0, true}, menuTestDefs());
    const AbilityTuning& t = sim.abilityTuning();
    std::vector<AbilityTune> all;
    for (const AbilityKnob& k : t.knobs()) {
        all.push_back(AbilityTune{k.key, k.usual < 0.5f * (k.low + k.high) ? k.high : k.low});
    }
    std::set<std::string> read;
    Def::watch(&read);
    menuTune(sim, all);
    Def::watch(nullptr);
    CHECK(t.changed().size() == t.knobs().size());
    for (const AbilityKnob& k : t.knobs()) {
        // Nobody asks for it when it changes: a readNumbers is missing in Sim::tuneAbilities, or the number does nothing and shouldn't be there.
        CAPTURE(k.key);
        CHECK(read.count(k.key) == 1);
    }
}

TEST_CASE("the master menu: no two numbers of a page have the same name") {
    const AbilityTuning t(*menuTestDefs());
    std::map<std::string, std::string> seen;
    for (const AbilityKnob& k : t.knobs()) {
        CAPTURE(k.key);
        const auto [at, fresh] = seen.emplace(k.group + "/" + k.page + "/" + k.label, k.key);
        CAPTURE(at->second);
        CHECK(fresh);
    }
}

TEST_CASE("the master menu: scream, roots, meteor and psychic powers take what was changed") {
    Sim sim(SimSettings{5, 64, 0, 0, true}, menuTestDefs());
    menuTune(sim, {{"Abilities/PsychicScream/spell.run", 20.0f}, {"Abilities/PsychicScream/range", 18.0f}, {"Abilities/EntanglingRoots/spell.life", 9.0f},
                   {"Rules/MeteorRules/crater", 6.0f}, {"Powers/Stun/range", 40.0f}});
    CHECK(sim.dread().numbers("PsychicScream")->run == doctest::Approx(20.0f));
    CHECK(sim.dread().numbers("PsychicScream")->reach == doctest::Approx(18.0f));
    CHECK(sim.roots().numbers("EntanglingRoots")->by.most == doctest::Approx(9.0f));
    CHECK(sim.meteors().rules().crater == doctest::Approx(6.0f));
    CHECK(sim.resonance().power("Stun")->range == doctest::Approx(40.0f));
    menuTune(sim, {});
    CHECK(sim.dread().numbers("PsychicScream")->run == doctest::Approx(14.0f));
    CHECK(sim.meteors().rules().crater == doctest::Approx(4.4f));
    CHECK(sim.resonance().power("Stun")->range == doctest::Approx(24.9f));
}

TEST_CASE("the master menu: every ability has a wait of its own to change, else it follows the rule for all") {
    Sim sim(SimSettings{5, 64, 0, 0, true}, menuTestDefs());
    const AbilityTuning& t = sim.abilityTuning();
    for (const AbilityDef& a : sim.abilities().abilities()) {
        CAPTURE(a.defName);
        CHECK(t.value("Abilities/" + a.defName + "/cooldown", -1.0f) == doctest::Approx(a.cooldown));
    }
    menuTune(sim, {{"Rules/AbilityRules/waitDear", 30.0f}, {"Abilities/Shockwave/cooldown", 4.0f}});
    CHECK(sim.abilities().find("Singularity")->cooldown == doctest::Approx(30.0f));
    CHECK(t.value("Abilities/Singularity/cooldown") == doctest::Approx(30.0f));
    CHECK(sim.abilities().find("Shockwave")->cooldown == doctest::Approx(4.0f));
    menuTune(sim, {});
    CHECK(sim.abilities().find("Shockwave")->cooldown == doctest::Approx(10.0f));
    CHECK(sim.abilities().find("Singularity")->cooldown == doctest::Approx(20.0f));
}

TEST_CASE("the master menu: everything at the lowest, everything at the highest, and still a game") {
    for (const bool high : {false, true}) {
        CAPTURE(high);
        Sim sim(SimSettings{5, 96, 0, 0, true}, menuTestDefs());
        std::vector<AbilityTune> all;
        for (const AbilityKnob& k : sim.abilityTuning().knobs()) {
            // With no range at all most of them could not even begin.
            all.push_back(AbilityTune{k.key, high ? k.high : k.path == "range" ? k.usual : k.low});
        }
        menuTune(sim, all);
        const int went = menuCastAll(sim);
        MESSAGE("abilities that went off: ", went);
        CHECK(went >= 12);
    }
}
