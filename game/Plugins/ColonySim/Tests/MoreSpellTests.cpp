// Knell, Frostbolt, Starless maw and Blink (sneed 2026-12-26, docs/design/abilities.md).

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Cover.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Frost.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/UpperFloors.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define MORE_REQUIRE(...)                                   \
    do {                                                    \
        const bool moreOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(moreOk, #__VA_ARGS__);                \
        if (!moreOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> moreTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct MoreScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    explicit MoreScene(float x = 40.5f, float y = 40.5f) {
        sim = std::make_unique<Sim>(SimSettings{7, 128, 0, 0, true}, moreTestDefs());
        sim->spares().friends = false;  // the people struck here are colonists
        for (int cy = 0; cy < 128; ++cy) {
            for (int cx = 0; cx < 128; ++cx) {
                sim->plants().remove(CellPos{cx, cy, 0});
            }
        }
        caster = spawn("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(caster);
        sim->step();
        sim->submit(DraftCommand{caster, true});
        for (const char* key : {"Knell", "Frostbolt", "StarlessMaw", "Blink"}) {
            order(AbilityAction::Grant, key, 0, 0);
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
    Entity stand(float x, float y) const {
        const Entity e = spawn("Human", x, y);
        (void)reg().get_or_emplace<Colonist>(e);
        sim->submit(DraftCommand{e, true});
        sim->step();
        put(e, x, y);
        reg().get<Posture>(e).facingX = 1.0f;
        reg().get<Posture>(e).facingY = 0.0f;
        return e;
    }
    void order(AbilityAction action, const char* key, float ax, float ay, float az = -1.0e9f, Entity lock = kNoEntity, bool open = false) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = key;
        c.target = lock;
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = az > -1.0e8f ? az : action == AbilityAction::Grant ? 0.0f : sim->map().heightAt(ax, ay);
        c.open = open;
        sim->submit(c);
    }
    int until(const char* what, int most, Event* found = nullptr) const {
        for (int i = 1; i <= most; ++i) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::Spell && e.message == what) {
                    if (found != nullptr) {
                        *found = e;
                    }
                    return i;
                }
            }
        }
        return -1;
    }
    void steps(int n) const {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
    }
    float hurt(Entity e, const char* hediff = nullptr) const {
        float sum = 0.0f;
        for (const Injury& i : reg().get<Health>(e).injuries) {
            sum += hediff == nullptr || sim->defs().get(i.hediff).defName() == hediff ? i.severity : 0.0f;
        }
        return sum;
    }
    const Position& at(Entity e) const { return reg().get<Position>(e); }
    // Goes on the same after a save.
    bool sameAfterSave(int more) const {
        SaveLoadResult loaded = loadSim(saveSim(*sim), moreTestDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        if (loaded.sim == nullptr) {
            return false;
        }
        bool same = loaded.sim->stateHash() == sim->stateHash();
        for (int i = 0; i < more; ++i) {
            sim->step();
            loaded.sim->step();
        }
        same = same && loaded.sim->stateHash() == sim->stateHash();
        return same;
    }
};

}  // namespace

TEST_CASE("Knell: three pulses in half a second, nearly at once, that throw a person and hurt like a blow") {
    MoreScene s;
    const Entity foe = s.stand(52.5f, 40.5f);
    const float mana = s.sim->abilities().state(s.caster)->mana;
    s.order(AbilityAction::Cast, "Knell", 52.5f, 40.5f, s.sim->map().heightAt(52.5f, 40.5f) + 1.2f, foe);
    int first = 0, last = 0, pulses = 0, knocks = 0;
    bool flew = false;
    for (int i = 1; i <= 60; ++i) {
        s.sim->step();
        for (const Event& e : s.sim->events()) {
            if (e.type == EventType::Spell && e.message == "pulse") {
                first = first == 0 ? i : first;
                last = i;
                ++pulses;
            }
            knocks += e.type == EventType::Spell && e.message == "knock" ? 1 : 0;
        }
        flew = flew || s.reg().all_of<Thrown>(foe);
    }
    CHECK(pulses == 3);
    CHECK(first <= 10);
    CHECK(last - first == 10);
    CHECK(knocks >= 1);
    CHECK(flew);
    CHECK(s.at(foe).x > 54.5f);
    CHECK(s.hurt(foe) > 6.0f);
    CHECK(s.hurt(foe, "Burn") == doctest::Approx(0.0f));
    CHECK(s.sim->abilities().state(s.caster)->mana < mana - 8.0f);
    CHECK(s.sim->abilities().state(s.caster)->mana > mana - 11.0f);
    CHECK(s.sim->spells().balls().empty());
    CHECK(s.sim->spells().castOf(s.caster) == nullptr);
}

TEST_CASE("Knell: all three on one target; each finds them where the last one threw them and shoves them on") {
    for (const float far : {5.0f, 9.0f, 16.0f, 24.0f}) {
        CAPTURE(far);
        MoreScene s;
        const Entity foe = s.stand(40.5f + far, 40.5f);
        s.order(AbilityAction::Cast, "Knell", 40.5f + far, 40.5f);
        for (int i = 0; i < 3; ++i) {
            s.order(AbilityAction::Mark, "Knell", 0, 0, 0.0f, foe);
        }
        const auto pace = [&]() {
            const Thrown* t = s.reg().try_get<Thrown>(foe);
            return t == nullptr ? 0.0f : t->vx * 30.0f;
        };
        int hits = 0;
        float before = 0.0f;
        for (int i = 0; i < 60; ++i) {
            s.sim->step();
            for (const Event& e : s.sim->events()) {
                if (e.type == EventType::Spell && e.message == "knock") {
                    CHECK(e.amount == doctest::Approx(1.0f));  // a person, not the ground behind them
                    ++hits;
                    CHECK(pace() > before + 1.5f);  // a new shove on top of what is left of the last
                }
            }
            before = pace();
            if (i == 12) {
                CHECK(s.sameAfterSave(0));
            }
        }
        CHECK(hits == 3);
        CHECK(s.at(foe).x > 40.5f + far + 3.0f);
    }
}

TEST_CASE("Knell: weight decides how far they go") {
    bool flew[2] = {false, false};
    float went = 0.0f;
    int k = 0;
    for (const char* who : {"Human", "Elephant"}) {
        MoreScene s;
        INFO(who);
        const Entity foe = k == 0 ? s.stand(48.5f, 40.5f) : s.spawn(who, 48.5f, 40.5f);
        s.steps(1);
        s.put(foe, 48.5f, 40.5f);
        s.order(AbilityAction::Cast, "Knell", 48.5f, 40.5f, s.sim->map().heightAt(48.5f, 40.5f) + 1.0f, foe);
        MORE_REQUIRE(s.until("knock", 40) > 0);
        for (int i = 0; i < 25; ++i) {
            s.steps(1);
            flew[k] = flew[k] || s.reg().all_of<Thrown>(foe);
        }
        went = k == 0 ? s.at(foe).x - 48.5f : went;
        CHECK(s.hurt(foe) > 2.0f);
        ++k;
    }
    CHECK(flew[0]);
    CHECK(went > 1.5f);
    CHECK(!flew[1]);  // (hurt, it may well run)
}

TEST_CASE("Knell and Frostbolt: a field takes all of it, push and cold too") {
    for (const char* key : {"Knell", "Frostbolt"}) {
        CAPTURE(std::string(key));
        MoreScene s;
        const Entity foe = s.stand(50.5f, 40.5f);
        int bolts = 0;
        s.sim->spells().setDomes([&bolts](float x0, float, float, float x1, float, float, Entity, float, bool bolt, float& t) {
            if (x0 > 49.2f || x1 < 49.2f) {
                return false;
            }
            bolts += bolt ? 1 : 0;
            t = (49.2f - x0) / (x1 - x0);
            return true;
        });
        s.order(AbilityAction::Cast, key, 50.5f, 40.5f, s.sim->map().heightAt(50.5f, 40.5f) + 1.1f, foe);
        s.steps(35);
        s.order(AbilityAction::Release, key, 50.5f, 40.5f, s.sim->map().heightAt(50.5f, 40.5f) + 1.1f, foe);
        s.steps(40);
        CHECK(bolts == (std::string(key) == "Knell" ? 3 : 1));
        CHECK(s.hurt(foe) == doctest::Approx(0.0f));
        CHECK(!s.reg().all_of<Thrown>(foe));
        CHECK(s.at(foe).x == doctest::Approx(50.5f).epsilon(0.01));
        CHECK(s.sim->spells().balls().empty());
    }
}

TEST_CASE("Knell: marked, each pulse goes for its own; one who is gone meanwhile is no trouble") {
    MoreScene s;
    const Entity foes[3] = {s.stand(50.5f, 34.5f), s.stand(52.5f, 41.5f), s.stand(50.5f, 47.5f)};
    s.order(AbilityAction::Cast, "Knell", 52.5f, 41.5f);
    for (const Entity foe : foes) {
        s.order(AbilityAction::Mark, "Knell", 0, 0, 0.0f, foe);
    }
    s.steps(45);
    for (const Entity foe : foes) {
        CHECK(s.hurt(foe) > 2.0f);
    }

    MoreScene t;
    const Entity stays = t.stand(50.5f, 36.5f);
    const Entity goes = t.stand(50.5f, 44.5f);
    t.order(AbilityAction::Cast, "Knell", 50.5f, 40.5f);
    t.order(AbilityAction::Mark, "Knell", 0, 0, 0.0f, stays);
    t.order(AbilityAction::Mark, "Knell", 0, 0, 0.0f, goes);
    t.steps(3);
    t.sim->things().destroy(goes);
    t.steps(45);
    CHECK(t.hurt(stays) > 2.0f);
    CHECK(t.sim->spells().castOf(t.caster) == nullptr);
}

TEST_CASE("Knell: sends loose things flying") {
    MoreScene s;
    const Entity pistol = s.spawn("Gun_Autopistol", 47.5f, 40.5f);
    s.order(AbilityAction::Cast, "Knell", 47.5f, 40.5f, s.sim->map().heightAt(47.5f, 40.5f) + 0.05f);
    s.steps(60);
    for (int i = 0; i < 200 && s.sim->flung().find(pistol) != nullptr; ++i) {
        s.steps(1);
    }
    MORE_REQUIRE(s.reg().valid(pistol) && s.reg().all_of<Position>(pistol));
    CHECK(s.at(pistol).x > 49.0f);
}

TEST_CASE("Frostbolt: grows, flies straight and fast, stabs, then shuts them in ice") {
    MoreScene s;
    const Entity foe = s.stand(62.5f, 40.5f);
    const Entity beside = s.stand(62.5f, 44.5f);
    const SpellNumbers& n = *s.sim->spells().numbers("Frostbolt");
    const float z = s.sim->map().heightAt(62.5f, 40.5f) + 1.1f;
    const ThrowPath p = s.sim->spells().path(s.caster, n, 1.0f, 62.5f, 40.5f, z, false, foe);
    MORE_REQUIRE(p.points.size() > 3);
    CHECK(p.reaches);
    CHECK(p.hit == foe);
    // On one line from the hand to them.
    const ThrowPath::Point a = p.points.front(), b = p.points.back(), m = p.points[p.points.size() / 2];
    const float t = (m.x - a.x) / (b.x - a.x);
    CHECK(std::fabs(a.z + (b.z - a.z) * t - m.z) < 0.02f);
    s.order(AbilityAction::Cast, "Frostbolt", 62.5f, 40.5f, z, foe);
    s.order(AbilityAction::Release, "Frostbolt", 62.5f, 40.5f, z, foe);
    const int away = s.until("away", 60);
    CHECK(away >= 22);  // it is full grown before it goes, however early it is let go
    CHECK(away <= 32);
    Event hit;
    const int flight = s.until("shatter", 40, &hit);
    CHECK(flight > 8);
    CHECK(flight < 18);  // 22 metres: a fireball takes twice that
    CHECK(hit.amount == doctest::Approx(1.0f));
    s.steps(12);
    CHECK(s.hurt(foe, "Frostbite") > 5.0f);
    MORE_REQUIRE(s.sim->frost().find(foe) != nullptr);
    CHECK(s.sim->frost().find(foe)->stepsLeft > 60);
    CHECK(s.reg().all_of<Stunned>(foe));
    CHECK(s.sim->frost().find(beside) == nullptr);
    CHECK(s.hurt(beside) == doctest::Approx(0.0f));
}

TEST_CASE("Frostbolt: spent at the end of its reach; a wall takes it") {
    MoreScene s;
    s.order(AbilityAction::Cast, "Frostbolt", 1.0f, 0.0f, 0.4f, kNoEntity, true);
    s.order(AbilityAction::Release, "Frostbolt", 1.0f, 0.0f, 0.4f, kNoEntity, true);
    Event spent;
    MORE_REQUIRE(s.until("spent", 90, &spent) > 0);
    CHECK(std::hypot(spent.x - 40.5f, spent.y - 40.5f) > 30.0f);
    CHECK(std::hypot(spent.x - 40.5f, spent.y - 40.5f) < 39.0f);

    MoreScene w;
    const Entity foe = w.stand(50.5f, 40.5f);
    for (int y = 37; y <= 43; ++y) {
        w.spawn("Wall", 46.5f, static_cast<float>(y) + 0.5f);
    }
    w.steps(2);
    w.order(AbilityAction::Cast, "Frostbolt", 50.5f, 40.5f, w.sim->map().heightAt(50.5f, 40.5f) + 1.0f, foe);
    w.order(AbilityAction::Release, "Frostbolt", 50.5f, 40.5f, w.sim->map().heightAt(50.5f, 40.5f) + 1.0f, foe);
    MORE_REQUIRE(w.until("shatter", 90) > 0);
    w.steps(15);
    CHECK(w.sim->frost().find(foe) == nullptr);
    CHECK(w.hurt(foe) == doctest::Approx(0.0f));
}

TEST_CASE("Starless maw: blinds everyone but the caster's side, bites with cold, drags at the legs, and is gone after a while") {
    MoreScene s;
    const Entity in = s.stand(52.5f, 40.5f);
    const Entity foe = s.spawn("Human", 53.5f, 41.5f);
    s.reg().emplace_or_replace<Faction>(foe, Faction{2});
    const Entity out = s.stand(52.5f, 50.5f);
    s.order(AbilityAction::Cast, "StarlessMaw", 52.5f, 40.5f);
    const int open = s.until("open", 60);
    CHECK(open >= 26);
    CHECK(open <= 34);
    s.steps(12);
    MORE_REQUIRE(s.sim->spells().zones().size() == 1);
    Cover& cover = const_cast<Map&>(s.sim->map()).cover();
    const auto sees = [&](float x0, float y0, float x1, float y1, uint32_t side) {
        return cover.lineOfSight(Viewpoint{x0, y0, 0, Stance::Standing, 0.0f, side}, Viewpoint{x1, y1, 0, Stance::Standing});
    };
    CHECK_FALSE(sees(40.5f, 40.5f, 52.5f, 40.5f, 2));  // into it
    CHECK_FALSE(sees(52.5f, 40.5f, 40.5f, 40.5f, 2));  // out of it
    CHECK_FALSE(sees(42.5f, 40.5f, 64.5f, 40.5f, 2));  // through it
    CHECK_FALSE(sees(51.0f, 38.5f, 53.5f, 42.5f, 2));  // and inside it
    CHECK(sees(42.5f, 50.5f, 64.5f, 50.5f, 2));        // past it
    CHECK(sees(40.5f, 40.5f, 52.5f, 40.5f, 1));        // the caster's own see on
    CHECK(sees(42.5f, 40.5f, 64.5f, 40.5f, 1));
    CHECK(cover.lineOfSight(Viewpoint{42.5f, 40.5f, 0, Stance::Standing, 0.0f, 2}, Viewpoint{64.5f, 40.5f, 0, Stance::Standing}, true));  // hidden, not covered

    const float whole = s.sim->spells().moveFactor(out);
    CHECK(whole == doctest::Approx(1.0f));
    s.put(in, 52.5f, 40.5f);
    s.put(foe, 53.5f, 41.5f);
    CHECK(s.sim->spells().moveFactor(in) == doctest::Approx(1.0f));   // the caster's own walk on
    CHECK(s.sim->spells().moveFactor(foe) == doctest::Approx(0.4f));  // 60% slower (sneed)
    for (int i = 0; i < 100; ++i) {
        s.put(in, 52.5f, 40.5f);
        s.sim->step();
    }
    CHECK(s.hurt(in, "Frostbite") > 3.0f);
    CHECK(s.hurt(out) == doctest::Approx(0.0f));
    CHECK(s.sameAfterSave(40));
    s.steps(200);
    CHECK(s.sim->spells().zones().size() == 1);  // twelve seconds, and 172 steps of them are gone
    s.steps(40);
    CHECK(s.sim->spells().zones().empty());
    CHECK(sees(42.5f, 40.5f, 64.5f, 40.5f, 2));
}

TEST_CASE("Starless maw: whoever is in it gets out if they can") {
    MoreScene s;
    const Entity in = s.stand(54.5f, 40.5f);
    s.order(AbilityAction::Cast, "StarlessMaw", 52.5f, 40.5f);
    MORE_REQUIRE(s.until("open", 60) > 0);
    s.steps(300);
    const Position& p = s.at(in);
    CHECK(std::hypot(p.x - 52.5f, p.y - 40.5f) > 5.5f);
}

TEST_CASE("Starless maw: machines hardly mind the cold; walls keep it out; not through a wall") {
    MoreScene s;
    const Entity man = s.stand(52.5f, 41.5f);
    const Entity machine = s.spawn("Mech_Centipede", 52.5f, 39.5f);
    for (int y = 30; y <= 50; ++y) {
        s.spawn("Wall", 55.5f, static_cast<float>(y) + 0.5f);
    }
    const Entity sheltered = s.stand(57.5f, 40.5f);
    const AbilityDef& a = *s.sim->abilities().find("StarlessMaw");
    std::string why;
    int level = 0;
    float z = s.sim->map().heightAt(57.5f, 40.5f);
    CHECK_FALSE(s.sim->spells().canOpen(s.caster, a, 57.5f, 40.5f, z, level, why));
    CHECK(why == "something is in the way");
    CHECK_FALSE(s.sim->spells().canOpen(s.caster, a, 70.5f, 40.5f, z, level, why));
    CHECK(why == "out of range");
    s.order(AbilityAction::Cast, "StarlessMaw", 52.5f, 40.5f);
    MORE_REQUIRE(s.until("open", 60) > 0);
    for (int i = 0; i < 200; ++i) {
        s.put(man, 52.5f, 41.5f);
        s.put(machine, 52.5f, 39.5f);
        s.sim->step();
    }
    CHECK(s.hurt(man) > 8.0f);
    CHECK(s.hurt(machine) < 0.35f * s.hurt(man));
    CHECK(s.hurt(sheltered) == doctest::Approx(0.0f));
    CHECK(s.sim->spells().moveFactor(sheltered) == doctest::Approx(1.0f));
}

TEST_CASE("Blink: at once, as far as it goes that way; stopped by what stands there; the way shown is the way taken") {
    MoreScene s;
    const AbilityDef& a = *s.sim->abilities().find("Blink");
    BlinkWay way;
    std::string why;
    MORE_REQUIRE(s.sim->spells().blinkWay(s.caster, a, 1.0f, 0.0f, 0.0f, true, way, why));
    CHECK(way.x > 56.5f);
    CHECK(way.x < 59.0f);
    CHECK(std::fabs(way.y - 40.5f) < 0.6f);
    const float mana = s.sim->abilities().state(s.caster)->mana;
    s.order(AbilityAction::Cast, "Blink", 1.0f, 0.0f, 0.0f, kNoEntity, true);
    s.sim->step();
    CHECK(s.at(s.caster).x == doctest::Approx(way.x));
    CHECK(s.at(s.caster).y == doctest::Approx(way.y));
    CHECK(s.sim->abilities().state(s.caster)->mana < mana - 9.0f);
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    MORE_REQUIRE(snap.blinks.size() == 1);
    CHECK(snap.blinks[0].way.size() > 10);
    s.order(AbilityAction::Cast, "Blink", -1.0f, 0.0f, 0.0f, kNoEntity, true);
    s.sim->step();
    CHECK(s.at(s.caster).x > 56.0f);  // it needs its wait
    s.steps(60);
    s.sim->writeSnapshot(snap);
    CHECK(snap.blinks.empty());

    MoreScene w;
    for (int y = 20; y <= 60; ++y) {
        w.spawn("Wall", 48.5f, static_cast<float>(y) + 0.5f);
    }
    w.steps(2);
    MORE_REQUIRE(w.sim->spells().blinkWay(w.caster, a, 1.0f, 0.0f, 0.0f, true, way, why));
    CHECK(way.x < 48.0f);
    CHECK(way.x > 46.0f);
    // A place beyond the wall: as near as it gets on this side.
    MORE_REQUIRE(w.sim->spells().blinkWay(w.caster, a, 51.5f, 40.5f, w.sim->map().heightAt(51.5f, 40.5f), false, way, why));
    CHECK(way.x < 48.0f);
}

TEST_CASE("Blink: never onto somebody, and not while knocked silly") {
    MoreScene s;
    const Entity other = s.stand(50.5f, 40.5f);
    const AbilityDef& a = *s.sim->abilities().find("Blink");
    BlinkWay way;
    std::string why;
    MORE_REQUIRE(s.sim->spells().blinkWay(s.caster, a, 50.5f, 40.5f, s.sim->map().heightAt(50.5f, 40.5f), false, way, why));
    CHECK(std::hypot(way.x - s.at(other).x, way.y - s.at(other).y) > 0.6f);
    CHECK(std::hypot(way.x - 50.5f, way.y - 40.5f) < 2.0f);
    s.reg().emplace_or_replace<Stunned>(s.caster, Stunned{20});
    s.order(AbilityAction::Cast, "Blink", 1.0f, 0.0f, 0.0f, kNoEntity, true);
    s.sim->step();
    CHECK(s.at(s.caster).x < 42.0f);
}

TEST_CASE("Blink: up the stairs when they look up them, and only where there is a way") {
    for (const bool stairs : {true, false}) {
        MoreScene s(18.5f, 5.5f);
        Sim& sim = *s.sim;
        for (int y = 10; y <= 16; ++y) {
            for (int x = 10; x <= 16; ++x) {
                if ((x == 10 || x == 16 || y == 10 || y == 16) && !(x == 13 && y == 10)) {
                    s.spawn("Wall", static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
                }
            }
        }
        sim.rooms().update();
        for (int y = 9; y <= 17; ++y) {
            for (int x = 9; x <= 18; ++x) {
                CHECK(sim.upperFloors().lay(CellPos{x, y, 1}));
            }
        }
        sim.rooms().update();
        if (stairs) {
            MORE_REQUIRE(sim.things().spawn("Stairs", CellPos{18, 10, 0}, 1, Rot4::North) != kNoEntity);
        }
        sim.step();
        s.put(s.caster, 18.5f, 5.5f);
        const AbilityDef& a = *sim.abilities().find("Blink");
        BlinkWay way;
        std::string why;
        // Up at about the slope of the stairs.
        const bool any = sim.spells().blinkWay(s.caster, a, 0.0f, 1.0f, 0.36f, true, way, why);
        CAPTURE(stairs);
        if (stairs) {
            MORE_REQUIRE(any);
            CHECK(way.level == 1);
            s.order(AbilityAction::Cast, "Blink", 0.0f, 1.0f, 0.36f, kNoEntity, true);
            sim.step();
            CHECK(s.at(s.caster).level == 1);
            s.steps(30);
            CHECK(s.at(s.caster).level == 1);
        } else if (any) {
            CHECK(way.level == 0);
        }
    }
}

TEST_CASE("More spells: a saved game goes on the same in the middle of each") {
    MoreScene s;
    const Entity foe = s.stand(50.5f, 40.5f);
    s.order(AbilityAction::Cast, "Knell", 50.5f, 40.5f);
    s.order(AbilityAction::Mark, "Knell", 0, 0, 0.0f, foe);
    s.steps(9);
    MORE_REQUIRE(s.sim->spells().castOf(s.caster) != nullptr);
    CHECK(s.sameAfterSave(40));
    s.order(AbilityAction::Cast, "StarlessMaw", 50.5f, 44.5f);
    s.steps(20);
    CHECK(s.sameAfterSave(30));
    s.steps(20);
    s.order(AbilityAction::Cast, "Frostbolt", 50.5f, 40.5f);
    s.steps(25);
    CHECK(s.sameAfterSave(30));
}
