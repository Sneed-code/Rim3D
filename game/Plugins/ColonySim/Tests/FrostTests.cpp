// Cone of cold (sneed 2026-12-25, docs/design/abilities.md): the icy wind and what it leaves in ice.

#include "ColonySim/Abilities.h"
#include "ColonySim/ColdFlow.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

// Checks without exceptions: says what failed and leaves the test.
#define FROST_REQUIRE(...)                                   \
    do {                                                     \
        const bool frostOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(frostOk, #__VA_ARGS__);                \
        if (!frostOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> frostTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct FrostScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    explicit FrostScene(uint64_t seed = 7) {
        sim = std::make_unique<Sim>(SimSettings{seed, 128, 0, 0, true}, frostTestDefs());
        sim->spares().friends = false;  // the people struck here are colonists
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
        caster = spawn("Human", 40.5f, 40.5f);
        (void)reg().get_or_emplace<Colonist>(caster);
        sim->step();
        sim->submit(DraftCommand{caster, true});
        order(AbilityAction::Grant, 0, 0);
        sim->step();
    }
    entt::registry& reg() const { return sim->things().registry(); }
    Entity spawn(const char* def, float x, float y) const {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, 1);
        CHECK(e != kNoEntity);
        if (e != kNoEntity && !reg().all_of<Footprint>(e)) {
            Position& p = reg().get<Position>(e);
            p.x = x;
            p.y = y;
        }
        return e;
    }
    // Somebody who stands where they are put.
    Entity stand(float x, float y) const {
        const Entity e = spawn("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(e);
        sim->submit(DraftCommand{e, true});
        sim->step();
        reg().get<Position>(e).x = x;
        reg().get<Position>(e).y = y;
        Posture& p = reg().get<Posture>(e);
        p.facingX = 1.0f;  // looks away: doesn't see it coming
        p.facingY = 0.0f;
        return e;
    }
    void order(AbilityAction action, float ax, float ay) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = "ConeOfCold";
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = action == AbilityAction::Grant ? 0.0f : sim->map().heightAt(ax, ay) + 1.2f;
        sim->submit(c);
    }
    bool said(const char* what, Event* found = nullptr) const {
        for (const Event& e : sim->events()) {
            if (e.type == EventType::Spell && e.message == what) {
                if (found != nullptr) {
                    *found = e;
                }
                return true;
            }
        }
        return false;
    }
    int until(const char* what, int most, Event* found = nullptr) const {
        for (int i = 1; i <= most; ++i) {
            sim->step();
            if (said(what, found)) {
                return i;
            }
        }
        return -1;
    }
    void steps(int n) const {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
    }
    float hurt(Entity e) const {
        float sum = 0.0f;
        for (const Injury& i : reg().get<Health>(e).injuries) {
            sum += i.severity;
        }
        return sum;
    }
    // Casts it east and lets it blow itself out.
    void blast() const {
        order(AbilityAction::Cast, 48.5f, 40.5f);
        CHECK(until("blast", 40) > 0);
        steps(40);
    }
};

cold::Vec frostTestRun(const cold::Meets& meets, std::vector<cold::Strike>& strikes, float& farthest, int& steps) {
    cold::Stream s(cold::Numbers{}, cold::Vec{0.0f, 0.0f, 1.3f}, cold::Vec{1.0f, 0.0f, 0.0f}, 99);
    cold::Vec widest;
    farthest = 0.0f;
    for (steps = 0; steps < 300 && !s.over(); ++steps) {
        s.step(1.0f / 30.0f, cold::Vec{0.0f, 0.0f, 1.3f}, true, meets, strikes, [&](const cold::Parcel& p, const cold::Vec&) {
            farthest = std::max(farthest, p.at.x);
            widest.y = std::max(widest.y, std::abs(p.at.y));
            widest.z = std::max(widest.z, p.at.z);
        });
    }
    return widest;
}

}  // namespace

TEST_CASE("Icy wind: nearly a cylinder, eight metres and no farther, and soon over") {
    std::vector<cold::Strike> strikes;
    float far = 0.0f;
    int steps = 0;
    const cold::Vec wide = frostTestRun([](const cold::Vec&, const cold::Vec&, Entity, cold::Met&) { return false; }, strikes, far, steps);
    CHECK(far > 7.0f);
    CHECK(far < 9.6f);  // one last stretch over
    CHECK(wide.y > 0.8f);
    CHECK(wide.y < 1.4f);
    CHECK(steps < 75);
    CHECK(strikes.empty());
}

TEST_CASE("Icy wind: comes back off a wall, runs along it, and leaves what is behind it alone") {
    std::vector<cold::Strike> strikes;
    float far = 0.0f;
    int steps = 0;
    const auto wall = [](const cold::Vec& p, const cold::Vec& q, Entity, cold::Met& met) {
        if (p.x < 4.0f && q.x >= 4.0f) {
            met.t = (4.0f - p.x) / (q.x - p.x);
            met.at = cold::Vec{4.0f, p.y + (q.y - p.y) * met.t, p.z + (q.z - p.z) * met.t};
            met.normal = cold::Vec{-1.0f, 0.0f, 0.0f};
            return true;
        }
        return false;
    };
    const cold::Vec wide = frostTestRun(wall, strikes, far, steps);
    CHECK(far < 4.0f);
    CHECK(strikes.size() > 200);
    CHECK(wide.y > 2.0f);  // splashed far wider than the stream
}

TEST_CASE("Cone of cold: a breath, then a blast that freezes and doesn't hurt; eight seconds at most") {
    FrostScene s;
    const Entity foe = s.stand(45.5f, 40.5f);
    const Entity aside = s.stand(45.5f, 46.5f);
    const Entity beyond = s.stand(52.0f, 40.5f);
    const Entity behind = s.stand(37.5f, 40.5f);
    const float mana = s.sim->abilities().state(s.caster)->mana;
    s.order(AbilityAction::Cast, 48.5f, 40.5f);
    s.sim->step();
    CHECK(s.sim->abilities().state(s.caster)->mana < mana - 28.0f);
    CHECK(s.sim->abilities().state(s.caster)->mana > mana - 31.0f);
    const int delay = s.until("blast", 40);
    CHECK(delay >= 15);
    CHECK(delay <= 24);
    Event ice;
    FROST_REQUIRE(s.until("frozen", 20, &ice) > 0);
    CHECK(ice.target == foe);
    s.steps(25);
    const Frozen* f = s.sim->frost().find(foe);
    FROST_REQUIRE(f != nullptr);
    CHECK(f->stepsMost == 240);
    CHECK(s.reg().all_of<Stunned>(foe));
    CHECK(s.hurt(foe) == doctest::Approx(0.0f));
    CHECK(s.reg().get<Position>(foe).x > 46.2f);  // driven back
    CHECK(s.sim->frost().find(aside) == nullptr);
    CHECK(s.sim->frost().find(beyond) == nullptr);
    CHECK(s.sim->frost().find(behind) == nullptr);
    CHECK(s.sim->frost().find(s.caster) == nullptr);
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    FROST_REQUIRE(snap.frozen.size() >= 1);
    FROST_REQUIRE(snap.coldBlasts.size() == 1);
    CHECK(snap.coldBlasts[0].strikes.size() > 50);
    CHECK(s.sim->spells().castOf(s.caster) == nullptr);
    CHECK(s.sim->abilities().state(s.caster)->known.at("ConeOfCold") > 550);  // 20 s to wait (AbilityRules.json), less the blast itself
    const int thaws = s.until("thaw", 260);
    CHECK(thaws > 170);
    s.steps(3);
    CHECK_FALSE(s.reg().all_of<Stunned>(foe));
    CHECK(s.hurt(foe) == doctest::Approx(0.0f));
}

TEST_CASE("Cone of cold: a blow breaks the ice and does its own harm, no more") {
    float harm[2] = {0.0f, 0.0f};
    for (const bool cold : {false, true}) {
        FrostScene s;
        const Entity foe = s.stand(45.5f, 40.5f);
        if (cold) {
            s.blast();
            FROST_REQUIRE(s.sim->frost().find(foe) != nullptr);
        } else {
            s.steps(60);
        }
        Rng rng(5);
        CHECK(s.sim->combat().hurtPawn(foe, s.sim->defs().idOf("DamageTypes", "Cut"), 6.0f, rng));
        harm[cold ? 1 : 0] = s.hurt(foe);
        s.sim->step();
        if (cold) {
            CHECK(s.said("shatter"));
            CHECK(s.sim->frost().find(foe) == nullptr);
            s.steps(3);
            CHECK_FALSE(s.reg().all_of<Stunned>(foe));
        }
    }
    CHECK(harm[0] > 1.0f);
    CHECK(harm[1] == doctest::Approx(harm[0]).epsilon(0.02));
}

TEST_CASE("Cone of cold: who stands behind a wall is out of it") {
    FrostScene s;
    const Entity foe = s.stand(46.5f, 40.5f);
    for (int y = 37; y <= 43; ++y) {
        s.spawn("Wall", 44.5f, static_cast<float>(y) + 0.5f);
    }
    s.steps(2);
    s.blast();
    CHECK(s.sim->frost().find(foe) == nullptr);
    CHECK_FALSE(s.sim->frost().frozen().empty());  // the wall itself
}

TEST_CASE("Cone of cold: puts out fires and burning people, and sweeps light things along") {
    FrostScene s;
    const Entity foe = s.stand(44.5f, 40.5f);
    for (int x = 43; x <= 46; ++x) {
        CHECK(s.sim->fire().ignite(CellPos{x, 40, 0}, 1.0f, true));
    }
    CHECK(s.sim->fire().ignite(CellPos{45, 52, 0}, 1.0f, true));
    CHECK(s.sim->fire().setPawnAlight(foe, s.sim->time().seconds, true));
    const Entity light = s.spawn("Gun_Autopistol", 45.5f, 40.8f);
    s.order(AbilityAction::Cast, 48.5f, 40.5f);
    CHECK(s.until("blast", 40) > 0);
    s.steps(35);
    for (int x = 43; x <= 46; ++x) {
        CHECK_FALSE(s.sim->fire().burning(CellPos{x, 40, 0}));
    }
    CHECK(s.sim->fire().burning(CellPos{45, 52, 0}));
    CHECK_FALSE(s.sim->fire().pawnBurning(foe));
    for (int i = 0; i < 150 && s.sim->flung().find(light) != nullptr; ++i) {
        s.steps(1);  // it slides and tumbles on for a good while
    }
    FROST_REQUIRE(s.reg().all_of<Position>(light));
    CHECK(s.reg().get<Position>(light).x > 46.5f);
}

TEST_CASE("Cone of cold: broken off before it goes, nothing blows") {
    FrostScene s;
    const Entity foe = s.stand(45.5f, 40.5f);
    s.order(AbilityAction::Cast, 48.5f, 40.5f);
    s.steps(8);
    s.reg().emplace_or_replace<Stunned>(s.caster, Stunned{20});
    CHECK(s.until("blast", 60) < 0);
    CHECK(s.sim->frost().blasts().empty());
    CHECK(s.sim->frost().find(foe) == nullptr);
}

TEST_CASE("Cone of cold: saved in the middle of the blast it goes on the same") {
    FrostScene s;
    const Entity foe = s.stand(45.5f, 40.5f);
    s.order(AbilityAction::Cast, 48.5f, 40.5f);
    FROST_REQUIRE(s.until("blast", 40) > 0);
    s.steps(5);
    SaveLoadResult loaded = loadSim(saveSim(*s.sim), frostTestDefs());
    FROST_REQUIRE(loaded.sim != nullptr);
    const std::unique_ptr<Sim> again = std::move(loaded.sim);
    CHECK(again->stateHash() == s.sim->stateHash());
    for (int i = 0; i < 60; ++i) {
        s.sim->step();
        again->step();
    }
    CHECK(again->stateHash() == s.sim->stateHash());
    CHECK(again->frost().frozen().size() == s.sim->frost().frozen().size());
    CHECK(s.sim->frost().find(foe) != nullptr);
}
