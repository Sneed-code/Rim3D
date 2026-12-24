// The RTS command layer (docs/design/squads.md): squads, control groups, formations, goals and squad morale.
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Squads.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

using namespace colony;

#define SQUAD_REQUIRE(...)     \
    do {                       \
        CHECK(__VA_ARGS__);    \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> squadTestDefs() {
    static const std::shared_ptr<const DefDatabase> defs = [] {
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
            sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), text.str()});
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
    }();
    return defs;
}

std::unique_ptr<Sim> squadTestSim(int size = 128) {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = size;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, squadTestDefs());
}

Entity squadTestPawn(Sim& sim, int x, int y, const char* gun = "Gun_AssaultRifle") {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    if (gun != nullptr) {
        sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", gun)));
    }
    return pawn;
}

void squadTestHeal(Sim& sim, Entity pawn) {
    sim.things().registry().replace<Health>(pawn, Health{});
    sim.health().refresh(pawn);
    sim.things().registry().remove<Stamina, PoiseMeter>(pawn);
}

SquadCommand squadOrder(const std::vector<Entity>& pawns, SquadGoal goal, CellPos cell, Formation formation = Formation::Line) {
    SquadCommand c;
    c.action = SquadAction::Order;
    c.pawns = pawns;
    c.goal = static_cast<uint8_t>(goal);
    c.cell = cell;
    c.formation = static_cast<uint8_t>(formation);
    return c;
}

SquadCommand squadSwitch(bool on) {
    SquadCommand c;
    c.action = on ? SquadAction::Enable : SquadAction::Disable;
    return c;
}

bool squadFailed(const Sim& sim) {
    return std::any_of(sim.events().begin(), sim.events().end(), [](const Event& e) { return e.type == EventType::CommandFailed; });
}

CellPos squadCell(Sim& sim, Entity pawn) {
    return cellOf(sim.things().registry().get<Position>(pawn));
}

}  // namespace

TEST_CASE("Squads: every formation gives each of any number of members its own place, centred on the squad") {
    SquadRules rules;
    std::vector<float> xy;
    for (const Formation f : {Formation::Loose, Formation::Line, Formation::Column, Formation::Wedge, Formation::Box}) {
        for (const int n : {1, 7, 25, 26, 120, 400}) {
            SquadSystem::offsets(rules, f, 0.0f, n, xy);
            SQUAD_REQUIRE(xy.size() == static_cast<size_t>(n) * 2);
            float mx = 0.0f;
            float my = 0.0f;
            std::set<std::pair<int, int>> cells;
            for (int i = 0; i < n; ++i) {
                mx += xy[static_cast<size_t>(i) * 2];
                my += xy[static_cast<size_t>(i) * 2 + 1];
                cells.insert({static_cast<int>(std::lround(xy[static_cast<size_t>(i) * 2] * 10.0f)),
                              static_cast<int>(std::lround(xy[static_cast<size_t>(i) * 2 + 1] * 10.0f))});
            }
            CHECK(std::abs(mx / static_cast<float>(n)) < 0.01f);
            CHECK(std::abs(my / static_cast<float>(n)) < 0.01f);
            CHECK(cells.size() == static_cast<size_t>(n));  // no two members share a place
        }
    }
    // A line is lineWidth wide: 30 make three rows.
    SquadSystem::offsets(rules, Formation::Line, 0.0f, 30, xy);
    std::set<int> rows;
    for (int i = 0; i < 30; ++i) {
        rows.insert(static_cast<int>(std::lround(xy[static_cast<size_t>(i) * 2 + 1])));
    }
    CHECK(rows.size() == 3);
}

TEST_CASE("Squads: off by default; an order then fails, and on it drafts the player's pawns into one squad") {
    auto sim = squadTestSim();
    const Entity a = squadTestPawn(*sim, 40, 40);
    const Entity b = squadTestPawn(*sim, 42, 40);
    sim->step();
    CHECK_FALSE(sim->squads().enabled());
    sim->submit(squadOrder({a, b}, SquadGoal::Move, CellPos{60, 60, 0}));
    sim->step();
    CHECK(squadFailed(*sim));
    CHECK(sim->squads().state().squads.empty());

    sim->submit(squadSwitch(true));
    sim->submit(squadOrder({a, b}, SquadGoal::Move, CellPos{60, 60, 0}));
    sim->step();
    SQUAD_REQUIRE(sim->squads().state().squads.size() == 1);
    const entt::registry& reg = sim->things().registry();
    CHECK(reg.get<Fighter>(a).drafted);
    CHECK(reg.get<Fighter>(b).drafted);
    CHECK(sim->squads().squadOf(a) == sim->squads().squadOf(b));
    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK(snap.rtsOn);
    SQUAD_REQUIRE(snap.commandSquads.size() == 1);
    CHECK(snap.commandSquads[0].members == 2);
    CHECK(snap.find(a)->commandSquad == snap.commandSquads[0].id);

    // Off again: the squad lets them go, and they are drafted pawns with the usual leash where they stand.
    sim->submit(squadSwitch(false));
    sim->step();
    CHECK(sim->squads().state().squads.empty());
    CHECK(reg.get<Fighter>(a).leash == doctest::Approx(sim->fighters().rules().draftLeash));
    CHECK_FALSE(reg.get<Fighter>(a).moveOrdered);
}

TEST_CASE("Squads: forty drafted pawns march to a cell in formation, each to its own cell, with no 25-pawn limit") {
    auto sim = squadTestSim();
    std::vector<Entity> pawns;
    for (int i = 0; i < 40; ++i) {
        pawns.push_back(squadTestPawn(*sim, 20 + (i % 10) * 2, 20 + (i / 10) * 2));
    }
    sim->submit(squadSwitch(true));
    const CellPos goal{80, 80, 0};
    sim->submit(squadOrder(pawns, SquadGoal::AttackMove, goal, Formation::Box));
    sim->step();
    SQUAD_REQUIRE(sim->squads().state().squads.size() == 1);
    // Under an attack-move nobody has the drafted 10 m leash.
    for (const Entity p : pawns) {
        CHECK(sim->things().registry().get<Fighter>(p).leash == doctest::Approx(sim->squads().rules().attackLeash));
    }
    // Halfway there they still walk together: the spread of the squad stays near the formation's size.
    sim->stepMany(600);
    float minX = 1e9f;
    float maxX = -1e9f;
    for (const Entity p : pawns) {
        const Position& pos = sim->things().registry().get<Position>(p);
        minX = std::min(minX, pos.x);
        maxX = std::max(maxX, pos.x);
    }
    CHECK(maxX - minX < 30.0f);
    sim->stepMany(3000);
    std::set<std::pair<int, int>> cells;
    for (const Entity p : pawns) {
        const CellPos c = squadCell(*sim, p);
        cells.insert({c.x, c.y});
        CHECK(std::abs(c.x - goal.x) <= 10);
        CHECK(std::abs(c.y - goal.y) <= 10);
    }
    CHECK(cells.size() == pawns.size());  // all on cells of their own, not piled on the clicked one
}

TEST_CASE("Squads: control groups keep the pawns bound to a number, and a lone move order takes a pawn out of its squad") {
    auto sim = squadTestSim();
    const Entity a = squadTestPawn(*sim, 40, 40);
    const Entity b = squadTestPawn(*sim, 42, 40);
    const Entity c = squadTestPawn(*sim, 44, 40);
    sim->submit(squadSwitch(true));
    SquadCommand group;
    group.action = SquadAction::SetGroup;
    group.group = 3;
    group.pawns = {c, a};
    sim->submit(group);
    sim->submit(squadOrder({a, b, c}, SquadGoal::Hold, CellPos{50, 50, 0}));
    sim->step();
    Snapshot snap;
    sim->writeSnapshot(snap);
    SQUAD_REQUIRE(snap.controlGroups.size() == 10);
    CHECK(snap.controlGroups[3] == std::vector<Entity>{std::min(a, c), std::max(a, c)});
    CHECK(snap.controlGroups[4].empty());
    group.group = 10;
    sim->submit(group);
    sim->step();
    CHECK(squadFailed(*sim));

    sim->submit(MoveOrderCommand{b, CellPos{30, 30, 0}});
    sim->step();
    CHECK(sim->squads().squadOf(b) == 0);
    CHECK(sim->squads().squadOf(a) != 0);
    CHECK(sim->things().registry().get<Fighter>(b).leash == doctest::Approx(sim->fighters().rules().holdRadius));
}

TEST_CASE("Squads: a hold area keeps members inside it, and a guard squad follows the pawn it guards") {
    auto sim = squadTestSim();
    std::vector<Entity> pawns;
    for (int i = 0; i < 6; ++i) {
        pawns.push_back(squadTestPawn(*sim, 30 + i * 2, 30));
    }
    sim->submit(squadSwitch(true));
    SquadCommand hold = squadOrder(pawns, SquadGoal::Hold, CellPos{60, 40, 0}, Formation::Line);
    hold.radius = 8.0f;
    sim->submit(hold);
    sim->stepMany(1500);
    for (const Entity p : pawns) {
        const Position& pos = sim->things().registry().get<Position>(p);
        CHECK(std::hypot(pos.x - 60.5f, pos.y - 40.5f) <= 9.0f);
    }

    const Entity vip = squadTestPawn(*sim, 90, 90, nullptr);
    SquadCommand guard = squadOrder(pawns, SquadGoal::Guard, CellPos{}, Formation::Loose);
    guard.guard = vip;
    sim->submit(guard);
    sim->stepMany(1500);
    for (const Entity p : pawns) {
        const Position& pos = sim->things().registry().get<Position>(p);
        CHECK(std::hypot(pos.x - 90.5f, pos.y - 90.5f) <= 12.0f);
    }
}

TEST_CASE("Squads: outnumbered defenders fall back to a second line; outnumbered attackers go to ground first") {
    auto sim = squadTestSim();
    const Entity d1 = squadTestPawn(*sim, 60, 40);
    const Entity d2 = squadTestPawn(*sim, 62, 40);
    std::vector<Entity> enemies;
    for (int i = 0; i < 8; ++i) {
        enemies.push_back(squadTestPawn(*sim, 52 + i * 2, 75));
    }
    for (const Entity e : enemies) {
        sim->submit(SetFactionCommand{e, 2});
    }
    sim->submit(squadSwitch(true));
    SquadCommand hold = squadOrder({d1, d2}, SquadGoal::Hold, CellPos{61, 42, 0});
    hold.hasFacing = true;
    hold.facing = CellPos{61, 75, 0};
    sim->submit(hold);
    bool fellBack = false;
    for (int i = 0; i < 900 && !fellBack; ++i) {
        squadTestHeal(*sim, d1);
        squadTestHeal(*sim, d2);
        sim->step();
        const CommandSquad* s = sim->squads().find(sim->squads().squadOf(d1));
        fellBack = s != nullptr && s->mood == SquadMood::FallingBack;
    }
    CHECK(fellBack);
    // The second line is behind the area, away from the enemy.
    const CommandSquad* s = sim->squads().find(sim->squads().squadOf(d1));
    SQUAD_REQUIRE(s != nullptr);
    CHECK(s->target.y < 42);
    CHECK(sim->things().registry().get<Fighter>(d1).retreat);

    // Attackers two against four: they stop and take cover, they don't run.
    auto sim2 = squadTestSim();
    const Entity a1 = squadTestPawn(*sim2, 60, 40);
    const Entity a2 = squadTestPawn(*sim2, 62, 40);
    for (int i = 0; i < 4; ++i) {
        const Entity e = squadTestPawn(*sim2, 56 + i * 3, 80);
        sim2->submit(SetFactionCommand{e, 2});
    }
    sim2->submit(squadSwitch(true));
    sim2->submit(squadOrder({a1, a2}, SquadGoal::AttackMove, CellPos{61, 100, 0}));
    bool pinned = false;
    bool broke = false;
    for (int i = 0; i < 1200 && !pinned; ++i) {
        squadTestHeal(*sim2, a1);
        squadTestHeal(*sim2, a2);
        sim2->step();
        const CommandSquad* q = sim2->squads().find(sim2->squads().squadOf(a1));
        pinned = q != nullptr && q->mood == SquadMood::Pinned;
        broke = broke || (q != nullptr && q->mood == SquadMood::FallingBack);
    }
    CHECK(pinned);
    CHECK_FALSE(broke);
    CHECK_FALSE(sim2->things().registry().get<Fighter>(a1).advances);
}

TEST_CASE("Squads: a squad and control groups survive a save, and the game goes on the same") {
    const auto defs = squadTestDefs();
    auto sim = squadTestSim();
    std::vector<Entity> pawns;
    for (int i = 0; i < 12; ++i) {
        pawns.push_back(squadTestPawn(*sim, 20 + i * 2, 20));
    }
    sim->submit(squadSwitch(true));
    sim->submit(squadOrder(pawns, SquadGoal::AttackMove, CellPos{70, 90, 0}, Formation::Wedge));
    SquadCommand group;
    group.action = SquadAction::SetGroup;
    group.group = 1;
    group.pawns = pawns;
    sim->submit(group);
    sim->stepMany(200);
    const std::vector<uint8_t> bytes = saveSim(*sim);
    SaveLoadResult loaded = loadSim(bytes, defs);
    SQUAD_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.error.empty());
    CHECK(loaded.sim->stateHash() == sim->stateHash());
    CHECK(saveSim(*loaded.sim) == bytes);
    CHECK(loaded.sim->squads().state().groups[1].size() == pawns.size());
    sim->stepMany(600);
    loaded.sim->stepMany(600);
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Squads: a game saved just after a member left the world for good loads, and goes on the same") {
    auto sim = squadTestSim();
    std::vector<Entity> pawns;
    for (int i = 0; i < 6; ++i) {
        pawns.push_back(squadTestPawn(*sim, 20 + i * 2, 20));
    }
    sim->submit(squadSwitch(true));
    sim->submit(squadOrder(pawns, SquadGoal::AttackMove, CellPos{70, 90, 0}));
    SquadCommand group;
    group.action = SquadAction::SetGroup;
    group.group = 1;
    group.pawns = pawns;
    sim->submit(group);
    sim->stepMany(60);
    for (int i = 0; i < 5; ++i) {  // at any moment between two thoughts of the squad
        sim->raids().removeForGood(pawns[static_cast<size_t>(i)]);
        sim->step();
        SaveLoadResult loaded = loadSim(saveSim(*sim), squadTestDefs());
        CHECK_MESSAGE(loaded.sim != nullptr, loaded.error);
        SQUAD_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim->stateHash());
        CHECK(sim->squads().state().groups[1].size() == static_cast<size_t>(5 - i));
        loaded.sim->stepMany(1 + i);
        sim->stepMany(1 + i);
        CHECK(loaded.sim->stateHash() == sim->stateHash());
    }
}

TEST_CASE("Squads: the squad command reads back from its replay line") {
    SquadCommand c = squadOrder({static_cast<Entity>(5u), static_cast<Entity>(9u)}, SquadGoal::Hold, CellPos{3, 4, 0}, Formation::Column);
    c.hasFacing = true;
    c.facing = CellPos{7, 8, 0};
    c.radius = 9.5f;
    c.spacing = 2.5f;
    const std::string text = commandToText(c);
    Command back;
    std::string error;
    SQUAD_REQUIRE(commandFromText(text, back, error));
    const SquadCommand* got = std::get_if<SquadCommand>(&back);
    SQUAD_REQUIRE(got != nullptr);
    CHECK(got->pawns == c.pawns);
    CHECK(got->goal == c.goal);
    CHECK(got->cell == c.cell);
    CHECK(got->facing == c.facing);
    CHECK(got->hasFacing);
    CHECK(got->radius == doctest::Approx(9.5f));
    CHECK(got->formation == c.formation);
    CHECK(got->spacing == doctest::Approx(2.5f));
}

// Crowd cost (docs/design/squads.md "Crowd fight brain"): two sides of `perSide` riflemen and swordsmen 60 m apart, every
// pawn kept alive, timed per sim system. Skipped in the usual run; ./build/colonysim_tests -tc="Squads: crowd cost*" --no-skip
TEST_CASE("Squads: crowd cost of a big fight" * doctest::skip()) {
    std::vector<int> sizes{100, 200};
    if (const char* only = std::getenv("SQUAD_CROWD_SIDE")) {
        sizes = {std::atoi(only)};
    }
    const int steps = std::getenv("SQUAD_CROWD_STEPS") != nullptr ? std::atoi(std::getenv("SQUAD_CROWD_STEPS")) : 600;
    for (const int perSide : sizes) {
        SimSettings settings;
        settings.seed = 3;
        settings.mapSize = 192;
        settings.flatMap = true;
        auto sim = std::make_unique<Sim>(settings, squadTestDefs());
        std::vector<Entity> all;
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i < perSide; ++i) {
                const int x = 36 + (i % 40) * 3;
                const int y = (side == 0 ? 60 : 120) + (i / 40) * 2 * (side == 0 ? -1 : 1);
                const Entity p = squadTestPawn(*sim, x, y, i % 4 == 3 ? "Melee_Gladius" : "Gun_AssaultRifle");
                all.push_back(p);
                sim->submit(SetFactionCommand{p, side == 0 ? 2u : 3u});
            }
        }
        sim->stepMany(30);
        StepProfile profile;
        sim->setProfile(&profile);
        const auto started = std::chrono::steady_clock::now();
        for (int s = 0; s < steps; ++s) {
            if (s % 30 == 0) {
                for (const Entity p : all) {
                    squadTestHeal(*sim, p);
                }
            }
            sim->step();
        }
        const double total = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
        sim->setProfile(nullptr);
        MESSAGE(perSide << " a side: " << total / steps << " ms a step; fighter plans " << sim->fighters().plans()
                        << ", sight checks " << sim->fighters().sightChecks());
        for (size_t i = 0; i < profile.names.size(); ++i) {
            if (profile.ms[i] / steps > 0.05) {
                MESSAGE("  " << std::string(profile.names[i]) << ": " << profile.ms[i] / steps << " ms");
            }
        }
    }
}
