// Flurry of blows, guard, and when the AI guards (sneed 2026-12-31, docs/design/martial-arts.md).

#include "ColonySim/Abilities.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/FrostNova.h"
#include "ColonySim/GuardSense.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Martial.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Roots.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Waves.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

namespace {

std::shared_ptr<const DefDatabase> handArtsDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

struct HandArts {
    std::unique_ptr<Sim> sim;
    Entity hero = kNoEntity;

    explicit HandArts(const char* weapon = nullptr) {
        sim = std::make_unique<Sim>(SimSettings{11, 128, 0, 0, true}, handArtsDefs());
        for (int y = 0; y < 128; ++y) {
            for (int x = 0; x < 128; ++x) {
                sim->plants().remove(CellPos{x, y, 0});
            }
        }
        hero = put("Human", 40.5f, 40.5f);
        (void)reg().get_or_emplace<Colonist>(hero);
        (void)reg().get_or_emplace<Worker>(hero);  // so that the player may take them over
        sim->step();
        sim->submit(DraftCommand{hero, true});
        arm(hero, weapon);
        send(AbilityAction::Grant, "Flurry", 0.0f, 0.0f);
        send(AbilityAction::Grant, "Guard", 0.0f, 0.0f);
        steps(3);
        face(hero, 1.0f, 0.0f);
    }
    entt::registry& reg() const { return sim->things().registry(); }
    void arm(Entity who, const char* weapon) const {
        if (weapon != nullptr) {
            sim->combat().equip(who, sim->things().make(sim->defs().idOf("Things", weapon)));
        }
    }
    void face(Entity who, float dx, float dy) const {
        reg().get<Posture>(who).facingX = dx;
        reg().get<Posture>(who).facingY = dy;
    }
    Entity put(const char* def, float px, float py) const {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(px), static_cast<int>(py), 0}, 1);
        reg().get<Position>(e).x = px;
        reg().get<Position>(e).y = py;
        return e;
    }
    Entity foe(float px, float py, const char* weapon = nullptr) const {
        const Entity e = put("Human", px, py);
        sim->submit(SetFactionCommand{e, 3});
        arm(e, weapon);
        sim->step();
        reg().get<Position>(e).x = px;
        reg().get<Position>(e).y = py;
        return e;
    }
    void send(AbilityAction action, const char* key, float ax, float ay, Entity at = kNoEntity) const {
        AbilityCommand c;
        c.action = action;
        c.pawn = hero;
        c.key = key;
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = action == AbilityAction::Cast ? sim->map().heightAt(ax, ay) + 1.0f : 0.0f;
        c.target = at;
        sim->submit(c);
    }
    void steps(int n) const {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
    }
    float x(Entity e) const { return reg().get<Position>(e).x; }
    float y(Entity e) const { return reg().get<Position>(e).y; }
    float apart(Entity a, Entity b) const { return std::hypot(x(a) - x(b), y(a) - y(b)); }
    float hurt(Entity e) const {
        float sum = 0.0f;
        for (const Injury& i : reg().get<Health>(e).injuries) {
            sum += i.severity;
        }
        return sum;
    }
    float focus() const { return sim->abilities().state(hero)->focus; }
    int count(const char* what) const {
        return static_cast<int>(std::count_if(sim->events().begin(), sim->events().end(), [&](const Event& e) { return e.type == EventType::Martial && e.message == what && e.thing == hero; }));
    }
    // A shot of that damage from there, straight at the middle of whoever it is.
    void shot(Entity at, float fx, float fy, const char* bullet, float damageFactor = 1.0f) const {
        Projectile p;
        p.def = sim->defs().idOf("Projectiles", bullet);
        p.x = fx;
        p.y = fy;
        p.z = sim->map().heightAt(x(at), y(at)) + 1.2f;
        const float dx = x(at) - fx, dy = y(at) - fy, d = std::hypot(dx, dy);
        p.vx = dx / d * 1.5f;
        p.vy = dy / d * 1.5f;
        p.startCell = CellPos{static_cast<int>(fx), static_cast<int>(fy), 0};
        p.damageFactor = damageFactor;
        p.seed = 5;
        reg().emplace<Projectile>(reg().create(), p);
    }
    // The hurt on somebody is healed each step, so that a long fight stays one.
    void well(Entity e) const {
        reg().replace<Health>(e, Health{});
        sim->health().refresh(e);
    }
};

struct FlurrySeen {
    int punches = 0, kicks = 0, landed = 0, staggered = 0;
    int first = -1, last = -1;
    float nearest = 100.0f, farthest = 0.0f, fastest = 0.0f;
    std::vector<float> hits;
};

FlurrySeen watchFlurry(const HandArts& s, Entity foe, int most, const std::function<void(int)>& each = {}) {
    FlurrySeen seen;
    for (int i = 0; i < most && (i < 3 || s.sim->martial().moveOf(s.hero) != nullptr); ++i) {
        if (each) {
            each(i);
        }
        const float x0 = s.x(s.hero), y0 = s.y(s.hero);
        s.sim->step();
        seen.fastest = std::max(seen.fastest, std::hypot(s.x(s.hero) - x0, s.y(s.hero) - y0));
        for (const Event& e : s.sim->events()) {
            if (e.type == EventType::Martial && (e.message == "punch" || e.message == "kick" || e.message == "highkick")) {
                (e.message != "punch" ? seen.kicks : seen.punches) += 1;
                seen.first = seen.first < 0 ? i : seen.first;
                seen.last = i;
            }
            if (e.type == EventType::MeleeHit && e.thing == s.hero && e.message == "hit") {
                ++seen.landed;
                seen.hits.push_back(e.amount);
            }
        }
        if (foe != kNoEntity && s.reg().valid(foe)) {
            seen.nearest = std::min(seen.nearest, s.apart(s.hero, foe));
            seen.farthest = seen.first >= 0 && seen.kicks < 2 ? std::max(seen.farthest, s.apart(s.hero, foe)) : 0.0f;
            seen.staggered += s.sim->combat().staggeredFor(foe) > 0 || s.sim->melee().soulsStunned(foe) ? 1 : 0;
        }
    }
    return seen;
}

GuardThreat threat(float angle, float damage, float soon, int who, bool flies = false) {
    GuardThreat t;
    t.dx = std::cos(angle);
    t.dy = std::sin(angle);
    t.damage = damage;
    t.soon = soon;
    t.who = who;
    t.flies = flies;
    return t;
}

}  // namespace

TEST_SUITE("handarts") {

TEST_CASE("flurry: five blows in 1.1 seconds, glued to whoever it is for and never inside them") {
    HandArts s;
    const Entity foe = s.foe(42.3f, 40.5f);
    s.face(foe, 1.0f, 0.0f);  // his back to it: he neither blocks nor steps aside
    const float focus = s.focus();
    const float was = s.x(foe);
    s.send(AbilityAction::Cast, "Flurry", 50.0f, 40.5f, foe);
    const FlurrySeen seen = watchFlurry(s, foe, 90, [&](int) { s.well(foe); s.sim->melee().holdAttacks(foe, 10); });
    CHECK(seen.punches == 3);
    CHECK(seen.kicks == 2);
    CHECK(seen.landed == 5);
    CHECK(seen.last - seen.first >= 28);  // from the first blow at 0.13 s to the last at 1.1 s
    CHECK(seen.last - seen.first <= 30);
    CHECK(s.focus() <= focus - 17.0f);  // 20, and a little has come back
    const float both = s.sim->combat().motion().bodyRadius(s.hero) + s.sim->combat().motion().bodyRadius(foe);
    CHECK(seen.nearest >= both - 0.01f);
    CHECK(seen.farthest < 1.5f);
    CHECK(s.x(foe) > was + 0.5f);  // driven back
    CHECK(seen.staggered > 15);
    CHECK(seen.fastest < 7.5f / 30.0f);
    if (seen.hits.size() == 5) {
        CHECK(seen.hits[2] == doctest::Approx(1.5f * seen.hits[0]).epsilon(0.02));
    }
    std::string why;
    CHECK_FALSE(s.sim->abilities().ready(s.hero, *s.sim->abilities().find("Flurry"), why));
    const float wait = static_cast<float>(s.sim->abilities().state(s.hero)->known.at("Flurry")) / 30.0f;
    CHECK(wait > 17.0f);
    CHECK(wait <= 20.0f);
}

TEST_CASE("flurry: follows somebody who runs, and goes on into the air with nobody there") {
    HandArts s;
    const Entity foe = s.foe(42.0f, 40.5f);
    s.send(AbilityAction::Cast, "Flurry", 50.0f, 40.5f, foe);
    const FlurrySeen seen = watchFlurry(s, foe, 90, [&](int) {
        s.well(foe);
        s.sim->melee().holdAttacks(foe, 10);
        s.reg().get<Position>(foe).y += 2.5f / 30.0f;  // off to the side at a run
    });
    CHECK(seen.landed >= 4);
    CHECK(seen.farthest < 1.8f);

    HandArts air;
    const float x0 = air.x(air.hero);
    air.send(AbilityAction::Cast, "Flurry", 50.0f, 40.5f);
    const FlurrySeen alone = watchFlurry(air, kNoEntity, 90);
    CHECK(alone.punches == 3);
    CHECK(alone.kicks == 2);
    CHECK(alone.landed == 0);
    CHECK(air.x(air.hero) > x0 + 0.6f);
    CHECK(air.x(air.hero) < x0 + 1.4f);
}

TEST_CASE("flurry: bullets don't stop it, a blast does; a held weapon is away for it and comes back") {
    HandArts s("Melee_Longsword");
    const Entity sword = s.reg().get<Gear>(s.hero).weapon;
    const Entity foe = s.foe(42.0f, 40.5f);
    s.send(AbilityAction::Cast, "Flurry", 50.0f, 40.5f, foe);
    int empty = 0;
    const FlurrySeen seen = watchFlurry(s, foe, 90, [&](int i) {
        s.well(foe);
        s.sim->melee().holdAttacks(foe, 10);
        empty += s.reg().get<Gear>(s.hero).weapon == kNoEntity ? 1 : 0;
        if (i == 12 || i == 20) {
            s.shot(s.hero, 40.5f, 34.0f, "Bullet_AssaultRifle");
        }
        CHECK(s.sim->combat().staggeredFor(s.hero) == 0);
    });
    CHECK(s.hurt(s.hero) > 0.0f);
    CHECK(seen.landed == 5);
    CHECK(empty > 30);
    s.steps(60);
    CHECK(s.reg().get<Gear>(s.hero).weapon == sword);

    HandArts blast;
    blast.send(AbilityAction::Cast, "Flurry", 50.0f, 40.5f);
    blast.steps(10);
    CHECK(blast.sim->martial().flurries(blast.hero));
    blast.sim->combat().knockDown(blast.hero, HitFrom{true, 45.0f, 40.5f}, 2.0f, 40);
    blast.steps(2);
    CHECK_FALSE(blast.sim->martial().flurries(blast.hero));
}

TEST_CASE("flurry: a roll or the key breaks it off; the feet may add to it at half their pace") {
    HandArts s;
    s.sim->submit(ControlPawnCommand{s.hero});
    s.steps(2);
    s.send(AbilityAction::Cast, "Flurry", 50.0f, 40.5f);
    s.steps(12);
    CHECK(s.sim->martial().flurries(s.hero));
    s.sim->submit(DodgeRollCommand{s.hero, 0.0f, 1.0f});
    s.steps(2);
    CHECK_FALSE(s.sim->martial().flurries(s.hero));
    CHECK(s.sim->combat().rollLocked(s.hero));

    HandArts key;
    key.send(AbilityAction::Cast, "Flurry", 50.0f, 40.5f);
    key.steps(12);
    key.send(AbilityAction::PutOut, "", 0.0f, 0.0f);
    int kicks = 0;
    for (int i = 0; i < 40; ++i) {
        key.sim->step();
        kicks += key.count("kick") + key.count("highkick");
    }
    CHECK(kicks == 0);

    HandArts walk;
    walk.sim->submit(ControlPawnCommand{walk.hero});
    walk.steps(2);
    walk.send(AbilityAction::Cast, "Flurry", 50.0f, 40.5f, walk.foe(42.0f, 40.5f));
    const float y0 = walk.y(walk.hero);
    for (int i = 0; i < 30; ++i) {
        walk.sim->submit(DirectMoveCommand{walk.hero, walk.x(walk.hero), walk.y(walk.hero) + 0.1f});
        walk.sim->step();
    }
    CHECK(walk.y(walk.hero) > y0 + 0.4f);
    CHECK(walk.y(walk.hero) < y0 + 1.7f);
}

TEST_CASE("guard: takes 100 from the side they face, nothing from behind, and is over in two seconds") {
    HandArts s;
    s.send(AbilityAction::Cast, "Guard", 50.0f, 40.5f);
    s.steps(8);
    CHECK(s.sim->martial().guarding(s.hero));
    const float x0 = s.x(s.hero);
    s.shot(s.hero, 46.0f, 40.5f, "Bullet_AssaultRifle");
    s.steps(6);
    CHECK(s.hurt(s.hero) == 0.0f);
    CHECK(s.sim->martial().moveOf(s.hero)->left < 95.0f);
    CHECK(s.sim->martial().guarding(s.hero));
    s.shot(s.hero, 35.0f, 40.5f, "Bullet_AssaultRifle");
    s.steps(6);
    CHECK(s.hurt(s.hero) > 0.0f);
    CHECK(s.x(s.hero) == doctest::Approx(x0).epsilon(0.01));

    HandArts turned;
    turned.send(AbilityAction::Cast, "Guard", 50.0f, 40.5f);
    turned.steps(8);
    turned.send(AbilityAction::Aim, "Guard", 30.0f, 40.5f);
    turned.steps(20);
    turned.shot(turned.hero, 35.0f, 40.5f, "Bullet_AssaultRifle");
    turned.steps(6);
    CHECK(turned.hurt(turned.hero) == 0.0f);
    turned.steps(45);
    CHECK_FALSE(turned.sim->martial().guarding(turned.hero));

    HandArts heavy;  // more than it holds: the rest comes through
    heavy.send(AbilityAction::Cast, "Guard", 50.0f, 40.5f);
    heavy.steps(8);
    CHECK(heavy.sim->combat().pastGuard(heavy.hero, 130.0f, HitFrom{true, 46.0f, 40.5f}) == doctest::Approx(30.0f));
    heavy.steps(2);
    CHECK_FALSE(heavy.sim->martial().guarding(heavy.hero));
}

TEST_CASE("guard: stops blows and blasts before it, and roots round the legs don't keep them from it") {
    HandArts s;
    const Entity foe = s.foe(41.7f, 40.5f, "Melee_Longsword");
    s.send(AbilityAction::Cast, "Guard", 50.0f, 40.5f);
    s.steps(8);
    s.face(foe, -1.0f, 0.0f);
    MoveBlow blow;
    blow.target = s.hero;
    blow.kind = SoulsAttack::Heavy;
    CHECK(s.sim->melee().moveBlow(foe, blow));
    CHECK(s.hurt(s.hero) == 0.0f);
    CHECK(s.sim->martial().guarding(s.hero));
    Explosion ex;
    ex.x = 43.5f;
    ex.y = 40.5f;
    ex.z = s.sim->map().heightAt(43.5f, 40.5f) + 0.5f;
    ex.radius = 5.0f;
    ex.damage = 50.0f;
    ex.damageType = s.sim->defs().idOf("DamageTypes", "Bomb");
    (void)s.sim->combat().explode(ex);
    CHECK(s.hurt(s.hero) == 0.0f);
    CHECK_FALSE(s.reg().all_of<KnockedDown>(s.hero));

    HandArts bound;
    CHECK(bound.sim->roots().bind(bound.hero, kNoEntity, "EntanglingRoots", 3));
    bound.steps(2);
    bound.send(AbilityAction::Cast, "Guard", 50.0f, 40.5f);
    bound.steps(8);
    CHECK(bound.sim->martial().guarding(bound.hero));
}

TEST_CASE("guard: a frost nova and a crushing wave from the front stop at it, from behind they don't") {
    const auto after = [](bool front, bool wave, bool own = false) {
        HandArts s;
        s.sim->spares().friends = false;
        const float px = front ? 46.5f : 34.5f;
        const Entity by = s.foe(px, 40.5f);
        s.send(AbilityAction::Cast, "Guard", 60.0f, 40.5f);
        s.steps(8);
        CHECK(s.sim->martial().guarding(s.hero));
        if (own) {
            s.sim->submit(ControlPawnCommand{s.hero});  // the player holds it where it is
            s.steps(1);
        }
        if (wave) {
            CHECK(s.sim->waves().start(by, "CrushingWave", px, 40.5f, front ? -1.0f : 1.0f, 0.0f, 0) != 0);
        } else {
            CHECK(s.sim->nova().burst(by, "FrostNova", px, 40.5f, 0, 9) != 0);
        }
        bool caught = false;
        int held = 0;
        for (; held < 60 && s.sim->martial().guarding(s.hero); ++held) {
            s.steps(1);
            caught = caught || s.reg().any_of<FeetHeld, Thrown, KnockedDown>(s.hero) || std::abs(s.x(s.hero) - 40.5f) > 0.5f;
        }
        CHECK((!wave || s.sim->waves().wetOf(s.hero) > 0.0f));  // it did reach them
        return caught || held < 25;  // (thrown off their feet they guard no more)
    };
    CHECK_FALSE(after(true, false));
    CHECK(after(false, false));
    CHECK_FALSE(after(true, true));
    CHECK(after(false, true, true));
    CHECK_FALSE(after(false, true));  // left to themselves they see it come and turn round to it
}

TEST_CASE("guard sense: held fast, beset or about to be hit hard, and the way it turns") {
    const GuardMind mind;
    GuardSelf self;
    const auto asks = [&](const std::vector<GuardThreat>& t) { return guardSense(self, t, mind, 75.0f, 100.0f); };
    CHECK_FALSE(asks({}).guard);
    CHECK_FALSE(asks({threat(0.0f, 20.0f, 0.5f, 1)}).guard);  // one gun, free feet: they get out of the way
    self.legs = 0.0f;
    self.canDodge = false;
    CHECK(asks({threat(0.0f, 20.0f, 0.5f, 1)}).guard);
    CHECK_FALSE(asks({threat(0.0f, 4.0f, 0.5f, 1)}).guard);    // a scratch
    CHECK_FALSE(asks({threat(0.0f, 20.0f, 2.0f, 1)}).guard);   // not yet
    const GuardChoice back = asks({threat(3.0f, 40.0f, 0.3f, 1, true)});
    CHECK(back.guard);
    CHECK(back.dx < -0.9f);  // round to it
    self = GuardSelf{};
    CHECK(asks({threat(0.5f, 12.0f, 0.3f, 1), threat(-0.5f, 12.0f, 0.4f, 2)}).guard);  // two at once
    CHECK_FALSE(asks({threat(0.0f, 20.0f, 0.3f, 1), threat(3.1f, 20.0f, 0.3f, 2)}).guard);  // from both sides: move
    CHECK(asks({threat(0.0f, 45.0f, 0.2f, 1, true)}).guard);         // a rocket too near to dodge
    CHECK_FALSE(asks({threat(0.0f, 45.0f, 0.65f, 1, true)}).guard);  // that one they can still dodge
    self.health = 0.2f;
    CHECK(asks({threat(0.0f, 15.0f, 0.2f, 1, true)}).guard);
}

TEST_CASE("guard: the AI bound by roots puts it up at the gun on them; saved in the middle it goes on the same") {
    HandArts s;
    const Entity gunman = s.foe(48.5f, 40.5f, "Gun_AssaultRifle");
    CHECK(s.sim->roots().bind(s.hero, kNoEntity, "EntanglingRoots", 3));
    int up = -1;
    for (int i = 0; i < 240 && up < 0; ++i) {
        s.sim->step();
        s.well(gunman);
        up = s.sim->martial().guarding(s.hero) ? i : -1;
    }
    CHECK(up >= 0);
    if (up >= 0) {
        CHECK(s.reg().get<Posture>(s.hero).facingX > 0.5f);
        SaveLoadResult loaded = loadSim(saveSim(*s.sim), handArtsDefs());
        const std::unique_ptr<Sim>& again = loaded.sim;
        CHECK_MESSAGE(again != nullptr, loaded.error);
        if (again != nullptr) {
            for (int i = 0; i < 40; ++i) {
                s.sim->step();
                again->step();
            }
            CHECK(s.sim->stateHash() == again->stateHash());
        }
    }
}

}  // TEST_SUITE
