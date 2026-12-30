// Telekinesis, the ability bar's rules and the one law for whatever flies (sneed 2026-12-24, docs/design/abilities.md).

#include "ColonySim/Abilities.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Flung.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Resonance.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"
#include "ColonySim/Topple.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define MIND_REQUIRE(...)                                   \
    do {                                                    \
        const bool mindOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(mindOk, #__VA_ARGS__);                \
        if (!mindOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> mindTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A person who knows telekinesis at (40, 40) on open, treeless ground.
struct MindScene {
    std::unique_ptr<Sim> sim;
    Entity caster = kNoEntity;

    Entity spawn(const char* def, float x, float y, int count = 1) {
        const Entity e = sim->things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0}, count);
        if (e != kNoEntity && !sim->things().registry().all_of<Footprint>(e)) {
            Position& p = sim->things().registry().get<Position>(e);
            p.x = x;
            p.y = y;
        }
        return e;
    }
    float ground(float x, float y) const { return sim->map().heightAt(x, y); }
    void order(AbilityAction action, Entity target = kNoEntity) {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = "Telekinesis";
        c.target = target;
        sim->submit(c);
    }
    void aimAt(AbilityAction action, float hx, float hy, float up, float ax, float ay, float az, bool open = false, Entity lock = kNoEntity) {
        AbilityCommand c;
        c.action = action;
        c.pawn = caster;
        c.key = "Telekinesis";
        c.target = lock;
        c.x = hx;
        c.y = hy;
        c.z = ground(hx, hy) + up;
        c.aimX = ax;
        c.aimY = ay;
        c.aimZ = az;
        c.open = open;
        sim->submit(c);
    }
    void drag(bool on, float dx = 0.0f, float dy = 0.0f, float dz = 0.0f) {
        AbilityCommand c;
        c.action = AbilityAction::Drag;
        c.pawn = caster;
        c.open = on;
        c.x = dx;
        c.y = dy;
        c.z = dz;
        sim->submit(c);
    }
    const MindGrip* grip() const { return sim->abilities().gripOf(caster); }
    int steps(int n) {
        for (int i = 0; i < n; ++i) {
            sim->step();
        }
        return n;
    }
    // Lifts it and holds it at (hx, hy), `up` metres off the ground, for a second.
    bool lift(Entity what, float hx, float hy, float up) {
        order(AbilityAction::Grab, what);
        for (int i = 0; i < 30 && (grip() == nullptr || grip()->phase != GripPhase::Hold); ++i) {
            sim->step();
        }
        if (grip() == nullptr || grip()->phase != GripPhase::Hold) {
            return false;
        }
        aimAt(AbilityAction::Aim, hx, hy, up, 1.0f, 0.0f, 0.0f, true);
        steps(35);
        return grip() != nullptr;
    }
};

MindScene mindTestScene(uint64_t seed = 7, int size = 128) {
    MindScene s;
    s.sim = std::make_unique<Sim>(SimSettings{seed, size, 0, 0, true}, mindTestDefs());
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            s.sim->plants().remove(CellPos{x, y, 0});
        }
    }
    s.caster = s.spawn("Human", 40, 40);
    (void)s.sim->things().registry().get_or_emplace<Colonist>(s.caster);
    s.sim->step();
    s.sim->submit(DraftCommand{s.caster, true});
    s.order(AbilityAction::Grant);
    s.sim->step();
    return s;
}

int mindTestTold(const Sim& sim, EventType type, const char* what) {
    int n = 0;
    for (const Event& e : sim.events()) {
        n += e.type == type && e.message == what ? 1 : 0;
    }
    return n;
}

float mindTestHurt(const Sim& sim, Entity e) {
    float sum = 0.0f;
    for (const Injury& i : sim.things().registry().get<Health>(e).injuries) {
        sum += i.severity;
    }
    return sum;
}

const Position& mindTestAt(const Sim& sim, Entity e) { return sim.things().registry().get<Position>(e); }

}  // namespace

TEST_CASE("Telekinesis lifts a stone, holds it where it is wanted, and throws it where it is aimed") {
    MindScene s = mindTestScene();
    const Entity rock = s.spawn("ChunkGranite", 46.5f, 40.5f);
    MIND_REQUIRE(rock != kNoEntity);
    MIND_REQUIRE(s.sim->abilities().knows(s.caster, "Telekinesis"));
    const float mana = s.sim->abilities().state(s.caster)->mana;
    MIND_REQUIRE(s.lift(rock, 46.0f, 40.0f, 3.0f));
    CHECK(s.sim->abilities().state(s.caster)->mana < mana - 15.0f);
    CHECK_FALSE(s.sim->things().spawned(rock));  // nobody hauls what hangs in the air
    const FlungBody* b = s.sim->flung().find(rock);
    MIND_REQUIRE(b != nullptr);
    CHECK(std::fabs(b->x - 46.0f) < 0.4f);
    CHECK(std::fabs(b->z - s.ground(46, 40) - 3.0f) < 0.4f);
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    CHECK(snap.grips.size() == 1);
    CHECK(snap.flung.size() == 1);

    // At a spot on the ground 25 m on: it comes down there, as the aim display said it would.
    const float tx = 70.0f;
    const float ty = 46.0f;
    const ThrowPath path = s.sim->abilities().path(*s.grip(), tx, ty, s.ground(tx, ty), false, kNoEntity);
    CHECK(path.reaches);
    MIND_REQUIRE(path.lands);
    CHECK(std::hypot(path.x - tx, path.y - ty) < 1.0f);
    s.aimAt(AbilityAction::Throw, 46.0f, 40.0f, 3.0f, tx, ty, s.ground(tx, ty));
    float firstX = 0.0f;
    float firstY = 0.0f;
    float fastest = 0.0f;
    for (int i = 0; i < 400 && !s.sim->things().spawned(rock); ++i) {
        s.sim->step();
        if (const FlungBody* now = s.sim->flung().find(rock)) {
            fastest = std::max(fastest, std::sqrt(now->vx * now->vx + now->vy * now->vy + now->vz * now->vz));
        }
        for (const Event& e : s.sim->events()) {
            if (firstX == 0.0f && e.type == EventType::ThingImpact && e.message == "ground") {
                firstX = e.x;
                firstY = e.y;
            }
        }
    }
    CHECK(fastest > 36.0f);  // 25 kg goes at 39 m/s
    CHECK(std::hypot(firstX - tx, firstY - ty) < 2.0f);
    MIND_REQUIRE(s.sim->things().spawned(rock));
    CHECK(s.sim->things().itemsAt(cellOf(mindTestAt(*s.sim, rock))).size() >= 1);
    CHECK(s.sim->flung().bodies().empty());
}

TEST_CASE("How long and how fast go by weight") {
    MindScene s = mindTestScene();
    const AbilitySystem& a = s.sim->abilities();
    const AbilityDef* tk = a.find("Telekinesis");
    MIND_REQUIRE(tk != nullptr);
    CHECK(a.holdSeconds(*tk, 20.0f) == doctest::Approx(5.0f));
    CHECK(a.holdSeconds(*tk, 300.0f) == doctest::Approx(3.0f));
    CHECK(a.holdSeconds(*tk, 187.5f) == doctest::Approx(4.0f));
    CHECK(a.throwSpeedOf(*tk, 75.0f) == doctest::Approx(25.0f));
    CHECK(a.throwSpeedOf(*tk, 300.0f) == doctest::Approx(12.5f));
    CHECK(a.throwSpeedOf(*tk, 5.0f) == doctest::Approx(39.0f));
}

TEST_CASE("The hold runs out, the thing drops, and the next has to wait") {
    MindScene s = mindTestScene();
    const Entity rock = s.spawn("ChunkGranite", 45.5f, 40.5f);
    MIND_REQUIRE(s.lift(rock, 45.0f, 40.0f, 2.5f));
    int held = 35;
    bool spent = false;
    for (int i = 0; i < 300 && s.grip() != nullptr; ++i, ++held) {
        s.sim->step();
        spent = spent || mindTestTold(*s.sim, EventType::Mind, "spent") > 0;
    }
    CHECK(spent);
    CHECK(held >= 148);
    CHECK(held <= 153);
    s.steps(90);
    CHECK(s.sim->things().spawned(rock));
    CHECK(std::hypot(mindTestAt(*s.sim, rock).x - 45.0f, mindTestAt(*s.sim, rock).y - 40.0f) < 1.5f);
    s.order(AbilityAction::Grab, rock);
    s.steps(2);
    CHECK(s.grip() == nullptr);  // 15 seconds between uses
    s.steps(400);
    s.order(AbilityAction::Grab, rock);
    s.steps(2);
    CHECK(s.grip() != nullptr);
}

TEST_CASE("A person thrown into another: both go down, both are hurt, and the struck one flies on") {
    MindScene s = mindTestScene();
    const Entity thrown = s.spawn("Human", 45.5f, 40.5f);
    const Entity other = s.spawn("Human", 58.5f, 41.0f);
    s.sim->step();
    s.sim->submit(DraftCommand{thrown, true});
    s.sim->submit(DraftCommand{other, true});
    MIND_REQUIRE(s.lift(thrown, 45.0f, 40.0f, 2.0f));
    CHECK(s.sim->thrown().held(thrown));
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    for (const ThingView& v : snap.things) {
        if (v.id == thrown) {
            CHECK(v.mindHeld);
            CHECK(v.thrownLift > 1.5f);
        }
    }
    s.aimAt(AbilityAction::Throw, 45.0f, 40.0f, 2.0f, 0.0f, 0.0f, 0.0f, false, other);
    const float startX = mindTestAt(*s.sim, other).x;
    bool struck = false;
    for (int i = 0; i < 90 && !struck; ++i) {
        s.sim->step();
        struck = mindTestTold(*s.sim, EventType::BodyImpact, "pawn") > 0;
    }
    MIND_REQUIRE(struck);
    CHECK(s.sim->thrown().flying(other));
    s.steps(150);
    CHECK(mindTestAt(*s.sim, other).x > startX + 2.0f);  // the way the blow went
    CHECK(mindTestHurt(*s.sim, other) > 5.0f);
    CHECK(mindTestHurt(*s.sim, thrown) > 5.0f);
}

TEST_CASE("A stone thrown at somebody hurts them far more than a bale of cloth of the same weight, and moves them alike") {
    float hurt[2] = {0.0f, 0.0f};
    float went[2] = {0.0f, 0.0f};
    const char* const what[2] = {"ChunkGranite", "Cloth"};
    for (int k = 0; k < 2; ++k) {
        MindScene s = mindTestScene();
        const float one = static_cast<float>(s.sim->defs().get(s.sim->defs().idOf("Things", what[k])).number("stats.mass", 1.0));
        const Entity thing = s.spawn(what[k], 45.5f, 40.5f, k == 0 ? 1 : std::min(75, static_cast<int>(25.0f / one)));
        const Entity other = s.spawn("Human", 57.5f, 41.0f);
        s.sim->step();
        s.sim->submit(DraftCommand{other, true});
        MIND_REQUIRE(thing != kNoEntity);
        MIND_REQUIRE(s.lift(thing, 45.0f, 40.0f, 1.6f));
        const float x0 = mindTestAt(*s.sim, other).x;
        s.aimAt(AbilityAction::Throw, 45.0f, 40.0f, 1.6f, 0.0f, 0.0f, 0.0f, false, other);
        bool struck = false;
        for (int i = 0; i < 60 && !struck; ++i) {
            s.sim->step();
            struck = mindTestTold(*s.sim, EventType::ThingImpact, "pawn") > 0;
        }
        CHECK(struck);
        hurt[k] = mindTestHurt(*s.sim, other);
        s.steps(90);
        went[k] = mindTestAt(*s.sim, other).x - x0;
    }
    CHECK(hurt[0] > 25.0f);
    CHECK(hurt[1] < 0.4f * hurt[0]);
    CHECK(went[0] > 1.5f);
}

TEST_CASE("Any way: straight up comes back down, a slam into the ground hurts more than letting go") {
    MindScene s = mindTestScene();
    const Entity a = s.spawn("Human", 45.5f, 40.5f);
    s.sim->step();
    MIND_REQUIRE(s.lift(a, 45.0f, 40.0f, 3.0f));
    s.aimAt(AbilityAction::Throw, 45.0f, 40.0f, 3.0f, 0.0f, 0.0f, 1.0f, true);
    float highest = 0.0f;
    for (int i = 0; i < 40; ++i) {
        s.sim->step();
        if (const Thrown* t = s.sim->things().registry().try_get<Thrown>(a)) {
            highest = std::max(highest, t->z - s.ground(45, 40));
        }
    }
    CHECK(highest > 18.0f);  // 25 m/s and more straight up

    float hurt[2] = {0.0f, 0.0f};
    for (int k = 0; k < 2; ++k) {
        MindScene d = mindTestScene();
        const Entity b = d.spawn("Human", 45.5f, 40.5f);
        d.sim->step();
        MIND_REQUIRE(d.lift(b, 45.0f, 40.0f, 3.0f));
        const float z = d.ground(45, 40) + 3.0f;
        const ThrowPath path = d.sim->abilities().path(*d.grip(), 0.0f, 0.0f, -1.0f, true, kNoEntity);
        CHECK(path.lands);
        CHECK(path.nz > 0.7f);
        CHECK(path.selfDamage > 20.0f);
        CHECK(z > path.z);
        if (k == 0) {
            d.order(AbilityAction::Drop);
        } else {
            d.aimAt(AbilityAction::Throw, 45.0f, 40.0f, 3.0f, 0.0f, 0.0f, -1.0f, true);
        }
        d.steps(60);
        hurt[k] = mindTestHurt(*d.sim, b);
    }
    CHECK(hurt[1] > 20.0f);
    CHECK(hurt[1] > 2.0f * hurt[0]);
}

TEST_CASE("Set down gently: no harm at all") {
    MindScene s = mindTestScene();
    const Entity a = s.spawn("Human", 45.5f, 40.5f);
    const Entity rock = s.spawn("ChunkGranite", 42.5f, 44.5f);
    s.sim->step();
    MIND_REQUIRE(s.lift(a, 45.0f, 40.0f, 3.0f));
    s.order(AbilityAction::SetDown);
    s.steps(150);
    CHECK(s.grip() == nullptr);
    CHECK_FALSE(s.sim->thrown().held(a));
    CHECK(mindTestHurt(*s.sim, a) < 0.01f);
    s.sim->abilities().noWait = true;
    s.steps(1);
    const int before = s.sim->things().registry().all_of<HitPoints>(rock) ? s.sim->things().registry().get<HitPoints>(rock).current : 0;
    MIND_REQUIRE(s.lift(rock, 42.0f, 44.0f, 3.0f));
    s.order(AbilityAction::SetDown);
    s.steps(150);
    CHECK(s.sim->things().spawned(rock));
    CHECK((s.sim->things().registry().all_of<HitPoints>(rock) ? s.sim->things().registry().get<HitPoints>(rock).current : 0) == before);
}

TEST_CASE("Concentration: a stun, a stagger, a knockdown or a hard blow lets it fall") {
    for (int k = 0; k < 4; ++k) {
        CAPTURE(k);
        MindScene s = mindTestScene();
        const Entity rock = s.spawn("ChunkGranite", 45.5f, 40.5f);
        MIND_REQUIRE(s.lift(rock, 45.0f, 40.0f, 3.0f));
        if (k == 0) {
            s.sim->things().registry().emplace_or_replace<Stunned>(s.caster, Stunned{20});
        } else if (k == 1) {
            s.sim->combat().stagger(s.caster);
        } else if (k == 2) {
            s.sim->combat().knockDown(s.caster, HitFrom{}, 10.0f);
        } else {
            s.sim->submit(DamagePawnCommand{s.caster, "Blunt", 20.0f, -1});
        }
        bool broken = false;
        for (int i = 0; i < 4; ++i) {
            s.sim->step();
            broken = broken || mindTestTold(*s.sim, EventType::Mind, "broken") > 0;
        }
        CHECK(broken);
        CHECK(s.grip() == nullptr);
        s.steps(90);
        CHECK(s.sim->things().spawned(rock));
    }
}

TEST_CASE("What can't be lifted says why") {
    MindScene s = mindTestScene();
    const AbilityDef& tk = *s.sim->abilities().find("Telekinesis");
    const auto why = [&](Entity e) {
        float kg = 0.0f;
        std::string text;
        return s.sim->abilities().canGrab(s.caster, tk, e, kg, text) ? std::string("yes") : text;
    };
    CHECK(why(s.caster) == "not yourself");
    const Entity wall = s.spawn("Wall", 44, 44);
    CHECK(why(wall) == "bolted down");
    const Entity cow = s.spawn("Muffalo", 47, 40);
    CHECK(why(cow) == "too heavy");
    const Entity far = s.spawn("ChunkGranite", 65.5f, 40.5f);
    CHECK(why(far) == "out of range");
    const Entity chair = s.spawn("DiningChair", 42, 38);
    CHECK(why(chair) == "yes");
    // Behind a wall.
    for (int y = 34; y <= 38; ++y) {
        s.spawn("Wall", 36, static_cast<float>(y));
    }
    const Entity hidden = s.spawn("ChunkGranite", 33.5f, 34.5f);
    CHECK(why(hidden) == "not in sight");
}

TEST_CASE("A chair flies, breaks on a wall or lands as it lies, and a heavy thing at a wall takes hit points off it") {
    MindScene s = mindTestScene();
    const Entity chair = s.spawn("DiningChair", 45, 42);
    std::vector<Entity> walls;
    for (int y = 34; y <= 48; ++y) {
        walls.push_back(s.spawn("Wall", 55, static_cast<float>(y)));
    }
    const Entity rock = s.spawn("ChunkGranite", 45.5f, 38.5f);
    MIND_REQUIRE(chair != kNoEntity);
    MIND_REQUIRE(walls[6] != kNoEntity);
    s.sim->abilities().noWait = true;
    s.sim->abilities().freeMana = true;
    const auto wallHp = [&] {
        int sum = 0;
        for (const Entity w : walls) {
            sum += s.sim->things().exists(w) ? s.sim->things().registry().get<HitPoints>(w).current : 0;
        }
        return sum;
    };
    const int whole = wallHp();
    MIND_REQUIRE(s.lift(rock, 46.0f, 40.0f, 1.8f));
    s.aimAt(AbilityAction::Throw, 46.0f, 40.0f, 1.8f, 1.0f, 0.0f, 0.05f, true);
    s.steps(150);
    CHECK(wallHp() < whole - 60);
    CHECK((!s.sim->things().exists(rock) || mindTestAt(*s.sim, rock).x < 55.5f || wallHp() < whole - 200));
    MIND_REQUIRE(s.lift(chair, 45.0f, 42.0f, 2.5f));
    s.aimAt(AbilityAction::Throw, 45.0f, 42.0f, 2.5f, 0.0f, 1.0f, 0.3f, true);
    s.steps(200);
    CHECK(s.sim->flung().bodies().empty());
    if (s.sim->things().exists(chair)) {
        CHECK(s.sim->things().spawned(chair));
        CHECK(mindTestAt(*s.sim, chair).y > 50.0f);
        CHECK(s.sim->map().buildingAt(s.sim->things().registry().get<Footprint>(chair).origin) == chair);
    }
}

TEST_CASE("A thrown stone sends a loose one flying: momentum goes on") {
    MindScene s = mindTestScene();
    const Entity rock = s.spawn("ChunkGranite", 45.5f, 40.5f);
    const Entity wood = s.spawn("WoodLog", 54.5f, 40.5f, 20);
    MIND_REQUIRE(s.lift(rock, 45.0f, 40.5f, 1.5f));
    s.aimAt(AbilityAction::Throw, 45.0f, 40.5f, 1.5f, 54.4f, 40.5f, s.ground(54.4f, 40.5f) + 0.25f);
    bool told = false;
    for (int i = 0; i < 60; ++i) {
        s.sim->step();
        told = told || mindTestTold(*s.sim, EventType::ThingImpact, "loose") > 0;
    }
    CHECK(told);
    s.steps(200);
    MIND_REQUIRE(s.sim->things().spawned(wood));
    CHECK(mindTestAt(*s.sim, wood).x > 55.6f);
}

TEST_CASE("The developer's ticks give any ability, talent or power and take back only what they gave") {
    MindScene s = mindTestScene();
    AbilityCommand c;
    c.pawn = s.caster;
    c.action = AbilityAction::Grant;
    c.key = "power:" + s.sim->resonance().powers().front().defName;
    s.sim->submit(c);
    s.steps(1);
    CHECK(s.sim->resonance().knows(s.caster, s.sim->resonance().powers().front().def));
    Snapshot snap;
    s.sim->writeSnapshot(snap);
    MIND_REQUIRE(snap.abilities.size() == 1);
    CHECK(snap.abilities[0].granted.size() == 2);
    c.action = AbilityAction::Take;
    s.sim->submit(c);
    s.steps(1);
    CHECK_FALSE(s.sim->resonance().knows(s.caster, s.sim->resonance().powers().front().def));
    CHECK(s.sim->resonance().attunement(s.caster) == nullptr);
    c.key = "ability:Telekinesis";
    s.sim->submit(c);
    s.steps(1);
    CHECK_FALSE(s.sim->abilities().knows(s.caster, "Telekinesis"));
    AbilityCommand o;
    o.action = AbilityAction::Options;
    o.x = 1.0f;
    o.y = 1.0f;
    s.sim->submit(o);
    s.steps(1);
    CHECK(s.sim->abilities().freeMana);
    CHECK(s.sim->abilities().noWait);
}

TEST_CASE("Dragged through the air: any way, as fast as its weight allows, and then it stays there") {
    MindScene s = mindTestScene();
    const AbilityDef a = *s.sim->abilities().find("Telekinesis");
    CHECK(s.sim->abilities().dragSpeedOf(a, 300.0f) == doctest::Approx(1.333f).epsilon(0.01));
    CHECK(s.sim->abilities().dragSpeedOf(a, 100.0f) == doctest::Approx(4.0f));
    CHECK(s.sim->abilities().dragSpeedOf(a, 1.0f) == doctest::Approx(a.dragTop));
    for (const char* def : {"ChunkGranite", "Human"}) {
        CAPTURE(def);
        s = mindTestScene();
        s.sim->submit(AbilityCommand{AbilityAction::Options, kNoEntity, "", kNoEntity, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, false});
        const Entity what = s.spawn(def, 46.0f, 40.0f);
        s.sim->step();
        MIND_REQUIRE(s.lift(what, 46.0f, 40.0f, 2.5f));
        const float top = s.sim->abilities().dragSpeedOf(a, s.grip()->kg);
        const struct {
            float x, y, z;
        } ways[] = {{0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}, {0.0f, -1.0f, 0.0f}};
        for (const auto& way : ways) {
            s.drag(true, way.x, way.y, way.z);
            s.steps(18);
            MIND_REQUIRE(s.grip() != nullptr);
            const MindGrip before = *s.grip();
            CHECK(before.vx * way.x + before.vy * way.y + before.vz * way.z == doctest::Approx(top).epsilon(0.08));
            s.steps(6);
            MIND_REQUIRE(s.grip() != nullptr);
            const float went = (s.grip()->x - before.x) * way.x + (s.grip()->y - before.y) * way.y + (s.grip()->z - before.z) * way.z;
            CHECK(went == doctest::Approx(top * 0.2f).epsilon(0.1));
        }
        // Let go of the drag: it comes to rest there, whatever the aim does, and can still be thrown.
        s.drag(false);
        s.steps(12);
        MIND_REQUIRE(s.grip() != nullptr);
        const MindGrip rests = *s.grip();
        CHECK(rests.placed);
        s.aimAt(AbilityAction::Aim, 40.0f, 46.0f, 3.0f, 60.0f, 40.0f, s.ground(60.0f, 40.0f));
        s.steps(12);
        MIND_REQUIRE(s.grip() != nullptr);
        CHECK(std::hypot(s.grip()->x - rests.x, s.grip()->y - rests.y) < 0.35f);
        CHECK(std::abs(s.grip()->z - rests.z) < 0.35f);
        CHECK(s.grip()->aimX == doctest::Approx(60.0f));
        s.aimAt(AbilityAction::Throw, 40.0f, 46.0f, 3.0f, 60.0f, 40.0f, s.ground(60.0f, 40.0f));
        s.steps(60);
        float x = 0.0f, y = 0.0f, z = 0.0f;
        MIND_REQUIRE(s.sim->abilities().middleOf(what, x, y, z));
        CHECK(x > rests.x + 5.0f);
    }
}

TEST_CASE("Dragged no farther than the mind reaches, not into the ground and not into its holder") {
    const struct {
        float x, z;
    } ways[] = {{1.0f, 0.0f}, {0.0f, -1.0f}, {-1.0f, 0.0f}};
    for (const auto& way : ways) {
        CAPTURE(way.x);
        CAPTURE(way.z);
        MindScene s = mindTestScene();
        const Entity what = s.spawn("ChunkGranite", way.x > 0.0f ? 58.0f : 43.0f, 40.0f);
        s.sim->step();
        MIND_REQUIRE(s.lift(what, way.x > 0.0f ? 58.0f : 43.0f, 40.0f, 1.3f));
        s.drag(true, way.x, 0.0f, way.z);
        for (int i = 0; i < 80 && s.grip() != nullptr; ++i) {
            s.sim->step();
            if (s.grip() == nullptr) {
                break;
            }
            const float off = s.grip()->x - 40.0f;
            CHECK(off < 20.6f);
            // It may slide past over their head, never through them.
            CHECK(std::hypot(off, s.grip()->y - 40.0f, s.grip()->z - s.ground(40.0f, 40.0f) - 1.25f) > 0.8f);
            CHECK(s.grip()->z > s.ground(s.grip()->x, 40.0f) + 0.1f);
        }
        CHECK(mindTestTold(*s.sim, EventType::Mind, "broken") == 0);
    }
}

TEST_CASE("Saved with a person hanging and a stone in the air, it goes on the same") {
    for (int k = 0; k < 3; ++k) {
        CAPTURE(k);
        MindScene s = mindTestScene();
        const Entity what = k == 0 ? s.spawn("Human", 45.5f, 40.5f) : s.spawn("ChunkGranite", 45.5f, 40.5f);
        s.sim->step();
        MIND_REQUIRE(s.lift(what, 45.0f, 40.0f, 2.5f));
        if (k == 1) {
            s.aimAt(AbilityAction::Throw, 45.0f, 40.0f, 2.5f, 1.0f, 0.3f, 0.6f, true);
            s.steps(12);
            MIND_REQUIRE(s.sim->flung().find(what) != nullptr);
        }
        if (k == 2) {
            s.drag(true, 0.0f, 0.8f, 0.4f);
            s.steps(12);
            MIND_REQUIRE(s.grip() != nullptr && s.grip()->drag);
        }
        SaveLoadResult loaded = loadSim(saveSim(*s.sim), mindTestDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        MIND_REQUIRE(loaded.sim != nullptr);
        std::unique_ptr<Sim> back = std::move(loaded.sim);
        CHECK(back->stateHash() == s.sim->stateHash());
        for (int i = 0; i < 120; ++i) {
            s.sim->step();
            back->step();
        }
        CHECK(back->stateHash() == s.sim->stateHash());
    }
}

TEST_CASE("Abilities: each waits by its mana or focus, but for those sneed gave a wait") {
    const auto defs = mindTestDefs();
    MindScene s = mindTestScene();
    const AbilityRules& r = s.sim->abilities().rules();
    CHECK(r.waitCheap == 10.0f);
    CHECK(r.waitDear == 20.0f);
    int byRule = 0;
    for (const AbilityDef& a : s.sim->abilities().abilities()) {
        CAPTURE(a.defName);
        const Def& def = defs->get(a.def);
        if (def.has("cooldown")) {
            CHECK(a.cooldown == static_cast<float>(def.number("cooldown")));
            continue;
        }
        ++byRule;
        CHECK(a.cooldown == (std::max(a.mana, a.focus) >= r.dearFrom ? r.waitDear : r.waitCheap));
    }
    CHECK(byRule >= 9);
    CHECK(s.sim->abilities().find("Knell")->cooldown == 10.0f);
    CHECK(s.sim->abilities().find("Singularity")->cooldown == 20.0f);
    CHECK(s.sim->abilities().find("Telekinesis")->cooldown == 15.0f);
    CHECK(s.sim->abilities().find("Fireball")->cooldown == 25.0f);
}
