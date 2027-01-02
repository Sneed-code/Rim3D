// Shockwave, blast wave, dragon's breath (sneed 2026-12-28, docs/design/abilities.md): the front, whom it throws, what it lights.

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fire.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Surge.h"
#include "ColonySim/SurgeFront.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

// Checks without exceptions: says what failed and leaves the test.
#define SURGE_REQUIRE(...)                                   \
    do {                                                     \
        const bool surgeOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(surgeOk, #__VA_ARGS__);                \
        if (!surgeOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> surgeTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct SurgeScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    std::string spell;

    explicit SurgeScene(const char* ability, uint64_t seed = 7) : spell(ability) {
        sim = std::make_unique<Sim>(SimSettings{seed, 128, 0, 0, true}, surgeTestDefs());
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
        c.key = spell;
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
    // Casts it east. Once it is loose, on for so long.
    int go(int after) const {
        order(AbilityAction::Cast, 60.5f, 40.5f);
        const int took = until("blast", 40);
        CHECK(took > 0);
        steps(after);
        return took;
    }
    void spare(bool on) const {
        AbilityCommand c;
        c.action = AbilityAction::Spare;
        c.open = on;
        sim->submit(c);
    }
    float x(Entity e) const { return reg().valid(e) && reg().all_of<Position>(e) ? reg().get<Position>(e).x : -1.0f; }
    // The farthest anybody of them got from where they stood, looking on until they lie still.
    std::vector<float> thrownBy(const std::vector<Entity>& who, int most) const {
        std::vector<float> from;
        for (const Entity e : who) {
            from.push_back(x(e));
        }
        steps(most);
        for (size_t i = 0; i < who.size(); ++i) {
            from[i] = x(who[i]) - from[i];
        }
        return from;
    }
};

}  // namespace

TEST_CASE("surge: the front slows and weakens on its way, and its formulas agree") {
    SurgeShape s;
    float before = 0.0f;
    float fast = 1.0e9f;
    float force = 1.1f;
    for (int i = 1; i < 60; ++i) {
        const float t = static_cast<float>(i) / 30.0f;
        const float r = surge::frontAt(s, t);
        CHECK(r >= before);
        CHECK(r <= s.reach + 0.001f);
        if (r < s.reach) {
            CHECK(r - before <= fast + 1.0e-4f);
            CHECK(surge::timeAt(s, r) == doctest::Approx(t).epsilon(0.02));
            CHECK(surge::forceAt(s, r) <= force);
        }
        fast = r - before;
        force = surge::forceAt(s, r);
        before = r;
    }
    CHECK(before == doctest::Approx(s.reach));
    CHECK(surge::forceAt(s, s.reach * 0.98f) >= s.far * 0.9f);
    CHECK(surge::sideAt(s, 1.0f, 0.0f, 10.0f, 0.0f) == doctest::Approx(1.0f));
    CHECK(surge::sideAt(s, 1.0f, 0.0f, 0.0f, 10.0f) == doctest::Approx(0.0f));
}

TEST_CASE("shockwave: throws those near, shoves those far, leaves those beside and behind") {
    SurgeScene s("Shockwave");
    const Entity close = s.stand(43.5f, 40.5f);
    const Entity mid = s.stand(50.5f, 41.0f);
    const Entity far = s.stand(62.0f, 40.0f);
    const Entity aside = s.stand(41.5f, 47.5f);
    const Entity behind = s.stand(36.5f, 40.5f);
    const Entity gun = s.spawn("Gun_Autopistol", 45.5f, 42.5f);
    const float mana = s.sim->abilities().state(s.caster)->mana;
    const float gunAt = s.x(gun);
    const std::vector<Entity> all{close, mid, far, aside, behind, s.caster};
    const int took = s.go(0);
    CHECK(took >= 12);
    CHECK(took <= 26);
    CHECK(s.sim->abilities().state(s.caster)->mana < mana - 18.0f);
    s.steps(2);
    CHECK(s.reg().all_of<Thrown>(close));
    CHECK_FALSE(s.reg().all_of<Thrown>(far));  // it takes its time to get there
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    SURGE_REQUIRE(snap.surges.size() == 1);
    CHECK(snap.surges[0].kind == SurgeKind::Shock);
    CHECK(snap.surges[0].dx == doctest::Approx(1.0f).epsilon(0.01));
    s.steps(150);
    CHECK(s.x(close) > 47.5f);
    CHECK(s.x(mid) > 52.0f);
    CHECK(s.x(mid) - 50.5f < s.x(close) - 43.5f);  // weaker the further it goes
    CHECK(s.x(far) > 62.2f);
    CHECK(s.x(far) < 65.0f);
    CHECK(s.x(aside) == doctest::Approx(41.5f).epsilon(0.01));
    CHECK(s.x(behind) == doctest::Approx(36.5f).epsilon(0.01));
    CHECK(s.x(s.caster) == doctest::Approx(40.5f).epsilon(0.01));
    CHECK(s.x(gun) > gunAt + 2.0f);
    MESSAGE("thrown: near ", s.x(close) - 43.5f, " mid ", s.x(mid) - 50.5f, " far ", s.x(far) - 62.0f, " gun ", s.x(gun) - gunAt, " hurt ", s.hurt(close), " ", s.hurt(mid));
    CHECK_FALSE(s.reg().get<Health>(close).dead);
    CHECK(s.sim->surge().all().empty());
    const int left = s.sim->abilities().state(s.caster)->known.at("Shockwave");
    CHECK(left > 60);
    CHECK(left < 300);
}

TEST_CASE("shockwave: a stone wall keeps it off, a thin one close by comes down") {
    for (const bool stone : {true, false}) {
        SurgeScene s("Shockwave");
        const Entity foe = s.stand(46.5f, 40.5f);
        std::vector<Entity> walls;
        for (int y = 34; y <= 47; ++y) {
            const Entity e = s.sim->things().spawn("Wall", CellPos{43, y, 0});
            s.reg().emplace_or_replace<BuiltOf>(e, BuiltOf{s.sim->defs().idOf("Things", stone ? "BlocksGranite" : "WoodLog")});
            const int whole = stone ? 510 : 195;  // as Construction gives a wall of it
            s.reg().emplace_or_replace<HitPoints>(e, HitPoints{whole, whole});
            walls.push_back(e);
        }
        s.steps(2);
        s.go(60);
        const auto up = std::count_if(walls.begin(), walls.end(), [&](Entity e) { return s.reg().valid(e) && s.sim->things().spawned(e); });
        MESSAGE(std::string(stone ? "stone: " : "wood: "), up, " of ", walls.size(), " stand");
        if (stone) {
            CHECK(up == static_cast<std::ptrdiff_t>(walls.size()));
            CHECK(s.x(foe) == doctest::Approx(46.5f).epsilon(0.01));
        } else {
            CHECK(up < static_cast<std::ptrdiff_t>(walls.size()));
            CHECK(up > 2);
        }
    }
}

TEST_CASE("blast wave: burns and throws all round for five metres, and lights what can burn") {
    SurgeScene s("BlastWave", 1);
    const Entity east = s.stand(43.0f, 40.5f);
    const Entity west = s.stand(37.5f, 40.5f);
    const Entity beyond = s.stand(40.5f, 47.0f);
    const Entity log = s.spawn("WoodLog", 41.5f, 43.5f);
    // A wooden wall two and a half metres off, which has to catch.
    const Entity wall = s.sim->things().spawn("Wall", CellPos{40, 37, 0});
    s.reg().emplace_or_replace<BuiltOf>(wall, BuiltOf{s.sim->defs().idOf("Things", "WoodLog")});
    const int took = s.go(3);
    CHECK(took <= 22);
    CHECK(s.reg().all_of<Thrown>(east));
    s.steps(6);
    CHECK(s.hurt(east) > 10.0f);
    CHECK(s.hurt(west) > 10.0f);
    CHECK(s.hurt(beyond) == doctest::Approx(0.0f));
    CHECK(s.hurt(s.caster) == doctest::Approx(0.0f));
    CHECK((s.sim->fire().pawnBurning(east) || s.sim->fire().pawnBurning(west)));
    int alight = 0;
    for (int y = 34; y <= 47; ++y) {
        for (int x = 34; x <= 47; ++x) {
            alight += s.sim->fire().burning(CellPos{x, y, 0}) ? 1 : 0;
        }
    }
    CHECK(alight > 0);
    CHECK_FALSE(s.sim->fire().burning(CellPos{40, 40, 0}));  // not under their own feet
    s.steps(60);
    CHECK(s.x(east) > 45.0f);
    CHECK(s.x(west) < 35.5f);
    CHECK(s.x(s.caster) == doctest::Approx(40.5f).epsilon(0.01));
    MESSAGE("alight ", alight, " east ", s.x(east) - 43.0f, " hurt ", s.hurt(east));
    (void)log;
}

TEST_CASE("blast wave: set to spare them, own people and things are left alone, foes are not") {
    SurgeScene s("BlastWave");
    s.spare(true);
    const Entity friendly = s.stand(43.0f, 40.5f);
    const Entity foe = s.spawn("Human", 38.0f, 40.5f);
    s.sim->submit(SetFactionCommand{foe, 3});
    const Entity log = s.spawn("WoodLog", 41.5f, 43.5f);
    const Entity wall = s.sim->things().spawn("Wall", CellPos{40, 37, 0});
    s.reg().emplace_or_replace<BuiltOf>(wall, BuiltOf{s.sim->defs().idOf("Things", "WoodLog")});
    s.steps(2);
    const int hp = s.reg().get<HitPoints>(wall).current;
    s.go(12);
    CHECK(s.sim->spares().built);
    CHECK(s.hurt(friendly) == doctest::Approx(0.0f));
    CHECK_FALSE(s.sim->fire().pawnBurning(friendly));
    CHECK_FALSE(s.reg().all_of<Thrown>(friendly));  // they may take a step aside from it, nothing more
    CHECK(std::abs(s.x(friendly) - 43.0f) < 1.2f);
    CHECK(s.hurt(foe) > 5.0f);
    CHECK(s.reg().get<HitPoints>(wall).current == hp);
    CHECK_FALSE(s.sim->fire().burning(CellPos{40, 37, 0}));
    CHECK_FALSE(s.sim->fire().burning(CellPos{41, 43, 0}));
    CHECK(s.sim->flung().find(log) == nullptr);
    CHECK(s.x(log) == doctest::Approx(41.5f).epsilon(0.02));
}

TEST_CASE("dragon's breath: a short breath, then fire out of the mouth that burns, lights and drives back") {
    SurgeScene s("DragonsBreath");
    const Entity foe = s.stand(44.0f, 40.5f);
    const Entity aside = s.stand(42.0f, 45.5f);
    const Entity beyond = s.stand(49.5f, 43.0f);  // out of the way of who is thrown
    for (int y = 39; y <= 42; ++y) {
        const Entity wall = s.sim->things().spawn("Wall", CellPos{47, y, 0});
        s.reg().emplace_or_replace<BuiltOf>(wall, BuiltOf{s.sim->defs().idOf("Things", "WoodLog")});
    }
    const int took = s.go(8);
    CHECK(took <= 20);
    SURGE_REQUIRE(s.sim->surge().all().size() == 1);
    const Surge& breath = s.sim->surge().all().front();
    CHECK(breath.z - s.sim->map().heightAt(40.5f, 40.5f) > 1.15f);  // the mouth, crouched
    CHECK(breath.z - s.sim->map().heightAt(40.5f, 40.5f) < 1.55f);
    CHECK(breath.stream.parcels().size() > 30);
    float driven = 0.0f;  // as far as the wall at 47; they come back from there by themselves
    for (int i = 0; i < 40; ++i) {
        s.steps(1);
        driven = std::max(driven, s.x(foe));
    }
    MESSAGE("hurt ", s.hurt(foe), " driven to ", driven);
    CHECK(s.hurt(foe) > 10.0f);
    CHECK(s.sim->fire().pawnBurning(foe));
    CHECK(driven > 46.0f);
    CHECK(s.hurt(aside) == doctest::Approx(0.0f));
    CHECK(s.hurt(beyond) == doctest::Approx(0.0f));
    CHECK(s.hurt(s.caster) == doctest::Approx(0.0f));
    int alight = 0;
    for (int y = 37; y <= 43; ++y) {
        for (int x = 42; x <= 49; ++x) {
            alight += s.sim->fire().burning(CellPos{x, y, 0}) ? 1 : 0;
        }
    }
    CHECK(alight > 1);
    CHECK(s.sim->spells().castOf(s.caster) == nullptr);
}

TEST_CASE("dragon's breath: who stands behind a wall is out of it") {
    SurgeScene s("DragonsBreath");
    const Entity foe = s.stand(45.5f, 40.5f);
    for (int y = 34; y <= 46; ++y) {
        const Entity e = s.sim->things().spawn("Wall", CellPos{43, y, 0});
        s.reg().emplace_or_replace<BuiltOf>(e, BuiltOf{s.sim->defs().idOf("Things", "BlocksGranite")});
    }
    s.steps(2);
    s.go(35);
    CHECK(s.hurt(foe) == doctest::Approx(0.0f));
}

TEST_CASE("surge spells: broken off in the windup nothing goes, and saved in the middle they go on the same") {
    for (const char* spell : {"Shockwave", "BlastWave", "DragonsBreath"}) {
        CAPTURE(spell);
        {
            SurgeScene s(spell);
            s.order(AbilityAction::Cast, 48.5f, 40.5f);
            s.steps(8);
            s.reg().emplace_or_replace<Stunned>(s.caster, Stunned{20});
            CHECK(s.until("blast", 60) < 0);
            CHECK(s.sim->surge().all().empty());
        }
        SurgeScene s(spell);
        (void)s.stand(44.0f, 40.5f);
        (void)s.stand(45.0f, 42.0f);
        s.spare(true);
        s.go(3);
        SaveLoadResult loaded = loadSim(saveSim(*s.sim), surgeTestDefs());
        SURGE_REQUIRE(loaded.sim != nullptr);
        const std::unique_ptr<Sim> again = std::move(loaded.sim);
        CHECK(again->stateHash() == s.sim->stateHash());
        for (int i = 0; i < 60; ++i) {
            s.sim->step();
            again->step();
        }
        CHECK(again->stateHash() == s.sim->stateHash());
        CHECK(again->spares().built);
    }
}
