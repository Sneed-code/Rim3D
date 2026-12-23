// One connected world (sneed 2026-12-23, docs/design/joined-world.md): the tiles in one frame, walked across with no loading.
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/JoinedWorld.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Water.h"
#include "ColonySim/World.h"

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

#define JOINED_REQUIRE(...)                                   \
    do {                                                      \
        const bool joinedOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(joinedOk, #__VA_ARGS__);                \
        if (!joinedOk) {                                      \
            return;                                           \
        }                                                     \
    } while (0)

namespace {

// The game's defs with small tiles, so the tests are quick: 256 m maps edge to edge.
std::shared_ptr<const DefDatabase> joinedDefs(bool sleepSoon = false) {
    namespace fs = std::filesystem;
    static std::shared_ptr<const DefDatabase> made[2];
    std::shared_ptr<const DefDatabase>& defs = made[sleepSoon ? 1 : 0];
    if (defs != nullptr) {
        return defs;
    }
    const auto textOf = [](const fs::path& file) {
        std::ifstream in(file, std::ios::binary);
        std::stringstream text;
        text << in.rdbuf();
        return text.str();
    };
    const fs::path root = fs::path(COLONY_DATA_DIR);
    std::vector<fs::path> files;
    for (const auto& entry : fs::recursive_directory_iterator(root / "defs")) {
        const std::string name = entry.path().filename().string();
        if (entry.is_regular_file() && entry.path().extension() == ".json" && name != "JoinedWorldRules.json" && name != "WorldTravelRules.json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    std::vector<DefSource> sources;
    for (const fs::path& file : files) {
        sources.push_back(DefSource{file.parent_path().filename().string(), file.filename().string(), textOf(file)});
    }
    sources.push_back(DefSource{"Rules", "JoinedWorldRules.json",
                                sleepSoon ? R"([{"defName": "JoinedWorldRules", "mapSize": 256, "prepareM": 60, "joinM": 40, "sleepM": 100}])"
                                          : R"([{"defName": "JoinedWorldRules", "mapSize": 256}])"});
    sources.push_back(DefSource{"Rules", "WorldTravelRules.json", R"([{"defName": "WorldTravelRules", "tileMetres": 256}])"});
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    DefDatabase::build(sources, textOf(root / "tuning.json"), *db, errors);
    for (const std::string& e : errors) {
        MESSAGE(e);
    }
    defs = db;
    return defs;
}

SimSettings joinedSettings() {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 256;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    s.world.joined = true;
    return s;
}

Entity joinedHero(const Sim& sim) {
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (c.protagonist) {
            return e;
        }
    }
    return kNoEntity;
}

// A neighbour straight beside the colony, and a clear lane over the line into it: from (x, y) going (dx, dy).
bool joinedLane(const Sim& sim, int& tile, float& x, float& y, int& dx, int& dy) {
    const float half = static_cast<float>(sim.map().width()) * 0.5f;
    for (int dir = 0; dir < 8; ++dir) {
        dx = World::kNeighbourDx[dir];
        dy = World::kNeighbourDy[dir];
        tile = sim.world()->neighbour(sim.world()->startTile(), dir);
        if (dx * dy != 0 || tile < 0 || !sim.world()->canVisit(tile)) {
            continue;
        }
        for (int k = -100; k <= 100; k += 2) {
            const float side = static_cast<float>(k) + 0.5f;
            const auto at = [&](float along, float& px, float& py) {
                px = half + static_cast<float>(dx) * along + (dx == 0 ? side : 0.0f);
                py = half + static_cast<float>(dy) * along + (dy == 0 ? side : 0.0f);
            };
            bool clear = true;
            for (float a = half - 14.0f; a < half + 26.0f && clear; a += 0.5f) {
                float px = 0.0f, py = 0.0f;
                at(a, px, py);
                clear = swimmerFitsAt(sim.map(), px, py, 0.6f, 0);
            }
            if (clear) {
                at(half - 12.0f, x, y);
                return true;
            }
        }
    }
    return false;
}

// Puts the hero down there with the player's hand on it.
void joinedPut(Sim& sim, Entity pawn, float x, float y) {
    sim.jobs().interrupt(pawn, "test");
    Position& pos = sim.things().registry().get<Position>(pawn);
    pos.x = x;
    pos.y = y;
    sim.submit(ControlPawnCommand{pawn});
    sim.step();
}

const Event* joinedCrossed(const Sim& sim) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::TileCrossed) {
            return &e;
        }
    }
    return nullptr;
}

}  // namespace

TEST_CASE("joined world: the player's colonist walks onto the next tile and back in stride, and is the same person") {
    Sim sim(joinedSettings(), joinedDefs());
    Entity pawn = joinedHero(sim);
    JOINED_REQUIRE(pawn != kNoEntity);
    const std::string name = sim.things().registry().get<Colonist>(pawn).firstName;
    int tile = -1, dx = 0, dy = 0;
    float x = 0.0f, y = 0.0f;
    JOINED_REQUIRE(joinedLane(sim, tile, x, y, dx, dy));
    joinedPut(sim, pawn, x, y);
    int ox = 0, oy = 0, size = 0;
    JOINED_REQUIRE(sim.tilePlace(tile, ox, oy, size));
    CHECK(size == 256);
    CHECK(ox == dx * 256);
    CHECK(oy == dy * 256);
    const Entity atHome = pawn;
    // Out.
    const Sim* there = nullptr;
    float gx = x, gy = y, jump = 0.0f, drop = 0.0f;
    float z = sim.map().heightAt(x, y);
    for (int i = 0; i < 200 && there == nullptr; ++i) {
        // Where the body wants to be, in the metres of the map it is on.
        const Position& from = sim.things().registry().get<Position>(pawn);
        sim.submit(DirectMoveCommand{pawn, from.x + 0.15f * static_cast<float>(dx), from.y + 0.15f * static_cast<float>(dy)});
        sim.step();
        if (const Event* e = joinedCrossed(sim)) {
            CHECK(e->target == pawn);
            CHECK(e->count == -1);
            CHECK(static_cast<int>(e->amount) == tile);
            pawn = e->thing;
            there = sim.otherMap(tile);
            JOINED_REQUIRE(there != nullptr);
        }
        const Sim& on = there != nullptr ? *there : sim;
        const Position& pos = on.things().registry().get<Position>(pawn);
        const float nx = pos.x + static_cast<float>(there != nullptr ? ox : 0);
        const float ny = pos.y + static_cast<float>(there != nullptr ? oy : 0);
        const float nz = on.map().heightAt(pos.x, pos.y);
        jump = std::max(jump, std::hypot(nx - gx, ny - gy));
        drop = std::max(drop, std::fabs(nz - z));
        gx = nx;
        gy = ny;
        z = nz;
    }
    JOINED_REQUIRE(there != nullptr);
    CHECK(jump < 0.5f);  // never a jump: a step of walking
    CHECK(drop < 0.5f);
    CHECK(there->things().registry().get<Colonist>(pawn).firstName == name);
    CHECK(there->things().registry().all_of<PlayerControl>(pawn));
    CHECK(sim.things().registry().all_of<AwayPawn>(atHome));  // the colony keeps its place
    CHECK(there->time().seconds == sim.time().seconds);
    // And back: the same entity again.
    Entity back = kNoEntity;
    for (int i = 0; i < 200 && back == kNoEntity; ++i) {
        const Position& from = sim.otherMap(tile)->things().registry().get<Position>(pawn);
        sim.submit(MapCommand{tile, commandToText(DirectMoveCommand{pawn, from.x - 0.15f * static_cast<float>(dx), from.y - 0.15f * static_cast<float>(dy)})});
        sim.step();
        if (const Event* e = joinedCrossed(sim)) {
            back = e->thing;
            CHECK(static_cast<int>(e->amount) == -1);
        }
    }
    CHECK(back == atHome);
    CHECK(sim.things().registry().all_of<PlayerControl, Position>(back));
}

TEST_CASE("joined world: a neighbour's ground and trees are the land the horizon draws") {
    Sim sim(joinedSettings(), joinedDefs());
    int tile = -1, dx = 0, dy = 0;
    float x = 0.0f, y = 0.0f;
    JOINED_REQUIRE(joinedLane(sim, tile, x, y, dx, dy));
    const Sim* there = sim.holdJoinedMap(tile);
    JOINED_REQUIRE(there != nullptr);
    int ox = 0, oy = 0, size = 0;
    JOINED_REQUIRE(sim.tilePlace(tile, ox, oy, size));
    const OuterLand& land = *sim.outerLand();
    int off = 0, open = 0, trees = 0, same = 0;
    for (int cy = 0; cy < size; ++cy) {
        for (int cx = 0; cx < size; ++cx) {
            const CellPos c{cx, cy, 0};
            // Rock faces are steps on the grid and slopes in the far view, so only the open ground is compared; the
            // map levels the ground under its ruins in steps of 25 cm.
            const bool rock = there->map().terrain(c) == Terrain::Rock || land.at(ox + cx, oy + cy).rock > 0.1f;
            const float real = there->map().groundHeight(c);
            open += rock ? 0 : 1;
            off += !rock && std::fabs(real - land.at(ox + cx, oy + cy).ground) > 0.3f ? 1 : 0;
            const bool drawn = land.treeAt(ox + cx, oy + cy);
            trees += drawn ? 1 : 0;
            same += drawn && there->plants().isTree(c) ? 1 : 0;
        }
    }
    CHECK(open > size * size / 4);
    CHECK(off < open / 100);
    CHECK(trees > 0);
    CHECK(same > trees * 9 / 10);
    // Past its own edge the neighbour stands in the same land.
    for (float a = 5.0f; a < 200.0f; a += 13.0f) {
        CHECK(there->map().heightAt(a, static_cast<float>(size) + 40.0f) == doctest::Approx(sim.map().heightAt(a + static_cast<float>(ox), static_cast<float>(oy + size) + 40.0f)));
    }
}

TEST_CASE("joined world: a tile nobody is near sleeps in its save and wakes as it was, with its plants grown") {
    Sim sim(joinedSettings(), joinedDefs());
    int tile = -1, dx = 0, dy = 0;
    float x = 0.0f, y = 0.0f;
    JOINED_REQUIRE(joinedLane(sim, tile, x, y, dx, dy));
    Entity pawn = joinedHero(sim);
    joinedPut(sim, pawn, x, y);
    for (int i = 0; i < 20; ++i) {
        sim.step();
    }
    JOINED_REQUIRE(sim.otherMap(tile) != nullptr);
    const size_t things = sim.otherMap(tile)->things().count();
    // Everybody to the far side of the colony: over 300 m from it only on a bigger map, so off by the settings' own sleep distance.
    const float far = static_cast<float>(sim.map().width()) * 0.5f;
    entt::registry& reg = sim.things().registry();
    for (const auto [e, c, pos] : reg.view<const Colonist, Position>().each()) {
        (void)c;
        pos.x = far - static_cast<float>(dx) * 100.0f;
        pos.y = far - static_cast<float>(dy) * 100.0f;
    }
    CHECK(sim.sleepingMaps().empty());
    // The same through a save, with a shorter sleep distance.
    const std::shared_ptr<const DefDatabase> near = joinedDefs(true);
    SaveLoadResult loaded = loadSim(saveSim(sim), near);
    CHECK(loaded.error == "");
    JOINED_REQUIRE(loaded.sim != nullptr);
    Sim& again = *loaded.sim;
    JOINED_REQUIRE(again.otherMap(tile) != nullptr);
    for (int i = 0; i < 301; ++i) {
        again.step();
    }
    CHECK(again.otherMap(tile) == nullptr);
    JOINED_REQUIRE(again.sleepingMaps().size() >= 1);
    // A save keeps it asleep, and both games stay the same game.
    SaveLoadResult copy = loadSim(saveSim(again), near);
    CHECK(copy.error == "");
    JOINED_REQUIRE(copy.sim != nullptr);
    CHECK(copy.sim->stateHash() == again.stateHash());
    for (Sim* s : {&again, copy.sim.get()}) {
        const Entity hero = joinedHero(*s);
        JOINED_REQUIRE(hero != kNoEntity);
        Position& pos = s->things().registry().get<Position>(hero);
        pos.x = x;
        pos.y = y;
        for (int i = 0; i < 30; ++i) {
            s->step();
        }
        JOINED_REQUIRE(s->otherMap(tile) != nullptr);
        CHECK(s->otherMap(tile)->time().seconds == s->time().seconds);
        const size_t now = s->otherMap(tile)->things().count();
        CHECK(now + 20 > things);
        CHECK(now < things + 20);
    }
    CHECK(copy.sim->stateHash() == again.stateHash());
}

TEST_CASE("joined world: the colony goes on just the same while the player's tile runs beside it") {
    // It is never slowed or roughed out, so food, work and health come out the same: six hours of work.
    Sim alone(joinedSettings(), joinedDefs());
    Sim beside(joinedSettings(), joinedDefs());
    int tile = -1, dx = 0, dy = 0;
    float x = 0.0f, y = 0.0f;
    JOINED_REQUIRE(joinedLane(beside, tile, x, y, dx, dy));
    JOINED_REQUIRE(beside.holdJoinedMap(tile) != nullptr);
    for (int i = 0; i < 6 * 3600; ++i) {
        alone.step();
        beside.step();
    }
    const entt::registry& a = alone.things().registry();
    const entt::registry& b = beside.things().registry();
    int people = 0;
    for (const auto [e, c, pos] : a.view<const Colonist, const Position>().each()) {
        (void)c;
        JOINED_REQUIRE(b.valid(e));
        JOINED_REQUIRE(b.all_of<Position>(e));
        const Position& other = b.get<Position>(e);
        CHECK(other.x == pos.x);
        CHECK(other.y == pos.y);
        CHECK(b.get<Needs>(e).food == a.get<Needs>(e).food);
        CHECK(b.get<Needs>(e).rest == a.get<Needs>(e).rest);
        ++people;
    }
    CHECK(people > 0);
    CHECK(alone.things().count() == beside.things().count());
}
