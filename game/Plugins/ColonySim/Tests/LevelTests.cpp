// Levels, quest XP and the first talents (sneed 2026-12-23, docs/design/talents.md): what a level gives, each new talent's
// effect where it is felt, and the charged high jump.

#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Falls.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Map.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Parkour.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

// Exceptions are off, so doctest's REQUIRE can't be used: check, and leave the test on failure.
#define LEVEL_REQUIRE(...)                                   \
    do {                                                     \
        const bool levelOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(levelOk, #__VA_ARGS__);                \
        if (!levelOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> levelDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

std::unique_ptr<Sim> levelSim() { return std::make_unique<Sim>(SimSettings{7, 48, 0, 0, true}, levelDefs()); }

// The main character under the player's control, with these talents bought (a name twice: two ranks).
Entity levelHero(Sim& sim, CellPos cell, std::initializer_list<const char*> bought = {}, int64_t xp = 0) {
    const Entity hero = sim.things().spawn("Human", cell);
    sim.things().registry().get_or_emplace<Colonist>(hero).protagonist = true;
    sim.jobs().addWorker(hero);
    sim.submit(ControlPawnCommand{hero});
    if (bought.size() > 0 || xp > 0) {
        sim.submit(AddTalentXpCommand{hero, std::max(xp, static_cast<int64_t>(bought.size()) * 200)});
    }
    sim.step();
    for (const char* name : bought) {
        sim.submit(SpendTalentPointCommand{hero, name});
    }
    sim.step();
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed) {
            CHECK_MESSAGE(false, e.message);
        }
    }
    return hero;
}

int levelTorso(const Sim& sim, Entity pawn) { return sim.combat().hitboxPart(pawn, "torso"); }

float levelTorsoHp(const Sim& sim, Entity pawn) { return sim.health().partZoneHp(pawn, levelTorso(sim, pawn)); }

// The way the player's jump key goes: charge 0 a tap.
void levelJump(Sim& sim, Entity pawn, float charge, float dx, float dy, float speed) {
    JumpCommand jump;
    jump.pawn = pawn;
    jump.charge = charge;
    jump.dx = dx;
    jump.dy = dy;
    jump.speed = speed;
    sim.submit(jump);
    sim.step();
}

// Steps until the leap (and a roll after it) is over; the highest its feet came.
float levelFly(Sim& sim, Entity pawn) {
    float top = 0.0f;
    for (int i = 0; i < 300; ++i) {
        const Traverse* t = sim.things().registry().try_get<Traverse>(pawn);
        if (t == nullptr) {
            break;
        }
        top = std::max(top, t->zNow);
        sim.step();
    }
    return top;
}

void levelWall(Sim& sim, int x, int y0, int y1) {
    for (int y = y0; y <= y1; ++y) {
        CHECK(sim.things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
    }
}

}  // namespace

TEST_CASE("Levels: 100 XP each up to 100, with two percent of base health, a talent point and a trait point a level") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0});
    const TalentSystem& talents = sim->talents();
    CHECK(talents.level(hero) == 1);
    CHECK(talents.traitPoints(hero) == 0);
    const float base = levelTorsoHp(*sim, hero);
    CHECK(base > 0.0f);

    sim->submit(AddTalentXpCommand{hero, 100});
    sim->step();
    CHECK(talents.level(hero) == 2);
    CHECK(talents.pointsFree(hero) == 1);
    CHECK(talents.traitPoints(hero) == 1);
    CHECK(levelTorsoHp(*sim, hero) == doctest::Approx(base * 1.02f).epsilon(0.001));

    sim->submit(AddTalentXpCommand{hero, 950});  // 1050: level 11, half way to 12
    sim->step();
    CHECK(talents.level(hero) == 11);
    CHECK(levelTorsoHp(*sim, hero) == doctest::Approx(base * 1.20f).epsilon(0.001));  // of the base, not of the last level

    sim->submit(AddTalentXpCommand{hero, 1000000});
    sim->step();
    CHECK(talents.level(hero) == 100);
    CHECK(talents.pointsEarned(hero) == 99);
    CHECK(talents.traitPoints(hero) == 99);
    CHECK(levelTorsoHp(*sim, hero) == doctest::Approx(base * 2.98f).epsilon(0.001));

    // The same hit takes a third of the share it takes from a beginner.
    const auto lost = [&](Entity pawn) {
        CHECK(sim->health().applyHit(pawn, sim->defs().idOf("DamageTypes", "Blunt"), 12.0f, levelTorso(*sim, pawn)));
        return 1.0f - sim->health().zoneHealth(pawn, sim->health().partZone(pawn, levelTorso(*sim, pawn)));
    };
    const Entity beginner = levelHero(*sim, CellPos{14, 10, 0});
    const float share = lost(beginner);
    CHECK(share > 0.0f);
    CHECK(lost(hero) == doctest::Approx(share / 2.98f).epsilon(0.02));
}

TEST_CASE("Levels: a new level leaves wounds as they are and never kills or heals") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0});
    const DefId blunt = sim->defs().idOf("DamageTypes", "Blunt");
    CHECK(sim->health().applyHit(hero, blunt, 12.0f, levelTorso(*sim, hero)));
    sim->step();
    const auto hurt = [&] {
        float sum = 0.0f;
        for (const Injury& injury : sim->things().registry().get<Health>(hero).injuries) sum += injury.severity;
        return sum;
    };
    const float before = hurt();
    const float share = *std::min_element(sim->things().registry().get<Health>(hero).zones.begin(), sim->things().registry().get<Health>(hero).zones.end());
    sim->submit(AddTalentXpCommand{hero, 1000});
    sim->step();
    CHECK(hurt() == doctest::Approx(before).epsilon(0.01));
    CHECK(*std::min_element(sim->things().registry().get<Health>(hero).zones.begin(), sim->things().registry().get<Health>(hero).zones.end()) > share);
}

TEST_CASE("Levels: a high level saved with a wound that would kill a beginner loads alive and the same") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0}, {}, 9900);
    const float base = levelTorsoHp(*sim, hero) / 2.98f;
    const DefId blunt = sim->defs().idOf("DamageTypes", "Blunt");
    for (int i = 0; i < 40; ++i) {
        const Health& h = sim->things().registry().get<Health>(hero);
        float sum = 0.0f;
        for (const Injury& injury : h.injuries) sum += injury.severity;
        if (sum > base * 1.3f) break;
        sim->health().applyHit(hero, blunt, 4.0f, levelTorso(*sim, hero));
    }
    sim->step();
    LEVEL_REQUIRE(!sim->things().registry().get<Health>(hero).dead);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, levelDefs());
    LEVEL_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(saveSim(*loaded.sim) == bytes);
    CHECK_FALSE(loaded.sim->things().registry().get<Health>(hero).dead);
    CHECK(levelTorsoHp(*loaded.sim, hero) == doctest::Approx(levelTorsoHp(*sim, hero)));
    sim->stepMany(300);
    loaded.sim->stepMany(300);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Talents: practised hands and dark vision on work, strong back on the load") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0});
    const Entity other = levelHero(*sim, CellPos{14, 10, 0});
    sim->things().registry().get<Colonist>(other).protagonist = false;
    sim->submit(AddTalentXpCommand{hero, 2000});
    sim->step();
    const float work = sim->jobs().workFactor(hero);
    const double load = sim->jobs().carryCapacity(hero);
    CHECK(load > 0.0);
    for (const char* name : {"PractisedHands", "PractisedHands", "StrongBack", "StrongBack"}) {
        sim->submit(SpendTalentPointCommand{hero, name});
    }
    sim->step();
    CHECK(sim->jobs().workFactor(hero) == doctest::Approx(work * 1.2f).epsilon(0.01));
    CHECK(sim->jobs().carryCapacity(hero) == doctest::Approx(load * 1.2).epsilon(0.01));

    // In the middle of the night, outside: everyone is slower, the one who sees in the dark isn't.
    int hours = 0;
    while (sim->jobs().workFactor(other) > 0.95f && hours++ < 24) {
        sim->stepMany(kSecondsPerHour);
    }
    CAPTURE(hours);
    LEVEL_REQUIRE(hours < 24);
    CHECK(sim->jobs().workFactor(hero) == doctest::Approx(sim->jobs().workFactor(other) * 1.2f).epsilon(0.01));  // the dark slows both
    sim->submit(SpendTalentPointCommand{hero, "DarkVision"});
    sim->step();
    CHECK(sim->jobs().workFactor(hero) >= sim->jobs().workFactor(other) * 1.2f * 1.03f);
    Snapshot view;
    sim->writeSnapshot(view);
    LEVEL_REQUIRE(!view.talents.empty());
    CHECK(view.talents[0].darkVision);
}

TEST_CASE("Talents: trace nanites close wounds faster, out of a fight") {
    const auto healed = [](std::initializer_list<const char*> bought) {
        auto sim = levelSim();
        const Entity hero = levelHero(*sim, CellPos{10, 10, 0}, bought, 1000);
        sim->health().applyHit(hero, sim->defs().idOf("DamageTypes", "Blunt"), 10.0f, levelTorso(*sim, hero));
        const auto hurt = [&] {
            float sum = 0.0f;
            for (const Injury& injury : sim->things().registry().get<Health>(hero).injuries) sum += injury.severity;
            return sum;
        };
        const float before = hurt();
        sim->stepMany(8 * 30);  // still hot: under the ten seconds after a hit
        const float hot = before - hurt();
        CHECK(hot < before * 0.01f);
        sim->stepMany(32 * 30);
        return before - hurt();
    };
    const float plain = healed({});
    CHECK(plain > 0.0f);
    CHECK(healed({"TraceNanites", "TraceNanites"}) == doctest::Approx(plain * 1.8f).epsilon(0.08));
}

TEST_CASE("Talents: resilient takes less of a stagger, a knockdown and a poise break") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0}, {"Resilient", "Resilient"});
    const Entity other = levelHero(*sim, CellPos{14, 10, 0});
    sim->things().registry().get<Colonist>(other).protagonist = false;
    CHECK(sim->melee().poiseMax(hero) == doctest::Approx(sim->melee().poiseMax(other) * 1.3f));
    sim->combat().stagger(hero);
    sim->combat().stagger(other);
    const int plain = sim->combat().staggeredFor(other);
    CHECK(plain > 0);
    CHECK(static_cast<double>(sim->combat().staggeredFor(hero)) == doctest::Approx(plain * 0.7).epsilon(0.05));
    CHECK(sim->combat().knockDown(hero, HitFrom{}, 10.0f, 100));
    CHECK(sim->combat().knockDown(other, HitFrom{}, 10.0f, 100));
    CHECK(sim->combat().knockedDownFor(other) == 100);
    CHECK(sim->combat().knockedDownFor(hero) == 70);
}

TEST_CASE("Talents: deep magazines hold more, armour piercing takes a share off armour and nothing off none") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0}, {"ArmourPiercing", "ArmourPiercing"}, 2000);
    const Entity other = levelHero(*sim, CellPos{14, 10, 0});
    sim->things().registry().get<Colonist>(other).protagonist = false;
    CHECK(sim->combat().pierce(other, 0.2f) == doctest::Approx(0.2f));
    CHECK(sim->combat().pierce(hero, 0.0f) == doctest::Approx(0.2f));
    CHECK(sim->combat().pierce(hero, 0.5f) == doctest::Approx(0.6f));  // a fifth of what was left
    CHECK(sim->combat().pierce(hero, 1.0f) == doctest::Approx(1.0f));

    CHECK(sim->combat().carryWeapon(hero, sim->things().make(sim->defs().idOf("Things", "Gun_AssaultRifle"))));
    std::string why;
    sim->combat().switchWeapon(hero, WeaponSlot::Primary, &why);
    sim->stepMany(200);
    const auto size = [&] {
        int stored = 0;
        int full = 0;
        int left = 0;
        int steps = 0;
        const int magazine = sim->combat().magazineSize(hero);
        return magazine > 0 ? magazine : sim->combat().shotStore(hero, stored, full, left, steps) ? full : 0;
    };
    const int before = size();
    CAPTURE(before);
    LEVEL_REQUIRE(before > 0);
    sim->submit(SpendTalentPointCommand{hero, "DeepMagazines"});
    sim->step();
    CHECK(size() == static_cast<int>(std::lround(before * 1.35)));
    sim->submit(SpendTalentPointCommand{hero, "DeepMagazines"});
    sim->step();
    CHECK(size() == static_cast<int>(std::lround(before * 1.70)));
}

TEST_CASE("High jump: a tap is the usual jump, holding leaps as high as the talent says") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0});
    const float usual = sim->parkour().rules().jumpHeightM;
    levelJump(*sim, hero, 1.0f, 1.0f, 0.0f, 0.0f);  // without the talent it is a jump like any other
    CHECK(sim->parkour().leaps() == 0);
    sim->submit(AddTalentXpCommand{hero, 1000});
    sim->submit(SpendTalentPointCommand{hero, "HighJump"});
    sim->stepMany(200);
    levelJump(*sim, hero, 0.0f, 1.0f, 0.0f, 0.0f);
    CHECK(sim->parkour().leaps() == 0);
    sim->stepMany(200);
    levelJump(*sim, hero, 1.0f, 1.0f, 0.0f, 0.0f);
    CHECK(sim->parkour().leaps() == 1);
    CHECK(levelFly(*sim, hero) == doctest::Approx(usual * 3.0f).epsilon(0.05));  // +200%
    sim->submit(SpendTalentPointCommand{hero, "HighJump"});
    sim->stepMany(300);
    levelJump(*sim, hero, 1.0f, 1.0f, 0.0f, 0.0f);
    CHECK(levelFly(*sim, hero) == doctest::Approx(usual * 5.0f).epsilon(0.05));  // +400%
    sim->stepMany(300);
    levelJump(*sim, hero, 0.5f, 1.0f, 0.0f, 0.0f);
    CHECK(levelFly(*sim, hero) == doctest::Approx(usual * 3.0f).epsilon(0.05));  // half charged
    const Position& at = sim->things().registry().get<Position>(hero);
    CHECK(at.x == doctest::Approx(10.5f).epsilon(0.01));  // on the spot
}

TEST_CASE("High jump: at a run it carries on over a wall and lands running") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0}, {"HighJump", "HighJump"});
    levelWall(*sim, 14, 2, 20);
    levelJump(*sim, hero, 1.0f, 1.0f, 0.0f, 6.0f);
    CHECK(sim->parkour().leaps() == 1);
    levelFly(*sim, hero);
    const Position& at = sim->things().registry().get<Position>(hero);
    CAPTURE(at.x);
    // Over the wall, or up on its top: never in it or stopped before it.
    const bool onTop = sim->things().registry().all_of<Perch>(hero);
    CHECK((at.x > 15.0f || (onTop && at.x >= 14.0f)));
    CHECK(at.y == doctest::Approx(10.5f).epsilon(0.01));
}

TEST_CASE("High jump: from beside a wall it lands on the top; one rank can't reach it") {
    for (const int ranks : {1, 2}) {
        CAPTURE(ranks);
        auto sim = levelSim();
        const Entity hero = ranks == 1 ? levelHero(*sim, CellPos{12, 10, 0}, {"HighJump"}) : levelHero(*sim, CellPos{12, 10, 0}, {"HighJump", "HighJump"});
        levelWall(*sim, 13, 2, 20);
        levelJump(*sim, hero, 1.0f, 1.0f, 0.0f, 0.0f);
        levelFly(*sim, hero);
        CHECK(sim->things().registry().all_of<Perch>(hero) == (ranks == 2));
        const Position& at = sim->things().registry().get<Position>(hero);
        CHECK((at.x >= 13.0f) == (ranks == 2));
    }
}

TEST_CASE("High jump: indoors the head stays under the ceiling and the leap never leaves the room") {
    auto sim = levelSim();
    for (int y = 20; y <= 26; ++y) {
        for (int x = 20; x <= 26; ++x) {
            if (x == 20 || x == 26 || y == 20 || y == 26) {
                CHECK(sim->things().spawn("Wall", CellPos{x, y, 0}) != kNoEntity);
            }
        }
    }
    const Entity hero = levelHero(*sim, CellPos{23, 23, 0}, {"HighJump", "HighJump"});
    sim->stepMany(kSecondsPerHour);  // the roof goes on
    LEVEL_REQUIRE(sim->map().roof(CellPos{23, 23, 0}) != Roof::None);
    const Position start = sim->things().registry().get<Position>(hero);
    for (const float speed : {0.0f, 6.0f}) {
        CAPTURE(speed);
        levelJump(*sim, hero, 1.0f, 1.0f, 0.0f, speed);
        const float top = levelFly(*sim, hero);
        CHECK(top < 1.6f);
        const Position& at = sim->things().registry().get<Position>(hero);
        CHECK(at.level == start.level);
        CHECK(at.x < 26.0f);
        CHECK_FALSE(sim->things().registry().all_of<Perch>(hero));
        sim->stepMany(300);
    }
}

TEST_CASE("High jump: falls hurt from ten metres further up a rank") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0}, {}, 2000);
    const float usual = sim->parkour().hardFrom(hero);
    sim->submit(SpendTalentPointCommand{hero, "HighJump"});
    sim->step();
    CHECK(sim->parkour().hardFrom(hero) == doctest::Approx(usual + 10.0f));
    const float deadly = sim->falls().rules().deadlyM;
    CHECK_FALSE(sim->falls().deadly(hero, deadly + 9.0f));  // and kill from ten further up too
    CHECK(sim->falls().deadly(hero, deadly + 11.0f));
    sim->submit(SpendTalentPointCommand{hero, "HighJump"});
    sim->step();
    CHECK(sim->parkour().hardFrom(hero) == doctest::Approx(usual + 20.0f));
}

TEST_CASE("High jump: a leap in the air survives a save and a load, and its command a replay") {
    auto sim = levelSim();
    const Entity hero = levelHero(*sim, CellPos{10, 10, 0}, {"HighJump", "HighJump"});
    levelJump(*sim, hero, 0.8f, 0.6f, 0.8f, 5.0f);
    sim->stepMany(5);
    const Traverse* t = sim->things().registry().try_get<Traverse>(hero);
    LEVEL_REQUIRE(t != nullptr);
    CHECK(t->kind == TraverseKind::Leap);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, levelDefs());
    LEVEL_REQUIRE(loaded.sim != nullptr);
    CHECK(saveSim(*loaded.sim) == bytes);
    sim->stepMany(120);
    loaded.sim->stepMany(120);
    CHECK(loaded.sim->stateHash() == sim->stateHash());

    const Replay recorded = recordReplay(*sim);
    Replay reread;
    std::string error;
    LEVEL_REQUIRE(readReplay(writeReplay(recorded), reread, error));
    CHECK(writeReplay(reread) == writeReplay(recorded));
}
