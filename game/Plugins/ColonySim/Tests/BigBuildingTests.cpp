// The pre-made hospital and aircraft hangar (docs/design/preset-buildings.md "Hospital and aircraft hangar"): they stand, are lit,
// can be walked through to the roof; the hangar's walls carry a wide ceiling, its doors are two storeys high and move as one
// piece, and its bench mends the largest craft standing in a bay.

#include "ColonySim/AirTraffic.h"
#include "ColonySim/Aircraft.h"
#include "ColonySim/Bills.h"
#include "ColonySim/Blueprints.h"
#include "ColonySim/Commands.h"
#include "ColonySim/Defs.h"
#include "ColonySim/Doors.h"
#include "ColonySim/Events.h"
#include "ColonySim/Jobs.h"
#include "ColonySim/Lights.h"
#include "ColonySim/Map.h"
#include "ColonySim/Movement.h"
#include "ColonySim/Pathfinder.h"
#include "ColonySim/Plants.h"
#include "ColonySim/Rooms.h"
#include "ColonySim/Sim.h"
#include "ColonySim/Snapshot.h"
#include "ColonySim/StarPorts.h"
#include "ColonySim/Things.h"
#include "ColonySim/TownLife.h"
#include "ColonySim/Towns.h"
#include "ColonySim/UpperFloors.h"

#include <doctest.h>

#include <cmath>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace colony;

#define BIG_REQUIRE(...)                                   \
    do {                                                   \
        const bool bigOk = static_cast<bool>(__VA_ARGS__); \
        CHECK_MESSAGE(bigOk, #__VA_ARGS__);                \
        if (!bigOk) {                                      \
            return;                                        \
        }                                                  \
    } while (0)

namespace {

constexpr CellPos kBigCorner{16, 16, 0};

std::shared_ptr<const DefDatabase> bigDefs() {
    static std::shared_ptr<const DefDatabase> defs = [] {
        auto db = std::make_shared<DefDatabase>();
        std::vector<std::string> errors;
        DefDatabase::loadDirectory(COLONY_DATA_DIR, *db, errors);
        return std::shared_ptr<const DefDatabase>(db);
    }();
    return defs;
}

SavedBlueprint bigBlueprint(const char* name) {
    SavedBlueprint out;
    std::ifstream file(std::string(COLONY_DATA_DIR) + "/blueprints/" + name + ".json");
    std::stringstream text;
    text << file.rdbuf();
    std::string error;
    CHECK_MESSAGE(blueprintFromJson(text.str(), out, error), error);
    return out;
}

// The whole building at once, storey by storey, floors before what stands on them. Everything must fit.
void bigRaise(Sim& sim, const SavedBlueprint& plan) {
    const DefDatabase& defs = sim.defs();
    for (int y = 0; y < plan.sizeY; ++y) {
        for (int x = 0; x < plan.sizeX; ++x) {
            sim.plants().remove(CellPos{kBigCorner.x + x, kBigCorner.y + y, 0});  // as builders clear the ground first
        }
    }
    for (int level = 0; level < Map::kLevels; ++level) {
        for (int pass = 0; pass < 2; ++pass) {
            for (const BlueprintPart& part : plan.parts) {
                if (part.level != level) {
                    continue;
                }
                const CellPos at{kBigCorner.x + part.x, kBigCorner.y + part.y, part.level};
                if (part.floor) {
                    CHECK_MESSAGE(defs.idOf("Terrain", part.def).valid(), part.def);
                    continue;
                }
                const DefId def = defs.idOf("Things", part.def);
                CHECK_MESSAGE(def.valid(), part.def);
                if (!def.valid() || defs.get(def).flag("building.upperFloor") != (pass == 0)) {
                    continue;
                }
                if (pass == 0) {
                    std::string why;
                    CHECK_MESSAGE(sim.upperFloors().lay(at, &why), part.def, " at ", part.x, ",", part.y, ",", part.level, ": ", why);
                    const_cast<Map&>(sim.map()).setUpperFloorStyle(at, def);
                } else {
                    CHECK_MESSAGE(sim.things().spawn(def, at, 1, part.rot) != kNoEntity, part.def, " at ", part.x, ",", part.y, ",", part.level);
                }
            }
            sim.rooms().update();
        }
    }
}

std::vector<Entity> bigAll(const Sim& sim, const char* def) {
    const DefId id = sim.defs().idOf("Things", def);
    std::vector<Entity> out;
    for (const auto [entity, thing, position] : sim.things().registry().view<const Thing, const Position>().each()) {
        (void)position;
        if (thing.def == id) {
            out.push_back(entity);
        }
    }
    return out;
}

}  // namespace

TEST_CASE("Big buildings: the hospital and the hangar stand, are lit, and people reach every storey") {
    struct Case {
        const char* name;
        int minLamps;
        CellPos goal;  // in the plan's cells
    };
    for (const Case& c : {Case{"FT_Hospital", 30, CellPos{20, 18, 3}}, Case{"FT_AircraftHangar", 12, CellPos{38, 6, 1}}}) {
        CAPTURE(c.name);
        const SavedBlueprint plan = bigBlueprint(c.name);
        BIG_REQUIRE(plan.parts.size() > 1500);
        Sim sim(SimSettings{5, 80, 0, 0, true}, bigDefs());
        bigRaise(sim, plan);
        CHECK(sim.rooms().unsupportedStructures().empty());
        int fell = 0;
        for (int i = 0; i < 5; ++i) {
            sim.step();
            for (const Event& e : sim.events()) {
                fell += e.type == EventType::RoofCollapsed ? 1 : 0;
            }
        }
        CHECK(fell == 0);
        const Lights& lights = sim.lights();
        CHECK(static_cast<int>(lights.sources().size()) >= c.minLamps);
        int roofed = 0;
        int lit = 0;
        for (int y = 0; y < plan.sizeY; ++y) {
            for (int x = 0; x < plan.sizeX; ++x) {
                const CellPos at{kBigCorner.x + x, kBigCorner.y + y, 0};
                if (sim.map().roof(at) == Roof::None || !sim.map().walkable(at)) {
                    continue;
                }
                ++roofed;
                lit += lights.lampLightAt(at) > 0.1f || lights.windowShareAt(at) > 0.1f ? 1 : 0;
            }
        }
        MESSAGE(c.name << ": " << roofed << " roofed cells, " << lit << " lit, " << lights.sources().size() << " lamps");
        CHECK(roofed > 300);
        CHECK(lit * 10 > roofed * 8);
        std::vector<CellPos> path;
        CHECK(sim.pathfinder().findPath(CellPos{4, 4, 0}, CellPos{kBigCorner.x + c.goal.x, kBigCorner.y + c.goal.y, c.goal.level}, path));
    }
}

TEST_CASE("Hangar: its walls hold a ceiling ten cells away, others six, and it falls with them") {
    for (const char* wall : {"FT_A_Wall_A", "Wall"}) {
        CAPTURE(wall);
        const bool wide = std::string(wall) != "Wall";
        Sim sim(SimSettings{5, 64, 0, 0, true}, bigDefs());
        std::vector<Entity> walls;
        for (int x = 20; x <= 40; ++x) {
            for (int y = 20; y <= 40; ++y) {
                if (x == 20 || x == 40 || y == 20 || y == 40) {
                    walls.push_back(sim.things().spawn(wall, CellPos{x, y, 0}));
                }
            }
        }
        sim.rooms().update();
        CHECK(sim.upperFloors().supported(CellPos{26, 30, 1}));
        CHECK(sim.upperFloors().supported(CellPos{27, 30, 1}) == wide);
        CHECK(sim.upperFloors().supported(CellPos{30, 30, 1}) == wide);
        CHECK_FALSE(sim.upperFloors().supported(CellPos{51, 30, 1}));
        if (wide) {
            CHECK(sim.upperFloors().lay(CellPos{30, 30, 1}));
            for (const Entity e : walls) {
                sim.things().destroy(e);
            }
            sim.stepMany(3);
            CHECK_FALSE(sim.map().upperFloor(CellPos{30, 30, 1}));
        }
    }
}

TEST_CASE("Hangar: the two doors open as whole pieces, the upper storey with the lower, and the bench mends a gunship in the bay") {
    const SavedBlueprint plan = bigBlueprint("FT_AircraftHangar");
    Sim sim(SimSettings{5, 160, 0, 0, true}, bigDefs());
    bigRaise(sim, plan);
    sim.step();
    const std::vector<Entity> doors = bigAll(sim, "FT_A_BigDoor");
    const std::vector<Entity> heads = bigAll(sim, "FT_A_BigDoorHead");
    BIG_REQUIRE(doors.size() == 28);
    BIG_REQUIRE(heads.size() == 28);
    // One order to one cell opens its fourteen, and leaves the other bay shut.
    sim.submit(ThingMarkCommand{doors[0], ThingMark::DoorStayOpen, true});
    sim.stepMany(200);
    int open = 0;
    int openHeads = 0;
    Snapshot snapshot;
    sim.writeSnapshot(snapshot);
    for (const ThingView& view : snapshot.things) {
        if (view.def == sim.defs().idOf("Things", "FT_A_BigDoor")) {
            CHECK(view.doorCount == 14);
            open += view.doorOpen > 0.99f ? 1 : 0;
        }
        if (view.def == sim.defs().idOf("Things", "FT_A_BigDoorHead")) {
            openHeads += view.doorOpen > 0.99f ? 1 : 0;
        }
    }
    CHECK(open == 14);
    CHECK(openHeads == 14);
    CHECK(sim.rooms().unsupportedStructures().empty());

    const std::vector<Entity> stands = bigAll(sim, "FT_A_Stand");
    const std::vector<Entity> benches = bigAll(sim, "FT_A_MendBench");
    BIG_REQUIRE(stands.size() == 2);
    BIG_REQUIRE(benches.size() == 2);
    const Recipe* mend = sim.jobs().bills().recipe(sim.defs().idOf("Recipes", "RepairVehicle"));
    BIG_REQUIRE(mend != nullptr);
    CHECK_FALSE(sim.starPorts().canWork(benches[0], *mend));
    // Two gunships come home hurt: down on the pads, rolled in one per bay, and the bench finds each.
    std::vector<uint32_t> ids;
    for (const float padX : {9.0f, 26.0f}) {
        const float x = static_cast<float>(kBigCorner.x) + padX;
        const float y = static_cast<float>(kBigCorner.y) + 29.0f;
        uint32_t id = 0;
        std::string why;
        BIG_REQUIRE(sim.aircraft().arrive(sim.defs().idOf("Things", "Gunship_Kestrel"), 140.0f, 140.0f, x, y, 0.0f, 1, id, why));
        sim.aircraft().arrivedNew(id, x, y, 0);
        sim.aircraft().damage(id, sim.aircraft().find(id)->hp * 0.4f, kNoEntity);
        ids.push_back(id);
    }
    const auto parkedInside = [&](uint32_t id) {
        const Aircraft* a = sim.aircraft().find(id);
        return a != nullptr && a->phase == AircraftPhase::Parked && a->y < static_cast<float>(kBigCorner.y) + 19.0f;
    };
    for (int i = 0; i < 9000 && !(parkedInside(ids[0]) && parkedInside(ids[1])); ++i) {
        sim.step();
    }
    std::vector<Entity> free = stands;
    for (const uint32_t id : ids) {
        CHECK(parkedInside(id));
        const Aircraft* a = sim.aircraft().find(id);
        BIG_REQUIRE(a != nullptr);
        CHECK(std::fabs(a->z - sim.map().heightAt(a->x, a->y)) < 0.3f);  // on the floor, not on the roof
        const size_t before = free.size();
        std::erase_if(free, [&](Entity stand) {
            const Position& at = sim.things().registry().get<Position>(stand);
            return std::hypot(at.x - a->x, at.y - a->y) < 0.6f;
        });
        CHECK(free.size() + 1 == before);
    }
    for (const Entity bench : benches) {
        std::string why;
        CHECK_MESSAGE(sim.starPorts().canWork(bench, *mend, &why), why);
        CHECK(sim.starPorts().mendable(bench) != nullptr);
    }
}

TEST_CASE("Big buildings: a modern town has the real hospital and hangar, its own, and its people reach the wards") {
    SimSettings settings;
    settings.seed = 11;
    settings.mapSize = 264;
    settings.flatMap = true;
    Sim sim(settings, bigDefs());
    const Def* layout = bigDefs()->find("TownLayouts", "modern_town_a");
    BIG_REQUIRE(layout != nullptr);
    uint32_t id = 0;
    std::string error;
    BIG_REQUIRE(sim.stampTown(layout->json(), "FrayCompact", CellPos{12, 12, 0}, 5, id, error));
    CHECK(bigAll(sim, "FT_H_SurgeryTable").size() == 3);
    CHECK(bigAll(sim, "FT_A_BigDoor").size() == 28);
    CHECK(sim.rooms().unsupportedStructures().empty());
    for (const Entity table : bigAll(sim, "FT_H_SurgeryTable")) {
        CHECK(sim.things().registry().all_of<TownOwned>(table));
    }
    // The front looks at the street: from the asphalt of the east street up to the wards on the second storey.
    const std::vector<Entity> desks = bigAll(sim, "FT_H_NurseDesk");
    BIG_REQUIRE(desks.size() == 3);
    std::vector<CellPos> path;
    int reached = 0;
    for (const Entity bed : bigAll(sim, "HospitalBed")) {
        const CellPos at = cellOf(sim.things().registry().get<Position>(bed));
        if (at.level != 2) {
            continue;
        }
        for (const CellPos side : {CellPos{at.x + 1, at.y, 2}, CellPos{at.x - 1, at.y, 2}, CellPos{at.x, at.y + 1, 2}, CellPos{at.x, at.y - 1, 2}}) {
            if (sim.map().walkable(side) && sim.pathfinder().findPath(CellPos{12 + 170, 12 + 100, 0}, side, path)) {
                ++reached;
                break;
            }
        }
    }
    CHECK(reached >= 15);
}
