// One connected world (sneed 2026-12-23, docs/design/joined-world.md): the tiles in one frame, walked across with no loading.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/CityGround.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Combat.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Events.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Health.h"
#include "ColonySim/JoinedWorld.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Needs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/OuterLand.h"
#include "ColonySim/PawnCarry.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Raids.h"
#include "ColonySim/Railway.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Riding.h"
#include "ColonySim/RoadTraffic.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/Trade.h"
#include "ColonySim/Trains.h"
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

// The game's own defs, with 1 km tiles: the world has its city and railway only with the data folder's scenes.
std::shared_ptr<const DefDatabase> joinedGameDefs() {
    auto db = std::make_shared<DefDatabase>();
    std::vector<std::string> errors;
    return DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors) ? db : nullptr;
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

// The neighbour that a spot of the colony's land belongs to. The rows lie half a tile over, so two of them share the north side.
int joinedTileAt(const Sim& sim, float x, float y) {
    for (int dir = 0; dir < 8; ++dir) {
        const int tile = sim.world()->neighbour(sim.world()->startTile(), dir);
        int ox = 0, oy = 0, size = 0;
        if (tile >= 0 && sim.tilePlace(tile, ox, oy, size) && x >= static_cast<float>(ox) + 2.0f && y >= static_cast<float>(oy) &&
            x < static_cast<float>(ox + size) - 2.0f && y < static_cast<float>(oy + size)) {
            return tile;
        }
    }
    return -1;
}

// A neighbour straight beside the colony, and a clear lane over the line into it: from (x, y) going (dx, dy).
bool joinedLane(const Sim& sim, int& tile, float& x, float& y, int& dx, int& dy) {
    const float half = static_cast<float>(sim.map().width()) * 0.5f;
    for (int dir = 0; dir < 8; ++dir) {
        dx = World::kNeighbourDx[dir];
        dy = World::kNeighbourDy[dir];
        if (dx * dy != 0) {
            continue;
        }
        for (int k = -100; k <= 100; k += 2) {
            const float side = static_cast<float>(k) + 0.5f;
            const auto at = [&](float along, float& px, float& py) {
                px = half + static_cast<float>(dx) * along + (dx == 0 ? side : 0.0f);
                py = half + static_cast<float>(dy) * along + (dy == 0 ? side : 0.0f);
            };
            float ox = 0.0f, oy = 0.0f;
            at(half + 26.0f, ox, oy);
            tile = joinedTileAt(sim, ox, oy);
            if (tile < 0 || !sim.world()->canVisit(tile)) {
                continue;
            }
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
    CHECK((dy == 0 ? ox == dx * 256 : std::abs(ox) == 128));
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
            // A river over the tile's lowest water stands a fixed depth over its bed, so its bed isn't compared either.
            const OuterLandPoint drawnAt = land.at(ox + cx, oy + cy);
            const bool river = drawnAt.hasWater() && std::fabs(drawnAt.waterLevel - there->map().waterTable()) > 0.02f;
            const bool rock = river || there->map().terrain(c) == Terrain::Rock || drawnAt.rock > 0.1f;
            const float real = there->map().groundHeight(c);
            open += rock ? 0 : 1;
            off += !rock && std::fabs(real - land.at(ox + cx, oy + cy).ground) > 0.3f ? 1 : 0;
            const bool drawn = land.treeAt(ox + cx, oy + cy);
            trees += drawn ? 1 : 0;
            same += drawn && there->plants().isTree(c) ? 1 : 0;
        }
    }
    CHECK(open > size * size / 4);
    CHECK(off < open * 3 / 100);  // the levelled floors of its ruins, on sloping ground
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

namespace {

// Drives, rides or walks the hero over the line; where it is afterwards, kNoEntity if it never got there.
Entity joinedGoOver(Sim& sim, Entity pawn, int dx, int dy, bool pilot, int most = 400) {
    for (int i = 0; i < most; ++i) {
        if (pilot) {
            PilotCommand p;
            p.pawn = pawn;
            p.fx = static_cast<float>(dx) * 0.6f;
            p.fy = static_cast<float>(dy) * 0.6f;
            sim.submit(p);
        } else {
            const Position& from = sim.things().registry().get<Position>(pawn);
            sim.submit(DirectMoveCommand{pawn, from.x + 0.1f * static_cast<float>(dx), from.y + 0.1f * static_cast<float>(dy)});
        }
        sim.step();
        if (const Event* e = joinedCrossed(sim)) {
            return e->thing;
        }
    }
    return kNoEntity;
}

Entity joinedEnemy(Sim& sim, float x, float y, const char* gun) {
    const Entity e = sim.things().spawn("Human", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
    if (e == kNoEntity) {
        return e;
    }
    sim.things().registry().emplace_or_replace<Faction>(e, Faction{sim.raids().factionId("Pirate")});
    if (gun != nullptr) {
        sim.combat().equip(e, sim.things().make(sim.defs().idOf("Things", gun)));
    }
    Fighter f;
    f.advances = true;
    f.anchor = CellPos{static_cast<int>(x), static_cast<int>(y), 0};
    sim.things().registry().emplace_or_replace<Fighter>(e, f);
    return e;
}

}  // namespace

TEST_CASE("joined world: a horse, a buggy with a passenger and a carried friend go over the line with whoever takes them") {
    int tile = -1, dx = 0, dy = 0;
    float x = 0.0f, y = 0.0f;
    std::string why;
    {
        Sim sim(joinedSettings(), joinedDefs());
        JOINED_REQUIRE(joinedLane(sim, tile, x, y, dx, dy));
        const Entity pawn = joinedHero(sim);
        joinedPut(sim, pawn, x, y);
        const Entity horse = sim.things().spawn("Horse", CellPos{static_cast<int>(x), static_cast<int>(y), 0});
        JOINED_REQUIRE(horse != kNoEntity);
        sim.things().registry().get<Animal>(horse).wild = false;
        JOINED_REQUIRE(sim.riding().mount(pawn, horse, false, why));
        const Entity over = joinedGoOver(sim, pawn, dx, dy, true);
        JOINED_REQUIRE(over != kNoEntity);
        Sim& there = *sim.otherMap(tile);
        JOINED_REQUIRE(there.riding().onAnimal(over));
        const Entity mount = there.riding().of(over)->mount;
        CHECK(there.things().registry().get<Mount>(mount).rider == over);
        CHECK(there.things().registry().get<Animal>(mount).wild == false);
        CHECK(there.riding().of(over)->pace > 0.02f);  // in stride
        CHECK_FALSE(sim.things().registry().all_of<Position>(horse));
        // Still ridden a while later, and the saved game is the same game.
        for (int i = 0; i < 60; ++i) {
            sim.step();
        }
        CHECK(sim.otherMap(tile)->riding().onAnimal(over));
        SaveLoadResult loaded = loadSim(saveSim(sim), joinedDefs());
        CHECK(loaded.error == "");
        JOINED_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim.stateHash());
    }
    {
        Sim sim(joinedSettings(), joinedDefs());
        const Entity pawn = joinedHero(sim);
        Entity mate = kNoEntity;
        for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
            (void)pos;
            mate = !c.protagonist && (mate == kNoEntity || e < mate) ? e : mate;
        }
        JOINED_REQUIRE(mate != kNoEntity);
        joinedPut(sim, pawn, x, y);
        uint32_t buggy = 0;
        JOINED_REQUIRE(sim.aircraft().spawn(sim.defs().idOf("Things", "Vehicle_Buggy"), x, y, std::atan2(static_cast<float>(dy), static_cast<float>(dx)), kPlayerFaction, buggy, why));
        JOINED_REQUIRE(sim.riding().mountCraft(pawn, buggy, 0, false, why));
        JOINED_REQUIRE(sim.riding().mountCraft(mate, buggy, 1, false, why));
        sim.submit(DraftCommand{mate, true});
        const Entity over = joinedGoOver(sim, pawn, dx, dy, true, 900);
        JOINED_REQUIRE(over != kNoEntity);
        CHECK(sim.aircraft().find(buggy) == nullptr);
        Sim& there = *sim.otherMap(tile);
        const Aircraft* car = there.aircraft().ridden(over);
        JOINED_REQUIRE(car != nullptr);
        CHECK(std::hypot(car->vx, car->vy) > 1.0f);
        int aboard = 0;
        for (const auto [e, r] : there.things().registry().view<const Rider>().each()) {
            aboard += r.craft == car->id ? 1 : 0;
        }
        CHECK(aboard == 2);
        CHECK(sim.things().registry().all_of<AwayPawn>(mate));
    }
    {
        Sim sim(joinedSettings(), joinedDefs());
        const Entity pawn = joinedHero(sim);
        joinedPut(sim, pawn, x, y);
        Entity mate = kNoEntity;
        for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
            (void)pos;
            mate = !c.protagonist && (mate == kNoEntity || e < mate) ? e : mate;
        }
        JOINED_REQUIRE(mate != kNoEntity);
        sim.things().registry().get<Position>(mate) = sim.things().registry().get<Position>(pawn);
        Rng rng(5);
        const std::vector<std::string> labels = sim.health().partLabels(sim.things().registry().get<Thing>(mate).def);
        for (const char* part : {"torso", "left leg", "right leg", "left arm"}) {
            const auto it = std::find(labels.begin(), labels.end(), part);
            sim.health().applyDamage(mate, sim.health().damageTypeId("Blunt"), std::string(part) == "left leg" ? 60.0f : 20.0f,
                                     static_cast<int>(it - labels.begin()), rng);
        }
        JOINED_REQUIRE(sim.health().incapacitated(mate));
        const bool lifted = sim.pawnCarrier().pickUp(pawn, mate, why);
        CHECK_MESSAGE(lifted, why);
        for (int i = 0; i < sim.pawnCarrier().liftSteps() + 2; ++i) {
            sim.step();
        }
        const Entity over = joinedGoOver(sim, pawn, dx, dy, false, 900);
        JOINED_REQUIRE(over != kNoEntity);
        Sim& there = *sim.otherMap(tile);
        const Entity body = there.pawnCarrier().carrying(over);
        JOINED_REQUIRE(body != kNoEntity);
        CHECK(there.health().incapacitated(body));
        sim.step();
        CHECK(there.pawnCarrier().carrying(over) == body);
    }
}

TEST_CASE("joined world: an enemy comes over the line after somebody it fights, and shots fly on into the next tile") {
    Sim sim(joinedSettings(), joinedDefs());
    int tile = -1, dx = 0, dy = 0;
    float x = 0.0f, y = 0.0f;
    JOINED_REQUIRE(joinedLane(sim, tile, x, y, dx, dy));
    Entity pawn = joinedHero(sim);
    joinedPut(sim, pawn, x, y);
    // Nobody at home for it to turn on instead.
    std::vector<Entity> rest;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (!c.protagonist) {
            rest.push_back(e);
        }
    }
    for (const Entity e : rest) {
        sim.things().destroy(e);
    }
    const Entity pirate = joinedEnemy(sim, x - 3.0f * static_cast<float>(dx), y - 3.0f * static_cast<float>(dy), nullptr);
    JOINED_REQUIRE(pirate != kNoEntity);
    entt::registry& reg = sim.things().registry();
    for (int i = 0; i < 30 && reg.get<Fighter>(pirate).known.empty(); ++i) {
        sim.step();
    }
    CHECK_FALSE(reg.get<Fighter>(pirate).known.empty());
    const Entity over = joinedGoOver(sim, pawn, dx, dy, false, 600);
    JOINED_REQUIRE(over != kNoEntity);
    int steps = 0;
    for (; steps < 900 && sim.joinedStats().chasers == 0; ++steps) {
        sim.step();
    }
    JOINED_REQUIRE(sim.joinedStats().chasers == 1);
    MESSAGE("came over after " << steps / 30.0 << " s");
    Sim& there = *sim.otherMap(tile);
    Entity chaser = kNoEntity;
    for (const auto [e, f, side] : there.things().registry().view<const Fighter, const Faction>().each()) {
        (void)f;
        chaser = side.id == sim.raids().factionId("Pirate") ? e : chaser;
    }
    JOINED_REQUIRE(chaser != kNoEntity);
    for (int i = 0; i < 60; ++i) {
        sim.step();
    }
    CHECK_FALSE(there.things().registry().get<Fighter>(chaser).known.empty());  // it has them in sight again
    // A saved game keeps the chase.
    SaveLoadResult loaded = loadSim(saveSim(sim), joinedDefs());
    CHECK(loaded.error == "");
    JOINED_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    // With nobody left to chase it goes home again.
    there.things().destroy(over);
    there.things().registry().get<Fighter>(chaser).known.clear();
    there.things().registry().get<Fighter>(chaser).target = kNoEntity;
    for (int i = 0; i < 4000 && sim.joinedStats().chasers < 2; ++i) {
        sim.step();
    }
    CHECK(sim.joinedStats().chasers == 2);

    // Shots over the line.
    Sim range(joinedSettings(), joinedDefs());
    pawn = joinedHero(range);
    joinedPut(range, pawn, x + 8.0f * static_cast<float>(dx), y + 8.0f * static_cast<float>(dy));
    JOINED_REQUIRE(range.holdJoinedMap(tile) != nullptr);
    range.combat().equip(pawn, range.things().make(range.defs().idOf("Things", "Gun_AssaultRifle")));
    std::string why;
    for (int i = 0; i < 300 && range.joinedStats().shotsOver == 0; ++i) {
        const Position& at = range.things().registry().get<Position>(pawn);
        const float tx = at.x + 3.0f * static_cast<float>(dx);
        const float ty = at.y + 3.0f * static_cast<float>(dy);
        range.combat().shoot(pawn, kNoEntity, tx, ty, range.map().heightAt(at.x, at.y) + 2.0f, true, &why);
        range.step();
    }
    CHECK_MESSAGE(range.joinedStats().shotsOver > 0, why);
}

TEST_CASE("joined world: roads and tracks of neighbouring tiles meet at the line, at the same height") {
    SimSettings s = joinedSettings();
    s.world.generator = World::kHomeGenerator;
    const auto defs = joinedGameDefs();
    JOINED_REQUIRE(defs != nullptr);
    Sim sim(s, defs);
    JOINED_REQUIRE(sim.world() != nullptr);
    const World& world = *sim.world();
    int links = 0, rails = 0;
    // On paper: every link of the whole world, both ways round.
    for (int tile = 0; tile < world.tileCount(); ++tile) {
        if (!world.tile(tile).rail && world.tile(tile).road == RoadKind::None) {
            continue;
        }
        WorldSite a = world.siteFor(tile);
        joinedRouteSides(world, tile, a);
        for (int dir = 0; dir < 8; ++dir) {
            const size_t d = static_cast<size_t>(dir);
            const int other = world.neighbour(tile, dir);
            if (other < 0 || (!a.railEdges[d] && a.roadEdges[d] == RoadKind::None)) {
                continue;
            }
            WorldSite b = world.siteFor(other);
            joinedRouteSides(world, other, b);
            const size_t back = static_cast<size_t>(world.directionTo(other, tile));
            const int odd = world.tileY(tile) & 1;
            const int otherOdd = world.tileY(other) & 1;
            // How far the other tile lies to the east, in tiles.
            const float east = static_cast<float>(World::kNeighbourDx[dir]) + 0.5f * static_cast<float>(otherOdd - odd);
            const bool beside = World::kNeighbourDy[dir] == 0;
            ++links;
            if (a.railEdges[d]) {
                ++rails;
                CHECK(b.railEdges[back]);
                CHECK(a.railCross[d] == doctest::Approx(b.railCross[back] + (beside ? 0.0f : east)));
            }
            if (a.roadEdges[d] != RoadKind::None) {
                CHECK(a.roadCross[d] == doctest::Approx(b.roadCross[back] + (beside ? 0.0f : east)));
                CHECK((!a.railEdges[d] || std::fabs(a.roadCross[d] - a.railCross[d]) > 0.1f));
            }
        }
    }
    CHECK(links > 20);
    CHECK(rails > 5);
}

TEST_CASE("joined world: the railway runs on over the line without a step") {
    // Two tiles in the middle of a line, one after the other.
    const auto defs = joinedGameDefs();
    JOINED_REQUIRE(defs != nullptr);
    SimSettings s = joinedSettings();
    s.world.generator = World::kHomeGenerator;
    Sim sim(s, defs);
    JOINED_REQUIRE(sim.world() != nullptr);
    const World& world = *sim.world();
    int start = -1, next = -1;
    for (const std::vector<int>& line : world.railLines()) {
        for (size_t i = 1; i + 2 < line.size() && start < 0; ++i) {
            const auto plain = [&](int t) { return world.tile(t).settlement == kNoSettlement && world.canVisit(t); };
            if (plain(line[i]) && plain(line[i + 1]) && world.tileY(line[i]) != world.tileY(line[i + 1])) {
                start = line[i];
                next = line[i + 1];
            }
        }
    }
    JOINED_REQUIRE(start >= 0);
    const Sim* here = sim.holdJoinedMap(start);
    const Sim* there = sim.holdJoinedMap(next);
    JOINED_REQUIRE(here != nullptr);
    JOINED_REQUIRE(there != nullptr);
    JOINED_REQUIRE(here->railway() != nullptr);
    JOINED_REQUIRE(there->railway() != nullptr);
    int hx = 0, hy = 0;
    int ox = 0, oy = 0, size = 0;
    JOINED_REQUIRE(sim.tilePlace(start, hx, hy, size));
    JOINED_REQUIRE(sim.tilePlace(next, ox, oy, size));
    ox -= hx;
    oy -= hy;
    float best = 1e9f, step = 1e9f;
    for (const RailRoute& a : here->railway()->routes) {
        for (const RailRoute& b : there->railway()->routes) {
            for (const size_t i : {size_t{0}, a.x.size() - 1}) {
                for (const size_t j : {size_t{0}, b.x.size() - 1}) {
                    const float gap = std::hypot(a.x[i] - b.x[j] - static_cast<float>(ox), a.y[i] - b.y[j] - static_cast<float>(oy));
                    if (gap < best) {
                        best = gap;
                        step = std::fabs(a.z[i] + sim.tileRise(start) - b.z[j] - sim.tileRise(next));  // a city district has its own height 0
                    }
                }
            }
        }
    }
    CHECK(best < 4.0f);
    CHECK(step < 0.6f);
}

TEST_CASE("joined world: far away too the land is what the world map says") {
    const auto defs = joinedGameDefs();
    JOINED_REQUIRE(defs != nullptr);
    SimSettings s = joinedSettings();
    s.world.generator = World::kHomeGenerator;
    Sim sim(s, defs);
    JOINED_REQUIRE(sim.world() != nullptr);
    const World& world = *sim.world();
    int seas = 0, wetSeas = 0, lands = 0, wetLands = 0;
    for (int t = 0; t < world.tileCount(); t += 7) {
        int ox = 0, oy = 0, size = 0;
        if (!sim.tilePlace(t, ox, oy, size)) {
            continue;
        }
        const OuterLandPoint p = sim.outerLand()->at(ox + size * 0.5, oy + size * 0.5);
        const bool wet = p.waterLevel == p.waterLevel && p.waterLevel > p.ground;
        (world.tile(t).water ? seas : lands) += 1;
        (world.tile(t).water ? wetSeas : wetLands) += wet ? 1 : 0;
    }
    CAPTURE(seas);
    CAPTURE(wetSeas);
    CAPTURE(lands);
    CAPTURE(wetLands);
    CHECK(seas > 20);
    CHECK(lands > 20);
    CHECK(wetSeas > seas * 9 / 10);
    CHECK(wetLands < lands / 10);
}

TEST_CASE("joined world: the big city stands level in the land beside it") {
    const auto defs = joinedGameDefs();
    JOINED_REQUIRE(defs != nullptr);
    SimSettings s = joinedSettings();
    s.world.generator = World::kHomeGenerator;
    Sim sim(s, defs);
    JOINED_REQUIRE(sim.world() != nullptr);
    const int city = cityTile(*sim.world(), *defs);
    JOINED_REQUIRE(city >= 0);
    int ox = 0, oy = 0, size = 0;
    JOINED_REQUIRE(sim.tilePlace(city, ox, oy, size));
    const float height = sim.tileRise(city);
    for (float a = 1.0f; a < static_cast<float>(size); a += 25.0f) {
        CHECK(sim.outerLand()->at(ox + a, oy - 1.0).ground == doctest::Approx(height).epsilon(0.02));
        CHECK(sim.outerLand()->at(ox - 1.0, oy + a).ground == doctest::Approx(height).epsilon(0.02));
    }
}

TEST_CASE("joined world: a train takes the player and a friend over the lines to the next stop") {
    const auto defs = joinedGameDefs();
    JOINED_REQUIRE(defs != nullptr);
    SimSettings s = joinedSettings();
    s.world.generator = World::kHomeGenerator;
    Sim sim(s, defs);
    JOINED_REQUIRE(sim.world() != nullptr);
    const World& world = *sim.world();
    const RailTimetable table(world, RailRules::read(*defs));
    // The shortest ride out of the city: its map is smaller than its tile, so the line has the furthest to go to meet the next one.
    const int from = cityTile(world, *defs);
    int to = -1;
    size_t tiles = 0;
    int64_t ride = 0;
    int by = -1;  // the line that goes there
    for (size_t l = 0; l < world.railLines().size(); ++l) {
        const std::vector<int>& line = world.railLines()[l];
        for (size_t i = 1; i < line.size() && line.front() == from; ++i) {
            const int64_t steps = world.canVisit(line[i]) ? table.travelSteps(from, line[i]) : -1;
            if (steps > 0 && (to < 0 || steps < ride)) {
                to = line[i];
                ride = steps;
                tiles = i;
                by = static_cast<int>(l);
            }
        }
    }
    JOINED_REQUIRE(to >= 0);
    MESSAGE("from ", from, " to ", to, ": ", tiles, " tiles, ", ride, " steps");

    // The player's colonist and a friend are at the city's stop.
    Entity hero = joinedHero(sim);
    Entity mate = kNoEntity;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        mate = !c.protagonist && (mate == kNoEntity || e < mate) ? e : mate;
    }
    JOINED_REQUIRE(mate != kNoEntity);
    const auto travel = [&]() {
        GodModeCommand go;
        go.action = GodModeAction::Travel;
        go.recipe = std::to_string(from);
        sim.submit(go);
        sim.step();
    };
    sim.things().registry().get<Colonist>(hero).protagonist = false;
    sim.things().registry().get<Colonist>(mate).protagonist = true;
    travel();
    JOINED_REQUIRE(sim.otherMap(from) != nullptr);
    mate = joinedHero(*sim.otherMap(from));
    JOINED_REQUIRE(mate != kNoEntity);
    sim.otherMap(from)->things().registry().get<Colonist>(mate).protagonist = false;
    sim.things().registry().get<Colonist>(hero).protagonist = true;
    travel();
    hero = joinedHero(*sim.otherMap(from));
    JOINED_REQUIRE(hero != kNoEntity);
    int tile = from;
    const auto order = [&](const Command& c) { sim.submit(MapCommand{tile, commandToText(c)}); };
    const auto here = [&]() -> Sim& { return *sim.otherMap(tile); };
    order(DraftCommand{mate, true});
    // Wait for a train that goes away from the city to stand there.
    uint32_t craft = 0;
    for (int i = 0; i < 20000 && craft == 0; ++i) {
        sim.step();
        for (const TrainView& v : here().trains()->trains()) {
            TrainSeat seat;
            if (v.standing && v.outward && v.line == by && here().trains()->seatAt(TrainSystem::craftOf(v), 1, seat)) {
                craft = TrainSystem::craftOf(v);
            }
        }
    }
    JOINED_REQUIRE(craft != 0);
    // Beside its door, the friend a few steps off.
    TrainSeat door;
    JOINED_REQUIRE(here().trains()->seatAt(craft, 14, door));
    int side = 0;
    for (const int way : {1, -1}) {
        const CellPos c{static_cast<int>(std::floor(door.pose.x - door.pose.dirY * 2.6f * way)), static_cast<int>(std::floor(door.pose.y + door.pose.dirX * 2.6f * way)), 0};
        side = side == 0 && here().map().inBounds(c) && here().map().walkable(c) ? way : side;
    }
    CHECK(side != 0);
    const auto stand = [&](Entity e, float off, float along) {
        here().jobs().interrupt(e, "test");
        Position& p = here().things().registry().get<Position>(e);
        p.x = door.pose.x - door.pose.dirY * off * static_cast<float>(side) + door.pose.dirX * along;
        p.y = door.pose.y + door.pose.dirX * off * static_cast<float>(side) + door.pose.dirY * along;
        p.level = 0;
        Mover& m = here().things().registry().get<Mover>(e);
        m.path.clear();
        m.next = 0;
        m.fromX = p.x;
        m.fromY = p.y;
    };
    stand(hero, 2.6f, 0.0f);
    stand(mate, 5.0f, 3.0f);
    order(ControlPawnCommand{hero});
    RideCommand on;
    on.pawn = hero;
    on.craft = craft;
    order(on);
    sim.step();
    for (const Event& e : here().events()) {
        if (e.type == EventType::CommandFailed) {
            MESSAGE(e.message);
        }
    }
    JOINED_REQUIRE(here().riding().of(hero) != nullptr);
    CHECK(here().riding().of(hero)->craft == craft);
    int waited = 0;
    while (here().riding().of(mate) == nullptr && waited < 600) {
        sim.step();
        ++waited;
    }
    MESSAGE("friend aboard after ", waited, " steps");
    CHECK(here().riding().of(mate) != nullptr);
    // They sit among the towns' people, nobody on somebody else's lap and nobody on the open cars.
    const auto strangers = [&]() {
        std::vector<int> seats;
        for (const auto [e, folk, r] : here().things().registry().view<const TrainFolk, const Rider>().each()) {
            TrainSeat seat;
            CHECK(folk.craft == r.craft);
            CHECK(here().trains()->seatAt(r.craft, r.seat, seat));
            CHECK(here().fighters().factionOf(e) != kPlayerFaction);
            if (r.craft == craft) {
                seats.push_back(r.seat);
            }
        }
        seats.push_back(here().riding().of(hero) != nullptr ? here().riding().of(hero)->seat : 0);
        std::sort(seats.begin(), seats.end());
        CHECK(std::adjacent_find(seats.begin(), seats.end()) == seats.end());
        return static_cast<int>(seats.size()) - 1;
    };
    const int metAboard = strangers();
    MESSAGE("strangers aboard ", metAboard);
    CHECK(metAboard >= 6);
    // Off it goes: nobody ever jumps, and both are aboard on every tile.
    float gx = 0.0f, gy = 0.0f, gz = 0.0f, furthest = 0.0f, highest = 0.0f, climb = 0.0f, jolt = 0.0f;
    bool placed = false, saved = false;
    int crossings = 0;
    const auto place = [&]() {
        int ox = 0, oy = 0, size = 0;
        sim.tilePlace(tile, ox, oy, size);
        TrainSeat seat;
        const Rider* r = here().riding().of(hero);
        const Position& p = here().things().registry().get<Position>(hero);
        const bool there = r != nullptr && here().trains()->seatAt(r->craft, r->seat, seat);
        CHECK(there);
        const float x = p.x + static_cast<float>(ox), y = p.y + static_cast<float>(oy), z = seat.pose.z + sim.tileRise(tile);
        if (placed) {
            const float gone = std::hypot(x - gx, y - gy);
            if (gone > furthest) {
                furthest = gone;
            }
            highest = std::max(highest, std::fabs(z - gz));
            jolt = std::max(jolt, std::fabs(z - gz - climb));  // a slope is fine, a sudden rise is a jump
            climb = z - gz;
        }
        gx = x;
        gy = y;
        gz = z;
        placed = true;
        return there;
    };
    bool aboard = true;
    int steps = 0;
    for (; steps < ride + 4000 && aboard && tile != to; ++steps) {
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::TileCrossed && static_cast<int>(e.count) == tile && (e.target == hero || e.target == mate)) {
                if (e.target == hero) {
                    hero = e.thing;
                    ++crossings;
                }
            }
        }
        for (const Event& e : sim.events()) {
            if (e.type == EventType::TileCrossed && e.thing == hero && static_cast<int>(e.amount) != tile) {
                tile = static_cast<int>(e.amount);
            }
        }
        aboard = place();
        if (crossings == 1 && !saved) {
            // Saved in the middle of the ride it is the same game.
            saved = true;
            SaveLoadResult loaded = loadSim(saveSim(sim), defs);
            CHECK(loaded.error == "");
            JOINED_REQUIRE(loaded.sim != nullptr);
            CHECK(loaded.sim->stateHash() == sim.stateHash());
        }
    }
    MESSAGE("longest step ", furthest, " m, highest ", highest, " m, jolt ", jolt, " m, crossings ", crossings, " in ", steps, " steps");
    CHECK(aboard);
    CHECK(tile == to);
    CHECK(crossings == static_cast<int>(tiles));
    for (int i = 0; i < 400; ++i) {
        sim.step();  // the last car is over the line too
    }
    const int stillAboard = strangers();
    MESSAGE("strangers still aboard over there ", stillAboard);
    CHECK(stillAboard >= metAboard / 3);
    CHECK(furthest < 2.0f);
    CHECK(highest < 0.5f);  // the line climbs the open land between tiles, up to about 40 % near Thalassa
    CHECK(jolt < 0.2f);
    // Not while it moves; at the stop both get off onto the platform.
    order(RideCommand{RideAction::Dismount, hero});
    sim.step();
    CHECK(here().riding().of(hero) != nullptr);
    TrainSeat now;
    for (int i = 0; i < 4000 && !(here().trains()->seatAt(craft, 1, now) && now.standing); ++i) {
        sim.step();
    }
    CHECK(now.standing);
    order(RideCommand{RideAction::Dismount, hero});
    sim.step();
    CHECK(here().riding().of(hero) == nullptr);
    int left = 0;
    for (const auto [e, r] : here().things().registry().view<const Rider>().each()) {
        left += rideOnTrain(r.craft) && !here().things().registry().all_of<TrainFolk>(e) ? 1 : 0;
    }
    CHECK(left == 0);
    const Position& p = here().things().registry().get<Position>(hero);
    CHECK(here().map().walkable(CellPos{static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), 0}));
    int people = 0;
    for (const auto [e, c, pos] : here().things().registry().view<const Colonist, const Position>().each()) {
        (void)c;
        people += here().fighters().factionOf(e) == kPlayerFaction && std::hypot(pos.x - p.x, pos.y - p.y) < 40.0f ? 1 : 0;
    }
    CHECK(people == 2);
}

TEST_CASE("joined world: people of a town drive out over the line onto the next tile, and others arrive, park and walk about") {
    const auto defs = joinedDefs();
    Sim sim(joinedSettings(), defs);
    sim.step();
    const World& world = *sim.world();
    const RoadTraffic& roads = sim.roadTraffic();
    std::vector<Entity> people;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        people.push_back(e);
    }
    std::sort(people.begin(), people.end());
    JOINED_REQUIRE(people.size() >= 2);
    const auto travel = [&](Entity who, int tile) {
        for (const auto [e, c] : sim.things().registry().view<Colonist>().each()) {
            c.protagonist = e == who;
        }
        GodModeCommand go;
        go.action = GodModeAction::Travel;
        go.recipe = std::to_string(tile);
        sim.submit(go);
        sim.step();
        return sim.otherMap(tile) != nullptr && sim.otherMap(tile)->settings().world.joined;
    };
    const auto on = [&](int tile, uint32_t who) -> const RoadRun* {
        for (const RoadRun& r : sim.otherMap(tile)->roadTraffic().state().runs) {
            if (r.key == who) {
                return &r;
            }
        }
        return nullptr;
    };
    // A town somebody drives out of, by a tile one can stand on. Tiles this small are often too steep for a road that fits, so
    // it is one where the way ends at the line between the two and goes on beyond it.
    int from = -1;
    int next = -1;
    uint32_t key = 0;
    std::vector<int> tried;
    for (const RoadTraveller& t : roads.travellers()) {
        const std::vector<int>& way = roads.routeOf(t);
        if (t.machine.empty() || way.size() < 3 || !world.canVisit(way[0]) || !world.canVisit(way[1]) || sim.trade().hostile(t.faction) || way[0] == world.startTile() ||
            way[1] == world.startTile() || std::find(tried.begin(), tried.end(), way[0]) != tried.end() || tried.size() > 12) {
            continue;
        }
        tried.push_back(way[0]);
        if (!travel(people[0], way[0]) || !travel(people[1], way[1])) {
            continue;
        }
        Sim& town = *sim.otherMap(way[0]);
        for (const auto [e, c, pos] : town.things().registry().view<const Colonist, Position>().each()) {
            pos.x = 4.5f;  // out of their way
            pos.y = 4.5f;
        }
        std::string error;
        if (!town.roadTraffic().bring(t.key, error)) {
            MESSAGE("tile " << way[0] << ": " << error);
            continue;
        }
        JOINED_REQUIRE(on(way[0], t.key) != nullptr);
        const RoadRun& run = *on(way[0], t.key);
        int ax = 0, ay = 0, bx = 0, by = 0, size = 0;
        JOINED_REQUIRE(sim.tilePlace(way[0], ax, ay, size));
        JOINED_REQUIRE(sim.tilePlace(way[1], bx, by, size));
        const float ex = run.way.back().first + static_cast<float>(ax - bx);
        const float ey = run.way.back().second + static_cast<float>(ay - by);
        const float side = static_cast<float>(size) + 6.0f;
        if (ex < -6.0f || ey < -6.0f || ex > side || ey > side || !sim.otherMap(way[1])->roadTraffic().canTakeOver(run, way[0])) {
            MESSAGE("tile " << way[0] << ": no road through to " << way[1]);
            sim.otherMap(way[0])->roadTraffic().leave(run.id);
            continue;
        }
        from = way[0];
        next = way[1];
        key = t.key;
        break;
    }
    JOINED_REQUIRE(key != 0);
    const size_t many = on(from, key)->people.size();
    int steps = 0;
    for (; steps < 9000 && on(next, key) == nullptr && on(from, key) != nullptr; ++steps) {
        sim.step();
    }
    MESSAGE("over the line after " << steps << " steps, " << many << " aboard");
    JOINED_REQUIRE(on(next, key) != nullptr);
    CHECK(on(from, key) == nullptr);
    CHECK(on(next, key)->people.size() == many);
    const Aircraft* const car = sim.otherMap(next)->aircraft().find(on(next, key)->craft);
    JOINED_REQUIRE(car != nullptr);
    CHECK(car->rider != kNoEntity);
    CHECK(std::hypot(car->vx, car->vy) > 2.0f);  // it rolls on, it doesn't start again from a stand
    for (steps = 0; steps < 9000 && on(next, key) != nullptr; ++steps) {
        sim.step();
    }
    MESSAGE("through after " << steps << " steps");
    CHECK(steps < 9000);
    // Somebody who comes to that town for the day.
    uint32_t guest = 0;
    for (const RoadTraveller& t : roads.travellers()) {
        std::string error;
        if (guest == 0 && !t.machine.empty() && roads.routeOf(t).back() == from && !sim.trade().hostile(t.faction) && sim.otherMap(from)->roadTraffic().bring(t.key, error)) {
            guest = t.key;
        }
    }
    JOINED_REQUIRE(guest != 0);
    bool parked = false;
    float walked = 0.0f;
    for (steps = 0; steps < 9000 && on(from, guest) != nullptr && walked < 6.0f; ++steps) {
        sim.step();
        const RoadRun* const r = on(from, guest);
        if (r == nullptr || r->phase != RoadPhase::Stay) {
            continue;
        }
        const Aircraft* const a = sim.otherMap(from)->aircraft().find(r->craft);
        JOINED_REQUIRE(a != nullptr);
        parked = parked || (a->rider == kNoEntity && std::hypot(a->vx, a->vy) < 0.1f);
        for (const Entity e : r->people) {
            const Position& p = sim.otherMap(from)->things().registry().get<Position>(e);
            walked = std::max(walked, std::hypot(p.x - a->x, p.y - a->y));
        }
    }
    MESSAGE("arrived and walking after " << steps << " steps");
    CHECK(parked);
    CHECK(walked >= 6.0f);
}
