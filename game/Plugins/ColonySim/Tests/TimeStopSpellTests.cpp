// Time stop (sneed 2026-12-28, docs/design/abilities.md "Time stop"): the world stands still, its caster doesn't.

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Explosives.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define STOP_REQUIRE(x)    \
    do {                   \
        const bool stopOk = static_cast<bool>(x); \
        CHECK(stopOk);        \
        if (!stopOk) {        \
            return;        \
        }                  \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> stopTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct StopScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    explicit StopScene(uint64_t seed = 7) {
        sim = std::make_unique<Sim>(SimSettings{seed, 128, 0, 0, true}, stopTestDefs());
        sim->spares().friends = false;  // the people struck here are colonists
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
        caster = person(40.5f, 40.5f);
        sim->submit(ControlPawnCommand{caster});
        for (const char* key : {"TimeStop", "Fireball", "Telekinesis", "Knell"}) {
            order(AbilityAction::Grant, key, 0.0f, 0.0f, 0.0f);
        }
        sim->step();
    }
    entt::registry& reg() const { return sim->things().registry(); }
    Entity spawn(const char* def, float x, float y, int count = 1) const {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, count);
        CHECK(e != kNoEntity);
        if (!reg().all_of<Footprint>(e)) {
            reg().get<Position>(e).x = x;
            reg().get<Position>(e).y = y;
        }
        return e;
    }
    Entity person(float x, float y) const {
        const Entity e = spawn("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(e);
        sim->jobs().addWorker(e);
        sim->submit(DraftCommand{e, true});
        return e;
    }
    void arm(Entity who, const char* weapon) const {
        const Entity gun = spawn(weapon, 60.5f, 60.5f);
        CHECK(sim->combat().equip(who, gun));
    }
    void order(AbilityAction action, const char* key, float ax, float ay, float az, Entity target = kNoEntity) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = key;
        c.target = target;
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = az;
        sim->submit(c);
    }
    float ground(float x, float y) const { return sim->map().heightAt(x, y); }
    bool told(const char* what) const {
        for (const Event& e : sim->events()) {
            if (e.type == EventType::Spell && e.message == what) {
                return true;
            }
        }
        return false;
    }
    bool stop() const {
        order(AbilityAction::Cast, "TimeStop", 0.0f, 0.0f, 0.0f);
        for (int i = 0; i < 60; ++i) {
            sim->step();
            if (told("stop")) {
                return sim->things().stopped();
            }
        }
        return false;
    }
    float hurt(Entity e) const {
        float sum = 0.0f;
        for (const Injury& i : reg().get<Health>(e).injuries) {
            sum += i.severity;
        }
        return sum;
    }
    Entity shot() const {
        for (const Entity e : reg().view<Projectile>()) {
            return e;
        }
        return kNoEntity;
    }
};

}  // namespace

TEST_CASE("time stop: five seconds in which nothing moves but the caster, for 50 mana and a 90 s wait") {
    StopScene s;
    const Entity walker = s.person(50.5f, 40.5f);
    s.sim->submit(MoveOrderCommand{walker, CellPos{80, 40, 0}});
    for (int i = 0; i < 40; ++i) {
        s.sim->step();
    }
    const float mana = s.sim->abilities().state(s.caster)->mana;
    STOP_REQUIRE(s.stop());
    CHECK(s.sim->abilities().state(s.caster)->mana == doctest::Approx(mana - 50.0f).epsilon(0.05));
    const int64_t steps = s.sim->time().steps;
    const int64_t seconds = s.sim->time().seconds;
    const Position was = s.reg().get<Position>(walker);
    const Mover pace = s.reg().get<Mover>(walker);
    CHECK(std::hypot(pace.vx, pace.vy) > 0.01f);
    Snapshot seen;
    s.sim->writeSnapshot(seen);
    CHECK(seen.timeStop.on);
    CHECK(seen.timeStop.caster == s.caster);
    const int64_t ran = seen.steps;
    int lasted = 0;
    while (s.sim->things().stopped() && lasted < 400) {
        const Position& me = s.reg().get<Position>(s.caster);
        s.sim->submit(DirectMoveCommand{s.caster, me.x, me.y + 0.1f});
        s.sim->submit(DirectMoveCommand{walker, was.x + 3.0f, was.y});
        s.sim->step();
        ++lasted;
        STOP_REQUIRE(s.reg().get<Position>(walker).x == was.x);
        STOP_REQUIRE(s.sim->time().steps == steps);
        STOP_REQUIRE(s.sim->time().seconds == seconds);
    }
    CHECK(lasted == 150);
    CHECK(s.told("runs"));
    CHECK(s.reg().get<Position>(s.caster).y > 48.0f);  // walked 15 m or as fast as they may
    s.sim->writeSnapshot(seen);
    CHECK_FALSE(seen.timeStop.on);
    CHECK(seen.steps == ran + 150);
    CHECK(seen.held == 150);
    // It walks on as if nothing had been.
    s.sim->step();
    CHECK(s.reg().get<Position>(walker).x > was.x);
    CHECK(s.reg().get<Position>(walker).x - was.x < 0.3f);
    // Not again so soon.
    CHECK(s.sim->abilities().state(s.caster)->known.at("TimeStop") > 80 * 30);
    CHECK_FALSE(s.stop());
}

TEST_CASE("time stop: only somebody the player controls") {
    StopScene s;
    s.sim->submit(ControlPawnCommand{});
    s.sim->step();
    CHECK_FALSE(s.stop());
    CHECK(s.sim->abilities().state(s.caster)->mana > 90.0f);
}

TEST_CASE("time stop: others' bullets hang in the air, the caster's fly on and hit at once") {
    StopScene s;
    const Entity foe = s.person(52.5f, 40.5f);
    const Entity other = s.person(70.5f, 44.5f);
    s.arm(foe, "Gun_AssaultRifle");
    s.arm(s.caster, "Gun_AssaultRifle");
    // Let the word run until a shot of theirs is on its way just as time stops.
    ShootCommand far;
    far.pawn = foe;
    far.x = 110.5f;
    far.y = 40.5f;
    far.z = s.ground(110.5f, 40.5f) + 30.0f;
    s.sim->submit(far);
    for (int i = 0; i < 200 && s.shot() == kNoEntity; ++i) {
        s.sim->step();
    }
    s.order(AbilityAction::Cast, "TimeStop", 0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 60 && !s.sim->things().stopped(); ++i) {
        s.sim->step();
    }
    STOP_REQUIRE(s.sim->things().stopped());
    const Entity bullet = s.shot();
    STOP_REQUIRE(bullet != kNoEntity);
    const Projectile hangs = s.reg().get<Projectile>(bullet);
    ShootCommand mine;
    mine.pawn = s.caster;
    mine.target = other;
    mine.player = true;
    mine.x = 70.5f;
    mine.y = 44.5f;
    mine.z = s.ground(70.5f, 44.5f) + 1.2f;
    const float healthy = s.hurt(other);
    for (int i = 0; i < 120 && s.sim->things().stopped(); ++i) {
        s.sim->submit(mine);
        s.sim->step();
        STOP_REQUIRE(s.reg().valid(bullet));
        STOP_REQUIRE(s.reg().get<Projectile>(bullet).x == hangs.x);
        STOP_REQUIRE(s.reg().get<Projectile>(bullet).age == hangs.age);
    }
    CHECK(s.hurt(other) > healthy);
    CHECK(s.hurt(foe) == 0.0f);
    for (int i = 0; i < 60 && s.sim->things().stopped(); ++i) {
        s.sim->step();
    }
    s.sim->step();
    CHECK((!s.reg().valid(bullet) || s.reg().get<Projectile>(bullet).x != hangs.x));
}

TEST_CASE("time stop: a thrown bomb hangs where it first strikes, and goes off later") {
    StopScene s;
    STOP_REQUIRE(s.sim->explosives().give(s.caster, s.sim->defs().idOf("Things", "Grenade_Frag"), 3) == 3);
    s.sim->step();
    STOP_REQUIRE(s.stop());
    ThrowCommand t;
    t.pawn = s.caster;
    t.item = "Grenade_Frag";
    t.x = 52.5f;
    t.y = 40.5f;
    t.player = true;
    s.sim->submit(t);
    bool blew = false;
    float x = 0.0f;
    int lay = 0;
    while (s.sim->things().stopped()) {
        s.sim->step();
        for (const Event& e : s.sim->events()) {
            blew = blew || e.type == EventType::Explosion;
        }
        for (const auto [e, g] : s.reg().view<const Grenade>().each()) {
            lay = g.sinceBounce >= 0 && g.x == x ? lay + 1 : 0;
            x = g.x;
        }
    }
    CHECK_FALSE(blew);
    CHECK(x > 45.0f);
    CHECK(lay > 20);
    for (int i = 0; i < 200 && !blew; ++i) {
        s.sim->step();
        for (const Event& e : s.sim->events()) {
            blew = blew || e.type == EventType::Explosion;
        }
    }
    CHECK(blew);
}

TEST_CASE("time stop: a fireball bursts, whoever it throws hangs in the air until time runs") {
    StopScene s;
    const Entity foe = s.person(50.5f, 40.5f);
    s.sim->submit(AbilityCommand{AbilityAction::Options, kNoEntity, "", kNoEntity, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, false});
    s.sim->step();
    STOP_REQUIRE(s.stop());
    for (int i = 0; i < 30; ++i) {  // they are set down first
        s.sim->step();
    }
    s.order(AbilityAction::Cast, "Fireball", 50.5f, 40.5f, s.ground(50.5f, 40.5f) + 0.5f);
    bool burst = false;
    const Position was = s.reg().get<Position>(foe);
    size_t burstsSeen = 0;
    for (int i = 0; s.sim->things().stopped(); ++i) {
        if (i == 25) {
            s.order(AbilityAction::Release, "Fireball", 50.5f, 40.5f, s.ground(50.5f, 40.5f) + 0.5f);
        }
        s.sim->step();
        if (s.told("burst")) {
            burst = true;
            ++burstsSeen;
        }
        STOP_REQUIRE(s.reg().get<Position>(foe).x == was.x);
    }
    CHECK(burst);
    CHECK(s.hurt(foe) > 0.0f);
    s.sim->step();
    CHECK_FALSE(s.told("burst"));  // told of once, though the world hears of it only now
    CHECK(burstsSeen == 1);
    for (int i = 0; i < 20; ++i) {
        s.sim->step();
    }
    CHECK(std::abs(s.reg().get<Position>(foe).x - was.x) > 0.3f);  // and now it throws them
}

TEST_CASE("time stop: what the mind throws flies until it strikes") {
    StopScene s;
    const Entity crate = s.spawn("ChunkGranite", 44.5f, 40.5f);
    s.order(AbilityAction::Grab, "Telekinesis", 0.0f, 0.0f, 0.0f, crate);
    for (int i = 0; i < 40; ++i) {
        s.sim->step();
    }
    STOP_REQUIRE(s.sim->flung().find(crate) != nullptr);
    // (Nobody casts while they hold something: the stop is opened under the grip.)
    STOP_REQUIRE(!s.stop());
    s.order(AbilityAction::Drop, "Telekinesis", 0.0f, 0.0f, 0.0f);
    for (int i = 0; i < 60; ++i) {
        s.sim->step();
    }
    s.sim->submit(AbilityCommand{AbilityAction::Options, kNoEntity, "", kNoEntity, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, false});
    s.sim->step();
    STOP_REQUIRE(s.stop());
    for (int i = 0; i < 30; ++i) {  // they are set down first
        s.sim->step();
    }
    s.order(AbilityAction::Grab, "Telekinesis", 0.0f, 0.0f, 0.0f, crate);
    for (int i = 0; i < 45; ++i) {
        s.sim->step();
    }
    STOP_REQUIRE(s.sim->flung().find(crate) != nullptr);
    s.order(AbilityAction::Throw, "Telekinesis", 60.5f, 40.5f, s.ground(60.5f, 40.5f) + 1.0f);
    while (s.sim->things().stopped()) {
        s.sim->step();
    }
    const FlungBody* b = s.sim->flung().find(crate);
    STOP_REQUIRE(b != nullptr);  // still in the air where it struck
    CHECK(b->x > 50.0f);
    CHECK(b->bounces >= 1);
    for (int i = 0; i < 300 && s.sim->flung().find(crate) != nullptr; ++i) {
        s.sim->step();
    }
    CHECK(s.sim->things().spawned(crate));
}

TEST_CASE("time stop: a sword cuts whoever stands still, and they don't defend") {
    StopScene s;
    const Entity foe = s.person(41.7f, 40.5f);
    s.arm(s.caster, "Melee_Longsword");
    s.sim->step();
    STOP_REQUIRE(s.stop());
    int swings = 0;
    const uint64_t before = s.sim->melee().hits();
    while (s.sim->things().stopped()) {
        MeleeCommand m;
        m.pawn = s.caster;
        m.target = foe;
        s.sim->submit(m);
        s.sim->step();
        for (const Event& e : s.sim->events()) {
            swings += e.type == EventType::MeleeSwing && e.thing == s.caster ? 1 : 0;
        }
        STOP_REQUIRE(s.reg().get<Position>(foe).x == 41.7f);
    }
    CHECK(swings >= 3);  // the caster's own time goes on: one blow after the other
    CHECK(s.sim->melee().hits() > before);
    CHECK(s.hurt(foe) > 0.0f);
}

TEST_CASE("time stop: a recorded game plays the same, and one saved in the middle goes on the same") {
    SimSettings settings{11, 128, 0, 0, true};
    settings.scenario = "Crashlanded";
    settings.checkpointEvery = 20;
    Sim original(settings, stopTestDefs());
    const auto act = [](Sim& sim) {
        sim.step();
        Entity pawn = kNoEntity;
        for (const Entity e : sim.things().registry().view<const Colonist>()) {
            pawn = pawn == kNoEntity || e < pawn ? e : pawn;
        }
        CHECK(pawn != kNoEntity);
        AbilityCommand c;
        c.action = AbilityAction::Grant;
        c.pawn = pawn;
        c.key = "TimeStop";
        sim.submit(ControlPawnCommand{pawn});
        sim.submit(c);
        for (int i = 0; i < 30; ++i) {
            sim.step();
        }
        c.action = AbilityAction::Cast;
        sim.submit(c);
        for (int i = 0; i < 90; ++i) {
            const Position at = sim.things().registry().get<Position>(pawn);
            sim.submit(DirectMoveCommand{pawn, at.x + 0.08f, at.y});
            sim.step();
        }
        return pawn;
    };
    const Entity pawn = act(original);
    STOP_REQUIRE(original.things().stopped());
    const SaveLoadResult loaded = loadSim(saveSim(original), stopTestDefs());
    INFO(loaded.error);
    STOP_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == original.stateHash());
    for (int i = 0; i < 200; ++i) {
        const Position at = original.things().registry().get<Position>(pawn);
        original.submit(DirectMoveCommand{pawn, at.x, at.y + 0.08f});
        original.step();
        loaded.sim->submit(DirectMoveCommand{pawn, at.x, at.y + 0.08f});
        loaded.sim->step();
        STOP_REQUIRE(loaded.sim->stateHash() == original.stateHash());
    }
    CHECK(original.time().held == 150);
    const Replay recorded = recordReplay(original);
    Sim again(recorded.settings, stopTestDefs());
    playReplay(recorded, again, recorded.endStep);
    CHECK(again.time().ran() == original.time().ran());
    const ReplayCheck same = checkReplay(recorded, again);
    CHECK(same.compared > 0);
    CHECK(same.firstMismatch < 0);
}

TEST_CASE("time stop: whoever casts it shouts once, with the arms flung out, before time stops") {
    StopScene s;
    s.order(AbilityAction::Cast, "TimeStop", 0.0f, 0.0f, 0.0f);
    int shouts = 0, at = 0, stopped = 0;
    for (int i = 1; i <= 60; ++i) {
        s.sim->step();
        if (s.told("shout")) {
            ++shouts;
            at = i;
        }
        if (stopped == 0 && s.told("stop")) {
            stopped = i;
        }
    }
    CHECK(shouts == 1);
    CHECK(stopped > 0);
    CHECK(at > 10);
    CHECK(at + 10 < stopped);
}
