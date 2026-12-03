#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// sneed 2026-12-01 (docs/design/souls-combat.md "Executions", "The zeushammer"): a swing at an enemy low enough that the
// blow would kill becomes an execution: both bodies locked in their clips, the attacker's own finishing blow, to the head;
// the zeushammer's knocks the head off. The zeushammer is a two-handed great hammer: quick two-handed swings, a strong
// attack that doesn't hang in the air, and at the downed a head smash aimed at the head.

#define EXEC_REQUIRE(...)                                   \
    do {                                                    \
        const bool execOk_ = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(execOk_, #__VA_ARGS__);               \
        if (!execOk_) {                                     \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> execTestDefs() {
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

std::unique_ptr<Sim> execTestSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    auto sim = std::make_unique<Sim>(settings, execTestDefs());
    for (int x = 20; x < 44; ++x) {
        for (int y = 20; y < 40; ++y) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    return sim;
}

Entity execTestPawn(Sim& sim, float x, float y, const char* weapon) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    return pawn;
}

Entity execTestHero(Sim& sim, float x, float y, const char* weapon = "Melee_Zeushammer") {
    const Entity hero = execTestPawn(sim, x, y, weapon);
    sim.things().registry().emplace<Colonist>(hero);
    sim.jobs().addWorker(hero);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    return hero;
}

void execTestFace(Sim& sim, Entity pawn, float x, float y) {
    Posture& p = sim.things().registry().get<Posture>(pawn);
    p.facingX = x;
    p.facingY = y;
}

// A body facing the hero that stands still and never defends.
Entity execTestFoe(Sim& sim, float x, float y) {
    const Entity foe = execTestPawn(sim, x, y, nullptr);  // (no faction: an AI fighter needs its walk)
    sim.step();
    execTestFace(sim, foe, -1.0f, 0.0f);
    sim.things().registry().get_or_emplace<Melee>(foe).noDefendUntil = 1000000;
    sim.things().registry().remove<Mover>(foe);
    return foe;
}

float execTestLeft(Sim& sim, Entity pawn, const char* label) {
    const int part = sim.combat().hitboxPart(pawn, label);
    return sim.health().zoneHealth(pawn, sim.health().partZone(pawn, part)) * sim.health().partZoneHp(pawn, part);
}

// Wears the head down by small blows until it has at most `left` hit points (still standing, not downed).
void execTestWearHead(Sim& sim, Entity foe, float left) {
    const int head = sim.combat().hitboxPart(foe, "head");
    for (int i = 0; i < 60 && execTestLeft(sim, foe, "head") > left && !sim.things().registry().get<Health>(foe).dead; ++i) {
        sim.submit(DamagePawnCommand{foe, "Cut", 2.0f, head});
        sim.step();
    }
    Health& h = sim.things().registry().get<Health>(foe);
    h.downed = false;
}

Entity execTestDowned(Sim& sim, Entity hero, float metres) {
    const Position& p = sim.things().registry().get<Position>(hero);
    const Entity enemy = execTestPawn(sim, p.x + metres, p.y, nullptr);
    sim.submit(SetFactionCommand{enemy, 2});
    sim.step();
    const int head = sim.combat().hitboxPart(enemy, "head");
    for (int blow = 0; blow < 40 && !sim.things().registry().get<Health>(enemy).downed; ++blow) {
        sim.submit(DamagePawnCommand{enemy, "Blunt", 5.0f, head});
        sim.step();
    }
    sim.things().registry().get<Health>(enemy).movingFactor = 0.0f;
    return enemy;
}

}  // namespace

TEST_CASE("Executions: the rules and the zeushammer's two-handed moveset come from the data") {
    auto sim = execTestSim(1);
    const SoulsRules& r = sim->melee().souls();
    CHECK(std::string(soulsAttackName(SoulsAttack::Execution)) == "Execution");
    CHECK(soulsCriticalKind(SoulsAttack::Execution));
    CHECK(r.executeRange > 2.0f);
    CHECK(r.executePlayerOnly);
    CHECK(r.executeSevers);
    CHECK(r.executeVictimClip == "Motion_Executed");
    CHECK(r.kinds[static_cast<size_t>(SoulsAttack::Execution)].hyperArmor);
    const SoulsMoveset* hammer = nullptr;
    for (const SoulsMoveset& ms : r.movesets) {
        if (ms.key == "TwoHandHammer") {
            hammer = &ms;
        }
    }
    EXEC_REQUIRE(hammer != nullptr);
    CHECK(hammer->noCharge);  // sneed: the strong attack no longer hangs in the air
    CHECK(hammer->clips[static_cast<size_t>(SoulsAttack::Execution)].size() >= 2);
    CHECK(hammer->clips[static_cast<size_t>(SoulsAttack::Light)].size() >= 3);
    const BodyMotionSystem& motion = sim->combat().motion();
    for (const char* clip : {"Motion_Hammer_Sweep", "Motion_Hammer_Overhead", "Motion_Hammer_Heavy", "Motion_Hammer_ExecuteSpin",
                             "Motion_Hammer_ExecuteOverhead", "Motion_Hammer_DownSmash", "Motion_Executed"}) {
        CHECK_MESSAGE(motion.clip(clip) != nullptr, clip);
    }
}

TEST_CASE("Executions: a swing that would kill locks both bodies, lands on the head and knocks it off") {
    auto sim = execTestSim(2);
    entt::registry& reg = sim->things().registry();
    const Entity hero = execTestHero(*sim, 30.5f, 30.5f);
    const Entity foe = execTestFoe(*sim, 32.3f, 30.5f);
    execTestFace(*sim, hero, 1.0f, 0.0f);
    execTestWearHead(*sim, foe, 15.0f);
    EXEC_REQUIRE(!reg.get<Health>(foe).dead);
    EXEC_REQUIRE(!sim->health().incapacitated(foe));
    EXEC_REQUIRE(sim->melee().executionFor(hero, foe, true, SoulsAttack::Light));
    // (The game's swing button picks the enemy before it, MeleeSystem::playerTarget; here it is named.)
    std::string why;
    EXEC_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));
    CHECK(reg.get<Melee>(hero).kind == SoulsAttack::Execution);
    CHECK(sim->melee().executing(hero));
    CHECK(sim->melee().executions() == 1);
    const BodyMotion* held = reg.try_get<BodyMotion>(foe);
    EXEC_REQUIRE(held != nullptr);
    CHECK(held->clip == sim->combat().motion().clipId("Motion_Executed"));
    bool executeHit = false;
    bool headOff = false;
    for (int s = 0; s < 200 && !sim->melee().ready(hero); ++s) {
        // The victim doesn't walk off or strike back while held.
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::MeleeHit && e.thing == hero && e.target == foe && e.count == 3) {
                executeHit = true;
                CHECK(e.part == sim->combat().hitboxPart(foe, "head"));
            }
            if (e.type == EventType::PawnDismembered && e.thing == foe && e.message == "head") {
                headOff = true;
            }
        }
    }
    CHECK(executeHit);
    CHECK(reg.get<Health>(foe).dead);
    CHECK(headOff);
    CHECK((sim->health().severed(foe) & kSeveredHead) != 0);
}

TEST_CASE("Executions: a blow that wouldn't kill is a plain swing, and only the player executes") {
    auto sim = execTestSim(3);
    entt::registry& reg = sim->things().registry();
    const Entity hero = execTestHero(*sim, 30.5f, 30.5f);
    const Entity foe = execTestFoe(*sim, 32.0f, 30.5f);
    execTestFace(*sim, hero, 1.0f, 0.0f);
    CHECK_FALSE(sim->melee().executionFor(hero, foe, true, SoulsAttack::Light));
    std::string why;
    EXEC_REQUIRE(sim->melee().soulsAttack(hero, foe, true, SoulsPress{}, &why));
    CHECK(reg.get<Melee>(hero).kind == SoulsAttack::Light);
    CHECK(sim->melee().executions() == 0);
    // Low on health but an AI swinging: no execution (executePlayerOnly).
    execTestWearHead(*sim, foe, 15.0f);
    CHECK_FALSE(sim->melee().executionFor(hero, foe, false, SoulsAttack::Light));
    // Behind the hero: no execution.
    CHECK(sim->melee().executionFor(hero, foe, true, SoulsAttack::Light));
    execTestFace(*sim, hero, -1.0f, 0.0f);
    CHECK_FALSE(sim->melee().executionFor(hero, foe, true, SoulsAttack::Light));
}

TEST_CASE("Zeushammer: the strong attack swings straight through, no charge held in the air") {
    auto sim = execTestSim(4);
    entt::registry& reg = sim->things().registry();
    const Entity hero = execTestHero(*sim, 30.5f, 30.5f);
    execTestFace(*sim, hero, 1.0f, 0.0f);
    SoulsPress press;
    press.heavy = true;
    press.hold = true;
    std::string why;
    EXEC_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, press, &why));
    CHECK(reg.get<Melee>(hero).kind == SoulsAttack::Heavy);
    CHECK_FALSE(reg.get<Melee>(hero).holding);
    int steps = 0;
    for (; steps < 200 && !sim->melee().ready(hero); ++steps) {
        sim->step();
    }
    CHECK(steps < 90);  // done in under three seconds, button held or not
}

TEST_CASE("Zeushammer: at the downed it stands by the head and smashes it, the killing smash knocks it off") {
    auto sim = execTestSim(5);
    entt::registry& reg = sim->things().registry();
    const Entity hero = execTestHero(*sim, 30.5f, 30.5f);
    const Entity enemy = execTestDowned(*sim, hero, 1.2f);
    EXEC_REQUIRE(sim->health().incapacitated(enemy));
    EXEC_REQUIRE(!reg.get<Health>(enemy).dead);
    execTestFace(*sim, hero, 1.0f, 0.0f);
    const int head = sim->combat().hitboxPart(enemy, "head");
    std::string why;
    EXEC_REQUIRE(sim->melee().attack(hero, enemy, true, &why));
    const MeleeFinisher* first = sim->melee().finisherOf(hero);
    EXEC_REQUIRE(first != nullptr);
    CHECK(first->aim == "head");
    bool headHit = false;
    bool headOff = false;
    for (int round = 0; round < 6 && !reg.get<Health>(enemy).dead; ++round) {
        if (round > 0) {
            if (!sim->melee().attack(hero, enemy, true, &why)) {
                break;
            }
        }
        const MeleeFinisher* f = sim->melee().finisherOf(hero);
        for (int s = 0; s < 200 && !sim->melee().ready(hero); ++s) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::MeleeHit && e.thing == hero && e.target == enemy && f != nullptr) {
                    headHit = headHit || e.part == head;
                }
                if (e.type == EventType::PawnDismembered && e.thing == enemy && e.message == "head") {
                    headOff = true;
                }
            }
        }
        for (int s = 0; s < 20; ++s) {
            sim->step();
        }
    }
    CHECK(headHit);
    CHECK(reg.get<Health>(enemy).dead);
    CHECK(headOff);
    // It stood beside the head, not by the feet.
    const Position& at = reg.get<Position>(hero);
    const Position& foe = reg.get<Position>(enemy);
    const Posture& lying = reg.get<Posture>(enemy);
    const float headX = foe.x + lying.facingX * first->chestAhead;
    const float headY = foe.y + lying.facingY * first->chestAhead;
    CHECK(std::hypot(at.x - headX, at.y - headY) < first->standOff + first->blowLeft + 0.5f);
}

TEST_CASE("Health: severAt takes off a limb or the head, never the torso") {
    auto sim = execTestSim(6);
    entt::registry& reg = sim->things().registry();
    const Entity pawn = execTestPawn(*sim, 30.5f, 30.5f, nullptr);
    sim->step();
    const int torso = sim->combat().hitboxPart(pawn, "torso");
    const int head = sim->combat().hitboxPart(pawn, "head");
    CHECK_FALSE(sim->health().severAt(pawn, torso));
    sim->health().kill(pawn, DeathCause::VitalPartLost);
    CHECK(reg.get<Health>(pawn).dead);
    CHECK(sim->health().severAt(pawn, head));
    CHECK((sim->health().severed(pawn) & kSeveredHead) != 0);
    CHECK_FALSE(sim->health().severAt(pawn, head));  // already off
}

TEST_CASE("Zeushammer: heavy slams on a corpse lying ahead always land and break it apart (sneed 2026-12-03)") {
    auto sim = execTestSim(7);
    entt::registry& reg = sim->things().registry();
    const Entity hero = execTestHero(*sim, 30.5f, 30.5f);
    execTestFace(*sim, hero, 1.0f, 0.0f);
    const Entity body = execTestFoe(*sim, 32.0f, 30.5f);
    sim->submit(DamagePawnCommand{body, "Blunt", 100.0f, sim->combat().hitboxPart(body, "torso")});
    for (int i = 0; i < 3; ++i) {
        sim->step();
    }
    EXEC_REQUIRE(reg.get<Health>(body).dead);
    EXEC_REQUIRE(sim->melee().corpseAhead(hero) == body);
    int swings = 0;
    int hits = 0;
    for (; swings < 40 && !sim->health().gibbed(body); ++swings) {
        // Back where it began each time (a heavy leaps on) and facing the body: the corpse stays ahead.
        Position& p = reg.get<Position>(hero);
        p.x = 30.5f;
        p.y = 30.5f;
        execTestFace(*sim, hero, 1.0f, 0.0f);
        reg.remove<Stamina>(hero);
        SoulsPress press;
        press.heavy = true;
        std::string why;
        if (!sim->melee().soulsAttack(hero, kNoEntity, true, press, &why)) {
            MESSAGE(why);
            break;
        }
        for (int s = 0; s < 240 && !(s > 2 && sim->melee().ready(hero)); ++s) {
            sim->step();
            for (const Event& e : sim->events()) {
                hits += e.type == EventType::MeleeHit && e.target == body && e.message == "hit" ? 1 : 0;
            }
        }
    }
    MESSAGE("zeushammer heavies on a corpse: " << hits << " of " << swings << " landed; severed " << sim->health().severed(body)
                                                << ", gibbed " << sim->health().gibbed(body));
    CHECK(hits == swings);
    CHECK(sim->health().severed(body) != 0);
    CHECK(sim->health().gibbed(body));
}
