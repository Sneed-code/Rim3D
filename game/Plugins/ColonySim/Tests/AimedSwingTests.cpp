// A swing where the player clicked (sneed 2026-12-27; docs/design/lock-on.md "Swinging where you click").
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Health.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Melee.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Souls.h"
#include "ColonySim/Things.h"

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

#define AIMED_REQUIRE(...)                                    \
    do {                                                      \
        const bool aimedOk_ = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(aimedOk_, #__VA_ARGS__);                \
        if (!aimedOk_) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> aimedTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
        namespace fs = std::filesystem;
        const fs::path root = fs::path(COLONY_DATA_DIR);
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                files.push_back(entry.path());
            }
        }
        std::sort(files.begin(), files.end());
        const auto read = [](const fs::path& file) {
            std::ifstream in(file, std::ios::binary);
            std::stringstream text;
            text << in.rdbuf();
            return text.str();
        };
        std::vector<DefSource> sources;
        for (const fs::path& file : files) {
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), read(file)});
        }
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::build(sources, read(root / "tuning.json"), *db, errors);
        return db;
    }();
    return defs;
}

std::unique_ptr<Sim> aimedTestSim(uint64_t seed) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = 64;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, aimedTestDefs());
}

Entity aimedTestPawn(Sim& sim, float x, float y, const char* weapon = nullptr) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    return pawn;
}

void aimedTestFace(Sim& sim, Entity pawn, float x, float y) {
    Posture& p = sim.things().registry().get<Posture>(pawn);
    p.facingX = x;
    p.facingY = y;
}

// The player's colonist, facing east.
Entity aimedTestHero(Sim& sim, float x, float y, const char* weapon) {
    const Entity hero = aimedTestPawn(sim, x, y, weapon);
    sim.things().registry().emplace<Colonist>(hero);
    sim.jobs().addWorker(hero);
    sim.submit(ControlPawnCommand{hero});
    sim.step();
    aimedTestFace(sim, hero, 1.0f, 0.0f);
    return hero;
}

const Snapshot& aimedTestSnapshot(const Sim& sim) {
    static Snapshot view;
    sim.writeSnapshot(view);
    return view;
}

const Melee& aimedTestMelee(Sim& sim, Entity pawn) { return sim.things().registry().get<Melee>(pawn); }

float aimedTestOff(Sim& sim, Entity pawn, float x, float y) {
    const Posture& p = sim.things().registry().get<Posture>(pawn);
    const float dot = (p.facingX * x + p.facingY * y) / std::hypot(x, y);
    return std::acos(std::clamp(dot, -1.0f, 1.0f)) * 180.0f / 3.14159265f;
}

MeleeCommand aimedTestPress(Entity hero, float x, float y) {
    MeleeCommand press;
    press.pawn = hero;
    press.aimX = x;
    press.aimY = y;
    return press;
}

}  // namespace

TEST_CASE("AimedSwing: the body comes round to the click fast but not at once, and stays there through the swing, whatever way it runs") {
    struct Way {
        const char* weapon;
        bool heavy, running, thrust;
    };
    const Way ways[] = {{"Melee_Gladius", false, false, false}, {"Melee_Gladius", true, false, false}, {"Melee_Gladius", false, true, false},
                        {"Melee_Spear", false, false, false},   {"Melee_Spear", false, false, true},   {"Melee_Longsword", false, false, false},
                        {"Melee_Club", false, false, false},    {"Melee_Knife", false, false, false},  {"Melee_Zeushammer", false, false, false},
                        {nullptr, false, false, false}};
    uint64_t seed = 100;
    for (const Way& way : ways) {
        for (const float degrees : {-90.0f, 135.0f, 180.0f}) {
            CAPTURE(way.weapon);
            CAPTURE(way.heavy);
            CAPTURE(way.running);
            CAPTURE(way.thrust);
            CAPTURE(degrees);
            auto sim = aimedTestSim(++seed);
            const Entity hero = aimedTestHero(*sim, 30.5f, 30.5f, way.weapon);
            const auto run = [&] {  // the keys: east, all the way through
                const Position& at = sim->things().registry().get<Position>(hero);
                sim->submit(DirectMoveCommand{hero, at.x + 0.15f, at.y});
            };
            for (int s = 0; s < 6; ++s) {
                run();
                sim->step();
            }
            const float x = std::cos(degrees * 3.14159265f / 180.0f);
            const float y = std::sin(degrees * 3.14159265f / 180.0f);
            MeleeCommand press = aimedTestPress(hero, 5.0f * x, 5.0f * y);
            press.heavy = way.heavy;
            press.running = way.running;
            press.thrust = way.thrust;
            sim->submit(press);
            float off = aimedTestOff(*sim, hero, x, y);
            float fastest = 0.0f;
            int windup = 0;
            int recovery = 0;
            for (int s = 0; s < 200; ++s) {
                run();
                sim->step();
                const Melee& m = aimedTestMelee(*sim, hero);
                if (m.phase == MeleePhase::Ready) {
                    break;
                }
                const float nowOff = aimedTestOff(*sim, hero, x, y);
                fastest = std::max(fastest, std::fabs(off - nowOff));
                off = nowOff;
                if (m.phase == MeleePhase::Windup) {
                    ++windup;
                    CHECK(aimedTestSnapshot(*sim).find(hero)->meleeAimed);
                    if (m.committed) {
                        CHECK(off < 1.0f);
                    }
                } else {
                    ++recovery;
                    CHECK(off < 1.0f);
                }
            }
            CHECK(windup > 0);
            CHECK(recovery > 0);
            CHECK(fastest <= sim->melee().rules().aimTurnDegrees / 30.0f + 0.5f);
            CHECK_FALSE(aimedTestSnapshot(*sim).find(hero)->meleeAimed);
        }
    }
}

TEST_CASE("AimedSwing: it strikes the man clicked at behind the player, and nobody off to the side of the click") {
    for (const char* weapon : {"Melee_Gladius", "Melee_Longsword", "Melee_Club"}) {
        CAPTURE(weapon);
        auto sim = aimedTestSim(7);
        const Entity hero = aimedTestHero(*sim, 30.5f, 30.5f, weapon);
        const Entity behind = aimedTestPawn(*sim, 29.3f, 30.5f);
        const Entity beside = aimedTestPawn(*sim, 30.5f, 31.7f);
        sim->submit(SetFactionCommand{behind, 2});
        sim->things().registry().get_or_emplace<Melee>(behind).noDefendUntil = 1'000'000'000;  // (he doesn't dodge it)
        sim->submit(SetFactionCommand{beside, 2});
        sim->submit(aimedTestPress(hero, -1.0f, 0.1f));
        sim->step();
        CHECK(aimedTestMelee(*sim, hero).target == behind);
        CHECK(aimedTestOff(*sim, hero, -1.0f, 0.0f) > 100.0f);  // still coming round
        bool struck = false;
        for (int s = 0; s < 80 && !struck; ++s) {
            sim->step();
            for (const Event& e : sim->events()) {
                struck = struck || (e.type == EventType::MeleeHit && e.message == "hit" && e.thing == hero && e.target == behind);
            }
        }
        CHECK(struck);

        // Clicked at nobody, between the two: straight that way.
        auto open = aimedTestSim(8);
        const Entity other = aimedTestHero(*open, 30.5f, 30.5f, weapon);
        const Entity side = aimedTestPawn(*open, 30.5f, 31.7f);
        open->submit(SetFactionCommand{side, 2});
        open->submit(aimedTestPress(other, 1.0f, 1.0f));
        open->step();
        CHECK(aimedTestMelee(*open, other).target == kNoEntity);
    }
}

TEST_CASE("AimedSwing: a swing under way doesn't follow the mouse; the next of the combo goes the new way") {
    auto sim = aimedTestSim(9);
    const Entity hero = aimedTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    sim->submit(aimedTestPress(hero, 0.0f, 1.0f));
    sim->step();
    for (int s = 0; s < 80 && aimedTestMelee(*sim, hero).phase != MeleePhase::Recovery; ++s) {
        sim->step();
    }
    sim->submit(aimedTestPress(hero, 0.0f, -1.0f));  // kept for the chain
    sim->step();
    int before = 0;
    for (int s = 0; s < 80 && aimedTestMelee(*sim, hero).phase == MeleePhase::Recovery; ++s) {
        CHECK(aimedTestOff(*sim, hero, 0.0f, 1.0f) < 1.0f);
        ++before;
        sim->step();
    }
    CHECK(before > 0);
    AIMED_REQUIRE(aimedTestMelee(*sim, hero).phase == MeleePhase::Windup);
    CHECK(aimedTestMelee(*sim, hero).combo == 1);
    for (int s = 0; s < 80 && aimedTestMelee(*sim, hero).phase == MeleePhase::Windup; ++s) {
        sim->step();
    }
    CHECK(aimedTestOff(*sim, hero, 0.0f, -1.0f) < 1.0f);
}

TEST_CASE("AimedSwing: locked on, the lock has the say; and nobody but the player swings by a click") {
    auto sim = aimedTestSim(10);
    const Entity hero = aimedTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    const Entity foe = aimedTestPawn(*sim, 31.7f, 30.5f);
    sim->submit(SetFactionCommand{foe, 2});
    FocusCommand lock;
    lock.pawn = hero;
    lock.target = foe;
    lock.mode = FocusMode::Set;
    sim->submit(lock);
    sim->submit(aimedTestPress(hero, -1.0f, 0.0f));
    sim->step();
    CHECK(aimedTestMelee(*sim, hero).target == foe);
    CHECK_FALSE(aimedTestMelee(*sim, hero).aimed());

    MeleeCommand other = aimedTestPress(foe, 0.0f, 1.0f);
    other.target = hero;
    sim->submit(other);
    sim->step();
    AIMED_REQUIRE(sim->things().registry().all_of<Melee>(foe));
    CHECK_FALSE(aimedTestMelee(*sim, foe).aimed());
}

TEST_CASE("AimedSwing: the man clicked at dies or leaves the map while the body turns to him") {
    for (const bool gone : {false, true}) {
        CAPTURE(gone);
        auto sim = aimedTestSim(11);
        const Entity hero = aimedTestHero(*sim, 30.5f, 30.5f, "Melee_Longsword");
        const Entity foe = aimedTestPawn(*sim, 29.3f, 30.5f);
        sim->submit(SetFactionCommand{foe, 2});
        sim->submit(aimedTestPress(hero, -1.0f, 0.0f));
        sim->step();
        sim->step();
        AIMED_REQUIRE(aimedTestMelee(*sim, hero).target == foe);
        if (gone) {
            sim->things().despawn(foe);  // boards a vehicle, is carried off: alive, but no place on the map
        } else {
            sim->things().destroy(foe);
        }
        for (int s = 0; s < 100; ++s) {
            sim->step();
        }
        CHECK(aimedTestMelee(*sim, hero).phase == MeleePhase::Ready);
        CHECK(aimedTestOff(*sim, hero, -1.0f, 0.0f) < 1.0f);
    }
}

TEST_CASE("AimedSwing: half way round it comes back from a save, and its press from a replay") {
    auto sim = aimedTestSim(12);
    const Entity hero = aimedTestHero(*sim, 30.5f, 30.5f, "Melee_Gladius");
    sim->submit(aimedTestPress(hero, -1.0f, 0.2f));
    sim->step();
    sim->step();
    CHECK(aimedTestOff(*sim, hero, -1.0f, 0.2f) > 20.0f);
    SaveLoadResult result = loadSim(saveSim(*sim), aimedTestDefs());
    AIMED_REQUIRE(result.sim != nullptr);
    CHECK(result.sim->stateHash() == sim->stateHash());
    for (int s = 0; s < 40; ++s) {
        sim->step();
        result.sim->step();
    }
    CHECK(result.sim->stateHash() == sim->stateHash());

    Replay back;
    std::string error;
    AIMED_REQUIRE(readReplay(writeReplay(recordReplay(*sim)), back, error));
    bool found = false;
    for (const auto& logged : back.commands) {
        if (const auto* press = std::get_if<MeleeCommand>(&logged.command)) {
            found = found || (press->aimX == -1.0f && press->aimY == doctest::Approx(0.2f));
        }
    }
    CHECK(found);
}
