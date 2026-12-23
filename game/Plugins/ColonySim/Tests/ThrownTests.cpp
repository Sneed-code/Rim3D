// Thrown bodies (sneed 2026-12-23, docs/design/thrown-bodies.md): the T-rex's grab, people struck by vehicles and heavy
// runners, riders flung off, all by one rule: weight and speed decide the throw, walls and the ground stop it and hurt.

#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Map.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Riding.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define THROW_REQUIRE(...)                                   \
    do {                                                     \
        const bool throwOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(throwOk, #__VA_ARGS__);                \
        if (!throwOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> throwTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> throwTestSim(uint64_t seed = 7, int size = 96) {
    auto sim = std::make_unique<Sim>(SimSettings{seed, size, 0, 0, true}, throwTestDefs());
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            sim->plants().remove(CellPos{x, y, 0});  // no trees to fly into
        }
    }
    return sim;
}

Entity throwTestSpawn(Sim& sim, const char* def, float x, float y) {
    const Entity e = sim.things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    if (e != kNoEntity) {
        Position& p = sim.things().registry().get<Position>(e);
        p.x = x;
        p.y = y;
    }
    return e;
}

float throwTestHurt(Sim& sim, Entity e) {
    float sum = 0.0f;
    for (const Injury& i : sim.things().registry().get<Health>(e).injuries) {
        sum += i.severity;
    }
    return sum;
}

int throwTestCount(const Sim& sim, EventType type, Entity thing, const char* what) {
    int n = 0;
    for (const Event& e : sim.events()) {
        n += e.type == type && e.thing == thing && e.message == what ? 1 : 0;
    }
    return n;
}

// A T-rex and a drafted pawn it is after, the pawn 6 m off.
struct GrabScene {
    std::unique_ptr<Sim> sim;
    Entity rex = kNoEntity;
    Entity pawn = kNoEntity;
};

GrabScene throwTestScene(uint64_t seed = 7) {
    GrabScene s;
    s.sim = throwTestSim(seed);
    s.rex = throwTestSpawn(*s.sim, "TRex", 40, 40);
    s.pawn = throwTestSpawn(*s.sim, "Human", 46.3f, 40);
    s.sim->step();
    s.sim->submit(DraftCommand{s.pawn, true});
    s.sim->animals().enrage(s.rex, AnimalTemper::Manhunter, s.pawn);
    return s;
}

bool throwTestUntilHeld(GrabScene& s) {
    for (int i = 0; i < 400 && !s.sim->thrown().held(s.pawn); ++i) {
        s.sim->step();
    }
    return s.sim->thrown().held(s.pawn);
}

Aircraft& throwTestCraft(Sim& sim, uint32_t id) { return const_cast<Aircraft&>(*sim.aircraft().find(id)); }

// The car's own run-up: straight at the spot 10 m on.
uint32_t throwTestCar(Sim& sim, const char* def, float x, float y, float speed) {
    uint32_t id = 0;
    std::string error;
    CHECK_MESSAGE(sim.aircraft().spawn(sim.defs().idOf("Things", def), x, y, 0.0f, 1, id, error), error);
    throwTestCraft(sim, id).vx = speed;
    return id;
}

}  // namespace

TEST_CASE("thrown: a T-rex takes someone in its jaws, lifts, shakes and flings them, and they get up") {
    GrabScene s = throwTestScene();
    Sim& sim = *s.sim;
    entt::registry& reg = sim.things().registry();
    THROW_REQUIRE(s.rex != kNoEntity && s.pawn != kNoEntity);
    THROW_REQUIRE(sim.thrown().grabSpec(s.rex) != nullptr);
    float highest = 0.0f;
    float fastest = 0.0f;
    int jaws = 0;
    int shakes = 0;
    int grounds = 0;
    int heldFor = 0;
    int flewFor = 0;
    float fromX = 0.0f;
    float fromY = 0.0f;
    float farthest = 0.0f;
    bool shown = false;
    bool up = false;
    float hurt = 0.0f;
    for (int i = 0; i < 700 && !up; ++i) {
        sim.step();
        THROW_REQUIRE(reg.valid(s.pawn) && !reg.get<Health>(s.pawn).dead);
        hurt += throwTestHurt(sim, s.pawn);
        reg.replace<Health>(s.pawn, Health{});  // tough enough to get up whatever the seed: this is about the moves
        sim.health().refresh(s.pawn);
        const Position& at = reg.get<Position>(s.pawn);
        if (sim.thrown().held(s.pawn)) {
            ++heldFor;
            highest = std::max(highest, reg.get<Held>(s.pawn).z);
            CHECK(reg.all_of<KnockedDown>(s.pawn));
            fromX = at.x;
            fromY = at.y;
            if (!shown) {
                shown = true;
                Snapshot snap;
                sim.writeSnapshot(snap);
                const ThingView* prey = snap.find(s.pawn);
                const ThingView* beast = snap.find(s.rex);
                CHECK((prey != nullptr && prey->heldBy == s.rex));
                CHECK((beast != nullptr && beast->grabStep > 0 && beast->grabPrey == s.pawn));
            }
        } else if (sim.thrown().flying(s.pawn)) {
            ++flewFor;
            const Thrown& t = reg.get<Thrown>(s.pawn);
            fastest = std::max(fastest, std::sqrt(t.vx * t.vx + t.vy * t.vy + t.vz * t.vz) * 30.0f);
            farthest = std::max(farthest, std::sqrt((at.x - fromX) * (at.x - fromX) + (at.y - fromY) * (at.y - fromY)));
        } else if (flewFor > 0) {
            up = !reg.all_of<KnockedDown>(s.pawn);
            reg.remove<Animal>(s.rex);  // it has had its turn
            reg.remove<Fighter>(s.rex);
        }
        jaws += throwTestCount(sim, EventType::BodyImpact, s.pawn, "jaws");
        shakes += throwTestCount(sim, EventType::BodyImpact, s.pawn, "shake");
        grounds += throwTestCount(sim, EventType::BodyImpact, s.pawn, "ground");
    }
    MESSAGE("held ", heldFor, " steps up to ", highest, " m, flew ", flewFor, " steps at ", fastest, " m/s for ", farthest, " m, ground ", grounds, ", hurt ",
            hurt);
    CHECK(jaws == 1);
    CHECK(shakes == 3);
    CHECK(heldFor >= 80);
    CHECK(heldFor <= 90);
    CHECK(highest > 4.0f);
    CHECK(fastest > 8.0f);
    CHECK(flewFor > 20);
    CHECK(farthest > 4.0f);
    CHECK(grounds >= 1);
    CHECK(up);
}

TEST_CASE("thrown: the jaws close on air when the prey is gone from under them") {
    GrabScene s = throwTestScene();
    Sim& sim = *s.sim;
    entt::registry& reg = sim.things().registry();
    for (int i = 0; i < 400 && !sim.thrown().grabbing(s.rex); ++i) {
        sim.step();
    }
    THROW_REQUIRE(sim.thrown().grabbing(s.rex));
    const int aim = sim.thrown().grabSpec(s.rex)->aimSteps;
    int snaps = 0;
    for (int i = 0; i < 40; ++i) {
        if (reg.valid(s.rex) && reg.all_of<Grab>(s.rex) && reg.get<Grab>(s.rex).step == aim + 2) {
            reg.get<Position>(s.pawn).y += 3.0f;  // a roll to the side after it has taken aim
        }
        sim.step();
        snaps += throwTestCount(sim, EventType::BodyImpact, s.rex, "snap");
    }
    CHECK(snaps == 1);
    CHECK_FALSE(sim.thrown().held(s.pawn));
}

TEST_CASE("thrown: hurt enough, the T-rex drops whom it holds") {
    GrabScene s = throwTestScene();
    Sim& sim = *s.sim;
    THROW_REQUIRE(throwTestUntilHeld(s));
    sim.stepMany(20);
    THROW_REQUIRE(sim.thrown().held(s.pawn));
    Rng rng(3);
    const DefId bullet = sim.health().damageTypeId("Bullet");
    const int parts = static_cast<int>(sim.health().bodyParts(sim.defs().idOf("Things", "TRex")).size());
    for (int i = 0; i < 30; ++i) {
        sim.health().applyDamage(s.rex, bullet, 12.0f, i % 2 == 0 ? 0 : std::min(1, parts - 1), rng);  // the trunk
    }
    int dropped = 0;
    for (int i = 0; i < 3; ++i) {
        sim.step();
        dropped += throwTestCount(sim, EventType::BodyImpact, s.pawn, "dropped");
    }
    CHECK_FALSE(sim.thrown().held(s.pawn));
    CHECK((dropped == 1 || sim.health().incapacitated(s.rex)));
}

namespace {

// How the grip ended for the prey: flung (fast), dropped (slowly), and what the beast is at.
struct GripEnd {
    int dropped = 0;
    int bites = 0;       // MeleeHit events by the beast on the prey while it had them
    float fastest = 0.0f;  // sideways, metres a second, once out of the jaws
    int heldFor = 0;
};

GripEnd throwTestFollow(GrabScene& s, int steps) {
    GripEnd out;
    const entt::registry& reg = s.sim->things().registry();
    for (int i = 0; i < steps; ++i) {
        s.sim->step();
        out.dropped += throwTestCount(*s.sim, EventType::BodyImpact, s.pawn, "dropped");
        if (!reg.valid(s.pawn)) {
            continue;
        }
        out.heldFor += s.sim->thrown().held(s.pawn) ? 1 : 0;
        if (const Thrown* t = reg.try_get<Thrown>(s.pawn)) {
            out.fastest = std::max(out.fastest, std::sqrt(t->vx * t->vx + t->vy * t->vy) * 30.0f);
        }
    }
    return out;
}

}  // namespace

TEST_CASE("thrown: the bite is a melee blow: a bite wound on the trunk, blood, and armour counts") {
    float amount[2] = {0.0f, 0.0f};
    constexpr int kSeeds = 5;
    for (int run = 0; run < 2 * kSeeds; ++run) {
        const int armoured = run % 2;
        GrabScene s = throwTestScene(static_cast<uint64_t>(7 + run / 2));
        Sim& sim = *s.sim;
        entt::registry& reg = sim.things().registry();
        if (armoured == 1) {
            const Entity vest = throwTestSpawn(sim, "Apparel_CataphractArmor", 48, 44);
            THROW_REQUIRE(vest != kNoEntity);
            THROW_REQUIRE(sim.combat().equip(s.pawn, vest));
        }
        const DefId bite = sim.health().damageTypeId("Bite");
        THROW_REQUIRE(bite.valid());
        int blows = 0;
        for (int i = 0; i < 400 && blows == 0; ++i) {
            sim.step();
            for (const Event& e : sim.events()) {
                if (e.type == EventType::MeleeHit && e.thing == s.rex && e.target == s.pawn) {
                    ++blows;
                    amount[armoured] += e.amount;
                    CHECK(e.def == reg.get<Thing>(s.rex).def);
                    CHECK(e.z > 0.5f);
                    CHECK((e.message == "hit" || e.message == "deflected"));
                }
            }
        }
        CHECK(blows == 1);
        CHECK(sim.thrown().held(s.pawn));
        if (armoured == 0) {
            bool bleeds = false;
            for (const Injury& w : reg.get<Health>(s.pawn).injuries) {
                bleeds = bleeds || w.severity > 0.0f;
            }
            CHECK(bleeds);
            sim.health().refresh(s.pawn);
            CHECK(reg.get<Health>(s.pawn).bleedPerDay > 0.0f);
        }
    }
    MESSAGE("bare ", amount[0], ", in power armour ", amount[1]);
    CHECK(amount[0] == doctest::Approx(45.0f * kSeeds));
    CHECK(amount[1] < amount[0]);
}

TEST_CASE("thrown: killed in the jaws, nobody is flung: the body falls and the beast goes on") {
    for (const bool byTeeth : {true, false}) {
        CAPTURE(byTeeth);
        GrabScene s = throwTestScene();
        Sim& sim = *s.sim;
        entt::registry& reg = sim.things().registry();
        THROW_REQUIRE(throwTestUntilHeld(s));
        const GrabSpec& spec = *sim.thrown().grabSpec(s.rex);
        if (byTeeth) {
            // Nearly dead already: the next shake does it.
            while (reg.get<Grab>(s.rex).step < spec.shakes.front() - 1) {
                sim.step();
            }
            Rng rng(5);
            const int torso = sim.combat().hitboxPart(s.pawn, "torso");
            for (int i = 0; i < 200 && !reg.get<Health>(s.pawn).dead && sim.health().partHitPoints(s.pawn, torso) > 1.0f; ++i) {
                sim.health().applyDamage(s.pawn, sim.health().damageTypeId("Blunt"), 1.0f, torso, rng);
            }
            THROW_REQUIRE(!reg.get<Health>(s.pawn).dead);
        } else {
            sim.stepMany(15);
            sim.health().kill(s.pawn, DeathCause::VitalPartLost);
        }
        THROW_REQUIRE(sim.thrown().held(s.pawn));
        int left = spec.flingStep;
        while (left-- > 0 && sim.thrown().held(s.pawn)) {
            sim.step();
        }
        CHECK(reg.get<Health>(s.pawn).dead);
        CHECK_FALSE(sim.thrown().held(s.pawn));
        CHECK_FALSE(sim.thrown().grabbing(s.rex));
        const GripEnd end = throwTestFollow(s, 150);
        CHECK(end.fastest <= 3.01f);  // it fell, it wasn't thrown
        CHECK(end.heldFor == 0);
        CHECK_FALSE(sim.thrown().flying(s.pawn));  // and lies there
        CHECK(reg.valid(s.rex));
        CHECK_FALSE(sim.health().incapacitated(s.rex));
        CHECK_FALSE(reg.all_of<Stunned>(s.rex));
    }
}

TEST_CASE("thrown: a body burst in the jaws leaves nothing to fling or drop") {
    GrabScene s = throwTestScene();
    Sim& sim = *s.sim;
    entt::registry& reg = sim.things().registry();
    THROW_REQUIRE(throwTestUntilHeld(s));
    sim.stepMany(10);
    const int torso = sim.combat().hitboxPart(s.pawn, "torso");
    const DefId bite = sim.health().damageTypeId("Bite");
    sim.health().kill(s.pawn, DeathCause::VitalPartLost);
    for (int i = 0; i < 60 && !sim.health().gibbed(s.pawn); ++i) {
        sim.health().applyHit(s.pawn, bite, 60.0f, torso);
    }
    THROW_REQUIRE(sim.health().gibbed(s.pawn));
    const GripEnd end = throwTestFollow(s, 60);
    CHECK(end.dropped == 0);
    CHECK(end.fastest == 0.0f);
    CHECK_FALSE(sim.thrown().held(s.pawn));
    CHECK_FALSE(sim.thrown().grabbing(s.rex));
    CHECK(reg.valid(s.rex));
}

TEST_CASE("thrown: the beast killed, stunned, or its prey gone: the grip ends there") {
    for (int how = 0; how < 3; ++how) {
        CAPTURE(how);
        GrabScene s = throwTestScene();
        Sim& sim = *s.sim;
        entt::registry& reg = sim.things().registry();
        THROW_REQUIRE(throwTestUntilHeld(s));
        sim.stepMany(12);
        THROW_REQUIRE(sim.thrown().held(s.pawn));
        if (how == 0) {
            sim.health().kill(s.rex, DeathCause::VitalPartLost);
        } else if (how == 1) {
            Stunned stun;
            stun.stepsLeft = 200;
            reg.emplace_or_replace<Stunned>(s.rex, stun);
        } else {
            sim.things().destroy(s.pawn);
        }
        const GripEnd end = throwTestFollow(s, 90);
        CHECK_FALSE(sim.thrown().grabbing(s.rex));
        if (how < 2) {
            CHECK(end.dropped == 1);
            CHECK(end.heldFor == 0);
            CHECK(end.fastest <= 3.01f);
            CHECK_FALSE(reg.all_of<Held>(s.pawn));
        } else {
            CHECK_FALSE(reg.valid(s.pawn));
        }
    }
}

TEST_CASE("thrown: the jaws are on the side the clip has them, and it flings to its own left") {
    GrabScene s = throwTestScene();
    Sim& sim = *s.sim;
    entt::registry& reg = sim.things().registry();
    THROW_REQUIRE(throwTestUntilHeld(s));
    const GrabSpec& spec = *sim.thrown().grabSpec(s.rex);
    bool seen = false;
    for (int i = 0; i < 120 && !sim.thrown().flying(s.pawn); ++i) {
        reg.replace<Health>(s.pawn, Health{});
        sim.health().refresh(s.pawn);
        sim.step();
        const int step = reg.get<Grab>(s.rex).step - 1;
        for (const GrabSpec::Key& k : spec.track) {
            if (static_cast<int>(k.step) != step || std::fabs(k.left) < 1.5f || !sim.thrown().held(s.pawn)) {
                continue;
            }
            const Position& a = reg.get<Position>(s.rex);
            const Position& b = reg.get<Position>(s.pawn);
            const Posture& f = reg.get<Posture>(s.rex);
            // The map's y is to the right of its x (Unreal draws it so): left of the way it faces is (fy, -fx).
            CHECK((b.x - a.x) * f.facingY - (b.y - a.y) * f.facingX == doctest::Approx(k.left).epsilon(0.05));
            seen = true;
        }
    }
    CHECK(seen);
    THROW_REQUIRE(sim.thrown().flying(s.pawn));
    const Thrown& t = reg.get<Thrown>(s.pawn);
    const Posture& f = reg.get<Posture>(s.rex);
    CHECK(t.vx * f.facingY - t.vy * f.facingX > 0.0f);
}

TEST_CASE("thrown: a save with someone in the jaws, and one with them in the air, go on the same") {
    GrabScene s = throwTestScene();
    Sim& sim = *s.sim;
    THROW_REQUIRE(throwTestUntilHeld(s));
    for (int part = 0; part < 2; ++part) {
        if (part == 1) {
            for (int i = 0; i < 200 && !sim.thrown().flying(s.pawn); ++i) {
                sim.step();
            }
            THROW_REQUIRE(sim.thrown().flying(s.pawn));
        }
        sim.stepMany(5);
        const std::vector<uint8_t> bytes = saveSim(sim);
        SaveLoadResult one = loadSim(bytes, throwTestDefs());
        SaveLoadResult two = loadSim(bytes, throwTestDefs());
        THROW_REQUIRE(one.sim != nullptr && two.sim != nullptr);
        CHECK(saveSim(*one.sim) == bytes);
        CHECK(one.sim->stateHash() == sim.stateHash());
        one.sim->stepMany(120);
        two.sim->stepMany(120);
        CHECK(one.sim->stateHash() == two.sim->stateHash());
    }
}

TEST_CASE("thrown: a wall stops a flung body, bounces it back, and hurts more than open ground") {
    float hurt[2] = {0.0f, 0.0f};
    float ended[2] = {0.0f, 0.0f};
    for (int walled = 0; walled < 2; ++walled) {
        auto sim = throwTestSim();
        entt::registry& reg = sim->things().registry();
        const Entity pawn = throwTestSpawn(*sim, "Human", 30.5f, 40.5f);
        for (int y = 36; walled == 1 && y <= 45; ++y) {
            THROW_REQUIRE(sim->things().spawn("Wall", CellPos{34, y, 0}) != kNoEntity);
        }
        sim->step();
        THROW_REQUIRE(sim->thrown().fling(pawn, 11.0f, 0.0f, 3.0f, 1.0f, ThrowCause::Vehicle, kNoEntity));
        int walls = 0;
        float farX = 0.0f;
        for (int i = 0; i < 400 && sim->thrown().flying(pawn); ++i) {
            sim->step();
            walls += throwTestCount(*sim, EventType::BodyImpact, pawn, "wall");
            farX = std::max(farX, reg.get<Position>(pawn).x);
        }
        CHECK_FALSE(sim->thrown().flying(pawn));
        hurt[walled] = throwTestHurt(*sim, pawn);
        ended[walled] = reg.get<Position>(pawn).x;
        CHECK((walled == 0 || walls > 0));
        if (walled == 1) {
            CHECK(farX < 34.0f);
            CHECK(ended[walled] < farX - 0.2f);  // it came back off it
        }
        for (int i = 0; i < 400 && reg.all_of<KnockedDown>(pawn); ++i) {
            sim->step();
        }
        CHECK((!reg.all_of<KnockedDown>(pawn) || sim->health().incapacitated(pawn)));
    }
    MESSAGE("hurt in the open ", hurt[0], " to ", ended[0], ", at the wall ", hurt[1], " to ", ended[1]);
    CHECK(hurt[1] > hurt[0]);
    CHECK(ended[0] > 35.0f);
}

TEST_CASE("thrown: a body flung into someone bowls them over") {
    auto sim = throwTestSim();
    entt::registry& reg = sim->things().registry();
    const Entity a = throwTestSpawn(*sim, "Human", 30.5f, 40.5f);
    const Entity b = throwTestSpawn(*sim, "Human", 33.0f, 40.5f);
    sim->step();
    reg.get<Position>(b).x = 33.0f;
    reg.get<Position>(b).y = reg.get<Position>(a).y;
    THROW_REQUIRE(sim->thrown().fling(a, 10.0f, 0.0f, 1.5f, 1.0f, ThrowCause::Beast, kNoEntity));
    int met = 0;
    bool down = false;
    for (int i = 0; i < 60; ++i) {
        sim->step();
        met += throwTestCount(*sim, EventType::BodyImpact, a, "pawn");
        down = down || reg.all_of<KnockedDown>(b);
    }
    CHECK(met == 1);
    CHECK(down);
}

TEST_CASE("thrown: a vehicle that hits someone flings them and loses speed by weight") {
    struct Hit {
        float lost = 0.0f;
        float flung = 0.0f;
        float hurt = 0.0f;
    };
    const auto run = [](const char* car, const char* body, float speed) {
        Hit out;
        auto sim = throwTestSim();
        entt::registry& reg = sim->things().registry();
        const Entity pawn = throwTestSpawn(*sim, body, 36.5f, 40.5f);
        if (Animal* animal = reg.try_get<Animal>(pawn)) {
            animal->temper = AnimalTemper::Manhunter;
        }
        const uint32_t id = throwTestCar(*sim, car, 30.5f, 40.5f, speed);
        for (int i = 0; i < 60; ++i) {
            const float before = sim->aircraft().find(id)->vx;
            reg.get<Position>(pawn).x = 36.5f;
            reg.get<Position>(pawn).y = 40.5f;
            const uint64_t runDowns = sim->thrown().runDowns();
            sim->step();
            if (sim->thrown().runDowns() > runDowns) {
                out.lost = before - sim->aircraft().find(id)->vx;
                out.hurt = throwTestHurt(*sim, pawn);
                if (const Thrown* t = reg.try_get<Thrown>(pawn)) {
                    out.flung = std::sqrt(t->vx * t->vx + t->vy * t->vy) * 30.0f;
                }
                break;
            }
        }
        MESSAGE(std::string(car), " at ", speed, " into ", std::string(body), ": loses ", out.lost, " m/s, flings at ", out.flung, ", hurt ", out.hurt);
        return out;
    };
    const Hit quad = run("Vehicle_Motorcycle", "Human", 12.0f);
    const Hit buggy = run("Vehicle_Buggy", "Human", 12.0f);
    const Hit truck = run("Vehicle_Technical", "Human", 12.0f);
    const Hit horse = run("Vehicle_Buggy", "Horse", 12.0f);
    CHECK(quad.lost > buggy.lost);
    CHECK(buggy.lost > truck.lost);
    CHECK(truck.lost > 0.1f);
    CHECK(horse.lost > 2.0f * buggy.lost);
    CHECK(truck.flung > quad.flung);
    CHECK(buggy.flung > 6.0f);
    CHECK(buggy.hurt > 0.0f);
    CHECK(run("Vehicle_Buggy", "Human", 2.5f).hurt == 0.0f);  // slowly, it only shoves them aside
}

TEST_CASE("thrown: a motorcycle that hits something heavy stops short and both on it go over the bars") {
    auto sim = throwTestSim();
    entt::registry& reg = sim->things().registry();
    const Entity rider = throwTestSpawn(*sim, "Human", 30.5f, 42.5f);
    const Entity mate = throwTestSpawn(*sim, "Human", 30.5f, 38.5f);
    const Entity bull = throwTestSpawn(*sim, "Elephant", 38.5f, 40.5f);
    THROW_REQUIRE(rider != kNoEntity && mate != kNoEntity && bull != kNoEntity);
    reg.get<Animal>(bull).temper = AnimalTemper::Manhunter;
    const uint32_t id = throwTestCar(*sim, "Vehicle_Motorcycle", 30.5f, 40.5f, 0.0f);
    std::string why;
    THROW_REQUIRE(sim->riding().mountCraft(rider, id, 0, false, why));
    THROW_REQUIRE(sim->riding().mountCraft(mate, id, 1, false, why));
    throwTestCraft(*sim, id).vx = 14.0f;
    float farthest = 0.0f;
    bool flew = false;
    bool mateFlew = false;
    for (int i = 0; i < 90; ++i) {
        reg.get<Position>(bull).x = 38.5f;
        reg.get<Position>(bull).y = 40.5f;
        sim->step();
        flew = flew || sim->thrown().flying(rider);
        mateFlew = mateFlew || sim->thrown().flying(mate);
        farthest = std::max(farthest, reg.get<Position>(rider).x);
    }
    CHECK(flew);
    CHECK(mateFlew);
    CHECK(sim->riding().of(mate) == nullptr);
    CHECK(sim->riding().of(rider) == nullptr);
    CHECK(sim->aircraft().find(id)->vx < 3.0f);
    CHECK(farthest > 36.0f);
}

TEST_CASE("thrown: the computer's drivers don't run down their own, the player can") {
    for (const bool player : {false, true}) {
        CAPTURE(player);
        auto sim = throwTestSim();
        entt::registry& reg = sim->things().registry();
        const Entity driver = throwTestSpawn(*sim, "Human", 30.5f, 42.5f);
        const Entity mate = throwTestSpawn(*sim, "Human", 36.5f, 40.5f);
        const uint32_t id = throwTestCar(*sim, "Vehicle_Buggy", 30.5f, 40.5f, 0.0f);
        std::string why;
        THROW_REQUIRE(sim->riding().mountCraft(driver, id, 0, false, why));
        if (player) {
            reg.emplace_or_replace<PlayerControl>(driver);
        }
        throwTestCraft(*sim, id).vx = 12.0f;
        for (int i = 0; i < 40; ++i) {
            throwTestCraft(*sim, id).vx = std::max(8.0f, throwTestCraft(*sim, id).vx);
            sim->step();
        }
        CHECK((sim->thrown().runDowns() > 0) == player);
        CHECK((throwTestHurt(*sim, mate) > 0.0f) == player);
    }
}

TEST_CASE("thrown: a heavy beast at a run bowls people over, is checked by their weight, and picks up its pace") {
    auto sim = throwTestSim();
    entt::registry& reg = sim->things().registry();
    const Entity beast = throwTestSpawn(*sim, "Elephant", 30.5f, 40.5f);
    const Entity horse = throwTestSpawn(*sim, "Horse", 30.5f, 60.5f);
    const Entity a = throwTestSpawn(*sim, "Human", 32.2f, 40.5f);
    const Entity b = throwTestSpawn(*sim, "Human", 31.7f, 60.5f);
    THROW_REQUIRE(beast != kNoEntity && horse != kNoEntity && a != kNoEntity && b != kNoEntity);
    for (const Entity e : {beast, horse}) {
        reg.get<Animal>(e).temper = AnimalTemper::Manhunter;
        reg.get<Mover>(e).vx = 8.0f / 30.0f;
    }
    Rng rng(5);
    sim->thrown().step(rng);
    CHECK(sim->thrown().runDowns() == 2);
    CHECK(sim->thrown().flying(a));
    CHECK(sim->thrown().flying(b));
    THROW_REQUIRE(reg.all_of<Checked>(beast) && reg.all_of<Checked>(horse));
    CHECK(reg.get<Checked>(horse).keep < reg.get<Checked>(beast).keep);
    CHECK(reg.get<Mover>(horse).vx * 30.0f < 7.8f);
    for (int i = 0; i < 40; ++i) {
        sim->thrown().step(rng);
    }
    CHECK_FALSE(reg.all_of<Checked>(horse));
}
