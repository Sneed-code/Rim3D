// Psychic scream (sneed 2026-12-27, docs/design/abilities.md "Psychic scream").

#include "ColonySim/Abilities.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Dread.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Looks.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define DREAD_REQUIRE(...)                                   \
    do {                                                     \
        const bool dreadOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(dreadOk, #__VA_ARGS__);                \
        if (!dreadOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> dreadTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct DreadScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    explicit DreadScene(uint64_t seed = 7) {
        sim = std::make_unique<Sim>(SimSettings{seed, 128, 0, 0, true}, dreadTestDefs());
        for (int cy = 0; cy < 128; ++cy) {
            for (int cx = 0; cx < 128; ++cx) {
                sim->plants().remove(CellPos{cx, cy, 0});
            }
        }
        caster = spawn("Human", 40.5f, 40.5f);
        (void)reg().get_or_emplace<Colonist>(caster);
        (void)reg().get_or_emplace<Worker>(caster);
        sim->step();
        sim->submit(ControlPawnCommand{caster});
        order(AbilityAction::Grant);
        sim->step();
        put(caster, 40.5f, 40.5f);
    }
    entt::registry& reg() const { return sim->things().registry(); }
    void put(Entity e, float x, float y) const {
        reg().get<Position>(e).x = x;
        reg().get<Position>(e).y = y;
    }
    Entity spawn(const char* def, float x, float y) const {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, 1);
        CHECK(e != kNoEntity);
        put(e, x, y);
        return e;
    }
    // A raider, with a mind to fight.
    Entity foe(float x, float y, const char* def = "Human") const {
        const Entity e = spawn(def, x, y);
        if (std::string(def) == "Human") {
            reg().emplace_or_replace<PawnLooks>(e);  // without looks a body plays no motions
        }
        std::string why;
        CHECK_MESSAGE(sim->fighters().setFaction(e, 2, why), why);
        return e;
    }
    void order(AbilityAction action, float ax = 0.0f, float ay = 0.0f, float az = 0.0f) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = "PsychicScream";
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = az;
        c.open = true;
        sim->submit(c);
    }
    // Cast that way, and on until its front is through.
    bool scream(float ax = 1.0f, float ay = 0.0f) const {
        order(AbilityAction::Cast, ax, ay);
        bool out = false;
        for (int i = 0; i < 60 && !out; ++i) {
            sim->step();
            out = !sim->dread().waves().empty();
        }
        run(11);
        return out;
    }
    void run(int steps) const {
        for (int i = 0; i < steps; ++i) {
            sim->step();
        }
    }
    ThingView shown(Entity e) const {
        Snapshot now;
        sim->writeSnapshot(now);
        const ThingView* view = now.find(e);
        CHECK(view != nullptr);
        return view != nullptr ? *view : ThingView{};
    }
    const Terrified* fear(Entity e) const { return sim->dread().of(e); }
    float away(Entity e) const { return std::hypot(reg().get<Position>(e).x - 40.5f, reg().get<Position>(e).y - 40.5f); }
};

}  // namespace

TEST_CASE("Psychic scream: every living enemy in the cone, twenty-five mana, four and a half seconds, no harm") {
    DreadScene s;
    const Entity near = s.foe(43.5f, 40.5f);
    const Entity mid = s.foe(47.5f, 43.5f);
    const Entity far1 = s.foe(51.5f, 38.5f);
    const float mana = s.sim->abilities().state(s.caster)->mana;
    const float health = s.sim->abilities().hitPoints(near);
    DREAD_REQUIRE(s.scream());
    CHECK(s.sim->abilities().state(s.caster)->mana == doctest::Approx(mana - 25.0f).epsilon(0.03));
    for (const Entity e : {near, mid, far1}) {
        DREAD_REQUIRE(s.fear(e) != nullptr);
        CHECK(s.fear(e)->stepsMost == 135);
        CHECK(s.shown(e).terror.on);
    }
    // Nobody shoots, strikes or aims until it is over; then they all do as they did.
    int longest = 0;
    for (int i = 0; i < 160; ++i) {
        s.sim->step();
        for (const Event& e : s.sim->events()) {
            const bool acts = e.type == EventType::ShotFired || e.type == EventType::MeleeHit;
            CHECK_FALSE((acts && s.fear(e.thing) != nullptr));
        }
        longest = s.fear(near) != nullptr || s.fear(mid) != nullptr || s.fear(far1) != nullptr ? i + 1 : longest;
    }
    CHECK(longest + 11 >= 128);
    CHECK(longest + 11 <= 148);
    CHECK(s.sim->abilities().hitPoints(near) == doctest::Approx(health));
    CHECK_FALSE(s.reg().all_of<Stunned>(near));
}

TEST_CASE("Psychic scream: nothing beside the cone, behind them, out of reach or behind a wall") {
    DreadScene s;
    const Entity in = s.foe(46.5f, 40.5f);
    const Entity beside = s.foe(43.5f, 46.5f);
    const Entity behind = s.foe(36.5f, 40.5f);
    const Entity beyond = s.foe(55.5f, 40.5f);
    for (int y = 34; y <= 38; ++y) {
        CHECK(s.sim->things().spawn("Wall", CellPos{45, y, 0}) != kNoEntity);
    }
    const Entity walled = s.foe(48.5f, 36.5f);
    // They come at whoever casts it: each is held where it stands till the front is through.
    const std::vector<Entity> all{in, beside, behind, beyond, walled};
    std::vector<Position> stood;
    for (const Entity e : all) {
        stood.push_back(s.reg().get<Position>(e));
    }
    s.order(AbilityAction::Cast, 1.0f, 0.0f);
    int out = 0;
    for (int i = 0; i < 80 && out < 11; ++i) {
        for (size_t k = 0; k < all.size(); ++k) {
            s.put(all[k], stood[k].x, stood[k].y);
        }
        s.sim->step();
        out += s.sim->dread().waves().empty() ? 0 : 1;
    }
    DREAD_REQUIRE(out > 0);
    CHECK(s.fear(in) != nullptr);
    CHECK(s.fear(beside) == nullptr);
    CHECK(s.fear(behind) == nullptr);
    CHECK(s.fear(beyond) == nullptr);
    CHECK(s.fear(walled) == nullptr);
}

TEST_CASE("Psychic scream: not one's own, not machines, not animals who mean no harm") {
    DreadScene s;
    const Entity foe = s.foe(46.5f, 40.5f);
    const Entity own = s.spawn("Human", 45.5f, 42.5f);
    (void)s.reg().get_or_emplace<Colonist>(own);
    const Entity machine = s.foe(46.5f, 38.5f, "Mech_Lancer");
    const Entity deer = s.spawn("Deer", 48.5f, 41.5f);
    DREAD_REQUIRE(s.scream());
    CHECK(s.fear(foe) != nullptr);
    CHECK(s.fear(own) == nullptr);
    CHECK(s.fear(machine) == nullptr);
    CHECK(s.fear(deer) == nullptr);
}

TEST_CASE("Psychic scream: some cower where they are, some run a bit, and all of them come back to it") {
    int cowered = 0;
    int ran = 0;
    for (uint64_t seed = 1; seed <= 3; ++seed) {
        DreadScene s(seed);
        std::vector<Entity> foes;
        std::vector<float> was;
        for (int i = 0; i < 8; ++i) {
            foes.push_back(s.foe(45.5f + static_cast<float>(i % 4) * 1.5f, 39.0f + static_cast<float>(i / 4) * 3.0f));
        }
        DREAD_REQUIRE(s.scream());
        for (const Entity e : foes) {
            was.push_back(s.away(e));
        }
        std::vector<bool> runs(foes.size(), false);
        for (int i = 0; i < 100; ++i) {
            s.sim->step();
            for (size_t k = 0; k < foes.size(); ++k) {
                const Terrified* t = s.fear(foes[k]);
                runs[k] = runs[k] || (t != nullptr && !t->cowers && t->flinch == 0);
            }
        }
        for (size_t k = 0; k < foes.size(); ++k) {
            const Terrified* t = s.fear(foes[k]);
            DREAD_REQUIRE(t != nullptr);
            if (runs[k]) {
                ++ran;
                CHECK(s.away(foes[k]) > was[k] + 2.0f);   // away from the caster...
                CHECK(s.away(foes[k]) < was[k] + 16.0f);  // ...a bit
            } else {
                ++cowered;
                CHECK(s.away(foes[k]) == doctest::Approx(was[k]).epsilon(0.02));
                Snapshot now;
                s.sim->writeSnapshot(now);
                const ThingView* view = now.find(foes[k]);
                DREAD_REQUIRE(view != nullptr);
                CHECK(view->cowering);
                // Its own motion, not the one of an overseen slave.
                DREAD_REQUIRE(view->motion >= 0);
                CHECK(dreadTestDefs()->get(now.motions[static_cast<size_t>(view->motion)].def).defName() == "CowerInTerror");
            }
        }
        s.run(60);
        for (const Entity e : foes) {
            CHECK(s.fear(e) == nullptr);
            CHECK_FALSE(s.reg().all_of<Stunned>(e));
            const Fighter* f = s.reg().try_get<Fighter>(e);
            DREAD_REQUIRE(f != nullptr);
            CHECK(std::any_of(f->known.begin(), f->known.end(), [&](const KnownEnemy& k) { return k.pawn == s.caster; }));
        }
    }
    CHECK(cowered >= 5);
    CHECK(ran >= 5);
}

TEST_CASE("Psychic scream: a man who runs into a corner cowers in it") {
    DreadScene s;
    // A dead end: walls on three sides, open towards the caster.
    for (int x = 46; x <= 49; ++x) {
        s.sim->things().spawn("Wall", CellPos{x, 38, 0});
        s.sim->things().spawn("Wall", CellPos{x, 42, 0});
    }
    for (int y = 38; y <= 42; ++y) {
        s.sim->things().spawn("Wall", CellPos{49, y, 0});
    }
    const Entity e = s.foe(48.5f, 40.5f);
    DreadNumbers n = *s.sim->dread().numbers("PsychicScream");
    s.sim->dread().terrify(e, s.caster, n, 40.5f, 40.5f, false);
    CHECK_FALSE(s.fear(e)->cowers);
    s.run(40);
    DREAD_REQUIRE(s.fear(e) != nullptr);
    CHECK(s.fear(e)->cowers);
    CHECK(s.reg().get<Position>(e).x > 46.0f);
}

TEST_CASE("Psychic scream: a beast on the hunt for people is frightened off, then comes again") {
    DreadScene s;
    const Entity wolf = s.spawn("TimberWolf", 46.5f, 40.5f);
    s.run(2);
    s.put(wolf, 46.5f, 40.5f);
    Animal& a = s.reg().get<Animal>(wolf);
    a.temper = AnimalTemper::Manhunter;
    a.temperUntil = s.sim->time().seconds + 100000;
    DREAD_REQUIRE(s.sim->fighters().foes(s.caster, wolf));
    const DreadNumbers n = *s.sim->dread().numbers("PsychicScream");
    s.sim->dread().terrify(wolf, s.caster, n, 40.5f, 40.5f, false);
    const float was = s.away(wolf);
    s.run(120);
    CHECK(s.away(wolf) > was + 3.0f);
    s.run(30);
    CHECK(s.fear(wolf) == nullptr);
    CHECK(s.reg().get<Animal>(wolf).temper == AnimalTemper::Manhunter);
}

TEST_CASE("Psychic scream: saved in the middle, it goes on just the same") {
    DreadScene s;
    std::vector<Entity> foes;
    for (int i = 0; i < 6; ++i) {
        foes.push_back(s.foe(44.5f + static_cast<float>(i) * 1.3f, 39.5f + static_cast<float>(i % 3)));
    }
    s.order(AbilityAction::Cast, 1.0f, 0.0f);
    for (int i = 0; i < 60 && s.sim->dread().waves().empty(); ++i) {
        s.sim->step();
    }
    DREAD_REQUIRE(!s.sim->dread().waves().empty());
    s.run(4);  // the front is half way
    const SaveLoadResult back = loadSim(saveSim(*s.sim), dreadTestDefs());
    CHECK_MESSAGE(back.error.empty(), back.error);
    DREAD_REQUIRE(back.sim != nullptr);
    Sim* loaded = back.sim.get();
    CHECK(loaded->stateHash() == s.sim->stateHash());
    for (int i = 0; i < 160; ++i) {
        s.sim->step();
        loaded->step();
        DREAD_REQUIRE(loaded->stateHash() == s.sim->stateHash());
    }
}

TEST_CASE("Psychic scream: the caster needs their mind for it, and has to wait after") {
    DreadScene s;
    const Entity e = s.foe(46.5f, 40.5f);
    DREAD_REQUIRE(s.scream());
    CHECK(s.fear(e) != nullptr);
    s.run(30);
    CHECK(s.sim->spells().castOf(s.caster) == nullptr);
    const AbilityState* state = s.sim->abilities().state(s.caster);
    CHECK(state->known.at("PsychicScream") > 540);  // 20 s for every dear spell (waitDear), less what the cast took
    s.order(AbilityAction::Cast, 1.0f, 0.0f);
    s.run(3);
    CHECK(s.sim->spells().castOf(s.caster) == nullptr);
}
