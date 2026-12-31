#include "ColonySim/Clock.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define TAL_REQUIRE(...)                                   \
    do {                                                   \
        const bool talOk = static_cast<bool>(__VA_ARGS__); \
        INFO(#__VA_ARGS__);                                \
        CHECK(talOk);                                      \
        if (!talOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> talDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

Sim talSim() { return Sim(SimSettings{5, 48, 0, 0, true}, talDefs()); }

// A human; the protagonist if asked.
Entity talPawn(Sim& sim, CellPos cell, bool protagonist) {
    const Entity pawn = sim.things().spawn("Human", cell);
    Colonist& c = sim.things().registry().get_or_emplace<Colonist>(pawn);
    c.protagonist = protagonist;
    return pawn;
}

std::string talLastFailure(const Sim& sim) {
    std::string out;
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            out = e.message;
        }
    }
    return out;
}

}  // namespace

TEST_CASE("Talents: the defs load and XP turns into points") {
    Sim sim = talSim();
    const TalentSystem& talents = sim.talents();
    TAL_REQUIRE(talents.rules().present);
    CHECK(talents.talents().size() == 37);
    CHECK(talents.xpForPoints(0) == 0);
    CHECK(talents.xpForPoints(1) == 100);
    CHECK(talents.xpForPoints(2) == 200);  // sneed 2026-12-23: always 100 a level
    CHECK(talents.xpForPoints(99) == 9900);
    CHECK(talents.rules().maxPoints == 99);

    const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
    const Entity other = talPawn(sim, CellPos{12, 10, 0}, false);
    sim.submit(AddTalentXpCommand{hero, 99});
    sim.submit(AddTalentXpCommand{other, 50});
    sim.step();
    CHECK(sim.talents().pointsEarned(hero) == 0);
    CHECK(talLastFailure(sim) == "only the protagonist has talents");
    sim.submit(AddTalentXpCommand{hero, 1});
    sim.step();
    CHECK(sim.talents().pointsFree(hero) == 1);
    const bool sawPoint = std::any_of(sim.events().begin(), sim.events().end(), [&](const Event& e) {
        return e.type == EventType::TalentPoint && e.thing == hero && e.amount == doctest::Approx(1.0f);
    });
    CHECK(sawPoint);
    sim.submit(AddTalentXpCommand{hero, 100});
    sim.step();
    CHECK(sim.talents().pointsEarned(hero) == 2);
    CHECK(sim.talents().state(other) == nullptr);
}

TEST_CASE("Talents: every talent hangs in one of the four trees, under talents of its own tree") {
    Sim sim = talSim();
    const TalentSystem& talents = sim.talents();
    TAL_REQUIRE(talents.rules().trees.size() == 4);
    CHECK(talents.rules().trees[0].name == "Cybernetics");
    CHECK(talents.rules().trees[1].name == "Biology");
    CHECK(talents.rules().trees[2].name == "Psy");
    CHECK(talents.rules().trees[3].name == "Engineering");
    for (const TalentRules::Tree& tree : talents.rules().trees) {
        CHECK(!tree.label.empty());
        CHECK(!tree.description.empty());
        CHECK(std::any_of(talents.talents().begin(), talents.talents().end(), [&](const TalentDef& t) { return t.tree == tree.name; }));
    }
    // Only stats a system asks for.
    const std::vector<std::string> known = {"aimSpread", "swapTime", "damageTaken", "moveSpeed", "meleeDamage", "healSpeed", "fireCooldown",
                                               "rangedDamage", "recoil", "blastDamage", "staminaRegen", "openingShot", "moveCooldown",
                                               "workSpeed", "carryCapacity", "jumpHeight", "fallSafe", "badEffects", "poise", "darkVision", "magazine", "armorPiercing"};
    const auto isKnown = [&](const std::string& stat) { return std::find(known.begin(), known.end(), stat) != known.end(); };
    for (const TalentRules::Tree& tree : talents.rules().trees) {
        CAPTURE(tree.name);
        CHECK(std::count_if(talents.talents().begin(), talents.talents().end(), [&](const TalentDef& t) { return t.tree == tree.name && t.isMove && !t.move.toggle; }) == 1);
    }
    for (const TalentDef& t : talents.talents()) {
        CAPTURE(t.defName);
        CHECK(std::any_of(talents.rules().trees.begin(), talents.rules().trees.end(), [&](const TalentRules::Tree& tree) { return tree.name == t.tree; }));
        if (t.move.toggle) {
            CHECK(t.stats.empty());
            CHECK(t.move.drain > 0.0);
            CHECK(t.move.worldSpeed < 1.0);
            CHECK(sim.defs().find("SoundCues", sim.defs().get(t.def).text("toggle.sound")) != nullptr);
        } else if (t.isMove) {
            CHECK(TalentMove::at(t.move.cooldown, 1) > TalentMove::at(t.move.seconds, 1));
            CHECK(std::all_of(t.move.stats.begin(), t.move.stats.end(), [&](const auto& stat) { return isKnown(stat.first); }));
            CHECK(sim.defs().find("SoundCues", sim.defs().get(t.def).text("move.sound")) != nullptr);
        } else {
            CHECK(!t.stats.empty());
            for (const auto& stat : t.stats) {
                CAPTURE(stat.first);
                CHECK(isKnown(stat.first));
                CHECK(stat.second != 0.0);
            }
        }
        for (const auto& need : t.needs) {
            const TalentDef* up = talents.find(need.first);
            TAL_REQUIRE(up != nullptr);
            CHECK(up->tree == t.tree);
            CHECK(need.second <= up->maxRank);
        }
    }
}

TEST_CASE("Talents: spending points follows cost, requirements and top rank") {
    Sim sim = talSim();
    const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
    sim.submit(SpendTalentPointCommand{hero, "SteadyAim"});
    sim.step();
    CHECK(talLastFailure(sim).find("not enough") != std::string::npos);

    // 100 XP a point: 500 is five.
    sim.submit(AddTalentXpCommand{hero, 500});
    sim.submit(SpendTalentPointCommand{hero, "NoSuchTalent"});
    sim.step();
    CHECK(talLastFailure(sim) == "no talent 'NoSuchTalent'");
    CHECK(sim.talents().pointsFree(hero) == 5);

    sim.submit(SpendTalentPointCommand{hero, "DeadEye"});
    sim.step();
    CHECK(talLastFailure(sim).find("needs SteadyAim") != std::string::npos);
    for (int i = 0; i < 3; ++i) {
        sim.submit(SpendTalentPointCommand{hero, "SteadyAim"});
    }
    sim.step();
    CHECK(talLastFailure(sim).empty());
    CHECK(sim.talents().rank(hero, "SteadyAim") == 3);
    CHECK(sim.talents().pointsFree(hero) == 2);
    sim.submit(SpendTalentPointCommand{hero, "DeadEye"});  // costs 2
    sim.step();
    CHECK(sim.talents().rank(hero, "DeadEye") == 1);
    CHECK(sim.talents().pointsFree(hero) == 0);
    sim.submit(SpendTalentPointCommand{hero, "HotLoads"});
    sim.step();
    CHECK(talLastFailure(sim).find("not enough") != std::string::npos);

    // The top rank is a limit.
    sim.submit(AddTalentXpCommand{hero, 100000});
    sim.stepMany(1);
    for (int i = 0; i < 3; ++i) {
        sim.submit(SpendTalentPointCommand{hero, "SteadyAim"});
    }
    sim.step();
    CHECK(sim.talents().rank(hero, "SteadyAim") == 5);
    CHECK(talLastFailure(sim).find("top rank") != std::string::npos);
}

TEST_CASE("Talents: ranks change the stats the systems ask for") {
    Sim sim = talSim();
    const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
    const Entity other = talPawn(sim, CellPos{12, 10, 0}, false);
    CHECK(sim.talents().statFactor(hero, "aimSpread") == doctest::Approx(1.0));
    const float melee = sim.combat().traitMeleeDamage(hero);

    sim.submit(AddTalentXpCommand{hero, 100000});
    sim.step();
    for (const char* name : {"SteadyAim", "SteadyAim", "HeavyHands", "HeavyHands", "HotLoads", "RecoilBrace", "RecoilBrace", "ShapedCharges", "FastHealing"}) {
        sim.submit(SpendTalentPointCommand{hero, name});
    }
    sim.step();
    CHECK(talLastFailure(sim).empty());
    CHECK(sim.talents().statFactor(hero, "aimSpread") == doctest::Approx(0.88));
    CHECK(sim.talents().statFactor(hero, "rangedDamage") == doctest::Approx(1.04));
    CHECK(sim.talents().statFactor(hero, "recoil") == doctest::Approx(0.84));
    CHECK(sim.talents().statFactor(hero, "blastDamage") == doctest::Approx(1.10));
    CHECK(sim.talents().statFactor(hero, "healSpeed") == doctest::Approx(1.20));
    CHECK(sim.combat().traitMeleeDamage(hero) == doctest::Approx(melee * 1.16f));
    // Everyone else is unchanged.
    CHECK(sim.talents().statFactor(other, "aimSpread") == doctest::Approx(1.0));
    CHECK(sim.talents().statFactor(other, "damageTaken") == doctest::Approx(1.0));
}

TEST_CASE("Talents: hits hurt her less and her zones heal faster") {
    // The same punch and the same wait, once without talents and once with.
    struct Outcome {
        float hurt = 0.0f;
        float healed = 0.0f;
    };
    const auto run = [](bool talented) {
        Sim sim = talSim();
        const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
        sim.submit(AddTalentXpCommand{hero, 100000});
        sim.step();
        if (talented) {
            for (const char* name : {"Foresight", "Foresight", "Foresight", "Foresight", "Foresight", "HeavyHands", "HeavyHands", "FastHealing", "FastHealing", "FastHealing", "FastHealing", "FastHealing"}) {
                sim.submit(SpendTalentPointCommand{hero, name});
            }
            sim.step();
        }
        const DefId blunt = sim.defs().idOf("DamageTypes", "Blunt");
        const int torso = sim.combat().hitboxPart(hero, "torso");
        CHECK(torso >= 0);
        CHECK(sim.health().applyHit(hero, blunt, 10.0f, torso));
        const auto severity = [&] {
            float sum = 0.0f;
            for (const Injury& injury : sim.things().registry().get<Health>(hero).injuries) {
                sum += injury.severity;
            }
            return sum;
        };
        Outcome out;
        out.hurt = severity();
        sim.stepMany(30 * 60);  // a real minute
        out.healed = (out.hurt - severity()) / out.hurt;
        return out;
    };
    const Outcome plain = run(false);
    const Outcome talented = run(true);
    CHECK(plain.hurt > 0.0f);
    CHECK(talented.hurt == doctest::Approx(plain.hurt * 0.85f).epsilon(0.02));
    CHECK(plain.healed > 0.0f);
    CHECK(talented.healed > plain.healed * 1.5f);
}

TEST_CASE("Talents: finished jobs give no XP for now") {
    Sim sim = talSim();
    const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
    const Entity other = talPawn(sim, CellPos{12, 10, 0}, false);
    // Fake the job ending the way the job system reports it.
    std::vector<Event> events;
    for (const Entity pawn : {hero, other}) {
        Event e;
        e.type = EventType::JobEnded;
        e.thing = pawn;
        e.job = JobType::BuildFrame;
        e.message = "done";
        events.push_back(e);
    }
    Event failed = events[0];
    failed.message = "failed: nothing to do";
    events.push_back(failed);
    std::vector<Event> out;
    sim.talents().awardJobXp(events, 0, out);
    // sneed 2026-12-23: quests give XP for now, work gives none (TalentRules.json jobXp is empty, there for later).
    CHECK(sim.talents().state(hero) == nullptr);
    CHECK(sim.talents().state(other) == nullptr);
}

TEST_CASE("Talents: shots and melee hits give no XP for now, swap and move talents work") {
    Sim sim = talSim();
    const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
    const Entity other = talPawn(sim, CellPos{12, 10, 0}, false);
    std::vector<Event> events;
    for (const Entity pawn : {hero, other}) {
        Event shot;
        shot.type = EventType::ShotFired;
        shot.thing = pawn;
        events.push_back(shot);
        Event swing;
        swing.type = EventType::MeleeHit;
        swing.thing = pawn;
        swing.hit = ProjectileHitKind::Pawn;
        events.push_back(swing);
        Event miss = swing;
        miss.hit = ProjectileHitKind::None;
        events.push_back(miss);
    }
    std::vector<Event> out;
    sim.talents().awardJobXp(events, 0, out);
    CHECK(sim.talents().state(hero) == nullptr);
    CHECK(sim.talents().state(other) == nullptr);

    sim.submit(AddTalentXpCommand{hero, 100000});
    sim.step();
    for (const char* name : {"QuickHands", "FleetFoot", "FleetFoot"}) {
        sim.submit(SpendTalentPointCommand{hero, name});
    }
    sim.step();
    CHECK(talLastFailure(sim).empty());
    CHECK(sim.talents().statFactor(hero, "swapTime") == doctest::Approx(0.90));
    CHECK(sim.talents().statFactor(hero, "moveSpeed") == doctest::Approx(1.04));
    CHECK(sim.talents().statFactor(other, "moveSpeed") == doctest::Approx(1.0));
}

TEST_CASE("Talents: the state saves, loads and replays the same") {
    Sim sim = talSim();
    const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
    sim.submit(AddTalentXpCommand{hero, 400});
    sim.step();
    sim.submit(SpendTalentPointCommand{hero, "SteadyAim"});
    sim.submit(SpendTalentPointCommand{hero, "HotLoads"});
    sim.stepMany(10);
    CHECK(sim.talents().rank(hero, "SteadyAim") == 1);

    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, talDefs());
    if (!loaded.error.empty()) MESSAGE(loaded.error);
    TAL_REQUIRE(loaded.error.empty());
    TAL_REQUIRE(loaded.sim != nullptr);
    Sim& copy = *loaded.sim;
    CHECK(copy.stateHash() == sim.stateHash());
    CHECK(copy.talents().state(hero)->xp == 400);
    CHECK(copy.talents().rank(hero, "HotLoads") == 1);
    CHECK(saveSim(copy) == bytes);
    CHECK(saveToJson(sim).find("\"talents\"") != std::string::npos);

    // The commands go through a replay file.
    const Replay recorded = recordReplay(sim);
    Replay reread;
    std::string error;
    TAL_REQUIRE(readReplay(writeReplay(recorded), reread, error));
    CHECK(writeReplay(reread) == writeReplay(recorded));

    // The snapshot has the protagonist's progress.
    Snapshot snapshot;
    sim.writeSnapshot(snapshot);
    TAL_REQUIRE(snapshot.talents.size() == 1);
    CHECK(snapshot.talents[0].xp == 400);
    CHECK(snapshot.talents[0].pointsFree == 2);  // four points earned, two spent
    CHECK(snapshot.talents[0].xpForNextPoint == 500);
    CHECK(snapshot.talents[0].ranks.size() == 2);
    CHECK(snapshot.talents[0].level == 5);  // level 1 plus four points
    CHECK(snapshot.talents[0].traitPoints == 4);
    CHECK(snapshot.talents[0].hpFactor == doctest::Approx(1.08f));
    CHECK(snapshot.talents[0].chargedJump == doctest::Approx(1.0f));
    CHECK(!snapshot.talents[0].darkVision);
    CHECK(snapshot.talents[0].maxLevel == sim.talents().rules().maxPoints + 1);
    CHECK(snapshot.talents[0].xpForThisLevel == sim.talents().xpForPoints(4));
}

namespace {

// A protagonist with plenty of points, spent on these.
Entity talHero(Sim& sim, CellPos cell, std::initializer_list<const char*> bought) {
    const Entity hero = talPawn(sim, cell, true);
    sim.talents().setStoryGate([](const std::string&) { return true; });
    sim.submit(AddTalentXpCommand{hero, 100000});
    sim.step();
    for (const char* name : bought) {
        sim.submit(SpendTalentPointCommand{hero, name});
    }
    sim.step();
    CHECK(talLastFailure(sim) == "");
    return hero;
}

Entity talEnemy(Sim& sim, const char* def, CellPos cell) {
    const Entity e = sim.things().spawn(def, cell);
    sim.things().registry().emplace_or_replace<Faction>(e, Faction{static_cast<FactionId>(2)});
    return e;
}

bool talSaw(const Sim& sim, EventType type) {
    return std::any_of(sim.events().begin(), sim.events().end(), [&](const Event& e) { return e.type == type; });
}

}  // namespace

TEST_CASE("Talents: a move needs ranks in its tree, works for its time and comes back") {
    Sim sim = talSim();
    const Entity hero = talHero(sim, CellPos{10, 10, 0}, {"SteadyAim", "SteadyAim", "HotLoads", "HotLoads", "HotLoads"});
    sim.submit(SpendTalentPointCommand{hero, "Overclock"});
    sim.step();
    CHECK(talLastFailure(sim).find("3 ranks in its tree") != std::string::npos);
    sim.submit(UseTalentMoveCommand{hero, "Overclock"});
    sim.step();
    CHECK(talLastFailure(sim) == "you haven't learned overclock");
    sim.submit(UseTalentMoveCommand{hero, "SteadyAim"});
    sim.step();
    CHECK(talLastFailure(sim).find("no talent move") != std::string::npos);

    sim.submit(SpendTalentPointCommand{hero, "SteadyAim"});
    sim.submit(SpendTalentPointCommand{hero, "Overclock"});
    sim.step();
    CHECK(sim.talents().rank(hero, "Overclock") == 1);
    CHECK(sim.talents().statFactor(hero, "fireCooldown") == doctest::Approx(1.0));

    sim.submit(UseTalentMoveCommand{hero, "Overclock"});
    sim.step();
    CHECK(talSaw(sim, EventType::TalentMoveUsed));
    CHECK(sim.talents().statFactor(hero, "fireCooldown") == doctest::Approx(0.75));
    CHECK(sim.talents().statFactor(hero, "aimSpread") == doctest::Approx(1.0 - 0.18 - 0.30));
    Snapshot snapshot;
    sim.writeSnapshot(snapshot);
    TAL_REQUIRE(snapshot.talents.size() == 1 && snapshot.talents[0].moves.size() == 1);
    CHECK(snapshot.talents[0].moves[0].activeFor == doctest::Approx(8.0f));
    CHECK(snapshot.talents[0].moves[0].activeLeft == doctest::Approx(8.0f).epsilon(0.01));
    CHECK(snapshot.talents[0].moves[0].cooldownFor == doctest::Approx(60.0f));

    sim.submit(UseTalentMoveCommand{hero, "Overclock"});
    sim.step();
    CHECK(talLastFailure(sim) == "overclock isn't ready yet");
    sim.stepMany(8 * 30);
    CHECK(sim.talents().statFactor(hero, "fireCooldown") == doctest::Approx(1.0));
    sim.stepMany(52 * 30);
    CHECK(sim.talents().state(hero)->moves.empty());
    sim.submit(UseTalentMoveCommand{hero, "Overclock"});
    sim.step();
    CHECK(talLastFailure(sim).empty());
}

namespace {

// A protagonist with focus and a gun in hand.
Entity talFocused(Sim& sim) {
    const Entity hero = talHero(sim, CellPos{10, 10, 0}, {"FocusedAim"});
    const Entity gun = sim.things().spawn("Gun_AssaultRifle", CellPos{10, 10, 0});
    std::string error;
    CHECK(sim.combat().equip(hero, gun, &error));
    CHECK(error == "");
    return hero;
}

TalentMoveView talFocusView(const Sim& sim) {
    Snapshot snapshot;
    sim.writeSnapshot(snapshot);
    if (snapshot.talents.empty() || snapshot.talents[0].moves.empty()) {
        CHECK(false);
        return {};
    }
    return snapshot.talents[0].moves[0];
}

AbilityCommand talEnd(Entity hero) {
    AbilityCommand c;
    c.action = AbilityAction::EndMove;
    c.pawn = hero;
    c.key = "FocusedAim";
    return c;
}

}  // namespace

TEST_CASE("Talents: focus lasts four of the player's seconds and fills again in thirty") {
    Sim sim = talSim();
    const Entity hero = talFocused(sim);
    TalentMoveView view = talFocusView(sim);
    CHECK(view.toggle);
    CHECK(!view.on);
    CHECK(view.charge == doctest::Approx(1.0f));
    CHECK(view.worldSpeed == doctest::Approx(0.2f));
    CHECK(view.activeFor == doctest::Approx(4.0f));

    sim.submit(UseTalentMoveCommand{hero, "FocusedAim"});
    sim.step();
    CHECK(talLastFailure(sim).empty());
    CHECK(talSaw(sim, EventType::TalentMoveUsed));
    // The world goes at a fifth: a second of the player's is 6 steps, and a quarter of the charge.
    sim.stepMany(5);
    view = talFocusView(sim);
    CHECK(view.on);
    CHECK(view.charge == doctest::Approx(0.75f).epsilon(0.001));
    CHECK(view.activeLeft == doctest::Approx(3.0f).epsilon(0.001));
    sim.stepMany(17);
    CHECK(talFocusView(sim).on);
    sim.step();  // the 24th
    view = talFocusView(sim);
    CHECK(!view.on);
    CHECK(view.charge == doctest::Approx(0.0f));

    // Empty it can't start; there is no other wait.
    sim.submit(UseTalentMoveCommand{hero, "FocusedAim"});
    sim.step();
    CHECK(talLastFailure(sim) == "steady hand is used up");
    sim.stepMany(15 * 30 - 1);
    CHECK(talFocusView(sim).charge == doctest::Approx(0.5f).epsilon(0.01));
    sim.submit(UseTalentMoveCommand{hero, "FocusedAim"});
    sim.step();
    CHECK(talLastFailure(sim).empty());
    CHECK(talFocusView(sim).on);
    sim.submit(talEnd(hero));
    sim.stepMany(17 * 30);  // (a little went while it was on)
    CHECK(sim.talents().state(hero)->moves.empty());  // full
    CHECK(talFocusView(sim).charge == doctest::Approx(1.0f));
}

TEST_CASE("Talents: focus is switched off, and ends without a gun or on her back") {
    Sim sim = talSim();
    const Entity hero = talFocused(sim);
    sim.submit(talEnd(hero));  // it isn't on: nothing wrong
    sim.step();
    CHECK(talLastFailure(sim).empty());
    sim.submit(UseTalentMoveCommand{hero, "FocusedAim"});
    sim.stepMany(3);
    sim.submit(talEnd(hero));
    sim.step();
    TalentMoveView view = talFocusView(sim);
    CHECK(!view.on);
    CHECK(view.charge > 0.8f);

    // Its charge doesn't come back for a second press while it is on.
    sim.submit(UseTalentMoveCommand{hero, "FocusedAim"});
    sim.stepMany(6);
    const float charge = talFocusView(sim).charge;
    sim.submit(UseTalentMoveCommand{hero, "FocusedAim"});
    sim.step();
    CHECK(talFocusView(sim).on);
    CHECK(talFocusView(sim).charge < charge);

    sim.things().registry().get<Gear>(hero).weapon = kNoEntity;
    sim.step();
    CHECK(!talFocusView(sim).on);
    sim.submit(UseTalentMoveCommand{hero, "FocusedAim"});
    sim.step();
    CHECK(talLastFailure(sim) == "steady hand needs a gun or a bow in your hands");
}

TEST_CASE("Talents: focus half used saves, loads and replays the same") {
    Sim sim = talSim();
    const Entity hero = talFocused(sim);
    sim.submit(UseTalentMoveCommand{hero, "FocusedAim"});
    sim.stepMany(10);
    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, talDefs());
    TAL_REQUIRE(loaded.sim != nullptr);
    Sim& copy = *loaded.sim;
    CHECK(copy.stateHash() == sim.stateHash());
    CHECK(saveSim(copy) == bytes);
    CHECK(talFocusView(copy).on);
    sim.submit(talEnd(hero));
    copy.submit(talEnd(hero));
    sim.stepMany(100);
    copy.stepMany(100);
    CHECK(copy.stateHash() == sim.stateHash());

    const Replay recorded = recordReplay(sim);
    Replay reread;
    std::string error;
    TAL_REQUIRE(readReplay(writeReplay(recorded), reread, error));
    CHECK(writeReplay(reread) == writeReplay(recorded));
}

TEST_CASE("Talents: some count only after a kill, standing still or badly hurt") {
    Sim sim = talSim();
    const Entity hero = talHero(sim, CellPos{10, 10, 0}, {"SteadyAim", "SteadyAim", "SteadyAim", "DeadEye", "HotStreak", "HotStreak",
                                                         "Focus", "Focus", "Focus", "SlowedTime"});
    const auto factor = [&](const char* stat) { return sim.talents().statFactor(hero, stat); };
    // Standing still for a second.
    sim.stepMany(40);
    CHECK(factor("rangedDamage") == doctest::Approx(1.15));
    sim.things().registry().get<Position>(hero).x += 0.2f;
    sim.step();
    CHECK(factor("rangedDamage") == doctest::Approx(1.0));

    // After killing an enemy, for six seconds.
    CHECK(factor("fireCooldown") == doctest::Approx(1.0));
    sim.talents().noteKill(hero);
    CHECK(factor("fireCooldown") == doctest::Approx(0.8));
    sim.stepMany(6 * 30);
    CHECK(factor("fireCooldown") == doctest::Approx(1.0));

    // Badly hurt: her worst zone under half.
    CHECK(factor("damageTaken") == doctest::Approx(1.0));
    const DefId blunt = sim.defs().idOf("DamageTypes", "Blunt");
    const int leg = sim.combat().hitboxPart(hero, "left leg");
    const int torso = sim.combat().hitboxPart(hero, "torso");
    const int part = leg >= 0 ? leg : torso;
    const Health& health = sim.things().registry().get<Health>(hero);
    for (int i = 0; i < 100 && *std::min_element(health.zones.begin(), health.zones.end()) >= 0.5f; ++i) {
        sim.health().applyHit(hero, blunt, 2.0f, part);
    }
    sim.step();
    CHECK(!health.dead);
    CHECK(factor("damageTaken") == doctest::Approx(0.9));
}

TEST_CASE("Talents: killing an enemy starts the streak, through the kill feed") {
    Sim sim = talSim();
    const Entity hero = talHero(sim, CellPos{10, 10, 0}, {"SteadyAim", "SteadyAim", "SteadyAim", "DeadEye", "HotStreak"});
    const Entity foe = talEnemy(sim, "Human", CellPos{12, 10, 0});
    sim.combat().noteHurt(foe, hero);
    sim.submit(DamagePawnCommand{foe, "Bullet", 500.0f, 0});
    sim.step();
    CHECK(talSaw(sim, EventType::PawnDied));
    CHECK(sim.talents().statFactor(hero, "fireCooldown") == doctest::Approx(0.9));
}

TEST_CASE("Talents: the adrenal surge mends wounds, the field barrier swallows hits") {
    Sim sim = talSim();
    const Entity hero = talHero(sim, CellPos{10, 10, 0}, {"FleetFoot", "FleetFoot", "FleetFoot", "AdrenalSurge",
                                                         "HotLoads", "HotLoads", "HotLoads", "FieldBarrier"});
    const DefId blunt = sim.defs().idOf("DamageTypes", "Blunt");
    const int torso = sim.combat().hitboxPart(hero, "torso");
    const auto hurt = [&] {
        float sum = 0.0f;
        for (const Injury& injury : sim.things().registry().get<Health>(hero).injuries) sum += injury.severity;
        return sum;
    };
    CHECK(sim.health().applyHit(hero, blunt, 12.0f, torso));
    const float before = hurt();
    sim.submit(UseTalentMoveCommand{hero, "AdrenalSurge"});
    sim.step();
    CHECK(hurt() == doctest::Approx(before * 0.75f).epsilon(0.02));
    CHECK(sim.talents().statFactor(hero, "meleeDamage") == doctest::Approx(1.2));

    sim.submit(UseTalentMoveCommand{hero, "FieldBarrier"});
    sim.step();
    CHECK(sim.talents().barrierFull(hero) == doctest::Approx(60.0f));
    const float then = hurt();
    CHECK(!sim.health().applyHit(hero, blunt, 40.0f, torso));
    CHECK(hurt() == doctest::Approx(then));
    CHECK(sim.health().applyHit(hero, blunt, 25.0f, torso));  // 20 left to swallow
    CHECK(hurt() == doctest::Approx(then + 5.0f).epsilon(0.05));
    CHECK(sim.talents().barrierFull(hero) == doctest::Approx(0.0f));
}

TEST_CASE("Talents: the barrier ends with its time") {
    Sim sim = talSim();
    const Entity hero = talHero(sim, CellPos{10, 10, 0}, {"HotLoads", "HotLoads", "HotLoads", "FieldBarrier"});
    sim.submit(UseTalentMoveCommand{hero, "FieldBarrier"});
    sim.stepMany(9 * 30);
    CHECK(sim.talents().state(hero)->barrier == doctest::Approx(60.0f));
    sim.stepMany(2 * 30);
    CHECK(sim.talents().state(hero)->barrier == doctest::Approx(0.0f));
}

TEST_CASE("Talents: the force wave throws down enemies in reach and in sight, and nobody else") {
    Sim sim = talSim();
    const Entity hero = talHero(sim, CellPos{20, 20, 0}, {"Focus", "Focus", "Focus", "ForceWave"});
    const Entity nearFoe = talEnemy(sim, "Human", CellPos{23, 20, 0});
    const Entity farFoe = talEnemy(sim, "Human", CellPos{29, 20, 0});
    const Entity hidden = talEnemy(sim, "Human", CellPos{20, 23, 0});
    for (int x = 17; x <= 23; ++x) {
        sim.things().spawn("Wall", CellPos{x, 22, 0});
    }
    const Entity friendly = talPawn(sim, CellPos{20, 18, 0}, false);
    sim.submit(UseTalentMoveCommand{hero, "ForceWave"});
    sim.step();
    CHECK(talLastFailure(sim).empty());
    CHECK(sim.combat().knockedDownFor(nearFoe) > 0);
    CHECK(sim.combat().knockedDownFor(farFoe) == 0);
    CHECK(sim.combat().knockedDownFor(hidden) == 0);
    CHECK(sim.combat().knockedDownFor(friendly) == 0);
    CHECK(sim.combat().knockedDownFor(hero) == 0);
}

TEST_CASE("Talents: the force wave stuns a machine that can't be thrown down") {
    Sim sim = talSim();
    const Entity hero = talHero(sim, CellPos{20, 20, 0}, {"Focus", "Focus", "Focus", "ForceWave"});
    const Entity machine = talEnemy(sim, "Mech_Centipede", CellPos{23, 20, 0});
    TAL_REQUIRE(machine != kNoEntity);
    sim.submit(UseTalentMoveCommand{hero, "ForceWave"});
    sim.step();
    CHECK(((sim.things().registry().all_of<Stunned>(machine)) || sim.combat().knockedDownFor(machine) > 0));
}

TEST_CASE("Talents: clear mind brings moves back sooner, quick hands swap weapons sooner") {
    Sim sim = talSim();
    const Entity hero = talHero(sim, CellPos{10, 10, 0}, {"Focus", "Focus", "Focus", "SlowedTime", "ClearMind", "ClearMind", "ForceWave",
                                                         "QuickHands", "QuickHands", "QuickHands", "QuickHands", "QuickHands"});
    sim.submit(UseTalentMoveCommand{hero, "ForceWave"});
    sim.step();
    CHECK(sim.talents().state(hero)->moves.at("ForceWave").cooldownFrom == 45 * 30 * 8 / 10);

    const auto swapSteps = [&](Entity pawn) {
        CHECK(sim.combat().carryWeapon(pawn, sim.things().make(sim.defs().idOf("Things", "Gun_Revolver"))));
        CHECK(sim.combat().carryWeapon(pawn, sim.things().make(sim.defs().idOf("Things", "Gun_AssaultRifle"))));
        std::string why;
        CHECK(sim.combat().switchWeapon(pawn, WeaponSlot::Primary, &why));
        CHECK(why == "");
        return sim.combat().switchStepsLeft(pawn);
    };
    const Entity other = talPawn(sim, CellPos{14, 10, 0}, false);
    const int plain = swapSteps(other);
    const int quick = swapSteps(hero);
    CHECK(plain > 0);
    CHECK(static_cast<double>(quick) == doctest::Approx(plain * 0.5).epsilon(0.1));
}

TEST_CASE("Talents: a game saved in the middle of moves goes on the same") {
    Sim sim = talSim();
    const Entity hero = talHero(sim, CellPos{10, 10, 0}, {"HotLoads", "HotLoads", "HotLoads", "FieldBarrier", "SteadyAim", "SteadyAim", "SteadyAim", "Overclock"});
    sim.submit(UseTalentMoveCommand{hero, "FieldBarrier"});
    sim.submit(UseTalentMoveCommand{hero, "Overclock"});
    sim.stepMany(30);
    sim.talents().noteKill(hero);
    sim.health().applyHit(hero, sim.defs().idOf("DamageTypes", "Blunt"), 10.0f, sim.combat().hitboxPart(hero, "torso"));
    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, talDefs());
    TAL_REQUIRE(loaded.sim != nullptr);
    Sim& copy = *loaded.sim;
    CHECK(copy.stateHash() == sim.stateHash());
    CHECK(saveSim(copy) == bytes);
    CHECK(copy.talents().state(hero)->barrier == doctest::Approx(50.0f));
    CHECK(copy.talents().state(hero)->killLeft == sim.talents().rules().killSteps);
    sim.stepMany(400);
    copy.stepMany(400);
    CHECK(copy.stateHash() == sim.stateHash());

    const Replay recorded = recordReplay(sim);
    Replay reread;
    std::string error;
    TAL_REQUIRE(readReplay(writeReplay(recorded), reread, error));
    CHECK(writeReplay(reread) == writeReplay(recorded));
}

TEST_CASE("Talents: a protagonist who has earned nothing yet is level 1 in the snapshot") {
    Sim sim = talSim();
    const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
    Snapshot snapshot;
    sim.writeSnapshot(snapshot);
    TAL_REQUIRE(snapshot.talents.size() == 1);
    CHECK(snapshot.talents[0].pawn == hero);
    CHECK(snapshot.talents[0].level == 1);
    CHECK(snapshot.talents[0].xp == 0);
    CHECK(snapshot.talents[0].xpForThisLevel == 0);
    CHECK(snapshot.talents[0].xpForNextPoint == 100);
    CHECK(snapshot.talents[0].pointsFree == 0);
}

TEST_CASE("Talents: one with a story stays locked until its chapter is done") {
    Sim sim = talSim();
    const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
    sim.submit(AddTalentXpCommand{hero, 100000});
    sim.step();
    for (const char* name : {"Foresight", "Foresight", "Foresight"}) {
        sim.submit(SpendTalentPointCommand{hero, name});
    }
    sim.step();
    const DefId reflexes = sim.defs().idOf("Talents", "OldReflexes");
    const auto lockedInView = [&] {
        Snapshot snapshot;
        sim.writeSnapshot(snapshot);
        if (snapshot.talents.empty()) {
            return false;
        }
        const std::vector<DefId>& locked = snapshot.talents[0].storyLocked;
        return std::any_of(locked.begin(), locked.end(), [&](DefId id) { return id.value == reflexes.value; });
    };

    // No story yet: locked, and the refusal says so in plain words.
    CHECK(lockedInView());
    sim.submit(SpendTalentPointCommand{hero, "OldReflexes"});
    sim.step();
    CHECK(sim.talents().rank(hero, "OldReflexes") == 0);
    CHECK(talLastFailure(sim) == "you don't remember old reflexes yet");

    // Its chapter done: it can be bought; the next one waits for its own.
    sim.talents().setStoryGate([](const std::string& quest) { return quest == "Story_LongMercy"; });
    CHECK(!lockedInView());
    sim.submit(SpendTalentPointCommand{hero, "OldReflexes"});
    sim.submit(SpendTalentPointCommand{hero, "ForceOfWill"});
    sim.step();
    CHECK(sim.talents().rank(hero, "OldReflexes") == 1);
    CHECK(sim.talents().rank(hero, "ForceOfWill") == 0);
    CHECK(sim.talents().statFactor(hero, "damageTaken") == doctest::Approx(0.85));
}

TEST_CASE("Talents: a dead protagonist's talents go with the body, and a save made then loads the same") {
    // They were kept for ever in the running game and dropped by a load, so the two weren't the same game (soak, forest 256 seed 11 day 7).
    Sim sim = talSim();
    const Entity hero = talPawn(sim, CellPos{10, 10, 0}, true);
    sim.submit(AddTalentXpCommand{hero, 400});
    sim.step();
    TAL_REQUIRE(sim.talents().state(hero) != nullptr);
    sim.things().destroy(hero);
    const SaveLoadResult loaded = loadSim(saveSim(sim), talDefs());
    TAL_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(saveSim(*loaded.sim) == saveSim(sim));
    sim.stepMany(kSecondsPerHour);
    CHECK(sim.talents().state(hero) == nullptr);
}
