// Doors made of several cells (docs/design/doors.md): one door that opens, waits, shuts and takes orders as one piece, never
// shuts on anybody, and lets vehicles in; and the light in the premade buildings (docs/design/light.md).

#include "ColonySim/Aircraft.h"
#include "ColonySim/Blueprints.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Construction.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Floors.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Save.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/Things.h"
#include "ColonySim/UpperFloors.h"

#include <doctest.h>

#include <algorithm>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define WIDE_REQUIRE(...)                                   \
    do {                                                    \
        const bool wideOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(wideOk, #__VA_ARGS__);                \
        if (!wideOk) {                                      \
            return;                                         \
        }                                                   \
    } while (0)

namespace {

std::shared_ptr<const DefDatabase> wideDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

// A wall across the map at y = 24 with a door of `cells` cells from x = 20 on.
struct WideWall {
    std::unique_ptr<Sim> sim;
    std::vector<Entity> doors;

    explicit WideWall(const char* door = "WS_D_RollerBay", int cells = 6) : sim(std::make_unique<Sim>(SimSettings{5, 48, 0, 0, true}, wideDefs())) {
        for (int x = 0; x < 48; ++x) {
            if (x >= 20 && x < 20 + cells) {
                doors.push_back(sim->things().spawn(door, CellPos{x, 24, 0}));
            } else {
                sim->things().spawn("Wall", CellPos{x, 24, 0});
            }
        }
    }
    const Door& at(size_t i) const { return sim->things().registry().get<Door>(doors[i]); }
    // Every cell of the door has the same state.
    bool one() const {
        return std::all_of(doors.begin(), doors.end(), [&](Entity e) {
            const Door& d = sim->things().registry().get<Door>(e);
            return d.progress == at(0).progress && d.open == at(0).open && d.hold == at(0).hold && d.order == at(0).order;
        });
    }
    bool walk(Entity pawn, CellPos to) {
        std::vector<CellPos> path;
        const Position start = sim->things().registry().get<Position>(pawn);
        if (!sim->pathfinder().findPath(cellOf(start), to, path)) {
            return false;
        }
        sim->things().registry().get<Mover>(pawn).walkTo(start.x, start.y, path);
        return true;
    }
    void order(ThingMark mark, size_t which = 2) {
        sim->submit(ThingMarkCommand{doors[which], mark, true});
        sim->step();
    }
    int until(bool open, int most) {
        for (int i = 0; i < most; ++i) {
            if (at(0).open == open && (open || at(0).progress == 0)) {
                return i;
            }
            sim->step();
        }
        return -1;
    }
};

SavedBlueprint wideBlueprint(const char* name) {
    SavedBlueprint out;
    std::ifstream file(std::string(COLONY_DATA_DIR) + "/blueprints/" + name + ".json");
    std::stringstream text;
    text << file.rdbuf();
    std::string error;
    CHECK_MESSAGE(blueprintFromJson(text.str(), out, error), error);
    return out;
}

// Puts a premade building up, finished, at `corner`.
void wideRaise(Sim& sim, const SavedBlueprint& plan, CellPos corner) {
    const DefDatabase& defs = sim.defs();
    Map& map = const_cast<Map&>(sim.map());
    for (int level = 0; level < Map::kLevels; ++level) {
        for (int pass = 0; pass < 2; ++pass) {
            for (const BlueprintPart& part : plan.parts) {
                if (part.level != level || part.floor) {
                    continue;
                }
                const DefId def = defs.idOf("Things", part.def);
                if (!def.valid() || defs.get(def).flag("building.upperFloor") != (pass == 0)) {
                    continue;
                }
                const CellPos at{corner.x + part.x, corner.y + part.y, part.level};
                if (pass == 0) {
                    sim.upperFloors().lay(at);
                    map.setUpperFloorStyle(at, def);
                } else {
                    sim.things().spawn(def, at, 1, part.rot);
                }
            }
            sim.rooms().update();
        }
    }
}

}  // namespace

TEST_CASE("Wide doors: every cell of a roller door moves as one, opens ahead, and shuts once the walker is through") {
    WideWall w;
    Sim& sim = *w.sim;
    const Entity pawn = sim.things().spawn("Human", CellPos{24, 16, 0});
    WIDE_REQUIRE(w.walk(pawn, CellPos{24, 31, 0}));
    bool waited = false;
    bool half = false;
    Snapshot snap;
    for (int i = 0; i < 500 && !sim.things().registry().get<Mover>(pawn).arrived(); ++i) {
        sim.step();
        CHECK(w.one());
        const Position at = sim.things().registry().get<Position>(pawn);
        waited = waited || (at.y > 23.0f && at.y < 24.0f && !w.at(0).open);
        half = half || (w.at(0).progress > 0 && !w.at(0).open);
        if (at.y > 23.9f && at.y < 25.1f) {
            CHECK(w.at(0).open);
        }
        if (i == 20) {
            sim.writeSnapshot(snap);
        }
    }
    CHECK(half);
    CHECK_FALSE(waited);  // its motor had it open in time
    const ThingView* view = snap.find(w.doors[4]);
    WIDE_REQUIRE(view != nullptr);
    CHECK(view->doorFirst == w.doors[0]);
    CHECK(view->doorCount == 6);
    CHECK(w.at(0).open);
    const int shut = w.until(false, 400);
    CHECK(shut > 60);  // a while, not at once
    CHECK(shut < 200);
    CHECK(w.one());
}

TEST_CASE("Wide doors: plain doors side by side are one door too, along either axis; others beside them are not") {
    Sim sim(SimSettings{5, 48, 0, 0, true}, wideDefs());
    std::vector<Entity> doors;
    for (int y = 20; y < 23; ++y) {
        doors.push_back(sim.things().spawn("Door", CellPos{20, y, 0}));
    }
    const Entity other = sim.things().spawn("WS_D_RollerBay", CellPos{20, 23, 0});
    sim.submit(ThingMarkCommand{doors[1], ThingMark::DoorStayOpen, true});
    sim.stepMany(60);
    for (const Entity e : doors) {
        CHECK(sim.things().registry().get<Door>(e).open);
    }
    CHECK_FALSE(sim.things().registry().get<Door>(other).open);
    CHECK(sim.things().registry().get<Door>(other).order == DoorOrder::Auto);
}

TEST_CASE("Wide doors: ordered to stay open or shut, the whole door obeys, also after a save") {
    WideWall w;
    Sim& sim = *w.sim;
    const CellPos north{23, 30, 0};
    const CellPos south{23, 18, 0};
    std::vector<CellPos> path;
    w.order(ThingMark::DoorStayOpen);
    sim.stepMany(400);
    CHECK(w.at(0).open);
    CHECK(w.one());

    w.order(ThingMark::DoorStayShut, 5);
    CHECK(w.until(false, 400) > 0);
    sim.step();
    CHECK(w.one());
    CHECK(sim.map().passage(CellPos{22, 24, 0}) == Passage::Blocked);
    CHECK_FALSE(sim.pathfinder().findPath(south, north, path));

    const std::vector<uint8_t> bytes = saveSim(sim);
    SaveLoadResult loaded = loadSim(bytes, wideDefs());
    WIDE_REQUIRE(loaded.sim != nullptr);
    CHECK(loaded.sim->stateHash() == sim.stateHash());
    CHECK(loaded.sim->map().passage(CellPos{22, 24, 0}) == Passage::Blocked);
    CHECK_FALSE(loaded.sim->pathfinder().findPath(south, north, path));
    loaded.sim->stepMany(50);
    sim.stepMany(50);
    CHECK(loaded.sim->stateHash() == sim.stateHash());

    w.order(ThingMark::DoorAuto);
    sim.step();
    CHECK(sim.map().passage(CellPos{22, 24, 0}) == Passage::Door);
    CHECK(sim.pathfinder().findPath(south, north, path));
    // A wall isn't a door.
    const Entity wall = sim.map().buildingAt(CellPos{5, 24, 0});
    sim.submit(ThingMarkCommand{wall, ThingMark::DoorStayShut, true});
    sim.step();
    CHECK(sim.map().passage(CellPos{5, 24, 0}) == Passage::Blocked);
}

TEST_CASE("Wide doors: a door never shuts on anybody or anything in it, even when ordered") {
    WideWall w;
    Sim& sim = *w.sim;
    // Someone stands in one cell of it.
    const Entity pawn = sim.things().spawn("Human", CellPos{25, 24, 0});
    CHECK(w.until(true, 100) >= 0);
    w.order(ThingMark::DoorStayShut);
    sim.stepMany(400);
    CHECK(w.at(0).open);
    CHECK(w.one());
    sim.things().destroy(pawn);
    CHECK(w.until(false, 400) >= 0);
    w.order(ThingMark::DoorAuto);

    // Goods lie in it.
    w.order(ThingMark::DoorStayOpen);
    CHECK(w.until(true, 200) >= 0);
    const Entity steel = sim.things().spawn("Steel", CellPos{21, 24, 0});
    WIDE_REQUIRE(steel != kNoEntity);
    w.order(ThingMark::DoorAuto);
    sim.stepMany(400);
    CHECK(w.at(0).open);
    sim.things().destroy(steel);
    CHECK(w.until(false, 400) >= 0);
}

TEST_CASE("Wide doors: a vehicle drives up, the door opens for it and stays open while any of it is inside") {
    WideWall w("WS_D_RollerBay", 8);
    Sim& sim = *w.sim;
    std::string car;
    for (uint32_t i = 0; i < sim.defs().size() && car.empty(); ++i) {
        const Def& def = sim.defs().get(DefId{i});
        if (def.kind() == "Things" && def.flag("aircraft.ground") && def.number("aircraft.wheelBase") > 2.0 && def.count("aircraft.hitSpheres") >= 4) {
            car = def.defName();
        }
    }
    WIDE_REQUIRE(!car.empty());
    uint32_t id = 0;
    std::string error;
    WIDE_REQUIRE(sim.aircraft().spawn(sim.defs().idOf("Things", car), 24.0f, 12.0f, 1.5707963f, 1, id, error));
    Aircraft& craft = const_cast<Aircraft&>(*sim.aircraft().find(id));
    bool through = false;
    for (int i = 0; i < 600 && !through; ++i) {
        craft.vx = 0.0f;
        craft.vy = 4.0f;  // held at a crawl: nobody is at the wheel
        sim.step();
        CHECK(craft.hp == doctest::Approx(sim.aircraft().spec(craft.def)->maxHp));
        if (craft.y > 22.5f && craft.y < 25.5f) {
            CHECK(w.at(0).open);
        }
        through = craft.y > 24.5f;
    }
    CHECK(through);
    // Left standing in the doorway, for as long as it likes, even with the door ordered shut.
    w.order(ThingMark::DoorStayShut);
    sim.stepMany(500);
    CHECK(craft.y < 28.0f);
    CHECK(w.at(0).open);
    craft.y = 36.0f;
    CHECK(w.until(false, 400) >= 0);
    // Shut, it stops a car like the wall beside it.
    for (int i = 0; i < 300; ++i) {
        craft.yaw = -1.5707963f;
        craft.vx = 0.0f;
        craft.vy = -4.0f;
        sim.step();
    }
    CHECK(craft.y > 24.5f);
}

TEST_CASE("Wide doors: an open one lets the weather in, a shut one keeps the room") {
    Sim sim(SimSettings{5, 48, 0, 0, true}, wideDefs());
    std::vector<Entity> doors;
    for (int y = 20; y <= 28; ++y) {
        for (int x = 20; x <= 28; ++x) {
            if (y == 20 && x >= 22 && x <= 26) {
                doors.push_back(sim.things().spawn("WS_D_RollerSmall", CellPos{x, y, 0}));
            } else if (x == 20 || x == 28 || y == 20 || y == 28) {
                sim.things().spawn("Wall", CellPos{x, y, 0});
            }
        }
    }
    sim.rooms().setInstantRoofs(true);
    sim.rooms().update();
    sim.step();
    const RoomId room = sim.rooms().roomAt(CellPos{24, 24, 0});
    CHECK(room != sim.rooms().roomAt(CellPos{24, 16, 0}));
    sim.submit(ThingMarkCommand{doors[0], ThingMark::DoorStayShut, true});
    sim.stepMany(5);
    CHECK(sim.map().roof(CellPos{24, 24, 0}) != Roof::None);
    CHECK(sim.rooms().roomAt(CellPos{24, 24, 0}) != sim.rooms().roomAt(CellPos{24, 16, 0}));
}

TEST_CASE("Premade buildings: the workshop and the robotics hall have daylight and lamps of their own") {
    struct Case {
        const char* name;
        int minLamps;
    };
    for (const Case& c : {Case{"VehicleWorkshop", 4}, Case{"RoboticsFacility", 4}}) {
        CAPTURE(c.name);
        Sim sim(SimSettings{5, 72, 0, 0, true}, wideDefs());
        const SavedBlueprint plan = wideBlueprint(c.name);
        const CellPos corner{20, 20, 0};
        wideRaise(sim, plan, corner);
        sim.step();
        const Lights& lights = sim.lights();
        CHECK(static_cast<int>(lights.sources().size()) >= c.minLamps);
        CHECK(static_cast<int>(lights.sources().size()) <= 24);
        int roofed = 0;
        int day = 0;
        int lit = 0;
        for (int y = 0; y < plan.sizeY; ++y) {
            for (int x = 0; x < plan.sizeX; ++x) {
                const CellPos at{corner.x + x, corner.y + y, 0};
                if (sim.map().roof(at) == Roof::None || !sim.map().walkable(at)) {
                    continue;
                }
                ++roofed;
                day += lights.windowShareAt(at) > 0.1f ? 1 : 0;
                lit += lights.lampLightAt(at) > 0.1f || lights.windowShareAt(at) > 0.1f ? 1 : 0;
            }
        }
        MESSAGE(c.name << ": " << roofed << " roofed cells, " << day << " with daylight, " << lit << " lit, " << lights.sources().size() << " lamps, "
                       << lights.daylight().size() << " panes");
        CHECK(roofed > 50);
        CHECK(day * 2 > roofed);
        CHECK(lit * 10 > roofed * 7);
    }
}

TEST_CASE("Floors: laying one takes up the plant under it, and one from before is gone within the day indoors") {
    Sim sim(SimSettings{5, 48, 0, 0, true}, wideDefs());
    const CellPos cell{24, 24, 0};
    sim.plants().remove(cell);
    WIDE_REQUIRE(sim.plants().place(cell, sim.defs().idOf("Things", "Plant_Dandelion"), 0.8f));
    const DefId floor = sim.defs().idOf("Terrain", "WoodFloor");
    WIDE_REQUIRE(floor.valid());
    // An old game's: floor and plant on one cell, under a roof.
    CHECK(sim.plants().has(cell));
    WIDE_REQUIRE(const_cast<Floors&>(sim.floors()).set(cell, floor));
    CHECK(sim.plants().has(cell));
    for (int y = 22; y <= 26; ++y) {
        for (int x = 22; x <= 26; ++x) {
            if (x == 22 || x == 26 || y == 22 || y == 26) {
                sim.things().spawn("Wall", CellPos{x, y, 0});
            }
        }
    }
    sim.stepMany(120);
    CHECK(sim.map().roof(cell) != Roof::None);
    const int64_t from = sim.time().seconds;
    while (sim.time().seconds < from + kSecondsPerHour + 120) {  // steps run faster than the clock
        sim.stepMany(60);
    }
    CHECK_FALSE(sim.plants().has(cell));
}
