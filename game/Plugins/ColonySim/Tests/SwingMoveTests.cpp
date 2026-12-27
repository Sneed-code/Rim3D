// Moving while attacking, off, slow or free (sneed 2026-12-27; docs/design/lock-on.md "Moving while attacking").
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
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

#define SWINGMOVE_REQUIRE(...)                                    \
    do {                                                          \
        const bool swingMoveOk_ = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(swingMoveOk_, #__VA_ARGS__);                \
        if (!swingMoveOk_) {                                      \
            return;                                               \
        }                                                         \
    } while (0)

namespace {

constexpr float kSwingMovePace = 0.2f;  // metres a step: 6 m/s, the run

std::shared_ptr<const DefDatabase> swingMoveDefs() {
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

Entity swingMovePawn(Sim& sim, float x, float y, const char* weapon = nullptr) {
    const Entity pawn = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    if (weapon != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", weapon)));
    }
    return pawn;
}

const Snapshot& swingMoveSnapshot(const Sim& sim) {
    static Snapshot view;
    sim.writeSnapshot(view);
    return view;
}

struct SwingMoveScene {
    std::unique_ptr<Sim> sim;
    Entity hero = kNoEntity;

    // The player's colonist at 30.5, 30.5, facing east.
    SwingMoveScene(uint64_t seed, SwingMove mode, const char* weapon) {
        SimSettings settings;
        settings.seed = seed;
        settings.mapSize = 64;
        settings.flatMap = true;
        sim = std::make_unique<Sim>(settings, swingMoveDefs());
        hero = swingMovePawn(*sim, 30.5f, 30.5f, weapon);
        sim->things().registry().emplace<Colonist>(hero);
        sim->jobs().addWorker(hero);
        sim->submit(ControlPawnCommand{hero});
        sim->submit(SetCombatOptionsCommand{true, mode});
        sim->step();
        Posture& p = sim->things().registry().get<Posture>(hero);
        p.facingX = 1.0f;
        p.facingY = 0.0f;
    }
    const Position& at(Entity e) const { return sim->things().registry().get<Position>(e); }
    const Melee& melee() const { return sim->things().registry().get<Melee>(hero); }
    // An enemy who looks at the hero (from behind it would be a backstab).
    Entity foe(float x, float y, const char* weapon = nullptr) {
        const Entity e = swingMovePawn(*sim, x, y, weapon);
        sim->submit(SetFactionCommand{e, 2});
        Posture& p = sim->things().registry().get<Posture>(e);
        p.facingX = at(hero).x < x ? -1.0f : 1.0f;
        p.facingY = 0.0f;
        return e;
    }
    void walk(float dx, float dy) { sim->submit(DirectMoveCommand{hero, at(hero).x + dx, at(hero).y + dy}); }
    void swing(bool heavy = false) {
        MeleeCommand press;
        press.pawn = hero;
        press.heavy = heavy;
        sim->submit(press);
    }
};

// One swing at nobody with a key held sideways (+y, across the swing, so its own step doesn't count): metres walked in
// each part, and the steps each took.
struct SwingMoveRun {
    float windup = 0.0f, blow = 0.0f, early = 0.0f, late = 0.0f;
    int windupSteps = 0, blowSteps = 0, recoverySteps = 0;
    float pace() const { return windupSteps > 0 ? windup / static_cast<float>(windupSteps) : 0.0f; }
};

SwingMoveRun swingMoveRun(SwingMove mode, const char* weapon, bool heavy, uint64_t seed = 5) {
    SwingMoveScene scene(seed, mode, weapon);
    // A foe before it holds the swing's way east (with nobody the walk would turn it).
    const Entity foe = scene.foe(31.9f, 30.5f);
    scene.swing(heavy);
    SwingMoveRun out;
    bool started = false;
    for (int s = 0; s < 250; ++s) {
        const float x = scene.at(scene.hero).x;
        const float y = scene.at(scene.hero).y;
        // Across the line to the foe, the way it stands now.
        const float fx = scene.at(foe).x - x;
        const float fy = scene.at(foe).y - y;
        const float d = std::max(0.01f, std::hypot(fx, fy));
        const bool committed = started && scene.melee().committed;
        scene.walk(-fy / d * kSwingMovePace, fx / d * kSwingMovePace);
        scene.sim->step();
        const Melee& m = scene.melee();
        if (m.phase == MeleePhase::Ready) {
            if (started) {
                break;
            }
            continue;
        }
        const float moved = std::fabs((scene.at(scene.hero).x - x) * -fy / d + (scene.at(scene.hero).y - y) * fx / d);
        if (!started) {
            started = true;
            continue;
        }
        if (m.phase == MeleePhase::Windup) {
            (committed ? out.blow : out.windup) += moved;
            ++(committed ? out.blowSteps : out.windupSteps);
        } else {
            ++out.recoverySteps;
            (out.recoverySteps <= m.recoverySteps / 5 ? out.early : out.late) += moved;
        }
    }
    return out;
}

}  // namespace

TEST_CASE("SwingMove: off, the keys do nothing through an attack, as before") {
    for (const bool heavy : {false, true}) {
        const SwingMoveRun run = swingMoveRun(SwingMove::Off, "Melee_Gladius", heavy);
        SWINGMOVE_REQUIRE(run.windupSteps > 0);
        CHECK(run.windup < 0.15f);
        CHECK(run.blow < 0.15f);
    }
}

TEST_CASE("SwingMove: slow walks through the wind-up, plants for the blow, comes slowly out of it; heavy weapons hardly") {
    const SwingMoveRun light = swingMoveRun(SwingMove::Slow, "Melee_Gladius", false);
    const SwingMoveRun strong = swingMoveRun(SwingMove::Slow, "Melee_Gladius", true);
    const SwingMoveRun hammer = swingMoveRun(SwingMove::Slow, "Melee_Zeushammer", false);
    const SwingMoveRun slam = swingMoveRun(SwingMove::Slow, "Melee_Zeushammer", true);
    SWINGMOVE_REQUIRE(light.windupSteps > 0);
    SWINGMOVE_REQUIRE(slam.windupSteps > 0);
    CHECK(light.pace() > 0.3f * kSwingMovePace);
    CHECK(light.pace() < 0.5f * kSwingMovePace);
    CHECK(strong.pace() < 0.7f * light.pace());
    CHECK(hammer.pace() < strong.pace());
    CHECK(slam.pace() < 0.1f * kSwingMovePace);
    for (const SwingMoveRun* run : {&light, &strong, &hammer, &slam}) {
        CHECK(run->blowSteps > 0);
        CHECK(run->blow < 0.1f);
        CHECK(run->early < 0.25f);
    }
    CHECK(light.late > light.early);
    // The key held, a light swing is left sooner than with the setting off, a slam hardly.
    CHECK(light.recoverySteps < swingMoveRun(SwingMove::Off, "Melee_Gladius", false).recoverySteps);
    CHECK(slam.recoverySteps >= light.recoverySteps);
}

TEST_CASE("SwingMove: free keeps the full pace all the way through") {
    const SwingMoveRun run = swingMoveRun(SwingMove::Free, "Melee_Longsword", false);
    SWINGMOVE_REQUIRE(run.windupSteps > 0);
    CHECK(run.pace() > 0.85f * kSwingMovePace);
    SWINGMOVE_REQUIRE(run.blowSteps > 0);
    CHECK(run.blow / static_cast<float>(run.blowSteps) > 0.8f * kSwingMovePace);
}

TEST_CASE("SwingMove: a swing at nobody can be steered until its line is fixed, not after") {
    SwingMoveScene scene(6, SwingMove::Slow, "Melee_Longsword");
    scene.swing();
    float fastest = 0.0f;
    float held = -10.0f;
    float last = 0.0f;
    for (int s = 0; s < 200; ++s) {
        // North through the wind-up, west once the line is fixed.
        const bool fixed = s > 1 && scene.melee().committed;
        scene.walk(fixed ? -kSwingMovePace : 0.0f, fixed ? 0.0f : kSwingMovePace);
        scene.sim->step();
        if (s > 1 && scene.melee().phase == MeleePhase::Ready) {
            break;
        }
        const Posture& p = scene.sim->things().registry().get<Posture>(scene.hero);
        const float way = std::atan2(p.facingY, p.facingX);
        fastest = std::max(fastest, std::fabs(way - last));
        last = way;
        if (fixed && held < -5.0f) {
            held = way;
        } else if (fixed) {
            CHECK(std::fabs(way - held) < 0.02f);
        }
    }
    CHECK(held > 0.6f);  // well round to the north
    CHECK(fastest <= scene.sim->melee().souls().moveTurnDegrees / 30.0f * 3.1416f / 180.0f + 0.01f);
}

TEST_CASE("SwingMove: nobody walks through a wall, a foe or past the attack's room") {
    for (const SwingMove mode : {SwingMove::Slow, SwingMove::Free}) {
        CAPTURE(static_cast<int>(mode));
        SwingMoveScene scene(7, mode, "Melee_Gladius");
        const Entity foe = scene.foe(31.9f, 30.5f);
        scene.swing();
        float nearest = 10.0f;
        for (int s = 0; s < 60; ++s) {
            scene.walk(kSwingMovePace, 0.0f);
            scene.sim->step();
            if (scene.melee().phase == MeleePhase::Windup) {
                nearest = std::min(nearest, std::hypot(scene.at(foe).x - scene.at(scene.hero).x, scene.at(foe).y - scene.at(scene.hero).y));
            }
        }
        CHECK(nearest > 0.7f);

        SwingMoveScene edge(8, mode, "Melee_Gladius");
        for (int y = 28; y <= 33; ++y) {
            edge.sim->things().spawn("Wall", CellPos{32, y, 0});
        }
        edge.sim->step();
        edge.swing();
        int swinging = 0;
        for (int s = 0; s < 120; ++s) {
            edge.walk(kSwingMovePace, 0.0f);
            edge.sim->step();
            if (!edge.sim->melee().swingWalks(edge.hero)) {
                break;  // (out of the swing the same key climbs the wall)
            }
            ++swinging;
            CHECK(edge.at(edge.hero).x < 32.0f);
        }
        CHECK(swinging > 10);
    }
}

TEST_CASE("SwingMove: aiming ahead reaches a man walking off that the plain swing misses, and has its limit") {
    struct Result {
        bool hit = false;
        float lead = 0.0f;
        float moved = 0.0f;
    };
    // A man ordered to walk straight away (3 m/s and more once under way) as she swings at him; `key`: her own walk after him.
    const auto swing = [](SwingMove mode, float from, float key) {
        SwingMoveScene scene(20, mode, "Melee_Gladius");
        const Entity man = swingMovePawn(*scene.sim, from, 30.5f);
        entt::registry& reg = scene.sim->things().registry();
        reg.emplace<Colonist>(man);
        scene.sim->jobs().addWorker(man);
        scene.sim->submit(DraftCommand{man, true});
        scene.sim->step();
        reg.get<Position>(man).x = from;
        reg.get<Posture>(man).facingX = -1.0f;
        reg.get<Posture>(man).facingY = 0.0f;
        scene.sim->submit(MoveOrderCommand{man, CellPos{50, 30, 0}});
        MeleeCommand press;
        press.pawn = scene.hero;
        press.target = man;
        scene.sim->submit(press);
        Result out;
        for (int s = 0; s < 60; ++s) {
            scene.walk(key, 0.0f);
            scene.sim->step();
            for (const Event& e : scene.sim->events()) {
                out.hit = out.hit || (e.type == EventType::MeleeHit && e.message == "hit" && e.thing == scene.hero && e.target == man);
            }
            if (scene.melee().phase != MeleePhase::Windup) {
                break;
            }
            out.lead = std::max(out.lead, scene.melee().leadUsed);
            out.moved = scene.at(scene.hero).x - 30.5f;
        }
        return out;
    };
    const float most = static_cast<float>(swingMoveDefs()->find("Rules", "SoulsRules")->number("leadMost", 0.0));
    const Result plain = swing(SwingMove::Off, 31.2f, 0.0f);
    const Result ahead = swing(SwingMove::Slow, 31.2f, 0.0f);
    CHECK_FALSE(plain.hit);
    CHECK(plain.lead == 0.0f);
    CHECK(ahead.lead > 0.3f);
    CHECK(ahead.moved > plain.moved + 0.3f);
    // One already off at a run she only gets by walking after him too.
    const Result far = swing(SwingMove::Slow, 31.7f, 0.0f);
    CHECK_FALSE(far.hit);
    CHECK(far.lead <= most + 0.001f);
    CHECK(far.moved <= plain.moved + most + 0.05f);
    CHECK(swing(SwingMove::Slow, 31.7f, kSwingMovePace).hit);
    CHECK(swing(SwingMove::Free, 31.7f, kSwingMovePace).hit);
    CHECK_FALSE(swing(SwingMove::Off, 31.7f, kSwingMovePace).hit);
    // Backing off herself, nothing pulls her after him.
    CHECK(swing(SwingMove::Slow, 31.7f, -kSwingMovePace).lead < 0.1f);
}

TEST_CASE("SwingMove: a roll after the line is fixed still gets away") {
    SwingMoveScene scene(30, SwingMove::Slow, "Melee_Gladius");
    const Entity foe = scene.foe(31.7f, 30.5f);
    scene.swing();
    bool rolled = false;
    for (int s = 0; s < 60; ++s) {
        scene.sim->step();
        if (!rolled && scene.melee().phase == MeleePhase::Windup && scene.melee().committed) {
            rolled = scene.sim->combat().dodgeRoll(foe, 0.0f, 1.0f, nullptr, true);
        }
        for (const Event& e : scene.sim->events()) {
            CHECK_FALSE((e.type == EventType::MeleeHit && e.message == "hit" && e.thing == scene.hero && e.target == foe));
        }
    }
    CHECK(rolled);
}

TEST_CASE("SwingMove: only the player's; locked on it circles the target") {
    SwingMoveScene scene(40, SwingMove::Free, "Melee_Gladius");
    const Entity foe = scene.foe(32.0f, 30.5f, "Melee_Gladius");
    MeleeCommand theirs;
    theirs.pawn = foe;
    theirs.target = scene.hero;
    scene.sim->submit(theirs);
    FocusCommand lock;
    lock.pawn = scene.hero;
    lock.target = foe;
    lock.mode = FocusMode::Set;
    scene.sim->submit(lock);
    scene.swing();
    scene.sim->step();
    CHECK_FALSE(scene.sim->melee().swingWalks(foe));
    CHECK(scene.sim->melee().swingWalks(scene.hero));
    CHECK(swingMoveSnapshot(*scene.sim).find(scene.hero)->meleeWalks);
}

TEST_CASE("SwingMove: a walk under a swing comes back the same from a save, and the setting from a replay") {
    SwingMoveScene scene(50, SwingMove::Slow, "Melee_Gladius");
    scene.foe(32.1f, 30.5f);
    scene.swing();
    for (int s = 0; s < 4; ++s) {
        scene.walk(0.0f, kSwingMovePace);
        scene.sim->step();
    }
    scene.sim->submit(SetCombatOptionsCommand{true, SwingMove::Free});  // waiting in the save
    SaveLoadResult result = loadSim(saveSim(*scene.sim), swingMoveDefs());
    SWINGMOVE_REQUIRE(result.sim != nullptr);
    CHECK(result.sim->stateHash() == scene.sim->stateHash());
    for (int s = 0; s < 40; ++s) {
        const Position& p = scene.at(scene.hero);
        const DirectMoveCommand move{scene.hero, p.x, p.y + kSwingMovePace};
        scene.sim->submit(move);
        result.sim->submit(move);
        scene.sim->step();
        result.sim->step();
        CHECK(result.sim->stateHash() == scene.sim->stateHash());
    }
    CHECK(result.sim->combat().swingMove() == SwingMove::Free);

    Replay back;
    std::string error;
    SWINGMOVE_REQUIRE(readReplay(writeReplay(recordReplay(*scene.sim)), back, error));
    bool found = false;
    for (const auto& logged : back.commands) {
        if (const auto* options = std::get_if<SetCombatOptionsCommand>(&logged.command)) {
            found = found || options->swingMove == SwingMove::Slow;
        }
    }
    CHECK(found);
}
