#include "ColonySim/Animals.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/Thrown.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

// These tests check docs/design/animal-fights.md (task N5).

#define FIGHT_REQUIRE(...)                                   \
    do {                                                     \
        const bool fightOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(fightOk, #__VA_ARGS__);                \
        if (!fightOk) {                                      \
            return;                                          \
        }                                                    \
    } while (0)

namespace {

// The game's real defs; `from` and `to` swap one text in AnimalRules.json (a test that wants a chance to be 1 or 0).
std::shared_ptr<const DefDatabase> fightTestDefs(const std::string& from = std::string(), const std::string& to = std::string()) {
    namespace fs = std::filesystem;
    const fs::path root = fs::path(COLONY_DATA_DIR);
    std::vector<DefSource> sources;
    std::vector<fs::path> files;
    for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
        if (entry.is_regular_file() && entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    for (const fs::path& file : files) {
        std::ifstream in(file, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        std::string body = text.str();
        if (!from.empty() && file.filename() == "AnimalRules.json") {
            const size_t at = body.find(from);
            CHECK(at != std::string::npos);
            if (at != std::string::npos) {
                body.replace(at, from.size(), to);
            }
        }
        sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), body});
    }
    std::ifstream tuningFile(root / "tuning.json", std::ios::binary);
    std::stringstream tuning;
    tuning << tuningFile.rdbuf();
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::build(sources, tuning.str(), *db, errors);
    for (const std::string& e : errors) {
        MESSAGE(e);
    }
    return db;
}

std::unique_ptr<Sim> fightSim(const std::shared_ptr<const DefDatabase>& defs, int hour = 18, uint64_t seed = 7, int size = 96) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    settings.flatMap = true;
    settings.checkpointEvery = 0;
    auto sim = std::make_unique<Sim>(settings, defs);
    for (int y = 0; y < sim->map().height(); ++y) {
        for (int x = 0; x < sim->map().width(); ++x) {
            sim->plants().remove(CellPos{x, y, 0});
        }
    }
    sim->stepMany(static_cast<int64_t>(hour) * kSecondsPerHour - sim->time().seconds);  // 9 in the morning: the deer are about; 18: wolves and deer are both awake
    return sim;
}

Entity fightSpawn(Sim& sim, const char* def, float x, float y) {
    const Entity e = sim.things().spawn(def, CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    if (e != kNoEntity) {
        Position& p = sim.things().registry().get<Position>(e);
        p.x = x;
        p.y = y;
    }
    return e;
}

Entity fightColonist(Sim& sim, float x, float y, const char* gun = nullptr) {
    const Entity pawn = fightSpawn(sim, "Human", x, y);
    if (gun != nullptr && pawn != kNoEntity) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", gun)));
    }
    return pawn;
}

Animal& fightAnimal(Sim& sim, Entity e) { return sim.things().registry().get<Animal>(e); }

float fightDistance(Sim& sim, Entity a, Entity b) {
    const Position& p = sim.things().registry().get<Position>(a);
    const Position& q = sim.things().registry().get<Position>(b);
    return std::sqrt((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y));
}

bool fightDead(Sim& sim, Entity e) { return !sim.things().registry().valid(e) || sim.things().registry().get<Health>(e).dead; }

// Dead, or downed and no more a threat.
bool fightOut(Sim& sim, Entity e) {
    return fightDead(sim, e) || sim.things().registry().get<Health>(e).downed;
}

bool fightInjured(Sim& sim, Entity e) { return sim.things().registry().valid(e) && !sim.things().registry().get<Health>(e).injuries.empty(); }

// Lets the animals settle (they start with a random first look), without stepping on to anything that happens.
void fightSettle(Sim& sim) { sim.stepMany(60); }

// A wolf or a boar, hurt by a colonist, in one blow: what `hurt` does with the roll.
void fightHurt(Sim& sim, Entity animal, Entity by) { sim.animals().hurt(animal, by); }

}  // namespace

TEST_CASE("Animal fights: shots hit animals now that they have hitboxes, and a manhunter is an enemy of the fighter AI") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    const Entity boar = fightSpawn(*sim, "WildBoar", 60, 40);
    const Entity colonist = fightColonist(*sim, 40, 40, "Gun_AssaultRifle");
    FIGHT_REQUIRE((boar != kNoEntity && colonist != kNoEntity));
    fightSettle(*sim);
    // Calm, the boar is nobody's enemy: a drafted rifleman leaves it alone.
    sim->submit(DraftCommand{colonist, true});
    sim->stepMany(300);
    CHECK_FALSE(fightInjured(*sim, boar));
    CHECK_FALSE(sim->animals().hostile(boar));
    // Manhunter, it is shot at and dies before it reaches the rifleman, or after a bite or two.
    const bool enraged = sim->animals().enrage(boar, AnimalTemper::Manhunter, colonist);
    FIGHT_REQUIRE(enraged);
    CHECK(sim->animals().hostile(boar));
    CHECK(sim->animals().stats().manhunters == 1);
    // 1200 steps: the rifle's weight slows the rifleman a little since sneed's weight rule (docs/design/armour.md).
    // 1800: a bite that staggers now throws the rifleman back half a metre (docs/design/body-motion.md), which costs him shots.
    sim->stepMany(1800);
    CHECK(fightDead(*sim, boar));
}

TEST_CASE("Animal fights: gunfire frightens animals nearby, not a wolf, and a herd runs together") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    const Entity deerA = fightSpawn(*sim, "Deer", 40, 40);
    const Entity deerB = fightSpawn(*sim, "Deer", 42, 41);
    const Entity farDeer = fightSpawn(*sim, "Deer", 85, 85);
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 24, 42);  // too far off for the deer to mind it
    const Entity shooter = fightColonist(*sim, 30, 40, "Gun_AssaultRifle");
    const Entity target = fightColonist(*sim, 30, 20);
    FIGHT_REQUIRE((deerA != kNoEntity && deerB != kNoEntity && farDeer != kNoEntity && wolf != kNoEntity && shooter != kNoEntity && target != kNoEntity));
    fightSettle(*sim);
    CHECK(fightAnimal(*sim, deerA).mode != AnimalMode::Flee);
    sim->submit(SetFactionCommand{target, 5});  // an enemy to shoot at, away from the deer
    sim->submit(DraftCommand{shooter, true});
    bool shot = false;
    for (int i = 0; i < 400 && !shot; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            shot = shot || e.type == EventType::ShotFired;
        }
    }
    FIGHT_REQUIRE(shot);
    sim->step();
    CHECK(fightAnimal(*sim, deerA).mode == AnimalMode::Flee);
    CHECK(fightAnimal(*sim, deerB).mode == AnimalMode::Flee);
    CHECK(fightAnimal(*sim, farDeer).mode != AnimalMode::Flee);
    CHECK(fightAnimal(*sim, wolf).mode != AnimalMode::Flee);
    CHECK(sim->animals().stats().scares >= 2);
    // They run, and later stand about again.
    const Position before = sim->things().registry().get<Position>(deerA);
    sim->stepMany(100);
    const Position& after = sim->things().registry().get<Position>(deerA);
    CHECK(std::hypot(after.x - before.x, after.y - before.y) > 3.0f);
    sim->stepMany(600);
    CHECK(fightAnimal(*sim, deerA).mode != AnimalMode::Flee);
}

TEST_CASE("Animal fights: a hurt boar turns manhunter and bites, a hurt deer only runs") {
    const auto defs = fightTestDefs("\"manhunterChanceFlagged\": 0.5", "\"manhunterChanceFlagged\": 1");
    auto sim = fightSim(defs);
    const Entity boar = fightSpawn(*sim, "WildBoar", 50, 40);
    const Entity deer = fightSpawn(*sim, "Deer", 50, 50);
    const Entity colonist = fightColonist(*sim, 44, 40);
    FIGHT_REQUIRE((boar != kNoEntity && deer != kNoEntity && colonist != kNoEntity));
    fightSettle(*sim);
    fightHurt(*sim, deer, colonist);
    CHECK(fightAnimal(*sim, deer).temper == AnimalTemper::Calm);
    CHECK(fightAnimal(*sim, deer).mode == AnimalMode::Flee);
    fightHurt(*sim, boar, colonist);
    CHECK(fightAnimal(*sim, boar).temper == AnimalTemper::Manhunter);
    CHECK(fightAnimal(*sim, boar).enemy == colonist);
    CHECK(sim->animals().stats().manhunters == 1);
    // It runs at the colonist and bites.
    bool swung = false;
    bool bit = false;
    for (int i = 0; i < 600 && !bit; ++i) {
        sim->step();
        for (const Event& e : sim->events()) {
            if (e.type == EventType::MeleeSwing && e.thing == boar) {
                swung = true;
            }
            if (e.type == EventType::MeleeHit && e.thing == boar && e.target == colonist && e.hit == ProjectileHitKind::Pawn) {
                bit = true;
            }
        }
    }
    CHECK(swung);
    CHECK(bit);
    CHECK(fightInjured(*sim, colonist));
    // The view says so.
    Snapshot snap;
    sim->writeSnapshot(snap);
    const ThingView* view = snap.find(boar);
    FIGHT_REQUIRE(view != nullptr);
    CHECK(view->animalTemper == static_cast<int>(AnimalTemper::Manhunter));
}

TEST_CASE("Animal fights: a hurt wolf fights back for a while and then calms down") {
    const auto defs = fightTestDefs("\"manhunterChancePredator\": 0.2", "\"manhunterChancePredator\": 0");
    auto sim = fightSim(defs);
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 50, 40);
    const Entity colonist = fightColonist(*sim, 45, 40);
    FIGHT_REQUIRE((wolf != kNoEntity && colonist != kNoEntity));
    fightSettle(*sim);
    fightHurt(*sim, wolf, colonist);
    CHECK(fightAnimal(*sim, wolf).temper == AnimalTemper::Revenge);
    CHECK(sim->animals().stats().revenges == 1);
    CHECK(sim->animals().hostile(wolf));
    sim->stepMany(120);
    CHECK(fightDistance(*sim, wolf, colonist) < 2.0f);
    // After its time (and with nobody left to fight) it is calm again.
    sim->health().kill(colonist, DeathCause::BloodLoss);
    sim->stepMany(sim->animals().rules().revengeSteps + 60);
    CHECK(fightAnimal(*sim, wolf).temper == AnimalTemper::Calm);
    CHECK_FALSE(sim->animals().hostile(wolf));
    CHECK(fightAnimal(*sim, wolf).mode != AnimalMode::Chase);
}

TEST_CASE("Animal fights: an animal that is not a predator never fights back") {
    const auto defs = fightTestDefs("\"manhunterChanceOther\": 0.02", "\"manhunterChanceOther\": 0");
    auto sim = fightSim(defs);
    const Entity alpaca = fightSpawn(*sim, "Alpaca", 50, 40);
    const Entity colonist = fightColonist(*sim, 45, 40);
    FIGHT_REQUIRE((alpaca != kNoEntity && colonist != kNoEntity));
    fightSettle(*sim);
    fightHurt(*sim, alpaca, colonist);
    CHECK(fightAnimal(*sim, alpaca).temper == AnimalTemper::Calm);
    CHECK(fightAnimal(*sim, alpaca).mode == AnimalMode::Flee);
    CHECK(sim->animals().stats().manhunters == 0);
}

TEST_CASE("Animal fights: a carcass eaten up in the second it was due for a look itself is simply gone") {
    auto sim = fightSim(fightTestDefs());
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 40, 40);
    // A small one: of a deer the wolf leaves some (wildlife.md).
    const Entity hare = fightSpawn(*sim, "Hare", 41, 40);
    FIGHT_REQUIRE((wolf != kNoEntity && hare != kNoEntity));
    fightSettle(*sim);
    sim->health().kill(hare, DeathCause::BloodLoss);
    const int64_t now = sim->time().seconds;
    Animal& a = fightAnimal(*sim, wolf);
    a.food = 0.0f;
    a.foodAt = now;
    a.enemy = hare;
    a.mode = AnimalMode::Gorge;
    a.until = now + 3;
    a.nextThink = a.until;
    fightAnimal(*sim, hare).nextThink = a.until;
    sim->stepMany(5);
    CHECK(sim->animals().stats().meals == 1);
    CHECK_FALSE(sim->things().registry().valid(hare));
    sim->stepMany(60);
    CHECK(sim->things().registry().valid(wolf));
}

TEST_CASE("Animal fights: who of a pack or a herd comes first doesn't hang on the order the animals are kept in") {
    // A small kill fed another raptor after loading (soak, jungle 400 seed 1129 day 3); a herd that ran shared its dice out in that order.
    const auto play = [](bool turned) {
        auto sim = fightSim(fightTestDefs());
        entt::registry& reg = sim->things().registry();
        std::vector<Entity> wolves;
        for (int i = 0; i < 4; ++i) {
            wolves.push_back(fightSpawn(*sim, "TimberWolf", 40.0f + static_cast<float>(i), 40));
        }
        std::vector<Entity> deer;
        for (int i = 0; i < 4; ++i) {
            deer.push_back(fightSpawn(*sim, "Deer", 70.0f + static_cast<float>(i), 70));
        }
        const Entity prey = fightSpawn(*sim, "Hare", 41, 41);
        fightSettle(*sim);
        for (const Entity e : wolves) {
            fightAnimal(*sim, e).herd = 77;
        }
        for (const Entity e : deer) {
            fightAnimal(*sim, e).herd = 78;
        }
        sim->health().kill(prey, DeathCause::BloodLoss);
        if (turned) {
            reg.storage<Animal>().swap_elements(wolves[1], wolves[3]);
            reg.storage<Animal>().swap_elements(deer[1], deer[3]);
            reg.storage<Position>().swap_elements(wolves[1], wolves[3]);
            reg.storage<Position>().swap_elements(deer[1], deer[3]);
        }
        const int64_t now = sim->time().seconds;
        for (const Entity e : wolves) {
            Animal& a = fightAnimal(*sim, e);
            a.food = 0.0f;
            a.foodAt = now;
            a.enemy = prey;
            a.mode = AnimalMode::Gorge;
            a.until = now + (e == wolves[0] ? 1 : 500);
            a.nextThink = a.until;
        }
        sim->animals().hurt(deer[0], wolves[0]);
        sim->stepMany(5);
        std::vector<float> out;
        for (const Entity e : wolves) {
            out.push_back(fightAnimal(*sim, e).food);
        }
        for (const Entity e : deer) {
            out.push_back(static_cast<float>(fightAnimal(*sim, e).goal.x));
            out.push_back(static_cast<float>(fightAnimal(*sim, e).goal.y));
        }
        return out;
    };
    const std::vector<float> plain = play(false);
    CHECK(*std::max_element(plain.begin(), plain.begin() + 4) > 0.0f);  // somebody ate
    CHECK(plain == play(true));
}

TEST_CASE("Animal fights: a hungry wolf hunts a deer, kills it and eats it") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 40, 40);
    const Entity deer = fightSpawn(*sim, "Deer", 55, 40);
    FIGHT_REQUIRE((wolf != kNoEntity && deer != kNoEntity));
    fightSettle(*sim);
    fightAnimal(*sim, wolf).food = 0.05f;
    fightAnimal(*sim, wolf).foodAt = sim->time().seconds;
    bool hunting = false;
    for (int i = 0; i < 6000 && sim->animals().stats().meals == 0; ++i) {
        sim->step();
        hunting = hunting || sim->animals().stats().hunts > 0;
    }
    CHECK(hunting);
    CHECK(sim->animals().stats().kills == 1);
    CHECK(sim->animals().stats().meals == 1);
    CHECK(sim->animals().meatLeft(deer) < 0.95f);  // a wolf takes what it can hold; the rest lies there (wildlife.md)
    CHECK(fightAnimal(*sim, wolf).food > 0.5f);
    CHECK(fightAnimal(*sim, wolf).temper == AnimalTemper::Calm);  // prey is not the colony's business
    CHECK_FALSE(sim->animals().hostile(wolf));
}

TEST_CASE("Animal fights: a fed wolf, and a wolf next to prey that is too big, leave things alone") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 40, 40);
    const Entity deer = fightSpawn(*sim, "Deer", 48, 40);
    const Entity muffalo = fightSpawn(*sim, "Muffalo", 40, 50);
    FIGHT_REQUIRE((wolf != kNoEntity && deer != kNoEntity && muffalo != kNoEntity));
    fightSettle(*sim);
    fightAnimal(*sim, wolf).food = sim->animals().foodCapacity(wolf);
    sim->stepMany(600);
    CHECK(sim->animals().stats().hunts == 0);
    CHECK_FALSE(fightInjured(*sim, deer));
    // Hungry but with only a muffalo (body size 2.4 against 0.9, and the limit is 1.5 times) near: no hunt.
    sim->things().destroy(deer);
    fightAnimal(*sim, wolf).food = 0.0f;
    fightAnimal(*sim, wolf).foodAt = sim->time().seconds;
    fightAnimal(*sim, wolf).huntAfter = 0;
    sim->stepMany(900);
    CHECK(sim->animals().stats().hunts == 0);
    CHECK_FALSE(fightInjured(*sim, muffalo));
}

TEST_CASE("Animal fights: a hungry wolf hunts a lone colonist, and not one with company") {
    const auto defs = fightTestDefs();
    {
        auto sim = fightSim(defs);
        const Entity wolf = fightSpawn(*sim, "TimberWolf", 40, 40);
        const Entity colonist = fightColonist(*sim, 55, 40);
        FIGHT_REQUIRE((wolf != kNoEntity && colonist != kNoEntity));
        fightSettle(*sim);
        fightAnimal(*sim, wolf).food = 0.0f;
        fightAnimal(*sim, wolf).foodAt = sim->time().seconds;
        fightAnimal(*sim, wolf).huntAfter = 0;
        bool hunted = false;
        for (int i = 0; i < 600 && !hunted; ++i) {
            sim->step();
            hunted = fightAnimal(*sim, wolf).temper == AnimalTemper::Hunting;
        }
        CHECK(hunted);
        CHECK(fightAnimal(*sim, wolf).enemy == colonist);
        CHECK(sim->animals().hostile(wolf));
        sim->stepMany(300);
        CHECK(fightInjured(*sim, colonist));  // it got to him and bit
    }
    {
        auto sim = fightSim(defs);
        const Entity wolf = fightSpawn(*sim, "TimberWolf", 40, 40);
        const Entity colonist = fightColonist(*sim, 55, 40);
        const Entity friendPawn = fightColonist(*sim, 58, 41);
        FIGHT_REQUIRE((wolf != kNoEntity && colonist != kNoEntity && friendPawn != kNoEntity));
        fightSettle(*sim);
        fightAnimal(*sim, wolf).food = 0.0f;
        fightAnimal(*sim, wolf).foodAt = sim->time().seconds;
        fightAnimal(*sim, wolf).huntAfter = 0;
        sim->stepMany(600);
        CHECK(sim->animals().stats().hunts == 0);
        CHECK_FALSE(fightInjured(*sim, colonist));
    }
}

TEST_CASE("Animal fights: riflemen shoot a manhunting wolf and the colony alarm sounds") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 40, 40);
    const Entity colonist = fightColonist(*sim, 90, 40, "Gun_AssaultRifle");
    const Entity second = fightColonist(*sim, 90, 43, "Gun_AssaultRifle");
    FIGHT_REQUIRE((wolf != kNoEntity && colonist != kNoEntity && second != kNoEntity));
    (void)sim->things().registry().get_or_emplace<Colonist>(colonist);  // the alarm calls up colonists
    (void)sim->things().registry().get_or_emplace<Colonist>(second);
    fightSettle(*sim);
    const bool enraged = sim->animals().enrage(wolf, AnimalTemper::Manhunter, colonist);
    FIGHT_REQUIRE(enraged);
    bool alarm = false;
    for (int i = 0; i < 900 && !fightOut(*sim, wolf); ++i) {
        sim->step();
        alarm = alarm || sim->raids().state().alarm;
    }
    CHECK(alarm);
    CHECK(fightOut(*sim, wolf));  // shot down
}

TEST_CASE("Animal fights: an angry animal far off calls up the people near it, not the whole colony") {
    // One colonist at a brood 180 m away kept a colony at its posts for hours, and its prisoners starved (soak, 384 seed 5 day 9).
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs, 18, 7, 192);
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 20, 40);
    const Entity near = fightColonist(*sim, 60, 40, "Gun_AssaultRifle");
    const Entity home = fightColonist(*sim, 170, 150, "Gun_AssaultRifle");
    FIGHT_REQUIRE((wolf != kNoEntity && near != kNoEntity && home != kNoEntity));
    entt::registry& reg = sim->things().registry();
    for (const Entity pawn : {near, home}) {
        (void)reg.get_or_emplace<Colonist>(pawn);
        sim->jobs().addWorker(pawn, {});
    }
    fightSettle(*sim);
    const bool enraged = sim->animals().enrage(wolf, AnimalTemper::Manhunter, near);
    FIGHT_REQUIRE(enraged);
    bool nearCalled = false;
    bool homeCalled = false;
    for (int i = 0; i < 900 && !fightOut(*sim, wolf); ++i) {
        sim->step();
        nearCalled = nearCalled || (reg.valid(near) && reg.all_of<Fighter>(near));
        homeCalled = homeCalled || (reg.valid(home) && reg.all_of<Fighter>(home));
    }
    CHECK(nearCalled);
    CHECK_FALSE(homeCalled);
}

TEST_CASE("Animal fights: with a raider about, an angry animal coming in and out of sight doesn't call the colony up again and again") {
    // Only the animal in sight: stand down. Nobody in sight: called up for the raider. One dropped what it did 170 times in an
    // hour (soak, 512 seed 54 day 6).
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs, 18, 7, 192);
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 20, 40);
    const Entity watcher = fightColonist(*sim, 60, 40);  // sees the wolf, and isn't on the work list: never called up
    const Entity home = fightColonist(*sim, 170, 150, "Gun_AssaultRifle");
    const Entity raider = fightColonist(*sim, 1, 190);  // in a corner out of everybody's sight
    FIGHT_REQUIRE((wolf != kNoEntity && watcher != kNoEntity && home != kNoEntity && raider != kNoEntity));
    entt::registry& reg = sim->things().registry();
    (void)reg.get_or_emplace<Colonist>(home);
    sim->jobs().addWorker(home, {});
    sim->submit(SetFactionCommand{raider, 2});
    fightSettle(*sim);
    const bool enraged = sim->animals().enrage(wolf, AnimalTemper::Manhunter, watcher);
    FIGHT_REQUIRE(enraged);
    int changes = 0;
    bool called = false;
    bool alarm = false;
    for (int i = 0; i < 600; ++i) {
        const bool shown = (i / 20) % 2 == 0;
        reg.get<Position>(wolf).x = shown ? 35.5f : 1.5f;
        reg.get<Position>(wolf).y = shown ? 40.5f : 189.5f;
        reg.get<Position>(raider).x = 1.5f;
        reg.get<Position>(raider).y = 190.5f;
        sim->step();
        alarm = alarm || sim->raids().state().alarm;
        const bool now = reg.all_of<Fighter>(home) && reg.get<Fighter>(home).defending;
        changes += now != called ? 1 : 0;
        called = now;
    }
    CHECK(alarm);
    CHECK(changes <= 1);
}

TEST_CASE("Animal fights: a manhunter with a wall in its way goes round it instead of standing there") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    for (int y = 40; y <= 56; ++y) {
        CHECK(sim->things().spawn("Wall", CellPos{60, y, 0}) != kNoEntity);
    }
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 45.5f, 48.5f);
    const Entity colonist = fightColonist(*sim, 75.5f, 48.5f);
    FIGHT_REQUIRE((wolf != kNoEntity && colonist != kNoEntity));
    fightSettle(*sim);
    const bool enraged = sim->animals().enrage(wolf, AnimalTemper::Manhunter, colonist);
    FIGHT_REQUIRE(enraged);
    const Position from = sim->things().registry().get<Position>(wolf);
    float moved = 0.0f;
    for (int i = 0; i < 1800 && !fightInjured(*sim, colonist); ++i) {
        sim->step();
        const Position& at = sim->things().registry().get<Position>(wolf);
        moved = std::max(moved, std::hypot(at.x - from.x, at.y - from.y));
    }
    CHECK(moved > 5.0f);
    CHECK(fightInjured(*sim, colonist));  // it got there
}

TEST_CASE("Animal fights: saving in the middle of a hunt and loading plays on the same") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 40, 40);
    const Entity deer = fightSpawn(*sim, "Deer", 56, 40);
    const Entity boar = fightSpawn(*sim, "WildBoar", 60, 60);
    const Entity colonist = fightColonist(*sim, 62, 60);
    FIGHT_REQUIRE((wolf != kNoEntity && deer != kNoEntity && boar != kNoEntity && colonist != kNoEntity));
    fightSettle(*sim);
    fightAnimal(*sim, wolf).food = 0.0f;
    fightAnimal(*sim, wolf).foodAt = sim->time().seconds;
    sim->animals().enrage(boar, AnimalTemper::Manhunter, colonist);
    sim->stepMany(40);
    FIGHT_REQUIRE((fightAnimal(*sim, wolf).mode == AnimalMode::Chase || fightAnimal(*sim, wolf).mode == AnimalMode::Stalk));
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, defs);
    FIGHT_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.error.empty());
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->animals().stats().hunts == sim->animals().stats().hunts);
    CHECK(saveSim(*loaded.sim) == bytes);
    sim->stepMany(3000);
    loaded.sim->stepMany(3000);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(loaded.sim->animals().stats().meals == sim->animals().stats().meals);
}

TEST_CASE("Animal fights: an armed colonist stands and shoots a wolf at arm's length, and an unarmed one runs for shelter") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 44, 40);
    const Entity armed = fightColonist(*sim, 40, 40, "Gun_AssaultRifle");
    const Entity bare = fightColonist(*sim, 30, 50);
    FIGHT_REQUIRE((wolf != kNoEntity && armed != kNoEntity && bare != kNoEntity));
    sim->things().registry().emplace<Colonist>(armed);  // the alarm calls up colonists
    sim->things().registry().emplace<Colonist>(bare);
    fightSettle(*sim);
    sim->animals().enrage(wolf, AnimalTemper::Hunting, armed);
    // Watched step by step: the rifle's tighter spray (2026-11-24) can drop the wolf, and end the alarm, inside 150 steps.
    bool alarmed = false;
    bool sheltered = false;
    bool fought = false;
    for (int i = 0; i < 150; ++i) {
        sim->stepMany(1);
        alarmed = alarmed || sim->raids().state().alarm;
        // The unarmed colonist is called up as a Shelter; the armed one as a Defender.
        const Fighter* bareFighter = sim->things().registry().try_get<Fighter>(bare);
        const Fighter* armedFighter = sim->things().registry().try_get<Fighter>(armed);
        sheltered = sheltered || (bareFighter != nullptr && bareFighter->mode == FightMode::Shelter);
        fought = fought || (armedFighter != nullptr && armedFighter->mode == FightMode::Fight);
    }
    CHECK(alarmed);
    CHECK(sheltered);
    CHECK(fought);
    sim->stepMany(1500);
    CHECK(fightOut(*sim, wolf));
    CHECK_FALSE(fightDead(*sim, armed));
}

TEST_CASE("Animal fights: an angry animal far off sends nobody unarmed to the shelter until it is close") {
    // One beetle left in the lair turned everybody back who came to help the wounded, for hours (soak, 50 people).
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    entt::registry& reg = sim->things().registry();
    const Entity wolf = fightSpawn(*sim, "TimberWolf", 20, 40);
    const Entity bare = fightColonist(*sim, 55, 40);
    FIGHT_REQUIRE((wolf != kNoEntity && bare != kNoEntity));
    reg.emplace<Colonist>(bare);
    fightSettle(*sim);
    const auto called = [&](float x) {
        for (int i = 0; i < 45; ++i) {
            sim->animals().enrage(wolf, AnimalTemper::Manhunter, bare);
            reg.get<Position>(wolf) = Position{20.5f, 40.5f, 0};
            reg.get<Position>(bare) = Position{x, 40.5f, 0};
            sim->step();
        }
        CHECK(sim->raids().state().alarm);
        return reg.all_of<Fighter>(bare);
    };
    CHECK_FALSE(called(55.5f));  // 35 m
    CHECK(called(35.5f));
    CHECK(called(55.5f));  // once up it stays up, or it would run to and fro
    CHECK_FALSE(called(90.5f));
}

TEST_CASE("Animal fights: a big hunter roars at someone some way off before it charges, not at one beside it, and a shot cuts it short") {
    const auto defs = fightTestDefs();
    for (const char* def : {"Raptor", "Utahraptor", "TRex"}) {
        CAPTURE(def);
        const int roar = static_cast<int>(defs->get(defs->idOf("Things", def)).number("race.roarSteps", 0.0));
        FIGHT_REQUIRE(roar > 30);
        {
            auto sim = fightSim(defs);
            const Entity beast = fightSpawn(*sim, def, 40, 40);
            const Entity pawn = fightColonist(*sim, 65, 40);
            FIGHT_REQUIRE((beast != kNoEntity && pawn != kNoEntity));
            fightSettle(*sim);
            const bool enraged = sim->animals().enrage(beast, AnimalTemper::Manhunter, pawn);  // once: the macro reads its text twice
            FIGHT_REQUIRE(enraged);
            CHECK(fightAnimal(*sim, beast).mode == AnimalMode::Roar);
            const Position from = sim->things().registry().get<Position>(beast);
            sim->stepMany(roar - 5);
            CHECK(fightAnimal(*sim, beast).mode == AnimalMode::Roar);
            CHECK(sim->things().registry().get<Position>(beast).x == doctest::Approx(from.x).epsilon(0.01));  // it stands to roar
            // A save half way through goes on the same.
            const std::vector<uint8_t> bytes = saveSim(*sim);
            SaveLoadResult loaded = loadSim(bytes, defs);
            FIGHT_REQUIRE(loaded.sim != nullptr);
            CHECK(saveSim(*loaded.sim) == bytes);
            sim->stepMany(45);
            loaded.sim->stepMany(45);
            CHECK(loaded.sim->stateHash() == sim->stateHash());
            CHECK((fightAnimal(*sim, beast).mode == AnimalMode::Chase || fightAnimal(*sim, beast).mode == AnimalMode::Fight));
            CHECK(sim->things().registry().get<Position>(beast).x > from.x + 1.0f);
        }
        {
            auto sim = fightSim(defs);
            const Entity beast = fightSpawn(*sim, def, 40, 40);
            const Entity pawn = fightColonist(*sim, 65, 40);
            const Entity close = fightColonist(*sim, 43, 40);
            FIGHT_REQUIRE((beast != kNoEntity && pawn != kNoEntity && close != kNoEntity));
            const bool enraged = sim->animals().enrage(beast, AnimalTemper::Manhunter, close);  // once: the macro reads its text twice
            FIGHT_REQUIRE(enraged);
            CHECK(fightAnimal(*sim, beast).mode == AnimalMode::Chase);
        }
        {
            auto sim = fightSim(defs);
            const Entity beast = fightSpawn(*sim, def, 40, 40);
            const Entity pawn = fightColonist(*sim, 65, 40);
            FIGHT_REQUIRE((beast != kNoEntity && pawn != kNoEntity));
            fightSettle(*sim);
            const bool enraged = sim->animals().enrage(beast, AnimalTemper::Manhunter, pawn);  // once: the macro reads its text twice
            FIGHT_REQUIRE(enraged);
            sim->stepMany(5);
            CHECK(fightAnimal(*sim, beast).mode == AnimalMode::Roar);
            for (int i = 0; i < 3; ++i) {
                fightHurt(*sim, beast, pawn);
            }
            sim->stepMany(2);
            CHECK(fightAnimal(*sim, beast).mode != AnimalMode::Roar);
        }
    }
}

TEST_CASE("Animal fights: a T-rex bites from where its mouth is, a young one from nearer, and the bite hurts") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs);
    const Entity rex = fightSpawn(*sim, "TRex", 40, 40);
    const Entity raptor = fightSpawn(*sim, "Raptor", 70, 70);
    const Entity pawn = fightColonist(*sim, 52, 40);
    FIGHT_REQUIRE((rex != kNoEntity && raptor != kNoEntity && pawn != kNoEntity));
    fightSettle(*sim);
    // Measured on the models (docs/design/animal-fights.md): the mouth when the jaws shut.
    CHECK(sim->melee().reach(rex) == doctest::Approx(3.6f).epsilon(0.02));
    CHECK(sim->melee().reach(raptor) == doctest::Approx(2.0f).epsilon(0.02));
    Health& body = sim->things().registry().get<Health>(rex);
    const float grown = body.stageHp;
    body.stageHp = 0.3f;
    CHECK(sim->melee().reach(rex) < 2.5f);
    body.stageHp = grown;
    sim->submit(DraftCommand{pawn, true});  // it stands its ground instead of running for shelter
    const bool enraged = sim->animals().enrage(rex, AnimalTemper::Manhunter, pawn);  // once: the macro reads its text twice
    FIGHT_REQUIRE(enraged);
    sim->things().registry().emplace<Grab>(rex).readyAt = 1000000;  // this is about its bite: the grab has its own tests
    float bitFrom = 0.0f;
    for (int i = 0; i < 1500 && !fightInjured(*sim, pawn); ++i) {
        bitFrom = fightDistance(*sim, rex, pawn);
        sim->step();
    }
    CHECK(fightInjured(*sim, pawn));
    CHECK(bitFrom > 2.0f);
    CHECK(bitFrom < 5.2f);
}

TEST_CASE("Animal fights: a raptor springs at someone from a few metres off, knocks them down, and bites them there") {
    const auto defs = fightTestDefs();
    for (const char* def : {"Raptor", "Utahraptor"}) {
        CAPTURE(def);
        auto sim = fightSim(defs);
        entt::registry& reg = sim->things().registry();
        const Entity raptor = fightSpawn(*sim, def, 40, 40);
        const Entity pawn = fightColonist(*sim, 54, 40);
        FIGHT_REQUIRE((raptor != kNoEntity && pawn != kNoEntity));
        fightSettle(*sim);
        sim->submit(DraftCommand{pawn, true});  // it stands its ground
        const bool enraged = sim->animals().enrage(raptor, AnimalTemper::Manhunter, pawn);
        FIGHT_REQUIRE(enraged);
        int springs = 0;
        int downs = 0;
        int inAir = 0;
        float from = 0.0f;
        float to = 0.0f;
        bool wasUp = false;
        bool bitDown = false;
        bool saved = false;
        for (int i = 0; i < 400; ++i) {
            sim->step();
            const bool up = sim->fighters().pouncing(raptor);
            if (up && !wasUp) {
                ++springs;
                from = fightDistance(*sim, raptor, pawn);
                Snapshot shown;
                sim->writeSnapshot(shown);
                const ThingView* view = shown.find(raptor);
                CHECK((view != nullptr && view->pouncing && view->meleeTarget == pawn));
            }
            if (!up && wasUp && springs == 1) {
                to = fightDistance(*sim, raptor, pawn);
                CHECK(reg.all_of<KnockedDown>(pawn));
            }
            inAir += up && springs == 1 ? 1 : 0;
            wasUp = up;
            for (const Event& ev : sim->events()) {
                downs += ev.type == EventType::PawnKnockedDown && ev.thing == pawn && ev.message == "poise" ? 1 : 0;
                bitDown = bitDown || (ev.type == EventType::MeleeHit && ev.target == pawn && reg.valid(pawn) && reg.all_of<KnockedDown>(pawn));
            }
            if (inAir == 5 && !saved) {
                saved = true;  // a save in the middle of the leap goes on the same
                const std::vector<uint8_t> bytes = saveSim(*sim);
                SaveLoadResult loaded = loadSim(bytes, defs);
                FIGHT_REQUIRE(loaded.sim != nullptr);
                CHECK(saveSim(*loaded.sim) == bytes);
                auto ahead = loadSim(bytes, defs);
                loaded.sim->stepMany(60);
                ahead.sim->stepMany(60);
                CHECK(loaded.sim->stateHash() == ahead.sim->stateHash());
            }
        }
        MESSAGE(def, ": springs ", springs, ", first from ", from, " m to ", to, " m in ", inAir, " steps, knockdowns ", downs);
        CHECK(springs >= 1);
        CHECK(springs <= 2);  // not again before its cooldown
        CHECK(from > 2.5f);
        CHECK(to < 3.2f);
        CHECK(inAir >= 8);
        CHECK(downs >= 1);
        CHECK(bitDown);
    }
}

TEST_CASE("Animal fights: big hive insects round one person keep out of each other, and still reach it") {
    const auto defs = fightTestDefs();
    auto sim = fightSim(defs, 12);
    std::vector<Entity> people;
    for (int i = 0; i < 3; ++i) {
        people.push_back(fightColonist(*sim, 47.5f + static_cast<float>(i), 47.5f));
        FIGHT_REQUIRE(people.back() != kNoEntity);
    }
    struct Bug {
        Entity entity = kNoEntity;
        float ahead = 0.0f, side = 0.0f;
    };
    std::vector<Bug> bugs;
    const char* kinds[] = {"Megaspider", "Chitinid_Ravager", "Spelopede"};
    for (int i = 0; i < 9; ++i) {
        const char* kind = kinds[i % 3];
        const Entity e = fightSpawn(*sim, kind, 36.5f + 3.5f * static_cast<float>(i % 3), 56.5f + 3.5f * static_cast<float>(i / 3));
        FIGHT_REQUIRE(e != kNoEntity);
        const Def& def = defs->get(defs->idOf("Things", kind));
        bugs.push_back({e, static_cast<float>(def.number("race.bodyAheadM", 0.0)), static_cast<float>(def.number("race.bodySideM", 0.0))});
        FIGHT_REQUIRE(bugs.back().ahead > 0.5f);
    }
    fightSettle(*sim);
    for (size_t i = 0; i < bugs.size(); ++i) {
        sim->animals().enrage(bugs[i].entity, AnimalTemper::Manhunter, people[i % 3]);
    }
    const entt::registry& reg = sim->things().registry();
    const auto towards = [&](const Bug& b, float dx, float dy, float d) {
        const Posture& p = reg.get<Posture>(b.entity);
        const float len = std::max(1.0e-4f, std::hypot(p.facingX, p.facingY));
        return std::hypot((dx * p.facingX + dy * p.facingY) / (len * d) * b.ahead, (dy * p.facingX - dx * p.facingY) / (len * d) * b.side);
    };
    float worst = 0.0f;
    int deep = 0, pairs = 0;
    bool bitten = false;
    for (int step = 0; step < 700; ++step) {
        sim->step();
        for (const Entity person : people) {
            bitten = bitten || fightDead(*sim, person) || fightInjured(*sim, person);
        }
        for (size_t i = 0; i < bugs.size(); ++i) {
            for (size_t j = i + 1; j < bugs.size(); ++j) {
                if (fightOut(*sim, bugs[i].entity) || fightOut(*sim, bugs[j].entity)) {
                    continue;
                }
                const Position& a = reg.get<Position>(bugs[i].entity);
                const Position& b = reg.get<Position>(bugs[j].entity);
                const float dx = b.x - a.x, dy = b.y - a.y;
                const float d = std::max(1.0e-3f, std::hypot(dx, dy));
                const float into = towards(bugs[i], dx, dy, d) + towards(bugs[j], dx, dy, d) - d;
                ++pairs;
                worst = std::max(worst, into);
                deep += into > 0.35f ? 1 : 0;
            }
        }
    }
    INFO("deepest ", worst, " m, deep ", deep, " of ", pairs);
    CHECK(bitten);
    CHECK(pairs > 1000);
    CHECK(deep * 200 < pairs);  // for a moment as one turns, at most
}
