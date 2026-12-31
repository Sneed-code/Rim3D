#include "ColonySim/Apparel.h"
#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Save.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

// Elden Ring style melee (sneed 2026-11-27, docs/design/souls-combat.md): stamina, poise, light and heavy combos,
// charged heavies, the guard and its break, staggers and knockdowns that can't be chained.

#define SOULS_REQUIRE(...)                                   \
    do {                                                     \
        const bool soulsOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                  \
        CHECK(soulsOk);                                      \
        if (!soulsOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> soulsTestDefs() {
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

std::unique_ptr<Sim> soulsTestSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, soulsTestDefs());
}

Entity soulsTestPawn(Sim& sim, float x, float y, const char* weapon) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    return pawn;
}

Entity soulsTestHero(Sim& sim, float x, float y, const char* weapon) {
    const Entity hero = soulsTestPawn(sim, x, y, weapon);
    sim.things().registry().emplace<Colonist>(hero);
    sim.jobs().addWorker(hero);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    return hero;
}

Entity soulsTestShield(Sim& sim, Entity pawn) {
    const Position& at = sim.things().registry().get<Position>(pawn);
    const Entity item = sim.apparel().make(sim.defs().idOf("Things", "Apparel_ShieldMedium"), sim.defs().idOf("Things", "Steel"), -1, cellOf(at));
    std::string why;
    if (item == kNoEntity || !sim.apparel().putOn(pawn, item, why)) {
        FAIL_CHECK("could not put on a shield: ", why);
    }
    return item;
}

void soulsTestFace(Sim& sim, Entity pawn, float x, float y) {
    Posture& p = sim.things().registry().get<Posture>(pawn);
    p.facingX = x;
    p.facingY = y;
}

void soulsTestHeal(Sim& sim, Entity pawn) {
    sim.things().registry().replace<Health>(pawn, Health{});
    sim.health().refresh(pawn);
}

// Steps until the pawn's attack (and any combo after it, and the opening after that) is over, at most `most`.
int soulsTestRunOut(Sim& sim, Entity pawn, int most = 200) {
    int steps = 0;
    while (steps < most && (!sim.melee().ready(pawn) || sim.melee().inOpening(pawn))) {  // and its opening (sneed 2026-11-28)
        sim.step();
        ++steps;
    }
    return steps;
}

}  // namespace

TEST_CASE("Souls: the rules come from the data, and the sword has a moveset") {
    auto sim = soulsTestSim(1);
    const SoulsRules& r = sim->melee().souls();
    CHECK(r.enabled);
    CHECK(r.kinds[static_cast<size_t>(SoulsAttack::Light)].stamina == doctest::Approx(20.0f));  // sneed's numbers
    CHECK(r.kinds[static_cast<size_t>(SoulsAttack::Heavy)].stamina == doctest::Approx(30.0f));
    CHECK(r.rollCost == doctest::Approx(30.0f));
    CHECK(r.blockShare == doctest::Approx(0.5f));
    CHECK(r.regenSeconds == doctest::Approx(2.0f));
    const Entity swordsman = soulsTestPawn(*sim, 20.5f, 20.5f, "Melee_Gladius");
    const Entity spearman = soulsTestPawn(*sim, 24.5f, 20.5f, "Melee_Spear");
    CHECK(sim->melee().hasMoveset(swordsman));
    CHECK(sim->melee().hasMoveset(spearman));  // its own string of thrusts since 2026-12-24
    const Entity unarmed = soulsTestPawn(*sim, 28.5f, 20.5f, nullptr);
    CHECK(sim->melee().hasMoveset(unarmed));  // bare fists too: jab, cross, hook
    CHECK(sim->melee().staminaShare(swordsman) == doctest::Approx(1.0f));
    CHECK(sim->melee().poiseShare(swordsman) == doctest::Approx(1.0f));
    CHECK(sim->melee().poiseMax(swordsman) == doctest::Approx(r.personPoise));
}

TEST_CASE("Souls: a light attack costs 20, a heavy 30, a roll 30, and the bar refills in 2 s of rest") {
    auto sim = soulsTestSim(2);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    CHECK(sim->melee().stamina(hero) == doctest::Approx(80.0f));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Light);
    // Nothing comes back while it swings.
    for (int s = 0; s < 6; ++s) {
        sim->step();
    }
    CHECK(sim->melee().stamina(hero) == doctest::Approx(80.0f));
    soulsTestRunOut(*sim, hero);
    // About 2 s for the whole bar: 20 points in about 0.2 s.
    int refill = 0;
    while (sim->melee().stamina(hero) < 99.99f && refill < 200) {
        sim->step();
        ++refill;
    }
    CHECK(refill <= 8);
    SoulsPress heavy;
    heavy.heavy = true;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, heavy, &why));
    CHECK(sim->melee().stamina(hero) == doctest::Approx(70.0f));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Heavy);
    soulsTestRunOut(*sim, hero);
    sim->things().registry().remove<Stamina>(hero);
    SOULS_REQUIRE(sim->combat().dodgeRoll(hero, 0.0f, 1.0f, &why));
    CHECK(sim->melee().stamina(hero) == doctest::Approx(70.0f));
    // From empty, the whole bar comes back in 2 s.
    for (int s = 0; s < 120 && sim->combat().rollLocked(hero); ++s) {
        sim->step();
    }
    sim->things().registry().emplace_or_replace<Stamina>(hero, Stamina{0.0f, sim->time().steps});
    int full = 0;
    while (sim->melee().stamina(hero) < 99.99f && full < 200) {
        sim->step();
        ++full;
    }
    CHECK(full >= 58);
    CHECK(full <= 62);
}

TEST_CASE("Souls: a swing ordered for somebody who has just left the map fails, and is no crash") {
    auto sim = soulsTestSim(3);
    const Entity gone = sim->things().registry().create();  // its id lives on, empty, while it is away
    for (const bool heavy : {false, true}) {
        MeleeCommand swing;
        swing.pawn = gone;
        swing.heavy = heavy;
        sim->submit(swing);
        sim->step();
        CHECK(std::any_of(sim->events().begin(), sim->events().end(), [](const Event& e) { return e.type == EventType::CommandFailed; }));
    }
}

TEST_CASE("Souls: out of stamina nothing starts, and a raised guard stops the refill") {
    auto sim = soulsTestSim(3);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestShield(*sim, hero);
    sim->things().registry().emplace_or_replace<Stamina>(hero, Stamina{0.0f, sim->time().steps});
    std::string why;
    CHECK_FALSE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    CHECK(why == "out of stamina");
    CHECK_FALSE(sim->combat().dodgeRoll(hero, 1.0f, 0.0f, &why));
    CHECK(why == "out of stamina");
    // With 1 point an action still goes (Elden Ring: anything above zero).
    sim->things().registry().replace<Stamina>(hero, Stamina{1.0f, sim->time().steps});
    sim->submit(ShieldCommand{hero, true});
    sim->step();
    SOULS_REQUIRE(sim->combat().shieldUp(hero));
    const float before = sim->melee().stamina(hero);
    for (int s = 0; s < 60; ++s) {
        sim->step();
    }
    CHECK(sim->melee().stamina(hero) == doctest::Approx(before));  // guard up: no refill (sneed, for now)
    sim->submit(ShieldCommand{hero, false});
    for (int s = 0; s < 30; ++s) {
        sim->step();
    }
    CHECK(sim->melee().stamina(hero) > before + 30.0f);
}

TEST_CASE("Souls: presses during a light attack chain the combo, each blow the next clip of the chain") {
    auto sim = soulsTestSim(4);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    std::vector<int> combos{static_cast<int>(sim->things().registry().get<Melee>(hero).combo)};
    uint64_t seen = sim->melee().swings();
    const auto note = [&] {
        if (sim->melee().swings() > seen) {
            seen = sim->melee().swings();
            combos.push_back(sim->things().registry().get<Melee>(hero).combo);
        }
    };
    for (int s = 0; s < 300 && combos.size() < 3; ++s) {
        // Pressed again every few steps once the blow has landed (in the wind-up a press is too early, sneed 2026-11-28):
        // kept until the chain opens.
        if (s % 5 == 0 && sim->things().registry().get<Melee>(hero).phase == MeleePhase::Recovery) {
            CHECK(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
            note();
        }
        sim->step();
        note();
    }
    SOULS_REQUIRE(combos.size() == 3);
    CHECK(combos[0] == 0);
    CHECK(combos[1] == 1);
    CHECK(combos[2] == 2);
    CHECK(sim->melee().stamina(hero) <= 70.5f);  // 10 each (a press kept from the mashing may add a fourth)
    // After the chain lets go, the next press starts over.
    soulsTestRunOut(*sim, hero);
    for (int s = 0; s < 30; ++s) {
        sim->step();
    }
    // One-handed lights come in strings of three (sneed 2026-12-04): soon after, the next press is string 2's first blow;
    // after a long rest it is string 1 again.
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    CHECK(sim->things().registry().get<Melee>(hero).combo == 3);
    soulsTestRunOut(*sim, hero);
    for (int s = 0; s < 200; ++s) {
        sim->step();
    }
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    CHECK(sim->things().registry().get<Melee>(hero).combo == 0);
}

TEST_CASE("Souls: the player's and an AI's sword attacks carry the whole body a step forward") {
    // sneed 2026-11-28 had the player's attacks stay put; sneed 2026-11-29: "all melee attacks now advance you forward,
    // every light attack is a step forward" (ThrustPushTests.cpp has the distances).
    auto sim = soulsTestSim(5);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    const Position& pos = sim->things().registry().get<Position>(hero);
    const float startX = pos.x;
    const BodyMotion* bodyClip = sim->things().registry().try_get<BodyMotion>(hero);
    SOULS_REQUIRE(bodyClip != nullptr);
    CHECK_FALSE(bodyClip->freeFeet);
    CHECK_FALSE(bodyClip->upper);
    soulsTestRunOut(*sim, hero);
    CHECK(pos.x - startX > 0.4f);

    const Entity ai = soulsTestPawn(*sim, 20.5f, 20.5f, "Melee_Gladius");
    soulsTestFace(*sim, ai, 1.0f, 0.0f);
    SOULS_REQUIRE(sim->melee().soulsAttack(ai, kNoEntity, false, SoulsPress{}, &why));
    const BodyMotion* aiClip = sim->things().registry().try_get<BodyMotion>(ai);
    SOULS_REQUIRE(aiClip != nullptr);
    CHECK_FALSE(aiClip->freeFeet);
}

TEST_CASE("Souls: a held heavy stops at its charge point and lets go as a charged heavy") {
    // The mechanism, kept for a moveset that allows it: every full moveset swings its heavy through since sneed 2026-12-09
    // ("they hold it in the air to release - dont do that").
    auto sim = soulsTestSim(6);
    sim->melee().setMovesetNoCharge("OneHand", false);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    std::string why;
    SoulsPress press;
    press.heavy = true;
    press.hold = true;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, press, &why));
    int s = 0;
    while (!sim->melee().charging(hero) && s < 60) {
        sim->step();
        ++s;
    }
    SOULS_REQUIRE(sim->melee().charging(hero));
    const int left = sim->things().registry().get<Melee>(hero).stepsLeft;
    for (int i = 0; i < 20; ++i) {
        sim->step();
    }
    CHECK(sim->things().registry().get<Melee>(hero).stepsLeft == left);  // held
    if (const BodyMotion* bm = sim->things().registry().try_get<BodyMotion>(hero)) {
        CHECK(bm->rate == doctest::Approx(0.0f));  // the body holds the blow drawn back
    }
    sim->submit(MeleeCommand{hero, kNoEntity, MeleeMode::Release});
    sim->step();
    sim->step();
    CHECK_FALSE(sim->melee().charging(hero));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Charged);
    CHECK(sim->melee().stamina(hero) < 80.0f);  // a charged heavy costs more than a heavy
}

TEST_CASE("Souls: a raised shield takes a blow for half its stamina cost, and breaks when the bar runs out") {
    auto sim = soulsTestSim(7);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestShield(*sim, hero);
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.6f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, foe, -1.0f, 0.0f);
    sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
    sim->step();
    SOULS_REQUIRE(sim->combat().shieldUp(hero));
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(foe, hero, false, SoulsPress{}, &why));
    int blocked = 0;
    for (int s = 0; s < 60 && blocked == 0; ++s) {
        sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
        sim->step();
        for (const Event& e : sim->events()) {
            blocked += e.type == EventType::MeleeHit && e.thing == foe && e.message == "blocked" ? 1 : 0;
        }
    }
    SOULS_REQUIRE(blocked == 1);
    CHECK(sim->melee().stamina(hero) == doctest::Approx(90.0f));  // half the light attack's 20
    HealthReport report;
    sim->health().report(hero, report);
    CHECK(report.injuries.empty());  // a steel shield stops all of it
    CHECK(sim->melee().counterOpen(hero));  // a heavy now is a guard counter
    // Nearly out of stamina: the next blow breaks the guard.
    soulsTestRunOut(*sim, foe);
    sim->things().registry().emplace_or_replace<Stamina>(hero, Stamina{3.0f, sim->time().steps});
    sim->things().registry().remove<Stamina>(foe);
    for (int s = 0; s < 40; ++s) {
        sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
        sim->step();
    }
    SOULS_REQUIRE(sim->melee().soulsAttack(foe, hero, false, SoulsPress{}, &why));
    int broke = 0;
    for (int s = 0; s < 60 && broke == 0; ++s) {
        sim->step();
        for (const Event& e : sim->events()) {
            broke += e.type == EventType::MeleeHit && e.thing == foe && e.message == "blocked" && e.count == 1 ? 1 : 0;
        }
    }
    CHECK(broke == 1);
    CHECK_FALSE(sim->combat().shieldUp(hero));
    CHECK(sim->melee().soulsStunned(hero));
    // Reeling, the guard can't come back up.
    sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
    sim->step();
    CHECK_FALSE(sim->combat().shieldUp(hero));
}

TEST_CASE("Souls: five light hits break a man's poise into a stagger that stops his swing; knockdowns can't be chained") {
    auto sim = soulsTestSim(8);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, foe, -1.0f, 0.0f);
    entt::registry& reg = sim->things().registry();
    std::string why;
    int hits = 0;
    bool staggered = false;
    for (int i = 0; i < 10 && !staggered; ++i) {
        reg.get<Position>(hero).x = 30.5f;
        reg.get<Position>(hero).y = 30.5f;
        reg.get<Position>(foe).x = 31.5f;
        reg.get<Position>(foe).y = 30.5f;
        soulsTestHeal(*sim, foe);
        reg.remove<Stamina>(hero);
        soulsTestRunOut(*sim, hero);
        SOULS_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));
        for (int s = 0; s < 40; ++s) {
            sim->step();
            for (const Event& e : sim->events()) {
                hits += e.type == EventType::MeleeHit && e.thing == hero && e.message == "hit" ? 1 : 0;
                staggered = staggered || (e.type == EventType::PawnStaggered && e.thing == foe);
            }
            if (staggered) {
                break;
            }
        }
    }
    MESSAGE(hits << " hits to the stagger");
    CHECK(staggered);
    CHECK(hits == 5);  // 2 poise a light hit against a man's 10 (sneed 2026-11-28)
    CHECK(sim->melee().soulsStunned(foe));
    CHECK_FALSE(sim->melee().ready(foe));
    CHECK(sim->melee().poiseShare(foe) == doctest::Approx(1.0f));  // a break refills it
    // A second break soon after the first knocks down; a third right after can't (knockdown immunity). The stagger is
    // cut short first: a light press at a reeling man is a riposte, not a poise blow.
    reg.get<PoiseMeter>(foe).value = 1.0f;
    reg.get<PoiseMeter>(foe).immuneUntil = 0;  // past its 10 s of no breaks (tested on its own)
    reg.get<Melee>(foe).stunUntil = 0;
    for (int i = 0; i < 40 && !reg.all_of<KnockedDown>(foe); ++i) {
        reg.remove<Stamina>(hero);
        soulsTestRunOut(*sim, hero);
        reg.get<Position>(hero).x = reg.get<Position>(foe).x - 1.0f;
        reg.get<Position>(hero).y = reg.get<Position>(foe).y;
        soulsTestHeal(*sim, foe);
        reg.get<Melee>(foe).stunUntil = 0;  // not reeling: a poise blow, not a riposte
        soulsTestFace(*sim, foe, -1.0f, 0.0f);
        if (sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why)) {
            for (int s = 0; s < 30 && !reg.all_of<KnockedDown>(foe); ++s) {
                sim->step();
            }
        } else {
            sim->step();
        }
    }
    SOULS_REQUIRE(reg.all_of<KnockedDown>(foe));
    const int64_t immune = reg.get<PoiseMeter>(foe).knockdownImmuneUntil;
    CHECK(immune > sim->time().steps);
    // Up again, broken again at once: a stagger, not another knockdown.
    reg.remove<KnockedDown>(foe);
    reg.get<Posture>(foe).stance = Stance::Standing;
    reg.get<PoiseMeter>(foe).value = 1.0f;
    reg.get<PoiseMeter>(foe).lastBreak = sim->time().steps;
    reg.get<PoiseMeter>(foe).immuneUntil = 0;
    Melee& fm = reg.get<Melee>(foe);
    fm.stunUntil = 0;
    bool knocked = false;
    bool stagger2 = false;
    for (int i = 0; i < 20 && !stagger2 && !knocked; ++i) {
        reg.remove<Stamina>(hero);
        soulsTestRunOut(*sim, hero);
        reg.get<Position>(hero).x = reg.get<Position>(foe).x - 1.0f;
        reg.get<Position>(hero).y = reg.get<Position>(foe).y;
        soulsTestHeal(*sim, foe);
        reg.get<Melee>(foe).stunUntil = 0;  // not reeling: a poise blow, not a riposte
        soulsTestFace(*sim, foe, -1.0f, 0.0f);
        if (sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why)) {
            for (int s = 0; s < 30; ++s) {
                sim->step();
                for (const Event& e : sim->events()) {
                    stagger2 = stagger2 || (e.type == EventType::PawnStaggered && e.thing == foe);
                    knocked = knocked || (e.type == EventType::PawnKnockedDown && e.thing == foe);
                }
            }
        } else {
            sim->step();
        }
    }
    CHECK(stagger2);
    CHECK_FALSE(knocked);
}

TEST_CASE("Souls: a light press at a man reeling from a broken guard is a riposte: unblockable, heavy, then he staggers") {
    auto sim = soulsTestSim(21);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.7f, 30.5f, "Melee_Gladius");
    soulsTestShield(*sim, foe);
    soulsTestFace(*sim, foe, -1.0f, 0.0f);
    entt::registry& reg = sim->things().registry();
    // Not reeling: a plain light attack.
    CHECK(sim->melee().criticalFor(hero, foe) == SoulsAttack::None);
    // Reeling from a guard break (or a poise break): open to a riposte.
    Melee& fm = reg.get_or_emplace<Melee>(foe);
    fm.stunUntil = sim->time().steps + 45;
    fm.guardStun = false;
    CHECK(sim->melee().exposed(foe));
    CHECK(sim->melee().criticalFor(hero, foe) == SoulsAttack::Riposte);
    // A block's own short stun is not an opening.
    fm.guardStun = true;
    CHECK(sim->melee().criticalFor(hero, foe) == SoulsAttack::None);
    fm.guardStun = false;
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Riposte);
    // Caught: he can't raise his shield while the blade comes.
    sim->submit(ShieldCommand{foe, true, true, -1.0f, 0.0f});
    sim->step();
    CHECK_FALSE(sim->combat().shieldUp(foe));
    bool hit = false;
    float amount = 0.0f;
    for (int s = 0; s < 90 && !hit; ++s) {
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::MeleeHit && e.thing == hero && e.message == "hit") {
                hit = true;
                amount = e.amount;
                CHECK(e.count == 4);  // told as a critical blow, for the roar that goes with it (docs/design/voices.md)
            }
        }
    }
    CHECK(hit);
    MESSAGE("riposte took " << amount);
    // sneed 2026-11-28: held through the impale, then it staggers on its feet (not thrown down), and can't be riposted
    // again while it reels.
    CHECK_FALSE(reg.all_of<KnockedDown>(foe));
    CHECK(sim->melee().soulsStunned(foe));
    CHECK_FALSE(sim->melee().exposed(foe));
    CHECK(sim->melee().criticalFor(hero, foe) != SoulsAttack::Riposte);
}

TEST_CASE("Souls: from behind a turned back, a light press is a backstab that always lands and knocks down") {
    auto sim = soulsTestSim(22);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.6f, 30.5f, "Melee_Gladius");
    entt::registry& reg = sim->things().registry();
    soulsTestFace(*sim, foe, -1.0f, 0.0f);  // facing the hero: no backstab
    CHECK(sim->melee().criticalFor(hero, foe) == SoulsAttack::None);
    soulsTestFace(*sim, foe, 0.0f, 1.0f);  // side on: no backstab
    CHECK(sim->melee().criticalFor(hero, foe) == SoulsAttack::None);
    soulsTestFace(*sim, foe, 1.0f, 0.0f);  // back turned
    CHECK(sim->melee().criticalFor(hero, foe) == SoulsAttack::Backstab);
    // A heavy press from behind stays a heavy (Elden Ring: only the light attack crits).
    std::string why;
    SoulsPress heavy;
    heavy.heavy = true;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, foe, true, heavy, &why));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Heavy);
    soulsTestRunOut(*sim, hero);
    reg.remove<Stamina>(hero);
    reg.get<Position>(hero).x = 30.5f;
    reg.get<Position>(hero).y = 30.5f;
    reg.get<Position>(foe).x = 31.6f;
    reg.get<Position>(foe).y = 30.5f;
    soulsTestFace(*sim, foe, 1.0f, 0.0f);
    soulsTestHeal(*sim, foe);
    reg.remove<KnockedDown>(foe);
    reg.get<Posture>(foe).stance = Stance::Standing;
    if (Melee* m = reg.try_get<Melee>(foe)) {
        m->stunUntil = 0;
    }
    SOULS_REQUIRE(sim->melee().criticalFor(hero, foe) == SoulsAttack::Backstab);
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Backstab);
    bool hit = false;
    for (int s = 0; s < 90 && !hit; ++s) {
        sim->step();
        for (const Event& e : sim->events()) {
            hit = hit || (e.type == EventType::MeleeHit && e.thing == hero && e.message == "hit");
        }
    }
    CHECK(hit);
    CHECK(reg.all_of<KnockedDown>(foe));
}

TEST_CASE("Souls: a man knocked down but still in the fight takes a stab on the ground, whatever the press") {
    auto sim = soulsTestSim(23);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.5f, 30.5f, "Melee_Gladius");
    entt::registry& reg = sim->things().registry();
    SOULS_REQUIRE(sim->combat().knockDown(foe, HitFrom{true, 30.5f, 30.5f}, 1.0f, 120));
    for (int s = 0; s < 3; ++s) {
        sim->step();
    }
    SOULS_REQUIRE(reg.all_of<KnockedDown>(foe));
    reg.get<Position>(hero).x = reg.get<Position>(foe).x - 1.0f;
    reg.get<Position>(hero).y = reg.get<Position>(foe).y;
    CHECK(sim->melee().criticalFor(hero, foe) == SoulsAttack::GroundStab);
    SoulsPress heavy;
    heavy.heavy = true;
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, foe, true, heavy, &why));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::GroundStab);
    bool hit = false;
    for (int s = 0; s < 90 && !hit; ++s) {
        sim->step();
        for (const Event& e : sim->events()) {
            hit = hit || (e.type == EventType::MeleeHit && e.thing == hero && e.message == "hit");
        }
    }
    CHECK(hit);
    // Downed for good (not just knocked down): the old finishers, not a ground stab.
    CHECK(sim->melee().criticalFor(hero, hero) == SoulsAttack::None);
}

TEST_CASE("Souls: a drafted swordsman waiting for a foe stays on its feet, not crouched in cover like a rifleman") {
    auto sim = soulsTestSim(5);
    const Entity a = soulsTestPawn(*sim, 30.5f, 30.5f, "Melee_Gladius");
    const Entity b = soulsTestPawn(*sim, 42.5f, 30.5f, "Melee_Gladius");
    soulsTestShield(*sim, a);
    sim->submit(DraftCommand{a, true});
    sim->submit(SetFactionCommand{b, 2});
    const entt::registry& reg = sim->things().registry();
    int waiting = 0;
    int crouched = 0;
    for (int s = 0; s < 600; ++s) {
        sim->step();
        const Position& pa = reg.get<Position>(a);
        const Position& pb = reg.get<Position>(b);
        if (std::hypot(pa.x - pb.x, pa.y - pb.y) > 3.0f) {
            ++waiting;
            crouched += reg.get<Posture>(a).stance == Stance::Crouching ? 1 : 0;
        }
    }
    CHECK(waiting > 30);
    CHECK(crouched == 0);
}

TEST_CASE("Souls: two sword-and-shield fighters duel it out with combos, heavies and blocks, the same way every run") {
    const auto duel = [](uint64_t seed, int& swings, int& heavies, int& blocks, int& staggers, bool& over) {
        auto sim = soulsTestSim(seed);
        const Entity a = soulsTestPawn(*sim, 30.5f, 30.5f, "Melee_Gladius");
        const Entity b = soulsTestPawn(*sim, 32.5f, 30.5f, "Melee_Gladius");
        soulsTestShield(*sim, a);
        soulsTestShield(*sim, b);
        sim->submit(DraftCommand{a, true});
        sim->submit(SetFactionCommand{b, 2});
        swings = 0;
        heavies = 0;
        blocks = 0;
        staggers = 0;
        const Health& ha = sim->things().registry().get<Health>(a);
        const Health& hb = sim->things().registry().get<Health>(b);
        for (int s = 0; s < 1800 && !(ha.downed || ha.dead || hb.downed || hb.dead); ++s) {
            sim->step();
            for (const Event& e : sim->events()) {
                swings += e.type == EventType::MeleeSwing ? 1 : 0;
                heavies += e.type == EventType::MeleeSwing && e.count == 1 ? 1 : 0;
                blocks += e.type == EventType::MeleeHit && e.message == "blocked" ? 1 : 0;
                staggers += e.type == EventType::PawnStaggered ? 1 : 0;
            }
        }
        over = ha.downed || ha.dead || hb.downed || hb.dead;
        return sim->stateHash();
    };
    int swings = 0;
    int heavies = 0;
    int blocks = 0;
    int staggers = 0;
    bool over = false;
    const uint64_t first = duel(11, swings, heavies, blocks, staggers, over);
    MESSAGE("swings " << swings << ", heavies " << heavies << ", blocks " << blocks << ", staggers " << staggers << ", over " << over);
    CHECK(swings >= 8);  // ripostes and backstabs end fights sooner (2026-11-27)
    CHECK(heavies >= 1);
    CHECK(blocks >= 1);
    int swings2 = 0;
    int heavies2 = 0;
    int blocks2 = 0;
    int staggers2 = 0;
    bool over2 = false;
    CHECK(duel(11, swings2, heavies2, blocks2, staggers2, over2) == first);
    CHECK(swings2 == swings);
}

TEST_CASE("Souls: an attack, its combo press and the stamina and poise bars come back from a save as they were") {
    auto sim = soulsTestSim(9);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    const Entity foe = soulsTestPawn(*sim, 31.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    soulsTestFace(*sim, foe, -1.0f, 0.0f);  // face to face (a turned back would be a backstab)
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));
    for (int s = 0; s < 60 && sim->things().registry().get<Melee>(hero).phase != MeleePhase::Recovery; ++s) {
        sim->step();  // a press is kept once the blow has landed (in the wind-up it is too early)
    }
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));  // kept for the chain
    sim->things().registry().emplace_or_replace<PoiseMeter>(foe, PoiseMeter{6.0f, sim->time().steps, -1000000, 0, sim->time().steps + 40});
    const Melee before = sim->things().registry().get<Melee>(hero);
    CHECK(before.buffered == SoulsAttack::Light);
    SaveLoadResult result = loadSim(saveSim(*sim), soulsTestDefs());
    SOULS_REQUIRE(result.sim != nullptr);
    Sim* loaded = result.sim.get();
    const Melee& after = loaded->things().registry().get<Melee>(hero);
    CHECK(after.kind == before.kind);
    CHECK(after.buffered == before.buffered);
    CHECK(after.windupSteps == before.windupSteps);
    CHECK(loaded->melee().stamina(hero) == doctest::Approx(sim->melee().stamina(hero)));
    CHECK(loaded->melee().poiseShare(foe) == doctest::Approx(sim->melee().poiseShare(foe)));
    CHECK(loaded->stateHash() == sim->stateHash());
    for (int s = 0; s < 40; ++s) {
        sim->step();
        loaded->step();
    }
    CHECK(loaded->stateHash() == sim->stateHash());
}

TEST_CASE("Souls: switched off, a sword swings as before and nothing costs stamina") {
    auto sim = soulsTestSim(10);
    sim->melee().setSoulsEnabled(false);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    std::string why;
    SOULS_REQUIRE(sim->melee().attack(hero, kNoEntity, true, &why));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::None);
    CHECK(sim->melee().stamina(hero) == doctest::Approx(100.0f));
    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK_FALSE(snap.souls);
}

// sneed 2026-11-28: "elden ring combat has fast attacks and quick follow ups ... but there's a slight delay after you
// stop attacking that gives an opening".
TEST_CASE("Souls: a press during a swing chains the next blow right after it, and a chain that ends leaves an opening") {
    // sneed 2026-11-28: "you attack and if you attack again you attack fast after, right after the breadth of the swing,
    // then again for the 3rd".
    auto sim = soulsTestSim(31);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    entt::registry& reg = sim->things().registry();
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    // Pressed again at once, in the wind-up: kept, not dropped.
    CHECK(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    CHECK_FALSE(reg.get<Melee>(hero).mistimed);
    CHECK(reg.get<Melee>(hero).buffered != SoulsAttack::None);
    const uint64_t swings = sim->melee().swings();
    int intoRecovery = -1;
    int recovery = 0;
    for (int s = 0; s < 120 && sim->melee().swings() == swings; ++s) {
        const Melee& m = reg.get<Melee>(hero);
        if (m.phase == MeleePhase::Recovery) {
            intoRecovery = m.recoverySteps - m.stepsLeft;
            recovery = m.recoverySteps;
        }
        sim->step();
    }
    SOULS_REQUIRE(sim->melee().swings() == swings + 1);
    MESSAGE("chained " << intoRecovery << " steps into a " << recovery << " step recovery");
    // A one-handed string chains on the last step of the recovery, so each blow plays its whole follow-through (sneed
    // 2026-12-04, `stringChainShare` 1); still right after it.
    CHECK(intoRecovery <= recovery + 1);
    CHECK(reg.get<Melee>(hero).combo == 1);
    // And the third the same way.
    CHECK(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    for (int s = 0; s < 120 && sim->melee().swings() == swings + 1; ++s) {
        sim->step();
    }
    CHECK(sim->melee().swings() == swings + 2);
    CHECK(reg.get<Melee>(hero).combo == 2);
    // Now let the chain end: the opening holds the attacker for openingSteps once the recovery runs out.
    for (int s = 0; s < 200 && !sim->melee().ready(hero); ++s) {
        sim->step();
    }
    const int opening = sim->melee().souls().openingSteps;
    CHECK(opening >= 6);
    CHECK(sim->melee().inOpening(hero));
    CHECK_FALSE(sim->combat().dodgeRoll(hero, 0.0f, 1.0f, &why));
    CHECK(why == "recovering from the attack");
    // A press in the opening is kept, and plays when it is over (not before).
    const uint64_t before = sim->melee().swings();
    CHECK(sim->melee().soulsAttack(hero, kNoEntity, true, SoulsPress{}, &why));
    int waited = 0;
    while (sim->melee().swings() == before && waited < 60) {
        sim->step();
        ++waited;
    }
    CHECK(sim->melee().swings() == before + 1);
    CHECK(waited >= opening - 2);
    CHECK(waited <= opening + 2);
}

TEST_CASE("Souls: the heavy is a grounded overhead and the running heavy a grounded lunging slash (no leap, no drift)") {
    auto sim = soulsTestSim(32);
    const SoulsMoveset* ms = nullptr;
    for (const SoulsMoveset& m : sim->melee().souls().movesets) {
        if (m.key == "OneHand") {
            ms = &m;
        }
    }
    SOULS_REQUIRE(ms != nullptr);
    const BodyMotionSystem& motion = sim->combat().motion();
    const auto clipOf = [&](SoulsAttack kind, size_t i = 0) { return motion.clip(ms->clips[static_cast<size_t>(kind)].at(i)); };
    const MotionClip* heavy = clipOf(SoulsAttack::Heavy);
    const MotionClip* leap = clipOf(SoulsAttack::RunningHeavy);
    SOULS_REQUIRE(heavy != nullptr);
    SOULS_REQUIRE(leap != nullptr);
    CHECK(heavy->name == "Motion_Heavy_OneHand");  // sneed 2026-12-09: a pull back, then a strong diagonal swipe
    CHECK(leap->name == "Motion_OneHand_HeavyDiagonal");  // sneed 2026-11-29: no air time in the running heavy
    // Each starts from standing: the first tenth of a second moves the body under 0.2 m.
    for (const MotionClip* c : {heavy, leap}) {
        float f = 0.0f, r = 0.0f, yaw = 0.0f;
        c->sample(0.1f, f, r, yaw);
        CHECK(std::sqrt(f * f + r * r) < 0.2f);
    }
    // The heavy steps in a little; the running heavy a stride, not a 3 m leap.
    float f = 0.0f, r = 0.0f, yaw = 0.0f;
    heavy->sample(heavy->hitSeconds, f, r, yaw);
    CHECK(std::fabs(f) < 1.3f);  // two steps in through the swipe (sneed 2026-12-09), not a leap
    leap->sample(leap->hitSeconds, f, r, yaw);
    CHECK(f < 1.6f);
    // The carry-in stays small, so a blow is a lean, not a glide.
    for (const SoulsAttack kind : {SoulsAttack::Light, SoulsAttack::Heavy, SoulsAttack::Charged}) {
        CHECK(sim->melee().souls().kinds[static_cast<size_t>(kind)].maxWarp <= 0.5f);
    }
}

// ---- sneed 2026-11-28: tactical sword and shield --------------------------------------------------------------------

TEST_CASE("Souls (tactical): poise 10, a weak hit takes 2 and a strong one 6; broken, it can't break again for 10 s") {
    auto sim = soulsTestSim(41);
    sim->combat().setHitStop(0.0f);  // it holds both bodies for a step or two (HitStopTests.cpp): not what this measures
    const SoulsRules& r = sim->melee().souls();
    const SoulsMoveset* sword = nullptr;
    for (const SoulsMoveset& ms : r.movesets) {
        sword = ms.key == "OneHand" ? &ms : sword;
    }
    SOULS_REQUIRE(sword != nullptr);
    CHECK(r.personPoise == doctest::Approx(10.0f));
    CHECK(sword->weaponPoise * r.kinds[static_cast<size_t>(SoulsAttack::Light)].poise == doctest::Approx(2.0f));
    CHECK(sword->weaponPoise * r.kinds[static_cast<size_t>(SoulsAttack::Heavy)].poise == doctest::Approx(6.0f));
    CHECK(sword->weaponPoise * r.kinds[static_cast<size_t>(SoulsAttack::Charged)].poise == doctest::Approx(6.0f));
    CHECK(r.poiseImmuneSteps == 300);
    CHECK(sword->speed == doctest::Approx(0.75f));  // swings 25% slower
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    const Entity foe = soulsTestPawn(*sim, 31.5f, 30.5f, "Melee_Gladius");
    entt::registry& reg = sim->things().registry();
    std::string why;
    // Strikes until the foe's poise breaks, then as many more: none of them break it again inside the 10 s.
    int breaks = 0;
    int afterBreak = 0;
    int64_t brokeAt = -1;
    for (int i = 0; i < 14; ++i) {
        soulsTestHeal(*sim, foe);
        reg.remove<Stamina>(hero);
        soulsTestRunOut(*sim, hero);
        // Each blow drives the foe back a step (sneed 2026-11-29): put both back, the push over.
        sim->combat().motion().stop(foe);
        reg.get<Position>(hero).x = 30.5f;
        reg.get<Position>(hero).y = 30.5f;
        reg.get<Position>(foe).x = 31.5f;
        reg.get<Position>(foe).y = 30.5f;
        soulsTestFace(*sim, hero, 1.0f, 0.0f);
        soulsTestFace(*sim, foe, -1.0f, 0.0f);
        reg.get_or_emplace<Melee>(foe).stunUntil = 0;  // a poise blow each time, not a riposte
        reg.get<Melee>(foe).noDefendUntil = sim->time().steps + 1000;  // and no guard: every blow lands
        if (!sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why)) {
            continue;
        }
        bool landed = false;
        for (int s = 0; s < 60 && !landed; ++s) {
            sim->step();
            for (const Event& e : sim->events()) {
                landed = landed || (e.type == EventType::MeleeHit && e.thing == hero && e.message == "hit");
                if (e.type == EventType::PawnStaggered && e.thing == foe) {
                    ++breaks;
                    brokeAt = brokeAt < 0 ? sim->time().steps - 1 : brokeAt;  // events are of the step just run
                }
            }
        }
        afterBreak += landed && brokeAt >= 0 && sim->time().steps - 1 > brokeAt && sim->time().steps - 1 < brokeAt + 300 ? 1 : 0;
    }
    CHECK(breaks == 1);
    CHECK(afterBreak >= 5);  // enough hits inside the 10 s to break it twice over
    CHECK(reg.get<PoiseMeter>(foe).immuneUntil == brokeAt + 300);
}

TEST_CASE("Souls (tactical): any hit at a foe whose poise broke is the impale riposte; held through it, then it staggers") {
    auto sim = soulsTestSim(42);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.6f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, foe, -1.0f, 0.0f);
    entt::registry& reg = sim->things().registry();
    // Poise broken a moment ago: reeling for postureBreakSteps.
    Melee& fm = reg.get_or_emplace<Melee>(foe);
    fm.stunUntil = sim->time().steps + sim->melee().souls().postureBreakSteps;
    fm.guardStun = false;
    CHECK(sim->melee().souls().postureBreakSteps >= 45);  // long enough to see it and strike
    SoulsPress heavy;
    heavy.heavy = true;
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, foe, true, heavy, &why));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Riposte);  // a heavy press too (sneed: "an open hit")
    CHECK(sim->melee().ripostes() == 1);
    // Fast: the impale lands sooner than a light blow would.
    const int windup = reg.get<Melee>(hero).windupSteps;
    MESSAGE("impale wind-up " << windup << " steps");
    bool hit = false;
    bool heldThrough = true;
    for (int s = 0; s < 90 && !hit; ++s) {
        sim->step();
        for (const Event& e : sim->events()) {
            hit = hit || (e.type == EventType::MeleeHit && e.thing == hero && e.message == "hit");
        }
        heldThrough = heldThrough && (hit || sim->melee().soulsStunned(foe));
    }
    CHECK(hit);
    CHECK(heldThrough);
    CHECK_FALSE(reg.all_of<KnockedDown>(foe));
    CHECK(sim->melee().soulsStunned(foe));
    CHECK(sim->melee().criticalFor(hero, foe) != SoulsAttack::Riposte);
}

TEST_CASE("Souls (tactical): the impale turns the victim to meet it, holds it stunned on the blade, then it staggers back") {
    auto sim = soulsTestSim(42);  // a seed whose impale leaves the victim on its feet (it can kill or down outright)
    sim->combat().setHitStop(0.0f);  // it holds both bodies for a step or two (HitStopTests.cpp): not what this measures
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.6f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, foe, 0.0f, 1.0f);  // side on, as a stagger can leave it
    entt::registry& reg = sim->things().registry();
    Melee& fm = reg.get_or_emplace<Melee>(foe);
    fm.stunUntil = sim->time().steps + sim->melee().souls().postureBreakSteps;
    fm.guardStun = false;
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Riposte);
    CHECK(reg.get<Posture>(foe).facingX < -0.9f);  // turned to face the blade
    int hitAt = -1;
    int staggerAt = -1;
    int thrustHeld = 0;
    std::unique_ptr<Sim> resumed;
    for (int s = 0; s < 120 && staggerAt < 0; ++s) {
        sim->step();
        if (resumed) {
            resumed->step();
            CHECK(resumed->stateHash() == sim->stateHash());
        }
        if (const BodyMotion* thrust = reg.try_get<BodyMotion>(hero); hitAt >= 0 && thrust != nullptr && thrust->clip.valid() && thrust->rate == 0.0f) {
            ++thrustHeld;  // the blade stays in while it stands on it
            if (!resumed) {
                SaveLoadResult result = loadSim(saveSim(*sim), soulsTestDefs());
                SOULS_REQUIRE(result.sim != nullptr);
                resumed = std::move(result.sim);
                CHECK(resumed->stateHash() == sim->stateHash());
            }
            if (thrustHeld == 1) {
                SaveLoadResult saved = loadSim(saveSim(*sim), soulsTestDefs());
                SOULS_REQUIRE(saved.sim != nullptr);
                CHECK(saved.sim->stateHash() == sim->stateHash());
                const Position start = saved.sim->things().registry().get<Position>(foe);
                saved.sim->stepMany(sim->melee().souls().impaleHoldSteps - 2);
                const Position& held = saved.sim->things().registry().get<Position>(foe);
                CHECK(held.x == doctest::Approx(start.x));
                CHECK(held.y == doctest::Approx(start.y));
                saved.sim->stepMany(3);
                CHECK(saved.sim->combat().staggeredFor(foe) > 0);
            }
        }
        for (const Event& e : sim->events()) {
            if (e.type == EventType::MeleeHit && e.thing == hero && e.message == "hit" && hitAt < 0) {
                hitAt = s;
            }
            if (e.type == EventType::PawnStaggered && e.thing == foe && staggerAt < 0) {
                staggerAt = s;
            }
        }
    }
    MESSAGE("hit " << hitAt << " stagger " << staggerAt << " impale at " << reg.get<Melee>(foe).impaleStaggerAt << " now " << sim->time().steps
            << " downed " << sim->health().incapacitated(foe));
    SOULS_REQUIRE(hitAt >= 0);
    SOULS_REQUIRE(staggerAt >= 0);
    // On the blade impaleHoldSteps, then off it and reeling (stunned all the while).
    CHECK(staggerAt - hitAt == sim->melee().souls().impaleHoldSteps);
    CHECK(thrustHeld >= sim->melee().souls().impaleHoldSteps - 1);
    const BodyMotion* drawn = reg.try_get<BodyMotion>(hero);
    CHECK((drawn == nullptr || !drawn->clip.valid() || drawn->rate > 0.0f));  // and drawn back out
    CHECK(sim->melee().soulsStunned(foe));
    CHECK_FALSE(reg.all_of<KnockedDown>(foe));
}

TEST_CASE("Souls (tactical): a blow on a guard puts both sides' next attack back 0.15 s") {
    auto sim = soulsTestSim(43);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestShield(*sim, hero);
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.6f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, foe, -1.0f, 0.0f);
    entt::registry& reg = sim->things().registry();
    CHECK(sim->melee().souls().blockedDelaySteps == 5);
    sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
    sim->step();
    SOULS_REQUIRE(sim->combat().shieldUp(hero));
    std::string why;
    SOULS_REQUIRE(sim->melee().soulsAttack(foe, hero, false, SoulsPress{}, &why));
    bool blocked = false;
    for (int s = 0; s < 60 && !blocked; ++s) {
        sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
        sim->step();
        for (const Event& e : sim->events()) {
            blocked = blocked || (e.type == EventType::MeleeHit && e.thing == foe && e.message == "blocked");
        }
    }
    SOULS_REQUIRE(blocked);
    const int64_t now = sim->time().steps - 1;  // the step the blow landed
    const Melee& am = reg.get<Melee>(foe);
    // One-handed strings chain on the recovery's last step (`stringChainShare` 1, sneed 2026-12-04).
    const int chainAt = am.recoverySteps - 1;
    CHECK(am.attackAfter == now + chainAt + 5);
    CHECK(reg.get<Melee>(hero).attackAfter == now + sim->melee().souls().blockStunSteps + 5);
    // The blocker lowers its guard and swings back the moment its block stun is over: it waits 5 steps more.
    sim->submit(ShieldCommand{hero, false, true, 1.0f, 0.0f});
    for (int s = 0; s < sim->melee().souls().blockStunSteps; ++s) {
        sim->step();
    }
    const uint64_t before = sim->melee().swings();
    CHECK(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));  // kept
    int waited = 0;
    while (sim->melee().swings() == before && waited < 30) {
        sim->step();
        ++waited;
    }
    CHECK(sim->melee().swings() == before + 1);
    CHECK(waited >= 3);
}

TEST_CASE("Souls (tactical): a raised shield keeps a body 0.8 m off, eased apart, never through a wall") {
    auto sim = soulsTestSim(44);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestShield(*sim, hero);
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.0f, 30.5f, "Melee_Gladius");  // half a metre: inside the shield
    soulsTestFace(*sim, foe, -1.0f, 0.0f);
    entt::registry& reg = sim->things().registry();
    sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
    float lastGap = 0.5f;
    float worstJump = 0.0f;
    int shoves = 0;
    for (int s = 0; s < 40; ++s) {
        sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
        sim->step();
        for (const Event& e : sim->events()) shoves += e.type == EventType::ShieldShoved && e.thing == hero && e.target == foe ? 1 : 0;
        const Position& a = reg.get<Position>(hero);
        const Position& b = reg.get<Position>(foe);
        const float gap = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
        worstJump = std::max(worstJump, gap - lastGap);
        lastGap = gap;
    }
    SOULS_REQUIRE(sim->combat().shieldUp(hero));
    MESSAGE("gap " << lastGap << " m, biggest widening in a step " << worstJump << " m");
    CHECK(lastGap >= sim->melee().souls().shieldRoom - 0.02f);
    CHECK(worstJump <= 2.0f * sim->melee().souls().shieldPushPerStep + 0.05f);  // plus the walkers' own step apart
    CHECK(sim->melee().shieldPushes() > 0);
    CHECK(shoves == 1);  // told once for the whole push, for its grunt
    // Behind the shield bearer nothing is pushed.
    const Entity friendBehind = soulsTestPawn(*sim, reg.get<Position>(hero).x - 0.55f, 30.5f, nullptr);
    const float bx = reg.get<Position>(friendBehind).x;
    for (int s = 0; s < 10; ++s) {
        sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
        sim->step();
    }
    CHECK(std::fabs(reg.get<Position>(friendBehind).x - bx) < 0.2f);
}

TEST_CASE("Souls (tactical): a raised shield eases a crowd apart the same way whatever order the bodies are kept in") {
    // A loaded game keeps its bodies in another order; the crowd ended up a millimetre elsewhere (soak, swamp seed 939).
    const auto play = [](bool turned) {
        auto sim = soulsTestSim(47);
        entt::registry& reg = sim->things().registry();
        const Entity bearer = soulsTestPawn(*sim, 30.5f, 30.5f, "Melee_Gladius");
        soulsTestShield(*sim, bearer);
        const Entity foes[] = {soulsTestPawn(*sim, 31.0f, 30.4f, nullptr), soulsTestPawn(*sim, 30.95f, 30.9f, nullptr),
                               soulsTestPawn(*sim, 30.9f, 30.05f, nullptr)};
        if (turned) {
            for (int i = 2; i >= 0; --i) {
                const Position pos = reg.get<Position>(foes[i]);
                const Thing thing = reg.get<Thing>(foes[i]);
                reg.remove<Position, Thing>(foes[i]);
                reg.emplace<Thing>(foes[i], thing);
                reg.emplace<Position>(foes[i], pos);
            }
        }
        std::vector<float> places;
        for (int s = 0; s < 8; ++s) {
            soulsTestFace(*sim, bearer, 1.0f, 0.0f);
            Blocking up;
            up.hasDir = true;
            reg.emplace_or_replace<Blocking>(bearer, up);
            sim->step();
        }
        for (const Entity e : {bearer, foes[0], foes[1], foes[2]}) {
            places.push_back(reg.get<Position>(e).x);
            places.push_back(reg.get<Position>(e).y);
        }
        CHECK(sim->melee().shieldPushes() > 0);
        return places;
    };
    const std::vector<float> one = play(false);
    const std::vector<float> other = play(true);
    CHECK(one == other);
}

TEST_CASE("Souls: two fighters engaged with each other keep their fighting room; the player's walk stops at it") {
    auto sim = soulsTestSim(45);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity foe = soulsTestPawn(*sim, 31.0f, 30.5f, "Melee_Gladius");  // half a metre: hips inside each other
    soulsTestFace(*sim, foe, -1.0f, 0.0f);
    entt::registry& reg = sim->things().registry();
    const float room = sim->melee().souls().fightRoom;
    SOULS_REQUIRE(room > 0.5f);
    const float heroX = reg.get<Position>(hero).x;
    float lastGap = 0.5f;
    float worstJump = 0.0f;
    for (int s = 0; s < 40; ++s) {
        Melee& engaged = reg.get_or_emplace<Melee>(foe);
        engaged.target = hero;
        engaged.engagedAt = sim->time().steps;
        sim->step();
        const Position& a = reg.get<Position>(hero);
        const Position& b = reg.get<Position>(foe);
        const float gap = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
        worstJump = std::max(worstJump, gap - lastGap);
        lastGap = gap;
    }
    MESSAGE("gap " << lastGap << " m, biggest widening in a step " << worstJump << " m");
    CHECK(lastGap >= room - 0.02f);
    CHECK(worstJump <= 2.0f * sim->melee().souls().fightPushPerStep + 0.05f);
    CHECK(sim->melee().fightPushes() > 0);
    CHECK(reg.get<Position>(hero).x == doctest::Approx(heroX).epsilon(0.001));  // the player's place is its own
    // The player's walk: not further into the room, but out of it or round it.
    const Position& f = reg.get<Position>(foe);
    const float nearX = f.x - room + 0.05f;
    CHECK_FALSE(sim->melee().fightRoomClear(hero, nearX, f.y, nearX + 0.05f, f.y, f.level));
    CHECK(sim->melee().fightRoomClear(hero, nearX, f.y, nearX - 0.05f, f.y, f.level));
    CHECK(sim->melee().fightRoomClear(hero, f.x - room - 0.3f, f.y, f.x - room - 0.2f, f.y, f.level));
    // Not engaged (no swing at each other for 10 s): no room kept.
    for (int s = 0; s < 310; ++s) {
        sim->step();
    }
    CHECK(sim->melee().fightRoomClear(hero, nearX, f.y, nearX + 0.05f, f.y, f.level));
}

TEST_CASE("Souls: a shield the fighter AI raised comes down once the player has the body") {
    auto sim = soulsTestSim(46);
    const Entity hero = soulsTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    soulsTestShield(*sim, hero);
    entt::registry& reg = sim->things().registry();
    SOULS_REQUIRE(sim->combat().setBlocking(hero, true, nullptr, true, kNoEntity));
    SOULS_REQUIRE(reg.all_of<Blocking>(hero));
    sim->step();
    CHECK_FALSE(reg.all_of<Blocking>(hero));
    // One the player raised stays up.
    sim->submit(ShieldCommand{hero, true, true, 1.0f, 0.0f});
    sim->step();
    sim->step();
    CHECK(reg.all_of<Blocking>(hero));
}

TEST_CASE("Souls: a blow drives a body back by the two weights: a heavy insect's further than a light one's") {
    auto sim = soulsTestSim(43);
    const Entity one = soulsTestPawn(*sim, 31.5f, 30.5f, nullptr);
    const Entity two = soulsTestPawn(*sim, 33.5f, 30.5f, nullptr);
    const Entity light = sim->things().spawn("Chitinid_Razorwing", CellPos{20, 30, 0});
    const Entity heavy = sim->things().spawn("Chitinid_Ravager", CellPos{24, 30, 0});
    const Entity wyrm = sim->things().spawn("Chitinid_Tunnelwyrm", CellPos{40, 40, 0});
    const MeleeSystem& melee = sim->melee();
    CHECK(melee.pushWeight(one, two) == 1.0f);  // people push people as their weapons were tuned
    CHECK(melee.pushWeight(light, one) < 0.75f);
    CHECK(melee.pushWeight(heavy, one) > 1.5f);
    CHECK(melee.pushWeight(heavy, one) <= melee.souls().pushWeightMost);
    CHECK(melee.pushWeight(one, heavy) < 0.7f);
    CHECK(melee.pushWeight(one, wyrm) == 0.0f);  // too big for a man to move
    CHECK(melee.pushWeight(wyrm, heavy) > 1.5f);
}
