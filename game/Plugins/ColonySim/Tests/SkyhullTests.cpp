// The skyhull (docs/design/skyhull.md): what holds together on the ground, why it can't fly, and flying it from map to
// map with everything on it.
#include "ColonySim/Aircraft.h"
#include "ColonySim/Animals.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Apparel.h"
#include "ColonySim/Colonist.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Facilities.h"
#include "ColonySim/Fighters.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Fuel.h"
#include "ColonySim/Health.h"
#include "ColonySim/HullCargo.h"
#include "ColonySim/Needs.h"
#include "ColonySim/OtherMaps.h"
#include "ColonySim/Holes.h"
#include "ColonySim/PitchedRoofs.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Replay.h"
#include "ColonySim/Research.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Skyhull.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Talents.h"
#include "ColonySim/Temperature.h"
#include "ColonySim/Things.h"
#include "ColonySim/World.h"
#include "ColonySim/Zones.h"

#include <doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace colony;

#define SKY_REQUIRE(cond)         \
    do {                          \
        const bool skyOk = (cond); \
        CHECK(skyOk);             \
        if (!skyOk) {             \
            return;               \
        }                         \
    } while (false)

namespace {

std::shared_ptr<const DefDatabase> skyDefs() {
    static std::shared_ptr<const DefDatabase> db;
    if (!db) {
        auto loaded = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *loaded, errors);
        db = loaded;
    }
    return db;
}

SimSettings skySettings(int size = 96) {
    SimSettings s;
    s.seed = 42;
    s.mapSize = size;
    s.scenario = "Crashlanded";
    s.world.enabled = true;
    return s;
}

int skyNextTile(const Sim& sim) {
    const World& w = *sim.world();
    for (int d = 0; d < 8; ++d) {
        const int tile = w.neighbour(w.startTile(), d);
        if (tile >= 0 && w.canVisit(tile) && w.tile(tile).settlement == kNoSettlement) {
            return tile;
        }
    }
    return -1;
}

struct SkyBase {
    CellPos corner;
    int w = 0;
    int h = 0;
    Entity engine = kNoEntity;
    Entity console = kNoEntity;
    Entity tank = kNoEntity;
    std::vector<Entity> thrusters;
    Entity bed = kNoEntity;
    Entity bench = kNoEntity;
    Entity wall = kNoEntity;
    CellPos at(int x, int y, int level = 0) const { return CellPos{corner.x + x, corner.y + y, level}; }
};

// A small flying base: engine, console, a full tank, two thrusters at its south edge (their nozzles point off the deck),
// and a walled, roofed room with a bed, a crafting spot and a stockpile with steel in it.
bool skyBuild(Sim& sim, SkyBase& b, int w = 16, int h = 14) {
    std::vector<CellPos> shape;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            shape.push_back(CellPos{x, y, 0});
        }
    }
    b.w = w;
    b.h = h;
    if (!sim.skyhull().findLanding(shape, sim.map().width() / 2, sim.map().height() / 2, b.corner)) {
        return false;
    }
    const DefId deck = skyDefs()->idOf("Terrain", "LiftDeck");
    for (const CellPos& c : shape) {
        const CellPos at = b.at(c.x, c.y);
        sim.plants().remove(at);
        const std::vector<Entity> lying = sim.things().itemsAt(at);
        for (const Entity e : lying) {
            sim.things().destroy(e);
        }
        if (!sim.floors().set(at, deck)) {
            return false;
        }
    }
    b.engine = sim.things().spawn("LiftEngine", b.at(2, 5));
    b.console = sim.things().spawn("PilotConsole", b.at(2, 10));
    b.tank = sim.things().spawn("ChemfuelTankSmall", b.at(0, 0));
    b.thrusters = {sim.things().spawn("ThrusterSmall", b.at(4, 0)), sim.things().spawn("ThrusterSmall", b.at(6, 0))};
    const DefId steel = skyDefs()->idOf("Things", "Steel");
    for (int y = 5; y <= 11; ++y) {
        for (int x = 8; x <= 14; ++x) {
            if (y > 5 && y < 11 && x > 8 && x < 14) {
                continue;
            }
            const Entity wall = sim.things().spawn(x == 8 && y == 8 ? "Door" : "Wall", b.at(x, y));
            if (wall == kNoEntity) {
                return false;
            }
            sim.things().registry().emplace_or_replace<BuiltOf>(wall, BuiltOf{steel});
            b.wall = wall;
        }
    }
    b.bed = sim.things().spawn("Bed", b.at(9, 9));
    b.bench = sim.things().spawn("CraftingSpot", b.at(13, 9));
    if (b.engine == kNoEntity || b.console == kNoEntity || b.tank == kNoEntity || b.thrusters[0] == kNoEntity || b.thrusters[1] == kNoEntity ||
        b.bed == kNoEntity) {
        return false;
    }
    sim.things().registry().get<Fuel>(b.tank).amount = 250.0f;
    CreateStockpileCommand store;
    store.area = CellRect{b.at(10, 6).x, b.at(10, 6).y, 3, 2, 0};
    store.priority = StoragePriority::Preferred;
    sim.submit(store);
    sim.things().spawn("Steel", b.at(10, 6), 60);
    sim.things().spawn("WoodLog", b.at(11, 6), 40);
    sim.rooms().setInstantRoofs(true);
    sim.step();
    sim.rooms().setInstantRoofs(false);
    return true;
}

std::vector<Entity> skyColonists(const Sim& sim) {
    std::vector<Entity> out;
    for (const auto [e, c, pos] : sim.things().registry().view<const Colonist, const Position>().each()) {
        (void)c;
        (void)pos;
        out.push_back(e);
    }
    std::sort(out.begin(), out.end());
    return out;
}

// People stand on the deck, the first by the console.
void skyAboard(Sim& sim, const SkyBase& b) {
    int i = 0;
    for (const Entity e : skyColonists(sim)) {
        Position& p = sim.things().registry().get<Position>(e);
        const CellPos c = i == 0 ? b.at(5, 11) : b.at(6 + i % 2, 3 + i / 2);
        p = Position{static_cast<float>(c.x) + 0.5f, static_cast<float>(c.y) + 0.5f, 0};
        ++i;
    }
}

uint64_t skyLaunch(Sim& sim, Entity thing, int map, int tile) {
    SkyhullCommand c;
    c.action = "launch";
    c.thing = thing;
    c.map = map;
    c.tile = tile;
    return sim.submit(c);
}

std::string skyRefused(const Sim& sim, uint64_t id) {
    for (const Event& e : sim.events()) {
        if (e.type == EventType::CommandFailed && e.command == id) {
            return e.message;
        }
    }
    return {};
}

bool skyUntil(Sim& sim, SkyhullStage stage, int limit = 20000) {
    for (int i = 0; i < limit; ++i) {
        if (!sim.skyhullFlights().empty() && sim.skyhullFlights().front().stage == stage) {
            return true;
        }
        sim.step();
    }
    return false;
}

bool skyUntilLanded(Sim& sim, Event& landed, int limit = 20000) {
    for (int i = 0; i < limit; ++i) {
        sim.step();
        for (const Event& e : sim.events()) {
            if (e.type == EventType::SkyhullLanded) {
                landed = e;
                return true;
            }
        }
        if (sim.skyhullFlights().empty()) {
            return false;
        }
    }
    return false;
}

void skyLand(Sim& sim) {
    SkyhullCommand c;
    c.action = "land";
    c.flight = sim.skyhullFlights().front().id;
    sim.submit(c);
}

std::map<std::string, int> skyCount(const Sim& sim, const SkyhullReport& hull) {
    std::map<std::string, int> out;
    for (const auto [e, thing, pos] : sim.things().registry().view<const Thing, const Position>().each()) {
        const CellPos c{static_cast<int>(std::floor(pos.x)), static_cast<int>(std::floor(pos.y)), 0};
        if (thing.category != ThingCategory::Pawn && sim.map().inBounds(c) && hull.hasCell(sim.map().index(c))) {
            const StackCount* stack = sim.things().registry().try_get<StackCount>(e);
            out[skyDefs()->get(thing.def).defName()] += stack != nullptr ? stack->count : 1;
        }
    }
    return out;
}

// Saved here, loaded and run on, it is the same game as this one run on.
bool skySameAfterLoad(Sim& sim, int steps = 40) {
    SaveLoadResult loaded = loadSim(saveSim(sim), skyDefs());
    INFO(loaded.error);
    CHECK(loaded.sim != nullptr);
    if (loaded.sim == nullptr || loaded.sim->stateHash() != sim.stateHash()) {
        return false;
    }
    loaded.sim->stepMany(steps);
    sim.stepMany(steps);
    return loaded.sim->stateHash() == sim.stateHash();
}

}  // namespace

TEST_CASE("Skyhull: the hull is the deck joined to its engine, and it says why it can't fly") {
    Sim sim(skySettings(), skyDefs());
    SkyBase b;
    SKY_REQUIRE(skyBuild(sim, b));
    skyAboard(sim, b);
    SkyhullReport hull = sim.skyhull().inspect(b.engine);
    CHECK(hull.cells.size() == static_cast<size_t>(b.w * b.h));
    CHECK(hull.leftOut == 0);
    CHECK(hull.limit == 500);
    CHECK(hull.consoles.size() == 1);
    CHECK(hull.thrusters.size() == 2);
    CHECK(hull.thrustRange == 20);
    CHECK(hull.range == 20);
    CHECK(hull.fuel == doctest::Approx(250.0f));
    CHECK(hull.fuelCapacity == doctest::Approx(250.0f));
    CHECK(hull.aboard.size() == skyColonists(sim).size());
    INFO((hull.problems.empty() ? std::string() : hull.problems.front()));
    CHECK(hull.problems.empty());
    // Any part of it finds the same hull.
    const SkyhullReport* found = sim.skyhull().hullOf(b.bed);
    SKY_REQUIRE(found != nullptr);
    CHECK(found->engine == b.engine);

    // Something in the way of an exhaust stops that thruster; low fuel, no console and a wall half off the deck stop it all.
    const CellPos behind = sim.skyhull().exhaustCells(b.thrusters[0]).front();
    CHECK(behind.x == b.at(4, 0).x);
    CHECK(behind.y == b.at(4, 0).y - 1);
    sim.plants().remove(behind);
    const Entity block = sim.things().spawn("Wall", behind);
    SKY_REQUIRE(block != kNoEntity);
    hull = sim.skyhull().inspect(b.engine);
    CHECK(hull.thrustRange == 10);
    CHECK(hull.blockedThrusters.size() == 1);
    sim.things().destroy(block);
    sim.things().registry().get<Fuel>(b.tank).amount = 49.0f;
    CHECK(sim.skyhull().inspect(b.engine).problems.size() == 1);
    sim.things().registry().get<Fuel>(b.tank).amount = 250.0f;
    sim.things().destroy(b.console);
    CHECK(sim.skyhull().inspect(b.engine).problems.size() == 1);

    // A floor on the deck keeps the deck; taken up, the deck shows again.
    const CellPos c = b.at(6, 6);
    const DefId deck = skyDefs()->idOf("Terrain", "LiftDeck");
    sim.floors().set(c, skyDefs()->idOf("Terrain", "WoodFloor"));
    sim.step();
    CHECK(sim.skyhull().deckAt(c));
    CHECK(sim.skyhull().inspect(b.engine).cells.size() == static_cast<size_t>(b.w * b.h));
    sim.floors().set(c, DefId{});
    sim.step();
    CHECK(sim.floors().at(c) == deck);
    sim.floors().set(c, DefId{});
    sim.step();
    CHECK(!sim.skyhull().deckAt(c));
}

TEST_CASE("Skyhull: the field reaches 19 cells and 500 deck cells, more with an extender") {
    SimSettings settings = skySettings(128);
    settings.flatMap = true;
    Sim sim(settings, skyDefs());
    const DefId deck = skyDefs()->idOf("Terrain", "LiftDeck");
    for (int y = 30; y < 90; ++y) {
        for (int x = 50; x < 62; ++x) {
            sim.floors().set(CellPos{x, y, 0}, deck);
        }
    }
    const Entity engine = sim.things().spawn("LiftEngine", CellPos{54, 58, 0});
    SKY_REQUIRE(engine != kNoEntity);
    sim.step();
    const SkyhullReport one = sim.skyhull().inspect(engine);
    CHECK(one.cells.size() <= 500);
    CHECK(one.cells.size() + static_cast<size_t>(one.leftOut) == 720);
    SKY_REQUIRE(sim.things().spawn("LiftFieldExtender", CellPos{52, 74, 0}) != kNoEntity);
    const SkyhullReport two = sim.skyhull().inspect(engine);
    CHECK(two.extenders == 1);
    CHECK(two.limit == 750);
    CHECK(two.cells.size() > one.cells.size());
}

TEST_CASE("Skyhull: flown to the next tile and home again with its rooms, people, items and stores") {
    Sim sim(skySettings(), skyDefs());
    SkyBase b;
    SKY_REQUIRE(skyBuild(sim, b));
    const int tile = skyNextTile(sim);
    SKY_REQUIRE(tile >= 0);
    // A bill that stores in the hull's stockpile, a tame animal, a warm room and an owner for the bed.
    const ZoneId zone = sim.zones().zoneAt(b.at(10, 6));
    CHECK(zone != kNoZone);
    CHECK(sim.map().roof(b.at(10, 8)) == Roof::Thin);
    const std::vector<Entity> people = skyColonists(sim);
    SKY_REQUIRE(people.size() >= 3);
    sim.things().registry().get<Bed>(b.bed).owners = {people[1]};
    sim.talents().states()[people[0]].xp = 1234;
    const std::string name = sim.colonistOf(people[0])->firstName;
    const Entity cow = sim.things().spawn("Cow", b.at(6, 12));
    if (cow != kNoEntity) {
        sim.things().registry().get<Animal>(cow).wild = false;
    }
    skyAboard(sim, b);
    sim.temperature().setRoomTemperatures({RoomTemperature{b.at(10, 8), 31.0f}});
    const std::map<std::string, int> before = skyCount(sim, sim.skyhull().inspect(b.engine));
    CHECK(before.at("Steel") == 60);
    const size_t thingsHere = sim.things().count();

    CHECK(skyRefused(sim, 0).empty());
    skyLaunch(sim, b.console, -1, tile);
    sim.step();
    SKY_REQUIRE(sim.skyhullFlights().size() == 1);
    SKY_REQUIRE(skyUntil(sim, SkyhullStage::Cruising));
    // Nothing of it is left on the map: no deck, buildings, roof, zone or people; the ground is there.
    CHECK(sim.map().buildingAt(b.at(8, 5)) == kNoEntity);
    CHECK(sim.map().roof(b.at(10, 8)) == Roof::None);
    CHECK(sim.zones().zoneAt(b.at(10, 6)) == kNoZone);
    CHECK(!sim.floors().at(b.at(1, 5)).valid());
    CHECK(skyColonists(sim).empty());
    CHECK(sim.things().count() < thingsHere);
    CHECK(sim.things().registry().view<const AwayPawn>().size() == people.size());
    const SkyhullLook look = sim.skyhullLook(sim.skyhullFlights().front().id);
    CHECK(look.pieces.size() > static_cast<size_t>(b.w * b.h));
    CHECK(look.people.size() == people.size());
    CHECK(look.roofs.size() >= 25);
    CHECK(std::count_if(look.pieces.begin(), look.pieces.end(), [](const SkyhullPiece& p) { return p.item; }) >= 2);
    CHECK(skySameAfterLoad(sim));

    SKY_REQUIRE(skyUntil(sim, SkyhullStage::Hovering));
    CHECK(sim.skyhullFlights().front().haveSpot);
    CHECK(skySameAfterLoad(sim));
    Snapshot snap;
    sim.writeSnapshot(snap);
    SKY_REQUIRE(snap.skyhulls.size() == 1);
    CHECK(snap.skyhulls.front().sizeX == b.w);
    CHECK(snap.skyhulls.front().atMap == tile);
    skyLand(sim);
    Event landed;
    SKY_REQUIRE(skyUntilLanded(sim, landed));
    CHECK(landed.amount == doctest::Approx(static_cast<float>(tile)));
    Sim* there = sim.otherMap(tile);
    SKY_REQUIRE(there != nullptr);
    SKY_REQUIRE(there->skyhull().partOf(landed.thing) == SkyhullPart::Engine);
    const SkyhullReport hull = there->skyhull().inspect(landed.thing);
    CHECK(hull.cells.size() == static_cast<size_t>(b.w * b.h));
    CHECK(hull.aboard.size() == people.size());
    CHECK(hull.fuel == doctest::Approx(200.0f));
    const std::map<std::string, int> arrived = skyCount(*there, hull);
    for (const auto& [what, count] : before) {
        INFO(what);
        CHECK((arrived.count(what) != 0 ? arrived.at(what) : 0) == count);
    }
    CHECK(there->things().itemsAt(CellPos{landed.cell.x + 10, landed.cell.y + 6, 0}).size() == 1);
    CHECK(there->zones().zoneAt(CellPos{landed.cell.x + 10, landed.cell.y + 6, 0}) != kNoZone);
    CHECK(there->map().roof(CellPos{landed.cell.x + 10, landed.cell.y + 8, 0}) == Roof::Thin);
    CHECK(there->temperature().temperatureAt(CellPos{landed.cell.x + 10, landed.cell.y + 8, 0}) == doctest::Approx(31.0f).epsilon(0.1));
    int owned = 0;
    for (const auto [e, bed] : there->things().registry().view<const Bed>().each()) {
        (void)e;
        for (const Entity owner : bed.owners) {
            owned += there->colonistOf(owner) != nullptr ? 1 : 0;
        }
    }
    CHECK(owned == 1);
    // It has to rest; every colonist's place at home names the one over there.
    CHECK(hull.readyAt > there->time().seconds);
    CHECK(hull.problems.size() == 1);
    for (const auto [e, away] : sim.things().registry().view<const AwayPawn>().each()) {
        (void)e;
        CHECK(away.tile == tile);
        CHECK(there->colonistOf(away.there) != nullptr);
    }
    // Roofs hold and people live on: nothing falls in the first minutes.
    const std::map<std::string, int> onArrival = skyCount(*there, hull);
    sim.stepMany(300);
    CHECK(there->map().roof(CellPos{landed.cell.x + 10, landed.cell.y + 8, 0}) == Roof::Thin);
    CHECK(there->skyhull().inspect(landed.thing).cells.size() == static_cast<size_t>(b.w * b.h));
    CHECK(onArrival.at("Wall") == skyCount(*there, there->skyhull().inspect(landed.thing)).at("Wall"));
    CHECK(skySameAfterLoad(sim, 20));

    // Home again: refused while it cools, then back to the very same people.
    const uint64_t tooSoon = skyLaunch(sim, landed.thing, tile, sim.world()->startTile());
    sim.step();
    CHECK(skyRefused(sim, tooSoon).find("cooling down") != std::string::npos);
    there->skyhull().setReadyAt(landed.thing, 0);
    there->skyhull().touch();
    skyLaunch(sim, landed.thing, tile, sim.world()->startTile());
    sim.step();
    SKY_REQUIRE(sim.skyhullFlights().size() == 1);
    SKY_REQUIRE(skyUntil(sim, SkyhullStage::Hovering));
    CHECK(skyColonists(*there).empty());
    skyLand(sim);
    Event home;
    SKY_REQUIRE(skyUntilLanded(sim, home));
    CHECK(home.amount < 0.0f);
    CHECK(skyColonists(sim) == people);
    CHECK(sim.colonistOf(people[0])->firstName == name);
    CHECK(sim.talents().states()[people[0]].xp >= 1234);
    CHECK(sim.things().registry().view<const AwayPawn>().empty());
    CHECK(skyCount(sim, sim.skyhull().inspect(home.thing)).at("Bed") == 1);
    CHECK(skySameAfterLoad(sim, 20));
}

TEST_CASE("Skyhull: launches that can't be, called off, and a hop to another spot on the same map") {
    Sim sim(skySettings(), skyDefs());
    SkyBase b;
    SKY_REQUIRE(skyBuild(sim, b));
    const int tile = skyNextTile(sim);
    const int home = sim.world()->startTile();
    uint64_t id = skyLaunch(sim, b.bed, -1, -1);
    sim.step();
    CHECK(skyRefused(sim, id) == "no such tile");
    id = skyLaunch(sim, b.engine, -1, kSkyhullOffWorld);
    sim.step();
    CHECK(skyRefused(sim, id).find("way off this world") != std::string::npos);
    sim.things().registry().get<Fuel>(b.tank).amount = 60.0f;
    int far = -1;
    for (int t = 0; t < sim.world()->tileCount() && far < 0; ++t) {
        far = sim.world()->canVisit(t) && sim.skyhullDistance(-1, t) == 12 ? t : -1;
    }
    SKY_REQUIRE(far >= 0);
    id = skyLaunch(sim, b.engine, -1, far);
    sim.step();
    CHECK(skyRefused(sim, id).find("120 chemfuel") != std::string::npos);
    sim.things().registry().get<Fuel>(b.tank).amount = 250.0f;

    // Called off while people walk to it: they go back to work.
    id = skyLaunch(sim, b.engine, -1, tile);
    sim.stepMany(5);
    SKY_REQUIRE(sim.skyhullFlights().size() == 1);
    CHECK(sim.skyhullFlights().front().stage == SkyhullStage::Boarding);
    CHECK(skySameAfterLoad(sim));
    SkyhullCommand off;
    off.action = "cancel";
    off.flight = sim.skyhullFlights().front().id;
    sim.submit(off);
    sim.step();
    CHECK(sim.skyhullFlights().empty());
    for (const Entity e : skyColonists(sim)) {
        const Fighter* f = sim.things().registry().try_get<Fighter>(e);
        CHECK((f == nullptr || !f->drafted));
    }

    // Everyone walks aboard by themselves and it hops across the map.
    skyLaunch(sim, b.engine, -1, home);
    sim.step();
    SKY_REQUIRE(skyUntil(sim, SkyhullStage::Hovering));
    SkyhullCommand spot;
    spot.action = "spot";
    spot.flight = sim.skyhullFlights().front().id;
    spot.x = 1;
    spot.y = 1;
    id = sim.submit(spot);
    sim.step();
    CHECK(skyRefused(sim, id).find("edge of the map") != std::string::npos);
    skyLand(sim);
    Event landed;
    SKY_REQUIRE(skyUntilLanded(sim, landed));
    CHECK(sim.skyhull().inspect(landed.thing).cells.size() == static_cast<size_t>(b.w * b.h));
    CHECK(landed.cell.x == b.corner.x);
    CHECK(landed.cell.y == b.corner.y);
}

TEST_CASE("Skyhull: the way off the world is shut until the story opens it, and then it is the end") {
    Sim sim(skySettings(), skyDefs());
    SkyBase b;
    SKY_REQUIRE(skyBuild(sim, b));
    skyAboard(sim, b);
    sim.openSkyhullWayOut();
    CHECK(skySameAfterLoad(sim));
    skyLaunch(sim, b.engine, -1, kSkyhullOffWorld);
    sim.step();
    SKY_REQUIRE(skyUntil(sim, SkyhullStage::Gone));
    sim.stepMany(60);
    CHECK(sim.skyhullFlights().size() == 1);
    CHECK(skyColonists(sim).empty());
    CHECK(skySameAfterLoad(sim));
}

TEST_CASE("Skyhull: an upper storey, a sleeper in a casket, a crop in a basin and a flying machine come along") {
    Sim sim(skySettings(), skyDefs());
    SkyBase b;
    SKY_REQUIRE(skyBuild(sim, b));
    entt::registry& reg = sim.things().registry();
    // A second storey over the room, with a wall on it.
    PlaceUpperFloorCommand up;
    up.area = CellRect{b.at(8, 5).x, b.at(8, 5).y, 7, 7, 1};
    sim.submit(up);
    sim.step();
    SKY_REQUIRE(sim.map().upperFloor(b.at(10, 8, 1)));
    SKY_REQUIRE(sim.things().spawn("Wall", b.at(8, 5, 1)) != kNoEntity);
    const Entity casket = sim.things().spawn("CryptosleepCasket", b.at(8, 0));
    const Entity basin = sim.things().spawn("HydroponicsBasin", b.at(14, 0));
    SKY_REQUIRE(casket != kNoEntity);
    SKY_REQUIRE(basin != kNoEntity);
    sim.step();
    const CellPos pot = reg.get<Footprint>(basin).origin;
    CHECK(sim.plants().place(pot, skyDefs()->idOf("Things", "Plant_Rice"), 0.5f));
    AircraftCommand fly;
    fly.action = AircraftAction::Spawn;
    fly.def = "Shuttle_Flyer";
    fly.x = static_cast<float>(b.at(11, 2).x);
    fly.y = static_cast<float>(b.at(11, 2).y);
    sim.submit(fly);
    sim.step();
    SKY_REQUIRE(sim.aircraft().all().size() == 1);
    skyAboard(sim, b);
    const std::vector<Entity> people = skyColonists(sim);
    const Entity sleeper = people.back();
    SKY_REQUIRE(!reg.all_of<PlayerControl>(sleeper));
    const std::string name = sim.colonistOf(sleeper)->firstName;
    std::string why;
    INFO(why);
    SKY_REQUIRE(sim.facilities().putIn(casket, sleeper, why));
    CHECK(!sim.things().spawned(sleeper));

    const int tile = skyNextTile(sim);
    skyLaunch(sim, b.engine, -1, tile);
    sim.step();
    SKY_REQUIRE(sim.skyhullFlights().size() == 1);
    SKY_REQUIRE(skyUntil(sim, SkyhullStage::Cruising));
    CHECK(!sim.map().upperFloor(b.at(10, 8, 1)));
    CHECK(sim.aircraft().all().empty());
    // The new map is made beside the game. At 1x the crossing gives it at least ten seconds; here it is given one.
    sim.step();
    std::this_thread::sleep_for(std::chrono::seconds(1));
    double worst = 0.0;
    while (!sim.skyhullFlights().empty() && sim.skyhullFlights().front().stage == SkyhullStage::Cruising) {
        const auto from = std::chrono::steady_clock::now();
        sim.step();
        worst = std::max(worst, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    }
    MESSAGE("the longest step on the way, arriving at the new map included: " << worst << " ms");
    skyLand(sim);
    Event landed;
    SKY_REQUIRE(skyUntilLanded(sim, landed));
    Sim* there = sim.otherMap(tile);
    SKY_REQUIRE(there != nullptr);
    const auto at = [&](int x, int y, int level = 0) { return CellPos{landed.cell.x + x, landed.cell.y + y, level}; };
    CHECK(there->map().upperFloor(at(10, 8, 1)));
    CHECK(there->map().buildingAt(at(8, 5, 1)) != kNoEntity);
    CHECK(there->plants().defAt(at(pot.x - b.corner.x, pot.y - b.corner.y)) == skyDefs()->idOf("Things", "Plant_Rice"));
    CHECK(there->aircraft().all().size() == 1);
    int asleep = 0;
    for (const auto [e, inside] : there->things().registry().view<const InsideFacility>().each()) {
        CHECK(there->colonistOf(e)->firstName == name);
        CHECK(there->things().registry().get<Facility>(inside.building).held == e);
        ++asleep;
    }
    CHECK(asleep == 1);
    CHECK(skySameAfterLoad(sim));
}

TEST_CASE("Skyhull: a quarter turn moves cells, points, ways and boxes alike, and four are none") {
    HullPlacement at;
    at.fromX = 10;
    at.fromY = 20;
    at.sizeX = 5;
    at.sizeY = 3;
    at.toX = 40;
    at.toY = 50;
    for (at.turns = 0; at.turns < 4; ++at.turns) {
        for (int y = 0; y < 3; ++y) {
            for (int x = 0; x < 5; ++x) {
                const CellPos c = at.cell(CellPos{10 + x, 20 + y, 1});
                CHECK(c.level == 1);
                CHECK((c.x >= 40 && c.x < 40 + at.turnedX() && c.y >= 50 && c.y < 50 + at.turnedY()));
                float px = static_cast<float>(10 + x) + 0.5f;
                float py = static_cast<float>(20 + y) + 0.5f;
                at.point(px, py);
                CHECK(px == doctest::Approx(static_cast<float>(c.x) + 0.5f));
                CHECK(py == doctest::Approx(static_cast<float>(c.y) + 0.5f));
            }
        }
    }
    at.turns = 1;
    const CellPos first = at.cell(CellPos{10, 20, 0});
    CHECK(first.x == 42);  // the low corner goes to the far end of x, as Unreal's yaw +90 has it
    CHECK(first.y == 50);
    const CellRect box = at.rect(CellRect{11, 20, 3, 2, 0});
    CHECK(box.minX == 41);
    CHECK(box.minY == 51);
    CHECK(box.sizeX == 2);
    CHECK(box.sizeY == 3);
    float wx = 1.0f;
    float wy = 0.0f;
    at.way(wx, wy);
    CHECK(wx == 0.0f);
    CHECK(wy == 1.0f);
    CHECK(at.facing(Rot4::North, false) == Rot4::East);
    CHECK(at.facing(Rot4::North, true) == Rot4::West);
}

TEST_CASE("Skyhull: turned before landing, everything stands turned, and it looked just so in the air") {
    for (int turns = 1; turns <= 3; ++turns) {
        CAPTURE(turns);
        Sim sim(skySettings(), skyDefs());
        SkyBase b;
        SKY_REQUIRE(skyBuild(sim, b, 18, 14));  // not square
        entt::registry& reg = sim.things().registry();
        PlaceUpperFloorCommand up;
        up.area = CellRect{b.at(8, 5).x, b.at(8, 5).y, 7, 7, 1};
        sim.submit(up);
        sim.step();
        const Entity stairs = sim.things().spawn("Stairs", b.at(9, 12), 1, Rot4::East);
        SKY_REQUIRE(stairs != kNoEntity);
        const Entity stove = sim.things().spawn("ElectricStove", b.at(16, 9), 1, Rot4::East);
        SKY_REQUIRE(stove != kNoEntity);
        // A lean-to of three by two over the room, one tile of it missing.
        const DefId shed = [] {
            for (uint32_t i = 0; i < skyDefs()->size(); ++i) {
                if (skyDefs()->get(DefId{i}).text("building.pitchedRoof") == "Shed") {
                    return DefId{i};
                }
            }
            return DefId{};
        }();
        SKY_REQUIRE(shed.valid());
        std::vector<PitchedRoofSaved> roofs(1);
        roofs[0].id = 1;
        roofs[0].rect = CellRect{b.at(9, 6).x, b.at(9, 6).y, 3, 2, 1};
        roofs[0].want = "110111";
        roofs[0].def = skyDefs()->get(shed).defName();
        roofs[0].rot = static_cast<uint8_t>(Rot4::East);
        sim.pitchedRoofs().restore(roofs);
        const Entity basin = sim.things().spawn("HydroponicsBasin", b.at(14, 0));
        SKY_REQUIRE(basin != kNoEntity);
        const CellPos pot = reg.get<Footprint>(basin).origin;
        CHECK(sim.plants().place(pot, skyDefs()->idOf("Things", "Plant_Rice"), 0.5f));
        reg.emplace<BuildingHoles>(b.wall, BuildingHoles{{HoleHit{static_cast<float>(b.at(14, 11).x) + 0.25f, static_cast<float>(b.at(14, 11).y) + 0.5f, 1.0f, 100, 5}}});
        AircraftCommand fly;
        fly.action = AircraftAction::Spawn;
        fly.def = "Shuttle_Flyer";
        fly.x = static_cast<float>(b.at(11, 2).x);
        fly.y = static_cast<float>(b.at(11, 2).y);
        sim.submit(fly);
        sim.step();
        SKY_REQUIRE(sim.aircraft().all().size() == 1);
        const float yaw = sim.aircraft().all().front().yaw;
        skyAboard(sim, b);
        for (const Entity e : skyColonists(sim)) {
            const Entity coat = sim.apparel().make(skyDefs()->idOf("Things", "Apparel_Duster"), skyDefs()->idOf("Things", "Leather_Plain"), -1,
                                                   cellOf(sim.things().registry().get<Position>(e)));
            std::string why;
            SKY_REQUIRE(coat != kNoEntity);
            CHECK(sim.apparel().putOn(e, coat, why));
        }
        CellPos cookSpot;
        SKY_REQUIRE(sim.construction().workSpotOf(stove, cookSpot));
        CHECK(cookSpot == b.at(17, 10));
        const CellPos behind = sim.skyhull().exhaustCells(b.thrusters[0]).front();
        const size_t links = sim.map().levelLinks().size();
        const std::map<std::string, int> before = skyCount(sim, sim.skyhull().inspect(b.engine));

        const int tile = skyNextTile(sim);
        skyLaunch(sim, b.engine, -1, tile);
        sim.step();
        SKY_REQUIRE(sim.skyhullFlights().size() == 1);
        SkyhullCommand turn;
        turn.action = "turn";
        turn.flight = sim.skyhullFlights().front().id;
        turn.x = 1;
        const uint64_t early = sim.submit(turn);
        sim.step();
        CHECK(skyRefused(sim, early).find("over a landing place") != std::string::npos);
        SKY_REQUIRE(skyUntil(sim, SkyhullStage::Hovering));
        const int middleX = sim.skyhullFlights().front().landX + b.w / 2;
        if (turns == 3) {
            turn.x = -1;
            sim.submit(turn);
        } else {
            for (int i = 0; i < turns; ++i) {
                sim.submit(turn);
            }
        }
        sim.step();
        SKY_REQUIRE(sim.skyhullFlights().size() == 1);
        SKY_REQUIRE(sim.skyhullFlights().front().haveSpot);
        CHECK(sim.skyhullFlights().front().turns == turns);
        CHECK(std::abs(sim.skyhullFlights().front().landX + (turns % 2 != 0 ? b.h : b.w) / 2 - middleX) < 40);
        CHECK(skySameAfterLoad(sim, 2));
        const SkyhullLook look = sim.skyhullLook(sim.skyhullFlights().front().id);
        SkyhullPeople dressed;
        SKY_REQUIRE(hullPeople(sim.skyhullFlights().front().cargo, skyDefs(), b.corner.x, b.corner.y, dressed));
        CHECK(!look.people.empty());
        for (const SkyhullPerson& who : look.people) {
            const ThingView* view = dressed.find(who.pawn);
            SKY_REQUIRE(view != nullptr);
            CHECK(view->looks >= 0);
            CHECK(view->apparelCount > 0);
        }
        skyLand(sim);
        Event landed;
        SKY_REQUIRE(skyUntilLanded(sim, landed));
        Sim* there = sim.otherMap(tile);
        SKY_REQUIRE(there != nullptr);
        HullPlacement at;
        at.fromX = b.corner.x;
        at.fromY = b.corner.y;
        at.sizeX = b.w;
        at.sizeY = b.h;
        at.toX = landed.cell.x;
        at.toY = landed.cell.y;
        at.turns = turns;
        const SkyhullReport hull = there->skyhull().inspect(landed.thing);
        CHECK(hull.cells.size() == static_cast<size_t>(b.w * b.h));
        CHECK(hull.thrusters.size() + hull.blockedThrusters.size() == 2);
        const std::map<std::string, int> arrived = skyCount(*there, hull);
        for (const auto& [what, count] : before) {
            INFO(what);
            CHECK((arrived.count(what) != 0 ? arrived.at(what) : 0) == count);
        }
        // Each thing drawn in the air stands on its spot, turned the same.
        const entt::registry& now = there->things().registry();
        int stood = 0;
        for (const SkyhullPiece& p : look.pieces) {
            if (p.floor) {
                continue;
            }
            bool found = false;
            for (const auto [e, thing, pos] : now.view<const Thing, const Position>().each()) {
                const Footprint* f = now.try_get<Footprint>(e);
                found = found || (thing.def == p.def && pos.level == p.level && std::abs(pos.x - p.x - static_cast<float>(landed.cell.x)) < 0.01f &&
                                  std::abs(pos.y - p.y - static_cast<float>(landed.cell.y)) < 0.01f && (f != nullptr) == !p.item &&
                                  (f == nullptr || f->rotation == p.rotation));
            }
            INFO(skyDefs()->get(p.def).defName());
            CHECK(found);
            ++stood;
        }
        CHECK(stood > 30);
        for (const CellPos& c : look.roofs) {
            CHECK(there->map().roof(CellPos{c.x + landed.cell.x, c.y + landed.cell.y, c.level}) == Roof::Thin);
        }
        // What it means to face somewhere has turned too: the cook's place, the jet, the stairs' ends, the lean-to's high side.
        const Entity cooker = there->map().buildingAt(at.cell(b.at(16, 9)));
        CellPos spot;
        SKY_REQUIRE(there->construction().workSpotOf(cooker, spot));
        CHECK(spot == at.cell(cookSpot));
        std::vector<Entity> pushers = hull.thrusters;
        pushers.insert(pushers.end(), hull.blockedThrusters.begin(), hull.blockedThrusters.end());
        CHECK(std::any_of(pushers.begin(), pushers.end(), [&](Entity e) { return there->skyhull().exhaustCells(e).front() == at.cell(behind); }));
        CHECK(there->map().levelLinks().size() == links);
        const std::vector<LevelLink>& ways = there->map().levelLinks();
        CHECK(std::any_of(ways.begin(), ways.end(), [&](const LevelLink& link) { return link.low == at.cell(b.at(8, 12)) && link.high == at.cell(b.at(12, 12, 1)); }));
        SKY_REQUIRE(there->pitchedRoofs().roofs().size() == 1);
        const PitchedRoof& roof = there->pitchedRoofs().roofs().front();
        CHECK(roof.wanted() == 5);
        CHECK(!roof.wants(at.cell(b.at(11, 6, 1))));
        CHECK(roof.wants(at.cell(b.at(9, 6, 1))));
        float upX = 1.0f;
        float upY = 0.0f;
        at.way(upX, upY);
        const PitchedRoofShape shape = there->pitchedRoofs().shapeAt(at.cell(b.at(10, 7, 1)));
        CHECK(shape.slopeAlongX == (std::abs(upX) > 0.5f));
        CHECK((shape.h1 > shape.h0) == (upX + upY > 0.0f));
        SKY_REQUIRE(look.pitched.size() == 1);
        CHECK(look.pitched.front().wants(CellPos{at.cell(b.at(9, 6)).x - landed.cell.x, at.cell(b.at(9, 6)).y - landed.cell.y, 1}));
        CHECK(there->plants().defAt(at.cell(pot)) == skyDefs()->idOf("Things", "Plant_Rice"));
        CHECK(there->zones().zoneAt(at.cell(b.at(10, 6))) != kNoZone);
        for (const auto [e, holes, pos] : now.view<const BuildingHoles, const Position>().each()) {
            (void)e;
            float hx = static_cast<float>(b.at(14, 11).x) + 0.25f;
            float hy = static_cast<float>(b.at(14, 11).y) + 0.5f;
            at.point(hx, hy);
            CHECK(holes.hits.front().x == doctest::Approx(hx));
            CHECK(holes.hits.front().y == doctest::Approx(hy));
            CHECK(std::abs(pos.x - hx) < 0.6f);
        }
        SKY_REQUIRE(there->aircraft().all().size() == 1);
        CHECK(there->aircraft().all().front().yaw == doctest::Approx(yaw + static_cast<float>(turns) * 1.5707963f));
        CHECK(skySameAfterLoad(sim, 20));

        // It flies again from where it stands.
        if (turns == 1) {
            there->skyhull().setReadyAt(landed.thing, 0);
            there->skyhull().touch();
            skyLaunch(sim, landed.thing, tile, sim.world()->startTile());
            sim.step();
            SKY_REQUIRE(sim.skyhullFlights().size() == 1);
            CHECK(sim.skyhullFlights().front().turns == 0);
        }
    }
}

TEST_CASE("Skyhull: its commands read back from a replay line") {
    SkyhullCommand c;
    c.action = "spot";
    c.thing = static_cast<Entity>(7);
    c.map = 12;
    c.tile = -2;
    c.flight = 3;
    c.x = 40;
    c.y = 41;
    Command back;
    std::string error;
    SKY_REQUIRE(commandFromText(commandToText(c), back, error));
    const auto* r = std::get_if<SkyhullCommand>(&back);
    SKY_REQUIRE(r != nullptr);
    CHECK(r->action == "spot");
    CHECK(r->thing == c.thing);
    CHECK(r->map == 12);
    CHECK(r->tile == -2);
    CHECK(r->flight == 3);
    CHECK(r->x == 40);
    CHECK(r->y == 41);
}

TEST_CASE("Skyhull: the biggest hull there is lifts off and lands without a stall") {
    SimSettings settings = skySettings(256);
    settings.flatMap = true;
    Sim sim(settings, skyDefs());
    const DefId deck = skyDefs()->idOf("Terrain", "LiftDeck");
    // 2,000 cells: 50 x 40, rooms all over, a stack on every free cell of every third row.
    std::vector<int> cells;
    for (int y = 60; y < 100; ++y) {
        for (int x = 60; x < 110; ++x) {
            const CellPos c{x, y, 0};
            sim.plants().remove(c);
            sim.floors().set(c, deck);
            cells.push_back(sim.map().index(c));
            if (x % 6 == 0 || y % 8 == 4) {
                sim.things().spawn(x % 6 == 3 ? "Door" : "Wall", c);
            } else if (y % 3 == 0) {
                sim.things().spawn("Steel", c, 50);
            }
        }
    }
    sim.step();
    std::sort(cells.begin(), cells.end());
    std::vector<Entity> none;
    for (const auto [e, thing, pos] : sim.things().registry().view<const Thing, const Position>().each()) {
        (void)pos;
        if (thing.category == ThingCategory::Pawn) {
            none.push_back(e);
        }
    }
    for (const Entity e : none) {
        sim.things().destroy(e);
    }
    const size_t before = sim.things().count();
    std::vector<uint8_t> cargo;
    std::string error;
    const auto t0 = std::chrono::steady_clock::now();
    SKY_REQUIRE(packHull(sim, cells, {}, true, -1001, cargo, error));
    const auto t1 = std::chrono::steady_clock::now();
    std::vector<std::pair<Entity, Entity>> ids;
    HullPlacement over;
    over.toX = 20;
    over.toY = 60;
    SKY_REQUIRE(unpackHull(sim, cargo, over, {}, ids, error));
    const auto t2 = std::chrono::steady_clock::now();
    CHECK(sim.things().count() == before);
    SkyhullPeople nobody;
    const auto t4 = std::chrono::steady_clock::now();
    const SkyhullLook look = hullLook(cargo, *skyDefs(), over);
    const auto t5 = std::chrono::steady_clock::now();
    CHECK(hullPeople(cargo, skyDefs(), 60, 60, nobody));
    const auto t6 = std::chrono::steady_clock::now();
    MESSAGE("looked at in " << std::chrono::duration<double, std::milli>(t5 - t4).count() << " ms (" << look.pieces.size() << " pieces, " << look.roofs.size()
                            << " roof cells), its people in " << std::chrono::duration<double, std::milli>(t6 - t5).count() << " ms on a thread of their own");
    const double pack = std::chrono::duration<double, std::milli>(t1 - t0).count();
    const double unpack = std::chrono::duration<double, std::milli>(t2 - t1).count();
    const auto t3 = std::chrono::steady_clock::now();
    sim.step();
    const double after = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t3).count();
    MESSAGE("things " << ids.size() << ", load " << cargo.size() / 1024 << " KB, off " << pack << " ms, down " << unpack << " ms, next step " << after << " ms");
    CHECK(pack < 1000.0);  // a slow test machine; the note above has the real time
    CHECK(unpack < 1000.0);
}
