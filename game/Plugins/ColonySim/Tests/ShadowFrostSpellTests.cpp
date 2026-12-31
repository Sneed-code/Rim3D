// Shadowbolt and frost nova (sneed 2026-12-31, docs/design/abilities.md): what they do, to whom and for how long, and that fighters use
// both by themselves and step out of a shadowbolt's way.

#include "ColonySim/BodyMotion.h"
#include "ColonySim/Abilities.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Fire.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/Health.h"
#include "ColonySim/HoldByWeight.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Push.h"
#include "ColonySim/Random.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Spares.h"
#include "ColonySim/Spells.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define SHADOWFROST_REQUIRE(...)                                \
    do {                                                        \
        const bool shadowFrostOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(shadowFrostOk, #__VA_ARGS__);             \
        if (!shadowFrostOk) {                                   \
            return;                                             \
        }                                                       \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> shadowFrostDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct ShadowFrostScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    explicit ShadowFrostScene(bool friendly = false) {
        sim = std::make_unique<Sim>(SimSettings{7, 128, 0, 0, true}, shadowFrostDefs());
        sim->spares().friends = friendly;
        for (int cy = 0; cy < 128; ++cy) {
            for (int cx = 0; cx < 128; ++cx) {
                sim->plants().remove(CellPos{cx, cy, 0});
            }
        }
        caster = spawn("Human", 40.5f, 40.5f);
        (void)reg().get_or_emplace<Colonist>(caster);
        sim->step();
        sim->submit(DraftCommand{caster, true});
        for (const char* key : {"Shadowbolt", "FrostNova", "Blink"}) {
            order(AbilityAction::Grant, key, 0, 0);
        }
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
        if (e != kNoEntity && !reg().all_of<Footprint>(e)) {
            put(e, x, y);
        }
        return e;
    }
    // One of the colony who stands where told; hit by it all the same while the switch that spares friends is off.
    Entity stand(float x, float y, const char* def = "Human") const {
        const Entity e = spawn(def, x, y);
        if (std::string(def) == "Human") {
            (void)reg().get_or_emplace<Colonist>(e);
            sim->submit(DraftCommand{e, true});
            sim->step();
        }
        put(e, x, y);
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
        c.aimZ = az > -1.0e8f ? az : action == AbilityAction::Grant ? 0.0f : sim->map().heightAt(ax, ay) + 1.2f;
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
    float hurt(Entity e, const char* hediff) const {
        float sum = 0.0f;
        for (const Injury& i : reg().get<Health>(e).injuries) {
            sum += sim->defs().get(i.hediff).defName() == hediff ? i.severity : 0.0f;
        }
        return sum;
    }
    const Position& at(Entity e) const { return reg().get<Position>(e); }
    bool throwBolt(float x, float y, Entity lock = kNoEntity) const {
        order(AbilityAction::Cast, "Shadowbolt", x, y, -1.0e9f, lock);
        order(AbilityAction::Release, "Shadowbolt", x, y, -1.0e9f, lock);
        return until("away", 60) > 0;
    }
    uint32_t nova(Entity by, float x, float y) const { return sim->nova().burst(by, "FrostNova", x, y, 0, 77U); }
    bool sameAfterSave(int more) const {
        SaveLoadResult loaded = loadSim(saveSim(*sim), shadowFrostDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        if (loaded.sim == nullptr) {
            return false;
        }
        bool same = loaded.sim->stateHash() == sim->stateHash();
        for (int i = 0; i < more; ++i) {
            sim->step();
            loaded.sim->step();
        }
        return same && loaded.sim->stateHash() == sim->stateHash();
    }
};

}  // namespace

TEST_CASE("Hold by weight: eight seconds for a person, two for an elephant, less the heavier, nothing for a tank") {
    const HoldByWeight h;
    CHECK(h.seconds(60.0f) == doctest::Approx(8.0f));
    CHECK(h.seconds(5000.0f) == doctest::Approx(2.0f));
    CHECK(h.seconds(8000.0f) == doctest::Approx(2.0f));
    CHECK(h.seconds(450.0f) < 6.0f);
    CHECK(h.seconds(450.0f) > 5.0f);
    CHECK(h.holds(9000.0f));
    CHECK_FALSE(h.holds(40000.0f));
    float before = 9.0f;
    for (float kg = 20.0f; kg < 9000.0f; kg *= 1.1f) {
        CHECK(h.seconds(kg) <= before);
        before = h.seconds(kg);
    }
}

TEST_CASE("Shadowbolt: twenty mana, a short cast at a slower walk, all of it into whom it hits, a little into who stands beside") {
    ShadowFrostScene s;
    const Entity foe = s.stand(56.5f, 40.5f);
    const Entity beside = s.stand(57.6f, 41.0f);
    const Entity off = s.stand(56.5f, 44.5f);
    const float mana = s.sim->abilities().state(s.caster)->mana;
    s.order(AbilityAction::Cast, "Shadowbolt", 56.5f, 40.5f);
    s.order(AbilityAction::Release, "Shadowbolt", 56.5f, 40.5f);
    SHADOWFROST_REQUIRE(s.until("charge", 40) > 0);
    CHECK(s.sim->spells().moveFactor(s.caster) == doctest::Approx(0.55f));
    const int away = s.until("away", 40);
    CHECK(away >= 18);
    CHECK(away <= 26);
    CHECK(s.sim->abilities().state(s.caster)->mana == doctest::Approx(mana - 20.0f).epsilon(0.02));
    SHADOWFROST_REQUIRE(s.sim->spells().balls().size() == 1);
    CHECK(s.sameAfterSave(6));
    Event hit;
    SHADOWFROST_REQUIRE(s.until("gloom", 30, &hit) > 0);
    CHECK(hit.target == foe);
    CHECK(s.hurt(foe, "ShadowWound") > 18.0f);  // 30, less what they wear and their hide
    CHECK(s.hurt(foe, "ShadowWound") < 31.0f);
    CHECK(s.hurt(beside, "ShadowWound") > 2.0f);
    CHECK(s.hurt(beside, "ShadowWound") < 6.0f);
    CHECK(s.hurt(off, "ShadowWound") == doctest::Approx(0.0f));
    CHECK(s.hurt(s.caster, "ShadowWound") == doctest::Approx(0.0f));
    // Ten seconds, by the one rule for all.
    CHECK(s.sim->abilities().find("Shadowbolt")->cooldown == doctest::Approx(10.0f));
}

TEST_CASE("Shadowbolt: it sets a man back on his heels, an elephant stands") {
    float given[2] = {0.0f, 0.0f};
    int n = 0;
    for (const char* def : {"Human", "Elephant"}) {
        ShadowFrostScene s;
        const Entity foe = s.stand(50.5f, 40.5f, def);
        const float x = s.at(foe).x;
        SHADOWFROST_REQUIRE(s.throwBolt(50.5f, 40.5f));
        SHADOWFROST_REQUIRE(s.until("gloom", 60) > 0);
        const BodyMotion* body = s.reg().try_get<BodyMotion>(foe);
        CHECK((body != nullptr) == (n == 0));  // (an elephant may walk off by itself)
        for (int i = 0; i < 26; ++i) {
            s.sim->step();
            s.reg().get<Health>(foe).injuries.clear();
        }
        given[n++] = s.at(foe).x - x;
        const bool stands = s.sim->push().tryPawn(PushMover{s.sim->spells().numbers("Shadowbolt")->shoveKg, s.sim->spells().numbers("Shadowbolt")->shoveSpeed, 1.0f}, foe).outcome == PushOutcome::Stop;
        CHECK(stands == (n == 2));
    }
    MESSAGE("a man gives " << given[0] << " m");
    CHECK(given[0] > 0.4f);
    CHECK(given[0] < 2.5f);
}

TEST_CASE("Shadowbolt: it curves a little and comes in where they aimed; what is shown is what it flies") {
    ShadowFrostScene s;
    const SpellNumbers* n = s.sim->spells().numbers("Shadowbolt");
    SHADOWFROST_REQUIRE(n != nullptr);
    const float z = s.sim->map().heightAt(62.5f, 40.5f) + 1.2f;
    for (const float far : {6.0f, 14.0f, 22.0f, 30.0f}) {
        CAPTURE(far);
        const ThrowPath p = s.sim->spells().path(s.caster, *n, 1.0f, 40.5f + far, 40.5f, z, false, kNoEntity);
        SHADOWFROST_REQUIRE(p.points.size() > 3);
        const auto& a = p.points.front();
        const float wx = 40.5f + far - a.x, wy = 40.5f - a.y;
        const float len = std::hypot(wx, wy);
        float bow = 0.0f, near = 1.0e9f;
        for (const auto& q : p.points) {
            const float side = ((q.x - a.x) * -wy + (q.y - a.y) * wx) / len;
            if (std::hypot(q.x - a.x, q.y - a.y) < len) {
                bow = std::max(bow, side);
            }
            near = std::min(near, std::hypot(q.x - 40.5f - far, q.y - 40.5f));
        }
        CHECK(bow > 0.02f * far);
        CHECK(bow < 0.07f * far);
        CHECK(near < 0.7f);  // a step is most of a metre
    }
    const ThrowPath p = s.sim->spells().path(s.caster, *n, 1.0f, 62.5f, 40.5f, z, false, kNoEntity);
    SHADOWFROST_REQUIRE(s.throwBolt(62.5f, 40.5f));
    for (size_t i = 1; i < 12; ++i) {
        SHADOWFROST_REQUIRE(s.sim->spells().balls().size() == 1);
        const SpellBall& b = s.sim->spells().balls()[0];
        float near = 1.0e9f;
        for (const auto& q : p.points) {
            near = std::min(near, std::hypot(q.x - b.x, q.y - b.y));
        }
        CHECK(near < 0.12f);
        s.sim->step();
    }
}

TEST_CASE("Shadowbolt: it follows nobody") {
    ShadowFrostScene s;
    const Entity foe = s.stand(60.5f, 40.5f);
    SHADOWFROST_REQUIRE(s.throwBolt(60.5f, 40.5f, foe));
    s.put(foe, 60.5f, 43.5f);
    CHECK(s.until("gloom", 60) != 0);
    CHECK(s.hurt(foe, "ShadowWound") == doctest::Approx(0.0f));
}

TEST_CASE("Shadowbolt: a wall takes it, and shelters who is behind") {
    ShadowFrostScene s;
    std::vector<Entity> walls;
    for (int y = 36; y <= 45; ++y) {
        walls.push_back(s.spawn("Wall", 52.5f, static_cast<float>(y) + 0.5f));
    }
    const Entity behind = s.stand(53.7f, 40.5f);
    int before = 0;
    for (const Entity w : walls) {
        before += s.reg().get<HitPoints>(w).current;
    }
    SHADOWFROST_REQUIRE(s.throwBolt(60.5f, 40.5f));
    CHECK(s.until("gloom", 60) > 0);
    int after = 0;
    for (const Entity w : walls) {
        after += s.reg().get<HitPoints>(w).current;
    }
    CHECK(before - after == 30);
    CHECK(s.hurt(behind, "ShadowWound") == doctest::Approx(0.0f));
}

TEST_CASE("Shadow damage: a kind of its own that armour can be good against") {
    Mitigation m;
    m.pct[8] = 50.0f;
    CHECK(std::string(Mitigation::fieldName(8)) == "shadow");
    CHECK(mitigationFactor(m, DamageClass::Elemental, DamageSub::Shadow, 0.0f) > 1.4f);
    CHECK(mitigationFactor(m, DamageClass::Elemental, DamageSub::Cold, 0.0f) == doctest::Approx(1.0f));
    CHECK(mitigationFactor(m, DamageClass::Elemental, DamageSub::Psionic, 0.0f) == doctest::Approx(1.0f));
}

TEST_CASE("Frost nova: twenty mana, twenty seconds; feet fast for eight seconds while the hands are free") {
    ShadowFrostScene s;
    const Entity foe = s.stand(45.5f, 40.5f);
    const Entity off = s.stand(51.5f, 40.5f);
    s.order(AbilityAction::Cast, "FrostNova", 40.5f, 40.5f);
    SHADOWFROST_REQUIRE(s.until("nova", 60) > 0);
    const int met = s.until("feet", 20);
    CHECK(met >= 6);  // the ring runs: five metres at 18 a second
    CHECK(met <= 11);
    const FrozenFeet* f = s.sim->nova().find(foe);
    SHADOWFROST_REQUIRE(f != nullptr);
    CHECK(f->stepsLeft > 235);
    CHECK_FALSE(s.reg().all_of<Stunned>(foe));
    CHECK(s.reg().all_of<FeetHeld>(foe));
    CHECK(s.sim->nova().moveFactor(foe) == doctest::Approx(0.0f));
    CHECK(s.hurt(foe, "Frostbite") > 0.5f);
    CHECK(s.hurt(foe, "Frostbite") < 3.5f);
    // They want to walk off, and roll.
    std::string error;
    CHECK(s.sim->fighters().orderMove(foe, CellPos{70, 40, 0}, error));
    const float x = s.at(foe).x, y = s.at(foe).y;
    CHECK(s.sameAfterSave(30));
    std::string why;
    CHECK_FALSE(s.sim->combat().dodgeRoll(foe, 1.0f, 0.0f, &why, true));
    CHECK(s.at(foe).x == doctest::Approx(x));
    CHECK(s.at(foe).y == doctest::Approx(y));
    CHECK(s.sim->nova().find(off) == nullptr);
    CHECK(s.sim->nova().find(s.caster) == nullptr);
    const int thaw = s.until("feetthaw", 260);
    CHECK(thaw > 195);
    CHECK(thaw < 215);
    CHECK_FALSE(s.reg().all_of<FeetHeld>(foe));
    s.steps(60);
    CHECK(s.at(foe).x > x + 1.0f);
    CHECK(s.sim->abilities().find("FrostNova")->cooldown == doctest::Approx(20.0f));
}

TEST_CASE("Frost nova: the heavier, the sooner free") {
    ShadowFrostScene s;
    const Entity horse = s.stand(44.5f, 40.5f, "Horse");
    const Entity elephant = s.stand(40.5f, 45.5f, "Elephant");
    const Entity mech = s.stand(36.5f, 40.5f, "Mech_Matriarch");
    s.nova(s.caster, 40.5f, 40.5f);
    s.steps(16);
    SHADOWFROST_REQUIRE(s.sim->nova().find(horse) != nullptr && s.sim->nova().find(elephant) != nullptr && s.sim->nova().find(mech) != nullptr);
    CHECK(s.sim->nova().find(horse)->stepsMost > 140);
    CHECK(s.sim->nova().find(horse)->stepsMost < 190);
    CHECK(s.sim->nova().find(elephant)->stepsMost == 60);
    CHECK(s.sim->nova().find(mech)->stepsMost < 66);
    s.steps(70);
    CHECK(s.sim->nova().find(elephant) == nullptr);
    CHECK(s.sim->nova().find(horse) != nullptr);
}

TEST_CASE("Frost nova: a hard blow, fire, or being carried off breaks it; small ones don't") {
    ShadowFrostScene s;
    const Entity a = s.stand(43.5f, 40.5f);
    const Entity b = s.stand(40.5f, 43.5f);
    const Entity c = s.stand(37.5f, 40.5f);
    s.nova(s.caster, 40.5f, 40.5f);
    s.steps(10);
    SHADOWFROST_REQUIRE(s.sim->nova().feet().size() == 3);
    const DefId cut = s.sim->defs().idOf("DamageTypes", "Cut");
    Rng rng(3);
    s.sim->combat().strikePawn(a, cut, 4.0f, 1.0f, rng);
    s.steps(2);
    CHECK(s.sim->nova().find(a) != nullptr);
    s.sim->combat().strikePawn(a, cut, 14.0f, 1.0f, rng);
    s.steps(2);
    CHECK(s.sim->nova().find(a) == nullptr);
    CHECK_FALSE(s.reg().all_of<FeetHeld>(a));
    s.put(b, 45.5f, 48.5f);  // somebody blinked them away
    s.sim->step();
    CHECK(s.sim->nova().find(b) == nullptr);
    const int left = s.sim->nova().find(c)->stepsLeft;
    (void)s.sim->fire().ignite(CellPos{37, 40, 0}, 0.8f, true);
    s.steps(10);
    const FrozenFeet* f = s.sim->nova().find(c);
    CHECK((f == nullptr || left - f->stepsLeft > 14));
}

TEST_CASE("Frost nova: walls keep it out, friends are spared by the switch, and it puts out fires") {
    ShadowFrostScene s(true);
    for (int y = 32; y <= 50; ++y) {
        s.spawn("Wall", 43.5f, static_cast<float>(y) + 0.5f);
    }
    const Entity mate = s.stand(38.5f, 41.5f);
    const Entity foe = s.spawn("Human", 38.5f, 38.5f);
    const Entity sheltered = s.spawn("Human", 45.5f, 40.5f);
    for (const Entity e : {foe, sheltered}) {
        s.reg().emplace_or_replace<Faction>(e, Faction{2});
    }
    (void)s.sim->things().spawn("WoodLog", CellPos{37, 40, 0}, 60);
    SHADOWFROST_REQUIRE(s.sim->fire().ignite(CellPos{37, 40, 0}, 0.4f, true));
    s.nova(s.caster, 40.5f, 40.5f);
    s.steps(12);
    CHECK(s.sim->nova().find(foe) != nullptr);
    CHECK(s.sim->nova().find(mate) == nullptr);
    CHECK(s.sim->nova().find(sheltered) == nullptr);
    CHECK(s.sim->fire().sizeAt(CellPos{37, 40, 0}) <= 0.0f);
}

TEST_CASE("Frost nova: its ice stands still while time does") {
    ShadowFrostScene s;
    const Entity foe = s.stand(43.5f, 40.5f);
    s.nova(s.caster, 40.5f, 40.5f);
    s.steps(10);
    SHADOWFROST_REQUIRE(s.sim->nova().find(foe) != nullptr);
    s.sim->things().stopFor(s.caster);
    const int left = s.sim->nova().find(foe)->stepsLeft;
    Rng rng(5);
    s.sim->nova().step(rng);
    CHECK(s.sim->nova().find(foe)->stepsLeft == left);
}

TEST_CASE("Shadowbolt: whoever sees it coming steps out of its way") {
    int struck = 0, thrown = 0;
    for (int go = 0; go < 6; ++go) {
        ShadowFrostScene s;
        const float y = 40.5f + 0.13f * static_cast<float>(go);
        const Entity foe = s.stand(63.5f, y);
        s.reg().get<Posture>(foe).facingX = -1.0f;
        s.reg().get<Posture>(foe).facingY = 0.0f;
        thrown += s.throwBolt(63.5f, y) ? 1 : 0;
        s.steps(45);
        struck += s.hurt(foe, "ShadowWound") > 10.0f ? 1 : 0;
    }
    CHECK(thrown == 6);
    CHECK(struck <= 2);
}

TEST_CASE("Fighters cast both by themselves, enemies when the developer's switch says so") {
    ShadowFrostScene s(true);
    s.sim->submit(DraftCommand{s.caster, true});
    bool mine = false, theirs = false;
    const Entity foe = s.spawn("Human", 56.5f, 40.5f);
    s.sim->submit(SetFactionCommand{foe, 2});
    AbilityCommand options;
    options.action = AbilityAction::Options;
    options.x = 1.0f;  // no cost, no wait, and enemies cast
    options.y = 1.0f;
    options.z = 1.0f;
    s.sim->submit(options);
    for (int i = 0; i < 1500 && !(mine && theirs); ++i) {
        s.sim->step();
        for (const Entity e : {s.caster, foe}) {  // so that it goes on
            s.reg().get<Health>(e).injuries.clear();
        }
        for (const Event& e : s.sim->events()) {
            if (e.type != EventType::Spell) {
                continue;
            }
            mine = mine || (e.message == "away" && e.thing == s.caster);
            theirs = theirs || (e.message == "away" && e.thing == foe);
        }
    }
    CHECK(mine);
    CHECK(theirs);
    CHECK(s.sameAfterSave(5));
}

TEST_CASE("An enemy with a gun freezes the feet of whoever comes too near, and only with the developer's switch") {
    for (const bool allowed : {false, true}) {
        ShadowFrostScene s(true);
        const Entity foe = s.spawn("Human", 43.0f, 40.5f);
        s.sim->combat().equip(foe, s.sim->things().make(s.sim->defs().idOf("Things", "Gun_Revolver")));
        s.sim->submit(SetFactionCommand{foe, 2});
        AbilityCommand options;
        options.action = AbilityAction::Options;
        options.z = allowed ? 1.0f : 0.0f;
        s.sim->submit(options);
        bool ring = false, feet = false;
        for (int i = 0; i < 400 && !feet; ++i) {
            s.sim->step();
            s.put(s.caster, 40.5f, 40.5f);
            s.reg().get<Health>(s.caster).injuries.clear();
            s.reg().get<Health>(foe).injuries.clear();
            for (const Event& e : s.sim->events()) {
                ring = ring || (e.type == EventType::Spell && e.message == "nova");
                feet = feet || (e.type == EventType::Spell && e.message == "feet");
            }
        }
        CHECK(ring == allowed);
        CHECK(feet == allowed);
    }
}
