#include "ColonySim/BodyMotion.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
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

// sneed 2026-12-01 (a Witcher 3 fast-attack video, docs/design/souls-combat.md "Two-handed light strings" and "Hit
// reactions by swing"): two-handed light attacks are fast strings of three that lunge forward, a pause after the third,
// and the next string swings differently; a struck body reacts the way the blade came (a forehand sweep bends it to its
// right, a backhand to its left, an overhead buckles it, a rising cut snaps it back), every pawn alike.

#define STRING_REQUIRE(...)                                   \
    do {                                                      \
        const bool stringOk_ = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(stringOk_, #__VA_ARGS__);               \
        if (!stringOk_) {                                     \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> stringTestDefs() {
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

std::unique_ptr<Sim> stringTestSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    auto sim = std::make_unique<Sim>(settings, stringTestDefs());
    for (int x = 14; x < 54; ++x) {
        for (int y = 20; y < 40; ++y) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    return sim;
}

Entity stringTestPawn(Sim& sim, float x, float y, const char* weapon) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    return pawn;
}

void stringTestFace(Sim& sim, Entity pawn, float x, float y) {
    Posture& p = sim.things().registry().get<Posture>(pawn);
    p.facingX = x;
    p.facingY = y;
}

Entity stringTestHero(Sim& sim, float x, float y, const char* weapon = "Melee_Longsword") {
    const Entity hero = stringTestPawn(sim, x, y, weapon);
    sim.things().registry().emplace<Colonist>(hero);
    sim.jobs().addWorker(hero);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    stringTestFace(sim, hero, 1.0f, 0.0f);
    return hero;
}

// A body that stands and takes it: no guard, no dodge, never walks; plenty of poise unless told otherwise.
Entity stringTestDummy(Sim& sim, float x, float y) {
    const Entity foe = stringTestPawn(sim, x, y, nullptr);
    stringTestFace(sim, foe, -1.0f, 0.0f);
    sim.things().registry().get_or_emplace<Melee>(foe).noDefendUntil = 1000000;
    sim.things().registry().remove<Mover>(foe);
    return foe;
}

int stringTestCombo(Sim& sim, Entity pawn) {
    const Melee* m = sim.things().registry().try_get<Melee>(pawn);
    return m != nullptr ? m->lightCombo : -1;
}

std::string stringTestClip(Sim& sim, Entity pawn) {
    const BodyMotion* bm = sim.things().registry().try_get<BodyMotion>(pawn);
    if (bm == nullptr || !bm->clip.valid()) {
        return "";
    }
    const MotionClip* c = sim.combat().motion().clip(bm->clip);
    return c != nullptr ? c->name : "";
}

bool stringTestPress(Sim& sim, Entity hero, Entity target) {
    std::string why;
    const bool ok = sim.melee().soulsAttack(hero, target, true, SoulsPress{}, &why);
    if (!ok) {
        MESSAGE(why);
    }
    return ok;
}

// Steps until the light blow under way is `combo` (at most `most` steps). True if it got there.
bool stringTestUntil(Sim& sim, Entity hero, int combo, int most = 120) {
    for (int s = 0; s < most; ++s) {
        if (stringTestCombo(sim, hero) == combo) {
            return true;
        }
        sim.step();
    }
    return stringTestCombo(sim, hero) == combo;
}

void stringTestRunOut(Sim& sim, Entity pawn, int most = 200) {
    for (int s = 0; s < most && (!sim.melee().ready(pawn) || sim.melee().inOpening(pawn)); ++s) {
        sim.step();
    }
}

}  // namespace

TEST_CASE("Two-handed strings: the rules come from the data") {
    auto sim = stringTestSim(1);
    const SoulsRules& r = sim->melee().souls();
    const SoulsMoveset* twoHand = nullptr;
    for (const SoulsMoveset& ms : r.movesets) {
        if (ms.key == "TwoHand") {
            twoHand = &ms;
        }
    }
    STRING_REQUIRE(twoHand != nullptr);
    CHECK(twoHand->stringLength == 3);
    CHECK(twoHand->clips[static_cast<size_t>(SoulsAttack::Light)].size() == 9);
    CHECK(twoHand->stringPauseSteps > 0);
    CHECK(twoHand->lightAdvance == doctest::Approx(2.0f));
    CHECK(twoHand->lightSpeed < 1.0f);  // sneed 2026-12-02: slower, the clip's own pace
    CHECK(twoHand->stringChainShare == doctest::Approx(1.0f));
    CHECK(twoHand->stringBlendSteps > 0);
    CHECK(twoHand->heavyVsLight == doctest::Approx(2.0f));
    CHECK(twoHand->noCharge);
    for (const std::string& name : twoHand->clips[static_cast<size_t>(SoulsAttack::Light)]) {
        const MotionClip* c = sim->combat().motion().clip(name);
        CHECK_MESSAGE(c != nullptr, name);
        if (c != nullptr) {
            CHECK_MESSAGE(c->hitSeconds > 0.0f, name);
        }
    }
    // Every swing has a flinch and a stagger that are real clips.
    for (size_t i = 0; i < kSoulsSwings; ++i) {
        CHECK_MESSAGE(sim->combat().motion().clip(r.flinchClip[i]) != nullptr, r.flinchClip[i]);
        CHECK_MESSAGE(sim->combat().motion().clip(r.staggerClip[i]) != nullptr, r.staggerClip[i]);
    }
    CHECK(r.swingReactions);
    CHECK(r.flinchStunSteps > 0);
    CHECK(std::string(soulsSwingName(SoulsSwing::Rising)) == "Rising");
    SoulsSwing s = SoulsSwing::None;
    CHECK(soulsSwingFromName("Backhand", s));
    CHECK(s == SoulsSwing::Backhand);
    CHECK(r.kindSwing[static_cast<size_t>(SoulsAttack::Thrust)] == SoulsSwing::Thrust);
    CHECK(r.kindSwing[static_cast<size_t>(SoulsAttack::Heavy)] == SoulsSwing::Overhead);
}

TEST_CASE("Two-handed strings: three blows chain, the third waits out its pause, the next string swings differently") {
    auto sim = stringTestSim(2);
    const Entity hero = stringTestHero(*sim, 24.5f, 30.5f);
    STRING_REQUIRE(sim->melee().hasMoveset(hero));
    // Blow 1 of string 1, and a press in its wind-up: kept, it chains.
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    CHECK(stringTestCombo(*sim, hero) == 0);
    CHECK(stringTestClip(*sim, hero) == "Motion_TwoHand_ComboA1");
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 1));
    CHECK(stringTestClip(*sim, hero) == "Motion_TwoHand_ComboA2");
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 2));
    CHECK(stringTestClip(*sim, hero) == "Motion_TwoHand_ComboA3");
    // A press during the third: it does not chain; the recovery plays out, then the pause, then string 2's first blow.
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    int64_t readyAt = -1;
    int steps = 0;
    for (; steps < 200 && stringTestCombo(*sim, hero) == 2; ++steps) {
        if (readyAt < 0 && sim->melee().ready(hero)) {
            readyAt = steps;
        }
        sim->step();
    }
    CHECK(stringTestCombo(*sim, hero) == 3);
    CHECK(stringTestClip(*sim, hero) == "Motion_Hammer_Sweep");
    STRING_REQUIRE(readyAt >= 0);
    // It waited at least the pause after the blow's whole recovery.
    CHECK(steps - readyAt >= 10);
    CHECK(sim->melee().strings() >= 2);
    // String 2 goes on: overhead, then the low cut.
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 4));
    CHECK(stringTestClip(*sim, hero) == "Motion_Hammer_Overhead");
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 5));
    CHECK(stringTestClip(*sim, hero) == "Motion_TwoHand_LowCut");
    // A long rest: the strings start over from the first.
    stringTestRunOut(*sim, hero);
    for (int s = 0; s < 150; ++s) {
        sim->step();
    }
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    CHECK(stringTestCombo(*sim, hero) == 0);
}

TEST_CASE("Two-handed strings: a lone press after a string's pause starts the next string") {
    auto sim = stringTestSim(3);
    const Entity hero = stringTestHero(*sim, 24.5f, 30.5f);
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 1));
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 2));
    stringTestRunOut(*sim, hero);
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    CHECK(stringTestCombo(*sim, hero) == 3);
    // Strings 3 then back to 1.
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 4));
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 5));
    stringTestRunOut(*sim, hero);
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    CHECK(stringTestCombo(*sim, hero) == 6);
    CHECK(stringTestClip(*sim, hero) == "Motion_Hammer_LowSweep");
}

TEST_CASE("Two-handed strings: every light blow lunges forward, further than a one-handed step") {
    auto sim = stringTestSim(4);
    const Entity hero = stringTestHero(*sim, 20.5f, 30.5f);
    const float x0 = sim->things().registry().get<Position>(hero).x;
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    stringTestRunOut(*sim, hero);
    const float moved = sim->things().registry().get<Position>(hero).x - x0;
    CHECK(moved >= 1.0f);  // lightAdvance 2 steps of 0.6 m in by the hit, then the clip's own follow-through
    CHECK(moved <= 2.0f);
}

TEST_CASE("Hit reactions: a blow from in front plays the swing's flinch and cuts the struck pawn's attack") {
    auto sim = stringTestSim(5);
    const Entity hero = stringTestHero(*sim, 28.5f, 30.5f);
    const Entity foe = stringTestDummy(*sim, 30.3f, 30.5f);
    // The foe is winding up a light swing of its own (fists, no hyper armour): the blow cuts it.
    const uint64_t before = sim->melee().flinches();
    STRING_REQUIRE(stringTestPress(*sim, hero, foe));  // blow 1: the overhead cut
    bool flinched = false;
    for (int s = 0; s < 60 && !flinched; ++s) {
        sim->step();
        flinched = stringTestClip(*sim, foe) == "Motion_FlinchOverhead";
    }
    CHECK(flinched);
    CHECK(sim->melee().flinches() > before);
    CHECK(sim->melee().soulsStunned(foe));
    // Blow 2, the backhand: the body twists the other way.
    sim->step();
    stringTestFace(*sim, foe, -1.0f, 0.0f);
    STRING_REQUIRE(stringTestPress(*sim, hero, foe));
    flinched = false;
    for (int s = 0; s < 90 && !flinched; ++s) {
        sim->step();
        flinched = stringTestClip(*sim, foe) == "Motion_FlinchBackhand";
    }
    CHECK(flinched);
}

TEST_CASE("Hit reactions: from behind the old reactions stay (no swing flinch)") {
    auto sim = stringTestSim(6);
    const Entity hero = stringTestHero(*sim, 28.5f, 30.5f);
    const Entity foe = stringTestDummy(*sim, 30.3f, 30.5f);
    stringTestFace(*sim, foe, 1.0f, 0.0f);  // its back to the hero
    const uint64_t before = sim->melee().flinches();
    STRING_REQUIRE(stringTestPress(*sim, hero, foe));
    for (int s = 0; s < 60; ++s) {
        sim->step();
        CHECK(stringTestClip(*sim, foe).rfind("Motion_FlinchOverhead", 0) != 0);
    }
    CHECK(sim->melee().flinches() == before);
}

TEST_CASE("Hit reactions: a poise break throws the body the way the swing drove it") {
    auto sim = stringTestSim(7);
    const Entity hero = stringTestHero(*sim, 28.5f, 30.5f);
    const Entity foe = stringTestDummy(*sim, 30.3f, 30.5f);
    // Blow 1 first (with its poise full), then blow 2, the backhand, breaks it: thrown to its left.
    STRING_REQUIRE(stringTestPress(*sim, hero, foe));
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, foe));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 1));
    PoiseMeter& p = sim->things().registry().get_or_emplace<PoiseMeter>(foe);
    p.value = 0.5f;
    p.lastHit = sim->time().steps;
    p.immuneUntil = 0;
    stringTestFace(*sim, foe, -1.0f, 0.0f);
    bool thrown = false;
    for (int s = 0; s < 90 && !thrown; ++s) {
        sim->step();
        thrown = stringTestClip(*sim, foe) == "Motion_StaggerLeft";
    }
    CHECK(thrown);
}

// ---- sneed 2026-12-02: "a full motion of attack, then it seamlessly moves into the next strike (which takes time and
// adds to delay)"; "a strong attack takes x2 as long as a quick attack"; no weapon held up to block ----------------------

namespace {

float stringTestClipTime(Sim& sim, Entity pawn) {
    const BodyMotion* bm = sim.things().registry().try_get<BodyMotion>(pawn);
    return bm != nullptr && bm->clip.valid() ? bm->time : -1.0f;
}

const SoulsMoveset* stringTestSet(Sim& sim, const char* key) {
    for (const SoulsMoveset& ms : sim.melee().souls().movesets) {
        if (ms.key == key) {
            return &ms;
        }
    }
    return nullptr;
}

// Steps from a press until the pawn is ready again (its whole wind-up and recovery, not the opening after).
int stringTestBlowSteps(Sim& sim, Entity hero, SoulsPress press) {
    std::string why;
    if (!sim.melee().soulsAttack(hero, kNoEntity, true, press, &why)) {
        MESSAGE(why);
        return -1;
    }
    int steps = 0;
    for (; steps < 400 && !sim.melee().ready(hero); ++steps) {
        sim.step();
    }
    return steps;
}

}  // namespace

TEST_CASE("Two-handed strings: the next blow waits for the last one's whole follow-through, cut from one clip it carries straight on") {
    auto sim = stringTestSim(11);
    const Entity hero = stringTestHero(*sim, 20.5f, 30.5f);
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    const MotionClip* a1 = sim->combat().motion().clip("Motion_TwoHand_ComboA1");
    STRING_REQUIRE(a1 != nullptr);
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));  // pressed early in the first blow: kept until it has played out
    float lastA1 = -1.0f;
    for (int s = 0; s < 200 && stringTestCombo(*sim, hero) == 0; ++s) {
        lastA1 = stringTestClipTime(*sim, hero);
        sim->step();
    }
    CHECK(stringTestCombo(*sim, hero) == 1);
    CHECK(stringTestClip(*sim, hero) == "Motion_TwoHand_ComboA2");
    // The first blow's clip had played to (within a step or two of) its end: no follow-through cut off.
    CHECK(lastA1 >= a1->seconds - 0.1f);
    // ComboA2 starts where ComboA1 ended in the same animation: no extra flow time.
    CHECK(sim->melee().stringBlends() == 0);
}

TEST_CASE("Two-handed strings: a blow from another animation flows in over extra wind-up") {
    auto sim = stringTestSim(12);
    const Entity hero = stringTestHero(*sim, 20.5f, 30.5f);
    // String 2 (sweep, overhead, low cut): the overhead carries on from the sweep (Slash4's two halves), the low cut is
    // another animation (Slash5).
    sim->things().registry().get_or_emplace<Melee>(hero).lightCombo = 2;
    sim->things().registry().get<Melee>(hero).lightAt = sim->time().steps;
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    CHECK(stringTestClip(*sim, hero) == "Motion_Hammer_Sweep");
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 4, 200));
    CHECK(sim->melee().stringBlends() == 0);
    sim->step();
    STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
    STRING_REQUIRE(stringTestUntil(*sim, hero, 5, 200));
    CHECK(stringTestClip(*sim, hero) == "Motion_TwoHand_LowCut");
    CHECK(sim->melee().stringBlends() == 1);
    // Even with extra wind-up, the hit and the end of the take must fall on
    // their own sim steps. A constant rate left a third of this recovery unplayed.
    const MotionClip* low = sim->combat().motion().clip("Motion_TwoHand_LowCut");
    STRING_REQUIRE(low != nullptr);
    auto& reg = sim->things().registry();
    const Melee& swing = reg.get<Melee>(hero);
    sim->stepMany(swing.stepsLeft);
    STRING_REQUIRE(swing.phase == MeleePhase::Recovery);
    CHECK(stringTestClipTime(*sim, hero) == doctest::Approx(low->hitSeconds));
    sim->stepMany(swing.stepsLeft - 1);
    CHECK(stringTestClipTime(*sim, hero) >= low->seconds - 0.08f);
    sim->step();
    CHECK(stringTestClip(*sim, hero).empty());
}

TEST_CASE("Attack footwork: the legs step an added advance without giving movement back to the player") {
    for (const char* weapon : {"Melee_Gladius", "Melee_Longsword"}) {
        CAPTURE(weapon);
        auto sim = stringTestSim(14);
        const Entity hero = stringTestHero(*sim, 20.5f, 30.5f, weapon);
        STRING_REQUIRE(stringTestPress(*sim, hero, kNoEntity));
        sim->step();
        const BodyMotion* motion = sim->things().registry().try_get<BodyMotion>(hero);
        STRING_REQUIRE(motion != nullptr);
        CHECK(motion->pushMetres > 0.0f);
        CHECK(motion->upper);
        CHECK_FALSE(motion->freeFeet);
        sim->stepMany(sim->things().registry().get<Melee>(hero).stepsLeft);
        const BodyMotion* recovery = sim->things().registry().try_get<BodyMotion>(hero);
        STRING_REQUIRE(recovery != nullptr);
        CHECK_FALSE(recovery->upper);
        CHECK_FALSE(recovery->freeFeet);
    }
}

TEST_CASE("Two-handed heavies: a stepping diagonal for blades at its own pace, the hammer's slam twice a light blow's length") {
    for (const char* weapon : {"Melee_Longsword", "Melee_Zeushammer"}) {
        CAPTURE(weapon);
        const bool hammer = std::string(weapon) == "Melee_Zeushammer";
        auto sim = stringTestSim(hammer ? 14 : 13);
        const Entity hero = stringTestHero(*sim, 20.5f, 30.5f, weapon);
        const SoulsMoveset* ms = stringTestSet(*sim, hammer ? "TwoHandHammer" : "TwoHand");
        STRING_REQUIRE(ms != nullptr);
        const MotionClip* a1 = sim->combat().motion().clip(ms->clips[0][0]);
        STRING_REQUIRE(a1 != nullptr);
        // One light blow on its own, then a rest, then a held heavy (it never hangs: noCharge).
        const int light = stringTestBlowSteps(*sim, hero, SoulsPress{});
        STRING_REQUIRE(light > 0);
        stringTestRunOut(*sim, hero);
        sim->stepMany(200);
        const float x0 = sim->things().registry().get<Position>(hero).x;
        SoulsPress heavy;
        heavy.heavy = true;
        heavy.hold = true;
        std::string why;
        STRING_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, heavy, &why));
        CHECK(stringTestClip(*sim, hero) == (hammer ? "Motion_Hammer_SledgeSlam" : "Motion_Heavy_TwoHand"));
        int heavySteps = 0;
        for (; heavySteps < 400 && !sim->melee().ready(hero); ++heavySteps) {
            sim->step();
        }
        // Light blow A1 lasts a1->seconds at the light pace; the heavy twice the average light blow.
        const float avgLight = sim->melee().soulsLightSeconds(*ms);
        const float a1Light = a1->seconds / (sim->melee().souls().kinds[0].speed * ms->speed * ms->lightSpeed);
        // The blades' diagonal plays at its own pace (sneed 2026-12-09: a 0.35 s pull back, then the swipe).
        const MotionClip* heavyClip = sim->combat().motion().clip(ms->clips[static_cast<size_t>(SoulsAttack::Heavy)][0]);
        STRING_REQUIRE(heavyClip != nullptr);
        const float want = hammer ? static_cast<float>(light) * 2.0f * avgLight / a1Light : heavyClip->seconds * 30.0f;
        CHECK(static_cast<float>(heavySteps) == doctest::Approx(want).epsilon(0.12));
        // Footwork: the blades' spin carries the body well forward; the hammer's overhead slam is planted (sneed
        // 2026-12-03: pulled back overhead and driven down into the ground in front), a short step in.
        MESSAGE("heavy carried the body " << sim->things().registry().get<Position>(hero).x - x0 << " m");
        CHECK(sim->things().registry().get<Position>(hero).x - x0 >= (hammer ? 0.2f : 1.0f));
    }
}

TEST_CASE("Block: a melee weapon is never held up to block, a shield-less sword fighter doesn't parry, fists still guard") {
    auto sim = stringTestSim(15);
    CHECK_FALSE(sim->melee().rules().weaponGuard);
    for (const char* weapon : {"Melee_Longsword", "Melee_Zeushammer", "Melee_Gladius", "Melee_Mace"}) {
        CAPTURE(weapon);
        const Entity hero = stringTestPawn(*sim, 20.5f, 24.5f, weapon);
        std::string why;
        CHECK_FALSE(sim->melee().block(hero, &why));
        sim->step();
        CHECK_FALSE(sim->melee().blocking(hero));
    }
    const Entity bare = stringTestPawn(*sim, 30.5f, 24.5f, nullptr);
    std::string why;
    CHECK(sim->melee().block(bare, &why));
}
