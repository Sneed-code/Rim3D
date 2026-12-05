// Trips by flying machine to other world tiles (docs/design/outland.md step 3, part 2).
#include "ColonySim/Aircraft.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"

#include <doctest.h>

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace colony;

#define SHUTTLE_REQUIRE(cond)         \
    do {                              \
        const bool shuttleOk = (cond); \
        CHECK(shuttleOk);             \
        if (!shuttleOk) {             \
            return;                   \
        }                             \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> shuttleDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (!db) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

SimSettings shuttleSettings() {
    SimSettings s;
    s.seed = 42;
    s.mapSize = 64;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

std::vector<Entity> shuttleColonists(const Sim& sim) {
    std::vector<Entity> out;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        if (!c.protagonist) {
            out.push_back(e);
        }
    }
    std::sort(out.begin(), out.end());
    return out;
}

int shuttleNextTile(const Sim& sim) {
    const World& w = *sim.world();
    for (int d = 0; d < 8; ++d) {
        const int tile = w.neighbour(w.startTile(), d);
        if (tile >= 0 && w.canVisit(tile) && w.tile(tile).settlement == kNoSettlement) {
            return tile;
        }
    }
    return -1;
}

bool shuttleStepUntil(Sim& sim, EventType type, int limit, const Event** found = nullptr) {
    for (int i = 0; i < limit; ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == type) {
                if (found != nullptr) {
                    *found = &e;
                }
                return true;
            }
        }
    }
    return false;
}

bool shuttleFailed(const Sim& sim, uint64_t id, std::string* why = nullptr) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            if (why != nullptr) {
                *why = e.message;
            }
            return true;
        }
    }
    return false;
}

std::string shuttleName(const Sim& sim, Entity e) {
    const Colonist* c = sim.colonistOf(e);
    return c != nullptr ? c->firstName + " " + c->lastName : std::string();
}

}  // namespace

TEST_CASE("Shuttle trips: flown to the next tile with a passenger, it lands there and both get out; then home again") {
    Sim sim(shuttleSettings(), shuttleDefs());
    sim.stepMany(5);
    const std::vector<Entity> pawns = shuttleColonists(sim);
    SHUTTLE_REQUIRE(pawns.size() >= 2);
    const int tile = shuttleNextTile(sim);
    SHUTTLE_REQUIRE(tile >= 0);
    const Entity pilot = pawns[0];
    const std::string pilotName = shuttleName(sim, pilot);
    // The shuttle beside the pilot; the crash-landed colonists stand close by and get in as passengers.
    const Position at = sim.things().registry().get<Position>(pilot);
    AircraftCommand spawn;
    spawn.action = AircraftAction::Spawn;
    spawn.def = "Shuttle_Flyer";
    spawn.x = at.x + 2.0f;
    spawn.y = at.y;
    sim.submit(spawn);
    sim.step();
    SHUTTLE_REQUIRE(sim.aircraft().all().size() == 1);
    const uint32_t id = sim.aircraft().all().front().id;
    AircraftCommand mount;
    mount.action = AircraftAction::Mount;
    mount.id = id;
    mount.pawn = pilot;
    const uint64_t mounted = sim.submit(mount);
    sim.step();
    std::string why;
    INFO(why);
    SHUTTLE_REQUIRE(!shuttleFailed(sim, mounted, &why));
    // Refused: to the tile it is on, past the world, without a pilot (tested last).
    AircraftCommand travel;
    travel.action = AircraftAction::Travel;
    travel.id = id;
    travel.tile = sim.world()->startTile();
    const uint64_t same = sim.submit(travel);
    travel.tile = 1 << 30;
    const uint64_t nowhere = sim.submit(travel);
    sim.step();
    CHECK(shuttleFailed(sim, same));
    CHECK(shuttleFailed(sim, nowhere));
    travel.tile = tile;
    const uint64_t go = sim.submit(travel);
    sim.step();
    SHUTTLE_REQUIRE(!shuttleFailed(sim, go, &why));
    // Passengers got in; the pilot flies it off the map, and it is gone from every map.
    Entity rider = kNoEntity;
    for (const Entity e : pawns) {
        if (e != pilot && !sim.things().spawned(e) && rider == kNoEntity) {
            rider = e;
        }
    }
    SHUTTLE_REQUIRE(rider != kNoEntity);
    const std::string riderName = shuttleName(sim, rider);
    SHUTTLE_REQUIRE(sim.shuttleTrips().size() == 1);
    SHUTTLE_REQUIRE(shuttleStepUntil(sim, EventType::ShuttleDeparted, 3000));
    CHECK(sim.aircraft().all().empty());
    CHECK_FALSE(sim.things().spawned(pilot));
    CHECK(sim.shuttleTrips().front().pawns.size() >= 2);
    // Halfway there it saves and loads to the same game.
    sim.stepMany(10);
    {
        SaveLoadResult loaded = loadSim(saveSim(sim), shuttleDefs());
        INFO(loaded.error);
        SHUTTLE_REQUIRE(loaded.sim != nullptr);
        CHECK(loaded.sim->stateHash() == sim.stateHash());
        CHECK(loaded.sim->shuttleTrips().size() == 1);
    }
    // It comes in over the tile's map (made now) and lands; both get out there.
    SHUTTLE_REQUIRE(shuttleStepUntil(sim, EventType::ShuttleLanded, 6000));
    CHECK(sim.shuttleTrips().empty());
    const Sim* there = sim.otherMap(tile);
    SHUTTLE_REQUIRE(there != nullptr);
    SHUTTLE_REQUIRE(there->aircraft().all().size() == 1);
    CHECK(there->aircraft().all().front().phase == AircraftPhase::Settling);
    std::vector<std::string> landed;
    Entity pilotThere = kNoEntity;
    for (const auto [e, c, pos] : there->things().registry().view<const Colonist, const Position>().each()) {
        (void)pos;
        landed.push_back(c.firstName + " " + c.lastName);
        if (c.firstName + " " + c.lastName == pilotName) {
            pilotThere = e;
        }
    }
    CHECK(std::find(landed.begin(), landed.end(), pilotName) != landed.end());
    CHECK(std::find(landed.begin(), landed.end(), riderName) != landed.end());
    // At home their places are kept.
    CHECK(sim.things().registry().all_of<AwayPawn>(pilot));
    CHECK(sim.things().registry().get<AwayPawn>(pilot).tile == tile);
    CHECK(sim.things().registry().get<AwayPawn>(rider).tile == tile);

    // Home: the pilot gets back in there and flies it to the colony's tile, the passenger beside it.
    SHUTTLE_REQUIRE(pilotThere != kNoEntity);
    sim.stepMany(10);
    AircraftCommand mountThere;
    mountThere.action = AircraftAction::Mount;
    mountThere.id = there->aircraft().all().front().id;
    mountThere.pawn = pilotThere;
    const uint64_t mountedThere = sim.submit(MapCommand{tile, commandToText(mountThere)});
    sim.stepMany(2);
    CHECK_FALSE(shuttleFailed(sim, mountedThere));
    AircraftCommand back;
    back.action = AircraftAction::Travel;
    back.id = mountThere.id;
    back.map = tile;
    back.tile = sim.world()->startTile();
    const uint64_t goHome = sim.submit(back);
    sim.step();
    SHUTTLE_REQUIRE(!shuttleFailed(sim, goHome, &why));
    SHUTTLE_REQUIRE(shuttleStepUntil(sim, EventType::ShuttleLanded, 12000));
    // The same colonists, in the places kept for them.
    CHECK(sim.things().spawned(pilot));
    CHECK(shuttleName(sim, pilot) == pilotName);
    CHECK_FALSE(sim.things().registry().all_of<AwayPawn>(pilot));
    CHECK(sim.aircraft().all().size() == 1);

    // Played again from its commands, the game is the same.
    Replay read;
    std::string error;
    SHUTTLE_REQUIRE(readReplay(writeReplay(recordReplay(sim)), read, error));
    Sim again(read.settings, shuttleDefs());
    playReplay(read, again, sim.time().seconds);
    CHECK(again.stateHash() == sim.stateHash());
}

TEST_CASE("Shuttle trips: refused without a pilot, for a machine that isn't the colony's riding kind, or with no world") {
    Sim sim(shuttleSettings(), shuttleDefs());
    sim.stepMany(5);
    const int tile = shuttleNextTile(sim);
    SHUTTLE_REQUIRE(tile >= 0);
    AircraftCommand spawn;
    spawn.action = AircraftAction::Spawn;
    spawn.def = "Shuttle_Flyer";
    spawn.x = 20.0f;
    spawn.y = 20.0f;
    sim.submit(spawn);
    spawn.def = "Gunship_Kestrel";
    spawn.x = 40.0f;
    sim.submit(spawn);
    sim.step();
    SHUTTLE_REQUIRE(sim.aircraft().all().size() == 2);
    AircraftCommand travel;
    travel.action = AircraftAction::Travel;
    travel.tile = tile;
    travel.id = sim.aircraft().all()[0].id;
    const uint64_t noPilot = sim.submit(travel);
    travel.id = sim.aircraft().all()[1].id;
    const uint64_t gunship = sim.submit(travel);
    sim.step();
    CHECK(shuttleFailed(sim, noPilot));
    CHECK(shuttleFailed(sim, gunship));
    CHECK(sim.shuttleTrips().empty());

    SimSettings flat = shuttleSettings();
    flat.world.enabled = false;
    Sim alone(flat, shuttleDefs());
    travel.id = 1;
    const uint64_t noWorld = alone.submit(travel);
    alone.step();
    CHECK(shuttleFailed(alone, noWorld));
}
