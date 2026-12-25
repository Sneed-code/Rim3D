// The commander above the squads (docs/design/commander.md): raids that split up, keep some back, help each other and pull out.
#include "ColonySim/Battlefield.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commander.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Squads.h"
#include "ColonySim/Things.h"

#include <doctest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define CMD_REQUIRE(...)       \
    do {                       \
        CHECK(__VA_ARGS__);    \
        if (!(__VA_ARGS__)) {  \
            return;            \
        }                      \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> cmdTestDefs() {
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

std::unique_ptr<Sim> cmdTestSim(uint64_t seed = 11, int size = 160) {
    SimSettings settings;
    settings.seed = seed;
    settings.mapSize = size;
    settings.flatMap = true;
    return std::make_unique<Sim>(settings, cmdTestDefs());
}

Entity cmdTestPawn(Sim& sim, int x, int y, const char* gun = "Gun_AssaultRifle") {
    const Entity pawn = sim.things().spawn("Human", CellPos{x, y, 0});
    sim.combat().equip(pawn, sim.things().make(sim.defs().idOf("Things", gun)));
    return pawn;
}

// `count` pawns in rows of 10 from (x, y), every other cell.
std::vector<Entity> cmdTestBlock(Sim& sim, int count, int x, int y) {
    std::vector<Entity> out;
    for (int i = 0; i < count; ++i) {
        out.push_back(cmdTestPawn(sim, x + (i % 10) * 2, y + (i / 10) * 2));
    }
    return out;
}

void cmdTestHeal(Sim& sim, const std::vector<Entity>& pawns) {
    for (const Entity p : pawns) {
        if (sim.things().exists(p)) {
            sim.things().registry().replace<Health>(p, Health{});
            sim.health().refresh(p);
            sim.things().registry().remove<Stamina, PoiseMeter>(p);
        }
    }
}

CommanderCommand cmdTestOrder(CommanderAction action, const std::vector<Entity>& pawns, CellPos cell, const char* style = "") {
    CommanderCommand c;
    c.action = action;
    c.pawns = pawns;
    c.cell = cell;
    c.style = style;
    return c;
}

bool cmdTestSaid(const Sim& sim, const std::string& words) {
    return std::any_of(sim.events().begin(), sim.events().end(),
                       [&](const Event& e) { return e.type == EventType::ArmyOrder && e.message.find(words) != std::string::npos; });
}

const Army* cmdTestArmy(const Sim& sim) {
    return sim.commander().state().armies.empty() ? nullptr : &sim.commander().state().armies.front();
}

int cmdTestCount(const Army& army, ArmyJob job) {
    return static_cast<int>(std::count_if(army.groups.begin(), army.groups.end(), [&](const ArmyGroup& g) { return g.job == job; }));
}

}  // namespace

TEST_CASE("Commander: a big raid gets one and keeps some back, a small one and one told not to don't") {
    auto sim = cmdTestSim();
    cmdTestBlock(*sim, 3, 78, 78);
    sim->submit(StartRaidCommand{"Pirate", 4000.0f, 0});
    sim->stepMany(60);
    CMD_REQUIRE(sim->raids().state().squads.size() == 1);
    const Squad& raid = sim->raids().state().squads.front();
    MESSAGE("raiders: ", raid.started);
    CMD_REQUIRE(raid.started >= sim->commander().rules().raidMin);
    const Army* army = cmdTestArmy(*sim);
    CMD_REQUIRE(army != nullptr);
    CHECK(army->raid == raid.id);
    CHECK(army->started == raid.started);
    CHECK(army->groups.size() >= 2);
    CHECK(cmdTestCount(*army, ArmyJob::Reserve) >= 1);
    CHECK(sim->commander().commandsRaid(raid.id));
    // Everyone is in exactly one group, and still in the raid.
    size_t inGroups = 0;
    for (const ArmyGroup& g : army->groups) {
        const CommandSquad* squad = sim->squads().find(g.squad);
        CMD_REQUIRE(squad != nullptr);
        CHECK(squad->army == army->id);
        inGroups += squad->members.size();
    }
    CHECK(inGroups == raid.members.size());
    for (const Entity m : raid.members) {
        CHECK(sim->things().registry().get<Raider>(m).squad == raid.id);
    }
    // The player's screen doesn't show their plans, and turning the player's squads on and off doesn't touch them.
    Snapshot snap;
    sim->writeSnapshot(snap);
    CHECK(snap.commandSquads.empty());
    CHECK(snap.armies.empty());
    SquadCommand toggle;
    toggle.action = SquadAction::Enable;
    sim->submit(toggle);
    toggle.action = SquadAction::Disable;
    sim->submit(toggle);
    sim->stepMany(2);
    CHECK(sim->squads().state().squads.size() == army->groups.size());

    auto small = cmdTestSim();
    cmdTestBlock(*small, 3, 78, 78);
    small->submit(StartRaidCommand{"Pirate", 300.0f, 0});
    small->stepMany(60);
    CHECK(small->raids().state().squads.size() == 1);
    CHECK(small->commander().state().armies.empty());

    auto off = cmdTestSim();
    cmdTestBlock(*off, 3, 78, 78);
    off->submit(cmdTestOrder(CommanderAction::RaidsOff, {}, CellPos{}));
    off->submit(StartRaidCommand{"Pirate", 4000.0f, 0});
    off->stepMany(60);
    CHECK(off->commander().state().armies.empty());
}

TEST_CASE("Commander: raids don't all fight the same way") {
    std::set<std::string> styles;
    for (uint64_t seed = 1; seed <= 12; ++seed) {
        auto sim = cmdTestSim(seed, 128);
        cmdTestBlock(*sim, 2, 62, 62);
        sim->submit(StartRaidCommand{seed % 2 == 0 ? "Pirate" : "Concord", 2500.0f, static_cast<int>(seed % 4)});
        sim->stepMany(20);
        if (const Army* army = cmdTestArmy(*sim)) {
            styles.insert(army->style);
        }
    }
    MESSAGE("styles seen: ", styles.size());
    CHECK(styles.size() >= 4);
}

TEST_CASE("Commander: a pincer comes from three sides at once, with its reserve behind") {
    auto sim = cmdTestSim();
    const std::vector<Entity> own = cmdTestBlock(*sim, 40, 70, 4);
    const std::vector<Entity> target = {cmdTestPawn(*sim, 80, 90)};
    sim->submit(SetFactionCommand{target[0], 2});
    sim->submit(cmdTestOrder(CommanderAction::Attack, own, CellPos{80, 90, 0}, "Pincer"));
    sim->stepMany(2);
    const Army* army = cmdTestArmy(*sim);
    CMD_REQUIRE(army != nullptr);
    CHECK(cmdTestCount(*army, ArmyJob::Flank) == 2);
    CHECK(cmdTestCount(*army, ArmyJob::Reserve) == 1);
    Snapshot snap;
    sim->writeSnapshot(snap);
    CMD_REQUIRE(snap.armies.size() == 1);
    CHECK(snap.armies[0].able == 40);
    CHECK(snap.armies[0].reserves == 1);
    CHECK(snap.armies[0].squads.size() == army->groups.size());
    // Until the word is given nobody goes in; when it is, the flanks stand on either side of the enemy.
    int steps = 0;
    while (steps < 4000 && army != nullptr && army->phase == ArmyPhase::FormUp) {
        cmdTestHeal(*sim, own);
        cmdTestHeal(*sim, target);
        sim->step();
        army = cmdTestArmy(*sim);
        ++steps;
    }
    CMD_REQUIRE(army != nullptr);
    MESSAGE("formed up in ", steps, " steps");
    float west = 1000.0f;
    float east = -1000.0f;
    for (const ArmyGroup& g : army->groups) {
        const CommandSquad* squad = sim->squads().find(g.squad);
        CMD_REQUIRE(squad != nullptr);
        if (g.job == ArmyJob::Flank) {
            west = std::min(west, squad->centreX);
            east = std::max(east, squad->centreX);
        }
    }
    CHECK(west < 65.0f);
    CHECK(east > 95.0f);
}

TEST_CASE("Commander: a reserve goes to the group in trouble") {
    auto sim = cmdTestSim();
    const std::vector<Entity> own = cmdTestBlock(*sim, 30, 70, 30);
    const std::vector<Entity> enemies = cmdTestBlock(*sim, 40, 70, 80);
    for (const Entity e : enemies) {
        sim->submit(SetFactionCommand{e, 2});
    }
    sim->submit(cmdTestOrder(CommanderAction::Attack, own, CellPos{80, 84, 0}, "Hook"));
    bool held = false;
    for (int i = 0; i < 2400 && sim->commander().stats().helped == 0; ++i) {
        if (i % 5 == 0) {
            cmdTestHeal(*sim, own);
            cmdTestHeal(*sim, enemies);
        }
        sim->step();
        const Army* army = cmdTestArmy(*sim);
        held = held || (army != nullptr && std::any_of(army->groups.begin(), army->groups.end(), [](const ArmyGroup& g) { return g.task == ArmyTask::Wait; }));
    }
    CHECK(held);
    CHECK(sim->commander().stats().helped >= 1);
}

TEST_CASE("Commander: a beaten raid pulls out before it is wiped out") {
    auto sim = cmdTestSim();
    std::string error;
    const std::vector<Entity> colony = cmdTestBlock(*sim, 60, 70, 70);
    for (const Entity c : colony) {
        sim->submit(DraftCommand{c, true});
    }
    std::vector<RaidSystem::SkirmishFighter> fighters(16);
    std::vector<CellPos> cells;
    for (int i = 0; i < 16; ++i) {
        fighters[static_cast<size_t>(i)].weapon = "Gun_AssaultRifle";
        cells.push_back(CellPos{64 + i * 2, 118, 0});
    }
    sim->step();
    const uint32_t raid = sim->raids().startSkirmish("Pirate", fighters, cells, CellPos{80, 80, 0}, error);
    CMD_REQUIRE(raid != 0);
    bool said = false;
    int left = 0;
    for (int i = 0; i < 5000 && !sim->raids().state().squads.empty(); ++i) {
        if (i % 5 == 0) {
            cmdTestHeal(*sim, colony);
        }
        sim->step();
        said = said || cmdTestSaid(*sim, "pulling out");
        left += static_cast<int>(std::count_if(sim->events().begin(), sim->events().end(), [](const Event& e) { return e.type == EventType::PawnLeftMap; }));
    }
    CHECK(said);
    MESSAGE("got away: ", left);
    CHECK(sim->commander().state().armies.empty());
    CHECK(sim->squads().state().squads.empty());
}

TEST_CASE("Commander: a raid that pulls out leaves the map to the last one") {
    auto sim = cmdTestSim();
    cmdTestBlock(*sim, 1, 78, 78);
    sim->submit(StartRaidCommand{"Pirate", 4000.0f, 0});
    sim->stepMany(60);
    CMD_REQUIRE(sim->raids().state().squads.size() == 1);
    CMD_REQUIRE(sim->raids().state().squads.front().members.size() >= 30);
    sim->raids().withdraw(sim->raids().state().squads.front().id);
    // They all run for the same bit of the edge: the ones behind stop a few cells short of it, and are gone too.
    sim->stepMany(3000);
    CHECK(sim->raids().state().squads.empty());
}

TEST_CASE("Commander: an army takes the place, then holds it; the player's own orders come first") {
    auto sim = cmdTestSim();
    const std::vector<Entity> own = cmdTestBlock(*sim, 24, 70, 20);
    sim->submit(cmdTestOrder(CommanderAction::Attack, own, CellPos{80, 90, 0}, "Hammer"));
    bool holding = false;
    for (int i = 0; i < 6000 && !holding; ++i) {
        sim->step();
        holding = cmdTestSaid(*sim, "holding");
    }
    CHECK(holding);
    const Army* army = cmdTestArmy(*sim);
    CMD_REQUIRE(army != nullptr);
    CHECK(army->stance == ArmyStance::Defend);
    // One told to go elsewhere leaves the army, which doesn't count it as lost.
    sim->submit(MoveOrderCommand{own[0], CellPos{20, 20, 0}});
    sim->stepMany(100);
    army = cmdTestArmy(*sim);
    CMD_REQUIRE(army != nullptr);
    CHECK(army->started == 23);
    CHECK(sim->squads().squadOf(own[0]) == 0);
    sim->submit(cmdTestOrder(CommanderAction::Stop, {own[1]}, CellPos{}));
    sim->step();
    CHECK(sim->commander().state().armies.empty());
    CHECK(sim->squads().state().squads.empty());
    CHECK(sim->things().registry().get<Fighter>(own[1]).drafted);
}

TEST_CASE("Commander: a defending army holds a line, and its reserve goes where it is needed") {
    auto sim = cmdTestSim();
    const std::vector<Entity> own = cmdTestBlock(*sim, 32, 70, 74);
    sim->submit(cmdTestOrder(CommanderAction::Defend, own, CellPos{80, 80, 0}));
    sim->stepMany(300);
    const Army* army = cmdTestArmy(*sim);
    CMD_REQUIRE(army != nullptr);
    CHECK(cmdTestCount(*army, ArmyJob::Reserve) == 1);
    CHECK(std::count_if(army->groups.begin(), army->groups.end(), [](const ArmyGroup& g) { return g.task == ArmyTask::Post; }) == 3);
    const std::vector<Entity> enemies = cmdTestBlock(*sim, 40, 70, 118);
    for (const Entity e : enemies) {
        sim->submit(SetFactionCommand{e, 2});
    }
    sim->step();
    sim->submit(cmdTestOrder(CommanderAction::Attack, enemies, CellPos{80, 80, 0}, "Hammer"));
    for (int i = 0; i < 2400 && sim->commander().stats().helped == 0; ++i) {
        if (i % 5 == 0) {
            cmdTestHeal(*sim, own);
            cmdTestHeal(*sim, enemies);
        }
        sim->step();
    }
    CHECK(sim->commander().state().armies.size() == 2);
    CHECK(sim->commander().stats().helped >= 1);
}

TEST_CASE("Commander: riders go to the flank and an outsider hears every order") {
    auto sim = cmdTestSim();
    const std::vector<Entity> own = cmdTestBlock(*sim, 40, 70, 4);
    const std::set<Entity> riders(own.begin(), own.begin() + 6);
    std::vector<ArmyOrder> heard;
    sim->commander().setUnitSorter([&](Entity e) { return riders.count(e) != 0 ? ArmyUnit::Rider : ArmyUnit::Foot; });
    sim->commander().setOrderHook([&](const ArmyOrder& o) { heard.push_back(o); });
    sim->submit(cmdTestOrder(CommanderAction::Attack, own, CellPos{80, 90, 0}, "Hook"));
    sim->stepMany(2);
    const Army* army = cmdTestArmy(*sim);
    CMD_REQUIRE(army != nullptr);
    CHECK(heard.size() >= army->groups.size());
    for (const ArmyGroup& g : army->groups) {
        const CommandSquad* squad = sim->squads().find(g.squad);
        CMD_REQUIRE(squad != nullptr);
        const auto here = std::count_if(squad->members.begin(), squad->members.end(), [&](Entity e) { return riders.count(e) != 0; });
        CHECK(here == (g.job == ArmyJob::Flank ? 6 : 0));
    }
}

TEST_CASE("Commander: a wall all round the target leaves a raid to find its own way in") {
    auto sim = cmdTestSim();
    const Entity in = cmdTestPawn(*sim, 80, 80);
    for (int i = 0; i <= 12; ++i) {
        for (const CellPos& c : {CellPos{74 + i, 74, 0}, CellPos{74 + i, 86, 0}, CellPos{74, 74 + i, 0}, CellPos{86, 74 + i, 0}}) {
            if (sim->map().buildingAt(c) == kNoEntity) {
                sim->things().spawn("Wall", c);
            }
        }
    }
    CHECK(in != kNoEntity);
    sim->submit(StartRaidCommand{"Pirate", 4000.0f, 0});
    sim->stepMany(90);
    CHECK(sim->commander().state().armies.empty());
}

TEST_CASE("Commander: a battle under two commanders is the same after a save and load, and through a replay") {
    const auto defs = cmdTestDefs();
    SimSettings settings;
    settings.seed = 77;
    settings.flatMap = true;
    settings.scenario = kBattlefieldScenario;
    settings.mapSize = battlefieldMapSize(*defs);
    Sim sim(settings, defs);
    BattlefieldCounts counts;
    const std::string setUp = setUpBattlefield(sim, 77, counts, 40);
    CMD_REQUIRE(setUp.empty());
    sim.stepMany(400);
    CHECK(sim.commander().state().armies.size() == 2);
    // At several moments, so that a reserve is out in one of them.
    for (int round = 0; round < 3; ++round) {
        const std::vector<uint8_t> bytes = saveSim(sim);
        SaveLoadResult loaded = loadSim(bytes, defs);
        CHECK(loaded.error == std::string());
        CMD_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim.stateHash());
        CHECK(saveSim(*loaded.sim) == bytes);
        sim.stepMany(300);
        loaded.sim->stepMany(300);
        CHECK(loaded.sim->stateHash() == sim.stateHash());
    }

    auto one = cmdTestSim(5, 128);
    cmdTestBlock(*one, 2, 62, 62);
    auto first = std::make_unique<Sim>(one->settings(), defs);
    first->submit(StartRaidCommand{"Concord", 2500.0f, 1});
    first->stepMany(600);
    const std::string text = writeReplay(recordReplay(*first));
    Replay back;
    std::string error;
    const bool read = readReplay(text, back, error);
    CMD_REQUIRE(read);
    Sim played(back.settings, defs);
    playReplay(back, played, first->time().seconds);
    CHECK(played.stateHash() == first->stateHash());
}

TEST_CASE("Commander: a new army's reserve waits behind its own main group, whatever army was looked at before") {
    // It took its place from the look at the army before it, and after a load from nothing: another place (soak, temperate
    // forest 384 seed 7 day 3).
    auto sim = cmdTestSim();
    const std::vector<Entity> first = cmdTestBlock(*sim, 24, 10, 10);
    const std::vector<Entity> second = cmdTestBlock(*sim, 40, 120, 130);
    for (const Entity e : second) {
        sim->submit(SetFactionCommand{e, 2});
    }
    sim->submit(cmdTestOrder(CommanderAction::Attack, first, CellPos{10, 90, 0}, "Hammer"));
    sim->stepMany(100);
    CMD_REQUIRE(sim->commander().state().armies.size() == 1);
    SaveLoadResult loaded = loadSim(saveSim(*sim), cmdTestDefs());
    CMD_REQUIRE(loaded.sim != nullptr);
    for (Sim* each : {sim.get(), loaded.sim.get()}) {
        each->submit(cmdTestOrder(CommanderAction::Attack, second, CellPos{120, 60, 0}, "Hammer"));
        each->step();
        CMD_REQUIRE(each->commander().state().armies.size() == 2);
        const Army& army = each->commander().state().armies.back();
        CHECK(cmdTestCount(army, ArmyJob::Reserve) == 1);
        for (const ArmyGroup& g : army.groups) {
            if (g.job == ArmyJob::Reserve) {
                CHECK(std::hypot(static_cast<float>(g.cell.x) - army.rallyX, static_cast<float>(g.cell.y) - army.rallyY) < 45.0f);
            }
        }
    }
    CHECK(loaded.sim->stateHash() == sim->stateHash());
}

TEST_CASE("Commander: the command reads back from its replay line") {
    CommanderCommand c = cmdTestOrder(CommanderAction::Defend, {static_cast<Entity>(5u), static_cast<Entity>(9u)}, CellPos{3, 4, 0}, "Hook");
    c.side = 3;
    Command back;
    std::string error;
    const bool read = commandFromText(commandToText(c), back, error);
    CMD_REQUIRE(read);
    const CommanderCommand* got = std::get_if<CommanderCommand>(&back);
    CMD_REQUIRE(got != nullptr);
    CHECK(got->action == c.action);
    CHECK(got->pawns == c.pawns);
    CHECK(got->cell == c.cell);
    CHECK(got->style == c.style);
    CHECK(got->side == c.side);
}

// A pawn holding a charged blow or left at the end of a cleared path made a save that wouldn't load (found here 2026-12-22).
TEST_CASE("Commander: a save made at any moment of a battle loads and is the same game") {
    const auto defs = cmdTestDefs();
    for (const uint64_t seed : {uint64_t{1}, uint64_t{10}}) {
        SimSettings settings;
        settings.seed = seed;
        settings.flatMap = true;
        settings.scenario = kBattlefieldScenario;
        settings.mapSize = battlefieldMapSize(*defs);
        Sim sim(settings, defs);
        BattlefieldCounts counts;
        const std::string setUp = setUpBattlefield(sim, seed, counts, 40);
        CMD_REQUIRE(setUp.empty());
        sim.stepMany(300);
        for (int i = 0; i < 12; ++i) {
            sim.stepMany(50);
            SaveLoadResult loaded = loadSim(saveSim(sim), defs);
            CHECK(loaded.error == std::string());
            CMD_REQUIRE(loaded.sim != nullptr);
            CHECK(loaded.sim->stateHash() == sim.stateHash());
        }
    }
}
