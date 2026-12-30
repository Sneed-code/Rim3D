// Chain lightning and Flight (sneed 2026-12-27, docs/design/abilities.md).

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Flight.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Levitate.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define CHAIN_REQUIRE(...)                                   \
    do {                                                     \
        const bool chainOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(chainOk, #__VA_ARGS__);                \
        if (!chainOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> airTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct AirScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    explicit AirScene(float x = 40.5f, float y = 40.5f) {
        sim = std::make_unique<Sim>(SimSettings{7, 128, 0, 0, true}, airTestDefs());
        sim->spares().friends = false;  // the people struck here are colonists
        for (int cy = 0; cy < 128; ++cy) {
            for (int cx = 0; cx < 128; ++cx) {
                sim->plants().remove(CellPos{cx, cy, 0});
            }
        }
        caster = spawn("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(caster);
        (void)reg().get_or_emplace<Worker>(caster);  // or nobody can take control of them
        sim->step();
        sim->submit(ControlPawnCommand{caster});
        for (const char* key : {"ChainLightning", "Flight", "Blink", "Fireball"}) {
            order(AbilityAction::Grant, key);
        }
        sim->step();
        put(caster, x, y);
    }
    entt::registry& reg() const { return sim->things().registry(); }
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
    // Somebody of the raiders' side who just stands there.
    Entity foe(float x, float y, const char* def = "Human") const {
        const Entity e = spawn(def, x, y);
        reg().emplace_or_replace<Faction>(e, Faction{2});
        reg().get<Posture>(e).facingX = 0.0f;
        reg().get<Posture>(e).facingY = 1.0f;
        return e;
    }
    void order(AbilityAction action, const char* key, float ax = 0.0f, float ay = 0.0f, float az = 0.0f, Entity lock = kNoEntity, bool open = false) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = key;
        c.target = lock;
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = az;
        c.open = open;
        sim->submit(c);
    }
    void fly(float x, float y, float z, bool fast = false) const {
        AbilityCommand c;
        c.action = AbilityAction::Fly;
        c.pawn = caster;
        c.x = x;
        c.y = y;
        c.z = z;
        c.open = fast;
        sim->submit(c);
    }
    std::vector<Event> until(const char* what, int most) const {
        std::vector<Event> all;
        for (int i = 0; i < most; ++i) {
            sim->step();
            bool met = false;
            for (const Event& e : sim->events()) {
                if (e.type == EventType::Spell) {
                    all.push_back(e);
                    met = met || e.message == what;
                }
            }
            if (met) {
                break;
            }
        }
        return all;
    }
    // The harm of the last chain, in the order it ran.
    std::vector<ChainSeen::Point> links() const {
        if (sim->spells().chains().empty()) {
            return {};
        }
        std::vector<ChainSeen::Point> out = sim->spells().chains().back().points;
        out.erase(out.begin());
        return out;
    }
    std::vector<ChainSeen::Point> strike(float ax = 1.0f, float ay = 0.0f, Entity lock = kNoEntity) const {
        order(AbilityAction::Cast, "ChainLightning", ax, ay, 0.0f, lock, true);
        until("chain", 90);
        return links();
    }
    void rise() const {
        order(AbilityAction::Cast, "Flight", 1.0f, 0.0f, 0.0f, kNoEntity, true);
        until("rises", 60);
    }
    const Levitating* air() const { return sim->levitate().of(caster); }
    float health(Entity e) const { return sim->abilities().hitPoints(e); }
    void run(int steps) const {
        for (int i = 0; i < steps; ++i) {
            sim->step();
        }
    }
};

}  // namespace

TEST_CASE("Chain lightning: the first and four more, each fifteen percent weaker, nobody twice, thirty mana") {
    AirScene s;
    std::vector<Entity> foes;
    for (int i = 0; i < 7; ++i) {
        foes.push_back(s.foe(50.5f + 7.0f * static_cast<float>(i), 40.5f + (i % 2 == 0 ? 0.0f : 3.0f)));
    }
    const float mana = s.sim->abilities().state(s.caster)->mana;
    const std::vector<ChainSeen::Point> hit = s.strike();
    CHAIN_REQUIRE(hit.size() == 5);
    CHECK(s.sim->abilities().state(s.caster)->mana == doctest::Approx(mana - 30.0f).epsilon(0.02));
    float damage = 45.0f;
    for (size_t i = 0; i < hit.size(); ++i) {
        CHECK(hit[i].thing == foes[i]);  // the nearest each time
        CHECK(hit[i].damage == doctest::Approx(damage));
        damage *= 0.85f;
    }
    CHECK(s.health(foes[0]) < s.health(foes[6]) - 15.0f);
    CHECK(s.health(foes[4]) < s.health(foes[6]) - 5.0f);
    CHECK(s.health(foes[5]) == doctest::Approx(s.health(foes[6])));
    CHECK(s.sim->things().registry().all_of<Stunned>(foes[1]));
}

TEST_CASE("Chain lightning: ten metres from the last one and not a step further") {
    AirScene s;
    const Entity a = s.foe(50.5f, 40.5f);
    const Entity b = s.foe(59.5f, 40.5f);
    s.foe(70.5f, 40.5f);
    const std::vector<ChainSeen::Point> hit = s.strike();
    CHAIN_REQUIRE(hit.size() == 2);
    CHECK(hit[0].thing == a);
    CHECK(hit[1].thing == b);
}

TEST_CASE("Chain lightning: never the colony's own, nor calm animals") {
    AirScene s;
    const Entity first = s.foe(50.5f, 40.5f);
    const Entity friendly = s.spawn("Human", 52.5f, 40.5f);
    (void)s.reg().get_or_emplace<Colonist>(friendly);
    s.spawn("Muffalo", 53.5f, 43.5f);
    const Entity next = s.foe(58.5f, 40.5f);
    const float was = s.health(friendly);
    const std::vector<ChainSeen::Point> hit = s.strike();
    CHAIN_REQUIRE(hit.size() == 2);
    CHECK(hit[0].thing == first);
    CHECK(hit[1].thing == next);
    CHECK(s.health(friendly) == doctest::Approx(was));
}

TEST_CASE("Chain lightning: walls stop it, first and between") {
    AirScene s;
    s.foe(50.5f, 40.5f);
    s.foe(56.5f, 40.5f);
    for (int y = 30; y < 52; ++y) {
        s.sim->things().spawn("Wall", CellPos{53, y, 0}, 1);
    }
    s.sim->step();
    CHECK(s.strike().size() == 1);
    // Behind the wall there is nobody to strike at all, and nothing is lost by asking.
    AirScene t;
    t.foe(50.5f, 40.5f);
    for (int y = 30; y < 52; ++y) {
        t.sim->things().spawn("Wall", CellPos{46, y, 0}, 1);
    }
    t.sim->step();
    const float mana = t.sim->abilities().state(t.caster)->mana;
    CHECK(t.strike().empty());
    CHECK(t.sim->abilities().state(t.caster)->mana >= mana - 0.01f);
}

TEST_CASE("Chain lightning: the one it was meant for dies or leaves the map first") {
    AirScene s;
    const Entity a = s.foe(50.5f, 40.5f);
    const Entity b = s.foe(50.5f, 42.0f);
    s.order(AbilityAction::Cast, "ChainLightning", 1.0f, 0.0f, 0.0f, a, true);
    s.until("charge", 60);
    s.sim->things().destroy(a);
    s.until("chain", 60);
    const std::vector<ChainSeen::Point> hit = s.links();
    CHAIN_REQUIRE(hit.size() == 1);
    CHECK((hit[0].thing == b || hit[0].thing == kNoEntity));
}

TEST_CASE("Flight: up by itself, where they like, and gently down after twenty seconds") {
    AirScene s;
    const float mana = s.sim->abilities().state(s.caster)->mana;
    s.rise();
    CHAIN_REQUIRE(s.air() != nullptr);
    CHECK(s.sim->abilities().state(s.caster)->mana == doctest::Approx(mana - 25.0f).epsilon(0.03));
    CHECK(aloftNow(s.reg(), s.caster));
    s.run(45);
    CHECK(s.air()->room == doctest::Approx(1.3f).epsilon(0.15));
    // Up, then along, then hanging still.
    for (int i = 0; i < 90; ++i) {
        s.fly(0.0f, 0.0f, 1.0f);
        s.sim->step();
    }
    const float high = s.air()->room;
    CHECK(high > 9.0f);
    const float x = s.reg().get<Position>(s.caster).x;
    for (int i = 0; i < 60; ++i) {
        s.fly(1.0f, 0.0f, 0.0f, true);
        s.sim->step();
    }
    CHECK(s.reg().get<Position>(s.caster).x > x + 18.0f);
    s.fly(0.0f, 0.0f, 0.0f);
    s.run(60);
    const float stillX = s.reg().get<Position>(s.caster).x;
    s.run(30);
    CHECK(std::fabs(s.reg().get<Position>(s.caster).x - stillX) < 0.05f);
    CHECK(rideLift(s.reg(), s.caster) > 7.0f);
    const float whole = s.health(s.caster);
    // The end: felt three seconds before, then down on their feet unhurt.
    std::vector<Event> told = s.until("lands", 900);
    const auto at = [&](const char* what) { return std::find_if(told.begin(), told.end(), [&](const Event& e) { return e.message == what; }); };
    CHAIN_REQUIRE(at("warns") != told.end());
    CHAIN_REQUIRE(at("sinks") != told.end());
    CHAIN_REQUIRE(at("lands") != told.end());
    CHECK(s.air() == nullptr);
    s.run(30);
    CHECK(s.health(s.caster) >= whole - 0.01f);
    CHECK_FALSE(s.reg().any_of<Thrown, KnockedDown>(s.caster));
    CHECK(s.sim->abilities().state(s.caster)->known.at("Flight") > 500);  // the wait began when it was over
}

TEST_CASE("Flight: lasts twenty seconds") {
    AirScene s;
    s.rise();
    int steps = 0;
    while (s.air() != nullptr && s.air()->phase != LevitatePhase::Sink && steps < 2000) {
        s.sim->step();
        ++steps;
    }
    CHECK(steps >= 598);
    CHECK(steps <= 602);
}

TEST_CASE("Flight: from high up the ground is met slowly") {
    AirScene s;
    s.rise();
    for (int i = 0; i < 200; ++i) {
        s.fly(0.0f, 0.0f, 1.0f);
        s.sim->step();
    }
    CHECK(s.air()->room > 20.0f);
    s.fly(0.0f, 0.0f, 0.0f);
    s.order(AbilityAction::Land, "Flight");
    float last = 0.0f;
    float before = 1.0e6f;
    float jump = 0.0f;
    int steps = 0;
    while (s.air() != nullptr && steps++ < 900) {
        s.sim->step();
        if (const Levitating* l = s.air()) {
            last = l->vz;
            jump = std::max(jump, before - l->room > 100.0f ? 0.0f : std::fabs(before - l->room));
            before = l->room;
        }
    }
    CHECK(s.air() == nullptr);
    CHECK(last > -1.0f);
    CHECK(jump < 0.2f);  // never more than 6 m/s
    CHECK(steps < 450);
}

TEST_CASE("Flight: walls are walls, and a building can be flown over") {
    AirScene s;
    for (int y = 30; y < 52; ++y) {
        s.sim->things().spawn("Wall", CellPos{46, y, 0}, 1);
    }
    s.sim->step();
    s.rise();
    s.run(40);
    for (int i = 0; i < 90; ++i) {
        s.fly(1.0f, 0.0f, 0.0f);
        s.sim->step();
        CHECK(s.reg().get<Position>(s.caster).x < 46.0f);
    }
    for (int i = 0; i < 60; ++i) {
        s.fly(0.0f, 0.0f, 1.0f);
        s.sim->step();
    }
    for (int i = 0; i < 60; ++i) {
        s.fly(1.0f, 0.0f, 0.0f);
        s.sim->step();
    }
    CHECK(s.reg().get<Position>(s.caster).x > 48.0f);
    CHECK(s.air()->room > 2.0f);
}

TEST_CASE("Flight: other spells and a blink work up there") {
    AirScene s;
    s.sim->abilities().freeMana = true;
    const Entity foe = s.foe(55.5f, 40.5f);
    s.rise();
    for (int i = 0; i < 60; ++i) {
        s.fly(0.0f, 0.0f, 1.0f);
        s.sim->step();
    }
    s.fly(0.0f, 0.0f, 0.0f);
    s.run(30);
    const float z = s.air()->z;
    const std::vector<ChainSeen::Point> hit = s.strike(1.0f, 0.0f, foe);
    CHAIN_REQUIRE(hit.size() == 1);
    CHECK(hit[0].thing == foe);
    CHECK(s.sim->spells().chains().back().points.front().z > z + 0.5f);
    s.run(20);
    const float x = s.reg().get<Position>(s.caster).x;
    s.order(AbilityAction::Cast, "Blink", 0.0f, 1.0f, 0.5f, kNoEntity, true);
    s.sim->step();
    CHECK(s.reg().get<Position>(s.caster).x == doctest::Approx(x).epsilon(0.01));
    CHECK(s.reg().get<Position>(s.caster).y > 54.0f);
    CHECK(s.air()->z > z + 6.0f);
}

TEST_CASE("Flight: knocked senseless they fall") {
    AirScene s;
    s.rise();
    for (int i = 0; i < 90; ++i) {
        s.fly(0.0f, 0.0f, 1.0f);
        s.sim->step();
    }
    s.sim->submit(DamagePawnCommand{s.caster, "Blunt", 60.0f});
    for (int i = 0; i < 30 && s.air() != nullptr; ++i) {
        s.sim->step();
    }
    if (s.sim->things().registry().all_of<Health>(s.caster) && !s.sim->health().incapacitated(s.caster)) {
        CHECK(s.air() != nullptr);  // only a hard knock: still up
    } else {
        CHECK(s.air() == nullptr);
        s.run(200);
        CHECK(rideLift(s.reg(), s.caster) < 0.1f);
    }
}

TEST_CASE("Flight: a saved game goes on the same in the middle of it, and of a chain") {
    AirScene s;
    s.sim->abilities().freeMana = true;
    s.foe(56.5f, 40.5f);
    s.rise();
    for (int i = 0; i < 50; ++i) {
        s.fly(0.4f, -0.6f, 0.7f);
        s.sim->step();
    }
    s.order(AbilityAction::Cast, "ChainLightning", 1.0f, 0.3f, -0.2f, kNoEntity, true);
    s.run(4);
    const SaveLoadResult back = loadSim(saveSim(*s.sim), airTestDefs());
    CHECK_MESSAGE(back.sim != nullptr, back.error);
    CHAIN_REQUIRE(back.sim != nullptr);
    Sim* const loaded = back.sim.get();
    CHECK(loaded->stateHash() == s.sim->stateHash());
    for (int i = 0; i < 200; ++i) {
        s.sim->step();
        loaded->step();
    }
    CHECK(loaded->stateHash() == s.sim->stateHash());
}
