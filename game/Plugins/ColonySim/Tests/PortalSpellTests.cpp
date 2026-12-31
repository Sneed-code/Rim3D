// The dimensional door (sneed 2026-12-30, docs/design/abilities.md "Dimensional door"): where it opens, who and what goes through, the
// water in it, and that people use it.

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Executions.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flood.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Portals.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> doorTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        CHECK(errors.empty());
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

#define DOOR_REQUIRE(x) \
    CHECK(x);           \
    if (!(x)) {         \
        return;         \
    }

// A flat field, so every height is the door's own doing.
struct DoorScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    explicit DoorScene(float x = 40.5f, float y = 80.5f, int size = 192) {
        sim = std::make_unique<Sim>(SimSettings{7, size, 0, 0, true}, doorTestDefs());
        for (int cy = 0; cy < size; ++cy) {
            for (int cx = 0; cx < size; ++cx) {
                sim->plants().remove(CellPos{cx, cy, 0});
                sim->editMap().setTerrain(CellPos{cx, cy, 0}, Terrain::Soil);
                sim->editMap().setGroundHeight(CellPos{cx, cy, 0}, 10.0f);
            }
        }
        caster = person(x, y);
        order(AbilityAction::Grant, "DimensionalDoor", 0.0f, 0.0f);
        sim->step();
        put(caster, x, y);
    }
    entt::registry& reg() const { return sim->things().registry(); }
    const Position& at(Entity e) const { return reg().get<Position>(e); }
    void put(Entity e, float x, float y) const {
        reg().get<Position>(e).x = x;
        reg().get<Position>(e).y = y;
    }
    Entity spawn(const char* def, float x, float y) const {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, 1);
        CHECK(e != kNoEntity);
        if (e != kNoEntity && !reg().all_of<Footprint>(e)) {
            put(e, x, y);
        }
        return e;
    }
    Entity person(float x, float y) const {
        const Entity e = spawn("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(e);
        (void)reg().get_or_emplace<Worker>(e);
        sim->step();
        sim->submit(DraftCommand{e, true});
        sim->step();
        put(e, x, y);
        return e;
    }
    void order(AbilityAction action, const char* key, float ax, float ay, float az = 0.0f, bool open = false) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = key;
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = az;
        c.open = open;
        sim->submit(c);
    }
    void steps(int n) const {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
    }
    // Opened by hand, both ends on the ground.
    uint32_t open(float ax, float ay, float bx, float by, float bUp = 0.0f, int life = 240) const {
        PortalPair p;
        p.caster = caster;
        p.end[0] = PortalEnd{ax, ay, sim->map().heightAt(ax, ay) + 1.35f, 0};
        p.end[1] = PortalEnd{bx, by, sim->map().heightAt(bx, by) + 1.35f + bUp, 0};
        return sim->portals().open(p, life);
    }
    void wall(int x0, int y0, int x1, int y1) const {
        for (int y = y0; y <= y1; ++y) {
            for (int x = x0; x <= x1; ++x) {
                CHECK(sim->things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    bool told(const char* what, Entity whom, int most) const {
        for (int i = 0; i < most; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::Spell && e.message == what && (whom == kNoEntity || e.thing == whom)) {
                    return true;
                }
            }
        }
        return false;
    }
};

}  // namespace

TEST_CASE("dimensional door: the geometry of it") {
    PortalEnd e{10.0f, 10.0f, 5.0f, 0};
    CHECK(portal::enters(e, 1.5f, 5.0f, 10.0f, 5.0f, 15.0f, 10.0f, 5.0f) == doctest::Approx(0.35f));
    CHECK(portal::enters(e, 1.5f, 10.0f, 10.0f, 5.0f, 15.0f, 10.0f, 5.0f) < 0.0f);  // from inside out: not again
    CHECK(portal::enters(e, 1.5f, 5.0f, 12.0f, 5.0f, 15.0f, 12.0f, 5.0f) < 0.0f);   // past it
    CHECK(portal::enters(e, 1.5f, 5.0f, 10.0f, 5.0f, 8.0f, 10.0f, 5.0f) < 0.0f);    // short of it
    CHECK(portal::openness(0.0f, 8.0f) == 0.0f);
    CHECK(portal::openness(1.0f, 8.0f) == doctest::Approx(1.0f));
    CHECK(portal::openness(8.0f, 8.0f) == 0.0f);
    float most = 0.0f;
    for (float t = 0.0f; t < 8.0f; t += 0.01f) {
        most = std::max(most, portal::openness(t, 8.0f));
    }
    CHECK(most <= 1.0f);
    // From a pinhole to its full width in 0.4 s, and only then a way through.
    PortalPair young;
    for (young.age = 0; young.age < 12; ++young.age) {
        CHECK_FALSE(portal::passable(young));
    }
    CHECK(portal::passable(young));
    CHECK(portal::openness(young) == doctest::Approx(1.0f));
}

TEST_CASE("dimensional door: cast at the ground, in the air, too far, at a wall") {
    DoorScene s;
    const Map& map = s.sim->map();
    const float mana = s.sim->abilities().state(s.caster)->mana;
    const AbilityDef& def = *s.sim->abilities().find("DimensionalDoor");
    CHECK(def.range == 133.0f);
    CHECK(def.mana == 30.0f);
    s.order(AbilityAction::Cast, "DimensionalDoor", 140.5f, 80.5f, map.heightAt(140.5f, 80.5f));
    CHECK(s.told("open", s.caster, 60));
    DOOR_REQUIRE(s.sim->portals().pairs().size() == 1);
    const PortalPair p = s.sim->portals().pairs().front();
    CHECK(p.radius == 1.5f);
    CHECK(p.life == 240);
    CHECK(p.end[1].x == doctest::Approx(140.5f));
    CHECK(p.end[1].z == doctest::Approx(11.35f));
    CHECK(p.end[0].x == doctest::Approx(42.8f).epsilon(0.01));
    CHECK(p.end[0].y == doctest::Approx(80.5f));
    CHECK(s.sim->abilities().state(s.caster)->mana == doctest::Approx(mana - 30.0f).epsilon(0.02));
    s.steps(236);
    CHECK(s.sim->portals().pairs().size() == 1);
    s.steps(6);
    CHECK(s.sim->portals().pairs().empty());

    PortalPair out;
    std::string why;
    const PortalSystem& portals = s.sim->portals();
    CHECK(portals.place(s.caster, 133.0f, 1.5f, 60.5f, 80.5f, 30.0f, true, out, why));  // hanging in the sky
    CHECK(out.end[1].z == doctest::Approx(30.0f));
    CHECK(!portals.place(s.caster, 60.0f, 1.5f, 140.5f, 80.5f, 10.0f, false, out, why));
    CHECK(why == "out of range");
    CHECK(!portals.place(s.caster, 133.0f, 1.5f, 42.5f, 80.5f, 10.0f, false, out, why));
    // At a wall: it stands before it, not in it.
    s.wall(70, 74, 70, 87);
    s.sim->step();
    why.clear();
    CHECK_MESSAGE(portals.place(s.caster, 133.0f, 1.5f, 70.0f, 80.5f, 11.5f, false, out, why), why);
    CHECK(out.end[1].x < 69.3f);
    CHECK(out.end[1].x > 67.0f);
    CHECK(out.end[1].z == doctest::Approx(11.35f));
    // Behind it nobody can put one.
    CHECK(!portals.place(s.caster, 133.0f, 1.5f, 80.5f, 80.5f, 10.0f, false, out, why));
    CHECK(why == "something is in the way");
}

TEST_CASE("dimensional door: the player walks in at one end and out of the other") {
    DoorScene s;
    s.sim->submit(ControlPawnCommand{s.caster});
    s.sim->step();
    s.open(44.5f, 80.5f, 130.5f, 60.5f);
    s.steps(14);
    float last = s.at(s.caster).x;
    bool crossed = false;
    float worst = 0.0f;
    float askX = s.at(s.caster).x;  // where the screen has them: it learns of the passage three steps late
    int late = 0;
    for (int i = 0; i < 90; ++i) {
        askX += 0.12f;
        s.sim->submit(DirectMoveCommand{s.caster, askX, late > 3 ? 60.5f : 80.5f});
        s.sim->step();
        const float x = s.at(s.caster).x;
        if (!crossed && x > 100.0f) {
            crossed = true;
            last += 86.0f;
        }
        if (crossed && ++late == 3) {
            askX += 86.0f;
            ++late;
        }
        worst = std::max(worst, std::fabs(x - last));
        last = x;
    }
    CHECK(crossed);
    CHECK(worst < 0.3f);  // no jump but the door's own, and nobody pulled back
    CHECK(s.at(s.caster).x > 133.0f);
    CHECK(s.at(s.caster).y == doctest::Approx(60.5f).epsilon(0.02));
    CHECK(s.at(s.caster).level == 0);
    CHECK(s.reg().get<Health>(s.caster).injuries.empty());
    // And back again.
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    CHECK(snap.portals.size() == 1);
    for (int i = 0; i < 90; ++i) {
        s.sim->submit(DirectMoveCommand{s.caster, s.at(s.caster).x - 0.12f, s.at(s.caster).y});
        s.sim->step();
    }
    CHECK(s.at(s.caster).x < 44.0f);
}

TEST_CASE("dimensional door: the two of an execution stay on one side") {
    for (const bool busy : {false, true}) {
        DoorScene s;
        s.open(44.5f, 80.5f, 130.5f, 60.5f);
        s.steps(14);
        s.put(s.caster, 43.0f, 80.5f);
        s.sim->step();
        for (int i = 0; i < 30 && s.at(s.caster).x < 100.0f; ++i) {
            if (busy) {
                s.reg().emplace_or_replace<ExecutionVictim>(s.caster);
            }
            s.put(s.caster, s.at(s.caster).x + 0.1f, 80.5f);
            s.sim->step();
        }
        CHECK((s.at(s.caster).x > 100.0f) == !busy);
    }
}

TEST_CASE("dimensional door: out of one in the sky they fall") {
    DoorScene s;
    s.sim->submit(ControlPawnCommand{s.caster});
    s.sim->step();
    s.open(43.5f, 80.5f, 90.5f, 60.5f, 6.0f);
    s.steps(14);
    float high = 0.0f;
    for (int i = 0; i < 60; ++i) {
        s.sim->submit(DirectMoveCommand{s.caster, s.at(s.caster).x + 0.12f, s.at(s.caster).y});
        s.sim->step();
        if (s.at(s.caster).x > 80.0f) {
            high = std::max(high, s.sim->parkour().feetZ(s.caster) - 10.0f);
        }
    }
    s.steps(60);
    CHECK(high > 4.5f);
    CHECK(s.at(s.caster).x > 85.0f);
    CHECK(s.sim->parkour().feetZ(s.caster) == doctest::Approx(10.0f).epsilon(0.02));
}

TEST_CASE("dimensional door: shots, crates and thrown people go through") {
    DoorScene s;
    const Entity target = s.person(100.5f, 60.5f);
    s.open(60.5f, 80.5f, 90.5f, 60.5f);
    s.steps(14);
    PortalSystem& portals = s.sim->portals();
    float x = 50.0f, y = 80.5f, z = 11.2f;
    int level = 0;
    CHECK(portals.carry(x, y, z, 75.0f, 80.5f, 11.2f, 1.0f, level));
    CHECK(x == doctest::Approx(89.03f).epsilon(0.002));
    CHECK(y == doctest::Approx(60.5f));
    CHECK(z == doctest::Approx(11.2f));
    x = 50.0f;
    y = 80.5f;
    CHECK(!portals.carry(x, y, z, 75.0f, 80.5f, 11.2f, 0.2f, level));  // it meets something first
    // A crate.
    const Entity gun = s.spawn("Gun_Autopistol", 56.5f, 80.5f);
    DOOR_REQUIRE(s.sim->flung().fling(gun, 12.0f, 0.0f, 3.0f, s.caster));
    CHECK(s.told("through", gun, 60));
    s.steps(60);
    CHECK(s.at(gun).x > 88.0f);
    // A person flung at it.
    DoorScene t;
    const Entity body = t.person(54.5f, 80.5f);
    t.open(60.5f, 80.5f, 90.5f, 60.5f);
    t.steps(14);
    DOOR_REQUIRE(t.sim->thrown().fling(body, 9.0f, 0.0f, 3.0f, 1.0f, ThrowCause::Blow, t.caster));
    CHECK(t.told("through", body, 60));
    t.steps(40);
    CHECK(t.at(body).x > 88.0f);
    (void)target;
}

TEST_CASE("dimensional door: eyes don't get past it") {
    DoorScene s;
    const Viewpoint from{50.5f, 80.5f, 0, Stance::Standing}, to{75.5f, 80.5f, 0, Stance::Standing};
    CHECK(s.sim->mapRules().cover().lineOfSight(from, to));
    s.open(62.5f, 80.5f, 120.5f, 60.5f);
    s.steps(15);
    CHECK(!s.sim->mapRules().cover().lineOfSight(from, to));
    CHECK(s.sim->mapRules().cover().lineOfSight(Viewpoint{50.5f, 84.5f, 0, Stance::Standing}, Viewpoint{75.5f, 84.5f, 0, Stance::Standing}));
    s.steps(240);
    CHECK(s.sim->mapRules().cover().lineOfSight(from, to));
}

TEST_CASE("dimensional door: water runs through it") {
    DoorScene s;
    // A basin with a metre and more of water, and the door in it.
    s.wall(58, 78, 66, 78);
    s.wall(58, 86, 66, 86);
    s.wall(58, 79, 58, 85);
    s.wall(66, 79, 66, 85);
    s.sim->step();
    for (int y = 79; y <= 85; ++y) {
        for (int x = 59; x <= 65; ++x) {
            CHECK(s.sim->flood().pour(CellPos{x, y, 0}, 1200.0f));
        }
    }
    s.steps(30);
    const double before = s.sim->flood().totalM3();
    s.open(62.5f, 82.5f, 100.5f, 40.5f, 5.0f);
    s.steps(120);
    double there = 0.0;
    for (int y = 20; y <= 60; ++y) {
        for (int x = 80; x <= 120; ++x) {
            there += static_cast<double>(s.sim->flood().depth(CellPos{x, y, 0}));
        }
    }
    CHECK(there > 5.0);
    CHECK(s.sim->flood().depth(CellPos{62, 82, 0}) < 1.1f);
    CHECK(s.sim->flood().totalM3() + s.sim->flood().lostM3() == doctest::Approx(before).epsilon(0.03));
}

TEST_CASE("dimensional door: people take it when it is the shorter way, and only if they get there in time") {
    DoorScene s;
    const Entity walker = s.person(44.5f, 90.5f);
    s.sim->submit(MoveOrderCommand{walker, CellPos{150, 90, 0}});
    s.steps(10);
    s.open(50.5f, 90.5f, 140.5f, 90.5f);
    CHECK(s.told("way", walker, 40));
    CHECK(s.told("through", walker, 150));
    s.steps(150);
    CHECK(std::hypot(s.at(walker).x - 150.5f, s.at(walker).y - 90.5f) < 4.0f);
    // Too far off to be there before it shuts: on foot, all the way.
    DoorScene t;
    const Entity late = t.person(20.5f, 90.5f);
    t.sim->submit(MoveOrderCommand{late, CellPos{170, 90, 0}});
    t.steps(10);
    t.open(90.5f, 90.5f, 160.5f, 90.5f);
    CHECK(!t.told("way", late, 200));
}

TEST_CASE("dimensional door: an order to a place no feet reach goes through it") {
    DoorScene s;
    s.wall(100, 0, 100, 191);
    s.sim->step();
    const Entity walker = s.person(60.5f, 90.5f);
    s.sim->submit(MoveOrderCommand{walker, CellPos{130, 90, 0}});
    s.steps(90);
    CHECK(s.at(walker).x < 70.0f);
    s.open(66.5f, 90.5f, 124.5f, 90.5f);
    s.steps(14);
    s.sim->submit(MoveOrderCommand{walker, CellPos{130, 90, 0}});
    CHECK(s.told("through", walker, 180));
    s.steps(90);
    CHECK(s.at(walker).x > 120.0f);
    CHECK(s.at(walker).level == 0);
}

TEST_CASE("dimensional door: a big beast walks on, one pair at a time, and a save goes on the same") {
    DoorScene s;
    const Entity beast = s.spawn("Elephant", 62.5f, 80.5f);
    s.sim->step();
    s.put(beast, 58.5f, 80.5f);
    s.open(62.5f, 80.5f, 120.5f, 60.5f);
    s.steps(14);
    s.put(beast, 62.0f, 80.5f);
    s.steps(3);
    CHECK(s.at(beast).x < 90.0f);
    const Entity walker = s.person(44.5f, 60.5f);
    s.sim->submit(MoveOrderCommand{walker, CellPos{150, 60, 0}});
    s.steps(8);
    s.open(50.5f, 60.5f, 140.5f, 60.5f);
    s.steps(12);
    CHECK(s.sim->portals().pairs().size() == 1);
    CHECK(s.sim->portals().pairs().front().end[0].x == 50.5f);
    s.steps(12);
    SaveLoadResult loaded = loadSim(saveSim(*s.sim), doorTestDefs());
    CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
    DOOR_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    for (int cy = 0; cy < 192; ++cy) {  // heights come from the seed, not from the save: flat again as the scene made them
        for (int cx = 0; cx < 192; ++cx) {
            loaded.sim->editMap().setGroundHeight(CellPos{cx, cy, 0}, 10.0f);
        }
    }
    for (int i = 0; i < 240; ++i) {
        s.sim->step();
        loaded.sim->step();
    }
    CHECK(loaded.sim->stateHash() == s.sim->stateHash());
    CHECK(s.at(walker).x > 135.0f);
}
