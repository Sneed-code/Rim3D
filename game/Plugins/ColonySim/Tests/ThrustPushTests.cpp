#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// sneed 2026-11-29 (docs/design/souls-combat.md "Advance and push-back", "The thrust"): every melee attack steps the
// attacker forward (a light one step, a strong one two), every blow that meets a person-sized body (landed or blocked)
// drives it back the same, bigger bodies don't move and stop the attacker at their room; the mouse wheel click is a
// thrust: a quick lunge, a strong attack (-6 poise), 50 stamina, a hidden 2 s cooldown, a shove from close and a drag
// with a stagger at the end from further; the hit sweeps along the way the body went.

#define THRUST_REQUIRE(...)                                   \
    do {                                                      \
        const bool thrustOk_ = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(thrustOk_, #__VA_ARGS__);               \
        if (!thrustOk_) {                                     \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> thrustTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        for (const std::string& e : errors) {
            MESSAGE(e);
        }
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> thrustTestSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    auto sim = std::make_unique<Sim>(settings, thrustTestDefs());
    for (int x = 20; x < 44; ++x) {  // no trees in the way of a push
        for (int y = 20; y < 40; ++y) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    return sim;
}

Entity thrustTestPawn(Sim& sim, const char* race, float x, float y, const char* weapon) {
    const Entity pawn = sim.things().spawn(race, CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    return pawn;
}

Entity thrustTestHero(Sim& sim, float x, float y) {
    const Entity hero = thrustTestPawn(sim, "Human", x, y, "Melee_Gladius");
    sim.things().registry().emplace<Colonist>(hero);
    sim.jobs().addWorker(hero);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    return hero;
}

void thrustTestFace(Sim& sim, Entity pawn, float x, float y) {
    Posture& p = sim.things().registry().get<Posture>(pawn);
    p.facingX = x;
    p.facingY = y;
}

float thrustTestX(Sim& sim, Entity pawn) { return sim.things().registry().get<Position>(pawn).x; }

// Steps until the pawn's attack, its opening and every push on the bodies about are over (at most `most`).
void thrustTestRunOut(Sim& sim, Entity pawn, int most = 150) {
    for (int s = 0; s < most && (!sim.melee().ready(pawn) || sim.melee().inOpening(pawn) || sim.combat().motion().moving(pawn)); ++s) {
        sim.step();
    }
    for (int s = 0; s < 20; ++s) {
        sim.step();
    }
}

// A dummy that stands and takes it: no guard, no dodge, never down from a few blows.
Entity thrustTestDummy(Sim& sim, float x, float y, const char* race = "Human") {
    const Entity foe = thrustTestPawn(sim, race, x, y, nullptr);
    thrustTestFace(sim, foe, -1.0f, 0.0f);
    sim.things().registry().get_or_emplace<Melee>(foe).noDefendUntil = 1000000;
    sim.things().registry().remove<Mover>(foe);  // it never walks: only blows move it
    return foe;
}

}  // namespace

TEST_CASE("Thrust and push-back: the rules come from the data") {
    auto sim = thrustTestSim(1);
    const SoulsRules& r = sim->melee().souls();
    CHECK(r.advanceStep == doctest::Approx(0.6f));
    CHECK(r.kinds[static_cast<size_t>(SoulsAttack::Light)].advance == doctest::Approx(1.0f));
    CHECK(r.kinds[static_cast<size_t>(SoulsAttack::Heavy)].advance == doctest::Approx(2.0f));
    CHECK(r.kinds[static_cast<size_t>(SoulsAttack::Heavy)].push == doctest::Approx(2.0f));
    const SoulsKind& thrust = r.kinds[static_cast<size_t>(SoulsAttack::Thrust)];
    CHECK(thrust.stamina == doctest::Approx(50.0f));
    CHECK(thrust.poise == doctest::Approx(3.0f));  // times the gladius' weaponPoise 2: -6 (sneed)
    CHECK(thrust.hyperArmor);
    CHECK(r.thrustCooldownSteps == 60);
    CHECK(std::string(soulsAttackName(SoulsAttack::Thrust)) == "Thrust");
}

TEST_CASE("Thrust and push-back: a light attack at nothing steps one step forward, a heavy two") {
    auto sim = thrustTestSim(2);
    const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    std::string why;
    float x0 = thrustTestX(*sim, hero);
    THRUST_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    const BodyMotion* clip = sim->things().registry().try_get<BodyMotion>(hero);
    THRUST_REQUIRE(clip != nullptr);
    CHECK_FALSE(clip->freeFeet);  // the attack carries the body now (sneed 2026-11-29)
    thrustTestRunOut(*sim, hero);
    const float light = thrustTestX(*sim, hero) - x0;
    MESSAGE("light step " << light);
    CHECK(light > 0.45f);
    CHECK(light < 1.1f);  // the one-handed strings step in 1.5 steps (sneed 2026-12-04)

    x0 = thrustTestX(*sim, hero);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    SoulsPress heavy;
    heavy.heavy = true;
    THRUST_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, heavy, &why));
    thrustTestRunOut(*sim, hero);
    const float strong = thrustTestX(*sim, hero) - x0;
    MESSAGE("heavy steps " << strong);
    CHECK(strong > 1.0f);
    CHECK(strong < 1.6f);
}

TEST_CASE("Thrust and push-back: a light hit drives a man back a step, a heavy two, and the attacker follows") {
    auto sim = thrustTestSim(3);
    const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = thrustTestDummy(*sim, 31.6f, 30.5f);
    std::string why;
    float f0 = thrustTestX(*sim, foe);
    const uint64_t pushes = sim->melee().pushes();
    THRUST_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));
    thrustTestRunOut(*sim, hero);
    CHECK(sim->melee().pushes() == pushes + 1);
    const float lightPush = thrustTestX(*sim, foe) - f0;
    MESSAGE("light push " << lightPush);
    CHECK(lightPush > 0.45f);
    CHECK(lightPush < 0.9f);
    // Never inside each other: the attacker stops at the fighting room.
    CHECK(thrustTestX(*sim, foe) - thrustTestX(*sim, hero) > sim->melee().souls().fightRoom - 0.1f);

    f0 = thrustTestX(*sim, foe);
    const float h0 = thrustTestX(*sim, hero);
    SoulsPress heavy;
    heavy.heavy = true;
    sim->things().registry().remove<Stamina>(hero);
    THRUST_REQUIRE(sim->melee().soulsAttack(hero, foe, true, heavy, &why));
    thrustTestRunOut(*sim, hero);
    const float heavyPush = thrustTestX(*sim, foe) - f0;
    MESSAGE("heavy push " << heavyPush << " attacker went " << thrustTestX(*sim, hero) - h0);
    CHECK(heavyPush > 1.0f);
    CHECK(heavyPush < 1.6f);
    CHECK(thrustTestX(*sim, hero) - h0 > 0.6f);  // it went in after the body it drove back, up to its blow's room (melee-feet.md)
}

TEST_CASE("Thrust and push-back: a blow on a raised shield still drives the blocker back") {
    auto sim = thrustTestSim(4);
    const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = thrustTestPawn(*sim, "Human", 31.6f, 30.5f, "Melee_Gladius");
    thrustTestFace(*sim, foe, -1.0f, 0.0f);
    const Entity shield = sim->apparel().make(sim->defs().idOf("Things", "Apparel_ShieldMedium"), sim->defs().idOf("Things", "Steel"), -1,
                                              cellOf(sim->things().registry().get<Position>(foe)));
    std::string why;
    THRUST_REQUIRE(sim->apparel().putOn(foe, shield, why));
    sim->submit(ShieldCommand{foe, true, true, -1.0f, 0.0f});
    sim->step();
    THRUST_REQUIRE(sim->combat().shieldUp(foe));
    const float f0 = thrustTestX(*sim, foe);
    THRUST_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));
    int blocked = 0;
    for (int s = 0; s < 80; ++s) {
        sim->submit(ShieldCommand{foe, true, true, -1.0f, 0.0f});
        sim->step();
        for (const Event& e : sim->events()) {
            blocked += e.type == EventType::MeleeHit && e.thing == hero && e.message == "blocked" ? 1 : 0;
        }
    }
    CHECK(blocked == 1);
    MESSAGE("blocked push " << thrustTestX(*sim, foe) - f0);
    CHECK(thrustTestX(*sim, foe) - f0 > 0.4f);
}

TEST_CASE("Thrust and push-back: a big body doesn't move, and the attacker stops at its room instead of clipping into it") {
    auto sim = thrustTestSim(5);
    const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity elephant = thrustTestDummy(*sim, 32.3f, 30.5f, "Elephant");
    const float e0 = thrustTestX(*sim, elephant);
    std::string why;
    SoulsPress heavy;
    heavy.heavy = true;
    THRUST_REQUIRE(sim->melee().soulsAttack(hero, elephant, true, heavy, &why));
    thrustTestRunOut(*sim, hero);
    CHECK(std::fabs(thrustTestX(*sim, elephant) - e0) < 0.1f);
    const float gap = thrustTestX(*sim, elephant) - thrustTestX(*sim, hero);
    MESSAGE("gap to the elephant " << gap);
    CHECK(gap > sim->combat().motion().bodyRadius(elephant) + sim->combat().motion().bodyRadius(hero) - 0.05f);  // not inside it
}

TEST_CASE("Thrust and push-back: a swing right in front of a wall doesn't step into it") {
    auto sim = thrustTestSim(6);
    const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    std::string why;
    sim->things().spawn("Wall", CellPos{31, 30, 0});
    sim->step();
    const float x0 = thrustTestX(*sim, hero);
    THRUST_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    thrustTestRunOut(*sim, hero);
    CHECK(thrustTestX(*sim, hero) - x0 < 0.25f);
}

TEST_CASE("Thrust and push-back: a moving attack's sweep is wide: it catches a man off to the side it swept past") {
    auto sim = thrustTestSim(7);
    const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    // 55 degrees off the line ahead, within reach: outside the old 30 degree arc, inside the moving swing's.
    const float a = 55.0f * 3.14159265f / 180.0f;
    const Entity foe = thrustTestDummy(*sim, 30.5f + std::cos(a) * 1.2f, 30.5f + std::sin(a) * 1.2f);
    std::string why;
    THRUST_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    int hits = 0;
    for (int s = 0; s < 60; ++s) {
        sim->step();
        for (const Event& e : sim->events()) {
            hits += e.type == EventType::MeleeHit && e.thing == hero && e.target == foe && e.hit == ProjectileHitKind::Pawn ? 1 : 0;
        }
    }
    CHECK(hits == 1);
}

TEST_CASE("Thrust: the wheel click lunges in, costs 50 stamina, takes 6 poise, and waits 2 s before the next") {
    auto sim = thrustTestSim(8);
    const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = thrustTestDummy(*sim, 32.5f, 30.5f);
    THRUST_REQUIRE(sim->melee().hasThrust(hero));
    const float h0 = thrustTestX(*sim, hero);
    MeleeCommand order{hero, foe, MeleeMode::Attack};
    order.thrust = true;
    sim->submit(order);
    sim->step();
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Thrust);
    CHECK(sim->melee().stamina(hero) == doctest::Approx(50.0f));
    CHECK(sim->melee().thrusts() == 1);
    // Again at once: refused (the hidden cooldown).
    std::string why;
    SoulsPress again;
    again.thrust = true;
    int hits = 0;
    for (int s = 0; s < 40; ++s) {
        sim->step();
        for (const Event& e : sim->events()) {
            hits += e.type == EventType::MeleeHit && e.thing == hero && e.target == foe && e.hit == ProjectileHitKind::Pawn ? 1 : 0;
        }
    }
    CHECK(hits == 1);
    CHECK(thrustTestX(*sim, hero) - h0 > 0.8f);  // it lunged in
    CHECK(sim->melee().poiseShare(foe) == doctest::Approx(0.4f));  // 10 - 6
    CHECK_FALSE(sim->melee().soulsAttack(hero, foe, true, again, &why));
    thrustTestRunOut(*sim, hero);
    for (int s = 0; s < 30; ++s) {
        sim->step();
    }
    sim->things().registry().remove<Stamina>(hero);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    CHECK(sim->melee().soulsAttack(hero, kNoEntity, true, again, &why));
    CHECK(sim->melee().thrusts() == 2);
}

TEST_CASE("Thrust: from close a quick shove; from further the body is carried back with the attacker, then staggers") {
    // Close: the target right before the blade.
    {
        auto sim = thrustTestSim(9);
        const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
        thrustTestFace(*sim, hero, 1.0f, 0.0f);
        const Entity foe = thrustTestDummy(*sim, 31.3f, 30.5f);
        const float f0 = thrustTestX(*sim, foe);
        std::string why;
        SoulsPress p;
        p.thrust = true;
        THRUST_REQUIRE(sim->melee().soulsAttack(hero, foe, true, p, &why));
        thrustTestRunOut(*sim, hero);
        const float shoved = thrustTestX(*sim, foe) - f0;
        MESSAGE("close thrust shove " << shoved << " downed " << sim->health().incapacitated(foe) << " dead "
                                       << sim->things().registry().get<Health>(foe).dead << " pushes " << sim->melee().pushes());
        CHECK(shoved > 0.6f);
        CHECK(shoved < 1.3f);
    }
    // Further: the lunge closes the gap, carries the body back with it, and it staggers at the end.
    {
        auto sim = thrustTestSim(10);
        const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
        thrustTestFace(*sim, hero, 1.0f, 0.0f);
        const Entity foe = thrustTestDummy(*sim, 32.6f, 30.5f);
        const float f0 = thrustTestX(*sim, foe);
        std::string why;
        SoulsPress p;
        p.thrust = true;
        THRUST_REQUIRE(sim->melee().soulsAttack(hero, foe, true, p, &why));
        bool carried = false;
        bool staggered = false;
        float most = 0.0f;
        for (int s = 0; s < 90; ++s) {
            sim->step();
            const Melee* vm = sim->things().registry().try_get<Melee>(foe);
            carried = carried || (vm != nullptr && vm->impaleStaggerAt > sim->time().steps);
            for (const Event& e : sim->events()) {
                staggered = staggered || (e.type == EventType::PawnStaggered && e.thing == foe);
            }
            most = std::max(most, thrustTestX(*sim, foe) - f0);
        }
        MESSAGE("drag " << most);
        CHECK(carried);
        CHECK(most > 1.0f);
        CHECK(thrustTestX(*sim, foe) - thrustTestX(*sim, hero) > 0.5f);  // it followed, not through it
        CHECK(staggered);
    }
}

TEST_CASE("Thrust and push-back: a downed body takes no step and no push") {
    auto sim = thrustTestSim(11);
    const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = thrustTestDummy(*sim, 31.4f, 30.5f);
    int head = -1;
    const std::vector<std::string> labels = sim->health().partLabels(sim->things().registry().get<Thing>(foe).def);
    for (size_t i = 0; i < labels.size(); ++i) {
        head = labels[i] == "head" ? static_cast<int>(i) : head;
    }
    for (int blow = 0; blow < 40 && !sim->health().incapacitated(foe); ++blow) {
        sim->submit(DamagePawnCommand{foe, "Blunt", 5.0f, head});
        sim->step();
    }
    THRUST_REQUIRE(sim->health().incapacitated(foe));
    const uint64_t pushes = sim->melee().pushes();
    std::string why;
    sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why);
    thrustTestRunOut(*sim, hero, 200);
    CHECK(sim->melee().pushes() == pushes);
}

TEST_CASE("Thrust and push-back: a thrust under way comes back from a save as it was") {
    auto sim = thrustTestSim(12);
    const Entity hero = thrustTestHero(*sim, 30.5f, 30.5f);
    thrustTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = thrustTestDummy(*sim, 32.6f, 30.5f);
    std::string why;
    SoulsPress p;
    p.thrust = true;
    THRUST_REQUIRE(sim->melee().soulsAttack(hero, foe, true, p, &why));
    for (int s = 0; s < 4; ++s) {
        sim->step();
    }
    SaveLoadResult result = loadSim(saveSim(*sim), thrustTestDefs());
    THRUST_REQUIRE(result.sim != nullptr);
    Sim* loaded = result.sim.get();
    CHECK(loaded->stateHash() == sim->stateHash());
    for (int s = 0; s < 30; ++s) {
        sim->step();
        loaded->step();
    }
    CHECK(sim->stateHash() == loaded->stateHash());
}
