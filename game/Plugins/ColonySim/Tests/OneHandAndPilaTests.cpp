#include "ColonySim/Apparel.h"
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

// sneed 2026-12-04 (docs/design/souls-combat.md "One-handed strings", docs/design/bows.md "The pila"): one-handed
// weapons, with or without a shield, swing quick strings of three a bit faster than the two-handers, stepping in with
// every blow, and their strong attack is a big diagonal slash. The pila is thrown overhand: a wind-up clip, the pila
// leaves the hand at its release, flies slow and heavy, and the next one is drawn off the back before another throw.

#define ONEHAND_REQUIRE(...)                                   \
    do {                                                       \
        const bool onehandOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                    \
        CHECK(onehandOk);                                      \
        if (!onehandOk) {                                      \
            return;                                            \
        }                                                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> oneHandDefs() {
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

std::unique_ptr<Sim> oneHandSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    auto sim = std::make_unique<Sim>(settings, oneHandDefs());
    for (int x = 10; x < 60; ++x) {
        for (int y = 20; y < 40; ++y) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    return sim;
}

Entity oneHandPawn(Sim& sim, float x, float y, const char* weapon) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    Posture& p = sim.things().registry().get<Posture>(pawn);
    p.facingX = 1.0f;
    p.facingY = 0.0f;
    return pawn;
}

Entity oneHandHero(Sim& sim, float x, float y, const char* weapon) {
    const Entity hero = oneHandPawn(sim, x, y, weapon);
    sim.things().registry().emplace<Colonist>(hero);
    sim.jobs().addWorker(hero);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    Posture& p = sim.things().registry().get<Posture>(hero);
    p.facingX = 1.0f;
    p.facingY = 0.0f;
    return hero;
}

const SoulsMoveset* oneHandSet(Sim& sim, const char* key) {
    for (const SoulsMoveset& ms : sim.melee().souls().movesets) {
        if (ms.key == key) {
            return &ms;
        }
    }
    return nullptr;
}

std::string oneHandClip(Sim& sim, Entity pawn) {
    const BodyMotion* bm = sim.things().registry().try_get<BodyMotion>(pawn);
    if (bm == nullptr || !bm->clip.valid()) {
        return "";
    }
    const MotionClip* c = sim.combat().motion().clip(bm->clip);
    return c != nullptr ? c->name : "";
}

int oneHandCombo(Sim& sim, Entity pawn) {
    const Melee* m = sim.things().registry().try_get<Melee>(pawn);
    return m != nullptr ? m->lightCombo : -1;
}

bool oneHandPress(Sim& sim, Entity hero, bool heavy = false) {
    SoulsPress press;
    press.heavy = heavy;
    press.hold = heavy;
    std::string why;
    const bool ok = sim.melee().soulsAttack(hero, kNoEntity, true, press, &why);
    if (!ok) {
        MESSAGE(why);
    }
    return ok;
}

bool oneHandUntil(Sim& sim, Entity hero, int combo, int most = 200) {
    for (int s = 0; s < most && oneHandCombo(sim, hero) != combo; ++s) {
        sim.step();
    }
    return oneHandCombo(sim, hero) == combo;
}

void oneHandRunOut(Sim& sim, Entity pawn, int most = 300) {
    for (int s = 0; s < most && (!sim.melee().ready(pawn) || sim.melee().inOpening(pawn)); ++s) {
        sim.step();
    }
}

int oneHandProjectiles(Sim& sim) {
    return static_cast<int>(sim.things().registry().view<Projectile>().size());
}

const Shooter* oneHandShooter(Sim& sim, Entity pawn) {
    return sim.things().registry().try_get<Shooter>(pawn);
}

}  // namespace

TEST_CASE("One-handed strings: every one-handed weapon, shield or not, swings the one-handed moveset") {
    auto sim = oneHandSim(1);
    const SoulsMoveset* ms = oneHandSet(*sim, "OneHand");
    ONEHAND_REQUIRE(ms != nullptr);
    CHECK(ms->stringLength == 3);
    CHECK(ms->clips[static_cast<size_t>(SoulsAttack::Light)].size() == 6);
    CHECK(ms->noCharge);  // sneed 2026-12-09: the strong attack never hangs in the air
    CHECK(ms->heavyPace == doctest::Approx(1.0f));
    CHECK(ms->stringChainShare == doctest::Approx(1.0f));
    for (const std::string& name : ms->clips[static_cast<size_t>(SoulsAttack::Light)]) {
        const MotionClip* c = sim->combat().motion().clip(name);
        CHECK_MESSAGE(c != nullptr, name);
        if (c != nullptr) {
            CHECK_MESSAGE(c->hitSeconds > 0.0f, name);
            CHECK_MESSAGE(c->hitSeconds < c->seconds, name);
        }
    }
    const MotionClip* heavy = sim->combat().motion().clip("Motion_OneHand_HeavyDiagonal");
    ONEHAND_REQUIRE(heavy != nullptr);
    CHECK(heavy->hitSeconds > 0.0f);
    // A bit faster than the two-handers (sneed: "its a bit faster than the 2 hand").
    const SoulsMoveset* two = oneHandSet(*sim, "TwoHand");
    ONEHAND_REQUIRE(two != nullptr);
    CHECK(ms->speed * ms->lightSpeed > two->speed * two->lightSpeed * 1.05f);
    // The string's last blow hits half as hard again (sneed 2026-12-07); the two-handers' strings stay even.
    CHECK(ms->stringLastDamage == doctest::Approx(1.5f));
    CHECK(two->stringLastDamage == doctest::Approx(1.0f));
    float x = 20.5f;
    for (const char* weapon : {"Melee_Gladius", "Melee_Plasmasword", "Melee_Knife", "Melee_Club", "Melee_Mace", "Melee_Axe"}) {
        CAPTURE(weapon);
        const Entity pawn = oneHandPawn(*sim, x, 30.5f, weapon);
        x += 2.0f;
        CHECK(sim->melee().hasMoveset(pawn));
        CHECK(oneHandPress(*sim, pawn));
        CHECK(oneHandClip(*sim, pawn) == "Motion_OneHand_ComboA1");
    }
    // A shield on the other arm changes nothing.
    const Entity shielded = oneHandPawn(*sim, 40.5f, 30.5f, "Melee_Gladius");
    const Entity shield = sim->apparel().make(sim->defs().idOf("Things", "Apparel_ShieldMedium"), sim->defs().idOf("Things", "Steel"), -1,
                                              CellPos{40, 30, 0});
    std::string why;
    CHECK(sim->apparel().putOn(shielded, shield, why));
    CHECK(oneHandPress(*sim, shielded));
    CHECK(oneHandClip(*sim, shielded) == "Motion_OneHand_ComboA1");
}

TEST_CASE("One-handed strings: three blows chain, then the second string; each blow steps in") {
    for (const bool shield : {false, true}) {
        CAPTURE(shield);
        auto sim = oneHandSim(shield ? 3 : 2);
        const Entity hero = oneHandHero(*sim, 20.5f, 30.5f, "Melee_Gladius");
        if (shield) {
            const Entity item = sim->apparel().make(sim->defs().idOf("Things", "Apparel_ShieldMedium"), sim->defs().idOf("Things", "Steel"), -1,
                                                    CellPos{20, 30, 0});
            std::string why;
            CHECK(sim->apparel().putOn(hero, item, why));
        }
        const float x0 = sim->things().registry().get<Position>(hero).x;
        ONEHAND_REQUIRE(oneHandPress(*sim, hero));
        CHECK(oneHandCombo(*sim, hero) == 0);
        CHECK(oneHandClip(*sim, hero) == "Motion_OneHand_ComboA1");
        sim->step();
        ONEHAND_REQUIRE(oneHandPress(*sim, hero));
        ONEHAND_REQUIRE(oneHandUntil(*sim, hero, 1));
        CHECK(oneHandClip(*sim, hero) == "Motion_OneHand_ComboA2");
        // The second blow carries straight on from the first (one animation cut in thirds): no extra flow time.
        CHECK(sim->melee().stringBlends() == 0);
        sim->step();
        ONEHAND_REQUIRE(oneHandPress(*sim, hero));
        ONEHAND_REQUIRE(oneHandUntil(*sim, hero, 2));
        CHECK(oneHandClip(*sim, hero) == "Motion_OneHand_ComboA3");
        oneHandRunOut(*sim, hero);
        const float moved = sim->things().registry().get<Position>(hero).x - x0;
        CHECK(moved >= 1.8f);  // three steps in (0.9 m each by the hit), less what the walls of nothing take: none here
        CHECK(moved <= 4.0f);
        ONEHAND_REQUIRE(oneHandPress(*sim, hero));
        CHECK(oneHandCombo(*sim, hero) == 3);
        CHECK(oneHandClip(*sim, hero) == "Motion_OneHand_ComboB1");
        sim->step();
        ONEHAND_REQUIRE(oneHandPress(*sim, hero));
        ONEHAND_REQUIRE(oneHandUntil(*sim, hero, 4));
        CHECK(oneHandClip(*sim, hero) == "Motion_OneHand_ComboB2");
    }
}

TEST_CASE("One-handed strings: the strong attack is the diagonal slash, longer than a quick blow") {
    auto sim = oneHandSim(4);
    const Entity hero = oneHandHero(*sim, 20.5f, 30.5f, "Melee_Mace");
    // One quick blow alone.
    ONEHAND_REQUIRE(oneHandPress(*sim, hero));
    int light = 0;
    for (; light < 300 && !sim->melee().ready(hero); ++light) {
        sim->step();
    }
    oneHandRunOut(*sim, hero);
    sim->stepMany(200);
    const float x0 = sim->things().registry().get<Position>(hero).x;
    ONEHAND_REQUIRE(oneHandPress(*sim, hero, true));
    CHECK(oneHandClip(*sim, hero) == "Motion_Heavy_OneHand");
    int heavy = 0;
    for (; heavy < 400 && !sim->melee().ready(hero); ++heavy) {
        sim->step();
    }
    CHECK(heavy > light);
    CHECK(sim->things().registry().get<Position>(hero).x - x0 >= 0.9f);  // a strong attack steps in two
}

TEST_CASE("Pila: thrown overhand, the pila leaves at the release, the next is drawn off the back") {
    auto sim = oneHandSim(5);
    const Entity hero = oneHandHero(*sim, 20.5f, 30.5f, "Gun_Pila");
    const MotionClip* throwClip = sim->combat().motion().clip("Motion_Pila_Throw");
    const MotionClip* drawClip = sim->combat().motion().clip("Motion_Pila_Draw");
    ONEHAND_REQUIRE(throwClip != nullptr);
    ONEHAND_REQUIRE(drawClip != nullptr);
    std::string why;
    ONEHAND_REQUIRE(sim->combat().shoot(hero, kNoEntity, 35.5f, 30.5f, 1.0f, true, &why));
    // The wind-up: nothing leaves the hand until the clip's release.
    int windup = 0;
    for (; windup < 60 && oneHandProjectiles(*sim) == 0; ++windup) {
        sim->step();
        if (windup == 2) {
            CHECK(oneHandClip(*sim, hero) == "Motion_Pila_Throw");
            CHECK(oneHandShooter(*sim, hero)->throwStage == 1);
        }
    }
    CHECK(oneHandProjectiles(*sim) == 1);
    CHECK(windup >= static_cast<int>(throwClip->hitSeconds * 30.0f) - 3);
    CHECK(sim->combat().throws() == 1);
    // It flies slow and heavy: 18 m/s.
    for (const auto [e, p] : sim->things().registry().view<const Projectile>().each()) {
        (void)e;
        const float speed = std::sqrt(p.vx * p.vx + p.vy * p.vy + p.vz * p.vz) * 30.0f;
        CHECK(speed == doctest::Approx(18.0f).epsilon(0.05));
    }
    // No second throw while the hand is empty or drawing.
    CHECK_FALSE(sim->combat().shoot(hero, kNoEntity, 35.5f, 30.5f, 1.0f, true));
    // The follow-through, then the draw clip on the upper body, then ready again.
    bool drew = false;
    int steps = 0;
    for (; steps < 400; ++steps) {
        sim->step();
        if (oneHandClip(*sim, hero) == "Motion_Pila_Draw") {
            drew = true;
            const BodyMotion& bm = sim->things().registry().get<BodyMotion>(hero);
            CHECK(bm.upper);
            CHECK(bm.freeFeet);
        }
        if (drew && oneHandShooter(*sim, hero)->throwStage == 0 && sim->combat().shoot(hero, kNoEntity, 35.5f, 30.5f, 1.0f, true)) {
            break;
        }
    }
    CHECK(drew);
    CHECK(sim->combat().throwDraws() == 1);
    CHECK(steps < 400);
}

TEST_CASE("Pila: a fighter throws at its target after aiming, and a throw cut off in the wind-up leaves nothing") {
    auto sim = oneHandSim(6);
    const Entity thrower = oneHandPawn(*sim, 20.5f, 30.5f, "Gun_Pila");
    const Entity target = oneHandPawn(*sim, 30.5f, 30.5f, nullptr);
    sim->things().registry().remove<Mover>(target);
    std::string why;
    ONEHAND_REQUIRE(sim->combat().shoot(thrower, target, 0.0f, 0.0f, 0.0f, false, &why));
    bool sawThrow = false;
    for (int s = 0; s < 400 && oneHandProjectiles(*sim) == 0; ++s) {
        sim->step();
        sawThrow = sawThrow || oneHandClip(*sim, thrower) == "Motion_Pila_Throw";
    }
    CHECK(sawThrow);
    CHECK(oneHandProjectiles(*sim) == 1);

    // Another sim: stunned in the wind-up, the throw is off and the clip stops.
    auto sim2 = oneHandSim(7);
    const Entity hero = oneHandHero(*sim2, 20.5f, 30.5f, "Gun_Pila");
    ONEHAND_REQUIRE(sim2->combat().shoot(hero, kNoEntity, 35.5f, 30.5f, 1.0f, true, &why));
    sim2->stepMany(3);
    CHECK(oneHandShooter(*sim2, hero)->throwStage == 1);
    sim2->things().registry().emplace_or_replace<Stunned>(hero, Stunned{60});
    sim2->stepMany(30);
    CHECK(oneHandProjectiles(*sim2) == 0);
    CHECK(oneHandShooter(*sim2, hero)->throwStage == 0);
    CHECK(oneHandClip(*sim2, hero) != "Motion_Pila_Throw");
}
