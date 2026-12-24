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
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <utility>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// sneed 2026-12-08 (docs/design/souls-combat.md "Lunges by weapon kind" and "Dual wielding"): the thrust (wheel click)
// is a lunge picked by the weapon's kind: two-handed blunt weapons and polearms the hammer's leap, other
// two-handers the sword's, one-handed blunt weapons the club's, one-handed sharp ones the sword's; spears keep their
// impale. Two one-handed melee weapons can be dual wielded: a three-blow string that alternates hands and ends with both
// at once, and its own lunge whatever the two weapons. A shield is not a weapon: it keeps the one-handed moveset.

#define DUAL_REQUIRE(...)                                   \
    do {                                                    \
        const bool dualOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                 \
        CHECK(dualOk);                                      \
        if (!dualOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> dualDefs() {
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

std::unique_ptr<Sim> dualSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    auto sim = std::make_unique<Sim>(settings, dualDefs());
    sim->combat().setDualWieldAllowed(true);  // out of the game for now (sneed 2026-12-10); the code is kept and tested
    for (int x = 4; x < 62; ++x) {
        for (int y = 4; y < 62; ++y) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    return sim;
}

Entity dualPawn(Sim& sim, float x, float y, const char* weapon) {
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

Entity dualHero(Sim& sim, float x, float y, const char* weapon) {
    const Entity hero = dualPawn(sim, x, y, weapon);
    sim.things().registry().emplace<Colonist>(hero);
    sim.jobs().addWorker(hero);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    Posture& p = sim.things().registry().get<Posture>(hero);
    p.facingX = 1.0f;
    p.facingY = 0.0f;
    return hero;
}

bool dualRun(Sim& sim, Command command, std::string* why = nullptr) {
    const uint64_t id = sim.submit(std::move(command));
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            if (why != nullptr) {
                *why = e.message;
            }
            return false;
        }
    }
    return true;
}

// Puts a weapon of `def` in the pawn's bag (picked up off the ground at its feet).
Entity dualBag(Sim& sim, Entity pawn, const char* def) {
    const Position& at = sim.things().registry().get<Position>(pawn);
    const Entity item = sim.things().spawn(def, CellPos{static_cast<int>(at.x), static_cast<int>(at.y), 0});
    if (item == kNoEntity || !dualRun(sim, InventoryCommand{pawn, "Take", item, 0})) {
        return kNoEntity;
    }
    return item;
}

std::string dualClip(Sim& sim, Entity pawn) {
    const BodyMotion* bm = sim.things().registry().try_get<BodyMotion>(pawn);
    if (bm == nullptr || !bm->clip.valid()) {
        return "";
    }
    const MotionClip* c = sim.combat().motion().clip(bm->clip);
    return c != nullptr ? c->name : "";
}

int dualCombo(Sim& sim, Entity pawn) {
    const Melee* m = sim.things().registry().try_get<Melee>(pawn);
    return m != nullptr ? m->lightCombo : -1;
}

bool dualOffBlow(Sim& sim, Entity pawn) {
    const Melee* m = sim.things().registry().try_get<Melee>(pawn);
    return m != nullptr && m->offhandBlow;
}

bool dualPress(Sim& sim, Entity hero, Entity target = kNoEntity, bool thrust = false) {
    SoulsPress press;
    press.thrust = thrust;
    std::string why;
    const bool ok = sim.melee().soulsAttack(hero, target, true, press, &why);
    if (!ok) {
        MESSAGE(why);
    }
    return ok;
}

bool dualUntil(Sim& sim, Entity hero, int combo, int most = 200) {
    for (int s = 0; s < most && dualCombo(sim, hero) != combo; ++s) {
        sim.step();
    }
    return dualCombo(sim, hero) == combo;
}

}  // namespace

TEST_CASE("Lunges by weapon kind: each weapon's thrust plays the lunge of its kind") {
    auto sim = dualSim(1);
    const struct {
        const char* weapon;
        const char* clip;
    } expected[] = {
        {"Melee_Zeushammer", "Motion_Lunge_TwoHandBlunt"}, {"Melee_BreachAxe", "Motion_Lunge_TwoHandBlunt"},
        {"Melee_Longsword", "Motion_Lunge_TwoHandSharp"},  {"Melee_Monosword", "Motion_Lunge_TwoHandSharp"},
        {"Melee_Mace", "Motion_Lunge_OneHandBlunt"},       {"Melee_Club", "Motion_Lunge_OneHandBlunt"},
        {"Melee_Warhammer", "Motion_Lunge_OneHandBlunt"},  {"Melee_Gladius", "Motion_Lunge_OneHandSharp"},
        {"Melee_Knife", "Motion_Lunge_OneHandSharp"},      {"Melee_Axe", "Motion_Lunge_OneHandSharp"},
        {"Melee_Plasmasword", "Motion_Lunge_OneHandSharp"}, {"Melee_Spear", "Motion_SS_Riposte"},
        {"Melee_Ikwa", "Motion_SS_Riposte"},
    };
    float x = 6.5f;
    for (const auto& e : expected) {
        CAPTURE(e.weapon);
        const Entity pawn = dualPawn(*sim, x, 30.5f, e.weapon);
        x += 4.0f;
        CHECK(sim->melee().hasThrust(pawn));
        CHECK(dualPress(*sim, pawn, kNoEntity, true));
        CHECK(sim->melee().attackKind(pawn) == SoulsAttack::Thrust);
        CHECK(dualClip(*sim, pawn) == e.clip);
    }
    // The new clips are measured: a hit inside the clip, and the body carried forward into the blow.
    for (const char* name : {"Motion_Lunge_TwoHandBlunt", "Motion_Lunge_TwoHandSharp", "Motion_Lunge_OneHandBlunt",
                             "Motion_Lunge_OneHandSharp", "Motion_Lunge_DualWield", "Motion_Dual_Combo1", "Motion_Dual_Combo2",
                             "Motion_Dual_Combo3", "Motion_Hammer_SledgeSlam", "Motion_Heavy_OneHand", "Motion_Heavy_Dual",
                             "Motion_Heavy_TwoHand"}) {
        CAPTURE(name);
        const MotionClip* c = sim->combat().motion().clip(name);
        DUAL_REQUIRE(c != nullptr);
        CHECK(c->hitSeconds > 0.0f);
        CHECK(c->hitSeconds < c->seconds);
        CHECK(sim->combat().motion().forwardAt(c->def, c->hitSeconds) > 0.2f);
    }
}

TEST_CASE("Mocap strings: contiguous cuts meet on the same frame with a full root path") {
    auto sim = dualSim(9);
    for (const char* prefix : {"Motion_Dual_Combo", "Motion_OneHand_ComboA", "Motion_OneHand_ComboB", "Motion_TwoHand_ComboA"}) {
        const MotionClip* previous = nullptr;
        for (int i = 1; i <= 3; ++i) {
            const std::string name = prefix + std::to_string(i);
            CAPTURE(name);
            const MotionClip* clip = sim->combat().motion().clip(name);
            DUAL_REQUIRE(clip != nullptr);
            CHECK_FALSE(clip->anim.empty());
            CHECK(clip->hitSeconds > 0.0f);
            CHECK(clip->hitSeconds < clip->seconds);
            CHECK(static_cast<float>(clip->forward.size()) == doctest::Approx(clip->seconds * 30.0f + 1.0f));
            CHECK(clip->forward.size() == clip->right.size());
            if (previous != nullptr) {
                CHECK(previous->anim == clip->anim);
                CHECK(previous->from + previous->seconds == doctest::Approx(clip->from));
            }
            previous = clip;
        }
    }
}

TEST_CASE("Lunges by weapon kind: a thrust lunges in and lands its blow") {
    auto sim = dualSim(2);
    const Entity hero = dualHero(*sim, 20.5f, 30.5f, "Melee_Zeushammer");
    const Entity foe = dualPawn(*sim, 23.0f, 30.5f, nullptr);
    Posture& fp = sim->things().registry().get<Posture>(foe);
    fp.facingX = -1.0f;
    const float x0 = sim->things().registry().get<Position>(hero).x;
    DUAL_REQUIRE(dualPress(*sim, hero, foe, true));
    CHECK(sim->melee().attackKind(hero) == SoulsAttack::Thrust);
    CHECK(dualClip(*sim, hero) == "Motion_Lunge_TwoHandBlunt");
    int hits = 0;
    for (int s = 0; s < 120; ++s) {
        sim->step();
        for (const Event& e : sim->events()) {
            hits += e.type == EventType::MeleeHit && e.thing == hero && e.target == foe && e.hit == ProjectileHitKind::Pawn ? 1 : 0;
        }
    }
    CHECK(hits == 1);
    CHECK(sim->things().registry().get<Position>(hero).x - x0 > 0.8f);
}

TEST_CASE("Dual wielding: a second one-handed weapon goes in the off hand, and only one") {
    auto sim = dualSim(3);
    const Entity hero = dualHero(*sim, 20.5f, 30.5f, "Melee_Gladius");
    const Entity mace = dualBag(*sim, hero, "Melee_Mace");
    const Entity sword = dualBag(*sim, hero, "Melee_Longsword");
    DUAL_REQUIRE(mace != kNoEntity && sword != kNoEntity);
    std::string why;
    CHECK_FALSE(dualRun(*sim, InventoryCommand{hero, "OffHand", sword, 0}, &why));  // a two-hander can't
    CHECK(why.find("one-handed") != std::string::npos);
    CHECK(sim->combat().offhand(hero) == kNoEntity);
    CHECK(dualRun(*sim, InventoryCommand{hero, "OffHand", mace, 0}));
    CHECK(sim->combat().offhand(hero) == mace);
    CHECK(sim->melee().hasMoveset(hero));
    // The snapshot draws it in the left hand.
    Snapshot snap;
    sim->writeSnapshot(snap);
    bool seen = false;
    for (const ThingView& v : snap.things) {
        if (v.id == hero) {
            seen = true;
            CHECK(v.offhand == sim->defs().idOf("Things", "Melee_Mace"));
            CHECK(v.offhandItem == mace);
        }
    }
    CHECK(seen);
    // Stops: by order, or when the off-hand weapon leaves the bag.
    CHECK(dualRun(*sim, InventoryCommand{hero, "OffHandClear", kNoEntity, 0}));
    CHECK(sim->combat().offhand(hero) == kNoEntity);
    CHECK(dualRun(*sim, InventoryCommand{hero, "OffHand", mace, 0}));
    CHECK(dualRun(*sim, InventoryCommand{hero, "Drop", mace, 0}));
    CHECK(sim->combat().offhand(hero) == kNoEntity);
    CHECK(sim->things().registry().get<Gear>(hero).offhand == kNoEntity);
}

TEST_CASE("Dual wielding: a two-hander in the main hand ends it, and a shield is slung meanwhile") {
    auto sim = dualSim(4);
    const Entity hero = dualHero(*sim, 20.5f, 30.5f, "Melee_Gladius");
    const Entity shield = sim->apparel().make(sim->defs().idOf("Things", "Apparel_ShieldMedium"), sim->defs().idOf("Things", "Steel"), -1,
                                              CellPos{20, 30, 0});
    std::string why;
    DUAL_REQUIRE(sim->apparel().putOn(hero, shield, why));
    const ApparelStats& stats = sim->combat().apparelStats();
    CHECK(stats.activeShield(sim->things().registry(), hero) == shield);
    const Entity knife = dualBag(*sim, hero, "Melee_Knife");
    DUAL_REQUIRE(knife != kNoEntity);
    CHECK(dualRun(*sim, InventoryCommand{hero, "OffHand", knife, 0}));
    CHECK(stats.activeShield(sim->things().registry(), hero) == kNoEntity);  // on the back: the left hand holds the knife
    // A shield and one weapon: the one-handed moveset (a shield is not a weapon).
    CHECK(dualRun(*sim, InventoryCommand{hero, "OffHandClear", kNoEntity, 0}));
    CHECK(stats.activeShield(sim->things().registry(), hero) == shield);
    DUAL_REQUIRE(dualPress(*sim, hero));
    CHECK(dualClip(*sim, hero) == "Motion_OneHand_ComboA1");
    // A two-hander taken in hand: the off hand lets go.
    for (int s = 0; s < 300 && !sim->melee().ready(hero); ++s) {
        sim->step();
    }
    CHECK(dualRun(*sim, InventoryCommand{hero, "OffHand", knife, 0}));
    const Entity hammer = dualBag(*sim, hero, "Melee_Zeushammer");
    DUAL_REQUIRE(hammer != kNoEntity);
    CHECK(dualRun(*sim, InventoryCommand{hero, "Wear", hammer, 0}));
    sim->step();
    CHECK(sim->combat().offhand(hero) == kNoEntity);
    CHECK(sim->things().registry().get<Gear>(hero).offhand == kNoEntity);
}

TEST_CASE("Dual wielding: the string alternates hands and ends with both; the off-hand blow strikes with that weapon") {
    auto sim = dualSim(5);
    const Entity hero = dualHero(*sim, 20.5f, 30.5f, "Melee_Gladius");
    const Entity mace = dualBag(*sim, hero, "Melee_Mace");
    DUAL_REQUIRE(mace != kNoEntity);
    DUAL_REQUIRE(dualRun(*sim, InventoryCommand{hero, "OffHand", mace, 0}));
    const Entity foe = dualPawn(*sim, 21.9f, 30.5f, nullptr);
    sim->things().registry().get<Posture>(foe).facingX = -1.0f;
    const DefId maceDef = sim->defs().idOf("Things", "Melee_Mace");
    const DefId gladiusDef = sim->defs().idOf("Things", "Melee_Gladius");
    std::vector<DefId> struck;
    const auto run = [&](int steps) {
        for (int s = 0; s < steps; ++s) {
            sim->step();
            for (const Event& e : sim->events()) {
                if (e.type == EventType::MeleeHit && e.thing == hero) {
                    struck.push_back(e.def);
                }
            }
        }
    };
    const float x0 = sim->things().registry().get<Position>(hero).x;
    DUAL_REQUIRE(dualPress(*sim, hero, foe));
    CHECK(dualClip(*sim, hero) == "Motion_Dual_Combo1");
    CHECK_FALSE(dualOffBlow(*sim, hero));
    run(1);
    DUAL_REQUIRE(dualPress(*sim, hero, foe));
    for (int s = 0; s < 200 && dualCombo(*sim, hero) != 1; ++s) {
        run(1);
    }
    DUAL_REQUIRE(dualCombo(*sim, hero) == 1);
    CHECK(dualClip(*sim, hero) == "Motion_Dual_Combo2");
    CHECK(dualOffBlow(*sim, hero));
    // Each blow ends in the pose the next starts from: no extra flow time between them.
    CHECK(sim->melee().stringBlends() == 0);
    run(1);
    DUAL_REQUIRE(dualPress(*sim, hero, foe));
    for (int s = 0; s < 200 && dualCombo(*sim, hero) != 2; ++s) {
        run(1);
    }
    DUAL_REQUIRE(dualCombo(*sim, hero) == 2);
    CHECK(dualClip(*sim, hero) == "Motion_Dual_Combo3");
    CHECK_FALSE(dualOffBlow(*sim, hero));
    run(150);
    // Three blows: the sword, the mace (the left hand), the sword with both.
    DUAL_REQUIRE(struck.size() == 3);
    CHECK(struck[0] == gladiusDef);
    CHECK(struck[1] == maceDef);
    CHECK(struck[2] == gladiusDef);
    CHECK(sim->things().registry().get<Position>(hero).x > x0);  // it stepped in with the blows
}

TEST_CASE("Strong attacks: one hand, dual wield and two-handed blades play the mocap swipes, never held in the air") {
    // sneed 2026-12-09: a 0.3-0.4 s pull back, then a strong fast swipe and two steps forward; dual wield a clap.
    auto sim = dualSim(8);
    const Entity hero = dualHero(*sim, 20.5f, 30.5f, "Melee_Gladius");
    const Entity mace = dualBag(*sim, hero, "Melee_Mace");
    DUAL_REQUIRE(mace != kNoEntity);
    DUAL_REQUIRE(dualRun(*sim, InventoryCommand{hero, "OffHand", mace, 0}));
    sim->stepMany(30);
    const float x0 = sim->things().registry().get<Position>(hero).x;
    SoulsPress heavy;
    heavy.heavy = true;
    heavy.hold = true;  // the button still down: it swings anyway
    std::string why;
    DUAL_REQUIRE(sim->melee().soulsAttack(hero, kNoEntity, true, heavy, &why));
    CHECK(dualClip(*sim, hero) == "Motion_Heavy_Dual");
    int steps = 0;
    for (; steps < 300 && !sim->melee().ready(hero); ++steps) {
        sim->step();
    }
    const MotionClip* clip = sim->combat().motion().clip("Motion_Heavy_Dual");
    DUAL_REQUIRE(clip != nullptr);
    CHECK(static_cast<float>(steps) == doctest::Approx(clip->seconds * 30.0f).epsilon(0.15));  // its own pace, no hold
    CHECK(sim->things().registry().get<Position>(hero).x - x0 >= 0.9f);  // two steps in
    for (const char* key : {"OneHand", "DualWield", "TwoHand"}) {
        CAPTURE(key);
        for (const SoulsMoveset& ms : sim->melee().souls().movesets) {
            if (ms.key == key) {
                CHECK(ms.noCharge);
                CHECK(ms.heavyPace == doctest::Approx(1.0f));
                const MotionClip* h = sim->combat().motion().clip(ms.clips[static_cast<size_t>(SoulsAttack::Heavy)].at(0));
                DUAL_REQUIRE(h != nullptr);
                if (std::string(key) == "OneHand") {
                    // Motion capture since 2026-12-10: its own wind-up, the blow lands a little later.
                    CHECK(h->hitSeconds > 0.4f);
                    CHECK(h->hitSeconds < 0.7f);
                } else {
                    CHECK(h->hitSeconds == doctest::Approx(0.5f));  // a 0.35 s pull back, then the swipe lands
                }
            }
        }
    }
}

TEST_CASE("Dual wielding: its thrust is the dual-wield lunge whatever the two weapons") {
    auto sim = dualSim(6);
    float x = 10.5f;
    for (const auto& names : {std::pair<const char*, const char*>{"Melee_Gladius", "Melee_Mace"},
                                    std::pair<const char*, const char*>{"Melee_Club", "Melee_Knife"},
                                    std::pair<const char*, const char*>{"Melee_Warhammer", "Melee_Axe"}}) {
        const char* const mainName = names.first;
        const char* const offName = names.second;
        CAPTURE(mainName);
        const Entity hero = dualHero(*sim, x, 30.5f, mainName);
        x += 12.0f;
        const Entity item = dualBag(*sim, hero, offName);
        DUAL_REQUIRE(item != kNoEntity);
        DUAL_REQUIRE(dualRun(*sim, InventoryCommand{hero, "OffHand", item, 0}));
        DUAL_REQUIRE(dualPress(*sim, hero, kNoEntity, true));
        CHECK(sim->melee().attackKind(hero) == SoulsAttack::Thrust);
        CHECK(dualClip(*sim, hero) == "Motion_Lunge_DualWield");
    }
}

TEST_CASE("Dual wielding: the off-hand weapon and an off-hand blow under way come back from a save") {
    auto sim = dualSim(7);
    const Entity hero = dualHero(*sim, 20.5f, 30.5f, "Melee_Gladius");
    const Entity knife = dualBag(*sim, hero, "Melee_Knife");
    DUAL_REQUIRE(knife != kNoEntity);
    DUAL_REQUIRE(dualRun(*sim, InventoryCommand{hero, "OffHand", knife, 0}));
    DUAL_REQUIRE(dualPress(*sim, hero));
    sim->step();
    DUAL_REQUIRE(dualPress(*sim, hero));
    DUAL_REQUIRE(dualUntil(*sim, hero, 1));
    CHECK(dualOffBlow(*sim, hero));
    SaveLoadResult result = loadSim(saveSim(*sim), dualDefs());
    DUAL_REQUIRE(result.sim != nullptr);
    Sim* loaded = result.sim.get();
    loaded->combat().setDualWieldAllowed(true);
    CHECK(loaded->stateHash() == sim->stateHash());
    CHECK(loaded->combat().offhand(hero) == knife);
    CHECK(dualOffBlow(*loaded, hero));
    for (int s = 0; s < 60; ++s) {
        sim->step();
        loaded->step();
    }
    CHECK(sim->stateHash() == loaded->stateHash());
}

TEST_CASE("Dual wielding: picking up a second one-handed weapon puts it in the off hand") {
    // sneed 2026-12-10: "i cant even equip dual wield". F or E on a one-handed melee weapon while one is in the hands
    // wields it in the off hand instead of dropping the first; a third replaces the main hand's; a two-hander replaces.
    auto sim = dualSim(11);
    const Entity hero = dualHero(*sim, 20.5f, 30.5f, "Melee_Gladius");
    const Entity first = sim->things().registry().get<Gear>(hero).weapon;
    const Entity mace = sim->things().spawn("Melee_Mace", CellPos{20, 30, 0});
    DUAL_REQUIRE(first != kNoEntity && mace != kNoEntity);
    CHECK(dualRun(*sim, EquipCommand{hero, mace, true}));
    CHECK(sim->things().registry().get<Gear>(hero).weapon == first);
    CHECK(sim->combat().offhand(hero) == mace);
    // It stays: a few seconds of the colonist's own thinking don't put it away.
    for (int s = 0; s < 300; ++s) {
        sim->step();
    }
    CHECK(sim->combat().offhand(hero) == mace);
    // A third one-handed weapon with the off hand full: it goes in the main hand, the off hand keeps its own.
    const Entity club = sim->things().spawn("Melee_Club", CellPos{20, 30, 0});
    CHECK(dualRun(*sim, EquipCommand{hero, club, true}));
    CHECK(sim->things().registry().get<Gear>(hero).weapon == club);
    CHECK(sim->combat().offhand(hero) == mace);
    // Without the flag (a colonist's own choice, the old order) it replaces as before.
    auto plain = dualSim(12);
    const Entity other = dualHero(*plain, 20.5f, 30.5f, "Melee_Gladius");
    const Entity knife = plain->things().spawn("Melee_Knife", CellPos{20, 30, 0});
    CHECK(dualRun(*plain, EquipCommand{other, knife}));
    CHECK(plain->things().registry().get<Gear>(other).weapon == knife);
    CHECK(plain->combat().offhand(other) == kNoEntity);
    // A two-hander never goes in the off hand.
    const Entity sword = sim->things().spawn("Melee_Longsword", CellPos{20, 30, 0});
    CHECK(dualRun(*sim, EquipCommand{hero, sword, true}));
    CHECK(sim->things().registry().get<Gear>(hero).weapon == sword);
    CHECK(sim->combat().offhand(hero) == kNoEntity);
}

TEST_CASE("Dual wielding is out of the game for now: a second one-handed weapon can't go in the off hand") {
    // sneed 2026-12-10: "forget dual wielding for now we'll keep it out of the game (just shields for now)".
    auto sim = dualSim(11);
    sim->combat().setDualWieldAllowed(false);
    const Entity hero = dualHero(*sim, 20.5f, 30.5f, "Melee_Gladius");
    const Entity knife = dualBag(*sim, hero, "Melee_Knife");
    DUAL_REQUIRE(knife != kNoEntity);
    std::string why;
    CHECK_FALSE(sim->combat().setOffhand(hero, knife, why));
    CHECK(why.find("out of the game") != std::string::npos);
    CHECK(sim->combat().offhand(hero) == kNoEntity);
    SimSettings plain;
    plain.seed = 3;
    plain.mapSize = 32;
    plain.flatMap = true;
    const Sim fresh(plain, dualDefs());
    CHECK_FALSE(fresh.combat().dualWieldAllowed());
}
